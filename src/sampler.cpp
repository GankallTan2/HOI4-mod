#include "sampler.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "log.h"

namespace mt {
namespace {

using RtlLookupFunctionEntryFn = PRUNTIME_FUNCTION(NTAPI*)(DWORD64, PDWORD64, PUNWIND_HISTORY_TABLE);
using RtlVirtualUnwindFn = PVOID(NTAPI*)(DWORD, DWORD64, DWORD64, PRUNTIME_FUNCTION, PCONTEXT, PVOID*,
                                         PDWORD64, PKNONVOLATILE_CONTEXT_POINTERS);

RtlLookupFunctionEntryFn lookup_entry() {
  static auto fn = reinterpret_cast<RtlLookupFunctionEntryFn>(
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "RtlLookupFunctionEntry"));
  return fn;
}

RtlVirtualUnwindFn virtual_unwind() {
  static auto fn = reinterpret_cast<RtlVirtualUnwindFn>(
      GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "RtlVirtualUnwind"));
  return fn;
}

constexpr int kMaxDepth = 24;

void write_csv(const std::wstring& path, const char* head, const std::unordered_map<uint64_t, uint64_t>& map) {
  const std::wstring tmp = path + L".tmp";
  std::FILE* fp = nullptr;
  if (_wfopen_s(&fp, tmp.c_str(), L"wb") != 0 || !fp) return;
  std::fputs(head, fp);
  std::vector<std::pair<uint64_t, uint64_t>> rows(map.begin(), map.end());
  std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
  for (const auto& kv : rows) {
    std::fprintf(fp, "0x%llX,%llu\n", static_cast<unsigned long long>(kv.first),
                 static_cast<unsigned long long>(kv.second));
  }
  std::fclose(fp);
  MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}

}  // namespace

void Sampler::start(DWORD main_thread_id, uintptr_t module_base, const std::wstring& out_path,
                    int interval_ms, int flush_ms, bool stack_walk) {
  if (running_.exchange(true)) return;
  tid_ = main_thread_id;
  base_ = module_base;
  path_ = out_path;
  interval_ms_ = std::max(1, interval_ms);
  flush_ms_ = std::max(1000, flush_ms);
  stack_walk_ = stack_walk;
  stop_.store(false);
  counts_.clear();
  incl_.clear();
  total_ = 0;
  th_ = std::thread([this] { loop(); });
}

void Sampler::stop() {
  stop_.store(true);
  if (th_.joinable()) th_.join();
  running_.store(false);
}

void Sampler::flush() {
  write_csv(path_, "rva,count\n", counts_);
  if (stack_walk_) {
    char head[64];
    std::snprintf(head, sizeof(head), "#total=%llu\nfunc_rva,count\n", static_cast<unsigned long long>(total_));
    write_csv(path_ + L"_incl.csv", head, incl_);
  }
}

void Sampler::record(uint64_t rip, CONTEXT& ctx) {
  ++total_;
  counts_[rip - base_]++;

  if (!stack_walk_) return;
  auto lookup = lookup_entry();
  auto unwind = virtual_unwind();
  if (!lookup || !unwind) return;

  UNWIND_HISTORY_TABLE hist{};
  for (int depth = 0; depth < kMaxDepth; ++depth) {
    const uint64_t pc = ctx.Rip;
    if (pc < base_ || pc >= base_ + 0x4000000ull) break;

    DWORD64 image_base = 0;
    PRUNTIME_FUNCTION rf = lookup(pc, &image_base, &hist);
    if (rf) {
      incl_[rf->BeginAddress]++;
    } else {
      incl_[static_cast<uint64_t>(pc - base_)]++;
    }

    const uint64_t prev_rip = ctx.Rip;
    const uint64_t prev_rsp = ctx.Rsp;
    if (rf) {
      PVOID handler_data = nullptr;
      DWORD64 establisher = 0;
      unwind(UNW_FLAG_NHANDLER, image_base, pc, rf, &ctx, &handler_data, &establisher, nullptr);
    } else {
      if (prev_rsp < 0x10000 || IsBadReadPtr(reinterpret_cast<void*>(prev_rsp), sizeof(uint64_t))) break;
      ctx.Rip = *reinterpret_cast<DWORD64*>(prev_rsp);
      ctx.Rsp = prev_rsp + sizeof(uint64_t);
    }
    if (ctx.Rip == prev_rip && ctx.Rsp == prev_rsp) break;
    if (ctx.Rip == 0) break;
  }
}

void Sampler::loop() {
  HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tid_);
  if (!h) {
    Log::instance().error("sampler: OpenThread failed");
    running_.store(false);
    return;
  }

  const ULONGLONG start_tick = GetTickCount64();
  ULONGLONG last_flush = start_tick;
  ULONGLONG samples = 0;
  ULONGLONG failures = 0;

  while (!stop_.load()) {
    if (SuspendThread(h) != static_cast<DWORD>(-1)) {
      CONTEXT ctx{};
      ctx.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER;
      if (GetThreadContext(h, &ctx)) {
        const uint64_t rip = ctx.Rip;
        if (rip >= base_ && rip < base_ + 0x4000000ull) {
          record(rip, ctx);
          ++samples;
        }
      } else {
        ++failures;
      }
      ResumeThread(h);
    } else {
      ++failures;
    }

    const ULONGLONG now = GetTickCount64();
    if (now - last_flush >= static_cast<ULONGLONG>(flush_ms_)) {
      flush();
      last_flush = now;
      char line[224];
      std::snprintf(line, sizeof(line), "sampler: samples=%llu distinct=%zu incl=%zu failures=%llu",
                    samples, counts_.size(), incl_.size(), failures);
      Log::instance().info(line);
    }
    Sleep(static_cast<DWORD>(interval_ms_));
  }

  flush();
  CloseHandle(h);
  char line[224];
  std::snprintf(line, sizeof(line), "sampler: stopped samples=%llu distinct=%zu incl=%zu failures=%llu",
                samples, counts_.size(), incl_.size(), failures);
  Log::instance().info(line);
}

}  // namespace mt

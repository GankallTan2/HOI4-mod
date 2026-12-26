#include "sampler.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <vector>

#include "log.h"

namespace mt {

void Sampler::start(DWORD main_thread_id, uintptr_t module_base, const std::wstring& out_path,
                    int interval_ms, int flush_ms) {
  if (running_.exchange(true)) return;
  tid_ = main_thread_id;
  base_ = module_base;
  path_ = out_path;
  interval_ms_ = std::max(1, interval_ms);
  flush_ms_ = std::max(1000, flush_ms);
  stop_.store(false);
  counts_.clear();
  th_ = std::thread([this] { loop(); });
}

void Sampler::stop() {
  stop_.store(true);
  if (th_.joinable()) th_.join();
  running_.store(false);
}

void Sampler::flush() {
  const std::wstring tmp = path_ + L".tmp";
  std::FILE* fp = nullptr;
  if (_wfopen_s(&fp, tmp.c_str(), L"wb") != 0 || !fp) return;
  std::fprintf(fp, "rva,count\n");
  std::vector<std::pair<uint64_t, uint64_t>> rows;
  rows.reserve(counts_.size());
  for (const auto& kv : counts_) rows.push_back(kv);
  std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
  for (const auto& kv : rows) {
    std::fprintf(fp, "0x%llX,%llu\n", static_cast<unsigned long long>(kv.first),
                 static_cast<unsigned long long>(kv.second));
  }
  std::fclose(fp);
  MoveFileExW(tmp.c_str(), path_.c_str(), MOVEFILE_REPLACE_EXISTING);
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
      ctx.ContextFlags = CONTEXT_CONTROL;
      if (GetThreadContext(h, &ctx)) {
        const uint64_t rip = ctx.Rip;
        if (rip >= base_ && rip < base_ + 0x4000000ull) {
          counts_[rip - base_]++;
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
      char line[192];
      std::snprintf(line, sizeof(line), "sampler: samples=%llu distinct=%zu failures=%llu",
                    samples, counts_.size(), failures);
      Log::instance().info(line);
    }
    Sleep(static_cast<DWORD>(interval_ms_));
  }

  flush();
  CloseHandle(h);
  char line[192];
  std::snprintf(line, sizeof(line), "sampler: stopped samples=%llu distinct=%zu failures=%llu",
                samples, counts_.size(), failures);
  Log::instance().info(line);
}

}  // namespace mt

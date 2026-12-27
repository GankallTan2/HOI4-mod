#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

#include "config.h"
#include "fingerprint.h"
#include "log.h"
#include "sampler.h"
#include "telemetry.h"
#include "thread_pool.h"
#include "version.h"

namespace {

std::unique_ptr<mt::ThreadPool> g_pool;
mt::Telemetry g_telemetry;
mt::Sampler g_sampler;
std::atomic<DWORD> g_main_thread_id{0};
std::atomic<bool> g_stopping{false};
HANDLE g_init_thread = nullptr;

std::wstring executable_dir() {
  wchar_t buf[MAX_PATH] = {};
  const DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
  std::wstring path(buf, n);
  const size_t slash = path.find_last_of(L"\\/");
  return slash == std::wstring::npos ? L"." : path.substr(0, slash);
}

std::string wide_to_utf8(const std::wstring& w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
  return out;
}

void log_worker_self_test(mt::ThreadPool& pool) {
  constexpr int kTasks = 512;
  std::atomic<int> counter{0};
  std::vector<std::future<int>> results;
  results.reserve(kTasks);
  for (int i = 0; i < kTasks; ++i) {
    results.emplace_back(pool.submit([&counter, i] {
      counter.fetch_add(1, std::memory_order_relaxed);
      return i * i;
    }));
  }
  long long sum = 0;
  bool ok = true;
  for (auto& f : results) {
    try {
      sum += f.get();
    } catch (...) {
      ok = false;
    }
  }
  long long expected = 0;
  for (long long i = 0; i < kTasks; ++i) expected += i * i;

  char line[192];
  std::snprintf(line, sizeof(line), "worker_pool self-test tasks=%d counter=%d sum_match=%s",
                kTasks, counter.load(), (ok && sum == expected) ? "yes" : "NO");
  mt::Log::instance().info(line);
}

DWORD WINAPI init_thread(LPVOID) {
  const std::wstring dir = executable_dir();
  mt::Log::instance().open(dir + L"\\hoi4_mt.log");

  mt::Log::instance().info(std::string("hoi4_mt ") + HOI4_MT_VERSION + " starting");
  wchar_t exe_path[MAX_PATH] = {};
  const DWORD exe_len = GetModuleFileNameW(nullptr, exe_path, MAX_PATH);
  mt::Log::instance().info("host: " + wide_to_utf8(std::wstring(exe_path, exe_len)));

  const mt::Config cfg = mt::load_config(dir + L"\\hoi4_mt.ini");
  mt::Log::instance().info("config: loaded hoi4_mt.ini");

  const HMODULE self = GetModuleHandleW(nullptr);
  mt::Fingerprint fp{};
  if (!mt::get_fingerprint(self, fp)) {
    mt::Log::instance().error("target fingerprint: unreadable PE headers -> pass-through");
    return 0;
  }

  char target[160];
  std::snprintf(target, sizeof(target), "TARGET: timestamp=0x%08X size_of_image=0x%08X",
                fp.timestamp, fp.size_of_image);
  mt::Log::instance().info(target);

  if (!mt::matches_hoi4(fp)) {
    mt::Log::instance().warn("target fingerprint mismatch -> pass-through, 0 hooks installed");
    return 0;
  }

  if (g_stopping.load()) return 0;

  size_t threads = cfg.worker_threads > 0 ? static_cast<size_t>(cfg.worker_threads)
                                          : static_cast<size_t>(std::max(1u, std::thread::hardware_concurrency()));
  threads = std::clamp<size_t>(threads, 1, 64);
  g_pool = std::make_unique<mt::ThreadPool>(threads);

  char pool_line[128];
  std::snprintf(pool_line, sizeof(pool_line), "worker_pool started threads=%zu", g_pool->thread_count());
  mt::Log::instance().info(pool_line);
  log_worker_self_test(*g_pool);

  if (cfg.telemetry) {
    g_telemetry.start(cfg.telemetry_interval_ms);
    char tline[96];
    std::snprintf(tline, sizeof(tline), "telemetry started interval=%dms", cfg.telemetry_interval_ms);
    mt::Log::instance().info(tline);
  } else {
    mt::Log::instance().info("telemetry disabled (set Telemetry=1 in hoi4_mt.ini to enable)");
  }

  if (cfg.sampling) {
    g_sampler.start(g_main_thread_id.load(), reinterpret_cast<uintptr_t>(self),
                    dir + L"\\hoi4_mt_profile.csv", cfg.sample_interval_ms, cfg.profile_flush_ms,
                    cfg.stack_walk);
    char sline[160];
    std::snprintf(sline, sizeof(sline), "sampler started main_tid=%lu interval=%dms flush=%dms -> hoi4_mt_profile.csv",
                  static_cast<unsigned long>(g_main_thread_id.load()), cfg.sample_interval_ms,
                  cfg.profile_flush_ms);
    mt::Log::instance().info(sline);
  } else {
    mt::Log::instance().info("sampler disabled (set Sampling=1 to enable)");
  }

  mt::Log::instance().info("engine parallel modules: none enabled in v0.2 (profiling build)");
  return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(module);
    g_main_thread_id.store(GetCurrentThreadId());
    g_init_thread = CreateThread(nullptr, 0, init_thread, nullptr, 0, nullptr);
  } else if (reason == DLL_PROCESS_DETACH) {
    g_stopping.store(true);
    if (reserved == nullptr) {
      // Explicit unload: join worker threads cleanly.
      g_telemetry.stop();
      g_sampler.stop();
      g_pool.reset();
    }
    if (g_init_thread) {
      if (reserved == nullptr) WaitForSingleObject(g_init_thread, 2000);
      CloseHandle(g_init_thread);
      g_init_thread = nullptr;
    }
  }
  return TRUE;
}

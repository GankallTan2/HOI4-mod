#include <windows.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "config.h"
#include "detour.h"
#include "fingerprint.h"
#include "sampler.h"
#include "thread_pool.h"

using AddFn = int (*)(int, int);

namespace {
AddFn g_add_trampoline = nullptr;

__declspec(noinline) int target_add(int a, int b) { return a + b; }

int hook_add(int a, int b) {
  return g_add_trampoline ? g_add_trampoline(a, b) + 100 : -1;
}

int fail(const char* name) {
  std::printf("FAIL: %s\n", name);
  return 1;
}
}  // namespace

int main() {
  // --- thread pool ---
  {
    mt::ThreadPool pool(4);
    std::atomic<int> counter{0};
    std::vector<std::future<int>> out;
    for (int i = 0; i < 1000; ++i) {
      out.emplace_back(pool.submit([&counter, i] {
        counter.fetch_add(1, std::memory_order_relaxed);
        return i;
      }));
    }
    long long sum = 0;
    for (auto& f : out) sum += f.get();
    if (pool.thread_count() != 4) return fail("thread_pool size");
    if (counter.load() != 1000) return fail("thread_pool counter");
    if (sum != 999LL * 1000 / 2) return fail("thread_pool sum");
    std::printf("PASS: thread_pool\n");
  }

  // --- config ---
  {
    const wchar_t* path = L"hoi4_mt_test.ini";
    {
      std::ofstream f(path);
      f << "; comment\n[mt]\nWorkerThreads=6\nTelemetry=1\nTelemetryIntervalMs=1500\nVerbose=0\n";
    }
    mt::Config c = mt::load_config(path);
    std::remove("hoi4_mt_test.ini");
    if (c.worker_threads != 6 || !c.telemetry || c.telemetry_interval_ms != 1500 || c.verbose != false) {
      std::printf("config got: threads=%d telemetry=%d interval=%d verbose=%d\n", c.worker_threads,
                  c.telemetry ? 1 : 0, c.telemetry_interval_ms, c.verbose ? 1 : 0);
      return fail("config parse");
    }
    mt::Config def = mt::load_config(L"definitely_missing_hoi4_mt.ini");
    if (def.worker_threads != 0 || def.telemetry != false) return fail("config defaults");
    std::printf("PASS: config\n");
  }

  // --- fingerprint ---
  {
    mt::Fingerprint fp{};
    if (mt::get_fingerprint(nullptr, fp)) return fail("fingerprint null");
    if (mt::matches_hoi4(mt::Fingerprint{})) return fail("fingerprint match zero");
    std::printf("PASS: fingerprint\n");
  }

  // --- sampler ---
  {
    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring csv = std::wstring(tmp) + L"hoi4_mt_test_profile.csv";
    DeleteFileW(csv.c_str());
    mt::Sampler s;
    s.start(GetCurrentThreadId(), reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), csv, 5, 1000, true);
    volatile unsigned long long spin = 1;
    const ULONGLONG t0 = GetTickCount64();
    while (GetTickCount64() - t0 < 400) spin = spin * 1664525ull + 1013904223ull;
    s.stop();
    std::ifstream in(csv);
    std::string head;
    std::getline(in, head);
    int rows = 0;
    std::string line;
    while (std::getline(in, line)) if (!line.empty()) ++rows;
    DeleteFileW(csv.c_str());
    if (head != "rva,count" || rows < 1) {
      std::printf("sampler head=%s rows=%d\n", head.c_str(), rows);
      return fail("sampler");
    }
    std::printf("PASS: sampler\n");
  }

  // --- detour ---
  {
    const int before = target_add(2, 3);
    mt::Detour d = mt::install_detour(reinterpret_cast<void*>(&target_add),
                                      reinterpret_cast<void*>(&hook_add));
    if (!d.ok()) {
      std::printf("detour error: %s\n", d.error.c_str());
      return fail("detour install");
    }
    g_add_trampoline = reinterpret_cast<AddFn>(d.trampoline);
    const int hooked = target_add(2, 3);
    const int via_tramp = g_add_trampoline(2, 3);
    if (before != 5 || hooked != 105 || via_tramp != 5) {
      std::printf("before=%d hooked=%d via_tramp=%d\n", before, hooked, via_tramp);
      return fail("detour call");
    }
    std::printf("PASS: detour\n");
  }

  std::printf("ALL TESTS PASSED\n");
  return 0;
}

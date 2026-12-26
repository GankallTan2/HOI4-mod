#include "telemetry.h"

#include <windows.h>
#include <psapi.h>

#include <chrono>
#include <cstdio>
#include <string>

#include "log.h"

namespace mt {

void Telemetry::start(int interval_ms) {
  if (running_.exchange(true)) return;
  stop_.store(false);
  th_ = std::thread([this, interval_ms] { loop(interval_ms); });
}

void Telemetry::stop() {
  stop_.store(true);
  if (th_.joinable()) th_.join();
  running_.store(false);
}

void Telemetry::loop(int interval_ms) {
  while (!stop_.load()) {
    PROCESS_MEMORY_COUNTERS_EX pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&pmc),
                             sizeof(pmc))) {
      const auto mb = [](SIZE_T v) -> unsigned long long {
        return static_cast<unsigned long long>(v) / (1024ull * 1024ull);
      };
      FILETIME c, e, k, u;
      unsigned long long cpu_ms = 0;
      if (GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u)) {
        const auto to_u64 = [](const FILETIME& ft) -> unsigned long long {
          return (static_cast<unsigned long long>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
        };
        cpu_ms = (to_u64(k) + to_u64(u)) / 10000ull;
      }
      char line[256];
      std::snprintf(line, sizeof(line),
                    "telemetry ws=%lluMB peak=%lluMB private=%lluMB pagefile=%lluMB cpu=%llums",
                    mb(pmc.WorkingSetSize), mb(pmc.PeakWorkingSetSize), mb(pmc.PrivateUsage),
                    mb(pmc.PagefileUsage), cpu_ms);
      Log::instance().info(line);
    }

    const auto wake = std::chrono::steady_clock::now() + std::chrono::milliseconds(interval_ms);
    while (!stop_.load() && std::chrono::steady_clock::now() < wake) {
      Sleep(100);
    }
  }
}

}  // namespace mt

#pragma once

#include <string>

namespace mt {

struct Config {
  // 0 = auto (hardware_concurrency, clamped to [1, 64])
  int worker_threads = 0;
  // Background process memory/CPU sampler (read-only, safe)
  bool telemetry = false;
  int telemetry_interval_ms = 5000;
  bool verbose = true;
};

Config load_config(const std::wstring& path);

}  // namespace mt

#pragma once

#include <atomic>
#include <thread>

namespace mt {

// Read-only background sampler: logs working set / private bytes / CPU time.
class Telemetry {
 public:
  void start(int interval_ms);
  void stop();
  bool running() const { return running_.load(); }

 private:
  void loop(int interval_ms);

  std::thread th_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> running_{false};
};

}  // namespace mt

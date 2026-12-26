#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <unordered_map>

namespace mt {

// Read-only sampling profiler for the game's main thread.
// Every interval it suspends the thread briefly, reads RIP from CONTEXT,
// aggregates samples per module RVA, and periodically flushes a CSV snapshot.
class Sampler {
 public:
  void start(DWORD main_thread_id, uintptr_t module_base, const std::wstring& out_path,
             int interval_ms, int flush_ms);
  void stop();
  bool running() const { return running_.load(); }

 private:
  void loop();
  void flush();

  DWORD tid_ = 0;
  uintptr_t base_ = 0;
  std::wstring path_;
  int interval_ms_ = 10;
  int flush_ms_ = 10000;
  std::thread th_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> running_{false};
  std::unordered_map<uint64_t, uint64_t> counts_;
};

}  // namespace mt

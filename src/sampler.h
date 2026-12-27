#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <unordered_map>

namespace mt {

// Read-only sampling profiler for the game's main thread.
// Suspends the thread briefly every interval, reads RIP, optionally walks
// the x64 stack with RtlVirtualUnwind, aggregates counts, flushes CSV.
class Sampler {
 public:
  void start(DWORD main_thread_id, uintptr_t module_base, const std::wstring& out_path,
             int interval_ms, int flush_ms, bool stack_walk);
  void stop();
  bool running() const { return running_.load(); }

 private:
  void loop();
  void flush();
  void record(uint64_t rip, CONTEXT& ctx);

  DWORD tid_ = 0;
  uintptr_t base_ = 0;
  std::wstring path_;
  int interval_ms_ = 10;
  int flush_ms_ = 10000;
  bool stack_walk_ = true;
  std::thread th_;
  std::atomic<bool> stop_{false};
  std::atomic<bool> running_{false};
  std::unordered_map<uint64_t, uint64_t> counts_;
  std::unordered_map<uint64_t, uint64_t> incl_;
  uint64_t total_ = 0;
};

}  // namespace mt

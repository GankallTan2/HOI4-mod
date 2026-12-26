#pragma once

#include <cstdio>
#include <mutex>
#include <string>

namespace mt {

class Log {
 public:
  static Log& instance();

  bool open(const std::wstring& path);
  void close();

  void info(const std::string& msg);
  void warn(const std::string& msg);
  void error(const std::string& msg);

 private:
  Log() = default;
  ~Log();
  void write(const char* level, const std::string& msg);

  std::mutex mu_;
  std::FILE* fp_ = nullptr;
};

}  // namespace mt

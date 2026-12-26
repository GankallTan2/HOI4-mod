#include "log.h"

#include <windows.h>

#include <cstdarg>

namespace mt {

Log& Log::instance() {
  static Log inst;
  return inst;
}

Log::~Log() { close(); }

bool Log::open(const std::wstring& path) {
  std::lock_guard<std::mutex> lk(mu_);
  if (fp_) {
    std::fclose(fp_);
    fp_ = nullptr;
  }
  if (_wfopen_s(&fp_, path.c_str(), L"ab") != 0 || !fp_) {
    fp_ = nullptr;
    return false;
  }
  return true;
}

void Log::close() {
  std::lock_guard<std::mutex> lk(mu_);
  if (fp_) {
    std::fclose(fp_);
    fp_ = nullptr;
  }
}

void Log::info(const std::string& msg) { write("INFO ", msg); }
void Log::warn(const std::string& msg) { write("WARN ", msg); }
void Log::error(const std::string& msg) { write("ERROR", msg); }

void Log::write(const char* level, const std::string& msg) {
  SYSTEMTIME st{};
  GetLocalTime(&st);
  char head[64];
  std::snprintf(head, sizeof(head), "[%04u-%02u-%02u %02u:%02u:%02u.%03u][pid %lu][%s] ",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                st.wMilliseconds, static_cast<unsigned long>(GetCurrentProcessId()), level);
  std::string line = std::string(head) + msg + "\n";

  {
    std::lock_guard<std::mutex> lk(mu_);
    if (fp_) {
      std::fputs(line.c_str(), fp_);
      std::fflush(fp_);
    }
  }
  OutputDebugStringA(line.c_str());
}

}  // namespace mt

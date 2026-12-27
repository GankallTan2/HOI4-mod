#include "config.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

namespace mt {
namespace {

std::string trim(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return s;
}

}  // namespace

Config load_config(const std::wstring& path) {
  Config cfg;
  std::FILE* fp = nullptr;
  if (_wfopen_s(&fp, path.c_str(), L"rb") != 0 || !fp) {
    return cfg;  // defaults
  }

  std::vector<char> buf(65536);
  const size_t n = std::fread(buf.data(), 1, buf.size() - 1, fp);
  std::fclose(fp);
  buf[n] = '\0';

  std::string text(buf.data(), n);
  size_t pos = 0;
  while (pos <= text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    std::string line = trim(text.substr(pos, end - pos));
    pos = end + 1;

    if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') continue;
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;

    const std::string key = lower(trim(line.substr(0, eq)));
    const std::string val = trim(line.substr(eq + 1));
    try {
      if (key == "workerthreads" || key == "worker_threads") {
        cfg.worker_threads = std::clamp(std::stoi(val), 0, 64);
      } else if (key == "telemetry") {
        cfg.telemetry = (val == "1" || lower(val) == "true");
      } else if (key == "telemetryintervalms" || key == "telemetry_interval_ms") {
        cfg.telemetry_interval_ms = std::clamp(std::stoi(val), 500, 600000);
      } else if (key == "verbose") {
        cfg.verbose = (val == "1" || lower(val) == "true");
      } else if (key == "sampling") {
        cfg.sampling = (val == "1" || lower(val) == "true");
      } else if (key == "sampleintervalms") {
        cfg.sample_interval_ms = std::clamp(std::stoi(val), 1, 1000);
      } else if (key == "profileflushms") {
        cfg.profile_flush_ms = std::clamp(std::stoi(val), 1000, 600000);
      } else if (key == "stackwalk") {
        cfg.stack_walk = !(val == "0" || lower(val) == "false");
      }
    } catch (...) {
      // ignore malformed value
    }
  }
  return cfg;
}

}  // namespace mt

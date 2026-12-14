// Structured logging: one JSON object per line, easy to search in Render or `docker logs`.
#pragma once
#include <chrono>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>

#include <nlohmann/json.hpp>

namespace pp::log {

inline void write(const char* level, const std::string& message, nlohmann::json fields = nlohmann::json::object()) {
  static std::mutex mutex;
  const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm utc{};
#ifdef _WIN32
  gmtime_s(&utc, &now);
#else
  gmtime_r(&now, &utc);
#endif
  char stamp[32];
  std::strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &utc);
  fields["time"] = stamp;
  fields["level"] = level;
  fields["msg"] = message;
  const std::string line = fields.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
  std::lock_guard lock(mutex);
  std::fprintf(stdout, "%s\n", line.c_str());
  std::fflush(stdout);
}

inline void info(const std::string& m, nlohmann::json f = nlohmann::json::object()) { write("info", m, std::move(f)); }
inline void warn(const std::string& m, nlohmann::json f = nlohmann::json::object()) { write("warn", m, std::move(f)); }
inline void error(const std::string& m, nlohmann::json f = nlohmann::json::object()) { write("error", m, std::move(f)); }

}  // namespace pp::log

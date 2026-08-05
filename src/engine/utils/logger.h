#pragma once
#include <atomic>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

// log levels
enum LogLevel : std::uint8_t { TRACE, DEBUG, INFO, WARN, ERROR, FATAL };

inline std::atomic_bool logToFileEnabled = false;
inline std::mutex loggerMutex;

// cololrs for console output
inline const char *getColor(LogLevel level) {
  switch (level) {
  case TRACE:
    return "\033[36m"; // cyan
  case DEBUG:
    return "\033[34m"; // blue
  case INFO:
    return "\033[32m"; // green
  case WARN:
    return "\033[33m"; // yellow
  case ERROR:
    return "\033[31m"; // red
  case FATAL:
    return "\033[35m"; // magenta
  }
  return "\033[0m"; // default
}

// timestamp for log entries
inline std::string currentTime() {
  std::time_t now = std::time(nullptr);
  std::tm localTime{};
#ifdef _WIN32
  if (localtime_s(&localTime, &now) != 0)
#else
  if (localtime_r(&now, &localTime) == nullptr)
#endif
    return "unknown-time";

  char buf[100];
  if (std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &localTime) == 0)
    return "unknown-time";
  return buf;
}

// logger
template <typename T> void logger(LogLevel level, const T &message) {
  std::lock_guard<std::mutex> lock(loggerMutex);
  std::string prefix;
  switch (level) {
  case TRACE:
    prefix = "[TRACE] ";
    break;
  case DEBUG:
    prefix = "[DEBUG] ";
    break;
  case INFO:
    prefix = "[INFO] ";
    break;
  case WARN:
    prefix = "[WARN] ";
    break;
  case ERROR:
    prefix = "[ERROR] ";
    break;
  case FATAL:
    prefix = "[FATAL] ";
    break;
  }

  std::ostringstream oss;
  oss << "[" << currentTime() << "] " << prefix << message;
  std::string finalMessage = oss.str();

  std::cerr << getColor(level) << finalMessage << "\033[0m\n";

  // Log to file only if enabled
  if (logToFileEnabled.load(std::memory_order_relaxed)) {
    std::ofstream logfile("app.log", std::ios::app);
    if (logfile.is_open()) {
      logfile << finalMessage << '\n';
      logfile.flush();
    }
  }
}

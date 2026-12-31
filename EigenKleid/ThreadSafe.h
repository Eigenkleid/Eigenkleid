// EigenKleid: functions of the C library that several threads cannot call at the same time, made safe for workers.
// SPDX-License-Identifier: MPL-2.0
#ifndef EigenKleid_ThreadSafe_H
#define EigenKleid_ThreadSafe_H

#include <cstdlib>
#include <ctime>
#include <mutex>
#include <optional>
#include <string>

#include "Host.h"

namespace EigenKleid {
namespace internal {

// The environment variables, for all code that can run while a program can call setenv.
class Environment {
 public:
  static std::optional<std::string> get(const std::string& name) {
    const std::lock_guard<std::mutex> lock(mutex());
    const char* v = host::getenv(name.c_str());
    return v ? std::optional<std::string>(v) : std::nullopt;
  }
#ifndef _WIN32
  static bool set(const std::string& name, const std::string& value) {
    const std::lock_guard<std::mutex> lock(mutex());
    return host::setenv(name.c_str(), value.c_str(), 1) == 0;
  }
  static bool unset(const std::string& name) {
    const std::lock_guard<std::mutex> lock(mutex());
    return host::unsetenv(name.c_str()) == 0;
  }
#endif
  static std::mutex& mutex() {
    static std::mutex m;
    return m;
  }
};

// std::localtime and std::gmtime give a buffer that all threads share. The functions for local time also read the
// variable TZ.
inline std::tm localTime(std::time_t s) {
  std::tm r{};
  const std::lock_guard<std::mutex> lock(Environment::mutex());
#ifdef _WIN32
  localtime_s(&r, &s);
#else
  localtime_r(&s, &r);
#endif
  return r;
}
inline std::tm universalTime(std::time_t s) {
  std::tm r{};
#ifdef _WIN32
  gmtime_s(&r, &s);
#else
  gmtime_r(&s, &r);
#endif
  return r;
}
inline std::time_t fromLocalTime(std::tm t) {
  const std::lock_guard<std::mutex> lock(Environment::mutex());
  return std::mktime(&t);
}

}  // namespace internal
}  // namespace EigenKleid

#endif  // EigenKleid_ThreadSafe_H

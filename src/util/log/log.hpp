/*
 * This file is part of DXMT, Copyright (c) 2023 Feifan He
 *
 * Derived from a part of DXVK (originally under zlib License),
 * Copyright (c) 2017 Philip Rebohle
 * Copyright (c) 2019 Joshua Ashton
 *
 * See <https://github.com/doitsujin/dxvk/blob/master/LICENSE>
 */

#pragma once

#include <atomic>
#include <memory>
#include <string>

#include "../thread.hpp"
#include "../util_string.hpp"

namespace spdlog { class logger; }

namespace mullion {

enum class LogLevel : uint8_t {
  Trace = 0,
  Debug = 1,
  Info = 2,
  Warn = 3,
  Error = 4,
  None = 5,
};

using PFN_wineLogOutput = int(__cdecl *)(const char *);

/**
 * \brief Logger
 *
 * Logger for one DLL. Creates a text file and
 * writes all log messages to that file.
 */
class Logger {

public:
  explicit Logger(std::string file_name);
  ~Logger();

  static void trace(const std::string &message);
  static void debug(const std::string &message);
  static void info(const std::string &message);
  static void warn(const std::string &message);
  static void err(const std::string &message);
  static void log(LogLevel level, const std::string &message);

  static bool enabled(LogLevel level);

  static LogLevel logLevel() { return s_instance.resolveMinLevel(); }

  // a failure an entry point returns, said where it is decided: the function, the code, and the source line whose
  // condition is the reason
  template <typename T>
  static T fail(T code, const char *name, const char *function, const char *file, int line) {
    warn(str::format(function, ": ", name, " (", file, ":", line, ")"));
    return code;
  }

private:
  static Logger s_instance;

  std::atomic<LogLevel> m_minLevel{LogLevel::Warn};
  std::atomic<bool> m_levelResolved{false};
  const std::string m_fileName;

  mullion::mutex m_mutex;
  std::unique_ptr<spdlog::logger> m_backend;

  bool m_initialized = false;
  PFN_wineLogOutput m_wineLogOutput = nullptr;

  LogLevel resolveMinLevel();

  void emitMsg(LogLevel level, const std::string &message);

  std::string getFileName(const std::string &base);

  static LogLevel getMinLogLevel();
};

} // namespace mullion


#define TRACE(...) \
  do { \
    if (Logger::enabled(::mullion::LogLevel::Trace)) \
      Logger::trace(str::format(__VA_ARGS__)); \
  } while (false)

#define DEBUG(...) \
  do { \
    if (Logger::enabled(::mullion::LogLevel::Debug)) \
      Logger::debug(str::format(__VA_ARGS__)); \
  } while (false)

#define WARN(...) \
  do { \
    if (Logger::enabled(::mullion::LogLevel::Warn)) \
      Logger::warn(str::format(__VA_ARGS__)); \
  } while (false)

#define ERR(...) \
  do { \
    if (Logger::enabled(::mullion::LogLevel::Error)) \
      Logger::err(str::format(__VA_ARGS__)); \
  } while (false)

#define FAIL(code) Logger::fail(code, #code, __func__, __FILE_NAME__, __LINE__)
// a failure logged under the name of the entry point `function` that a shared helper fails for
#define FAIL_AS(function, code) Logger::fail(code, #code, function, __FILE_NAME__, __LINE__)

#define ERR_ONCE(...)                                                          \
  static bool s_errorShown = false;                                            \
  if (!std::exchange(s_errorShown, true)) {                                    \
    Logger::err(str::format(__VA_ARGS__));                                     \
  }

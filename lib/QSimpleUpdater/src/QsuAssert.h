/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <atomic>
#include <QtGlobal>

/**
 * @file QsuAssert.h
 * @brief Assertions that are checked in every build and carry their own recovery.
 *
 * Q_ASSERT compiles out of a release build, so the code behind it runs unchecked exactly where
 * it ships. QSU_ASSERT(cond, action) evaluates the condition in every configuration. When it
 * fails, a debug build aborts, which is the signal for whoever is developing the library; a
 * release build reports the failure once per source site and runs the action instead of the code
 * the condition guards, so the host application keeps running.
 *
 * It is for what the library itself guarantees: a pointer it owns, a state it set. Anything that
 * comes from outside (the definitions file, a server, the host) is not asserted; it is checked
 * with a guard clause and answered with a neutral result.
 *
 * The condition must be cheap and free of side effects. The action is one statement that leaves
 * the function in a defined state, usually a return; it may not be continue or break, which
 * would bind to the macro's own loop. Setting QSU_ASSERT_NONFATAL in the environment makes a
 * debug build take the recovery path too, which is how the tests run it.
 */
namespace QsuAssertDetail {
/**
 * @brief Reports a failed assertion and, in a debug build without QSU_ASSERT_NONFATAL, aborts.
 */
inline void report(const char* expression, const char* file, const int line)
{
  qWarning("QSimpleUpdater: assertion '%s' failed at %s:%d", expression, file, line);

#ifndef QT_NO_DEBUG
  if (!qEnvironmentVariableIsSet("QSU_ASSERT_NONFATAL"))
    qt_assert(expression, file, line);
#endif
}
}  // namespace QsuAssertDetail

/**
 * @brief Checks an invariant of the library and runs @p action when it does not hold.
 */
#define QSU_ASSERT(cond, action)                                      \
  do {                                                                \
    if (Q_UNLIKELY(!(cond))) {                                        \
      static std::atomic<bool> qsu_assert_seen{false};                \
      if (!qsu_assert_seen.exchange(true, std::memory_order_relaxed)) \
        ::QsuAssertDetail::report(#cond, __FILE__, __LINE__);         \
      action;                                                         \
    }                                                                 \
  } while (0)

/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <array>
#include <QtGlobal>

#include "Core/DataModel/JoystickBinding.h"

namespace UI {

inline constexpr int kRumbleMaxMs           = 2000;
inline constexpr int kRumbleMinIntervalMs   = 50;
inline constexpr int kTestRumbleMs          = 300;
inline constexpr double kTestRumbleStrength = 0.75;

/**
 * @brief What became of a request to rumble a joystick.
 */
enum class JoystickRumbleVerdict {
  Sent,
  ControlOff,
  NoJoystick,
  TooSoon
};

/**
 * @brief The limits on a rumble a command asks for (spec 0149 R16): how strong, how long, and
 *        how often per joystick, so a script that asks on every frame cannot flood a pad. It
 *        takes the time as an argument and knows no joystick library, so the numbers are
 *        tested without a device. GUI thread only.
 */
class JoystickRumbleLimiter {
public:
  JoystickRumbleLimiter() : m_sent(), m_until()
  {
    m_sent.fill(-kRumbleMinIntervalMs);
    m_until.fill(0);
  }

  /**
   * @brief A strength inside what a motor takes; anything that is not a number is silence.
   */
  [[nodiscard]] static double strength(const double asked)
  {
    return qBound(0.0, qIsFinite(asked) ? asked : 0.0, 1.0);
  }

  /**
   * @brief A time no longer than the longest rumble one request may start.
   */
  [[nodiscard]] static int duration(const int askedMs) { return qBound(0, askedMs, kRumbleMaxMs); }

  /**
   * @brief True when a request for @p slot may go out at @p nowMs, which it then records. One
   *        that comes sooner than the interval after the last is dropped, never queued. A
   *        request to @p stop is always let through and does not start a new interval, so a
   *        script can end a rumble it has just started.
   */
  [[nodiscard]] bool admit(const int slot,
                           const qint64 nowMs,
                           const int durationMs,
                           const bool stop = false)
  {
    if (slot < 0 || slot > DataModel::kMaxJoystickSlot)
      return false;

    const auto i = static_cast<size_t>(slot);
    if (stop) {
      m_until[i] = 0;
      return true;
    }

    if (nowMs - m_sent[i] < kRumbleMinIntervalMs)
      return false;

    m_sent[i]  = nowMs;
    m_until[i] = nowMs + durationMs;
    return true;
  }

  /**
   * @brief True while the last rumble sent to @p slot is still playing at @p nowMs.
   */
  [[nodiscard]] bool playing(const int slot, const qint64 nowMs) const
  {
    if (slot < 0 || slot > DataModel::kMaxJoystickSlot)
      return false;

    return nowMs < m_until[static_cast<size_t>(slot)];
  }

  /**
   * @brief Forgets that anything is playing, once it has been stopped.
   */
  void stopped() { m_until.fill(0); }

private:
  std::array<qint64, DataModel::kMaxJoystickSlot + 1> m_sent;
  std::array<qint64, DataModel::kMaxJoystickSlot + 1> m_until;
};

}  // namespace UI

/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include "Core/DataModel/Frame.h"

namespace Widgets {
namespace Output {

/**
 * @brief What something other than QML may do to the dashboard's output controls (spec 0140):
 *        what an operator's hand can do, and nothing else. No device or transmit script is
 *        reachable through it, so a caller inherits admission, pacing and the license gate.
 *        Controls are addressed by position, stable only until the dashboard changes.
 */
class ControlPort {
public:
  virtual ~ControlPort() = default;

  [[nodiscard]] virtual int controlCount() const                                  = 0;
  [[nodiscard]] virtual const DataModel::OutputWidget& controlConfig(int i) const = 0;
  [[nodiscard]] virtual double controlValue(int i) const                          = 0;
  [[nodiscard]] virtual bool controlLatched(int i) const                          = 0;

  virtual void setControlValue(int i, double value) = 0;
  virtual void setControlLatched(int i, bool on)    = 0;
  virtual void clickControl(int i)                  = 0;
  virtual void flushControl(int i)                  = 0;
};

}  // namespace Output
}  // namespace Widgets

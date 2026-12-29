/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QHash>
#include <QSet>
#include <QStringList>

#include "UI/Widgets/Output/ControlPort.h"

namespace UI {

/**
 * @brief Turns joystick input into operator actions on the dashboard's output controls (spec
 *        0140). It knows no joystick library and no control class: input arrives as slot
 *        numbers, and it acts only through the control port, so it cannot reach a device.
 *        Disarmed, it records input and changes nothing. GUI thread only.
 */
class JoystickRouter {
public:
  explicit JoystickRouter(Widgets::Output::ControlPort& port);

  [[nodiscard]] bool armed() const noexcept;
  [[nodiscard]] bool wantsTick() const;
  [[nodiscard]] QStringList slotLost(int slot);

  void setArmed(bool armed);
  void restBound();
  void setSlotLayout(int slot, DataModel::JoystickLayout layout);
  void axisMoved(int slot, int axis, double value);
  void buttonChanged(int slot, int button, bool pressed);
  void hatChanged(int slot, int hat, int angle);
  void tick(double dtSeconds);
  void controlLeaving(int groupId, int widgetId);

private:
  [[nodiscard]] bool restControl(int i);
  [[nodiscard]] bool drives(const DataModel::JoystickBinding& b) const;
  [[nodiscard]] double reading(const DataModel::JoystickBinding& b, double raw) const;
  void applyPress(int i, bool pressed);

private:
  Widgets::Output::ControlPort& m_port;
  bool m_armed;
  QHash<int, double> m_axes;
  QHash<int, int> m_hats;
  QHash<int, DataModel::JoystickLayout> m_layouts;
  QSet<int> m_bipolar;
  QHash<quint64, double> m_driven;
  QHash<quint64, double> m_rates;
  QSet<quint64> m_held;
};

}  // namespace UI

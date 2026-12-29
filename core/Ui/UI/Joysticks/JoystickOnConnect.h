/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QHash>
#include <QSettings>
#include <QString>
#include <vector>

namespace UI {

/**
 * @brief A joystick that is switched on and sits in a slot the project's bindings name.
 */
struct JoystickSeat {
  int slot;
  QString identity;
  QString name;
};

/**
 * @brief Everything the decision reads, gathered by the caller: the project's setting, the
 *        license, whether any control is bound, and the seats in slot order.
 */
struct JoystickOnConnectState {
  bool enabled;
  bool licensed;
  bool bound;
  std::vector<JoystickSeat> seats;
};

/**
 * @brief What to do about Joystick Control. The three Ask verdicts each name one message box.
 */
enum class JoystickOnConnectVerdict {
  Off,
  On,
  AskFirstTime,
  AskDifferent,
  TurnOff,
  AskSwapped
};

/**
 * @brief A verdict, and for the ones that name a joystick, which one. @c restoring is set when
 *        the link came back by itself: On then means the controls go to rest first, and Off
 *        that the user is told control was left off.
 */
struct JoystickOnConnectDecision {
  JoystickOnConnectVerdict verdict;
  int slot;
  bool restoring;
  QString name;
  QString previous;
};

/**
 * @brief The line the Joysticks window shows under its switch.
 */
enum class JoystickOnConnectNote {
  None,
  Confirmed,
  Waiting,
  NothingPlugged
};

/**
 * @brief Decides whether Joystick Control turns on by itself (spec 0149), and remembers per
 *        project and per computer which joystick the user turned it on with. Plain data in, a
 *        verdict out: it knows no joystick library, control, license or singleton, so every
 *        rule is tested on fakes. GUI thread only.
 */
class JoystickOnConnect {
public:
  explicit JoystickOnConnect(QSettings& settings);

  [[nodiscard]] static QString identity(bool standard, const QString& guid, const QString& name);

  [[nodiscard]] JoystickOnConnectNote note(const JoystickOnConnectState& state) const;
  [[nodiscard]] JoystickOnConnectDecision linkOpened(const JoystickOnConnectState& state);
  [[nodiscard]] JoystickOnConnectDecision joystickArrived(const JoystickOnConnectState& state,
                                                          const JoystickSeat& seat);

  void setProjectPath(const QString& path);
  void connectRequested(bool byUser);
  void requestAbandoned();
  void linkClosed(bool controlWasOn, bool closeRequested);
  void confirm(const JoystickOnConnectState& state);

private:
  struct Record {
    QString confirmed;
    QString name;
    QString asked;
  };

  enum class Request {
    None,
    User,
    Remote
  };

  [[nodiscard]] Record record(int slot) const;
  [[nodiscard]] const JoystickSeat* unconfirmed(const JoystickOnConnectState& state) const;
  void store(int slot, const Record& record);

private:
  QSettings& m_settings;
  QString m_projectKey;
  Request m_request;
  bool m_restore;
  QHash<int, Record> m_memory;
};

}  // namespace UI

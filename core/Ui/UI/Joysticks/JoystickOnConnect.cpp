/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include "UI/Joysticks/JoystickOnConnect.h"

#include <QCryptographicHash>
#include <QDir>

#include "Core/DataModel/JoystickBinding.h"
#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Keys
//--------------------------------------------------------------------------------------------------

static constexpr int kMaxSlot = DataModel::kMaxJoystickSlot;

/**
 * @brief The settings group one slot's record lives in, under the project's own key.
 */
[[nodiscard]] static QString slotGroup(const QString& projectKey, const int slot)
{
  SS_ASSERT_LOG(!projectKey.isEmpty());
  SS_ASSERT_LOG(slot >= 0 && slot <= kMaxSlot);
  return QStringLiteral("Joysticks/OnConnect/%1/%2/").arg(projectKey, QString::number(slot));
}

/**
 * @brief A decision that names no joystick.
 */
[[nodiscard]] static UI::JoystickOnConnectDecision plain(const UI::JoystickOnConnectVerdict verdict,
                                                         const bool restoring)
{
  return {verdict, -1, restoring, QString(), QString()};
}

//--------------------------------------------------------------------------------------------------
// Construction
//--------------------------------------------------------------------------------------------------

/**
 * @brief Keeps its records in @p settings, which the owner also keeps its slots in.
 */
UI::JoystickOnConnect::JoystickOnConnect(QSettings& settings)
  : m_settings(settings), m_request(Request::None), m_restore(false)
{}

/**
 * @brief What makes two joysticks the same one (spec 0149 R7). A standard gamepad is its name,
 *        which survives a change from Bluetooth to a cable; any other device is the library's
 *        identifier for its model and connection, or its name when it reports none. The prefix
 *        keeps a gamepad from ever matching a device of the other kind.
 */
QString UI::JoystickOnConnect::identity(const bool standard,
                                        const QString& guid,
                                        const QString& name)
{
  if (standard)
    return QStringLiteral("standard:") + name;

  return QStringLiteral("device:") + (guid.isEmpty() ? name : guid);
}

//--------------------------------------------------------------------------------------------------
// Project
//--------------------------------------------------------------------------------------------------

/**
 * @brief Names the project the records belong to. A project with no file keeps them in memory
 *        until another project takes its place; a pending request or restore belongs to the
 *        project that was open and is dropped.
 */
void UI::JoystickOnConnect::setProjectPath(const QString& path)
{
  QString key;
  if (!path.isEmpty()) {
    const auto clean = QDir::cleanPath(path).toUtf8();
    key = QString::fromLatin1(QCryptographicHash::hash(clean, QCryptographicHash::Sha1).toHex());
  }

  if (key == m_projectKey && !key.isEmpty())
    return;

  m_projectKey = key;
  m_request    = Request::None;
  m_restore    = false;
  m_memory.clear();
}

//--------------------------------------------------------------------------------------------------
// Requests
//--------------------------------------------------------------------------------------------------

/**
 * @brief A connect was asked for. Only one the user asked for in the window may turn control
 *        on; either kind ends a restore that was waiting for the link to come back.
 */
void UI::JoystickOnConnect::connectRequested(const bool byUser)
{
  m_request = byUser ? Request::User : Request::Remote;
  m_restore = false;
}

/**
 * @brief The attempt ended without a connection, so a driver that connects later by itself
 *        does not inherit the request.
 */
void UI::JoystickOnConnect::requestAbandoned()
{
  m_request = Request::None;
}

/**
 * @brief The link closed. Control comes back with the link only when it was on and nobody
 *        asked for the close (spec 0149 R12).
 */
void UI::JoystickOnConnect::linkClosed(const bool controlWasOn, const bool closeRequested)
{
  m_request = Request::None;
  m_restore = controlWasOn && !closeRequested;
}

//--------------------------------------------------------------------------------------------------
// Decisions
//--------------------------------------------------------------------------------------------------

/**
 * @brief The link is up: decides once, and uses up the request or the restore behind it. A
 *        message box is asked for at most once per joystick, and never when the link came back
 *        by itself.
 */
UI::JoystickOnConnectDecision UI::JoystickOnConnect::linkOpened(const JoystickOnConnectState& state)
{
  const bool restoring = m_request == Request::None && m_restore;
  const bool asked     = m_request == Request::User;
  m_request            = Request::None;
  m_restore            = false;

  if (!asked && !restoring)
    return plain(JoystickOnConnectVerdict::Off, false);

  if (!state.enabled || !state.licensed || !state.bound || state.seats.empty())
    return plain(JoystickOnConnectVerdict::Off, restoring && state.enabled);

  const auto* seat = unconfirmed(state);
  if (!seat)
    return plain(JoystickOnConnectVerdict::On, restoring);

  auto known = record(seat->slot);
  if (restoring || known.asked == seat->identity)
    return plain(JoystickOnConnectVerdict::Off, restoring);

  known.asked = seat->identity;
  store(seat->slot, known);

  const auto verdict = known.confirmed.isEmpty() ? JoystickOnConnectVerdict::AskFirstTime
                                                 : JoystickOnConnectVerdict::AskDifferent;
  return {verdict, seat->slot, false, seat->name, known.name};
}

/**
 * @brief A joystick took a bound slot while control is on (spec 0149 R10). One that is not the
 *        confirmed one turns control off, with a message box the first time it is seen.
 */
UI::JoystickOnConnectDecision UI::JoystickOnConnect::joystickArrived(
  const JoystickOnConnectState& state, const JoystickSeat& seat)
{
  SS_ASSERT(seat.slot >= 0 && seat.slot <= kMaxSlot,
            return plain(JoystickOnConnectVerdict::Off, false));

  auto known = record(seat.slot);
  if (!state.enabled || known.confirmed == seat.identity)
    return plain(JoystickOnConnectVerdict::Off, false);

  if (known.asked == seat.identity)
    return plain(JoystickOnConnectVerdict::TurnOff, false);

  known.asked = seat.identity;
  store(seat.slot, known);
  return {JoystickOnConnectVerdict::AskSwapped, seat.slot, false, seat.name, known.name};
}

/**
 * @brief The user turned control on by hand: every seat becomes the confirmed joystick of its
 *        slot. Nothing is recorded for a project without the setting, so a confirmation never
 *        waits from a time the user had not seen it (spec 0149 R6).
 */
void UI::JoystickOnConnect::confirm(const JoystickOnConnectState& state)
{
  if (!state.enabled)
    return;

  for (const auto& seat : state.seats) {
    auto known      = record(seat.slot);
    known.confirmed = seat.identity;
    known.name      = seat.name;
    store(seat.slot, known);
  }
}

/**
 * @brief Which line the Joysticks window shows under its switch.
 */
UI::JoystickOnConnectNote UI::JoystickOnConnect::note(const JoystickOnConnectState& state) const
{
  if (!state.enabled || !state.bound)
    return JoystickOnConnectNote::None;

  if (state.seats.empty())
    return JoystickOnConnectNote::NothingPlugged;

  return unconfirmed(state) ? JoystickOnConnectNote::Waiting : JoystickOnConnectNote::Confirmed;
}

//--------------------------------------------------------------------------------------------------
// Records
//--------------------------------------------------------------------------------------------------

/**
 * @brief The first seat, in the order given, whose joystick is not its slot's confirmed one.
 */
const UI::JoystickSeat* UI::JoystickOnConnect::unconfirmed(
  const JoystickOnConnectState& state) const
{
  for (const auto& seat : state.seats)
    if (record(seat.slot).confirmed != seat.identity)
      return &seat;

  return nullptr;
}

/**
 * @brief Reads one slot's record: from memory for a project with no file, else from settings.
 */
UI::JoystickOnConnect::Record UI::JoystickOnConnect::record(const int slot) const
{
  SS_ASSERT(slot >= 0 && slot <= kMaxSlot, return Record());

  if (m_projectKey.isEmpty())
    return m_memory.value(slot);

  const auto group = slotGroup(m_projectKey, slot);
  return {m_settings.value(group + QStringLiteral("confirmed")).toString(),
          m_settings.value(group + QStringLiteral("name")).toString(),
          m_settings.value(group + QStringLiteral("asked")).toString()};
}

/**
 * @brief Writes one slot's record where record() reads it.
 */
void UI::JoystickOnConnect::store(const int slot, const Record& record)
{
  SS_ASSERT(slot >= 0 && slot <= kMaxSlot, return);

  if (m_projectKey.isEmpty()) {
    m_memory.insert(slot, record);
    return;
  }

  const auto group = slotGroup(m_projectKey, slot);
  m_settings.setValue(group + QStringLiteral("confirmed"), record.confirmed);
  m_settings.setValue(group + QStringLiteral("name"), record.name);
  m_settings.setValue(group + QStringLiteral("asked"), record.asked);
}

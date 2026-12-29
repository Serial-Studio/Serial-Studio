/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020-2026 Alex Spataru <https://aspatru.com>
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#include <QSettings>
#include <QTemporaryDir>
#include <QTest>

#include "UI/Joysticks/JoystickOnConnect.h"

//--------------------------------------------------------------------------------------------------
// Fixtures
//--------------------------------------------------------------------------------------------------

using namespace UI;
using Verdict = JoystickOnConnectVerdict;
using Note    = JoystickOnConnectNote;

static const QString kProject = QStringLiteral("/projects/game.ssproj");

/**
 * @brief A standard gamepad in @p slot, named @p name.
 */
[[nodiscard]] static JoystickSeat pad(const int slot, const QString& name)
{
  return {slot, JoystickOnConnect::identity(true, QStringLiteral("0500"), name), name};
}

/**
 * @brief A device that is not a standard gamepad, known by its identifier.
 */
[[nodiscard]] static JoystickSeat stick(const int slot, const QString& guid, const QString& name)
{
  return {slot, JoystickOnConnect::identity(false, guid, name), name};
}

/**
 * @brief A licensed project with the setting on, bound controls, and these seats.
 */
[[nodiscard]] static JoystickOnConnectState ready(std::vector<JoystickSeat> seats)
{
  return {true, true, true, std::move(seats)};
}

/**
 * @brief The decision rules of spec 0149, on a settings file in a temporary directory: no
 *        joystick, license or application singleton is involved.
 */
class JoystickOnConnectTests : public QObject {
  Q_OBJECT

private slots:
  void init();
  void identityFollowsNameForGamepads();
  void connectDecidesEveryRow();
  void firstTimeThenConfirmedTurnsOn();
  void differentJoystickNamesBoth();
  void boxIsAskedOncePerJoystick();
  void lowestSlotIsNamed();
  void onlyTheUsersRequestDecides();
  void abandonedRequestIsForgotten();
  void droppedLinkRestoresFromRest();
  void requestedCloseDoesNotRestore();
  void restoreNeverAsks();
  void confirmNeedsTheSetting();
  void recordsArePerProject();
  void projectWithoutFileStaysInMemory();
  void arrivingJoystickTurnsControlOff();
  void noteFollowsTheRecords();

private:
  [[nodiscard]] QString settingsPath() const;

  QTemporaryDir m_dir;
};

/**
 * @brief Each case starts from an empty settings file.
 */
void JoystickOnConnectTests::init()
{
  QVERIFY(m_dir.isValid());
  QSettings settings(settingsPath(), QSettings::IniFormat);
  settings.clear();
}

QString JoystickOnConnectTests::settingsPath() const
{
  return m_dir.filePath(QStringLiteral("joysticks.ini"));
}

//--------------------------------------------------------------------------------------------------
// Identity (R7)
//--------------------------------------------------------------------------------------------------

/**
 * @brief A gamepad is its name on any connection; any other device is its identifier; the two
 *        kinds never match each other.
 */
void JoystickOnConnectTests::identityFollowsNameForGamepads()
{
  const auto name = QStringLiteral("8BitDo Ultimate 2");
  QCOMPARE(JoystickOnConnect::identity(true, QStringLiteral("0500"), name),
           JoystickOnConnect::identity(true, QStringLiteral("0300"), name));
  QVERIFY(JoystickOnConnect::identity(true, QStringLiteral("0500"), name)
          != JoystickOnConnect::identity(true, QStringLiteral("0500"), QStringLiteral("Xbox")));

  QCOMPARE(JoystickOnConnect::identity(false, QStringLiteral("aa"), QStringLiteral("T.16000M")),
           JoystickOnConnect::identity(false, QStringLiteral("aa"), QStringLiteral("other")));
  QVERIFY(JoystickOnConnect::identity(false, QStringLiteral("aa"), name)
          != JoystickOnConnect::identity(false, QStringLiteral("bb"), name));
  QCOMPARE(JoystickOnConnect::identity(false, QString(), name),
           JoystickOnConnect::identity(false, QString(), name));
  QVERIFY(JoystickOnConnect::identity(true, name, name)
          != JoystickOnConnect::identity(false, name, name));
}

//--------------------------------------------------------------------------------------------------
// The connect decision (R3, R8, R9)
//--------------------------------------------------------------------------------------------------

/**
 * @brief The silent rows of the table: no setting, no license, no binding, nothing plugged in.
 */
void JoystickOnConnectTests::connectDecidesEveryRow()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto seat                                  = pad(0, QStringLiteral("Pad"));
  const std::vector<JoystickOnConnectState> silent = {
    {false,  true,  true, {seat}},
    { true, false,  true, {seat}},
    { true,  true, false, {seat}},
    { true,  true,  true,     {}},
  };

  for (const auto& state : silent) {
    decision.connectRequested(true);
    const auto result = decision.linkOpened(state);
    QCOMPARE(result.verdict, Verdict::Off);
    QVERIFY(!result.restoring);
  }
}

/**
 * @brief The first connect asks, turning control on by hand confirms, and the next connect
 *        turns it on with nothing asked.
 */
void JoystickOnConnectTests::firstTimeThenConfirmedTurnsOn()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  decision.connectRequested(true);
  const auto first = decision.linkOpened(state);
  QCOMPARE(first.verdict, Verdict::AskFirstTime);
  QCOMPARE(first.slot, 0);
  QCOMPARE(first.name, QStringLiteral("Pad"));

  decision.confirm(state);
  decision.connectRequested(true);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::On);
}

/**
 * @brief Another joystick in a confirmed slot is named together with the one it replaced.
 */
void JoystickOnConnectTests::differentJoystickNamesBoth()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);
  decision.confirm(ready({pad(0, QStringLiteral("Mine"))}));

  decision.connectRequested(true);
  const auto result = decision.linkOpened(ready({pad(0, QStringLiteral("Theirs"))}));
  QCOMPARE(result.verdict, Verdict::AskDifferent);
  QCOMPARE(result.name, QStringLiteral("Theirs"));
  QCOMPARE(result.previous, QStringLiteral("Mine"));

  decision.connectRequested(true);
  const auto other =
    decision.linkOpened(ready({stick(0, QStringLiteral("aa"), QStringLiteral("Mine"))}));
  QCOMPARE(other.verdict, Verdict::AskDifferent);
}

/**
 * @brief A joystick the box was shown for is not asked about again, by this instance or by one
 *        started later on the same settings (AC5).
 */
void JoystickOnConnectTests::boxIsAskedOncePerJoystick()
{
  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  {
    QSettings settings(settingsPath(), QSettings::IniFormat);
    JoystickOnConnect decision(settings);
    decision.setProjectPath(kProject);
    decision.connectRequested(true);
    QCOMPARE(decision.linkOpened(state).verdict, Verdict::AskFirstTime);
    decision.connectRequested(true);
    QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);
  }

  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect later(settings);
  later.setProjectPath(kProject);
  later.connectRequested(true);
  QCOMPARE(later.linkOpened(state).verdict, Verdict::Off);
}

/**
 * @brief With two unconfirmed joysticks the first seat given, the lowest slot, is the one named.
 */
void JoystickOnConnectTests::lowestSlotIsNamed()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  decision.connectRequested(true);
  const auto result =
    decision.linkOpened(ready({pad(1, QStringLiteral("One")), pad(3, QStringLiteral("Three"))}));
  QCOMPARE(result.verdict, Verdict::AskFirstTime);
  QCOMPARE(result.slot, 1);
}

//--------------------------------------------------------------------------------------------------
// Requests (R4, R5)
//--------------------------------------------------------------------------------------------------

/**
 * @brief One request, one decision: a second link-up with no request decides nothing, and a
 *        request that was not the user's never turns control on.
 */
void JoystickOnConnectTests::onlyTheUsersRequestDecides()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  decision.confirm(state);

  decision.connectRequested(true);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::On);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);

  decision.connectRequested(false);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);
}

/**
 * @brief A request whose attempt failed is not inherited by a link that opens later by itself.
 */
void JoystickOnConnectTests::abandonedRequestIsForgotten()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  decision.confirm(state);
  decision.connectRequested(true);
  decision.requestAbandoned();
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);
}

//--------------------------------------------------------------------------------------------------
// A link that comes back by itself (R12)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Control that was on when the link dropped comes back with it, flagged so the controls
 *        go to rest first, and only once.
 */
void JoystickOnConnectTests::droppedLinkRestoresFromRest()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  decision.confirm(state);
  decision.linkClosed(true, false);

  const auto result = decision.linkOpened(state);
  QCOMPARE(result.verdict, Verdict::On);
  QVERIFY(result.restoring);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);
}

/**
 * @brief The user's own disconnect, control that was off, and a new request from an API client
 *        each end the restore.
 */
void JoystickOnConnectTests::requestedCloseDoesNotRestore()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  decision.confirm(state);

  decision.linkClosed(true, true);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);

  decision.linkClosed(false, false);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);

  decision.linkClosed(true, false);
  decision.connectRequested(false);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::Off);
}

/**
 * @brief A restore with a joystick that is not the confirmed one leaves control off, says so,
 *        and shows no box: nobody is known to be at the computer.
 */
void JoystickOnConnectTests::restoreNeverAsks()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);
  decision.confirm(ready({pad(0, QStringLiteral("Mine"))}));

  decision.linkClosed(true, false);
  const auto result = decision.linkOpened(ready({pad(0, QStringLiteral("Theirs"))}));
  QCOMPARE(result.verdict, Verdict::Off);
  QVERIFY(result.restoring);

  decision.connectRequested(true);
  QCOMPARE(decision.linkOpened(ready({pad(0, QStringLiteral("Theirs"))})).verdict,
           Verdict::AskDifferent);
}

//--------------------------------------------------------------------------------------------------
// Confirmations (R6)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Turning control on in a project without the setting records nothing.
 */
void JoystickOnConnectTests::confirmNeedsTheSetting()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  auto state    = ready({pad(0, QStringLiteral("Pad"))});
  state.enabled = false;
  decision.confirm(state);

  state.enabled = true;
  decision.connectRequested(true);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::AskFirstTime);
}

/**
 * @brief A confirmation is read back by a later instance for the same project file, and is not
 *        seen by another project.
 */
void JoystickOnConnectTests::recordsArePerProject()
{
  const auto state = ready({pad(2, QStringLiteral("Pad"))});
  {
    QSettings settings(settingsPath(), QSettings::IniFormat);
    JoystickOnConnect decision(settings);
    decision.setProjectPath(kProject);
    decision.confirm(state);
  }

  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect later(settings);
  later.setProjectPath(QStringLiteral("/projects/../projects/game.ssproj"));
  later.connectRequested(true);
  QCOMPARE(later.linkOpened(state).verdict, Verdict::On);

  later.setProjectPath(QStringLiteral("/projects/robot.ssproj"));
  later.connectRequested(true);
  QCOMPARE(later.linkOpened(state).verdict, Verdict::AskFirstTime);
}

/**
 * @brief A project with no file is confirmed for the run only: nothing reaches the settings.
 */
void JoystickOnConnectTests::projectWithoutFileStaysInMemory()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(QString());

  const auto state = ready({pad(0, QStringLiteral("Pad"))});
  decision.confirm(state);
  decision.connectRequested(true);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::On);
  QVERIFY(settings.allKeys().isEmpty());

  decision.setProjectPath(kProject);
  decision.setProjectPath(QString());
  decision.connectRequested(true);
  QCOMPARE(decision.linkOpened(state).verdict, Verdict::AskFirstTime);
}

//--------------------------------------------------------------------------------------------------
// A joystick plugged in while control is on (R10)
//--------------------------------------------------------------------------------------------------

/**
 * @brief The confirmed joystick coming back changes nothing; another one turns control off,
 *        with a box the first time; a project without the setting is left alone.
 */
void JoystickOnConnectTests::arrivingJoystickTurnsControlOff()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  const auto mine   = pad(0, QStringLiteral("Mine"));
  const auto theirs = pad(0, QStringLiteral("Theirs"));
  auto state        = ready({mine});
  decision.confirm(state);

  QCOMPARE(decision.joystickArrived(state, mine).verdict, Verdict::Off);

  const auto swapped = decision.joystickArrived(state, theirs);
  QCOMPARE(swapped.verdict, Verdict::AskSwapped);
  QCOMPARE(swapped.name, QStringLiteral("Theirs"));
  QCOMPARE(swapped.previous, QStringLiteral("Mine"));
  QCOMPARE(decision.joystickArrived(state, theirs).verdict, Verdict::TurnOff);

  state.enabled = false;
  QCOMPARE(decision.joystickArrived(state, pad(0, QStringLiteral("Third"))).verdict, Verdict::Off);
}

//--------------------------------------------------------------------------------------------------
// The window's note (R13)
//--------------------------------------------------------------------------------------------------

/**
 * @brief Nothing without the setting or a binding; otherwise what the next connect waits for.
 */
void JoystickOnConnectTests::noteFollowsTheRecords()
{
  QSettings settings(settingsPath(), QSettings::IniFormat);
  JoystickOnConnect decision(settings);
  decision.setProjectPath(kProject);

  auto state = ready({pad(0, QStringLiteral("Pad"))});
  QCOMPARE(decision.note(state), Note::Waiting);
  decision.confirm(state);
  QCOMPARE(decision.note(state), Note::Confirmed);
  QCOMPARE(decision.note(ready({})), Note::NothingPlugged);

  state.enabled = false;
  QCOMPARE(decision.note(state), Note::None);
  state.enabled = true;
  state.bound   = false;
  QCOMPARE(decision.note(state), Note::None);
}

QTEST_APPLESS_MAIN(JoystickOnConnectTests)

#include "tst_joystick_on_connect.moc"

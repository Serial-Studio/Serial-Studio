/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2026 Alex Spataru
 *
 * This file is licensed under the Serial Studio Commercial License.
 *
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#ifdef BUILD_COMMERCIAL

#  include "ApiHandlers/JoysticksHandler.h"

#  include <cmath>
#  include <QJsonArray>

#  include "API/CommandRegistry.h"
#  include "Core/License.h"
#  include "Core/SerialStudio.h"
#  include "UI/Joysticks/JoystickRumble.h"
#  include "UI/Joysticks/Joysticks.h"

//--------------------------------------------------------------------------------------------------
// Local helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief One property of the command's schema.
 */
[[nodiscard]] static QJsonObject property(const QString& type, const QString& description)
{
  return QJsonObject{
    {       QStringLiteral("type"),        type},
    {QStringLiteral("description"), description}
  };
}

/**
 * @brief The reply to a request that was understood: what was used, and whether it went out.
 */
[[nodiscard]] static QJsonObject reply(const bool sent,
                                       const int slot,
                                       const double strength,
                                       const int durationMs)
{
  return QJsonObject{
    {      QStringLiteral("sent"),       sent},
    {      QStringLiteral("slot"),       slot},
    {  QStringLiteral("strength"),   strength},
    {QStringLiteral("durationMs"), durationMs}
  };
}

//--------------------------------------------------------------------------------------------------
// Command registration
//--------------------------------------------------------------------------------------------------

/**
 * @brief Register all joysticks.* commands with the command registry.
 */
void API::Handlers::JoysticksHandler::registerCommands()
{
  auto& registry = CommandRegistry::instance();

  QJsonObject props;
  props[QStringLiteral("slot")] = property(
    QStringLiteral("integer"),
    QStringLiteral("Which joystick, as a binding's slot stores it: 0 is Joystick 1 (default 0)"));
  props[QStringLiteral("strength")] =
    property(QStringLiteral("number"), QStringLiteral("0 to 1; 0 stops the rumble"));
  props[QStringLiteral("durationMs")] =
    property(QStringLiteral("integer"), QStringLiteral("How long, in milliseconds; at most 2000"));

  QJsonObject schema;
  schema[QStringLiteral("type")]       = QStringLiteral("object");
  schema[QStringLiteral("properties")] = props;
  schema[QStringLiteral("required")] =
    QJsonArray{QStringLiteral("strength"), QStringLiteral("durationMs")};

  registry.registerCommand(
    QStringLiteral("joysticks.rumble"),
    QStringLiteral("Rumble a joystick while Joystick Control is on (params: slot?, strength, "
                   "durationMs)"),
    schema,
    &rumble);
}

//--------------------------------------------------------------------------------------------------
// Command handlers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Rumbles the joystick in a slot. Arguments are checked first, then the license, then
 *        the module's own rules; a request dropped for coming too soon is a success that says
 *        it was not sent, so a script that asks on every frame does not log failures.
 */
API::CommandResponse API::Handlers::JoysticksHandler::rumble(const QString& id,
                                                             const QJsonObject& params)
{
  const auto strength_value = params.value(QStringLiteral("strength"));
  const auto duration_value = params.value(QStringLiteral("durationMs"));
  if (strength_value.isUndefined())
    return CommandResponse::makeError(
      id, ErrorCode::MissingParam, QStringLiteral("Missing required parameter: strength"));

  if (duration_value.isUndefined())
    return CommandResponse::makeError(
      id, ErrorCode::MissingParam, QStringLiteral("Missing required parameter: durationMs"));

  if (!strength_value.isDouble() || !duration_value.isDouble())
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("strength and durationMs must be numbers"));

  const double slot_asked = SerialStudio::toDouble(params.value(QStringLiteral("slot")), 0.0);
  const double asked_ms   = SerialStudio::toDouble(duration_value);
  if (slot_asked < 0 || slot_asked > DataModel::kMaxJoystickSlot
      || slot_asked != std::floor(slot_asked))
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("slot must be a whole number from 0 to 15"));

  if (!(asked_ms > 0))
    return CommandResponse::makeError(
      id, ErrorCode::InvalidParam, QStringLiteral("durationMs must be above 0"));

  if (!Core::License::activated())
    return CommandResponse::makeError(
      id,
      ErrorCode::OperationFailed,
      QStringLiteral("Joystick rumble requires an active license or trial"));

  const int slot     = static_cast<int>(slot_asked);
  const int duration = qMax(1,
                            UI::JoystickRumbleLimiter::duration(static_cast<int>(
                              qMin(asked_ms, static_cast<double>(UI::kRumbleMaxMs)))));
  const double strength =
    UI::JoystickRumbleLimiter::strength(SerialStudio::toDouble(strength_value));

  const auto verdict = UI::Joysticks::instance().rumble(slot, strength, duration);
  if (verdict == UI::JoystickRumbleVerdict::ControlOff)
    return CommandResponse::makeError(
      id,
      ErrorCode::OperationFailed,
      QStringLiteral("Joystick Control is off. Turn it on before rumbling a joystick."));

  if (verdict == UI::JoystickRumbleVerdict::NoJoystick)
    return CommandResponse::makeError(
      id,
      ErrorCode::OperationFailed,
      QStringLiteral("No joystick is plugged in as Joystick %1, or it is switched off in the "
                     "Joysticks window.")
        .arg(slot + 1));

  auto result = reply(verdict == UI::JoystickRumbleVerdict::Sent, slot, strength, duration);
  if (verdict == UI::JoystickRumbleVerdict::TooSoon)
    result[QStringLiteral("reason")] =
      QStringLiteral("Not sent: too soon after the last rumble on this joystick.");

  return CommandResponse::makeSuccess(id, result);
}

#endif  // BUILD_COMMERCIAL

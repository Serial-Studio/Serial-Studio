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

#pragma once

#ifdef BUILD_COMMERCIAL

#  include "Core/Api/CommandProtocol.h"

namespace API {
namespace Handlers {

/**
 * @brief Registers the API commands that reach a joystick itself (spec 0149). None of them
 *        turns Joystick Control on.
 */
class JoysticksHandler {
public:
  static void registerCommands();

private:
  static CommandResponse rumble(const QString& id, const QJsonObject& params);
};

}  // namespace Handlers
}  // namespace API

#endif  // BUILD_COMMERCIAL

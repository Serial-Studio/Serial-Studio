/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include "Core/Api/CommandProtocol.h"

namespace Misc {
class FramePacing;
}  // namespace Misc

namespace API::Handlers {
/**
 * @brief Handler for dashboard configuration commands.
 */
class DashboardHandler {
public:
  static void registerCommands();
  static void bindFramePacing(const Misc::FramePacing* pacing) noexcept;

private:
  static void registerModeAndFpsCommands();
  static void registerTimeRangeCommands();
  static void registerWidgetDisplayCommands();
  static void registerQueryCommands();

  static CommandResponse setOperationMode(const QString& id, const QJsonObject& params);
  static CommandResponse getOperationMode(const QString& id, const QJsonObject& params);
  static CommandResponse setFPS(const QString& id, const QJsonObject& params);
  static CommandResponse getFPS(const QString& id, const QJsonObject& params);
  static CommandResponse setTimeRange(const QString& id, const QJsonObject& params);
  static CommandResponse getTimeRange(const QString& id, const QJsonObject& params);
  static CommandResponse setWidgetTitle(const QString& id, const QJsonObject& params);
  static CommandResponse getWidgetTitles(const QString& id, const QJsonObject& params);
  static CommandResponse setWidgetFreezeTitle(const QString& id, const QJsonObject& params);
  static CommandResponse getStatus(const QString& id, const QJsonObject& params);
  static CommandResponse getData(const QString& id, const QJsonObject& params);
  static CommandResponse tailFrames(const QString& id, const QJsonObject& params);
  static CommandResponse reprocess(const QString& id, const QJsonObject& params);
  static CommandResponse tick(const QString& id, const QJsonObject& params);
};

}  // namespace API::Handlers

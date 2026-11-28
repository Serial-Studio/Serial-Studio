/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2026 Alex Spataru <https://aspatru.com>
 *
 * This file is part of the proprietary feature set of Serial Studio
 * and is licensed under the Serial Studio Commercial License.
 *
 * Redistribution, modification, or use of this file in any form
 * is permitted only under the terms of a valid commercial license
 * obtained from the author.
 *
 * This file may NOT be used in any build distributed under the
 * GNU General Public License (GPL) unless explicitly authorized
 * by a separate commercial agreement.
 *
 * For license terms, see:
 * https://github.com/Serial-Studio/Serial-Studio/blob/master/LICENSE.md
 *
 * SPDX-License-Identifier: LicenseRef-SerialStudio-Commercial
 */

#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>
#include <QUrl>

namespace Licensing::PolarApi {

/**
 * @brief What a Polar license reply means for the key (spec 0129). Unknown is "Polar does not hold
 *        this key or this device", which sends the question to Lemon Squeezy; Unavailable is an
 *        outage and never a verdict on the key.
 */
enum class Verdict {
  Valid,
  Rejected,
  Unknown,
  Unavailable,
};

[[nodiscard]] QUrl endpoint(const QString& action);
[[nodiscard]] QByteArray validateBody(const QString& key, const QString& activationId);
[[nodiscard]] QByteArray activateBody(const QString& key, const QString& label);
[[nodiscard]] QByteArray deactivateBody(const QString& key, const QString& activationId);

[[nodiscard]] Verdict classify(int httpStatus, const QByteArray& body);
[[nodiscard]] QString detail(const QByteArray& body);

[[nodiscard]] QJsonObject normalized(const QJsonObject& licenseKey, const QJsonObject& activation);
[[nodiscard]] QByteArray validationDocument(const QByteArray& body);
[[nodiscard]] QByteArray activationDocument(const QByteArray& body);
[[nodiscard]] QByteArray deactivationDocument();
[[nodiscard]] QByteArray errorDocument(const QString& reason);

[[nodiscard]] bool isPolar(const QJsonObject& document);
[[nodiscard]] bool belongsToStore(const QJsonObject& document);
[[nodiscard]] QString activationLabel(const QByteArray& body);
[[nodiscard]] QString activationId(const QByteArray& body);

}  // namespace Licensing::PolarApi

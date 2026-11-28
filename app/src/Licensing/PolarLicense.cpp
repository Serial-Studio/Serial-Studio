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

#include "Licensing/PolarLicense.h"

#include <QJsonDocument>

//--------------------------------------------------------------------------------------------------
// Official Serial Studio organization on Polar
//--------------------------------------------------------------------------------------------------

static const QString kOrganizationId = QStringLiteral("87bbbd8e-30c7-4367-ad23-22a16d3266ae");

//--------------------------------------------------------------------------------------------------
// Requests
//--------------------------------------------------------------------------------------------------

/**
 * @brief The unauthenticated customer-portal license endpoint for @p action: validate, activate or
 *        deactivate. The license key is the only credential a public client holds.
 */
QUrl Licensing::PolarApi::endpoint(const QString& action)
{
  return QUrl(QStringLiteral("https://api.polar.sh/v1/customer-portal/license-keys/") + action);
}

/**
 * @brief Body of a validate request; an empty @p activationId asks about the key alone, because
 *        Polar rejects a request whose activation is not a UUID it holds.
 */
QByteArray Licensing::PolarApi::validateBody(const QString& key, const QString& activationId)
{
  QJsonObject body;
  body.insert(QStringLiteral("key"), key);
  body.insert(QStringLiteral("organization_id"), kOrganizationId);
  if (!activationId.isEmpty())
    body.insert(QStringLiteral("activation_id"), activationId);

  return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

/**
 * @brief Body of an activate request; @p label is the machine fingerprint, which is what binds the
 *        seat to this device on every later validation.
 */
QByteArray Licensing::PolarApi::activateBody(const QString& key, const QString& label)
{
  QJsonObject body;
  body.insert(QStringLiteral("key"), key);
  body.insert(QStringLiteral("organization_id"), kOrganizationId);
  body.insert(QStringLiteral("label"), label);
  return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

/**
 * @brief Body of a deactivate request for one device's seat.
 */
QByteArray Licensing::PolarApi::deactivateBody(const QString& key, const QString& activationId)
{
  QJsonObject body;
  body.insert(QStringLiteral("key"), key);
  body.insert(QStringLiteral("organization_id"), kOrganizationId);
  body.insert(QStringLiteral("activation_id"), activationId);
  return QJsonDocument(body).toJson(QJsonDocument::Compact);
}

//--------------------------------------------------------------------------------------------------
// Reply classification
//--------------------------------------------------------------------------------------------------

/**
 * @brief The `detail` string of a Polar error body; empty when it is absent or structured, as it
 *        is for a request Polar could not parse.
 */
QString Licensing::PolarApi::detail(const QByteArray& body)
{
  return QJsonDocument::fromJson(body).object().value(QStringLiteral("detail")).toString();
}

/**
 * @brief Maps a Polar reply to a verdict. A 403 and the two 404 details Polar documents for a key
 *        it holds but no longer honours are final; every other 404 and a 422 mean the key or the
 *        device is not on Polar, and anything else is an outage that must not cost a license.
 */
Licensing::PolarApi::Verdict Licensing::PolarApi::classify(const int httpStatus,
                                                           const QByteArray& body)
{
  if (httpStatus == 200 || httpStatus == 204)
    return Verdict::Valid;

  if (httpStatus == 403)
    return Verdict::Rejected;

  if (httpStatus == 422)
    return Verdict::Unknown;

  if (httpStatus != 404)
    return Verdict::Unavailable;

  const auto reason = detail(body);
  if (reason == QStringLiteral("License key is no longer active.")
      || reason == QStringLiteral("License key has expired."))
    return Verdict::Rejected;

  return Verdict::Unknown;
}

//--------------------------------------------------------------------------------------------------
// Normalized documents
//--------------------------------------------------------------------------------------------------

/**
 * @brief Rewrites a Polar license key and one of its activations into the document shape the
 *        licensing rule chain and the encrypted cache already read, marked with its provider. The
 *        null `error` is load-bearing: the chain reads an absent one as a failure. Seat usage is
 *        left out because Polar does not report it to a public client.
 */
QJsonObject Licensing::PolarApi::normalized(const QJsonObject& licenseKey,
                                            const QJsonObject& activation)
{
  const auto customer = licenseKey.value(QStringLiteral("customer")).toObject();
  const auto status   = licenseKey.value(QStringLiteral("status")).toString();
  const bool granted  = (status == QStringLiteral("granted"));

  QJsonObject key;
  key.insert(QStringLiteral("status"), granted ? QStringLiteral("active") : status);
  key.insert(QStringLiteral("expires_at"), licenseKey.value(QStringLiteral("expires_at")));
  if (licenseKey.value(QStringLiteral("limit_activations")).isDouble())
    key.insert(QStringLiteral("activation_limit"),
               licenseKey.value(QStringLiteral("limit_activations")));

  QJsonObject instance;
  instance.insert(QStringLiteral("id"), activation.value(QStringLiteral("id")));
  instance.insert(QStringLiteral("name"), activation.value(QStringLiteral("label")));
  instance.insert(QStringLiteral("created_at"), activation.value(QStringLiteral("created_at")));

  QJsonObject meta;
  meta.insert(QStringLiteral("organization_id"),
              licenseKey.value(QStringLiteral("organization_id")));
  meta.insert(QStringLiteral("benefit_id"), licenseKey.value(QStringLiteral("benefit_id")));
  meta.insert(QStringLiteral("variant_name"), QStringLiteral("Pro"));
  meta.insert(QStringLiteral("customer_name"), customer.value(QStringLiteral("name")));
  meta.insert(QStringLiteral("customer_email"), customer.value(QStringLiteral("email")));

  QJsonObject document;
  document.insert(QStringLiteral("provider"), QStringLiteral("polar"));
  document.insert(QStringLiteral("error"), QJsonValue());
  document.insert(QStringLiteral("valid"), granted);
  document.insert(QStringLiteral("activated"),
                  granted && !activation.value(QStringLiteral("id")).toString().isEmpty());
  document.insert(QStringLiteral("license_key"), key);
  document.insert(QStringLiteral("instance"), instance);
  document.insert(QStringLiteral("meta"), meta);
  return document;
}

/**
 * @brief Normalized document for a validate reply, whose root is the license key and whose
 *        `activation` is the device asked about.
 */
QByteArray Licensing::PolarApi::validationDocument(const QByteArray& body)
{
  const auto key = QJsonDocument::fromJson(body).object();
  const auto doc = normalized(key, key.value(QStringLiteral("activation")).toObject());
  return QJsonDocument(doc).toJson(QJsonDocument::Compact);
}

/**
 * @brief Normalized document for an activate reply, whose root is the new activation and whose
 *        `license_key` is the key it belongs to.
 */
QByteArray Licensing::PolarApi::activationDocument(const QByteArray& body)
{
  const auto activation = QJsonDocument::fromJson(body).object();
  const auto doc =
    normalized(activation.value(QStringLiteral("license_key")).toObject(), activation);
  return QJsonDocument(doc).toJson(QJsonDocument::Compact);
}

/**
 * @brief Document standing for Polar's empty 204 on a released seat, in the shape the deactivation
 *        reader expects.
 */
QByteArray Licensing::PolarApi::deactivationDocument()
{
  QJsonObject meta;
  meta.insert(QStringLiteral("organization_id"), kOrganizationId);

  QJsonObject document;
  document.insert(QStringLiteral("provider"), QStringLiteral("polar"));
  document.insert(QStringLiteral("error"), QJsonValue());
  document.insert(QStringLiteral("deactivated"), true);
  document.insert(QStringLiteral("meta"), meta);
  return QJsonDocument(document).toJson(QJsonDocument::Compact);
}

/**
 * @brief Document carrying a refusal through the rule chain's existing `error` branch.
 */
QByteArray Licensing::PolarApi::errorDocument(const QString& reason)
{
  QJsonObject document;
  document.insert(QStringLiteral("provider"), QStringLiteral("polar"));
  document.insert(QStringLiteral("error"),
                  reason.isEmpty() ? QStringLiteral("License key is no longer active.") : reason);
  return QJsonDocument(document).toJson(QJsonDocument::Compact);
}

//--------------------------------------------------------------------------------------------------
// Document queries
//--------------------------------------------------------------------------------------------------

/**
 * @brief Whether a normalized or cached document came from Polar.
 */
bool Licensing::PolarApi::isPolar(const QJsonObject& document)
{
  return document.value(QStringLiteral("provider")).toString() == QStringLiteral("polar");
}

/**
 * @brief Whether a Polar document names the Serial Studio organization: the request already scopes
 *        the key to it, and the reply is checked so another seller's key cannot unlock the app.
 */
bool Licensing::PolarApi::belongsToStore(const QJsonObject& document)
{
  const auto meta = document.value(QStringLiteral("meta")).toObject();
  return isPolar(document)
      && meta.value(QStringLiteral("organization_id")).toString() == kOrganizationId;
}

/**
 * @brief The label of the activation a validate reply matched; empty when it matched none.
 */
QString Licensing::PolarApi::activationLabel(const QByteArray& body)
{
  const auto key = QJsonDocument::fromJson(body).object();
  return key.value(QStringLiteral("activation"))
    .toObject()
    .value(QStringLiteral("label"))
    .toString();
}

/**
 * @brief The id of the activation an activate reply created.
 */
QString Licensing::PolarApi::activationId(const QByteArray& body)
{
  return QJsonDocument::fromJson(body).object().value(QStringLiteral("id")).toString();
}

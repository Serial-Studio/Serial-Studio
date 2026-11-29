/*
 * Serial Studio - https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru <https://aspatru.com>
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

#include "Licensing/Polar.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QNetworkReply>

#include "Core/AppInfo.h"
#include "Core/Licensing/CommercialToken.h"
#include "Licensing/MachineID.h"
#include "Licensing/MonotonicClock.h"
#include "Licensing/OfflineLicense.h"
#include "Licensing/PolarLicense.h"
#include "Licensing/Trial.h"
#include "Misc/Utilities.h"

//--------------------------------------------------------------------------------------------------
// Define official Serial Studio store ID & product ID
//--------------------------------------------------------------------------------------------------

static constexpr quint64 STORE_ID = 170454;
static constexpr quint64 PRDCT_ID = 496241;

/**
 * @brief Whether a license document names the official store: the Serial Studio organization for a
 *        Polar document, the store and product ids for a Lemon Squeezy one.
 */
static bool fromOfficialStore(const QJsonObject& json)
{
  if (Licensing::PolarApi::isPolar(json))
    return Licensing::PolarApi::belongsToStore(json);

  const auto meta = json.value("meta").toObject();
  return meta.value("store_id").toInteger() == STORE_ID
      && meta.value("product_id").toInteger() == PRDCT_ID;
}

/**
 * @brief This device's fingerprint: the label of its seat on either provider.
 */
static QString machineFingerprint()
{
  static auto& machineId = Licensing::MachineID::instance();
  return machineId.machineId();
}

//--------------------------------------------------------------------------------------------------
// Constructor & singleton access functions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructor for the Polar licensing handler.
 */
Licensing::Polar::Polar()
  : m_busy(false)
  , m_seatLimit(-1)
  , m_seatUsage(-1)
  , m_activated(false)
  , m_appName(APP_NAME)
  , m_silentValidation(true)
  , m_revalidatingCache(false)
  , m_requestPending(false)
  , m_lastNotifiedEntitled(false)
  , m_gracePeriod(0)
{
  static auto& machineId = MachineID::instance();

  m_simpleCrypt.setKey(machineId.machineSpecificKey());
  m_simpleCrypt.setIntegrityProtectionMode(Licensing::SimpleCrypt::ProtectionHash);

  readSettings();
}

/**
 * @brief Provides access to the Polar singleton instance.
 */
Licensing::Polar& Licensing::Polar::instance()
{
  static Polar instance;
  return instance;
}

//--------------------------------------------------------------------------------------------------
// Member access functions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns whether a licensing operation is currently running.
 */
bool Licensing::Polar::busy() const
{
  return m_busy;
}

/**
 * @brief Returns the total number of allowed device activations.
 */
int Licensing::Polar::seatLimit() const
{
  return m_seatLimit;
}

/**
 * @brief Returns the number of devices currently activated.
 */
int Licensing::Polar::seatUsage() const
{
  return m_seatUsage;
}

/**
 * @brief Returns true when Pro is active via an online license or an imported
 * offline certificate; the single "is Pro activated" check used app-wide.
 */
bool Licensing::Polar::isActivated() const
{
  static auto& offlineLicense = OfflineLicense::instance();
  return m_activated || offlineLicense.isActivated();
}

/**
 * @brief Returns true only for an online (Polar) activation, ignoring offline.
 */
bool Licensing::Polar::isOnlineActivated() const noexcept
{
  return m_activated;
}

/**
 * @brief Checks if the stored license key is valid in format.
 */
bool Licensing::Polar::canActivate() const
{
  return m_license.length() >= 36 && m_license.length() <= 128;
}

/**
 * @brief Returns the application name.
 */
const QString& Licensing::Polar::appName() const
{
  return m_appName;
}

/**
 * @brief Returns the license key currently stored.
 */
const QString& Licensing::Polar::license() const
{
  return m_license;
}

/**
 * @brief Returns the id of this device's activation on the provider that holds the key.
 */
const QString& Licensing::Polar::instanceId() const
{
  return m_instanceId;
}

/**
 * @brief Returns the variant name of the purchased license.
 */
const QString& Licensing::Polar::variantName() const
{
  return m_variantName;
}

/**
 * @brief Returns the machine-specific instance name.
 */
const QString& Licensing::Polar::instanceName() const
{
  return m_instanceName;
}

/**
 * @brief Returns the customer name as registered during purchase.
 */
const QString& Licensing::Polar::customerName() const
{
  return m_customerName;
}

/**
 * @brief Returns the customer's email address tied to the license.
 */
const QString& Licensing::Polar::customerEmail() const
{
  return m_customerEmail;
}

/**
 * @brief Returns the full licensing metadata received from the server.
 */
const QJsonObject& Licensing::Polar::licensingData() const
{
  return m_licensingData;
}

//--------------------------------------------------------------------------------------------------
// Public slots
//--------------------------------------------------------------------------------------------------

/**
 * @brief Opens the Serial Studio Pro checkout through the website's stable /buy address, so a
 *        store change never strands a released build on a dead link.
 */
void Licensing::Polar::buy()
{
  auto url = QStringLiteral("https://serial-studio.com/buy");
  QDesktopServices::openUrl(QUrl(url));
}

/**
 * @brief Activates the license key: Polar first, Lemon Squeezy only when Polar does not hold the
 *        key (spec 0129). A refusal from Polar is final and an outage is reported as one, so a key
 *        revoked on Polar cannot be activated through the old provider.
 */
void Licensing::Polar::activate()
{
  if (!canActivate()) {
    Q_EMIT requestFinished(false, tr("The license key format is not valid."));
    return;
  }

  if (busy()) {
    Q_EMIT requestFinished(false, tr("Another licensing request is already running."));
    return;
  }

  m_busy           = true;
  m_requestPending = true;
  Q_EMIT busyChanged();

  const auto body = PolarApi::activateBody(license(), machineFingerprint());
  post(PolarApi::endpoint(QStringLiteral("activate")),
       body,
       [this](const int status, const auto& data) {
         switch (PolarApi::classify(status, data)) {
           case PolarApi::Verdict::Valid:
             readActivationResponse(PolarApi::activationDocument(data));
             break;
           case PolarApi::Verdict::Rejected:
             readActivationResponse(PolarApi::errorDocument(PolarApi::detail(data)));
             break;
           case PolarApi::Verdict::Unknown:
             activateOnLegacyStore();
             break;
           case PolarApi::Verdict::Unavailable:
             readActivationResponse(QByteArray());
             break;
         }
       });
}

/**
 * @brief Activates a key Polar does not hold against the Lemon Squeezy API.
 */
void Licensing::Polar::activateOnLegacyStore()
{
  QJsonObject payload;
  payload.insert("license_key", license());
  payload.insert("instance_name", machineFingerprint());

  const auto url  = QUrl("https://api.lemonsqueezy.com/v1/licenses/activate");
  const auto body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
  post(url, body, [this](const int status, const QByteArray& data) {
    readActivationResponse(status >= 200 && status < 300 ? data : QByteArray());
  });
}

/**
 * @brief Validates the current license key and this device's activation, Polar first.
 */
void Licensing::Polar::validate()
{
  if (!canActivate())
    return;

  if (busy())
    return;

  m_busy = true;
  Q_EMIT busyChanged();
  validateOnPolar(!instanceId().isEmpty());
}

/**
 * @brief Asks Polar about the key. Unknown with an activation is asked again without one, which
 *        tells a key Polar does not hold (Lemon Squeezy answers) from a device Polar does not
 *        hold; that device, and one whose stored activation carries another machine's label, takes
 *        its own seat instead of being trusted.
 */
void Licensing::Polar::validateOnPolar(const bool withActivation)
{
  const auto body = PolarApi::validateBody(license(), withActivation ? instanceId() : QString());
  post(PolarApi::endpoint(QStringLiteral("validate")),
       body,
       [this, withActivation](const int status, const QByteArray& data) {
         const auto verdict = PolarApi::classify(status, data);
         const bool ownSeat = PolarApi::activationLabel(data) == machineFingerprint();

         if (verdict == PolarApi::Verdict::Unavailable)
           finishValidation(QByteArray());
         else if (verdict == PolarApi::Verdict::Rejected)
           finishValidation(PolarApi::errorDocument(PolarApi::detail(data)));
         else if (verdict == PolarApi::Verdict::Unknown && withActivation)
           validateOnPolar(false);
         else if (verdict == PolarApi::Verdict::Unknown)
           validateOnLegacyStore();
         else if (ownSeat || instanceId().isEmpty())
           finishValidation(PolarApi::validationDocument(data));
         else
           activateDeviceOnPolar();
       });
}

/**
 * @brief Takes a Polar seat for a device that holds a valid key but no Polar activation of its
 *        own: one activated on Lemon Squeezy after the key moved. A full key is a refusal the
 *        customer resolves in the portal; an outage leaves the cached license to its grace period.
 */
void Licensing::Polar::activateDeviceOnPolar()
{
  const auto body = PolarApi::activateBody(license(), machineFingerprint());
  post(PolarApi::endpoint(QStringLiteral("activate")),
       body,
       [this](const int status, const auto& data) {
         const auto verdict = PolarApi::classify(status, data);
         if (verdict == PolarApi::Verdict::Rejected) {
           finishValidation(PolarApi::errorDocument(PolarApi::detail(data)));
           return;
         }

         if (verdict != PolarApi::Verdict::Valid) {
           finishValidation(QByteArray());
           return;
         }

         m_instanceId = PolarApi::activationId(data);
         finishValidation(PolarApi::activationDocument(data));
       });
}

/**
 * @brief Validates a key Polar does not hold against the Lemon Squeezy API.
 */
void Licensing::Polar::validateOnLegacyStore()
{
  QJsonObject payload;
  payload.insert("license_key", license());
  payload.insert("instance_id", instanceId());

  const auto url  = QUrl("https://api.lemonsqueezy.com/v1/licenses/validate");
  const auto body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
  post(url, body, [this](const int status, const QByteArray& data) {
    finishValidation(status >= 200 && status < 300 ? data : QByteArray());
  });
}

/**
 * @brief Applies a validation verdict from either provider and stores it; a silent startup
 *        re-check writes only a confirmed activation, so a failure cannot touch the stored blob.
 */
void Licensing::Polar::finishValidation(const QByteArray& data)
{
  readValidationResponse(data, false);

  const bool silent   = m_revalidatingCache;
  m_revalidatingCache = false;
  if (!silent || m_activated)
    writeSettings();
}

/**
 * @brief Startup re-check of a stored license: runs even when the cached restore was rejected
 *        (that is exactly the state a live verdict must resolve), but marks the attempt silent
 *        so a failure can neither box the user nor touch the stored blob. Only a confirmed
 *        activation writes anything back.
 */
void Licensing::Polar::revalidateCachedLicense()
{
  if (!canActivate() || isOnlineActivated())
    return;

  m_revalidatingCache = true;
  validate();
  if (!busy())
    m_revalidatingCache = false;
}

/**
 * @brief Returns true when a validation failure is a live server verdict the app may act on:
 *        a cached restore and a silent startup re-check must never clear stored state, or a
 *        transient rejection permanently destroys a valid license (spec 0042).
 */
bool Licensing::Polar::liveVerdict(const bool cachedResponse) const
{
  return !cachedResponse && !m_revalidatingCache;
}

/**
 * @brief Deactivates the license on this machine; an offline certificate routes
 * to OfflineLicense::deactivate() so the UI, CLI, and API share one entry point. The seat is
 * released on the provider that holds it: on Polar a 204 frees it and a 404 says it is not held.
 */
void Licensing::Polar::deactivate()
{
  static auto& offlineLicense = OfflineLicense::instance();
  if (offlineLicense.isActivated()) {
    offlineLicense.deactivate();
    Q_EMIT requestFinished(!offlineLicense.isActivated(),
                           offlineLicense.isActivated()
                             ? tr("The offline certificate was kept on this device.")
                             : QString());
    return;
  }

  if (!isOnlineActivated()) {
    Q_EMIT requestFinished(false, tr("No online license is active on this device."));
    return;
  }

  if (busy()) {
    Q_EMIT requestFinished(false, tr("Another licensing request is already running."));
    return;
  }

  m_busy           = true;
  m_requestPending = true;
  Q_EMIT busyChanged();

  if (!PolarApi::isPolar(m_licensingData)) {
    deactivateOnLegacyStore();
    return;
  }

  const auto body = PolarApi::deactivateBody(license(), instanceId());
  post(
    PolarApi::endpoint(QStringLiteral("deactivate")), body, [this](const int status, const auto&) {
      const bool released = (status == 204 || status == 404);
      readDeactivationResponse(released ? PolarApi::deactivationDocument() : QByteArray());
      writeSettings();
    });
}

/**
 * @brief Releases a seat held on Lemon Squeezy.
 */
void Licensing::Polar::deactivateOnLegacyStore()
{
  QJsonObject payload;
  payload.insert("license_key", license());
  payload.insert("instance_id", instanceId());

  const auto url  = QUrl("https://api.lemonsqueezy.com/v1/licenses/deactivate");
  const auto body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
  post(url, body, [this](const int status, const QByteArray& data) {
    readDeactivationResponse(status >= 200 && status < 300 ? data : QByteArray());
    writeSettings();
  });
}

/**
 * @brief Posts a JSON body and hands the HTTP status and reply body to @p done; a transport
 *        failure arrives as status 0. Each provider gets the media type it documents, and Polar
 *        the API version this client was written against. Only a transport or server failure is
 *        logged: a 4xx is an answer, and Polar's 404 for a key it does not hold is routine.
 */
void Licensing::Polar::post(const QUrl& url, const QByteArray& body, ReplyHandler done)
{
  const bool polar = (url.host() == QStringLiteral("api.polar.sh"));
  const auto mime =
    polar ? QByteArrayLiteral("application/json") : QByteArrayLiteral("application/vnd.api+json");

  QNetworkRequest req(url);
  req.setTransferTimeout(15 * 1000);
  req.setHeader(QNetworkRequest::ContentTypeHeader, mime);
  req.setRawHeader("Accept", mime);
  if (polar)
    req.setRawHeader("Polar-Version", "2026-10");

  auto* reply = m_manager.post(req, body);
  connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)]() {
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto data  = reply->readAll();
    if (status == 0 || status >= 500)
      qWarning() << "[Licensing] Request to" << reply->url().host()
                 << "failed:" << reply->errorString();

    reply->deleteLater();
    done(status, data);
  });
}

/**
 * @brief Opens the customer portal through the website's stable /portal address.
 */
void Licensing::Polar::openCustomerPortal()
{
  auto url = QStringLiteral("https://serial-studio.com/portal");
  QDesktopServices::openUrl(QUrl(url));
}

/**
 * @brief Emits activatedChanged() only when the commercial token's validity actually flipped
 *        since the last notification. Every entitlement mutation funnels here: consumers like
 *        ConnectionManager::rebuildDevices() tear down and reopen live devices on this signal,
 *        so a redundant emission put connected hardware into an unstoppable reconnect loop.
 */
void Licensing::Polar::notifyEntitlementMaybeChanged()
{
  const bool entitled = CommercialToken::current().isValid();
  if (m_lastNotifiedEntitled == entitled)
    return;

  m_lastNotifiedEntitled = entitled;
  Q_EMIT activatedChanged();
}

/**
 * @brief Reports the verdict of the activate/deactivate request in flight, exactly once. The CLI
 *        waits on this rather than on activatedChanged, which by design stays silent when the
 *        entitlement did not actually change -- a rejected key therefore never flipped it and the
 *        command hung until its own timeout (K1).
 */
void Licensing::Polar::finishRequest(const bool ok, const QString& reason)
{
  if (!m_requestPending)
    return;

  m_requestPending = false;
  if (m_busy) {
    m_busy = false;
    Q_EMIT busyChanged();
  }

  Q_EMIT requestFinished(ok, reason);
}

/**
 * @brief Updates the license key stored locally.
 */
void Licensing::Polar::setLicense(const QString& license)
{
  const auto simplified = license.simplified();
  if (m_license == simplified)
    return;

  m_license = simplified;
  Q_EMIT licenseChanged();
}

//--------------------------------------------------------------------------------------------------
// Private slots
//--------------------------------------------------------------------------------------------------

/**
 * @brief Loads and decrypts cached licensing data from QSettings; the offline
 * grace period is recomputed from the last check, with monotonicNow() flooring
 * the clock so rewinding the system time cannot extend it.
 */
void Licensing::Polar::readSettings()
{
  m_settings.beginGroup("licensing");
  auto license = m_settings.value("license", "").toString();
  auto data    = m_settings.value("data", "").toString();
  auto dt      = m_settings.value("lastCheck", "").toString();
  m_settings.endGroup();

  if (data.isEmpty() || license.isEmpty())
    return;

  m_license          = m_simpleCrypt.decryptToString(license);
  auto decryptedData = m_simpleCrypt.decryptToByteArray(data);

  m_gracePeriod = 0;
  if (!dt.isEmpty()) {
    auto dateTime  = m_simpleCrypt.decryptToString(dt);
    auto currentDt = monotonicNow();
    auto lastCheck = QDateTime::fromString(dateTime, Qt::RFC2822Date);
    if (lastCheck.isValid() && lastCheck < currentDt)
      m_gracePeriod = qMax(0, 30 - lastCheck.daysTo(currentDt));
  }

  readValidationResponse(decryptedData, true);
  Q_EMIT licenseChanged();
}

/**
 * @brief Encrypts and writes the current license key and metadata to QSettings.
 */
void Licensing::Polar::writeSettings()
{
  auto json = QJsonDocument(m_licensingData).toJson(QJsonDocument::Compact);

  if (m_licensingData.isEmpty() && canActivate())
    return;

  if (!json.isEmpty() && canActivate()) {
    m_settings.beginGroup("licensing");
    m_settings.setValue("license", m_simpleCrypt.encryptToString(m_license));
    m_settings.setValue("data", m_simpleCrypt.encryptToString(json));
    m_settings.endGroup();
  }

  else {
    m_settings.beginGroup("licensing");
    m_settings.setValue("data", "");
    m_settings.setValue("license", "");
    m_settings.setValue("lastCheck", "");
    m_settings.endGroup();
  }
}

/**
 * @brief Returns now floored at the highest wall-clock ever observed (anti clock-rewind).
 */
QDateTime Licensing::Polar::monotonicNow()
{
  return MonotonicClock::now();
}

/**
 * @brief Clears in-memory licensing state and optionally the stored license key;
 * the on-disk blob is only rewritten when persist is set, so a failed cache
 * restore cannot erase a license a later live verdict could still confirm. The
 * token slot is shared with Trial, which re-claims it before the emissions below.
 */
void Licensing::Polar::clearLicenseCache(const bool clearLicense, const bool persist)
{
  m_busy           = false;
  m_seatLimit      = -1;
  m_seatUsage      = -1;
  m_instanceId     = "";
  m_variantName    = "";
  m_instanceName   = "";
  m_customerName   = "";
  m_activated      = false;
  m_customerEmail  = "";
  m_appName        = APP_NAME;
  m_activationDate = QDateTime();
  m_licensingData  = QJsonObject();
  CommercialToken::clearCurrent();
  Trial::reassertTokenIfEntitled();
  qApp->setApplicationDisplayName(appName());

  if (clearLicense) {
    m_license = "";
    Q_EMIT licenseChanged();
  }

  Q_EMIT busyChanged();
  Q_EMIT licenseDataChanged();
  notifyEntitlementMaybeChanged();

  if (persist)
    writeSettings();
}

//--------------------------------------------------------------------------------------------------
// Polar response parsing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Handles the empty-response branch of license validation: warn, decay grace. A failed
 *        cache restore clears in-memory state only; the on-disk blob survives for a later
 *        live verdict.
 */
void Licensing::Polar::handleEmptyValidationResponse(const bool cachedResponse)
{
  qWarning() << "Activation server unreachable. License validation failed.";

  if (m_gracePeriod <= 0) {
    qWarning() << "Grace period expired. Clearing cached license.";
    clearLicenseCache(false, liveVerdict(cachedResponse));
  }

  else {
    qWarning() << "You have" << m_gracePeriod << "day(s) remaining in your grace period.";
  }

  m_busy = false;
  Q_EMIT busyChanged();
  finishRequest(false, tr("The activation server could not be reached."));
}

/**
 * @brief Runs the validation rule chain on a parsed JSON object; returns false on any failure.
 */
bool Licensing::Polar::checkValidationRules(const QJsonObject& json, const bool cachedResponse)
{
  const auto error      = json.value("error");
  const auto meta       = json.value("meta").toObject();
  const auto valid      = json.value("valid").toBool(false);
  const auto instance   = json.value("instance").toObject();
  const auto licenseKey = json.value("license_key").toObject();

  const auto instanceId    = instance.value("id").toString();
  const auto instanceName  = instance.value("name").toString();
  const auto licenseStatus = licenseKey.value("status").toString();

  const bool live = liveVerdict(cachedResponse);

  if (!error.isNull() && !error.toString().simplified().isEmpty()) {
    qWarning() << "[Licensing] Validation error:" << error.toString();
    if (live)
      Misc::Utilities::postMessageBox(
        tr("There was an issue validating your license."), error.toString(), QMessageBox::Critical);

    clearLicenseCache(false, live);
    finishRequest(false, error.toString());
    return false;
  }

  bool ok  = true;
  ok      &= json.contains("meta");
  ok      &= json.contains("instance");
  ok      &= PolarApi::isPolar(json) || (meta.contains("store_id") && meta.contains("product_id"));
  if (!ok)
    return false;

  if (!fromOfficialStore(json)) {
    qWarning() << "[Licensing] Store ID or Product ID mismatch";
    if (live)
      Misc::Utilities::postMessageBox(
        tr("The license key you provided does not belong to Serial Studio."),
        tr("Please double-check that you purchased your license from the official "
           "Serial Studio store."),
        QMessageBox::Critical);

    clearLicenseCache(false, live);
    finishRequest(false, tr("This license key does not belong to Serial Studio."));
    return false;
  }

  static auto& machineId = MachineID::instance();
  if (instanceName != machineId.machineId()) {
    qWarning() << "[Licensing] Machine ID mismatch";
    if (live)
      Misc::Utilities::postMessageBox(tr("This license key was activated on a different device."),
                                      tr("Deactivate it there first or contact support for help."),
                                      QMessageBox::Critical);

    clearLicenseCache(false, live);
    finishRequest(false, tr("This license key is activated on a different device."));
    return false;
  }

  if (licenseStatus != "active") {
    qWarning() << "[Licensing] License status is not active:" << licenseStatus;
    if (live)
      Misc::Utilities::postMessageBox(
        tr("This license is not currently active."),
        tr("It may have expired or been deactivated (status: %1).").arg(licenseStatus),
        QMessageBox::Warning);

    clearLicenseCache(false, live);
    finishRequest(false, tr("The license is not active (status: %1).").arg(licenseStatus));
    return false;
  }

  if (instanceId.isEmpty()) {
    qWarning() << "[Licensing] Activation response missing instance ID";
    if (live)
      Misc::Utilities::postMessageBox(tr("Something went wrong on the server."),
                                      tr("No activation ID was returned."),
                                      QMessageBox::Critical);

    clearLicenseCache(false, live);
    finishRequest(false, tr("The server returned no activation ID."));
    return false;
  }

  if (!valid) {
    qWarning() << "[Licensing] Validation failed";
    if (live)
      Misc::Utilities::postMessageBox(tr("Could not validate your license at this time."),
                                      tr("Try again later."),
                                      QMessageBox::Warning);

    clearLicenseCache(false, live);
    finishRequest(false, tr("The server could not validate this license."));
    return false;
  }

  return true;
}

/**
 * @brief Updates m_appName from the variant name. Legacy variant strings that do not follow the
 *        "Edition - Term" pattern, or that already embed the product name, fall back to plain
 *        APP_NAME instead of garbling the window title (entitlement never depends on this).
 */
void Licensing::Polar::updateAppNameFromVariant(const QString& variantName)
{
  m_appName = APP_NAME;

  const auto list = variantName.split("-");
  if (list.count() < 2)
    return;

  const auto first = list.first().simplified();
  const auto last  = list.last().simplified();
  if (first.compare(QStringLiteral("Pro"), Qt::CaseInsensitive) == 0 && !last.isEmpty())
    m_appName = tr("%1 (%2)").arg(APP_NAME, last);
  else if (!first.isEmpty() && !first.contains(QStringLiteral(APP_NAME), Qt::CaseInsensitive))
    m_appName = tr("%1 %2").arg(APP_NAME, first);
}

/**
 * @brief Persists fresh license fields, installs the commercial token, and notifies QML.
 *        A server-validated license IS the entitlement: deriving the tier from the variant
 *        string once turned a valid legacy key into an invalid token, so names only label
 *        the token and an empty one falls back instead of failing the seal.
 */
void Licensing::Polar::applyValidatedLicense(const QJsonObject& json, const bool cachedResponse)
{
  const auto meta       = json.value("meta").toObject();
  const auto instance   = json.value("instance").toObject();
  const auto licenseKey = json.value("license_key").toObject();

  m_activated      = true;
  m_licensingData  = json;
  m_instanceId     = instance.value("id").toString();
  m_variantName    = meta.value("variant_name").toString();
  m_instanceName   = instance.value("name").toString();
  m_seatLimit      = licenseKey.value("activation_limit").toInt(-1);
  m_seatUsage      = licenseKey.value("activation_usage").toInt(-1);
  m_customerName   = meta.value("customer_name").toString();
  m_customerEmail  = meta.value("customer_email").toString();
  m_activationDate = instance.value("created_at").toVariant().toDateTime();

  updateAppNameFromVariant(m_variantName);

  static auto& machineId = MachineID::instance();

  CommercialToken token;
  token.setVariantName(m_variantName.isEmpty() ? QStringLiteral(APP_NAME) : m_variantName);
  token.setInstanceName(m_instanceName.isEmpty() ? machineId.machineId() : m_instanceName);
  token.setGraceDaysRemaining(cachedResponse ? m_gracePeriod : 30);
  token.setFeatureTier(FeatureTier::Pro);
  token.seal();
  CommercialToken::setCurrent(token);

  m_busy = false;
  Q_EMIT busyChanged();
  Q_EMIT licenseDataChanged();

  if (!cachedResponse) {
    const auto dt = QDateTime::currentDateTime().toString(Qt::RFC2822Date);
    m_settings.beginGroup("licensing");
    m_settings.setValue("lastCheck", m_simpleCrypt.encryptToString(dt));
    m_settings.endGroup();
  }

  notifyEntitlementMaybeChanged();
  finishRequest(true);

  if (!m_silentValidation) {
    m_silentValidation = true;
    Misc::Utilities::postMessageBox(
      tr("Your license has been successfully activated."),
      tr("Thank you for supporting Serial Studio!\nYou now have access to all premium features."),
      QMessageBox::Information);
  }
}

/**
 * @brief Processes the response from the license validation request.
 */
void Licensing::Polar::readValidationResponse(const QByteArray& data, const bool cachedResponse)
{
  if (data.isEmpty()) {
    handleEmptyValidationResponse(cachedResponse);
    return;
  }

  QJsonParseError parseError;
  const auto doc = QJsonDocument::fromJson(data, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    qWarning() << "[Licensing] JSON parse error" << parseError.errorString();
    clearLicenseCache(false, liveVerdict(cachedResponse));
    finishRequest(false, tr("The server response could not be read."));
    return;
  }

  const auto json = doc.object();
  if (json.isEmpty()) {
    finishRequest(false, tr("The server returned an empty response."));
    return;
  }

  if (!checkValidationRules(json, cachedResponse))
    return;

  applyValidatedLicense(json, cachedResponse);
}

/**
 * @brief Runs the validation rule chain on a parsed activation response.
 */
bool Licensing::Polar::checkActivationRules(const QJsonObject& json)
{
  const auto error      = json.value("error");
  const auto instance   = json.value("instance").toObject();
  const auto licenseKey = json.value("license_key").toObject();
  const auto activated  = json.value("activated").toBool(false);

  const auto instanceId    = instance.value("id").toString();
  const auto instanceName  = instance.value("name").toString();
  const auto licenseStatus = licenseKey.value("status").toString();

  if (!error.isNull()) {
    qWarning() << "[Licensing] Activation error:" << error.toString();
    Misc::Utilities::postMessageBox(
      tr("There was an issue activating your license."), error.toString(), QMessageBox::Critical);
    clearLicenseCache(true);
    finishRequest(false, error.toString());
    return false;
  }

  if (!fromOfficialStore(json)) {
    qWarning() << "[Licensing] Store ID or Product ID mismatch";
    Misc::Utilities::postMessageBox(
      tr("The license key you provided does not belong to Serial Studio."),
      tr("Double-check that you purchased your license from the official Serial Studio store."),
      QMessageBox::Critical);
    clearLicenseCache(true);
    finishRequest(false, tr("This license key does not belong to Serial Studio."));
    return false;
  }

  static auto& machineId = MachineID::instance();
  if (instanceName != machineId.machineId()) {
    qWarning() << "[Licensing] Machine ID mismatch";
    Misc::Utilities::postMessageBox(tr("This license key was activated on a different device."),
                                    tr("Deactivate it there first or contact support for help."),
                                    QMessageBox::Critical);
    clearLicenseCache(true);
    finishRequest(false, tr("This license key is activated on a different device."));
    return false;
  }

  if (licenseStatus != "active") {
    qWarning() << "[Licensing] License status is not active:" << licenseStatus;

    Misc::Utilities::postMessageBox(
      tr("This license is not currently active."),
      tr("It may have expired or been deactivated (status: %1).").arg(licenseStatus),
      QMessageBox::Warning);

    clearLicenseCache(true);
    finishRequest(false, tr("The license is not active (status: %1).").arg(licenseStatus));
    return false;
  }

  if (instanceId.isEmpty()) {
    qWarning() << "[Licensing] Activation response missing instance ID";
    Misc::Utilities::postMessageBox(tr("Something went wrong on the server."),
                                    tr("No activation ID was returned."),
                                    QMessageBox::Critical);
    clearLicenseCache();
    finishRequest(false, tr("The server returned no activation ID."));
    return false;
  }

  if (!activated) {
    qWarning() << "[Licensing] Activation failed";
    Misc::Utilities::postMessageBox(tr("Could not activate your license at this time."),
                                    tr("Try again later."),
                                    QMessageBox::Warning);
    clearLicenseCache();
    finishRequest(false, tr("The server refused to activate this license."));
    return false;
  }

  return true;
}

/**
 * @brief Processes the response from the license activation request.
 */
void Licensing::Polar::readActivationResponse(const QByteArray& data)
{
  if (data.isEmpty()) {
    qWarning() << "[Licensing] Empty activation response";
    clearLicenseCache();
    finishRequest(false, tr("The activation server could not be reached."));
    return;
  }

  QJsonParseError parseError;
  const auto doc = QJsonDocument::fromJson(data, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    qWarning() << "[Licensing] JSON parse error" << parseError.errorString();
    clearLicenseCache();
    finishRequest(false, tr("The server response could not be read."));
    return;
  }

  const auto json = doc.object();
  if (!checkActivationRules(json)) {
    finishRequest(false, tr("The server refused to activate this license."));
    return;
  }

  const auto instanceId = json.value("instance").toObject().value("id").toString();
  QMetaObject::invokeMethod(this, [this, instanceId] {
    m_busy             = false;
    m_instanceId       = instanceId;
    m_silentValidation = false;
    validate();
  });
}

/**
 * @brief Processes the response from the license deactivation request. Only a server-confirmed
 *        `deactivated == true` clears the local cache: clearing it on a refusal told the user the
 *        seat was released while the server still counted it, and the next launch re-activated
 *        from the surviving blob (K1).
 */
void Licensing::Polar::readDeactivationResponse(const QByteArray& data)
{
  if (data.isEmpty()) {
    qWarning() << "[Licensing] Empty deactivation response";
    finishRequest(false, tr("The activation server could not be reached."));
    return;
  }

  QJsonParseError parseError;
  auto doc = QJsonDocument::fromJson(data, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    qWarning() << "[Licensing] JSON parse error" << parseError.errorString();
    finishRequest(false, tr("The server response could not be read."));
    return;
  }

  auto json        = doc.object();
  auto error       = json.value("error");
  auto deactivated = json.value("deactivated").toBool(false);

  if (!error.isNull()) {
    qWarning() << "[Licensing] Deactivation error:" << error.toString();
    Misc::Utilities::postMessageBox(
      tr("There was an issue deactivating your license."), error.toString(), QMessageBox::Critical);
    finishRequest(false, error.toString());
    return;
  }

  if (!fromOfficialStore(json)) {
    qWarning() << "[Licensing] Store ID or Product ID mismatch";
    Misc::Utilities::postMessageBox(
      tr("The license key you provided does not belong to Serial Studio."),
      tr("Double-check that you purchased your license from the official Serial Studio store."),
      QMessageBox::Critical);
    finishRequest(false, tr("This license key does not belong to Serial Studio."));
    return;
  }

  if (!deactivated) {
    qWarning() << "[Licensing] Deactivation failed";
    Misc::Utilities::postMessageBox(tr("Could not deactivate your license at this time."),
                                    tr("Try again later. Your seat is still in use."),
                                    QMessageBox::Warning);
    finishRequest(false, tr("The server did not release this device's seat."));
    return;
  }

  clearLicenseCache(true);
  finishRequest(true);
  Misc::Utilities::postMessageBox(
    tr("Your license has been deactivated."),
    tr("Access to Pro features has been removed.\nThank you again for supporting Serial Studio!"),
    QMessageBox::Information);
}

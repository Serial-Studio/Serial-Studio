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

#include <QJsonDocument>
#include <QTest>

#include "Licensing/PolarLicense.h"

using Licensing::PolarApi::Verdict;

static const QString kOrganization = QStringLiteral("87bbbd8e-30c7-4367-ad23-22a16d3266ae");
static const QString kMachine      = QStringLiteral("bWFjaGluZS1maW5nZXJwcmludA==");
static const QString kActivation   = QStringLiteral("5f0b7c56-1d0a-4c55-9d0e-2b8f6f1f7a11");

/**
 * @brief A validate reply as Polar's 2026-10 schema shapes it, for @p organization and @p status.
 */
static QByteArray validateReply(const QString& organization, const QString& status)
{
  QJsonObject customer;
  customer.insert(QStringLiteral("name"), QStringLiteral("Ada Lovelace"));
  customer.insert(QStringLiteral("email"), QStringLiteral("ada@example.com"));

  QJsonObject activation;
  activation.insert(QStringLiteral("id"), kActivation);
  activation.insert(QStringLiteral("label"), kMachine);
  activation.insert(QStringLiteral("created_at"), QStringLiteral("2026-11-28T10:00:00Z"));

  QJsonObject key;
  key.insert(QStringLiteral("organization_id"), organization);
  key.insert(QStringLiteral("benefit_id"), QStringLiteral("5693c735-28f7-4813-bdf3-6afc24ba97aa"));
  key.insert(QStringLiteral("status"), status);
  key.insert(QStringLiteral("limit_activations"), 3);
  key.insert(QStringLiteral("expires_at"), QJsonValue());
  key.insert(QStringLiteral("customer"), customer);
  key.insert(QStringLiteral("activation"), activation);
  return QJsonDocument(key).toJson(QJsonDocument::Compact);
}

/**
 * @brief Contract of the Polar reply translation (spec 0129): which replies cost a license, which
 *        send the question to Lemon Squeezy, and what the rule chain is handed.
 */
class TstPolarLicense : public QObject {
  Q_OBJECT

private slots:
  void requestsCarryTheOrganization();
  void keyOnlyValidationOmitsTheActivation();
  void successIsValid();
  void notFoundAsksTheOldProvider();
  void revokedAndExpiredAreFinal();
  void activationRefusalIsFinal();
  void outageIsNeverAVerdict();
  void validationDocumentFeedsTheRuleChain();
  void anotherSellersKeyIsNotOurs();
  void revokedKeyIsNotValid();
  void activationDocumentBindsTheNewSeat();
  void unlimitedKeyReportsNoSeatLimit();
  void syntheticDocumentsCarryANullError();
};

/**
 * @brief Every request names the Serial Studio organization, so Polar scopes the key to it.
 */
void TstPolarLicense::requestsCarryTheOrganization()
{
  const auto key   = QStringLiteral("SSPRO-0000");
  const auto check = [&](const QByteArray& body) {
    const auto json = QJsonDocument::fromJson(body).object();
    QCOMPARE(json.value(QStringLiteral("organization_id")).toString(), kOrganization);
    QCOMPARE(json.value(QStringLiteral("key")).toString(), key);
  };

  check(Licensing::PolarApi::validateBody(key, kActivation));
  check(Licensing::PolarApi::activateBody(key, kMachine));
  check(Licensing::PolarApi::deactivateBody(key, kActivation));

  const auto activate = QJsonDocument::fromJson(Licensing::PolarApi::activateBody(key, kMachine));
  QCOMPARE(activate.object().value(QStringLiteral("label")).toString(), kMachine);
  QCOMPARE(Licensing::PolarApi::endpoint(QStringLiteral("validate")).host(),
           QStringLiteral("api.polar.sh"));
}

/**
 * @brief An empty activation id is left out: Polar answers 422 to one that is not a UUID.
 */
void TstPolarLicense::keyOnlyValidationOmitsTheActivation()
{
  const auto body = Licensing::PolarApi::validateBody(QStringLiteral("k"), QString());
  QVERIFY(!QJsonDocument::fromJson(body).object().contains(QStringLiteral("activation_id")));
}

/**
 * @brief A 200, and the empty 204 of a released seat, are success.
 */
void TstPolarLicense::successIsValid()
{
  QCOMPARE(
    Licensing::PolarApi::classify(200, validateReply(kOrganization, QStringLiteral("granted"))),
    Verdict::Valid);
  QCOMPARE(Licensing::PolarApi::classify(204, QByteArray()), Verdict::Valid);
}

/**
 * @brief Polar's plain "Not found", an unrecognised 404 and an unparseable request all mean the
 *        key or device is not on Polar, never that the key is bad.
 */
void TstPolarLicense::notFoundAsksTheOldProvider()
{
  const QByteArray notFound = R"({"error":"ResourceNotFound","detail":"Not found"})";
  const QByteArray shaped   = R"({"error":"RequestValidationError","detail":[{"type":"uuid"}]})";
  QCOMPARE(Licensing::PolarApi::classify(404, notFound), Verdict::Unknown);
  QCOMPARE(Licensing::PolarApi::classify(404, QByteArray()), Verdict::Unknown);
  QCOMPARE(Licensing::PolarApi::classify(422, shaped), Verdict::Unknown);
  QVERIFY(Licensing::PolarApi::detail(shaped).isEmpty());
}

/**
 * @brief The two 404 details Polar documents for a key it holds but no longer honours end the
 *        question; Lemon Squeezy is not asked about a key refunded on Polar.
 */
void TstPolarLicense::revokedAndExpiredAreFinal()
{
  const QByteArray revoked =
    R"({"error":"ResourceNotFound","detail":"License key is no longer active."})";
  const QByteArray expired = R"({"error":"ResourceNotFound","detail":"License key has expired."})";
  QCOMPARE(Licensing::PolarApi::classify(404, revoked), Verdict::Rejected);
  QCOMPARE(Licensing::PolarApi::classify(404, expired), Verdict::Rejected);
  QCOMPARE(Licensing::PolarApi::detail(expired), QStringLiteral("License key has expired."));
}

/**
 * @brief A 403 on activate (limit reached, revoked, disabled) is a refusal, not a fallback.
 */
void TstPolarLicense::activationRefusalIsFinal()
{
  const QByteArray full = R"({"error":"NotPermitted","detail":"Activation limit reached."})";
  QCOMPARE(Licensing::PolarApi::classify(403, full), Verdict::Rejected);
}

/**
 * @brief No reply, a rate limit and a server error leave the cached license to its grace period.
 */
void TstPolarLicense::outageIsNeverAVerdict()
{
  QCOMPARE(Licensing::PolarApi::classify(0, QByteArray()), Verdict::Unavailable);
  QCOMPARE(Licensing::PolarApi::classify(429, QByteArray()), Verdict::Unavailable);
  QCOMPARE(Licensing::PolarApi::classify(500, QByteArray("oops")), Verdict::Unavailable);
  QCOMPARE(Licensing::PolarApi::classify(502, QByteArray()), Verdict::Unavailable);
}

/**
 * @brief A granted key becomes the document the existing rule chain reads: active, bound to the
 *        activation's label, limited to the benefit's seats, from our organization.
 */
void TstPolarLicense::validationDocumentFeedsTheRuleChain()
{
  const auto reply = validateReply(kOrganization, QStringLiteral("granted"));
  const auto doc = QJsonDocument::fromJson(Licensing::PolarApi::validationDocument(reply)).object();
  const auto meta = doc.value(QStringLiteral("meta")).toObject();
  const auto seat = doc.value(QStringLiteral("instance")).toObject();
  const auto key  = doc.value(QStringLiteral("license_key")).toObject();

  QVERIFY(Licensing::PolarApi::isPolar(doc));
  QVERIFY(Licensing::PolarApi::belongsToStore(doc));
  QVERIFY(doc.value(QStringLiteral("valid")).toBool());
  QCOMPARE(key.value(QStringLiteral("status")).toString(), QStringLiteral("active"));
  QCOMPARE(key.value(QStringLiteral("activation_limit")).toInt(-1), 3);
  QCOMPARE(key.value(QStringLiteral("activation_usage")).toInt(-1), -1);
  QCOMPARE(seat.value(QStringLiteral("id")).toString(), kActivation);
  QCOMPARE(seat.value(QStringLiteral("name")).toString(), kMachine);
  QCOMPARE(meta.value(QStringLiteral("customer_email")).toString(),
           QStringLiteral("ada@example.com"));
  QVERIFY(!meta.value(QStringLiteral("variant_name")).toString().isEmpty());
  QCOMPARE(Licensing::PolarApi::activationLabel(reply), kMachine);
}

/**
 * @brief A valid key from another Polar organization does not belong to the store, and neither
 *        does a Lemon Squeezy document.
 */
void TstPolarLicense::anotherSellersKeyIsNotOurs()
{
  const auto reply = validateReply(QStringLiteral("00000000-0000-4000-8000-000000000000"),
                                   QStringLiteral("granted"));
  const auto doc = QJsonDocument::fromJson(Licensing::PolarApi::validationDocument(reply)).object();
  QVERIFY(Licensing::PolarApi::isPolar(doc));
  QVERIFY(!Licensing::PolarApi::belongsToStore(doc));
  QVERIFY(!Licensing::PolarApi::isPolar(QJsonObject()));
  QVERIFY(!Licensing::PolarApi::belongsToStore(QJsonObject()));
}

/**
 * @brief A status other than granted is passed through as not active and not valid.
 */
void TstPolarLicense::revokedKeyIsNotValid()
{
  const auto reply = validateReply(kOrganization, QStringLiteral("revoked"));
  const auto doc = QJsonDocument::fromJson(Licensing::PolarApi::validationDocument(reply)).object();
  const auto key = doc.value(QStringLiteral("license_key")).toObject();
  QVERIFY(!doc.value(QStringLiteral("valid")).toBool());
  QVERIFY(!doc.value(QStringLiteral("activated")).toBool());
  QCOMPARE(key.value(QStringLiteral("status")).toString(), QStringLiteral("revoked"));
}

/**
 * @brief An activate reply nests the key under the activation; the document binds the new seat.
 */
void TstPolarLicense::activationDocumentBindsTheNewSeat()
{
  auto key =
    QJsonDocument::fromJson(validateReply(kOrganization, QStringLiteral("granted"))).object();
  key.remove(QStringLiteral("activation"));

  QJsonObject activation;
  activation.insert(QStringLiteral("id"), kActivation);
  activation.insert(QStringLiteral("label"), kMachine);
  activation.insert(QStringLiteral("license_key"), key);

  const auto reply = QJsonDocument(activation).toJson(QJsonDocument::Compact);
  const auto doc = QJsonDocument::fromJson(Licensing::PolarApi::activationDocument(reply)).object();
  const auto seat = doc.value(QStringLiteral("instance")).toObject();
  QVERIFY(doc.value(QStringLiteral("activated")).toBool());
  QVERIFY(Licensing::PolarApi::belongsToStore(doc));
  QCOMPARE(seat.value(QStringLiteral("name")).toString(), kMachine);
  QCOMPARE(Licensing::PolarApi::activationId(reply), kActivation);
}

/**
 * @brief A key with no activation limit reports none, and a reply that matched no activation
 *        yields an empty seat rather than an activated one.
 */
void TstPolarLicense::unlimitedKeyReportsNoSeatLimit()
{
  auto key =
    QJsonDocument::fromJson(validateReply(kOrganization, QStringLiteral("granted"))).object();
  key.insert(QStringLiteral("limit_activations"), QJsonValue());
  key.insert(QStringLiteral("activation"), QJsonValue());

  const auto reply = QJsonDocument(key).toJson(QJsonDocument::Compact);
  const auto doc = QJsonDocument::fromJson(Licensing::PolarApi::validationDocument(reply)).object();
  const auto limit = doc.value(QStringLiteral("license_key")).toObject();
  QCOMPARE(limit.value(QStringLiteral("activation_limit")).toInt(-1), -1);
  QVERIFY(!doc.value(QStringLiteral("activated")).toBool());
  QVERIFY(Licensing::PolarApi::activationLabel(reply).isEmpty());
}

/**
 * @brief The rule chain treats an absent `error` as a failure, so success documents carry a null
 *        one and a refusal carries its reason.
 */
void TstPolarLicense::syntheticDocumentsCarryANullError()
{
  const auto reply = validateReply(kOrganization, QStringLiteral("granted"));
  const auto valid =
    QJsonDocument::fromJson(Licensing::PolarApi::validationDocument(reply)).object();
  const auto freed = QJsonDocument::fromJson(Licensing::PolarApi::deactivationDocument()).object();
  const auto refused =
    QJsonDocument::fromJson(Licensing::PolarApi::errorDocument(QString())).object();

  QVERIFY(valid.value(QStringLiteral("error")).isNull());
  QVERIFY(freed.value(QStringLiteral("error")).isNull());
  QVERIFY(freed.value(QStringLiteral("deactivated")).toBool());
  QVERIFY(Licensing::PolarApi::belongsToStore(freed));
  QVERIFY(!refused.value(QStringLiteral("error")).toString().isEmpty());
}

QTEST_GUILESS_MAIN(TstPolarLicense)
#include "tst_polar_license.moc"

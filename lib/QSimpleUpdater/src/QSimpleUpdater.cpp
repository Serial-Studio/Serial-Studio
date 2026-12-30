/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include "QSimpleUpdater.h"

#include <QRegularExpression>
#include <utility>

#include "Updater.h"

static constexpr int kVersionParts = 3;
static constexpr int kSuffixName   = 4;
static constexpr int kSuffixNumber = 5;

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief The shared instance starts with no updaters; each URL creates its own on first use.
 *        The table is held by pointer so that the exported class has no template member,
 *        which a Windows DLL cannot export.
 */
QSimpleUpdater::QSimpleUpdater() : QObject(nullptr), m_updaters(new QHash<QString, Updater*>) {}

/**
 * @brief Lets go of the updaters. The shared instance dies after the application object, when
 *        a widget can no longer be destroyed safely, so the updaters and their dialogs are
 *        scheduled for deletion and never deleted in place.
 */
QSimpleUpdater::~QSimpleUpdater()
{
  for (Updater* updater : std::as_const(*m_updaters))
    updater->deleteLater();

  delete m_updaters;
}

/**
 * @brief Returns the shared instance, created on first use.
 */
QSimpleUpdater* QSimpleUpdater::getInstance()
{
  static QSimpleUpdater updater;
  return &updater;
}

//--------------------------------------------------------------------------------------------------
// Versions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when @p remote is a newer version than @p local. Versions read
 *        "1.2.3", with an optional "v" in front and an optional pre-release suffix such as
 *        "-rc2". A release is newer than any pre-release of the same number, suffix names
 *        compare alphabetically (alpha, beta, rc) and their numbers numerically: the letters
 *        and the digits are captured apart so that alpha10 comes after alpha2. Text that is
 *        not a version is never newer.
 */
bool QSimpleUpdater::compareVersions(const QString& remote, const QString& local)
{
  static const QRegularExpression pattern(
    QStringLiteral(R"rx(v?(\d+)(?:\.(\d+))?(?:\.(\d+))?(?:-([A-Za-z]+)(\d+)?)?)rx"));

  const QRegularExpressionMatch remoteMatch = pattern.match(remote);
  const QRegularExpressionMatch localMatch  = pattern.match(local);
  if (!remoteMatch.hasMatch() || !localMatch.hasMatch())
    return false;

  for (int part = 1; part <= kVersionParts; ++part) {
    const int remoteNumber = remoteMatch.captured(part).toInt();
    const int localNumber  = localMatch.captured(part).toInt();
    if (remoteNumber != localNumber)
      return remoteNumber > localNumber;
  }

  const QString remoteSuffix = remoteMatch.captured(kSuffixName);
  const QString localSuffix  = localMatch.captured(kSuffixName);
  if (remoteSuffix.isEmpty() != localSuffix.isEmpty())
    return remoteSuffix.isEmpty();

  if (remoteSuffix != localSuffix)
    return remoteSuffix > localSuffix;

  return remoteMatch.captured(kSuffixNumber).toInt() > localMatch.captured(kSuffixNumber).toInt();
}

//--------------------------------------------------------------------------------------------------
// Updaters
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the updater for a URL, creating and wiring it the first time the URL is seen.
 *        That is why every getter and setter works before any check was made.
 */
Updater* QSimpleUpdater::getUpdater(const QString& url) const
{
  Updater* existing = m_updaters->value(url, nullptr);
  if (existing)
    return existing;

  auto* updater = new Updater;
  updater->setUrl(url);
  m_updaters->insert(url, updater);

  connect(updater, &Updater::downloadFailed, this, &QSimpleUpdater::downloadFailed);
  connect(updater, &Updater::checkingFinished, this, &QSimpleUpdater::checkingFinished);
  connect(updater, &Updater::downloadFinished, this, &QSimpleUpdater::downloadFinished);
  connect(updater, &Updater::appcastDownloaded, this, &QSimpleUpdater::appcastDownloaded);
  return updater;
}

//--------------------------------------------------------------------------------------------------
// What the definitions file said
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when the last check found a version newer than the installed one.
 */
bool QSimpleUpdater::getUpdateAvailable(const QString& url) const
{
  return getUpdater(url)->updateAvailable();
}

/**
 * @brief Returns true when declining the update closes the application.
 */
bool QSimpleUpdater::getMandatoryUpdate(const QString& url) const
{
  return getUpdater(url)->mandatoryUpdate();
}

/**
 * @brief Returns the page to open instead of a download; empty when none, or when the
 *        definitions file names one that is not http or https.
 */
QString QSimpleUpdater::getOpenUrl(const QString& url) const
{
  return getUpdater(url)->openUrl();
}

/**
 * @brief Returns the changelog of the latest version; empty before the first check.
 */
QString QSimpleUpdater::getChangelog(const QString& url) const
{
  return getUpdater(url)->changelog();
}

/**
 * @brief Returns where the update is downloaded from; empty when none, or when the library
 *        refuses the one the definitions file names.
 */
QString QSimpleUpdater::getDownloadUrl(const QString& url) const
{
  return getUpdater(url)->downloadUrl();
}

/**
 * @brief Returns the latest version; empty before the first check.
 */
QString QSimpleUpdater::getLatestVersion(const QString& url) const
{
  return getUpdater(url)->latestVersion();
}

//--------------------------------------------------------------------------------------------------
// Settings, read
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when the application reads the definitions file itself.
 */
bool QSimpleUpdater::usesCustomAppcast(const QString& url) const
{
  return getUpdater(url)->customAppcast();
}

/**
 * @brief Returns true when the user is asked about an update that was found.
 */
bool QSimpleUpdater::getNotifyOnUpdate(const QString& url) const
{
  return getUpdater(url)->notifyOnUpdate();
}

/**
 * @brief Returns true when the user is told the outcome of every check.
 */
bool QSimpleUpdater::getNotifyOnFinish(const QString& url) const
{
  return getUpdater(url)->notifyOnFinish();
}

/**
 * @brief Returns true when an accepted update is fetched by the integrated downloader.
 */
bool QSimpleUpdater::getDownloaderEnabled(const QString& url) const
{
  return getUpdater(url)->downloaderEnabled();
}

/**
 * @brief Returns true when the application installs the downloaded file itself.
 */
bool QSimpleUpdater::usesCustomInstallProcedures(const QString& url) const
{
  return getUpdater(url)->useCustomInstallProcedures();
}

/**
 * @brief Returns the name shown to the user, the application's unless one was set.
 */
QString QSimpleUpdater::getModuleName(const QString& url) const
{
  return getUpdater(url)->moduleName();
}

/**
 * @brief Returns the key of the definitions entry that is read: windows, osx, linux, ios or
 *        android by default.
 */
QString QSimpleUpdater::getPlatformKey(const QString& url) const
{
  return getUpdater(url)->platformKey();
}

/**
 * @brief Returns the installed version, the application's unless one was set.
 */
QString QSimpleUpdater::getModuleVersion(const QString& url) const
{
  return getUpdater(url)->moduleVersion();
}

/**
 * @brief Returns the User-Agent sent to web servers.
 */
QString QSimpleUpdater::getUserAgentString(const QString& url) const
{
  return getUpdater(url)->userAgentString();
}

//--------------------------------------------------------------------------------------------------
// Settings, written
//--------------------------------------------------------------------------------------------------

/**
 * @brief Fetches the definitions file and acts on it. checkingFinished() always follows.
 */
void QSimpleUpdater::checkForUpdates(const QString& url)
{
  getUpdater(url)->checkForUpdates();
}

/**
 * @brief Sets the directory the update is saved in; the user's Downloads folder by default.
 */
void QSimpleUpdater::setDownloadDir(const QString& url, const QString& dir)
{
  getUpdater(url)->setDownloadDir(dir);
}

/**
 * @brief Sets the name shown to the user, for a part of the application that updates on its
 *        own.
 */
void QSimpleUpdater::setModuleName(const QString& url, const QString& name)
{
  getUpdater(url)->setModuleName(name);
}

/**
 * @brief Sets whether the user is asked about an update that was found.
 */
void QSimpleUpdater::setNotifyOnUpdate(const QString& url, const bool notify)
{
  getUpdater(url)->setNotifyOnUpdate(notify);
}

/**
 * @brief Sets whether the user is told the outcome of every check, "up to date" included.
 */
void QSimpleUpdater::setNotifyOnFinish(const QString& url, const bool notify)
{
  getUpdater(url)->setNotifyOnFinish(notify);
}

/**
 * @brief Sets the key of the definitions entry to read.
 */
void QSimpleUpdater::setPlatformKey(const QString& url, const QString& platform)
{
  getUpdater(url)->setPlatformKey(platform);
}

/**
 * @brief Sets the installed version the latest one is compared with.
 */
void QSimpleUpdater::setModuleVersion(const QString& url, const QString& version)
{
  getUpdater(url)->setModuleVersion(version);
}

/**
 * @brief Sets whether an accepted update is fetched by the integrated downloader.
 */
void QSimpleUpdater::setDownloaderEnabled(const QString& url, const bool enabled)
{
  getUpdater(url)->setDownloaderEnabled(enabled);
}

/**
 * @brief Sets the User-Agent sent to web servers.
 */
void QSimpleUpdater::setUserAgentString(const QString& url, const QString& agent)
{
  getUpdater(url)->setUserAgentString(agent);
}

/**
 * @brief Sets the user name offered to a server that asks for one, for the check and the
 *        download alike.
 */
void QSimpleUpdater::setDownloadUserName(const QString& url, const QString& userName)
{
  getUpdater(url)->setDownloadUserName(userName);
}

/**
 * @brief Sets the password that goes with the user name.
 */
void QSimpleUpdater::setDownloadPassword(const QString& url, const QString& password)
{
  getUpdater(url)->setDownloadPassword(password);
}

/**
 * @brief Sets whether the application reads the definitions file itself, through
 *        appcastDownloaded().
 */
void QSimpleUpdater::setUseCustomAppcast(const QString& url, const bool customAppcast)
{
  getUpdater(url)->setUseCustomAppcast(customAppcast);
}

/**
 * @brief Sets whether declining the update closes the application. The definitions file
 *        overrides this when it carries "mandatory-update".
 */
void QSimpleUpdater::setMandatoryUpdate(const QString& url, const bool mandatory_update)
{
  getUpdater(url)->setMandatoryUpdate(mandatory_update);
}

/**
 * @brief Sets whether the application installs the downloaded file itself, from
 *        downloadFinished().
 */
void QSimpleUpdater::setUseCustomInstallProcedures(const QString& url, const bool custom)
{
  getUpdater(url)->setUseCustomInstallProcedures(custom);
}

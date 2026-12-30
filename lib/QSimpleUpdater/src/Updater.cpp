/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include "Updater.h"

#include <QApplication>
#include <QDesktopServices>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>

#include "Downloader.h"
#include "QsuAssert.h"
#include "Transport.h"

static constexpr qint64 kMaxAppcastBytes = 4 * 1024 * 1024;

//--------------------------------------------------------------------------------------------------
// Helpers
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the key of the definitions entry for the platform the library was built for.
 */
static QString defaultPlatformKey()
{
#if defined Q_OS_WIN
  return QStringLiteral("windows");
#elif defined Q_OS_MACOS
  return QStringLiteral("osx");
#elif defined Q_OS_LINUX
  return QStringLiteral("linux");
#elif defined Q_OS_ANDROID
  return QStringLiteral("android");
#elif defined Q_OS_IOS
  return QStringLiteral("ios");
#else
  return QString();
#endif
}

/**
 * @brief Hands a URL to the desktop and says so when the desktop has nothing to open it with.
 */
static void openExternally(const QUrl& url)
{
  if (!QDesktopServices::openUrl(url))
    qWarning("QSimpleUpdater: nothing on this system opens %s", qPrintable(url.toDisplayString()));
}

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts with the application's name and version, the platform's key, notifications for
 *        updates only and the integrated downloader on.
 */
Updater::Updater()
  : m_customAppcast(false)
  , m_notifyOnUpdate(true)
  , m_notifyOnFinish(false)
  , m_updateAvailable(false)
  , m_downloaderEnabled(true)
  , m_mandatoryUpdate(false)
  , m_platform(defaultPlatformKey())
  , m_moduleName(QCoreApplication::applicationName())
  , m_moduleVersion(QCoreApplication::applicationVersion())
  , m_reply(nullptr)
  , m_downloader(new Downloader())
  , m_manager(new QNetworkAccessManager())
{
  setUserAgentString(
    QStringLiteral("%1/%2 (Qt; QSimpleUpdater)")
      .arg(QCoreApplication::applicationName(), QCoreApplication::applicationVersion()));

  connect(m_downloader, &Downloader::downloadFailed, this, &Updater::downloadFailed);
  connect(m_downloader, &Downloader::downloadFinished, this, &Updater::downloadFinished);
}

/**
 * @brief Forgets the reply first, so its last signals find no one, then frees the downloader
 *        and the manager, which takes its replies with it.
 */
Updater::~Updater()
{
  m_reply = nullptr;
  delete m_downloader;
  delete m_manager;
}

//--------------------------------------------------------------------------------------------------
// What the definitions file said
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the URL of the definitions file, which is also the name of this updater.
 */
QString Updater::url() const
{
  return m_url;
}

/**
 * @brief Returns the page the definitions file wants opened instead of a download, or nothing
 *        when it names none or one that is not http or https. Empty before the first check.
 */
QString Updater::openUrl() const
{
  return m_openUrl;
}

/**
 * @brief Returns the changelog of the latest version. Empty before the first check.
 */
QString Updater::changelog() const
{
  return m_changelog;
}

/**
 * @brief Returns where the update is downloaded from, or nothing when the definitions file
 *        names no download or one Transport::downloadAllowed() refuses.
 */
QString Updater::downloadUrl() const
{
  return m_downloadUrl;
}

/**
 * @brief Returns the version the definitions file calls the latest. Empty before the first check.
 */
QString Updater::latestVersion() const
{
  return m_latestVersion;
}

/**
 * @brief Returns true when the latest version is newer than the installed one.
 */
bool Updater::updateAvailable() const
{
  return m_updateAvailable;
}

/**
 * @brief Returns true when declining the update closes the application. The definitions file
 *        overrides what setMandatoryUpdate() said when it carries the field.
 */
bool Updater::mandatoryUpdate() const
{
  return m_mandatoryUpdate;
}

//--------------------------------------------------------------------------------------------------
// Settings
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the name shown to the user, the application's unless one was set.
 */
QString Updater::moduleName() const
{
  return m_moduleName;
}

/**
 * @brief Returns the key of the definitions entry this updater reads.
 */
QString Updater::platformKey() const
{
  return m_platform;
}

/**
 * @brief Returns the installed version, the application's unless one was set.
 */
QString Updater::moduleVersion() const
{
  return m_moduleVersion;
}

/**
 * @brief Returns the User-Agent sent to web servers.
 */
QString Updater::userAgentString() const
{
  return m_userAgentString;
}

/**
 * @brief Returns true when the application reads the definitions file itself.
 */
bool Updater::customAppcast() const
{
  return m_customAppcast;
}

/**
 * @brief Returns true when the user is asked about an update that was found.
 */
bool Updater::notifyOnUpdate() const
{
  return m_notifyOnUpdate;
}

/**
 * @brief Returns true when the user is told the outcome of every check, "up to date" included.
 */
bool Updater::notifyOnFinish() const
{
  return m_notifyOnFinish;
}

/**
 * @brief Returns true when an accepted update is fetched by the integrated downloader.
 */
bool Updater::downloaderEnabled() const
{
  return m_downloaderEnabled;
}

/**
 * @brief Returns true when the application installs the downloaded file itself.
 */
bool Updater::useCustomInstallProcedures() const
{
  return m_downloader->useCustomInstallProcedures();
}

/**
 * @brief Names this updater. QSimpleUpdater calls it once, when it creates the updater.
 */
void Updater::setUrl(const QString& url)
{
  m_url = url;
}

/**
 * @brief Sets the directory the downloader saves the update in.
 */
void Updater::setDownloadDir(const QString& dir)
{
  m_downloader->setDownloadDir(dir);
}

/**
 * @brief Sets the name shown to the user.
 */
void Updater::setModuleName(const QString& name)
{
  m_moduleName = name;
}

/**
 * @brief Sets whether the user is asked about an update that was found.
 */
void Updater::setNotifyOnUpdate(const bool notify)
{
  m_notifyOnUpdate = notify;
}

/**
 * @brief Sets whether the user is told the outcome of every check.
 */
void Updater::setNotifyOnFinish(const bool notify)
{
  m_notifyOnFinish = notify;
}

/**
 * @brief Sets the User-Agent for the check and for the download.
 */
void Updater::setUserAgentString(const QString& agent)
{
  m_userAgentString = agent;
  m_downloader->setUserAgentString(agent);
}

/**
 * @brief Sets the installed version the latest one is compared with.
 */
void Updater::setModuleVersion(const QString& version)
{
  m_moduleVersion = version;
}

/**
 * @brief Sets whether an accepted update is fetched by the integrated downloader. Without it,
 *        the download URL is handed to the desktop.
 */
void Updater::setDownloaderEnabled(const bool enabled)
{
  m_downloaderEnabled = enabled;
}

/**
 * @brief Sets the key of the definitions entry to read, for a platform or a packaging the
 *        default keys do not tell apart.
 */
void Updater::setPlatformKey(const QString& platformKey)
{
  m_platform = platformKey;
}

/**
 * @brief Sets whether the application reads the definitions file itself. When it does, the
 *        file is handed over through appcastDownloaded() and nothing here interprets it.
 */
void Updater::setUseCustomAppcast(const bool customAppcast)
{
  m_customAppcast = customAppcast;
}

/**
 * @brief Sets the password offered to a server that asks for one, for the check and the
 *        download alike.
 */
void Updater::setDownloadPassword(const QString& password)
{
  m_downloadPassword = password;
}

/**
 * @brief Sets the user name offered to a server that asks for one.
 */
void Updater::setDownloadUserName(const QString& user_name)
{
  m_downloadUserName = user_name;
}

/**
 * @brief Sets whether declining the update closes the application.
 */
void Updater::setMandatoryUpdate(const bool mandatory_update)
{
  m_mandatoryUpdate = mandatory_update;
}

/**
 * @brief Sets whether the application installs the downloaded file itself.
 */
void Updater::setUseCustomInstallProcedures(const bool custom)
{
  m_downloader->setUseCustomInstallProcedures(custom);
}

//--------------------------------------------------------------------------------------------------
// Checking
//--------------------------------------------------------------------------------------------------

/**
 * @brief Fetches the definitions file. A check that is still running is dropped first: its
 *        reply is forgotten before it is aborted, so its answer is never mistaken for the new
 *        one. Each reply reports through a connection that names it, for the same reason.
 */
void Updater::checkForUpdates()
{
  if (m_reply) {
    QNetworkReply* previous = m_reply;
    m_reply                 = nullptr;
    previous->abort();
    previous->deleteLater();
  }

  QNetworkReply* reply = Transport::get(
    *m_manager, Transport::toUrl(m_url), m_userAgentString, m_downloadUserName, m_downloadPassword);
  QSU_ASSERT(reply != nullptr, return);

  m_reply = reply;
  connect(reply, &QNetworkReply::finished, this, [this, reply] { onReply(reply); });
}

/**
 * @brief Reads the answer to a check and always ends with checkingFinished(). A network error,
 *        a file larger than any definitions file should be, or one that is not JSON all count
 *        as "no update". Redirects were already followed by the network stack, so the URL this
 *        updater is known by never changes.
 */
void Updater::onReply(QNetworkReply* reply)
{
  if (reply != m_reply)
    return;

  m_reply = nullptr;
  reply->deleteLater();

  const bool tooLarge   = reply->bytesAvailable() > kMaxAppcastBytes;
  const bool failed     = reply->error() != QNetworkReply::NoError || tooLarge;
  const QByteArray data = failed ? QByteArray() : reply->readAll();

  if (!failed && customAppcast()) {
    Q_EMIT appcastDownloaded(url(), data);
    Q_EMIT checkingFinished(url());
    return;
  }

  const QJsonDocument document = QJsonDocument::fromJson(data);
  if (failed || !document.isObject()) {
    setUpdateAvailable(false);
    Q_EMIT checkingFinished(url());
    return;
  }

  const QJsonObject updates = document.object().value(QStringLiteral("updates")).toObject();
  readDefinitions(updates.value(platformKey()).toObject());
  setUpdateAvailable(compare(latestVersion(), moduleVersion()));
  Q_EMIT checkingFinished(url());
}

/**
 * @brief Stores the entry for this platform, keeping only what is safe to act on later: a
 *        page to open must be http or https, and a download must pass
 *        Transport::downloadAllowed(). A SHA-256 that is not 64 hexadecimal digits is kept as
 *        it is, so that the download it belongs to fails instead of going unchecked; a
 *        cleartext download without one is allowed and warned about. "mandatory" is read as
 *        "mandatory-update", because definitions in the wild spell it that way.
 */
void Updater::readDefinitions(const QJsonObject& platform)
{
  const QString open     = platform.value(QStringLiteral("open-url")).toString();
  const QString download = platform.value(QStringLiteral("download-url")).toString();

  m_checksum      = platform.value(QStringLiteral("sha256")).toString().trimmed().toLower();
  m_changelog     = platform.value(QStringLiteral("changelog")).toString();
  m_latestVersion = platform.value(QStringLiteral("latest-version")).toString();
  if (platform.contains(QStringLiteral("mandatory-update")))
    m_mandatoryUpdate = platform.value(QStringLiteral("mandatory-update")).toBool();
  else if (platform.contains(QStringLiteral("mandatory")))
    m_mandatoryUpdate = platform.value(QStringLiteral("mandatory")).toBool();

  const QUrl appcast   = Transport::toUrl(m_url);
  const QUrl target    = Transport::toUrl(download);
  const bool browsable = Transport::isBrowsable(QUrl(open));
  const bool allowed   = Transport::downloadAllowed(appcast, target);

  m_openUrl     = browsable ? open : QString();
  m_downloadUrl = allowed ? download : QString();

  if (!open.isEmpty() && !browsable)
    qWarning("QSimpleUpdater: ignoring open-url %s, only http and https pages are opened",
             qPrintable(open));

  if (!download.isEmpty() && !allowed)
    qWarning("QSimpleUpdater: ignoring download-url %s, definitions from %s may not name it",
             qPrintable(download),
             qPrintable(m_url));

  if (allowed && m_checksum.isEmpty() && Transport::isDowngrade(appcast, target))
    qWarning("QSimpleUpdater: %s is fetched in cleartext and has no sha256, nothing proves it "
             "is the file its publisher meant",
             qPrintable(download));
}

/**
 * @brief Compares two versions the way QSimpleUpdater::compareVersions() does.
 */
bool Updater::compare(const QString& x, const QString& y)
{
  return QSimpleUpdater::compareVersions(x, y);
}

//--------------------------------------------------------------------------------------------------
// Telling the user
//--------------------------------------------------------------------------------------------------

/**
 * @brief Records the outcome of a check and shows the prompt the settings ask for.
 */
void Updater::setUpdateAvailable(const bool available)
{
  m_updateAvailable = available;

  if (available && (notifyOnUpdate() || notifyOnFinish()))
    promptUpdate();
  else if (notifyOnFinish())
    promptUpToDate();
}

/**
 * @brief Asks whether to download the update. Declining a mandatory update closes the
 *        application.
 */
void Updater::promptUpdate()
{
  QString text = tr("Would you like to download the update now?");
  if (m_mandatoryUpdate)
    text = tr("Would you like to download the update now?<br />This is a "
              "mandatory update, exiting now will close the application.");

  text += QStringLiteral("<br/><br/>");
  if (!m_changelog.isEmpty())
    text += tr("<strong>Change log:</strong><br/>%1").arg(m_changelog);

  const QString title =
    tr("Version %1 of %2 has been released!").arg(latestVersion(), moduleName());

  QMessageBox box;
  box.setTextFormat(Qt::RichText);
  box.setIcon(QMessageBox::Information);
  box.setText(QStringLiteral("<h3>%1</h3>").arg(title));
  box.setInformativeText(text);
  box.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
  box.setDefaultButton(QMessageBox::Yes);

  if (box.exec() == QMessageBox::Yes)
    startUpdate();
  else if (m_mandatoryUpdate)
    QApplication::quit();
}

/**
 * @brief Tells the user there is nothing newer.
 */
void Updater::promptUpToDate()
{
  const QString title = tr("Congratulations! You are running the latest version of %1");

  QMessageBox box;
  box.setTextFormat(Qt::RichText);
  box.setIcon(QMessageBox::Information);
  box.setStandardButtons(QMessageBox::Close);
  box.setText(QStringLiteral("<h3>%1</h3>").arg(title.arg(moduleName())));
  box.setInformativeText(tr("No updates are available for the moment"));
  box.exec();
}

/**
 * @brief Tells the user who agreed to an update that there is nothing the library may fetch:
 *        the definitions name no download, or one the trust rules refuse. Without this the
 *        prompt would close and nothing would follow.
 */
static void explainMissingDownload(const QString& version, const QString& name)
{
  const QString title = QObject::tr("This update cannot be downloaded automatically");

  QMessageBox box;
  box.setTextFormat(Qt::RichText);
  box.setIcon(QMessageBox::Warning);
  box.setStandardButtons(QMessageBox::Close);
  box.setText(QStringLiteral("<h3>%1</h3>").arg(title));
  box.setInformativeText(
    QObject::tr("Please get version %1 of %2 from its website.").arg(version, name));
  box.exec();
}

/**
 * @brief Does what the user agreed to: opens the page the definitions file names, or downloads
 *        the update, or hands the download to the desktop when the downloader is off. The file
 *        name comes from the path of the URL alone, so a query string never ends up in it.
 */
void Updater::startUpdate()
{
  if (!openUrl().isEmpty()) {
    openExternally(QUrl(openUrl()));
    return;
  }

  const QUrl download = Transport::toUrl(downloadUrl());
  if (downloadUrl().isEmpty()) {
    qWarning("QSimpleUpdater: the update for %s names nothing to download", qPrintable(m_url));
    explainMissingDownload(latestVersion(), moduleName());
    return;
  }

  if (!downloaderEnabled()) {
    openExternally(Transport::resolveShare(download));
    return;
  }

  m_downloader->setUrlId(url());
  m_downloader->setChecksum(m_checksum);
  m_downloader->setMandatoryUpdate(m_mandatoryUpdate);
  m_downloader->setFileName(QFileInfo(download.path()).fileName());
  m_downloader->setCredentials(m_downloadUserName, m_downloadPassword);
  m_downloader->startDownload(download);
}

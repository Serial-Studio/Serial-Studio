/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QUrl>

#if defined(QSU_SHARED)
#  define QSU_DECL Q_DECL_EXPORT
#elif defined(QSU_IMPORT)
#  define QSU_DECL Q_DECL_IMPORT
#else
#  define QSU_DECL
#endif

class Updater;

/**
 * @brief Checks for updates of an application, or of several parts of it, and downloads them.
 *
 * Every function takes the URL of an update definitions file. That URL is the name of one
 * updater: the first call that mentions it creates the updater, and every later call with the
 * same URL configures or queries that one. An application with plugins or data packs gives each
 * its own URL and checks them independently.
 *
 * The definitions file is JSON and may live on a web server (https, http), an FTP server (ftp),
 * or a file share (file, smb, a UNC path). checkForUpdates() fetches it, compares the version
 * it names with the installed one and, unless told otherwise, asks the user and downloads the
 * update. checkingFinished() always follows, whatever the outcome.
 *
 * What the definitions file may ask for is limited: a page to open must be http or https, a
 * definitions file from the network cannot point at a file on the machine or on a share, and a
 * file fetched over a channel that is weaker than the one the definitions came through is
 * accepted only with a SHA-256 in the definitions file. A download whose SHA-256 does not match
 * is deleted and reported through downloadFailed().
 *
 * To install the update yourself, call setUseCustomInstallProcedures() and listen to
 * downloadFinished(). To read another appcast format, call setUseCustomAppcast() and listen to
 * appcastDownloaded().
 */
class QSU_DECL QSimpleUpdater : public QObject {
  Q_OBJECT

signals:
  void checkingFinished(const QString& url);
  void appcastDownloaded(const QString& url, const QByteArray& data);
  void downloadFailed(const QString& url, const QString& reason);
  void downloadFinished(const QString& url, const QString& filepath);

public:
  QSimpleUpdater(QSimpleUpdater&&)                 = delete;
  QSimpleUpdater(const QSimpleUpdater&)            = delete;
  QSimpleUpdater& operator=(QSimpleUpdater&&)      = delete;
  QSimpleUpdater& operator=(const QSimpleUpdater&) = delete;

  [[nodiscard]] static QSimpleUpdater* getInstance();
  [[nodiscard]] static bool compareVersions(const QString& remote, const QString& local);

  [[nodiscard]] bool usesCustomAppcast(const QString& url) const;
  [[nodiscard]] bool getNotifyOnUpdate(const QString& url) const;
  [[nodiscard]] bool getNotifyOnFinish(const QString& url) const;
  [[nodiscard]] bool getUpdateAvailable(const QString& url) const;
  [[nodiscard]] bool getMandatoryUpdate(const QString& url) const;
  [[nodiscard]] bool getDownloaderEnabled(const QString& url) const;
  [[nodiscard]] bool usesCustomInstallProcedures(const QString& url) const;

  [[nodiscard]] QString getOpenUrl(const QString& url) const;
  [[nodiscard]] QString getChangelog(const QString& url) const;
  [[nodiscard]] QString getModuleName(const QString& url) const;
  [[nodiscard]] QString getDownloadUrl(const QString& url) const;
  [[nodiscard]] QString getPlatformKey(const QString& url) const;
  [[nodiscard]] QString getLatestVersion(const QString& url) const;
  [[nodiscard]] QString getModuleVersion(const QString& url) const;
  [[nodiscard]] QString getUserAgentString(const QString& url) const;

public slots:
  void checkForUpdates(const QString& url);
  void setDownloadDir(const QString& url, const QString& dir);
  void setModuleName(const QString& url, const QString& name);
  void setNotifyOnUpdate(const QString& url, const bool notify);
  void setNotifyOnFinish(const QString& url, const bool notify);
  void setPlatformKey(const QString& url, const QString& platform);
  void setModuleVersion(const QString& url, const QString& version);
  void setDownloaderEnabled(const QString& url, const bool enabled);
  void setUserAgentString(const QString& url, const QString& agent);
  void setDownloadUserName(const QString& url, const QString& userName);
  void setDownloadPassword(const QString& url, const QString& password);
  void setUseCustomAppcast(const QString& url, const bool customAppcast);
  void setMandatoryUpdate(const QString& url, const bool mandatory_update);
  void setUseCustomInstallProcedures(const QString& url, const bool custom);

protected:
  QSimpleUpdater();
  ~QSimpleUpdater() override;

private:
  [[nodiscard]] Updater* getUpdater(const QString& url) const;

private:
  QHash<QString, Updater*>* m_updaters;
};

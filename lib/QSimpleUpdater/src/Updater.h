/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QSimpleUpdater.h>

#include <QNetworkReply>
#include <QObject>
#include <QString>

class Downloader;
class QJsonObject;
class QNetworkAccessManager;

/**
 * @brief Checks one update definitions file and acts on what it says.
 *
 * QSimpleUpdater keeps one Updater per definitions URL. The Updater fetches the file through
 * Transport, reads the entry for its platform key, compares the version with the installed one
 * and, depending on its settings, asks the user and hands the download to its Downloader.
 *
 * The URL it was given is its name for as long as it lives: every signal carries that URL,
 * wherever a redirect led. What the definitions file names is filtered before it is stored, so
 * openUrl() and downloadUrl() are either safe to act on or empty.
 */
class QSU_DECL Updater : public QObject {
  Q_OBJECT

signals:
  void checkingFinished(const QString& url);
  void downloadFailed(const QString& url, const QString& reason);
  void downloadFinished(const QString& url, const QString& filepath);
  void appcastDownloaded(const QString& url, const QByteArray& data);

public:
  Updater();
  ~Updater() override;

  Updater(Updater&&)                 = delete;
  Updater(const Updater&)            = delete;
  Updater& operator=(Updater&&)      = delete;
  Updater& operator=(const Updater&) = delete;

  [[nodiscard]] QString url() const;
  [[nodiscard]] QString openUrl() const;
  [[nodiscard]] QString changelog() const;
  [[nodiscard]] QString moduleName() const;
  [[nodiscard]] QString downloadUrl() const;
  [[nodiscard]] QString platformKey() const;
  [[nodiscard]] QString moduleVersion() const;
  [[nodiscard]] QString latestVersion() const;
  [[nodiscard]] QString userAgentString() const;

  [[nodiscard]] bool customAppcast() const;
  [[nodiscard]] bool notifyOnUpdate() const;
  [[nodiscard]] bool notifyOnFinish() const;
  [[nodiscard]] bool updateAvailable() const;
  [[nodiscard]] bool mandatoryUpdate() const;
  [[nodiscard]] bool downloaderEnabled() const;
  [[nodiscard]] bool useCustomInstallProcedures() const;

public slots:
  void checkForUpdates();
  void setUrl(const QString& url);
  void setDownloadDir(const QString& dir);
  void setModuleName(const QString& name);
  void setNotifyOnUpdate(const bool notify);
  void setNotifyOnFinish(const bool notify);
  void setUserAgentString(const QString& agent);
  void setModuleVersion(const QString& version);
  void setDownloaderEnabled(const bool enabled);
  void setPlatformKey(const QString& platformKey);
  void setUseCustomAppcast(const bool customAppcast);
  void setDownloadPassword(const QString& password);
  void setDownloadUserName(const QString& user_name);
  void setMandatoryUpdate(const bool mandatory_update);
  void setUseCustomInstallProcedures(const bool custom);

private slots:
  void onReply(QNetworkReply* reply);
  void setUpdateAvailable(const bool available);

private:
  void startUpdate();
  void promptUpdate();
  void promptUpToDate();
  void readDefinitions(const QJsonObject& platform);
  [[nodiscard]] bool compare(const QString& x, const QString& y);

private:
  QString m_url;
  QString m_userAgentString;

  bool m_customAppcast;
  bool m_notifyOnUpdate;
  bool m_notifyOnFinish;
  bool m_updateAvailable;
  bool m_downloaderEnabled;
  bool m_mandatoryUpdate;

  QString m_openUrl;
  QString m_platform;
  QString m_checksum;
  QString m_changelog;
  QString m_moduleName;
  QString m_downloadUrl;
  QString m_moduleVersion;
  QString m_latestVersion;
  QString m_downloadUserName;
  QString m_downloadPassword;

  QNetworkReply* m_reply;
  Downloader* m_downloader;
  QNetworkAccessManager* m_manager;
};

/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QAuthenticator>
#include <QDir>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QString>
#include <QUrl>
#include <QWidget>

namespace Ui {
class Downloader;
}

class QNetworkAccessManager;

/**
 * @brief Downloads one update, shows its progress and offers to open it.
 *
 * The file is written next to its final name with a ".part" suffix while it arrives, and takes
 * the final name only once it is whole and, when the definitions file carries a SHA-256, proven
 * to be the file the publisher meant. A download that fails for any reason leaves no file
 * behind, says why in the dialog and reports it through downloadFailed().
 *
 * The name of the file is never trusted: whatever a URL or a Content-Disposition header says is
 * cut down to its last component, so nothing is written outside the download directory.
 */
class Downloader : public QWidget {
  Q_OBJECT

signals:
  void downloadFailed(const QString& url, const QString& reason);
  void downloadFinished(const QString& url, const QString& filepath);

public:
  explicit Downloader(QWidget* parent = nullptr);
  ~Downloader() override;

  Downloader(Downloader&&)                 = delete;
  Downloader(const Downloader&)            = delete;
  Downloader& operator=(Downloader&&)      = delete;
  Downloader& operator=(const Downloader&) = delete;

  [[nodiscard]] QString downloadDir() const;
  [[nodiscard]] bool useCustomInstallProcedures() const;

  [[nodiscard]] static QString formatSize(qint64 bytes);
  [[nodiscard]] static QString formatTimeRemaining(qreal seconds);
  [[nodiscard]] static QString fileNameFromDisposition(const QString& header);

public slots:
  void setUrlId(const QString& url);
  void startDownload(const QUrl& url);
  void setFileName(const QString& file);
  void setChecksum(const QString& sha256);
  void setUserAgentString(const QString& agent);
  void setDownloadDir(const QString& downloadDir);
  void setMandatoryUpdate(const bool mandatory_update);
  void setUseCustomInstallProcedures(const bool custom);
  void setCredentials(const QString& userName, const QString& password);

private slots:
  void finished();
  void openDownload();
  void installUpdate();
  void cancelDownload();
  void metaDataChanged();
  void updateProgress(qint64 received, qint64 total);
  void authenticate(QNetworkReply* reply, QAuthenticator* authenticator);
  void authenticateProxy(const QNetworkProxy& proxy, QAuthenticator* authenticator);

private:
  void dropReply();
  void fail(const QString& reason);
  void askCredentials(QAuthenticator* authenticator);
  [[nodiscard]] bool saveFile();
  [[nodiscard]] bool checksumMatches() const;
  [[nodiscard]] QString partialPath() const;

private:
  QString m_url;
  QString m_fileName;
  QString m_checksum;
  QString m_userName;
  QString m_password;
  QString m_userAgentString;

  QDir m_downloadDir;
  qint64 m_startTime;
  bool m_mandatoryUpdate;
  bool m_useCustomProcedures;

  Ui::Downloader* m_ui;
  QNetworkReply* m_reply;
  QNetworkAccessManager* m_manager;
};

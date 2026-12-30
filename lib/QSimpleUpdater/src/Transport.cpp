/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include "Transport.h"

#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStorageInfo>
#include <QStringList>
#include <QTimer>

#include "FtpReply.h"

static constexpr int kTransferTimeoutMs = 30000;
static constexpr int kSha256HexLength   = 64;

//--------------------------------------------------------------------------------------------------
// Replies that fail
//--------------------------------------------------------------------------------------------------

namespace {
/**
 * @brief A reply for a fetch that cannot start. It reports its error from the event loop, after
 *        the caller has connected to it, so a bad URL fails the same way a dead server does.
 */
class FailedReply : public QNetworkReply {
public:
  /**
   * @brief Stores the error and schedules its report.
   */
  FailedReply(const QUrl& url, const NetworkError code, const QString& reason, QObject* parent)
    : QNetworkReply(parent)
  {
    setUrl(url);
    setError(code, reason);
    open(QIODevice::ReadOnly);
    QTimer::singleShot(0, this, [this, code] {
      setFinished(true);
      Q_EMIT errorOccurred(code);
      Q_EMIT finished();
    });
  }

  /**
   * @brief Nothing is in flight, so there is nothing to stop.
   */
  void abort() override {}

protected:
  /**
   * @brief There is never any data.
   */
  qint64 readData(char* data, qint64 maxSize) override
  {
    Q_UNUSED(data);
    Q_UNUSED(maxSize);
    return -1;
  }
};
}  // namespace

//--------------------------------------------------------------------------------------------------
// Channels
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reads a location the way a person writes one: an absolute path is a file, anything
 *        else is a URL. Without this a Windows path such as C:/updates would be taken for a
 *        URL whose scheme is "c".
 */
QUrl Transport::toUrl(const QString& location)
{
  if (QFileInfo(location).isAbsolute())
    return QUrl::fromLocalFile(location);

  return QUrl(location);
}

/**
 * @brief Returns true for a channel that is the machine itself or a share it can reach.
 */
bool Transport::isLocal(const QUrl& url)
{
  const QString scheme = url.scheme();
  return scheme == QLatin1String("file") || scheme == QLatin1String("smb");
}

/**
 * @brief Returns true for a channel that proves where its data came from.
 */
bool Transport::isSecure(const QUrl& url)
{
  return isLocal(url) || url.scheme() == QLatin1String("https");
}

/**
 * @brief Returns true for a URL get() can fetch.
 */
bool Transport::isSupported(const QUrl& url)
{
  static const QStringList schemes = {
    QStringLiteral("https"),
    QStringLiteral("http"),
    QStringLiteral("ftp"),
    QStringLiteral("file"),
    QStringLiteral("smb"),
  };

  return url.isValid() && schemes.contains(url.scheme());
}

/**
 * @brief Returns true for a URL that is safe to hand to the user's browser. Anything else a
 *        definitions file names (file, a custom scheme) would make the desktop launch it.
 */
bool Transport::isBrowsable(const QUrl& url)
{
  if (!url.isValid() || url.host().isEmpty())
    return false;

  return url.scheme() == QLatin1String("https") || url.scheme() == QLatin1String("http");
}

/**
 * @brief Returns true for 64 hexadecimal digits, the only form a SHA-256 is accepted in.
 */
bool Transport::isSha256(const QString& checksum)
{
  if (checksum.size() != kSha256HexLength)
    return false;

  for (const QChar digit : checksum) {
    const bool hex = digit.isDigit() || (digit >= QLatin1Char('a') && digit <= QLatin1Char('f'))
                  || (digit >= QLatin1Char('A') && digit <= QLatin1Char('F'));
    if (!hex)
      return false;
  }

  return true;
}

//--------------------------------------------------------------------------------------------------
// Trust
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when definitions that prove where they came from send the download over
 *        a channel that proves nothing. That is allowed, as it always was, but only a SHA-256
 *        in the definitions then carries the trust the channel cannot, so the caller warns
 *        when there is none.
 */
bool Transport::isDowngrade(const QUrl& appcast, const QUrl& download)
{
  return isSecure(appcast) && isSupported(download) && !isSecure(download);
}

/**
 * @brief Decides whether the download a definitions file names may be fetched: over a channel
 *        the library speaks, and never from the machine or its shares when the definitions
 *        came from the network.
 */
bool Transport::downloadAllowed(const QUrl& appcast, const QUrl& download)
{
  if (!isSupported(download))
    return false;

  return !isLocal(download) || isLocal(appcast);
}

//--------------------------------------------------------------------------------------------------
// File shares
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when a mounted volume's device names the given server and share. macOS
 *        writes the device as //user@server/share and percent-encodes it, Linux as
 *        //server/share, and neither is consistent about case.
 */
bool Transport::mountMatches(const QString& device, const QString& host, const QString& share)
{
  if (host.isEmpty() || share.isEmpty())
    return false;

  QString path = QUrl::fromPercentEncoding(device.toUtf8());
  path.replace(QLatin1Char('\\'), QLatin1Char('/'));
  if (!path.startsWith(QLatin1String("//")))
    return false;

  const QStringList parts = path.mid(2).split(QLatin1Char('/'), Qt::SkipEmptyParts);
  if (parts.size() != 2)
    return false;

  const QString server = parts.at(0).section(QLatin1Char('@'), -1);
  return server.compare(host, Qt::CaseInsensitive) == 0
      && parts.at(1).compare(share, Qt::CaseInsensitive) == 0;
}

/**
 * @brief Turns an smb URL into the file URL the operating system serves it under, and leaves
 *        every other URL alone. Windows reads a UNC path directly. Elsewhere the share has to be
 *        mounted already; when it is not, the result is an invalid URL and the fetch fails with
 *        a message that says so.
 */
QUrl Transport::resolveShare(const QUrl& url)
{
  if (url.scheme() != QLatin1String("smb"))
    return url;

  const QString share = url.path().section(QLatin1Char('/'), 1, 1);
  const QString rest  = url.path().section(QLatin1Char('/'), 2);
  if (url.host().isEmpty() || share.isEmpty() || rest.contains(QLatin1String("..")))
    return QUrl();

#ifdef Q_OS_WIN
  return QUrl::fromLocalFile(QStringLiteral("//%1/%2/%3").arg(url.host(), share, rest));
#else
  const QList<QStorageInfo> volumes = QStorageInfo::mountedVolumes();
  for (const QStorageInfo& volume : volumes) {
    const QString type = QString::fromLatin1(volume.fileSystemType()).toLower();
    if (!type.startsWith(QLatin1String("smb")) && type != QLatin1String("cifs"))
      continue;

    if (mountMatches(QString::fromUtf8(volume.device()), url.host(), share))
      return QUrl::fromLocalFile(volume.rootPath() + QLatin1Char('/') + rest);
  }

  return QUrl();
#endif
}

//--------------------------------------------------------------------------------------------------
// Fetching
//--------------------------------------------------------------------------------------------------

/**
 * @brief Starts fetching a URL over the channel its scheme names. The reply belongs to the
 *        manager and always finishes, with an error when the URL cannot be fetched at all.
 *        Credentials travel in the URL: the network stack offers them only when the server
 *        asks, and the FTP client logs in with them.
 */
QNetworkReply* Transport::get(QNetworkAccessManager& manager,
                              const QUrl& url,
                              const QString& userAgent,
                              const QString& userName,
                              const QString& password)
{
  if (!isSupported(url))
    return new FailedReply(url,
                           QNetworkReply::ProtocolUnknownError,
                           QObject::tr("Updates cannot be fetched from \"%1\"").arg(url.scheme()),
                           &manager);

  QUrl target = resolveShare(url);
  if (!target.isValid())
    return new FailedReply(url,
                           QNetworkReply::ContentNotFoundError,
                           QObject::tr("The share %1 is not mounted").arg(url.host() + url.path()),
                           &manager);

  if (!userName.isEmpty() && !isLocal(target)) {
    target.setUserName(userName);
    target.setPassword(password);
  }

  if (target.scheme() == QLatin1String("ftp"))
    return new FtpReply(target, &manager);

  QNetworkRequest request(target);
  request.setTransferTimeout(kTransferTimeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  if (!userAgent.isEmpty())
    request.setRawHeader("User-Agent", userAgent.toUtf8());

  return manager.get(request);
}

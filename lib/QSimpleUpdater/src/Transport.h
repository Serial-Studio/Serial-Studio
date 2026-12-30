/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QString>
#include <QUrl>

class QNetworkReply;
class QNetworkAccessManager;

/**
 * @brief The channels an update can travel through, and the rules for trusting them.
 *
 * Every fetch of the library, the definitions file and the update itself, starts in get(). It
 * picks the channel from the scheme of the URL and always hands back a QNetworkReply, so the
 * callers handle a web server, an FTP server and a file share the same way:
 *
 *  - http, https: QNetworkAccessManager, with Qt's proxy settings and redirects that never
 *    downgrade.
 *  - ftp: FtpReply, a small passive-mode client, because Qt 6 has none.
 *  - file: QNetworkAccessManager reads local files, which covers a UNC path on Windows and
 *    a share mounted anywhere else.
 *  - smb: resolved to a file URL first (resolveShare()). The operating system does the SMB
 *    work and the authentication; the library never speaks SMB itself.
 *
 * A location that is an absolute path instead of a URL (C:/updates/app.json, a UNC path,
 * /mnt/updates/app.json) is read as a file (toUrl()).
 *
 * The predicates sort the channels by what they prove. A local channel (file, smb) is trusted
 * like the machine it is on. A secure channel (https, or local) proves where the data came from.
 * The rest (http, ftp) is cleartext that anyone on the path can rewrite. downloadAllowed() turns
 * that into the rule for the download URL a definitions file names, and isDowngrade() names
 * the case that is allowed but deserves a SHA-256: secure definitions, cleartext download.
 */
namespace Transport {
[[nodiscard]] bool isLocal(const QUrl& url);
[[nodiscard]] bool isSecure(const QUrl& url);
[[nodiscard]] bool isSupported(const QUrl& url);
[[nodiscard]] bool isBrowsable(const QUrl& url);
[[nodiscard]] bool isSha256(const QString& checksum);
[[nodiscard]] QUrl toUrl(const QString& location);
[[nodiscard]] QUrl resolveShare(const QUrl& url);
[[nodiscard]] bool mountMatches(const QString& device, const QString& host, const QString& share);
[[nodiscard]] bool isDowngrade(const QUrl& appcast, const QUrl& download);
[[nodiscard]] bool downloadAllowed(const QUrl& appcast, const QUrl& download);
[[nodiscard]] QNetworkReply* get(QNetworkAccessManager& manager,
                                 const QUrl& url,
                                 const QString& userAgent,
                                 const QString& userName,
                                 const QString& password);
}  // namespace Transport

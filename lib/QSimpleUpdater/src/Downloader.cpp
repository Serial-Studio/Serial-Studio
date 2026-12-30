/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include "Downloader.h"

#include <QApplication>
#include <QAuthenticator>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>

#include "AuthenticateDialog.h"
#include "QsuAssert.h"
#include "Transport.h"
#include "ui_Downloader.h"

static constexpr int kIconSize       = 48;
static constexpr int kIconSpacing    = 16;
static constexpr qint64 kKilobyte    = 1024;
static constexpr qint64 kMegabyte    = 1024 * kKilobyte;
static constexpr qint64 kGigabyte    = 1024 * kMegabyte;
static constexpr qreal kSecondsInMin = 60;
static constexpr qreal kSecondsInHr  = 3600;

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the dialog. Q_INIT_RESOURCE makes the icon resolve when the library is linked
 *        statically, and the layout is activated before the size is fixed because a size hint
 *        taken earlier is not valid yet.
 */
Downloader::Downloader(QWidget* parent)
  : QWidget(parent)
  , m_downloadDir(QDir::homePath() + QStringLiteral("/Downloads/"))
  , m_startTime(0)
  , m_mandatoryUpdate(false)
  , m_useCustomProcedures(false)
  , m_ui(new Ui::Downloader)
  , m_reply(nullptr)
  , m_manager(new QNetworkAccessManager())
{
  Q_INIT_RESOURCE(qsimpleupdater);

  m_ui->setupUi(this);
  m_ui->updater_icon->setFixedSize(kIconSize, kIconSize);
  m_ui->updater_icon->setScaledContents(true);
  if (auto* row = qobject_cast<QHBoxLayout*>(m_ui->widget->layout()))
    row->setSpacing(kIconSpacing);

  setWindowIcon(QIcon());
  setWindowFlags(Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint);

  m_ui->openButton->setEnabled(false);
  m_ui->openButton->setVisible(false);

  connect(m_ui->stopButton, &QPushButton::clicked, this, &Downloader::cancelDownload);
  connect(m_ui->openButton, &QPushButton::clicked, this, &Downloader::installUpdate);
  connect(
    m_manager, &QNetworkAccessManager::authenticationRequired, this, &Downloader::authenticate);
  connect(m_manager,
          &QNetworkAccessManager::proxyAuthenticationRequired,
          this,
          &Downloader::authenticateProxy);

  if (layout())
    layout()->activate();

  setFixedSize(minimumSizeHint());
}

/**
 * @brief Forgets the reply first, so its last signals find no one, then frees the form and the
 *        manager, which takes its replies with it.
 */
Downloader::~Downloader()
{
  m_reply = nullptr;
  delete m_ui;
  delete m_manager;
}

//--------------------------------------------------------------------------------------------------
// Settings
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the directory the update is saved in.
 */
QString Downloader::downloadDir() const
{
  return m_downloadDir.absolutePath();
}

/**
 * @brief Returns true when the application installs the downloaded file itself.
 */
bool Downloader::useCustomInstallProcedures() const
{
  return m_useCustomProcedures;
}

/**
 * @brief Sets the URL of the definitions file, which the signals carry so the application can
 *        tell its updaters apart. It is not the URL of the download.
 */
void Downloader::setUrlId(const QString& url)
{
  m_url = url;
}

/**
 * @brief Sets the name the file is saved under, reduced to its last component, with a
 *        fallback for a URL that ends in none.
 */
void Downloader::setFileName(const QString& file)
{
  m_fileName = QFileInfo(file).fileName();
  if (m_fileName.isEmpty())
    m_fileName = QStringLiteral("QSU_Update.bin");
}

/**
 * @brief Sets the SHA-256 the finished file must have, or nothing to skip the check.
 */
void Downloader::setChecksum(const QString& sha256)
{
  m_checksum = sha256.trimmed().toLower();
}

/**
 * @brief Sets the User-Agent sent to web servers.
 */
void Downloader::setUserAgentString(const QString& agent)
{
  m_userAgentString = agent;
}

/**
 * @brief Sets the directory the update is saved in.
 */
void Downloader::setDownloadDir(const QString& downloadDir)
{
  if (m_downloadDir.absolutePath() != downloadDir)
    m_downloadDir.setPath(downloadDir);
}

/**
 * @brief Sets whether backing out of the update closes the application.
 */
void Downloader::setMandatoryUpdate(const bool mandatory_update)
{
  m_mandatoryUpdate = mandatory_update;
}

/**
 * @brief Sets whether the application installs the downloaded file itself. When it does, the
 *        dialog closes after the download and nothing is opened.
 */
void Downloader::setUseCustomInstallProcedures(const bool custom)
{
  m_useCustomProcedures = custom;
}

/**
 * @brief Sets the user name and password offered to a server that asks for them.
 */
void Downloader::setCredentials(const QString& userName, const QString& password)
{
  m_userName = userName;
  m_password = password;
}

//--------------------------------------------------------------------------------------------------
// Formatting
//--------------------------------------------------------------------------------------------------

/**
 * @brief Writes a byte count the way a person reads it, with one decimal from a kilobyte up,
 *        so a 1.9 MB file is not announced as 1 MB.
 */
QString Downloader::formatSize(const qint64 bytes)
{
  if (bytes < kKilobyte)
    return tr("%1 bytes").arg(qMax<qint64>(bytes, 0));

  if (bytes < kMegabyte)
    return tr("%1 KB").arg(QString::number(static_cast<qreal>(bytes) / kKilobyte, 'f', 1));

  if (bytes < kGigabyte)
    return tr("%1 MB").arg(QString::number(static_cast<qreal>(bytes) / kMegabyte, 'f', 1));

  return tr("%1 GB").arg(QString::number(static_cast<qreal>(bytes) / kGigabyte, 'f', 1));
}

/**
 * @brief Writes a remaining time in the largest unit that fits: hours past two hours, minutes
 *        past one minute, seconds below.
 */
QString Downloader::formatTimeRemaining(const qreal seconds)
{
  if (seconds > 2 * kSecondsInHr) {
    const int hours = qRound(seconds / kSecondsInHr);
    return hours > 1 ? tr("about %1 hours").arg(hours) : tr("about one hour");
  }

  if (seconds > kSecondsInMin) {
    const int minutes = qRound(seconds / kSecondsInMin);
    return minutes > 1 ? tr("%1 minutes").arg(minutes) : tr("1 minute");
  }

  const int rounded = qRound(qMax<qreal>(seconds, 0));
  return rounded > 1 ? tr("%1 seconds").arg(rounded) : tr("1 second");
}

/**
 * @brief Returns the file name a Content-Disposition header suggests, reduced to its last
 *        component so that "filename=../../evil" cannot leave the download directory. Empty
 *        when the header names none.
 */
QString Downloader::fileNameFromDisposition(const QString& header)
{
  static const QRegularExpression pattern(QStringLiteral(R"rx(filename\s*=\s*"?([^";]+)"?)rx"));

  const QRegularExpressionMatch match = pattern.match(header);
  if (!match.hasMatch())
    return QString();

  QString name = match.captured(1).trimmed();
  name.replace(QLatin1Char('\\'), QLatin1Char('/'));
  name = QFileInfo(name).fileName();
  return (name == QLatin1String(".") || name == QLatin1String("..")) ? QString() : name;
}

//--------------------------------------------------------------------------------------------------
// Downloading
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns where the file is written while it arrives.
 */
QString Downloader::partialPath() const
{
  return m_downloadDir.filePath(m_fileName + QStringLiteral(".part"));
}

/**
 * @brief Starts downloading a file and shows the dialog. A download that is still running is
 *        dropped, leftovers of an earlier one are removed, and each reply reports through
 *        connections that name it, so a reply that was dropped can never be taken for the
 *        current one.
 */
void Downloader::startDownload(const QUrl& url)
{
  dropReply();
  if (m_fileName.isEmpty())
    setFileName(QFileInfo(url.path()).fileName());

  m_ui->progressBar->setRange(0, 100);
  m_ui->progressBar->setValue(0);
  m_ui->openButton->setVisible(false);
  m_ui->stopButton->setText(tr("Stop"));
  m_ui->downloadLabel->setText(tr("Downloading updates"));
  m_ui->timeLabel->setText(tr("Time remaining") + QStringLiteral(": ") + tr("unknown"));
  showNormal();

  if (!m_downloadDir.exists() && !m_downloadDir.mkpath(QStringLiteral("."))) {
    fail(tr("Cannot create the folder %1").arg(m_downloadDir.absolutePath()));
    return;
  }

  QFile::remove(partialPath());
  QFile::remove(m_downloadDir.filePath(m_fileName));

  QNetworkReply* reply = Transport::get(*m_manager, url, m_userAgentString, m_userName, m_password);
  QSU_ASSERT(reply != nullptr, return);

  m_reply     = reply;
  m_startTime = QDateTime::currentSecsSinceEpoch();

  connect(reply, &QNetworkReply::finished, this, [this, reply] {
    if (reply == m_reply)
      finished();
  });
  connect(reply, &QNetworkReply::metaDataChanged, this, [this, reply] {
    if (reply == m_reply)
      metaDataChanged();
  });
  connect(reply, &QNetworkReply::downloadProgress, this, [this, reply](qint64 got, qint64 total) {
    if (reply == m_reply)
      updateProgress(got, total);
  });
}

/**
 * @brief Stops the current download, if any. The reply is forgotten before it is aborted, so
 *        the finished() an abort raises is ignored.
 */
void Downloader::dropReply()
{
  if (!m_reply)
    return;

  QNetworkReply* reply = m_reply;
  m_reply              = nullptr;
  reply->abort();
  reply->deleteLater();
}

/**
 * @brief Takes the file name the server suggests, when it suggests one before data arrived.
 *        Once bytes are on disk under the current name, the name stays.
 */
void Downloader::metaDataChanged()
{
  QSU_ASSERT(m_reply != nullptr, return);

  const QVariant header = m_reply->header(QNetworkRequest::ContentDispositionHeader);
  if (!header.isValid() || QFile::exists(partialPath()))
    return;

  const QString decoded = QString::fromUtf8(QByteArray::fromPercentEncoding(header.toByteArray()));
  const QString name    = fileNameFromDisposition(decoded);
  if (!name.isEmpty())
    setFileName(name);
}

/**
 * @brief Shows how far the download is and writes what arrived to disk. A server that does not
 *        say how large the file is gets a busy indicator instead of a percentage.
 */
void Downloader::updateProgress(const qint64 received, const qint64 total)
{
  if (total > 0) {
    const qint64 elapsed = QDateTime::currentSecsSinceEpoch() - m_startTime;
    m_ui->progressBar->setRange(0, 100);
    m_ui->progressBar->setValue(static_cast<int>((received * 100) / total));
    m_ui->downloadLabel->setText(tr("Downloading updates") + QStringLiteral(" (")
                                 + formatSize(received) + QLatin1Char(' ') + tr("of")
                                 + QLatin1Char(' ') + formatSize(total) + QLatin1Char(')'));

    if (elapsed > 0 && received > 0) {
      const qreal speed = static_cast<qreal>(received) / static_cast<qreal>(elapsed);
      m_ui->timeLabel->setText(tr("Time remaining") + QStringLiteral(": ")
                               + formatTimeRemaining(static_cast<qreal>(total - received) / speed));
    }
  }

  else {
    m_ui->progressBar->setRange(0, 0);
    m_ui->downloadLabel->setText(tr("Downloading Updates") + QStringLiteral("..."));
    m_ui->timeLabel->setText(QStringLiteral("%1: %2").arg(tr("Time Remaining"), tr("Unknown")));
  }

  if (!saveFile())
    fail(tr("Cannot write the update to %1").arg(m_downloadDir.absolutePath()));
}

/**
 * @brief Appends what the reply has received to the partial file. Returns false when the file
 *        cannot be opened or takes fewer bytes than it was given, which is a full disk.
 */
bool Downloader::saveFile()
{
  QSU_ASSERT(m_reply != nullptr, return false);

  const QByteArray chunk = m_reply->readAll();
  if (chunk.isEmpty())
    return true;

  QFile file(partialPath());
  if (!file.open(QIODevice::WriteOnly | QIODevice::Append))
    return false;

  return file.write(chunk) == chunk.size() && file.flush();
}

/**
 * @brief Returns true when no SHA-256 was asked for, or when the partial file has the one that
 *        was. A checksum that is not a SHA-256 at all matches nothing.
 */
bool Downloader::checksumMatches() const
{
  if (m_checksum.isEmpty())
    return true;

  QFile file(partialPath());
  if (!Transport::isSha256(m_checksum) || !file.open(QIODevice::ReadOnly))
    return false;

  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&file))
    return false;

  return QString::fromLatin1(hash.result().toHex()) == m_checksum;
}

/**
 * @brief Ends a download: writes the last bytes, verifies the file, gives it its final name
 *        and only then announces it. A file that arrived empty is a failure too, because
 *        there is nothing to install, and a file already under the final name is replaced:
 *        the server may have renamed the download after the old leftovers were cleared.
 */
void Downloader::finished()
{
  QSU_ASSERT(m_reply != nullptr, return);

  if (m_reply->error() != QNetworkReply::NoError) {
    fail(m_reply->errorString());
    return;
  }

  const bool saved = saveFile();
  dropReply();

  const QString target = m_downloadDir.filePath(m_fileName);
  if (!saved)
    fail(tr("Cannot write the update to %1").arg(m_downloadDir.absolutePath()));
  else if (!QFile::exists(partialPath()))
    fail(tr("The server sent an empty file"));
  else if (!checksumMatches())
    fail(tr("The downloaded file does not match its checksum and was deleted"));
  else if (QFile::exists(target) && !QFile::remove(target))
    fail(tr("Cannot replace the existing file %1").arg(target));
  else if (!QFile::rename(partialPath(), target))
    fail(tr("Cannot save the update as %1").arg(target));
  else {
    Q_EMIT downloadFinished(m_url, target);
    installUpdate();
    setVisible(false);
  }
}

/**
 * @brief Ends a download that cannot be completed: nothing is left on disk, the dialog says
 *        why and offers to close, and the application is told through downloadFailed().
 */
void Downloader::fail(const QString& reason)
{
  dropReply();
  QFile::remove(partialPath());

  m_ui->progressBar->setRange(0, 100);
  m_ui->progressBar->setValue(0);
  m_ui->stopButton->setText(tr("Close"));
  m_ui->downloadLabel->setText(tr("The update could not be downloaded"));
  m_ui->timeLabel->setText(reason);

  qWarning("QSimpleUpdater: download failed: %s", qPrintable(reason));
  Q_EMIT downloadFailed(m_url, reason);
}

//--------------------------------------------------------------------------------------------------
// Installing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Hands the downloaded file to the desktop, which runs an installer or mounts an image.
 */
void Downloader::openDownload()
{
  const QString path = m_downloadDir.filePath(m_fileName);
  if (m_fileName.isEmpty() || !QFile::exists(path)) {
    QMessageBox::critical(
      this, tr("Error"), tr("Cannot find downloaded update!"), QMessageBox::Close);
    return;
  }

  if (!QDesktopServices::openUrl(QUrl::fromLocalFile(path)))
    qWarning("QSimpleUpdater: nothing on this system opens %s", qPrintable(path));
}

/**
 * @brief Asks the user whether to install now. Agreeing opens the file; declining leaves an
 *        Open button in the dialog for later, or closes the application when the update is
 *        mandatory. Does nothing when the application installs the file itself.
 */
void Downloader::installUpdate()
{
  if (useCustomInstallProcedures())
    return;

  m_ui->stopButton->setText(tr("Close"));
  m_ui->downloadLabel->setText(tr("Download complete!"));
  m_ui->timeLabel->setText(tr("The installer opens separately") + QStringLiteral("..."));

  QString text = tr("In order to install the update, you may need to quit the application.");
  if (m_mandatoryUpdate)
    text = tr("In order to install the update, you may need to "
              "quit the application. This is a mandatory update, exiting now "
              "will close the application.");

  QMessageBox box;
  box.setIcon(QMessageBox::Question);
  box.setText(QStringLiteral("<h3>%1</h3>").arg(text));
  box.setInformativeText(tr("Click \"OK\" to begin installing the update"));
  box.setStandardButtons(QMessageBox::Ok | QMessageBox::Cancel);
  box.setDefaultButton(QMessageBox::Ok);

  if (box.exec() == QMessageBox::Ok) {
    openDownload();
    return;
  }

  if (m_mandatoryUpdate)
    QApplication::quit();

  m_ui->openButton->setEnabled(true);
  m_ui->openButton->setVisible(true);
  m_ui->timeLabel->setText(tr("Click the \"Open\" button to apply the update"));
}

/**
 * @brief Handles the Stop button, which reads Close once nothing is downloading. A running
 *        download is stopped only after the user confirms, and the partial file goes with it.
 *        Backing out of a mandatory update closes the application.
 */
void Downloader::cancelDownload()
{
  if (m_reply && !m_reply->isFinished()) {
    QString text = tr("Are you sure you want to cancel the download?");
    if (m_mandatoryUpdate)
      text = tr("Are you sure you want to cancel the download? This is a "
                "mandatory update, exiting now will close the application");

    QMessageBox box;
    box.setWindowTitle(tr("Updater"));
    box.setIcon(QMessageBox::Question);
    box.setStandardButtons(QMessageBox::Yes | QMessageBox::No);
    box.setText(text);
    if (box.exec() != QMessageBox::Yes)
      return;

    dropReply();
    QFile::remove(partialPath());
  }

  hide();
  if (m_mandatoryUpdate)
    QApplication::quit();
}

//--------------------------------------------------------------------------------------------------
// Authentication
//--------------------------------------------------------------------------------------------------

/**
 * @brief A server asked for credentials the URL did not carry, or refused the ones it did.
 */
void Downloader::authenticate(QNetworkReply* reply, QAuthenticator* authenticator)
{
  Q_UNUSED(reply);
  askCredentials(authenticator);
}

/**
 * @brief A proxy between the application and the server asked for credentials.
 */
void Downloader::authenticateProxy(const QNetworkProxy& proxy, QAuthenticator* authenticator)
{
  Q_UNUSED(proxy);
  askCredentials(authenticator);
}

/**
 * @brief Asks the user for a name and a password. Leaving the authenticator untouched, which
 *        is what cancelling does, makes the request fail with an authentication error.
 */
void Downloader::askCredentials(QAuthenticator* authenticator)
{
  QSU_ASSERT(authenticator != nullptr, return);

  AuthenticateDialog dialog(this);
  dialog.setUserName(authenticator->user());
  dialog.setPassword(authenticator->password());
  if (dialog.exec() != QDialog::Accepted)
    return;

  authenticator->setUser(dialog.userName());
  authenticator->setPassword(dialog.password());
}

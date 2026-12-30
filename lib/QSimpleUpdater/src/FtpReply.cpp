/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include "FtpReply.h"

#include <cstring>
#include <QNetworkRequest>
#include <QTcpSocket>
#include <QTimer>

#include "QsuAssert.h"

static constexpr int kDefaultPort    = 21;
static constexpr int kMaxPort        = 65535;
static constexpr int kIdleTimeoutMs  = 30000;
static constexpr int kMaxLineLength  = 4096;
static constexpr int kMaxLinesPerRun = 64;

//--------------------------------------------------------------------------------------------------
// Constructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Prepares the reply and starts it from the event loop, so the caller can connect to it
 *        before anything is reported.
 */
FtpReply::FtpReply(const QUrl& url, QObject* parent)
  : QNetworkReply(parent)
  , m_step(Step::Greeting)
  , m_total(-1)
  , m_received(0)
  , m_dataClosed(false)
  , m_triedLegacyPassive(false)
  , m_transferConfirmed(false)
  , m_timer(new QTimer(this))
  , m_data(new QTcpSocket(this))
  , m_control(new QTcpSocket(this))
  , m_path(url.path(QUrl::FullyDecoded).toUtf8())
{
  setUrl(url);
  setRequest(QNetworkRequest(url));
  setOperation(QNetworkAccessManager::GetOperation);
  open(QIODevice::ReadOnly);

  m_timer->setSingleShot(true);
  m_timer->setInterval(kIdleTimeoutMs);

  connect(m_timer, &QTimer::timeout, this, &FtpReply::onTimeout);
  connect(m_data, &QTcpSocket::readyRead, this, &FtpReply::onDataReadyRead);
  connect(m_data, &QTcpSocket::disconnected, this, &FtpReply::onDataClosed);
  connect(m_data, &QTcpSocket::errorOccurred, this, &FtpReply::onDataError);
  connect(m_control, &QTcpSocket::readyRead, this, &FtpReply::onControlReadyRead);
  connect(m_control, &QTcpSocket::errorOccurred, this, &FtpReply::onControlError);

  QTimer::singleShot(0, this, &FtpReply::start);
}

//--------------------------------------------------------------------------------------------------
// QNetworkReply interface
//--------------------------------------------------------------------------------------------------

/**
 * @brief The data arrives once and cannot be rewound.
 */
bool FtpReply::isSequential() const
{
  return true;
}

/**
 * @brief Returns what was received and not read yet.
 */
qint64 FtpReply::bytesAvailable() const
{
  return m_buffer.size() + QNetworkReply::bytesAvailable();
}

/**
 * @brief Stops the transfer. finished() follows at once, with OperationCanceledError.
 */
void FtpReply::abort()
{
  fail(OperationCanceledError, tr("The transfer was canceled"));
}

/**
 * @brief Hands received bytes to the reader, and reports the end once the transfer is over.
 */
qint64 FtpReply::readData(char* data, qint64 maxSize)
{
  QSU_ASSERT(data != nullptr && maxSize >= 0, return -1);

  const qint64 count = qMin<qint64>(maxSize, m_buffer.size());
  if (count == 0)
    return isFinished() ? -1 : 0;

  std::memcpy(data, m_buffer.constData(), static_cast<size_t>(count));
  m_buffer.remove(0, static_cast<qsizetype>(count));
  return count;
}

//--------------------------------------------------------------------------------------------------
// Parsing
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the code of a final reply line ("226 Done"), or -1 for a line that is not one:
 *        a line of a multi-line reply ("220-Welcome") or text without a code.
 */
int FtpReply::replyCode(const QByteArray& line)
{
  if (line.size() < 3)
    return -1;

  if (line.size() > 3 && line.at(3) != ' ')
    return -1;

  bool ok        = false;
  const int code = line.left(3).toInt(&ok);
  return (ok && code >= 100 && code <= 599) ? code : -1;
}

/**
 * @brief Returns the data port a passive reply names, or -1. EPSV answers "(|||port|)" and PASV
 *        "(h1,h2,h3,h4,p1,p2)"; the address of the latter is ignored on purpose.
 */
int FtpReply::passivePort(const QByteArray& line)
{
  const qsizetype open  = line.indexOf('(');
  const qsizetype close = line.indexOf(')', open + 1);
  if (open < 0 || close < 0)
    return -1;

  bool ok                 = false;
  int port                = -1;
  const QByteArray inside = line.mid(open + 1, close - open - 1);
  const auto fields       = inside.split(',');
  if (fields.size() == 6) {
    bool lowOk     = false;
    const int high = fields.at(4).trimmed().toInt(&ok);
    const int low  = fields.at(5).trimmed().toInt(&lowOk);
    ok             = ok && lowOk && high >= 0 && high <= 255 && low >= 0 && low <= 255;
    port           = high * 256 + low;
  }

  else if (inside.size() > 4 && inside.startsWith("|||") && inside.endsWith('|'))
    port = inside.mid(3, inside.size() - 4).toInt(&ok);

  return (ok && port > 0 && port <= kMaxPort) ? port : -1;
}

/**
 * @brief Returns false for text that would end the command it is sent in and begin another.
 */
bool FtpReply::isCleanArgument(const QString& argument)
{
  return !argument.contains(QLatin1Char('\r')) && !argument.contains(QLatin1Char('\n'));
}

//--------------------------------------------------------------------------------------------------
// Conversation
//--------------------------------------------------------------------------------------------------

/**
 * @brief Connects to the server, unless the URL carries something that must not reach it.
 */
void FtpReply::start()
{
  if (m_step == Step::Done)
    return;

  const QUrl target = url();
  const bool clean  = isCleanArgument(QString::fromUtf8(m_path))
                   && isCleanArgument(target.userName(QUrl::FullyDecoded))
                   && isCleanArgument(target.password(QUrl::FullyDecoded));
  if (!clean || m_path.isEmpty() || target.host().isEmpty()) {
    fail(ProtocolInvalidOperationError, tr("The FTP address is not valid"));
    return;
  }

  m_timer->start();
  m_control->connectToHost(target.host(), static_cast<quint16>(target.port(kDefaultPort)));
}

/**
 * @brief Sends one command and records which answer is awaited.
 */
void FtpReply::send(const QByteArray& command, const Step next)
{
  QSU_ASSERT(m_step != Step::Done, return);

  m_step = next;
  m_timer->start();
  if (m_control->write(command + "\r\n") < 0)
    fail(ProtocolFailure, m_control->errorString());
}

/**
 * @brief Reads the complete reply lines that arrived. The count per run is capped so a server
 *        that never stops talking cannot hold the event loop; what is left is read on the next
 *        run. A line longer than any real reply ends the transfer.
 */
void FtpReply::onControlReadyRead()
{
  for (int i = 0; i < kMaxLinesPerRun && m_step != Step::Done && m_control->canReadLine(); ++i) {
    const QByteArray line = m_control->readLine(kMaxLineLength).trimmed();
    const int code        = replyCode(line);
    if (code < 0)
      continue;

    m_timer->start();
    if (m_step <= Step::Binary)
      handleLogin(code);
    else
      handleTransfer(code, line);
  }

  if (m_step == Step::Done)
    return;

  if (m_control->canReadLine())
    QTimer::singleShot(0, this, &FtpReply::onControlReadyRead);
  else if (m_control->bytesAvailable() > kMaxLineLength)
    fail(ProtocolFailure, tr("The FTP server sent a reply that is too long"));
}

/**
 * @brief Walks through the greeting, the login and the switch to binary. An intermediate
 *        reply (1xx) only says to keep waiting.
 */
void FtpReply::handleLogin(const int code)
{
  if (code < 200)
    return;

  const QUrl target         = url();
  const QString name        = target.userName(QUrl::FullyDecoded);
  const QString secret      = target.password(QUrl::FullyDecoded);
  const QByteArray user     = name.isEmpty() ? QByteArray("anonymous") : name.toUtf8();
  const QByteArray password = name.isEmpty() ? QByteArray("anonymous@") : secret.toUtf8();

  if (m_step == Step::Greeting && code == 220)
    send("USER " + user, Step::User);
  else if (m_step == Step::User && code == 331)
    send("PASS " + password, Step::Password);
  else if ((m_step == Step::User || m_step == Step::Password) && (code == 230 || code == 202))
    send("TYPE I", Step::Binary);
  else if (m_step == Step::Binary && code == 200)
    send("SIZE " + m_path, Step::Size);
  else if (m_step == Step::User || m_step == Step::Password)
    fail(AuthenticationRequiredError, tr("The FTP server refused the user name or password"));
  else
    fail(ProtocolFailure, tr("The FTP server refused the connection (%1)").arg(code));
}

/**
 * @brief Walks through the size, the passive data connection and the retrieval. A server
 *        without SIZE still serves the file, only the total stays unknown; one without EPSV is
 *        asked again with PASV.
 */
void FtpReply::handleTransfer(const int code, const QByteArray& line)
{
  if (m_step == Step::Size) {
    bool ok            = false;
    const qint64 total = line.mid(4).trimmed().toLongLong(&ok);
    m_total            = (code == 213 && ok && total >= 0) ? total : -1;
    send("EPSV", Step::Passive);
  }

  else if (m_step == Step::Passive && (code == 229 || code == 227))
    openDataConnection(passivePort(line));
  else if (m_step == Step::Passive && !m_triedLegacyPassive) {
    m_triedLegacyPassive = true;
    send("PASV", Step::Passive);
  }

  else if (m_step == Step::Retrieve && (code == 125 || code == 150))
    m_step = Step::Transfer;
  else if (m_step == Step::Transfer && (code == 226 || code == 250)) {
    m_transferConfirmed = true;
    complete();
  }

  else if (m_step == Step::Retrieve || m_step == Step::Transfer)
    fail(ContentNotFoundError, tr("The FTP server cannot send the file (%1)").arg(code));
  else
    fail(ProtocolFailure, tr("The FTP server does not offer passive mode"));
}

/**
 * @brief Opens the data connection to the host the control connection reached, on the port the
 *        server named, and asks for the file.
 */
void FtpReply::openDataConnection(const int port)
{
  if (port <= 0) {
    fail(ProtocolFailure, tr("The FTP server named no usable data port"));
    return;
  }

  m_data->connectToHost(m_control->peerAddress(), static_cast<quint16>(port));
  send("RETR " + m_path, Step::Retrieve);
}

//--------------------------------------------------------------------------------------------------
// Data
//--------------------------------------------------------------------------------------------------

/**
 * @brief Buffers what arrived on the data connection and reports the progress.
 */
void FtpReply::onDataReadyRead()
{
  if (m_step == Step::Done)
    return;

  const QByteArray chunk = m_data->readAll();
  if (chunk.isEmpty())
    return;

  m_timer->start();
  m_buffer.append(chunk);
  m_received += chunk.size();
  Q_EMIT downloadProgress(m_received, m_total);
  Q_EMIT readyRead();
}

/**
 * @brief The server closes the data connection after the last byte.
 */
void FtpReply::onDataClosed()
{
  onDataReadyRead();
  m_dataClosed = true;
  complete();
}

/**
 * @brief Finishes once the data connection is closed and the server confirmed the transfer;
 *        the two arrive in either order. A file shorter than the size the server announced was
 *        cut off and is an error.
 */
void FtpReply::complete()
{
  if (m_step == Step::Done || !m_dataClosed || !m_transferConfirmed)
    return;

  if (m_total >= 0 && m_received != m_total) {
    fail(RemoteHostClosedError, tr("The FTP transfer ended before the whole file arrived"));
    return;
  }

  m_step = Step::Done;
  m_timer->stop();
  m_control->write("QUIT\r\n");
  m_control->disconnectFromHost();

  setFinished(true);
  Q_EMIT finished();
}

//--------------------------------------------------------------------------------------------------
// Failure
//--------------------------------------------------------------------------------------------------

/**
 * @brief Ends the reply with an error, once. Step::Done is set before the sockets are closed
 *        so their own signals find nothing left to do.
 */
void FtpReply::fail(const NetworkError code, const QString& reason)
{
  if (m_step == Step::Done)
    return;

  m_step = Step::Done;
  m_timer->stop();
  m_data->abort();
  m_control->abort();

  setError(code, reason);
  setFinished(true);
  Q_EMIT errorOccurred(code);
  Q_EMIT finished();
}

/**
 * @brief The server said nothing for kIdleTimeoutMs.
 */
void FtpReply::onTimeout()
{
  fail(TimeoutError, tr("The FTP server stopped responding"));
}

/**
 * @brief A broken control connection ends the transfer.
 */
void FtpReply::onControlError(const QAbstractSocket::SocketError error)
{
  const bool refused = error == QAbstractSocket::ConnectionRefusedError;
  const bool unknown = error == QAbstractSocket::HostNotFoundError;
  const auto code    = refused ? ConnectionRefusedError
                     : unknown ? HostNotFoundError
                               : RemoteHostClosedError;
  fail(code, m_control->errorString());
}

/**
 * @brief A data connection that the server closes is the normal end of a file; anything else
 *        ends the transfer.
 */
void FtpReply::onDataError(const QAbstractSocket::SocketError error)
{
  if (error == QAbstractSocket::RemoteHostClosedError)
    return;

  fail(ProtocolFailure, m_data->errorString());
}

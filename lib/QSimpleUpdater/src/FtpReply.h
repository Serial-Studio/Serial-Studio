/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QAbstractSocket>
#include <QByteArray>
#include <QNetworkReply>

class QTimer;
class QTcpSocket;

/**
 * @brief Downloads one file from an FTP server and looks like any other network reply.
 *
 * Qt 6 has no FTP client, and updates in many organisations still sit on an FTP server. This is
 * the smallest client that fetches a file: it logs in (anonymously unless the URL names a user),
 * switches to binary, asks for the size, opens a passive data connection and retrieves the path.
 * The caller reads it through the QNetworkReply interface: downloadProgress(), readyRead(),
 * finished(), error().
 *
 * What it refuses, on purpose:
 *  - A path, user name or password with a line break, which would smuggle a second command.
 *  - The address a server names for the data connection. The data connection goes to the host
 *    the control connection reached, so a server cannot point the client at a third machine.
 *  - Active mode, which needs the server to connect back through the client's firewall.
 *  - A server that stops talking: the transfer ends after kIdleTimeoutMs without a byte.
 *
 * FTP is cleartext, the password included. The library fetches over it, and leaves the trust to
 * the SHA-256 in the definitions file, when there is one (Transport::isDowngrade()).
 */
class FtpReply : public QNetworkReply {
  Q_OBJECT

public:
  explicit FtpReply(const QUrl& url, QObject* parent = nullptr);

  [[nodiscard]] bool isSequential() const override;
  [[nodiscard]] qint64 bytesAvailable() const override;

  [[nodiscard]] static int replyCode(const QByteArray& line);
  [[nodiscard]] static int passivePort(const QByteArray& line);
  [[nodiscard]] static bool isCleanArgument(const QString& argument);

public slots:
  void abort() override;

protected:
  qint64 readData(char* data, qint64 maxSize) override;

private slots:
  void onTimeout();
  void onDataClosed();
  void onDataReadyRead();
  void onControlReadyRead();
  void onDataError(QAbstractSocket::SocketError error);
  void onControlError(QAbstractSocket::SocketError error);

private:
  enum class Step {
    Greeting,
    User,
    Password,
    Binary,
    Size,
    Passive,
    Retrieve,
    Transfer,
    Done
  };

  void start();
  void complete();
  void openDataConnection(int port);
  void handleLogin(int code);
  void handleTransfer(int code, const QByteArray& line);
  void send(const QByteArray& command, Step next);
  void fail(NetworkError code, const QString& reason);

private:
  Step m_step;
  qint64 m_total;
  qint64 m_received;
  bool m_dataClosed;
  bool m_triedLegacyPassive;
  bool m_transferConfirmed;
  QTimer* m_timer;
  QTcpSocket* m_data;
  QTcpSocket* m_control;
  QByteArray m_path;
  QByteArray m_buffer;
};

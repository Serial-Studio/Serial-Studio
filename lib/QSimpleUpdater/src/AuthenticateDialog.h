/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <QDialog>

namespace Ui {
class AuthenticateDialog;
}

/**
 * @brief Asks for the user name and password a server or a proxy demands.
 */
class AuthenticateDialog : public QDialog {
  Q_OBJECT

public:
  explicit AuthenticateDialog(QWidget* parent = nullptr);
  ~AuthenticateDialog() override;

  [[nodiscard]] QString userName() const;
  [[nodiscard]] QString password() const;

public slots:
  void setUserName(const QString& userName);
  void setPassword(const QString& password);

private:
  Ui::AuthenticateDialog* m_ui;
};

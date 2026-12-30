/*
 * Copyright (c) 2014-2026 Alex Spataru <alex_spataru@outlook.com>
 *
 * SPDX-License-Identifier: MIT
 */

#include "AuthenticateDialog.h"

#include "ui_AuthenticateDialog.h"

//--------------------------------------------------------------------------------------------------
// Constructor & destructor
//--------------------------------------------------------------------------------------------------

/**
 * @brief Builds the dialog from its form.
 */
AuthenticateDialog::AuthenticateDialog(QWidget* parent)
  : QDialog(parent), m_ui(new Ui::AuthenticateDialog)
{
  m_ui->setupUi(this);
}

/**
 * @brief Frees the form, which is not a QObject and so has no parent to do it.
 */
AuthenticateDialog::~AuthenticateDialog()
{
  delete m_ui;
}

//--------------------------------------------------------------------------------------------------
// Credentials
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the user name as typed.
 */
QString AuthenticateDialog::userName() const
{
  return m_ui->userLE->text();
}

/**
 * @brief Returns the password as typed.
 */
QString AuthenticateDialog::password() const
{
  return m_ui->passwordLE->text();
}

/**
 * @brief Fills in the user name, so a name the application already knows is not typed again.
 */
void AuthenticateDialog::setUserName(const QString& userName)
{
  m_ui->userLE->setText(userName);
}

/**
 * @brief Fills in the password.
 */
void AuthenticateDialog::setPassword(const QString& password)
{
  m_ui->passwordLE->setText(password);
}

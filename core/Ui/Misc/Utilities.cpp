/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include
 *   any Pro functionality.
 *
 * You must comply with the terms of one of these licenses, depending
 * on your use case.
 *
 * For GPL terms, see <https://www.gnu.org/licenses/gpl-3.0.html>
 * For commercial terms, see LICENSES/LicenseRef-SerialStudio-Commercial.txt.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later OR LicenseRef-SerialStudio-Commercial
 */

#include "Misc/Utilities.h"

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QDebug>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QGuiApplication>
#include <QIcon>
#include <QMessageBox>
#include <QPainter>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QSpacerItem>
#include <QSvgRenderer>
#include <QThread>
#include <QUrl>

#include "Core/AppInfo.h"
#include "Core/Bus/MessageBus.h"
#include "Core/Bus/Messages.h"
#include "Core/Services.h"
#include "Core/SSAssert.h"

//--------------------------------------------------------------------------------------------------
// Singleton access
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the singleton Utilities instance.
 */
Misc::Utilities& Misc::Utilities::instance()
{
  static Utilities singleton;
  return singleton;
}

//--------------------------------------------------------------------------------------------------
// Application control
//--------------------------------------------------------------------------------------------------

/**
 * @brief Restarts the application by relaunching the executable.
 */
void Misc::Utilities::rebootApplication()
{
  qApp->processEvents();
  QSettings().sync();

  QString exe      = QCoreApplication::applicationFilePath();
  QStringList args = QCoreApplication::arguments().mid(1);
  QProcess::startDetached(exe, args);

  qApp->exit();
}

//--------------------------------------------------------------------------------------------------
// Image handling
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns a @c QPixmap object with the appropiate resolution for the screen.
 */
QPixmap Misc::Utilities::getHiDpiPixmap(const QString& path)
{
  return QPixmap(hdpiImagePath(path));
}

/**
 * @brief Renders a monochrome SVG tinted to @a color so QWidget button icons follow the theme.
 */
QIcon Misc::Utilities::coloredSvgIcon(const QString& svgPath, const QColor& color)
{
  QSvgRenderer renderer(svgPath);
  if (!renderer.isValid())
    return QIcon(svgPath);

  const qreal dpr       = qApp->devicePixelRatio();
  const QRectF logical  = QRectF(0, 0, 32, 32);
  const QSize pixelSize = (logical.size() * dpr).toSize();

  QPixmap pixmap(pixelSize);
  pixmap.setDevicePixelRatio(dpr);
  pixmap.fill(Qt::transparent);

  QPainter painter(&pixmap);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);
  renderer.render(&painter, logical);
  painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
  painter.fillRect(logical, color);
  painter.end();

  return QIcon(pixmap);
}

//--------------------------------------------------------------------------------------------------
// User dialogs
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns a @c file path for the image with the appropiate resolution for the screen.
 */
QString Misc::Utilities::hdpiImagePath(const QString& path)
{
  const auto dpr  = qApp->devicePixelRatio();
  const int ratio = qMin<int>(2, static_cast<int>(ceil(dpr)));

  QString filename;
  auto list            = path.split(".");
  const auto extension = list.last();
  for (int i = 0; i < list.count() - 1; ++i)
    filename.append(list.at(i));

  filename.append(QStringLiteral("@"));
  filename.append(QString::number(ratio));
  filename.append(QStringLiteral("x."));
  filename.append(extension);

  return filename;
}

//--------------------------------------------------------------------------------------------------
// Core prompt seam
//--------------------------------------------------------------------------------------------------

/**
 * @brief The seam's message box: the Core enums are numerically QMessageBox's, so this is the
 *        existing dialog with its GUI-thread marshalling and offscreen short-circuit.
 */
int Misc::Utilities::promptMessage(const QString& text,
                                   const QString& informativeText,
                                   const Core::Prompt::Icon icon,
                                   const QString& windowTitle,
                                   const Core::Prompt::Buttons buttons,
                                   const Core::Prompt::Button defaultButton,
                                   const Core::Prompt::ButtonLabels& buttonLabels)
{
  ButtonTextMap texts;
  for (auto it = buttonLabels.constBegin(); it != buttonLabels.constEnd(); ++it)
    texts.insert(static_cast<QMessageBox::StandardButton>(it.key()), it.value());

  return showMessageBox(text,
                        informativeText,
                        static_cast<QMessageBox::Icon>(icon),
                        windowTitle,
                        QMessageBox::StandardButtons::fromInt(buttons.toInt()),
                        static_cast<QMessageBox::StandardButton>(defaultButton),
                        texts);
}

/**
 * @brief The seam's directory picker: a non-modal dialog that deletes itself on close and calls
 *        the handler only with a non-empty choice.
 */
void Misc::Utilities::promptDirectory(const QString& title,
                                      const QString& initialPath,
                                      DirectoryHandler onSelected)
{
  SS_ASSERT(onSelected != nullptr, return);
  auto* dialog = new QFileDialog(qApp->activeWindow(), title, initialPath);
  dialog->setFileMode(QFileDialog::Directory);
  dialog->setOption(QFileDialog::ShowDirsOnly, true);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  connect(dialog, &QFileDialog::fileSelected, dialog, [onSelected](const QString& path) {
    if (!path.isEmpty())
      onSelected(path);
  });
  dialog->open();
}

/**
 * @brief The seam's file reveal.
 */
void Misc::Utilities::revealInFileManager(const QString& path)
{
  revealFile(path);
}

/**
 * @brief Queues an informational message box for the next event-loop pass. Callers that cannot
 *        afford a nested modal loop under their own stack use this: a network reply handler
 *        (whose reply the loop can outlive) and an API command dispatch (whose client would wait
 *        for a human to click). Nothing is returned, because nobody is there to read an answer.
 */
void Misc::Utilities::postMessageBox(const QString& text,
                                     const QString& informativeText,
                                     QMessageBox::Icon icon,
                                     const QString& windowTitle)
{
  QMetaObject::invokeMethod(
    qApp,
    [text, informativeText, icon, windowTitle] {
      (void)showMessageBox(text, informativeText, icon, windowTitle);
    },
    Qt::QueuedConnection);
}

/**
 * @brief Shows a macOS-like message box; a QMessageBox on every platform because AppKit stops an
 *        NSAlert opened from its own terminate/close callbacks. A worker-thread caller is
 *        re-posted to the GUI thread and answered NoButton: building the dialog off the main
 *        thread aborts on macOS, and waiting would park the caller behind a modal loop.
 */
int Misc::Utilities::showMessageBox(const QString& text,
                                    const QString& informativeText,
                                    QMessageBox::Icon icon,
                                    const QString& windowTitle,
                                    QMessageBox::StandardButtons bt,
                                    QMessageBox::StandardButton defaultButton,
                                    const ButtonTextMap& buttonTexts,
                                    const MessageBoxHook& onOpen)
{
  if (qApp->platformName() == QLatin1String("offscreen"))
    return QMessageBox::Ok;

  if (QThread::currentThread() != qApp->thread()) {
    qWarning() << "[Utilities] Message box requested off the GUI thread:" << text
               << "-- showing it asynchronously.";
    QMetaObject::invokeMethod(
      qApp,
      [text, informativeText, icon, windowTitle, bt, defaultButton, buttonTexts, onOpen] {
        showMessageBox(
          text, informativeText, icon, windowTitle, bt, defaultButton, buttonTexts, onOpen);
      },
      Qt::QueuedConnection);
    return QMessageBox::NoButton;
  }

  if (icon == QMessageBox::Warning || icon == QMessageBox::Critical)
    Core::services().bus.publish<Core::Bus::AppEventRaised>(Core::Bus::kAppEventErrorDialogShown);

  QMessageBox box;
  box.setStandardButtons(bt);
  box.setWindowTitle(windowTitle);
  box.setWindowFlag(Qt::WindowStaysOnTopHint, true);
  if (defaultButton != QMessageBox::NoButton)
    box.setDefaultButton(defaultButton);

  box.setText(QStringLiteral("<h3>") + text + QStringLiteral("</h3>"));
  box.setInformativeText(informativeText);

  if (icon == QMessageBox::NoIcon)
    box.setIconPixmap(getHiDpiPixmap(":/logo/desktop-icon.png"));
  else
    box.setIcon(icon);

  // code-verify off
  if (bt & QMessageBox::Ok)
    box.button(QMessageBox::Ok)->setText(tr("OK"));
  if (bt & QMessageBox::Save)
    box.button(QMessageBox::Save)->setText(tr("Save"));
  if (bt & QMessageBox::SaveAll)
    box.button(QMessageBox::SaveAll)->setText(tr("Save all"));
  if (bt & QMessageBox::Open)
    box.button(QMessageBox::Open)->setText(tr("Open"));
  if (bt & QMessageBox::Yes)
    box.button(QMessageBox::Yes)->setText(tr("Yes"));
  if (bt & QMessageBox::YesToAll)
    box.button(QMessageBox::YesToAll)->setText(tr("Yes to all"));
  if (bt & QMessageBox::No)
    box.button(QMessageBox::No)->setText(tr("No"));
  if (bt & QMessageBox::NoToAll)
    box.button(QMessageBox::NoToAll)->setText(tr("No to all"));
  if (bt & QMessageBox::Abort)
    box.button(QMessageBox::Abort)->setText(tr("Abort"));
  if (bt & QMessageBox::Retry)
    box.button(QMessageBox::Retry)->setText(tr("Retry"));
  if (bt & QMessageBox::Ignore)
    box.button(QMessageBox::Ignore)->setText(tr("Ignore"));
  if (bt & QMessageBox::Close)
    box.button(QMessageBox::Close)->setText(tr("Close"));
  if (bt & QMessageBox::Cancel)
    box.button(QMessageBox::Cancel)->setText(tr("Cancel"));
  if (bt & QMessageBox::Discard)
    box.button(QMessageBox::Discard)->setText(tr("Discard"));
  if (bt & QMessageBox::Help)
    box.button(QMessageBox::Help)->setText(tr("Help"));
  if (bt & QMessageBox::Apply)
    box.button(QMessageBox::Apply)->setText(tr("Apply"));
  if (bt & QMessageBox::Reset)
    box.button(QMessageBox::Reset)->setText(tr("Reset"));
  if (bt & QMessageBox::RestoreDefaults)
    box.button(QMessageBox::RestoreDefaults)->setText(tr("Restore defaults"));
  // code-verify on

  for (auto it = buttonTexts.constBegin(); it != buttonTexts.constEnd(); ++it)
    box.button(it.key())->setText(" " + it.value() + " ");

  auto* spacer = new QSpacerItem(320, 0, QSizePolicy::Minimum, QSizePolicy::Expanding);
  auto* layout = qobject_cast<QGridLayout*>(box.layout());
  layout->addItem(spacer, layout->rowCount(), 0, 1, layout->columnCount());

  if (onOpen)
    onOpen(&box);

  return box.exec();
}

/**
 * @brief Asks before a destructive action from QML; Cancel is the default, so Return is safe.
 */
bool Misc::Utilities::confirmDestructive(const QString& headline,
                                         const QString& detail,
                                         const QString& windowTitle)
{
  const int choice = showMessageBox(headline,
                                    detail,
                                    QMessageBox::Warning,
                                    windowTitle,
                                    QMessageBox::Yes | QMessageBox::Cancel,
                                    QMessageBox::Cancel);
  return choice == QMessageBox::Yes;
}

/**
 * @brief Displays the standard "About Qt" dialog.
 */
void Misc::Utilities::aboutQt()
{
  qApp->aboutQt();
}

/**
 * @brief Copies the given @a text to the system clipboard.
 */
void Misc::Utilities::copyText(const QString& text)
{
  QGuiApplication::clipboard()->setText(text);
}

//--------------------------------------------------------------------------------------------------
// File operations
//--------------------------------------------------------------------------------------------------

/**
 * @brief Reveals the given file in the host file manager (Explorer/Finder/desktop).
 */
void Misc::Utilities::revealFile(const QString& pathToReveal)
{
#if defined(Q_OS_WIN)
  QStringList param;
  const QFileInfo fileInfo(pathToReveal);
  if (!fileInfo.isDir())
    param += QLatin1String("/select,");

  param += QDir::toNativeSeparators(fileInfo.absoluteFilePath());
  QProcess::startDetached("explorer.exe", param);
#elif defined(Q_OS_MAC)
  QString escaped = pathToReveal;
  escaped.replace(QLatin1String("\\"), QLatin1String("\\\\"));
  escaped.replace(QLatin1String("\""), QLatin1String("\\\""));
  QStringList scriptArgs;
  scriptArgs
    << QLatin1String("-e")
    << QString::fromLatin1("tell application \"Finder\" to reveal POSIX file \"%1\"").arg(escaped);
  QProcess::execute(QLatin1String("/usr/bin/osascript"), scriptArgs);
  scriptArgs.clear();
  scriptArgs << QLatin1String("-e") << QLatin1String("tell application \"Finder\" to activate");
  QProcess::execute("/usr/bin/osascript", scriptArgs);
#else
  QDesktopServices::openUrl(QUrl::fromLocalFile(pathToReveal));
#endif
}

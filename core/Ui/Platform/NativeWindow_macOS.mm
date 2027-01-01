/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020-2025 Alex Spataru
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

#include "NativeWindow.h"
#include "Misc/ThemeManager.h"

#include <QColor>
#include <QDebug>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QWindow>
#include <utility>
#import <Cocoa/Cocoa.h>
#import <Foundation/Foundation.h>
#import <objc/runtime.h>

//--------------------------------------------------------------------------------------------------
// macOS quit interceptor via method swizzling
//--------------------------------------------------------------------------------------------------

static NativeWindow *s_nativeWindowInstance = nullptr;

/**
 * @brief The NSWindow behind a Qt window, or nil without a platform handle or off the Cocoa
 * platform: the offscreen plugin (headless runs, the self-test) hands out plain counters as
 * window ids, and sending one a message is a crash.
 */
static NSWindow *nsWindowOf(QWindow *win)
{
  if (!win || !win->handle())
    return nil;

  if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
    return nil;

  return [reinterpret_cast<NSView *>(win->winId()) window];
}

/**
 * @brief Swizzled applicationShouldTerminate that defers to Qt and cancels native termination.
 */
static NSApplicationTerminateReply swizzled_applicationShouldTerminate(id self, SEL _cmd,
                                                                       NSApplication *sender)
{
  (void)self;
  (void)_cmd;
  (void)sender;

  if (s_nativeWindowInstance)
    QMetaObject::invokeMethod(s_nativeWindowInstance, "quitRequested", Qt::QueuedConnection);

  return NSTerminateCancel;
}

//--------------------------------------------------------------------------------------------------
// Constructor & singleton access functions
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructor for NativeWindow class.
 */
NativeWindow::NativeWindow(QObject *parent)
  : QObject(parent)
  , m_csdEnabled(m_settings.value("Window/CSDEnabled", true).toBool())
  , m_menuBarVisible(m_settings.value("Window/MenuBarVisible", true).toBool())
{
  static auto& themeManager = Misc::ThemeManager::instance();
  connect(&themeManager, &Misc::ThemeManager::themeChanged,
          this, &NativeWindow::onThemeChanged);

  [[NSNotificationCenter defaultCenter]
    addObserverForName:NSPreferredScrollerStyleDidChangeNotification
                object:nil
                 queue:[NSOperationQueue mainQueue]
            usingBlock:^(NSNotification*) {
              Q_EMIT overlayScrollBarsChanged();
            }];
}

/**
 * @brief True when the system draws overlay scrollers that appear only while scrolling; this
 *        follows "Show scroll bars" in System Settings, including its automatic mode.
 */
bool NativeWindow::overlayScrollBars() const
{
  return [NSScroller preferredScrollerStyle] == NSScrollerStyleOverlay;
}

/**
 * @brief macOS uses native decorations, so the custom CSD chrome is never used.
 */
bool NativeWindow::csdAvailable() const
{
  return false;
}

/**
 * @brief Returns whether the custom CSD decorations are enabled.
 */
bool NativeWindow::csdEnabled() const
{
  return m_csdEnabled;
}

/**
 * @brief Persists the CSD decoration preference (inert on macOS).
 */
void NativeWindow::setCsdEnabled(bool enabled)
{
  if (m_csdEnabled == enabled)
    return;

  m_csdEnabled = enabled;
  m_settings.setValue("Window/CSDEnabled", m_csdEnabled);
  Q_EMIT csdEnabledChanged();
}

/**
 * @brief Returns whether the in-window menu bar is shown (Windows and Linux only).
 */
bool NativeWindow::menuBarVisible() const
{
  return m_menuBarVisible;
}

/**
 * @brief Persists the in-window menu bar preference; open windows follow the change signal.
 */
void NativeWindow::setMenuBarVisible(bool visible)
{
  if (m_menuBarVisible == visible)
    return;

  m_menuBarVisible = visible;
  m_settings.setValue("Window/MenuBarVisible", m_menuBarVisible);
  Q_EMIT menuBarVisibleChanged();
}

/**
 * @brief Delivers the standard cut/copy/paste/selectAll key to the focus window, so an Edit menu
 *        item reaches whatever text control holds focus without knowing its type. The event goes
 *        straight to the window, past the shortcut map, so it cannot re-trigger the menu item.
 */
void NativeWindow::sendEditKey(const QString &action)
{
  static const QHash<QString, Qt::Key> kKeys = {
    {QStringLiteral("cut"), Qt::Key_X},
    {QStringLiteral("copy"), Qt::Key_C},
    {QStringLiteral("paste"), Qt::Key_V},
    {QStringLiteral("selectAll"), Qt::Key_A},
  };

  auto *window = QGuiApplication::focusWindow();
  if (!window || !kKeys.contains(action))
    return;

  const auto key = kKeys.value(action);
  QKeyEvent press(QEvent::KeyPress, key, Qt::ControlModifier);
  QKeyEvent release(QEvent::KeyRelease, key, Qt::ControlModifier);
  (void)QCoreApplication::sendEvent(window, &press);
  (void)QCoreApplication::sendEvent(window, &release);
}

/**
 * @brief Installs a macOS quit interceptor that prevents NSApp terminate from killing the process,
 *        emitting quitRequested() instead.
 */
void NativeWindow::installMacOSQuitInterceptor()
{
  s_nativeWindowInstance = this;

  id delegate = [NSApp delegate];
  if (!delegate)
    return;

  Class delegateClass = [delegate class];
  SEL selector = @selector(applicationShouldTerminate:);

  class_replaceMethod(delegateClass, selector,
                      (IMP)swizzled_applicationShouldTerminate,
                      "i@:@");
}

/**
 * @brief Kiosk lock (--kiosk): hides the Dock and the menu bar and disables app switching, Force
 * Quit, Hide, the Apple menu and logout while this application is frontmost; AppKit rejects an
 * invalid option set with an exception, which must not take an operator session down.
 */
void NativeWindow::setKioskLock(bool enabled)
{
  if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
    return;

  NSApplicationPresentationOptions options = NSApplicationPresentationDefault;
  if (enabled)
    options = NSApplicationPresentationHideDock | NSApplicationPresentationHideMenuBar
            | NSApplicationPresentationDisableAppleMenu
            | NSApplicationPresentationDisableProcessSwitching
            | NSApplicationPresentationDisableForceQuit
            | NSApplicationPresentationDisableSessionTermination
            | NSApplicationPresentationDisableHideApplication;

  @try
  {
    [NSApp setPresentationOptions:options];
  }
  @catch (NSException *exception)
  {
    qWarning() << "[NativeWindow] Kiosk lock rejected:"
               << QString::fromNSString([exception reason]);
  }
}

/**
 * @brief Makes this application the active one (the kiosk control channel's raise command). Since
 * macOS 14 activation is cooperative: the request is honored when the frontmost application
 * yielded to this process first, which is the launcher's half of the exchange. The deployment
 * floor is macOS 14, so the call needs no availability guard.
 */
void NativeWindow::activateApplication()
{
  if (QGuiApplication::platformName() != QStringLiteral("cocoa"))
    return;

  [NSApp activate];
}

/**
 * @brief Window > Zoom: toggles the key window between its standard and user size, the same
 *        action as an Option-click on the green button.
 */
void NativeWindow::zoomFocusedWindow()
{
  [[NSApp keyWindow] performZoom:nil];
}

/**
 * @brief File > Close Window: closes whichever window has the keyboard, a dialog included.
 *        Goes through QWindow::close() so the window's own closing handler still runs.
 */
void NativeWindow::closeFocusedWindow()
{
  auto *window = QGuiApplication::focusWindow();
  if (window)
    (void)window->close();
}

/**
 * @brief Window > Bring All to Front: raises every window of the application above the other
 *        applications' windows without changing which one is key.
 */
void NativeWindow::bringAllToFront()
{
  [NSApp arrangeInFront:nil];
}

/**
 * @brief Retrieves the height of the title bar; must never force platform-window creation,
 * since materializing a hidden dialog centers it over its still-unpolished transient parent
 * and Cocoa then warns about an off-screen position.
 */
int NativeWindow::titlebarHeight(QObject *window)
{
  QWindow *win = qobject_cast<QWindow *>(window);
  if (!win)
    return 0;

  NSWindow *w = nsWindowOf(win);
  if (!w)
    return 32;

  if (!([w styleMask] & NSWindowStyleMaskTitled))
    return 0;

  if (([w styleMask] & NSWindowStyleMaskFullScreen))
    return 0;

  else
    return 32;
}

/**
 * @brief Always null on macOS: the menu bar is the system one, never drawn in a title bar.
 */
QObject *NativeWindow::titlebarItem(QObject *window)
{
  Q_UNUSED(window)
  return nullptr;
}

/**
 * @brief Always false on macOS, for the same reason titlebarItem() is null.
 */
bool NativeWindow::expectsTitlebar(QObject *window)
{
  Q_UNUSED(window)
  return false;
}

/**
 * @brief No-op on macOS; the titlebar height is reported via titlebarHeight().
 */
int NativeWindow::frameTopInset(QObject *window)
{
  Q_UNUSED(window)
  return 0;
}

static QHash<QWindow *, id> s_fullScreenObservers;

/**
 * @brief Drops the fullscreen-exit observer registered for a window, if any.
 */
static void removeFullScreenObserver(QWindow *win)
{
  id token = s_fullScreenObservers.take(win);
  if (token)
    [[NSNotificationCenter defaultCenter] removeObserver:token];
}

/**
 * @brief Removes a window to the management list of NativeWindow.
 */
void NativeWindow::removeWindow(QObject *window)
{
  auto *win = qobject_cast<QWindow *>(window);
  auto index = m_windows.indexOf(win);
  if (index != -1 && index >= 0)
  {
    removeFullScreenObserver(win);
    m_windows.removeAt(index);
    if (m_colors.contains(win))
      m_colors.remove(win);
  }
}

/**
 * @brief Pins the NSWindow appearance to the caption the window paints: the addWindow() color
 * when given (dialogs fill the titlebar with the window color), else titlebar text vs toolbar.
 * Qt's app-wide scheme follows the content palette, and a light appearance over a dark
 * titlebar renders the stoplight buttons flat.
 */
static void applyMacOSWindowAppearance(NSWindow *w, const QString &requested)
{
  if (!w)
    return;

  const QColor requestedColor(requested);
  if (requestedColor.isValid())
  {
    const bool dark = requestedColor.lightness() < 128;
    [w setAppearance:[NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua
                                                         : NSAppearanceNameAqua)]];
    return;
  }

  static auto& themeManager = Misc::ThemeManager::instance();
  const auto& colors = themeManager.colors();
  if (!colors.contains(QStringLiteral("toolbar_top"))
      || !colors.contains(QStringLiteral("titlebar_text")))
  {
    [w setAppearance:nil];
    return;
  }

  const auto bg = themeManager.getColor(QStringLiteral("toolbar_top"));
  const auto fg = themeManager.getColor(QStringLiteral("titlebar_text"));
  const bool dark = fg.lightness() > bg.lightness();
  [w setAppearance:[NSAppearance appearanceNamed:(dark ? NSAppearanceNameDarkAqua
                                                       : NSAppearanceNameAqua)]];
}

/**
 * @brief Applies the integrated-titlebar style to a raw NSWindow; a borderless window (a kiosk
 * surface) has no titlebar to integrate and only gets its appearance pinned.
 */
static void applyMacOSWindowStyleToNSWindow(NSWindow *w, const QString &color)
{
  if (!w)
    return;

  if (!([w styleMask] & NSWindowStyleMaskTitled))
  {
    applyMacOSWindowAppearance(w, color);
    return;
  }

  [w setStyleMask:([w styleMask] | NSWindowStyleMaskFullSizeContentView)];
  [w setTitlebarAppearsTransparent:YES];
  [w setTitleVisibility:NSWindowTitleHidden];

  NSWindowCollectionBehavior behaviour = [w collectionBehavior];
  behaviour &= ~NSWindowCollectionBehaviorFullScreenPrimary;
  behaviour |=  NSWindowCollectionBehaviorFullScreenAuxiliary;
  [w setCollectionBehavior:behaviour];

  NSButton *zoomButton = [w standardWindowButton:NSWindowZoomButton];
  [zoomButton setEnabled:YES];
  applyMacOSWindowAppearance(w, color);
}

/**
 * @brief Applies native window customization for macOS.
 */
static void applyMacOSWindowStyle(QWindow *win, const QString &color)
{
  applyMacOSWindowStyleToNSWindow(nsWindowOf(win), color);
}

/**
 * @brief True when a titled window outside fullscreen no longer carries the full-size content
 * view: Qt rebuilds the style mask from the window hints on every flags write (a pop-out gaining
 * stay-on-top under a fullscreen dashboard), which drops the integrated titlebar.
 */
static bool lostIntegratedTitlebar(NSWindow *w)
{
  if (!w)
    return false;

  const NSWindowStyleMask mask = [w styleMask];
  if (!(mask & NSWindowStyleMaskTitled) || (mask & NSWindowStyleMaskFullScreen))
    return false;

  return !(mask & NSWindowStyleMaskFullSizeContentView);
}

/**
 * @brief Initializes the native window customization for macOS; for a window that is already
 * tracked only the appearance is refreshed, because re-running setStyleMask resets the
 * NSWindow first responder, dropping keyboard focus from the active text field. The one
 * exception is a tracked window whose integrated titlebar a flags write has just dropped.
 */
void NativeWindow::addWindow(QObject *window, const QString &color)
{
  QWindow *win = qobject_cast<QWindow *>(window);
  if (!win)
    return;

  if (!win->handle())
    win->create();

  m_colors.insert(win, color);
  if (m_windows.contains(win))
  {
    NSWindow *tracked = nsWindowOf(win);
    if (!tracked)
      return;

    if (lostIntegratedTitlebar(tracked))
      applyMacOSWindowStyleToNSWindow(tracked, color);

    else
      applyMacOSWindowAppearance(tracked, color);

    return;
  }

  applyMacOSWindowStyle(win, color);
  m_windows.append(win);
  connect(win, &QWindow::windowStateChanged, this,
          &NativeWindow::onWindowStateChanged);
  connect(win, &QObject::destroyed, this, [this](QObject *obj) {
    auto *w = static_cast<QWindow *>(obj);
    removeFullScreenObserver(w);
    m_windows.removeAll(w);
    m_colors.remove(w);
  });

  NSWindow *nsWin = nsWindowOf(win);
  if (nsWin)
  {
    id token = [[NSNotificationCenter defaultCenter]
        addObserverForName:NSWindowDidExitFullScreenNotification
                    object:nsWin
                     queue:[NSOperationQueue mainQueue]
                usingBlock:^(NSNotification *note) {
                  applyMacOSWindowStyleToNSWindow((NSWindow *)note.object,
                                                  m_colors.value(win));
                }];
    s_fullScreenObservers.insert(win, token);
  }
}

/**
 * @brief Re-pins the appearance of every tracked window; never re-runs the style mask here
 * because that resets the first responder.
 */
void NativeWindow::onThemeChanged()
{
  for (QWindow *win : std::as_const(m_windows))
    applyMacOSWindowAppearance(nsWindowOf(win), m_colors.value(win));
}

/**
 * @brief Handles the active state change of a window.
 */
void NativeWindow::onActiveChanged()
{
}

/**
 * @brief Handles window state changes to re-apply customization.
 */
void NativeWindow::onWindowStateChanged(Qt::WindowState state)
{
  auto *win = qobject_cast<QWindow *>(sender());
  if (!win || !m_windows.contains(win))
    return;

  if (state != Qt::WindowFullScreen)
    applyMacOSWindowStyle(win, m_colors.value(win));
}

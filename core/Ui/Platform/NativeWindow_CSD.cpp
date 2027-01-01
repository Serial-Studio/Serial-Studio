/*
 * Serial Studio
 * https://serial-studio.com/
 *
 * Copyright (C) 2020–2025 Alex Spataru
 *
 * This file is dual-licensed:
 *
 * - Under the GNU GPLv3 (or later) for builds that exclude Pro modules.
 * - Under the Serial Studio Commercial License for builds that include*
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

#include <QColor>
#include <QOperatingSystemVersion>

#if defined(Q_OS_WIN)
#  include <dwmapi.h>
#  include <windows.h>

#  include <algorithm>
#  include <QAbstractNativeEventFilter>
#  include <QGuiApplication>
#  include <QSet>
#endif

#include "Core/SSAssert.h"
#include "CSD.h"
#include "Misc/ThemeManager.h"
#include "NativeWindow.h"

//--------------------------------------------------------------------------------------------------
// Static storage for window decorators
//--------------------------------------------------------------------------------------------------

static QHash<QWindow*, CSD::Window*> s_decorators;

#if defined(Q_OS_WIN)
static QSet<QWindow*> s_shadowWindows;
#endif

//--------------------------------------------------------------------------------------------------
// Helper function to detect Windows 11
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns true when the running OS reports Windows 11 or later.
 */
static bool isWindows11()
{
#if defined(Q_OS_WIN)
  static const auto current = QOperatingSystemVersion::current();
  return current >= QOperatingSystemVersion::Windows11;
#else
  return false;
#endif
}

//--------------------------------------------------------------------------------------------------
// Windows 10 native shadow (DWM-drawn; only the Win32 frame visuals get removed)
//--------------------------------------------------------------------------------------------------

#if defined(Q_OS_WIN)

/**
 * @brief Native message filter of the tracked CSD windows. It answers WM_NCCALCSIZE with the full
 *        window rect (inset by the system frame when maximized), so the restored WS_THICKFRAME
 *        never draws a native frame while DWM keeps rendering the drop shadow. On Windows 11 it
 *        also reports the title bar's maximize button as HTMAXBUTTON, which is what makes the
 *        system offer Snap Layouts, and then serves that button's mouse traffic itself.
 */
class CsdNativeShadowFilter : public QAbstractNativeEventFilter {
public:
  /**
   * @brief Starts with no maximize press in flight.
   */
  CsdNativeShadowFilter() : m_maximizePressed(false) {}

  /**
   * @brief Filters Windows messages for the tracked windows, matched by live handle so a
   *        recycled HWND never passes for a destroyed window. @p result is null for queued
   *        messages, the only route by which Qt offers non-client mouse input, so just the
   *        sent size and hit-test messages require it.
   */
  bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override
  {
    SS_ASSERT(message != nullptr, return false);

    if (eventType != "windows_generic_MSG")
      return false;

    auto* msg = static_cast<MSG*>(message);
    if (!handles(msg->message))
      return false;

    QWindow* window = trackedWindow(msg->hwnd);
    if (!window)
      return false;

    if (msg->message != WM_NCCALCSIZE)
      return isWindows11() && filterMaximizeButton(window, msg, result);

    if (msg->wParam != TRUE || !result)
      return false;

    insetWhenMaximized(msg);
    *result = 0;
    return true;
  }

private:
  /**
   * @brief True for the few messages this filter acts on, so every other one costs one switch.
   */
  [[nodiscard]] static bool handles(const UINT message)
  {
    switch (message) {
      case WM_NCCALCSIZE:
      case WM_NCHITTEST:
      case WM_NCMOUSEMOVE:
      case WM_NCMOUSELEAVE:
      case WM_NCLBUTTONDOWN:
      case WM_NCLBUTTONDBLCLK:
      case WM_NCLBUTTONUP:
        return true;
      default:
        return false;
    }
  }

  /**
   * @brief Returns the tracked window that owns @p hwnd, or null.
   */
  [[nodiscard]] static QWindow* trackedWindow(const HWND hwnd)
  {
    for (auto it = s_shadowWindows.cbegin(); it != s_shadowWindows.cend(); ++it)
      if ((*it)->handle() != nullptr && reinterpret_cast<HWND>((*it)->winId()) == hwnd)
        return *it;

    return nullptr;
  }

  /**
   * @brief Shrinks the client rect of a maximized window by the system frame, per side and only
   *        as far as it hangs outside the monitor's work area: Qt 6.11.2 pins a frameless
   *        window to the work area exactly, where the full inset would leave a band.
   */
  static void insetWhenMaximized(MSG* msg)
  {
    SS_ASSERT(msg != nullptr, return);

    if (!IsZoomed(msg->hwnd))
      return;

    const UINT dpi = GetDpiForWindow(msg->hwnd);
    const int pad  = GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
    const int fx   = GetSystemMetricsForDpi(SM_CXSIZEFRAME, dpi) + pad;
    const int fy   = GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + pad;

    RECT& rect = reinterpret_cast<NCCALCSIZE_PARAMS*>(msg->lParam)->rgrc[0];
    RECT work  = {rect.left + fx, rect.top + fy, rect.right - fx, rect.bottom - fy};

    MONITORINFO info{};
    info.cbSize = sizeof(MONITORINFO);
    if (GetMonitorInfoW(MonitorFromRect(&rect, MONITOR_DEFAULTTONEAREST), &info))
      work = info.rcWork;

    rect.left   += std::clamp<LONG>(work.left - rect.left, 0, fx);
    rect.top    += std::clamp<LONG>(work.top - rect.top, 0, fy);
    rect.right  -= std::clamp<LONG>(rect.right - work.right, 0, fx);
    rect.bottom -= std::clamp<LONG>(rect.bottom - work.bottom, 0, fy);
  }

  /**
   * @brief True when the screen position a hit test carries lies on @p bar's maximize button.
   */
  [[nodiscard]] static bool overMaximizeButton(const QWindow* window,
                                               const CSD::Titlebar* bar,
                                               const MSG* msg)
  {
    POINT point{static_cast<short>(LOWORD(msg->lParam)), static_cast<short>(HIWORD(msg->lParam))};
    if (!ScreenToClient(msg->hwnd, &point))
      return false;

    const qreal dpr = window->devicePixelRatio();
    if (dpr <= 0)
      return false;

    return bar->maximizeButtonRect().contains(QPointF(point.x / dpr, point.y / dpr));
  }

  /**
   * @brief Serves the maximize button as a native one: the hit test, then hover, press and
   *        click, which Windows routes as non-client messages the QML item never sees.
   */
  [[nodiscard]] bool filterMaximizeButton(QWindow* window, MSG* msg, qintptr* result)
  {
    auto* decorator = s_decorators.value(window, nullptr);
    auto* bar       = decorator ? decorator->titleBar() : nullptr;
    if (!bar)
      return false;

    if (msg->message == WM_NCHITTEST) {
      if (result && overMaximizeButton(window, bar, msg)) {
        *result = HTMAXBUTTON;
        return true;
      }

      m_maximizePressed = false;
      bar->setNativeMaximizeState(false, false);
      return false;
    }

    if (msg->message == WM_NCMOUSELEAVE) {
      m_maximizePressed = false;
      bar->setNativeMaximizeState(false, false);
      return false;
    }

    if (msg->wParam != HTMAXBUTTON)
      return false;

    serveMaximizeMouse(bar, msg);
    if (result)
      *result = 0;

    return true;
  }

  /**
   * @brief Applies one non-client mouse message that landed on the maximize button.
   */
  void serveMaximizeMouse(CSD::Titlebar* bar, const MSG* msg)
  {
    SS_ASSERT(bar != nullptr, return);
    SS_ASSERT(msg != nullptr, return);

    if (msg->message == WM_NCMOUSEMOVE) {
      TRACKMOUSEEVENT track{sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, msg->hwnd, 0};
      (void)TrackMouseEvent(&track);
      bar->setNativeMaximizeState(true, m_maximizePressed);
      return;
    }

    if (msg->message != WM_NCLBUTTONUP) {
      m_maximizePressed = true;
      bar->setNativeMaximizeState(true, true);
      return;
    }

    const bool clicked = m_maximizePressed;
    m_maximizePressed  = false;
    bar->setNativeMaximizeState(true, false);
    if (clicked)
      Q_EMIT bar->maximizeClicked();
  }

private:
  bool m_maximizePressed;
};

/**
 * @brief Restores the resizable Win32 frame styles on a frameless CSD window and registers it
 *        with the NCCALCSIZE filter (installed once), so DWM draws the native drop shadow and
 *        aero-snap keeps working. winId() force-creates the platform window, which is safe
 *        because every caller runs while the window is being shown.
 */
static void enableNativeShadow(QWindow* window)
{
  if (!window)
    return;

  static CsdNativeShadowFilter s_filter;
  static bool s_filterInstalled = false;
  if (!s_filterInstalled) {
    qGuiApp->installNativeEventFilter(&s_filter);
    s_filterInstalled = true;
  }

  auto* hwnd = reinterpret_cast<HWND>(window->winId());
  if (!hwnd)
    return;

  const LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
  if (style == 0)
    return;

  s_shadowWindows.insert(window);

  (void)SetWindowLongPtr(
    hwnd, GWL_STYLE, style | WS_THICKFRAME | WS_CAPTION | WS_MINIMIZEBOX | WS_MAXIMIZEBOX);

  const MARGINS margins = {0, 0, 1, 0};
  (void)DwmExtendFrameIntoClientArea(hwnd, &margins);

  (void)SetWindowPos(hwnd,
                     nullptr,
                     0,
                     0,
                     0,
                     0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

/**
 * @brief Squares the corners and drops the system border of a Windows 11 CSD window while it
 *        fills the screen, then hands both back to DWM. Qt 6.11.0 maximizes a frameless window
 *        by moving it over the work area without zooming it, so DWM still rounds it as a
 *        floating window; the attribute ids are spelled out for SDKs older than Windows 11.
 */
static void applyFillScreenChrome(QWindow* window)
{
  if (!window || !window->handle() || !isWindows11())
    return;

  static constexpr DWORD kCornerPreference = 33;
  static constexpr DWORD kBorderColor      = 34;
  static constexpr DWORD kCornersDefault   = 0;
  static constexpr DWORD kCornersSquare    = 1;
  static constexpr COLORREF kBorderDefault = 0xFFFFFFFF;
  static constexpr COLORREF kBorderNone    = 0xFFFFFFFE;

  const bool fill_screen = window->windowStates() & (Qt::WindowMaximized | Qt::WindowFullScreen);
  const DWORD corners    = fill_screen ? kCornersSquare : kCornersDefault;
  const COLORREF border  = fill_screen ? kBorderNone : kBorderDefault;

  auto* hwnd = reinterpret_cast<HWND>(window->winId());
  (void)DwmSetWindowAttribute(hwnd, kCornerPreference, &corners, sizeof(corners));
  (void)DwmSetWindowAttribute(hwnd, kBorderColor, &border, sizeof(border));
}

#endif

//--------------------------------------------------------------------------------------------------
// Constructor & initialization
//--------------------------------------------------------------------------------------------------

/**
 * @brief Constructs NativeWindow.
 */
NativeWindow::NativeWindow(QObject* parent)
  : QObject(parent)
  , m_csdEnabled(m_settings.value("Window/CSDEnabled", true).toBool())
  , m_menuBarVisible(m_settings.value("Window/MenuBarVisible", true).toBool())
{
  static auto& themeManager = Misc::ThemeManager::instance();
  connect(&themeManager, &Misc::ThemeManager::themeChanged, this, &NativeWindow::onThemeChanged);
}

/**
 * @brief Windows and Linux keep a scroll bar visible whenever the content overflows.
 */
bool NativeWindow::overlayScrollBars() const
{
  return false;
}

/**
 * @brief Always true here: Windows (10 and 11) and Linux can all draw the custom CSD chrome.
 */
bool NativeWindow::csdAvailable() const
{
  return true;
}

/**
 * @brief Returns whether the custom CSD decorations are enabled.
 */
bool NativeWindow::csdEnabled() const
{
  return m_csdEnabled;
}

/**
 * @brief Persists the CSD decoration preference; applied to windows created afterwards.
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
 * @brief No-op off macOS: the Edit text items exist only in the native macOS menu bar, because an
 *        in-window menu takes the focus the action would need.
 */
void NativeWindow::sendEditKey(const QString& action)
{
  Q_UNUSED(action)
}

/**
 * @brief No-op on non-macOS platforms.
 */
void NativeWindow::installMacOSQuitInterceptor() {}

/**
 * @brief No-op off macOS: the kiosk lock (--kiosk) hides the Dock and menu bar through AppKit,
 *        and the other desktops have no per-application equivalent.
 */
void NativeWindow::setKioskLock(bool enabled)
{
  Q_UNUSED(enabled)
}

/**
 * @brief No-op off macOS: raising and activating the window is all these desktops need, and QML
 *        does both.
 */
void NativeWindow::activateApplication() {}

/**
 * @brief No-op off macOS: Zoom is an entry of the macOS Window menu only.
 */
void NativeWindow::zoomFocusedWindow() {}

/**
 * @brief No-op off macOS: File > Close Window is an entry of the macOS menu bar only.
 */
void NativeWindow::closeFocusedWindow() {}

/**
 * @brief No-op off macOS: Bring All to Front is an entry of the macOS Window menu only.
 */
void NativeWindow::bringAllToFront() {}

//--------------------------------------------------------------------------------------------------
// Window management
//--------------------------------------------------------------------------------------------------

/**
 * @brief Returns the caption height the QML content must keep clear: zero unless the window runs
 *        its content under an overlay caption.
 */
int NativeWindow::titlebarHeight(QObject* window)
{
  auto* w = qobject_cast<QWindow*>(window);
  if (!w || !m_csdEnabled)
    return 0;

  auto* decorator = s_decorators.value(w, nullptr);
  if (decorator && decorator->captionOverlay())
    return decorator->titleBarHeight();

  return 0;
}

/**
 * @brief Returns the CSD titlebar height reserved above the content area.
 */
int NativeWindow::frameTopInset(QObject* window)
{
  auto* w = qobject_cast<QWindow*>(window);
  if (!w)
    return 0;

  if (!m_csdEnabled)
    return 0;

  if (auto* decorator = s_decorators.value(w, nullptr))
    return decorator->captionOverlay() ? 0 : decorator->titleBarHeight();

  return CSD::TitleBarHeight;
}

/**
 * @brief Returns the CSD title bar item of a decorated window, so QML can place the menu bar
 *        inside it; null where the system draws the title bar.
 */
QObject* NativeWindow::titlebarItem(QObject* window)
{
  auto* w = qobject_cast<QWindow*>(window);
  if (!w)
    return nullptr;

  if (auto* decorator = s_decorators.value(w, nullptr))
    return decorator->titleBar();

  return nullptr;
}

/**
 * @brief True when @p window has a CSD title bar or will get one once it is registered, so the
 *        menu bar can wait for it instead of taking a strip of the window it then gives back.
 */
bool NativeWindow::expectsTitlebar(QObject* window)
{
  auto* w = qobject_cast<QWindow*>(window);
  if (!w)
    return false;

  if (s_decorators.contains(w))
    return true;

  return !m_windows.contains(w) && m_csdEnabled;
}

/**
 * @brief Removes a window from the management list.
 */
void NativeWindow::removeWindow(QObject* window)
{
  auto* w = qobject_cast<QWindow*>(window);
  if (!w)
    return;

  auto index = m_windows.indexOf(w);
  if (index == -1)
    return;

  m_windows.removeAt(index);
  m_colors.remove(w);

  disconnect(w, nullptr, this, nullptr);

#if defined(Q_OS_WIN)
  s_shadowWindows.remove(w);
#endif

  auto* decorator = s_decorators.value(w, nullptr);
  if (decorator) {
    s_decorators.remove(w);
    delete decorator;
  }

  Q_EMIT decorationChanged(w);
}

/**
 * @brief Configures native window customization.
 */
void NativeWindow::addWindow(QObject* window, const QString& color)
{
  auto* w = qobject_cast<QWindow*>(window);
  if (!w)
    return;

  if (m_windows.contains(w)) {
    m_colors.insert(w, color);

    auto* decorator = s_decorators.value(w, nullptr);
    if (decorator)
      decorator->setColor(color);

    else if (isWindows11())
      Q_EMIT w->activeChanged();

    return;
  }

  m_windows.append(w);
  m_colors.insert(w, color);

  if (isWindows11() && !m_csdEnabled) {
    connect(w, &QWindow::activeChanged, this, &NativeWindow::onActiveChanged);
    connect(w, &QObject::destroyed, this, [this, w]() {
      auto index = m_windows.indexOf(w);
      if (index != -1 && index >= 0) {
        m_windows.removeAt(index);
        m_colors.remove(w);
      }
    });
    Q_EMIT w->activeChanged();
  }

  else if (m_csdEnabled) {
    auto* decorator = new CSD::Window(w, color, this);
    s_decorators.insert(w, decorator);

#if defined(Q_OS_WIN)
    enableNativeShadow(w);
    applyFillScreenChrome(w);
    connect(w, &QWindow::windowStateChanged, this, [w]() { applyFillScreenChrome(w); });
#endif

    connect(w, &QObject::destroyed, this, [this, w]() {
      auto* dec = s_decorators.value(w, nullptr);
      s_decorators.remove(w);
      delete dec;

#if defined(Q_OS_WIN)
      s_shadowWindows.remove(w);
#endif

      auto index = m_windows.indexOf(w);
      if (index != -1 && index >= 0) {
        m_windows.removeAt(index);
        m_colors.remove(w);
      }
    });

    connect(w, &QWindow::activeChanged, this, &NativeWindow::onActiveChanged);
  }

  else {
    connect(w, &QObject::destroyed, this, [this, w]() {
      auto index = m_windows.indexOf(w);
      if (index != -1 && index >= 0) {
        m_windows.removeAt(index);
        m_colors.remove(w);
      }
    });
  }

  Q_EMIT decorationChanged(w);
}

//--------------------------------------------------------------------------------------------------
// Theme management
//--------------------------------------------------------------------------------------------------

/**
 * @brief Handles theme change events.
 */
void NativeWindow::onThemeChanged()
{
  for (auto* window : std::as_const(m_windows)) {
    auto* decorator = s_decorators.value(window, nullptr);
    if (decorator)
      decorator->updateTheme();

    else if (isWindows11())
      Q_EMIT window->activeChanged();
  }
}

/**
 * @brief Handles window state changes.
 */
void NativeWindow::onWindowStateChanged(Qt::WindowState state)
{
  (void)state;
}

/**
 * @brief Applies the Windows 11 caption color to a window that kept the system title bar (CSD
 *        switched off); it ignores focus so the caption stays continuous with the toolbar.
 */
void NativeWindow::onActiveChanged()
{
#if defined(Q_OS_WIN)
  if (!isWindows11())
    return;

  auto* window = qobject_cast<QWindow*>(sender());
  if (!window || !m_windows.contains(window) || s_decorators.contains(window))
    return;

  static auto& themeManager = Misc::ThemeManager::instance();
  const auto& colors        = themeManager.colors();
  QString colorName;

  if (m_colors.contains(window) && !m_colors[window].isEmpty())
    colorName = m_colors[window];

  else
    colorName = colors.value("toolbar_top").toString();

  const QColor color(colorName);
  const COLORREF colorref = color.red() | (color.green() << 8) | (color.blue() << 16);

  const DWORD attribute = 35;
  DwmSetWindowAttribute((HWND)window->winId(), attribute, &colorref, sizeof(colorref));
#else
  Q_UNUSED(this);
#endif
}

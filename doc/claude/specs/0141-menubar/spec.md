---
spec: 0141-menubar
title: Menu bar (native on macOS, optional on Windows and Linux)
status: in-progress  # draft -> approved -> in-progress -> done | shelved
created: 2026-12-27
author: Alex Spataru
---

# Spec 0141 — Menu bar

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

On macOS the system menu bar is where a user looks first for what an application can do, and
where every shortcut is listed. Serial Studio switches the native menu bar off at startup, so the
bar shows only the application menu that the system fills in by itself. About 190 commands exist,
and every one of them is reachable only through the ribbons, the command palette, the Start menu
or a context menu. Nothing lists the shortcuts, there is no Edit menu, and the Help menu's search
field has nothing to search.

Windows and Linux users have the same discoverability gap, with a weaker expectation: the ribbon
is the house style there. A menu bar is worth offering as an option, drawn the way VS Code draws
it, inside the title bar, so it costs no vertical space where the app already draws its own
title bar.

## Goals

- On macOS, the system menu bar carries the app's commands in the standard menus, with their
  shortcuts, checkmarks and enabled state always current.
- On Windows and Linux, a preference shows the same menus inside the app's windows.
- The menus are one more view of the existing command catalog: a command added to the catalog
  reaches the menu bar by adding one line to one layout file.

## Non-Goals

- No new features behind the menus. Open Recent, Check for Updates and a window list are not
  commands today and are not added here.
- No Historian (session database) menu. That window keeps its own toolbar.
- No removal or redesign of the ribbons, the palette or the Start menu.
- No Alt-key mnemonics and no "press Alt to reveal the menu bar" on Windows and Linux.
- On Windows 11, no menus inside the system title bar in this spec (see Open Questions).
- No per-row context-menu entries (Rename, Duplicate, Delete, Move Up). They need a right-clicked
  target and stay in the context menus.

## Requirements

1. **R1** — On macOS the menu bar shows, in this order: the application menu, File, Edit, View,
   Connection, Project, Tools, Window, Help. The contents are the table under "Menu contents".
2. **R2** — About, Settings and Quit sit in the application menu, in the places macOS assigns
   them. Settings keeps Cmd+comma, Quit keeps Cmd+Q.
3. **R3** — An item runs the same action as the ribbon button or palette entry of the same name,
   against the window that is active.
4. **R4** — An item that cannot act in the active window is shown disabled, never hidden. Whole
   menus do not appear and disappear as the user changes windows.
5. **R5** — A toggle shows a checkmark that follows the real state within one display frame of a
   change made anywhere else (ribbon, palette, shortcut, API).
6. **R6** — Every item whose command has a shortcut shows it. Pressing the shortcut runs the
   command once, exactly as it does today.
7. **R7** — Cut, Copy, Paste and Select All in the Edit menu act on the focused text field or
   code editor, and Cmd+C/V/X/A in a text field keep working as they do today.
8. **R8** — Pro-only commands appear on a GPL build exactly as the ribbon shows them there:
   absent when the catalog drops them, never enabled.
9. **R9** — Menu titles and items follow the app language and change with it without a restart.
10. **R10** — In kiosk mode the menu bar stays hidden, as it is now.
11. **R11** — On Windows and Linux, Preferences has a "Show Menu Bar" switch, off by default.
    When on, the main window and the Project Editor each show the menus that apply to them,
    styled by the active theme. Where the app draws its own title bar, the menus sit inside it,
    left of the title. Where the system draws the title bar, they sit in a thin strip directly
    under it.
12. **R12** — With the switch off, Windows and Linux look and behave exactly as they do today.

### Menu contents

A dash is a separator. "▸" is a submenu. Items marked (system) are supplied by macOS.

| Menu | Items |
|------|-------|
| **Serial Studio** | About Serial Studio — Settings… — License Management… — Services ▸ (system), Hide, Hide Others, Show All (system) — Quit |
| **File** | New Project, Open Project…, Open CSV…, Open MDF4… — Save Project, Save Project As…, Restore Backup…, Import Protobuf Schema… — Export ▸ (CSV File, MDF4 File, Console Transcript, Historian) — Close Window |
| **Edit** | Undo, Redo — Cut, Copy, Paste, Select All — Search, Command Palette… (macOS appends Dictation and Emoji) |
| **View** | Quick Plot Mode, Project File Mode, Console Only Mode — Console, Notifications, Clock, Stopwatch — Auto Layout, Freeze Dashboard — Next Workspace, Previous Workspace, Start Menu — Expand All, Collapse All, Customize Workspaces — Full Screen |
| **Connection** | Connect / Disconnect, Pause, Reset — Device Type ▸ (UART, Network, Bluetooth, Audio, USB, HID, Modbus, CAN Bus, Process, OPC UA, Siemens S7, EtherNet/IP, IEC 60870-5-104) — Connection Diagnostics, Remote Dashboard |
| **Project** | Project Editor, Save as Project — Add Group ▸, Add Dataset ▸, Add Output ▸, Add Action, Add Device — Lock Project Editor |
| **Tools** | Historian, File Transmission, Macros, AI Assistant, Extensions, Deploy Operator App — Alarms ▸ (Acknowledge, Silence, Reset, Test Alarm Sounds, Mute Sounds) — Console ▸ (Echo, Timestamps, Hex Display, Collapse Duplicates, Clear) — Problem Center |
| **Window** | Minimize, Zoom (system) — Add External Window — Close Widget Window, Minimize Widget Window, Clear Widget Window |
| **Help** | Help Center, Examples, AI Wiki & Chat |

On Windows and Linux there is no application menu: Settings and Exit go at the bottom of File,
License Management goes in Tools, About goes at the bottom of Help, and Window is dropped.

## Acceptance Criteria

- [ ] **AC1** (R1, R2) — Maintainer, macOS build: the bar shows the nine menus with the contents
  above; About, Settings and Quit are in the application menu only.
- [ ] **AC2** (R3, R4) — With the Project Editor active, Save Project and Add Group work and
  Connect is still enabled; with the main window active, Save Project and Undo are greyed out and
  the Project menu is still present.
- [ ] **AC3** (R5) — Toggling Freeze Dashboard from the ribbon flips the checkmark in View;
  toggling it from View flips the ribbon button.
- [ ] **AC4** (R6) — Each shortcut listed in the bar fires its command once: checked for
  Cmd+K, Cmd+S in the editor, Cmd+Shift+F, Cmd+O in both windows.
- [ ] **AC5** (R7) — In the console send field and in the frame parser editor: Cmd+C, Cmd+V, Cmd+X
  and Cmd+A work, and so do the four Edit items picked with the mouse.
- [x] **AC6** (R8) — The tooling check passes: every command the menu layout names exists in the
  catalog and has behavior bound in at least one window; a GPL-dropped command produces no item.
- [ ] **AC7** (R9) — Switching the language in Preferences retitles the open menu bar.
- [ ] **AC8** (R10) — Kiosk mode shows no menu bar.
- [ ] **AC9** (R11, R12) — Windows 10 and Linux with the app's own title bar: the switch puts the
  menus in the title bar, the window still drags by the empty part of the title bar, and the title
  does not overlap them. Windows 11: the menus appear in a strip under the title bar. Switch off:
  no visual difference from today.
- [ ] **AC10** (amendment 2026-12-28) — Maintainer, macOS build: Cmd+M minimizes the window and
  Ctrl+M opens the Start Menu; Cmd+W closes the focused window, a dialog included; View ends with
  "Enter Full Screen" (Ctrl+Cmd+F), which reads "Exit Full Screen" while full screen, and appears
  once; Window holds Minimize, Zoom, the three "Widget Window" entries and Bring All to Front;
  the file and save entries that open a dialog end in an ellipsis in the menu and not on the
  toolbar.

## Constraints & Invariants

- **Deciding constraint:** one catalog. The menu bar gets its titles, icons, shortcuts and
  translations from the command catalog and its behavior from the existing per-window bindings.
  No command is described twice.
- The app's windows keep their current base type and their current chrome.
- QML popups and context menus stay non-native and themed; only the macOS bar itself is native.
- No change to the acquisition pipeline, licensing, or the API server.
- No new third-party dependency.
- Trial parity: no menu text says a feature requires a license.

## Premise Check

- **Question:** Can a native macOS menu bar be driven from QML, built from a data model, without
  changing the windows' base type and while popups stay non-native?
- **Measured:** Three throwaway PySide6 6.11.1 runs, inspecting the real `NSApp.mainMenu`.
  An app-wide `Qt.labs.platform` `MenuBar` with items built by an `Instantiator`, in a process
  whose windows are plain `Window`s and with native menu windows disabled: File, Edit and a third
  menu appeared natively with key equivalents (`o`, `k`, `f` + shift), the disabled item was
  disabled, a checkmark followed a property change (state 1 to 0), a menu bound to
  `visible: false` was hidden, and macOS appended Dictation and Emoji to the menu titled Edit.
  The Qt Quick Controls `MenuBar` produced no native menus in the same harness, as a child of a
  plain `Window` or as `ApplicationWindow.menuBar`, with or without the native-menu-windows
  attribute.
- **Not measured:** The harness process never became the active app, so nothing about key
  presses or item activation was established: synthetic Cmd+K fired neither a menu item nor a
  lone `Shortcut`, and `performActionForItemAtIndex` triggered nothing. R6 and R7 are therefore
  unverified, and so is the Controls result above (it may need an active window). Two oddities
  seen and not explained: a Copy item with Cmd+C reported disabled, and an inline submenu reported
  no submenu.
- **Verdict:** The premise holds for structure and live state. Shortcut ownership and the Edit
  menu are open risks, so the first implementation task is a one-menu build the maintainer runs to
  settle them before the rest is written.

## Design

### Approach

Candidates considered:

- **One bar, registry-driven** (chosen). A new layout surface lists the menus. On macOS one
  app-wide `Qt.labs.platform` `MenuBar` renders it; on Windows and Linux a themed Qt Quick
  Controls `MenuBar` item renders the same surface inside each window.
- **Widgets bar.** A parentless `QMenuBar` built in C++. Breaks the rule that behavior lives in
  the QML binding sets: it needs a C++ to QML invoke bridge and a second copy of the
  enabled/checked logic.
- **Per-window Controls bar.** Change `SmartWindow` to `ApplicationWindow` and give each a
  `menuBar`. Breaks the "windows keep their base type" constraint, CSD reparents window children,
  and the spike did not show it going native.
- **Smallest: macOS only, no Edit text items.** About 450 lines. Drops R7, R11 and R12.

The chosen shape: `menubar.json` is a layout manifest with one `submenu` node per top-level menu,
loaded by `CommandRegistry` like the toolbars. Each window that owns a `CommandModel` (main
window, Project Editor) registers it with a small router object in `main.qml`; the router exposes
the active window's model and the main window's model as fallback. The macOS renderer resolves
each item through the active model, then the fallback; unresolved means disabled (R4). The
in-window renderer uses its own window's model and drops unresolved items, as `CommandMenu` does.

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `app/rcc/commands/layouts/menubar.json` | new: the menu tree; nodes may carry `platform` (`macos`/`other`), `role` (`about`/`preferences`/`quit`) and `anyOf` (first id bound in the active window wins: `editor.open` / `project.open`) | +230 |
| `app/rcc/commands/app.json` | new commands `edit.cut`, `edit.copy`, `edit.paste`, `edit.selectAll`, `window.minimize`, `app.menuBar` (the Windows/Linux toggle) | +50 |
| `app/rcc/rcc.qrc` | register the manifest | +1 |
| `core/Ui/UI/CommandRegistry.cpp` | `loadLayout` line; drop nodes whose `platform` does not match | +25 |
| `app/qml/Commands/MenuBarRouter.qml` | new: active-model tracking, `entryFor(node)` | +70 |
| `app/qml/Widgets/NativeMenuBar.qml` | new: macOS renderer (labs `MenuBar`, `Instantiator` per menu, roles, retranslate) | +190 |
| `app/qml/Widgets/WindowMenuBar.qml` | new: themed Controls `MenuBar` for Windows/Linux | +170 |
| `app/qml/Commands/AppCommandBindings.qml` | bindings for the six new commands; edit ones call `cut()`/`copy()`/`paste()`/`selectAll()` on the active focus item when it has them | +60 |
| `app/qml/main.qml` | router instance; `Loader` for `NativeMenuBar` on macOS | +25 |
| `app/qml/MainWindow/MainWindow.qml`, `app/qml/ProjectEditor/ProjectEditor.qml` | register the window's model with the router; host `WindowMenuBar` | +40 |
| `app/qml/MainWindow/Panes/Toolbar.qml`, `app/qml/ProjectEditor/Sections/ProjectToolbar.qml` | reserve the strip height when the system draws the title bar | +20 |
| `core/Ui/Platform/CSD.h`, `CSD.cpp` | title bar accepts a leading content item and offsets the title | +60 |
| `core/Ui/Platform/NativeWindow.h`, `NativeWindow_CSD.cpp`, `NativeWindow_macOS.mm` | `titlebarItem(window)` accessor (null on macOS); `menuBarVisible` preference | +55 |
| `app/src/main.cpp` | set `AA_DontUseNativeMenuBar` on non-macOS only | +3 |
| `app/qml/Dialogs/Settings/SettingsGeneralPage.qml` | "Show Menu Bar" switch, hidden on macOS | +30 |
| `scripts/registry-verify.py`, `scripts/generate-command-strings.py` | walk `menubar.json`: known ids, a binding in some set, menu titles to translations | +45 |
| `core/Ui/UI/CommandStrings.cpp` | regenerated | generated |
| `doc/claude/architecture/commands-icons.md` | "Menu bar" section | +30 |
| **Total** | code ≈ 800 / tooling ≈ 45 / manifest ≈ 280 / docs ≈ 30 | ≈ 1150 |

### Hotpath & threading impact

- **Touches the hotpath?** No. Nothing on the frame path is read or edited. Checkmark bindings
  read the same GUI-thread properties the ribbon buttons already read.
- **New cross-thread signal/slot?** No.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged.

### Data model, API and UI

- No project-JSON or API change. One new `QSettings` key for the Windows/Linux preference.
- New QML: `MenuBarRouter`, `NativeMenuBar`, `WindowMenuBar`. No new C++ class.
- The Project menu uses the toolbar's `editor.add*` commands, which act on the current
  selection, so the context-menu target holder is not involved.
- Shortcuts: the per-window `Shortcut` instantiators stay the owners. A native item only displays
  the key equivalent. This is the assumption task 1 tests; if a chord double-fires or goes
  ambiguous, the instantiators skip the ids the bar carries on macOS.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| macOS renderer | labs platform bar / Controls `MenuBar` / `QMenuBar` | labs: the only one the spike showed native from plain windows; it is app-wide, which is the macOS model |
| Unavailable items | disable / hide | disable on macOS (platform convention, stable bar); drop in the in-window bar, where each window has its own |
| Windows/Linux default | off / on | off: the ribbon is the house style and the bar duplicates it |
| Windows/Linux look | themed QML bar / classic Win32 menu via labs | themed: the classic menu ignores dark themes and cannot sit in the title bar |
| Edit text items | route to focus item / omit | route; omit them if task 1 shows the key equivalents steal Cmd+C from text fields |
| Historian window | own menu / none | none in v1: its bindings live outside the shared folder for the commercial guard |

### Risks

- **Shortcut double-fire or ambiguity** between a native key equivalent and the existing
  `Shortcut` for the same chord. Unmeasured. Settled by task 1.
- **Cmd+C/V/X/A stolen from text fields** by the Edit items. Unmeasured. Same task.
- **`Qt.labs.platform` is a labs module**: no compatibility promise, and the deploy step must
  bundle `Qt/labs/platform` (the import scanner should pick it up; unchecked for this build).
- **License-gated state**: an item's enabled state must follow activation live, never be baked at
  build time. It does if it reads the binding's `enabled`, like the ribbon.
- **Binding-set order**: the router must hand out the same `[app, dashboard]` and editor models
  the windows already use, or `dashboard.freeze` runs the wrong body.
- **CSD title bar**: I cannot run Windows or Linux here. The title bar change is verified only by
  the maintainer.
- **GPL build**: `Commands/*.qml` commercial-guard scan applies to the new router and bindings.

### Tests

- AC6: `scripts/registry-verify.py` (extended), `scripts/generate-command-strings.py --check`,
  `scripts/code-verify.py --check`, and the `scripts/tests/` tier for the verifier change.
- AC1 to AC5, AC7, AC8: maintainer, macOS build, by the listed observations.
- AC9: maintainer, Windows 10 or Linux, and Windows 11.

## Open Questions

Decided by the maintainer on 2026-12-27:

- **Scope:** everything in this one spec, macOS plus Windows and Linux.
- **Windows 11:** the strip under the system title bar now; the app's own title bar on Windows 11
  is a later spec. VS Code's source confirms it does not use a system title bar there: it opens
  a frameless window (`frame = false`, `titleBarStyle = 'hidden'`) and Electron draws the caption
  buttons through `titleBarOverlay` (`src/vs/platform/windows/electron-main/windows.ts`). Matching
  it means the app's own title bar on Windows 11, with the maximize-button hit test that keeps
  Snap Layouts.
- **Windows and Linux default:** off.
- **Historian window:** no menu of its own.

Still open:

- **Menu contents.** The table under R1 is a proposal; reorder or cut freely before approval.

## Implementation Notes (2026-12-27)

Where the build differs from the Design above. Status stays `in-progress` until the maintainer
has run AC1 to AC5 and AC7 to AC9; only AC6 is checked.

- **Files outside the approved list:** `app/CMakeLists.txt` (three `QML_SOURCES` lines; the new
  QML files do not load without them).
- **Files in the list left untouched:** `Toolbar.qml` and `ProjectToolbar.qml`. The strip is a
  row at the top of each window's layout, so the ribbons needed no change.
  `generate-command-strings.py` already walks every layout, so only its output changed.
- **File > Close Window dropped.** The only binding (`window.close`) acts on external dashboard
  windows, which the router does not track, so the item would have been disabled for good.
- **Windows and Linux Edit menu has no Cut, Copy, Paste or Select All.** An in-window menu takes
  the keyboard focus those actions need. R7 holds on macOS only.
- **Windows and Linux menus show no shortcut hints** (R6 holds on macOS only). They reuse the
  context-menu component, which has none; giving the items real `Action` shortcuts would collide
  with the windows' own `Shortcut` objects.
- **Operator deployments (`runtimeMode`) get no menu bar** on any platform: nearly every entry is
  an authoring command.
- **The bar resolves against each window's existing `menuModel`,** not a router-owned copy. The
  main window's dashboard binding set gained `hostWindow` and a Full Screen handler so View > Full
  Screen works from the setup screen.
- **Size:** 1696 net lines against the approved 1150 (1.47 times). The manifest is 629 lines, not
  the estimated 230, because the house JSON style puts one key per line.
- **Second spike** (real `NSEvent` key presses, process not frontmost): a menu key equivalent
  fired its item exactly once and a native pick fired once. Whether it double-fires while a window
  with a matching `Shortcut` is key is still unmeasured, as is Cmd+C in a text field; AC4 and AC5
  settle both. `NativeWindow_macOS.mm` is not covered by `syntax-check.py` (it skips `.mm`).
- **Narrow windows (added 2026-12-27, approved by the maintainer in chat):** the in-window bar
  keeps the menus that fit between the window icon and the caption buttons and folds the rest
  into a trailing "..." menu as cascades. When the bar shares the title bar, the title is cut at
  the caption buttons and elided. Scrolling the bar was considered and rejected: it fights window
  dragging and hides menus with no hint. This takes the change past 1.5 times the approved size;
  the maintainer accepted that with the request.

## Amendment (2026-12-28): macOS standard window commands

Approved by the maintainer in chat on 2026-12-28, after a review against the Apple menu-bar
guidelines found five gaps. macOS only; the Windows and Linux menus are unchanged.

- **`shortcutMac` (command key).** Replaces `shortcut` on macOS. Cmd+M, Cmd+W and Ctrl+Cmd+F
  belong to the system's window commands there, so Start Menu moves to Ctrl+M (`Meta+M` in Qt
  spelling), Minimize takes Cmd+M, Close Window takes Cmd+W and Full Screen takes Ctrl+Cmd+F.
  The three window commands have no `shortcutWindows`: the native menu item owns the key, so no
  `Shortcut` object can fire a second time.
- **`ellipsis` (command key).** `MenuBarRouter.label()` appends "…" after translation. A title
  with the ellipsis baked in would have been a new string in every language and would have put
  the ellipsis on toolbar buttons too. Set on Open Project, Open CSV, Open MDF4, Save Project As,
  Restore Backup, Import Protobuf Schema and Save as Project. The in-window bar for Windows and
  Linux does not go through `label()` and shows no ellipsis.
- **Three commands:** `window.zoom`, `window.bringAllToFront` and `window.closeFocused`, bound
  application-wide to new `NativeWindow` slots (`performZoom:`, `arrangeInFront:`, and
  `QWindow::close()` on the focus window so its closing handler runs). This restores the File >
  Close Window entry the first build dropped. The slots are no-ops off macOS.
- **Widget window names.** `window.closeActive`, `window.minimizeActive` and `window.clearActive`
  are titled "Close Widget Window", "Minimize Widget Window" and "Clear Widget Window", as the
  Design table above always said.
- **Full Screen.** The macOS layout node overrides the title to "Enter Full Screen" with the
  checked title "Exit Full Screen" (a node may now override `titleChecked`), so the entry renames
  itself and shows no checkmark. Other platforms keep the "Full Screen" checkmark entry.

Unchecked, all on AC10: `NativeWindow_macOS.mm` has no syntax check; whether AppKit adds its own
"Enter Full Screen" to a menu titled View (a duplicate; the cure is the
`NSFullScreenMenuItemEverywhere` default set to NO before launch); whether Cmd+W double-fires in
the dialogs that carry their own `StandardKey.Close` shortcut (harmless if so: the second close
finds a closed window).

---
spec: 0141-menubar
phase: tasks
updated: 2026-12-27
---

# Tasks 0141 — Menu bar

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — Menu manifest and new commands

- **Files:** `app/rcc/commands/layouts/menubar.json`, `app/rcc/commands/app.json`, `app/rcc/rcc.qrc`
- **Does:** Authors the `menubar` surface (one `submenu` per menu; `platform`, `role`, `anyOf`
  node keys) and the commands `edit.cut/copy/paste/selectAll`, `window.minimize`, `app.menuBar`.
- **Verify:** both files parse; every id named exists in a command manifest.
- **Deps:** none
- [x] done

### T2 — Registry: load the surface, filter by platform

- **Files:** `core/Ui/UI/CommandRegistry.cpp`
- **Does:** `loadLayout` line; `filterLayoutNodes` drops nodes whose `platform` is the other one;
  `commandNode` passes `anyOf` through.
- **Verify:** `syntax-check.py`, `code-verify.py --check`.
- **Deps:** T1
- [x] done

### T3 — Native window helpers

- **Files:** `core/Ui/Platform/NativeWindow.h`, `NativeWindow_CSD.cpp`, `NativeWindow_macOS.mm`,
  `CSD.h`, `CSD.cpp`
- **Does:** `menuBarVisible` preference, `titlebarItem(window)`, `sendEditKey(action)` (delivers
  the standard key to the focus window, so the Edit items reach any text control), and a leading
  inset on the CSD title bar so the title clears the menus.
- **Verify:** `syntax-check.py` (macOS file only is in the database; the CSD files SKIP),
  `code-verify.py --check`.
- **Deps:** none
- [x] done

### T4 — Bindings and the router

- **Files:** `app/qml/Commands/AppCommandBindings.qml`, `app/qml/Commands/MenuBarRouter.qml`
- **Does:** Behavior for the six new commands; the router tracks the last active of the main
  window and the Project Editor and resolves a node through that window's model, then the main
  model. Binding-set order of the handed-out models is the windows' own.
- **Verify:** `code-verify.py --check`, `registry-verify.py`.
- **Deps:** T1, T3
- [x] done

### T5 — macOS renderer

- **Files:** `app/qml/Widgets/NativeMenuBar.qml`, `app/src/main.cpp`, `app/qml/main.qml`
- **Does:** App-wide labs `MenuBar` built from the surface; unresolved items disabled; role items
  ignore `visible`; rebuilt on retranslation. `AA_DontUseNativeMenuBar` stays set off macOS.
- **Verify:** `code-verify.py --check`, `syntax-check.py app/src/main.cpp`.
- **Deps:** T2, T4
- [x] done

### T6 — Windows/Linux renderer and hosts

- **Files:** `app/qml/Widgets/WindowMenuBar.qml`, `app/qml/MainWindow/MainWindow.qml`,
  `app/qml/ProjectEditor/ProjectEditor.qml`, `app/qml/MainWindow/Panes/Toolbar.qml`,
  `app/qml/ProjectEditor/Sections/ProjectToolbar.qml`
- **Does:** Themed in-window bar; sits in the CSD title bar when there is one, else in a strip the
  toolbars make room for. Hosts register their models with the router.
- **Verify:** `code-verify.py --check`.
- **Deps:** T3, T4
- [x] done

### T7 — Preference, tooling, docs

- **Files:** `app/qml/Dialogs/Settings/SettingsGeneralPage.qml`, `scripts/registry-verify.py`,
  `scripts/generate-command-strings.py`, `core/Ui/UI/CommandStrings.cpp`,
  `doc/claude/architecture/commands-icons.md`
- **Does:** "Show Menu Bar" switch (hidden on macOS); the verifier and the string generator walk
  `menubar.json`; the architecture doc gains a "Menu bar" section.
- **Verify:** `registry-verify.py`, `generate-command-strings.py --check`, `scripts/tests/`.
- **Deps:** T1 to T6
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [ ] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [ ] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [ ] Hotpath not touched.
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.

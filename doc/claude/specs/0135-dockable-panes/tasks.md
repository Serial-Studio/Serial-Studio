---
spec: 0135-dockable-panes
phase: tasks
updated: 2026-12-14
---

# Tasks 0135 — Dockable panes

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — Pane descriptor and stack

- **Files:** `app/qml/Widgets/Docking/DockPane.qml`, `app/qml/Widgets/Docking/DockStack.qml`
- **Does:** The descriptor is the item that moves, so a pane's content is built once and only
  re-parented. The stack draws the caption, the tab row and the holder, and reports caption and
  tab drags in scene coordinates.
- **Verify:** `code-verify.py --check`; loaded by the T5 harness.
- **Deps:** none
- [x] done

### T2 — Drop overlay and rail

- **Files:** `app/qml/Widgets/Docking/DockDropOverlay.qml`, `app/qml/Widgets/Docking/DockRail.qml`
- **Does:** One target per edge during a drag; one button per pane on a folded edge. Every
  control binds a literal-prefixed `objectName`.
- **Verify:** `code-verify.py --check`; loaded by the T5 harness.
- **Deps:** T1
- [x] done

### T3 — Dock area

- **Files:** `app/qml/Widgets/Docking/DockArea.qml`
- **Does:** Three always-present split slots, the layout model, re-parenting, drop resolution,
  the fold rule (content minimum plus side sizes against the width, never a binding on a slot's
  own width) and persistence under `Dock/<settingsKey>`.
- **Verify:** `code-verify.py --check`; T5.
- **Deps:** T1, T2
- [x] done

### T4 — Register the QML files

- **Files:** `app/CMakeLists.txt`
- **Does:** Lists the five new files beside the other `qml/Widgets` entries.
- **Verify:** read-back; the maintainer's build.
- **Deps:** T1-T3
- [x] done

### T5 — Offscreen harness (AC3, AC5)

- **Files:** `tests/qml/test_dock_area.py`
- **Does:** Loads the component under PySide6 offscreen with stub theme and font objects; moves
  panes through every edge and a stack and checks scroll and typed text survive, the fold rule,
  the drop targets, and a save/restore round trip through a fresh instance.
- **Verify:** `pytest tests/qml -v` (no app needed).
- **Deps:** T3
- [x] done

### T6 — Convert the overview

- **Files:** `app/qml/ProjectEditor/Views/FlowDiagram.qml`,
  `app/qml/ProjectEditor/Views/FlowDiagram/DiagramPalette.qml`,
  `app/qml/ProjectEditor/Views/FlowDiagram/DiagramInspector.qml`
- **Does:** Palette, inspector and canvas move into a `DockArea`; the two strips lose their own
  frame and the inspector its caption. Palette entry names and the palette's drag signals stay
  as they are. The toolbar switches keep driving `paletteVisible` / `inspectorVisible`, which
  feed each pane's `shown`, so `ProjectView.qml` needs no edit.
- **Verify:** `code-verify.py --check`; maintainer walks AC1, AC2, AC4, AC6, AC8.
- **Deps:** T3, T4
- [x] done

### T7 — Integration test (AC7)

- **Files:** `tests/integration/test_ui_automation.py`
- **Does:** Reaches a palette entry by its existing name in whatever arrangement the maintainer
  has set (tab when docked or stacked, rail button when folded).
- **Verify:** maintainer runs it against a live app.
- **Deps:** T6
- [x] done

### T8 — Docs

- **Files:** `doc/help/Project-Editor.md`, `doc/claude/architecture/docking.md`, `doc/claude/architecture.md`
- **Does:** A user section on arranging the two panes; the component contract for the next
  adopter.
- **Verify:** `documentation-verify.py` on the help page.
- **Deps:** T6
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there. (AC3 and AC5 are;
  the rest are the maintainer's walk, listed in `doc/claude/TODO.md`.)
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] `qt-cpp-review` run on the C++ diff; findings addressed or noted. (No C++ in this spec.)
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed. (doc/help
  changed; not run, the maintainer's `Icons` checkout is dirty and the script rewrites trees.)
- [x] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [x] `spec.md` status set to `done`. (The size overrun was re-approved; see Build Notes.)

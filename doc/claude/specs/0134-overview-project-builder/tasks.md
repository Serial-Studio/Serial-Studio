---
spec: 0134-overview-project-builder
phase: tasks
updated: 2026-12-13
---

# Tasks 0134 — Build a project from the overview diagram

> **The ordered checklist.** `/ss-implement` decomposes the Design in [`spec.md`](./spec.md)
> into units that are small, ordered, and *individually verifiable*, works the list top to
> bottom and keeps the boxes current. No approval gate: the spec was the gate.

## Tasks

### T1 — Re-parenting sub-object

- **Files:** `core/Pipeline/DataModel/Project/ProjectReparent.{h,cpp}` (new), `app/CMakeLists.txt`
- **Does:** `moveDatasetToGroup`, `moveGroupToSource`, `moveOutputWidgetToPanel`,
  `moveActionToSource`. Each validates first and returns a refusal reason without opening an
  undo scope; on success one `ProjectUndoScope`, unique ids kept, device ids carried to
  children, the same change signals an existing edit emits.
- **Verify:** lint, donor syntax check.
- **Deps:** none
- [x] done

### T2 — Model wiring and the group-device fix

- **Files:** `core/Pipeline/DataModel/ProjectModel.{h,cpp}`,
  `core/Pipeline/DataModel/Project/ProjectEntities.cpp`
- **Does:** member sub-object, four public slots; `updateGroup` carries the device to the
  group's output controls.
- **Verify:** lint, syntax check.
- **Deps:** T1
- [x] done

### T3 — Re-parenting unit test

- **Files:** `app/tests/tst_project_reparent.cpp` (new), `app/tests/CMakeLists.txt`
- **Does:** AC3 to AC7.
- **Verify:** donor syntax check; `ctest` is the maintainer's.
- **Deps:** T2
- [x] done

### T4 — Script reference scan and its test

- **Files:** `core/Pipeline/DataModel/Scripting/ScriptReferenceScan.h` (new),
  `app/tests/tst_script_reference_scan.cpp` (new), `app/tests/CMakeLists.txt`
- **Does:** literal-name scan of table and dataset API calls in JS and Lua, comments skipped.
  AC8.
- **Verify:** lint, donor syntax check.
- **Deps:** none
- [x] done

### T5 — Diagram links and the link toggle

- **Files:** `core/Pipeline/DataModel/Project/ProjectPresentation.{h,cpp}`,
  `core/Core/DataModel/FrameKeys.h`, `core/Pipeline/DataModel/Project/ProjectPersistence.cpp`,
  `ProjectLoader.cpp`, `core/Pipeline/DataModel/ProjectModel.{h,cpp}`
- **Does:** `linksForDiagram()`, extra ids on the diagram records, `diagramLinksVisible`
  saved only when false.
- **Verify:** lint, syntax check.
- **Deps:** T4
- [x] done

### T6 — Editor inspection

- **Files:** `core/Ui/ProjectEditor/ProjectEditor.{h,cpp}`
- **Does:** `inspect(kind, id, parentId)`, `clearInspection()`, `inspectedKind`. Selection with
  the view latch held; the latch is released on every path out.
- **Verify:** lint, syntax check; list of current-view readers checked.
- **Deps:** none
- [x] done

### T7 — Layout: drop zones, link endpoints

- **Files:** `app/qml/ProjectEditor/Views/FlowDiagram/DiagramLayout.qml`, `DiagramArrows.qml`
- **Does:** each node record carries what it accepts; links resolved to coordinates, collapsed
  ends land on the collapsed block; link style and highlight.
- **Verify:** lint.
- **Deps:** T5
- [x] done

### T8 — Palette, drag controller, inspector

- **Files:** `DiagramPalette.qml`, `DiagramDragController.qml`, `DiagramInspector.qml` (new),
  `app/qml/Commands/ProjectEditorMenuBindings.qml`, `app/rcc/rcc.qrc`
- **Does:** R1 to R6. The drag visual lives outside the node repeater; no model change before
  the drop.
- **Verify:** lint.
- **Deps:** T2, T6, T7
- [x] done

### T9 — Diagram and page wiring

- **Files:** `DiagramNode.qml`, `FlowDiagram.qml`, `app/qml/ProjectEditor/Views/ProjectView.qml`
- **Does:** select, drag start, keys (R7), scroll, zoom and selection kept across rebuilds
  (R13), palette and inspector placed, link toggle.
- **Verify:** lint.
- **Deps:** T8
- [x] done

### T10 — API commands

- **Files:** `core/Api/API/Handlers/ProjectListCommands.{h,cpp}`, `SealedPolicy.cpp`,
  `CommandCapabilities.cpp`, `app/rcc/ai/command_safety.json`, `CommandSafetyTable.cpp`
- **Does:** the four commands of R15. Policy classification named in chat before the edit.
- **Verify:** lint, syntax check, generator `--check`.
- **Deps:** T2
- [x] done

### T11 — Integration test

- **Files:** `tests/integration/test_project_reparent.py` (new)
- **Does:** AC12.
- **Verify:** byte-compile; run is the maintainer's.
- **Deps:** T10
- [x] done

### T12 — Docs

- **Files:** `doc/help/Project-Editor.md`, `doc/claude/architecture/project.md`,
  `doc/claude/TODO.md`
- **Does:** manual section, architecture note, remove the 0134 TODO line.
- **Verify:** `documentation-verify.py`, `claim-verify.py`.
- **Deps:** T9, T10
- [x] done

## Definition of Done

- [ ] Every acceptance criterion in `spec.md` is met and checked off there.
- [x] `python scripts/code-verify.py --check` is clean on all changed files (no new errors).
- [x] `qt-cpp-review` run on the C++ diff; findings addressed or noted.
- [x] Hotpath not touched.
- [x] Relevant `pytest` tests identified for the maintainer to run (listed in `spec.md`).
- [ ] `python scripts/sanitize-commit.py` run, only if a generator input changed.
- [ ] Diff is *what was asked, and only that* — no scope creep, no foreign files touched.
- [ ] `spec.md` status set to `done`.

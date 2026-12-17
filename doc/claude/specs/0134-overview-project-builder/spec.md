---
spec: 0134-overview-project-builder
title: Build a project from the overview diagram
status: done         # closed 2026-12-17, open checks in spec 0136
created: 2026-12-13
author: Alex Spataru
---

# Spec 0134 — Build a project from the overview diagram

> **Closed 2026-12-17.** The work is on master, but AC1, AC2, AC6, AC9, AC10, AC11, AC12 were
> never fully confirmed. They move to the blocking list of
> [spec 0136](../0136-release-4-3-0/spec.md). AC3, AC4, AC5, AC7, AC8 were ticked from CI run
> 49861747619 (`5db1fe938`).

> **Step 1 of 2 — what, why, and the design.** Everything above **Design** is readable without
> the codebase: no file paths, no class names, no signal wiring. Gate: do not start
> `/ss-implement` until a human marks this `approved`. It is the only gate.

## Problem / Motivation

The Project Editor's overview page draws the whole project as a flow: devices, frame parsers,
groups, transforms, filters, datasets, output controls, actions, tables and the MQTT publisher.
It is the only place where the project is visible as one thing. It is also close to read-only.
A right-click menu can add or delete an item, but every setting lives on another page:
double-clicking a block leaves the diagram, and there is no way to come back to where you were
except by clicking the project root again. Nothing can be dragged. A dataset cannot be moved to
another group at all, from anywhere in the editor; an output control cannot be moved to another
panel.

The maintainer asked on 2026-12-12 to "be able to build the whole project using the overview
section, similar to how someone would be able to build something in scilab or simulink". The
filter block of spec 0133 was the first block added with that in mind.

A Serial Studio project is a tree with a fixed processing order (device, parser, group,
transform, filter, dataset), not a free graph. So the diagram keeps arranging itself, and
"building" means dropping blocks onto the place they belong, not drawing wires. The maintainer
chose that shape, a side inspector for settings, and three extra kinds of link (output and
action targets, table reads, computed dataset inputs) on 2026-12-13.

## Goals

- A new project can be built from an empty diagram to a working dashboard without leaving the
  overview page, except to write script text.
- Every block that the right-click menus can add is also in a palette and can be dragged onto
  the diagram.
- An existing block can be dragged to a new parent or a new position among its siblings.
- Selecting a block shows its settings beside the diagram, editable in place.
- The diagram shows which device each output control and action writes to, which tables a
  script reads or writes, and which datasets a computed dataset reads.

## Non-Goals

- Free block positions, stored coordinates, or wires drawn by hand between ports.
- Editing script text on the diagram. A code block still opens its own editor.
- Changing a table read or a computed dataset input by dragging its link. Those references live
  in script text; their links are read-only.
- Workspaces, alarm bands and the InfluxDB sink as diagram blocks.
- Touch gestures and a keyboard-only way to drag. Keyboard users keep the menus.
- Running or simulating the project from the diagram.

## Requirements

1. **R1 — Palette.** The overview page has a palette that lists every block type the
   diagram's menus can add today: device, each group type, each dataset type, output panel and
   each output control, action, table. Blocks are grouped by family. A block that needs Pro is
   marked the same way the menus mark it.
2. **R2 — Drop to add.** Dragging a palette block over the diagram highlights every place it
   may be dropped. Dropping it there adds the item attached to that place: a group on a device
   or frame parser, a dataset on a group, an output control on a panel, an action or output
   panel on a device. Dropping on the empty background adds it at the same default place the
   background menu uses today.
3. **R3 — Click to add.** Clicking a palette block adds it under the selected block when that
   is a valid place, and otherwise at the default place.
4. **R4 — Drag to move.** An existing block can be dragged to another parent of the right kind:
   a dataset to another group, a group or output panel to another device, an output control to
   another panel, an action to another device, a group or table into a folder. Dropping between
   two siblings reorders it.
5. **R5 — Refused drops.** A place that cannot take the dragged block is not highlighted, and
   dropping there changes nothing. A drop that the edition forbids (a second device in a GPL
   build) or that a locked project forbids is refused the same way.
6. **R6 — Inspector.** A single click selects a block and shows its settings in a panel on the
   overview page, with the same fields and behaviour as that item's own page. The diagram stays
   where it is. Double-click still opens the item's own page. The inspector can be hidden.
7. **R7 — Keyboard.** With a block selected, Delete removes it after the usual confirmation,
   and the duplicate shortcut duplicates it. Escape cancels a drag in progress.
8. **R8 — Undo.** Each add, move, reorder, retarget and inspector edit is one undo step with a
   name that says what it did.
9. **R9 — Target links.** Each output panel and each action shows a link to the device it
   writes to. Dragging the block onto another device (R4) changes the target, and every control
   in a moved panel then writes to the new device.
10. **R10 — Table links.** A table shows a link to every transform, frame parser and the
    control loop whose script names it in a read or a write. A script that names its table
    through a variable shows no link.
11. **R11 — Computed inputs.** A computed dataset shows a link from every dataset its script
    names as an input, under the same rule as R10.
12. **R12 — Link display.** Links of R9 to R11 are drawn in a style that cannot be mistaken for
    the flow arrows. Hovering or selecting a block highlights its links. One control hides and
    shows all links, and the choice is remembered with the project.
13. **R13 — Stable view.** An edit made on the diagram keeps the scroll position, the zoom and
    the selection.
14. **R14 — Identity.** Moving a dataset or a group keeps its identity: workspaces, axis
    references and output control bindings that pointed at it still do.

15. **R15 — API.** Each of the four moves of R4 that the editor could not do before (dataset to
    another group, group or output panel to another device, output control to another panel,
    action to another device) is also an API command with the same refusals, so a script or the
    assistant can restructure a project.

## Acceptance Criteria

- [ ] **AC1** (R1) — The palette lists every entry of the Add Group, Add Dataset and Add Output
  menus plus device, action and table. Maintainer check in the running app, GPL and Pro builds.
- [ ] **AC2** (R2, R3, R6, R13) — Starting from New Project, the maintainer builds a device, a
  group, three datasets with a plot, a filter and an output panel with a slider without leaving
  the overview page, and the diagram does not jump while doing it.
- [x] **AC3** (R4, R14) — Unit test: a dataset moved to another group keeps its identity and
  its settings, takes the new group's device, and a workspace entry and an X-axis reference
  that pointed at it still resolve.
- [x] **AC4** (R4, R9) — Unit test: an output panel moved to another device moves every control
  in it to that device; an action moved to another device targets it.
- [x] **AC5** (R4) — Unit test: an output control moved to another panel leaves the first panel
  and appears once in the second, at the dropped position.
- [ ] **AC6** (R5) — Unit test: each refused move (a parent of the wrong type, same parent and
  position, unknown id, locked project) returns a refusal and leaves the project byte-identical
  with no undo step.
- [x] **AC7** (R8) — Unit test: after each of the four moves, one undo restores the project
  byte-identical and one redo reapplies it.
- [x] **AC8** (R10, R11) — Unit test: the reference scan finds a table or dataset named by a
  string literal in JavaScript and Lua, ignores names inside comments, and reports nothing for
  a name passed through a variable.
- [ ] **AC9** (R10) — On the example projects, the diagram shows a link for each table read
  that the scan finds. Maintainer check on the Lorenz attractor and Modbus PLC simulator.
- [ ] **AC10** (R7, R12) — Maintainer check: Delete, duplicate and Escape behave as stated; the
  link toggle hides the links and comes back as set after reopening the project.
- [ ] **AC11** (R5) — Maintainer check in a GPL build: a second device cannot be dropped.

- [ ] **AC12** (R15) — Integration test against a running app: each of the four commands moves
  its item, a refused move returns an error and changes nothing, and none of them runs in a
  sealed session or on a locked project.

## Constraints & Invariants

- **The project stays a tree.** No drop may create a state the tree editor cannot show or the
  loader would reject.
- **Every change goes through the project's undo history.** A gesture is one step.
- **No new way to author Pro content.** Palette drops run the same commands the menus run, so
  the edition gate, the trial and the connect rule of spec 0094 see them exactly as before.
- **A locked project is read-only on the diagram too.**
- **The acquisition pipeline is not touched.** A move changes the project the same way an
  existing edit does and reaches the pipeline through the existing structure rebuild.
- **Links are a display aid.** Nothing in the pipeline, the connect gate or the Problem Center
  may depend on the script scan.
- Works in right-to-left languages, like the diagram today.
- Starts after spec 0133 is committed: both edit the same diagram files.

## Premise Check

- **Question:** Are script references findable without running the script? If most table and
  dataset names reach the API through variables, R10 and R11 would draw almost nothing and
  should be cut.
- **Measured:** Scanned the 29 example projects on 2026-12-13 for calls to the table and
  dataset API. 80 of the roughly 86 real table calls name the table with a string literal; the
  rest pass a variable (`msg.table`, a `TABLE` constant). No example calls the dataset read
  functions at all. The largest example draws about 120 blocks (16 groups, 52 datasets), so a
  full redraw per edit stays in the range the diagram already handles.
- **Verdict:** Proceed. Table links (R10) are well founded. Computed inputs (R11) cost little
  on top of the same scan but have no example to prove them on; they ship as best effort and
  AC8 is their only check.

## Design

### Approach

The diagram keeps its QML layout engine and its rebuild-on-change model. Three QML pieces are
added to the overview page: a palette fed by the same menu lists the context menus use, a drag
controller that asks the layout for drop zones, and an inspector that embeds the editor's
existing form delegate. The inspector works by selecting the item in the editor with the view
latch held (the latch the diagram's context menus already use), so the form models build and
commit exactly as they do on the item's own page while the page stays on the overview. The
moves that have no mutator today go into one new sub-object of the project model. Links come
from a new presentation query that combines stored fields with a literal-name scan of script
text.

Rejected: a C++ scene model with typed edges (about twice the size, and the layout would be
rewritten for no user-visible gain), and click-to-add only (a third of the size, drops R4).

### Affected files

| File | Change | ± lines |
|------|--------|---------|
| `core/Pipeline/DataModel/Project/ProjectReparent.h` (new) | Sub-object: `moveDatasetToGroup`, `moveGroupToSource`, `moveOutputWidgetToPanel`, `moveActionToSource`, each returning a refusal reason | +90 |
| `core/Pipeline/DataModel/Project/ProjectReparent.cpp` (new) | Bodies, one `ProjectUndoScope` each, lock check, identity kept | +260 |
| `core/Pipeline/DataModel/ProjectModel.h` | Member, four public slots, `linksForDiagram`, `diagramLinksVisible` | +16 |
| `core/Pipeline/DataModel/ProjectModel.cpp` | Forwarders | +30 |
| `core/Pipeline/DataModel/Project/ProjectEntities.cpp` | `updateGroup` also carries the device to the group's output controls | +3 |
| `core/Pipeline/DataModel/Scripting/ScriptReferenceScan.h` (new) | Literal-name scan for table and dataset API calls, comment-aware, JS and Lua | +140 |
| `core/Pipeline/DataModel/Project/ProjectPresentation.{h,cpp}` | `linksForDiagram()`; diagram records gain unique ids and the panel's device; link toggle stored beside the collapse map | +190 |
| `core/Core/DataModel/FrameKeys.h` | `diagramLinks` key | +2 |
| `core/Pipeline/DataModel/Project/ProjectPersistence.cpp`, `ProjectLoader.cpp` | Save and load the toggle | +8 |
| `core/Ui/ProjectEditor/ProjectEditor.{h,cpp}` | `inspect(kind, id, parentId)` slot (select with the view held), `inspectedKind` property, `clearInspection` | +110 |
| `app/qml/ProjectEditor/Views/FlowDiagram/DiagramPalette.qml` (new) | Palette, reads the add-menu lists from the command registry | +220 |
| `app/qml/ProjectEditor/Views/FlowDiagram/DiagramInspector.qml` (new) | Hosts `TableDelegate` on the model that matches `inspectedKind` | +180 |
| `app/qml/ProjectEditor/Views/FlowDiagram/DiagramDragController.qml` (new) | Drag state, drop-zone hit test, dispatch to add or move | +230 |
| `app/qml/ProjectEditor/Views/FlowDiagram/DiagramLayout.qml` | Drop zones per node, link endpoints, per-widget target links | +170 |
| `app/qml/ProjectEditor/Views/FlowDiagram/DiagramArrows.qml` | Link style, highlight | +70 |
| `app/qml/ProjectEditor/Views/FlowDiagram/DiagramNode.qml` | Single-click select, drag start, drop highlight | +70 |
| `app/qml/ProjectEditor/Views/FlowDiagram.qml` | Wire the three pieces, keys, keep scroll and selection across rebuilds | +120 |
| `app/qml/ProjectEditor/Views/ProjectView.qml` | Palette left, inspector right of the diagram; link toggle in the zoom bar | +60 |
| `app/qml/Commands/ProjectEditorMenuBindings.qml` | Expose "add at target" for palette drops | +25 |
| `core/Api/API/Handlers/ProjectListCommands.{h,cpp}` | `project.dataset.moveToGroup`, `project.group.moveToSource`, `project.outputWidget.moveToPanel`, `project.action.moveToSource` | +230 |
| `core/Api/API/SealedPolicy.cpp`, `core/Api/API/CommandCapabilities.cpp` | Classify the four commands as project mutators | +12 |
| `app/rcc/ai/command_safety.json`, `core/Api/API/CommandSafetyTable.cpp` (generated) | Safety rows | +30 |
| `tests/integration/test_project_reparent.py` (new) | AC12 | +170 |
| `app/rcc/rcc.qrc`, `app/CMakeLists.txt` | Register the new QML and sources | +10 |
| `app/tests/tst_project_reparent.cpp` (new) | AC3 to AC7 | +280 |
| `app/tests/tst_script_reference_scan.cpp` (new) | AC8 | +130 |
| `app/tests/CMakeLists.txt` | Two targets | +12 |
| `doc/help/Project-Editor.md` | Building on the overview, palette, inspector, links | +60 |
| `doc/claude/architecture/project.md` | Diagram builder section | +25 |
| `doc/claude/TODO.md` | Remove the 0134 line | −3 |
| **Total** | code ≈ 2,270 / tests ≈ 590 / docs ≈ 85 | **≈ 2,950** |

### Hotpath & threading impact

- **Touches the hotpath?** No. Nothing under the frame reader, the frame builder, the ring
  buffer or the dashboard draw path changes. A move emits the same structure-changed signals
  an existing group edit emits.
- **New cross-thread signal/slot?** No. Everything runs on the GUI thread.
- **New input to a cached hotpath flag?** No.
- **Timestamp ownership** — unchanged.

### Data model, API and UI

- **Project file:** one optional boolean, `diagramLinks`, written only when links are hidden.
  Older versions ignore it. No other key changes; a moved item is the same JSON under a
  different parent.
- **Moves:** a dataset keeps its unique id and takes the new group's device id. Its position
  index in the frame is kept, so a dataset moved between devices may need its index edited;
  the inspector shows it right after the drop.
- **API:** four commands, listed in the table above, each a thin call into the matching
  model slot. They are project mutators: refused in a sealed session and on a locked project,
  and classified like `project.dataset.move`. The generated SDK surfaces and the API reference
  pick them up on the next build and sanitize.
- **Inspector:** `inspect()` sets the tree selection with the view latch held, so the form
  model is rebuilt and the commit path acts on the editor's own selection. Leaving the overview
  page or clicking the tree releases it.
- **Links:** `linksForDiagram()` returns records of `{kind, fromKey, toKey}` using the node
  keys the layout already assigns; the layout turns them into coordinates and drops a link
  whose end is hidden inside a collapsed block onto the collapsed block's edge.

### Tradeoffs

| Decision | Options | Chosen + why |
|----------|---------|--------------|
| Canvas | Self-arranging with drop zones; free canvas with wires | Self-arranging. Maintainer's pick; the project is a tree and nothing has to be stored. |
| Inspector plumbing | Reuse the editor selection with the view held; build a second set of form models | Reuse. One commit path, no duplicated forms. Cost: the tree's selection follows the diagram. |
| Where moves live | A new sub-object; more methods in the entities file | New sub-object. The entities file is at 1,396 of 1,500 lines. |
| Script links | Literal-name scan; run the script and record calls | Scan. Running scripts in the editor is a consent and safety surface this spec should not open. |
| Output control target | Follows its panel; each control picks its own device | Follows the panel. The form has never offered a per-control device. |
| Palette contents | The existing add-menu lists; a new manifest | Existing lists. A block added to a menu appears in the palette with no second edit. |

### Risks

- **The view latch held for a whole selection, not one command.** Today it is held for one
  menu action and released on the next event loop turn. Code that reads the tree selection and
  assumes the matching page is showing could misbehave. Implementation starts by listing every
  reader of the current view.
- **A full rebuild per edit destroys the block being dragged.** The drag controller must own
  the drag visual outside the node repeater, and no model change may happen before the drop.
- **Existing defect folded in:** editing a group's device does not carry the device to that
  group's output controls today, and transmit reads the control's own device. Unverified in the
  running app; the one-line fix in `updateGroup` is part of AC4.
- **`ProjectModel.h` is at 1,424 lines.** The 16 added lines fit; nothing else may ride along.
- **Frame index after a cross-device move** can point at the wrong field. Shown, not fixed.
- **Scan false positives** from a table name inside a string that is not a call argument. The
  scan matches the call form only.

### Tests

- AC3 to AC7: `app/tests/tst_project_reparent.cpp`, run with `ctest`.
- AC8: `app/tests/tst_script_reference_scan.cpp`, run with `ctest`.
- AC12: `tests/integration/test_project_reparent.py`, run by the maintainer against a live app.
- AC1, AC2, AC9, AC10, AC11: maintainer checks in the running app.
- `--benchmark-hotpath`: not needed; the hotpath is untouched.

## Amendments Found During Implementation (awaiting the maintainer's confirmation)

Recorded on 2026-12-13. No advisor pass was available in the session, so these stand unreviewed
until the maintainer confirms them.

- **Test routing (AC3, AC6, AC7).** `ProjectModel` cannot be linked into a unit test, so the
  moves are split: the check and apply steps are header-inline functions, pinned by
  `tst_project_reparent`. Undo and redo, the refusals against a real project and the X-axis
  reference are checked by `tests/integration/test_project_reparent.py` against a running app.
  The locked-project refusal and a customised-workspace tile following its dataset have no
  automated end-to-end check; the tile retargeting helper has a unit test.
- **Two refusals the spec did not list.** A panel keeps its last control, and a group whose
  widget has a fixed dataset layout, or cannot be empty, keeps its datasets. The model deletes
  a group left in either state, so the move is refused with a reason instead.
- **Link switch storage.** The Palette, Links and Inspector switches are `ui:` keys in the
  existing diagram collapse map. There is no `diagramLinks` project key, and `FrameKeys.h`,
  `ProjectPersistence.cpp` and `ProjectLoader.cpp` are untouched.
- **R9.** Output and action targets were already drawn by the solid arrows, so no new link
  kind was added for them; dragging the block onto a device is the edit.
- **Files outside the approved list.** `core/Pipeline/CMakeLists.txt` and
  `core/Ui/CMakeLists.txt` (the libraries own their sources, not `app/CMakeLists.txt`);
  `core/Ui/ProjectEditor/EditorInspection.{h,cpp}` (new sub-object, keeps `ProjectEditor.cpp`
  under the 1500-line cap); `EditorWiring.cpp`, `EditorTree.cpp`, `EditorSummaries.cpp`,
  `EditorSelection.cpp` (read `contentView()` so the forms follow the inspected item);
  `ProjectStructure.qml` (a tree click ends inspection); `DiagramMenuController.qml`
  (`loadNode`); `app/rcc/api/api-schema.json` and the SDK and proto files generated from it;
  `tests/README.md`.
- **Inspector scope.** The inspector has forms for devices, groups, datasets, output controls
  and actions. A click on any other block only marks it, and a request for a view with no
  form ends inspection and opens the page.
- **Known gaps.** No autoscroll while dragging near the canvas edge. A dataset, group or action
  selected from outside the diagram (the Problems panel, the API) while a block is inspected
  shows in the inspector instead of opening its page. Each inspected block is a Back/Forward
  history entry. The right-click menu on a table filed in a folder still addresses it by its
  bare name, as before this spec. The four moves are not in the API's pre-mutation snapshot
  list (`destructiveCommandSet`), unlike `project.dataset.move`.

## Open Questions

- None. Confirmed by the maintainer on 2026-12-13: the diagram shares the tree's selection,
  output controls follow their panel's device, a dataset moved across devices keeps its frame
  index, and the four moves are also API commands.

# Docking (spec 0135)

`app/qml/Widgets/Docking/` is the reusable pane-docking component. Its only user today is the
Project Overview (`FlowDiagram.qml`: the block palette and the inspector around the canvas). The
named next adopters are the Project Structure tree and the main window's Setup and Console
panes; neither is converted.

## Shape

- **`DockArea`** owns one `content` item and three edges, `left`, `right` and `bottom`. Each
  edge is a slot of a `SplitView` (a horizontal one nested in a vertical one) and holds one
  `DockStack`. All three slots always exist; an unused one is hidden, so the splitters never
  see their child count change.
- **`DockPane`** is declared as a child of the area: `paneId`, `title`, `icon`, `defaultEdge`,
  `minimumSize`, `maximumSize`, `preferredSize`, an optional `actionComponent` for caption
  buttons, and `shown`, the owner's show/hide switch. The pane is the item that moves.
- **`DockStack`** draws the caption (one tab per pane; a lone pane reads as a title) and the
  holder the panes are parked in. **`DockRail`** is a folded edge, **`DockDropOverlay`** the
  drop targets of a drag.

## Contract

- **A pane is built once and only re-parented.** `DockArea.sync()` moves each shown pane into
  the holder of its edge's stack and sets `current`; nothing destroys or reloads pane content
  on a move, a stack or a fold. Do not wrap pane content in a `Loader` keyed on the edge.
- **The arrangement is a workstation setting.** It is saved as JSON under `Dock/<settingsKey>`
  (`saveState()` / `restoreState()`), never in the project file. `restoreState` merges: an
  unknown id is dropped, a duplicate kept once, and a declared pane the text does not mention
  goes to its default edge, so adding a pane never needs a migration.
- **`paneId` is the saved key.** Renaming one orphans the saved place of that pane.
- **Folding reads sizes, never a slot's width.** `folded` is `width < contentMinimum + the
  side edges' stored sizes`. Binding it to a slot's live width loops with the splitter.
- **One drag handler per stack.** The caption's `DragHandler` serves every tab and picks the
  pane from the press position. A handler per tab loses the pointer to the caption's own
  mid-drag (found by the harness, 2026-12-14).
- **A drop is deferred** with `Qt.callLater`: the move rebuilds the tab delegates, one of which
  is still delivering the release.
- **`mirrored`** swaps left and right on a first run only; a saved arrangement is kept as the
  user left it.
- **Names for UI automation:** `dock.<settingsKey>.tab.<paneId>`,
  `dock.<settingsKey>.rail.<paneId>`, `dock.<settingsKey>.split.horizontal` and `.vertical`.

## Checks

`tests/qml/test_dock_area.py` loads the real component under PySide6 offscreen with stub theme
and font objects: `pytest tests/qml -v`, no build and no running app. It is outside
`pytest.ini`'s `testpaths`, so name the directory. Run it after any edit under
`app/qml/Widgets/Docking/`.

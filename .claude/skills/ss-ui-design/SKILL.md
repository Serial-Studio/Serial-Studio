---
name: ss-ui-design
description: >-
  Serial Studio's UI design language and the workflow for changing chrome: dialogs, sidebars,
  toolbars, the setup pane, the Project Editor, the Historian, the own Qt Quick Controls style
  under app/qml/Style, and the icons a surface needs. Use when asked to "redesign", "modernize",
  "restyle", "make it look like Preferences / Welcome", "add a sidebar", "add an icon for X",
  "add an animation", or when a screenshot comes back with "this looks off". Holds the rules the
  maintainer settled by looking at the running app, the things he rejected, and the recipes
  (edge-to-edge sidebar, 48 px strip, new colour icon in every pack, per-site combo tint,
  motion). It does NOT build or launch the app.
---

# Serial Studio UI design

Read this before touching chrome QML. It pairs with `qt-qml` (QML mechanics), `ss-theme`
(theme JSON) and [commands-icons.md](../../../doc/claude/architecture/commands-icons.md)
(the icon and command registries). Where they conflict on look, this file wins; on mechanics
and lint, they win.

## How the maintainer judges UI

- **The running app is the only verdict.** A mock that looks right has been rejected once it
  was in the app more than once. Get the port as close to the mock as possible, and say
  plainly what you could not see (motion, GPU path, Windows/Linux).
- **When he sends a reference screenshot, find what structure it shows before copying any
  detail.** A macOS System Settings screenshot meant "a real sidebar, like our Welcome
  dialog", not "icon tiles". If the app already has a donor that does the thing (Welcome for
  sidebars, the Project Structure search box for strip height, the console toolbar for a pane
  band), copy the donor.
- **Restraint.** Ask before inventing: new glyph styles, coloured tiles, status pills and a
  one-row toolbar were all built and then thrown away.
- **Report short, verdict first**, and say built / not built and what was rendered.

## Settled rules

Controls (own style in `app/qml/Style`, module `SerialStudioStyle`, Fusion outer box kept so
existing margins hold):

- 24 px control height; radius 5 for controls, 5-6 for rows and tiles, 8 for cards.
- Selection is a grey wash of the text colour. Blue is for the one primary action and for
  check boxes and switches.
- No per-call-site `background:` on a style control. A site re-tints through the palette
  (`palette.base: ...`), which the style reads.
- Combo boxes use the text-field background (`palette.base`). Exceptions that keep the panel
  tone (`groupbox_background`): the device/driver selector, the console's bottom combos, the
  Extension Manager category filter.
- Colour (Office-family) icons and menu bars stay. Icons come from the active icon pack
  through `Cpp_Misc_IconRegistry.icon(category, name, px)` with `icon.color: "transparent"`.

Toolbars:

- **The ribbon stays.** The one-row toolbar with a search box was ported and discarded. Ribbon
  buttons keep their hover and press fill.
- A secondary strip (first toolbar of a Project Editor view, Session Details) is **48 px,
  level with the search box beside it**, icon beside label at 18 px. `Widgets.CommandToolbar`
  has `compact: true` for this. Buttons on a secondary strip draw no fill on hover or press;
  a checked toggle still fills.
- Any toolbar-like button is flat.
- A pane-level mode switch is a toolbar band in the console toolbar's look, not a segmented
  control (see the operation-mode bar in `MainWindow/Panes/Setup.qml`): colour icons at 20 px,
  labels that drop to icon-only below a calculated width, one shared selection wash.

Sidebars (Preferences, Deploy, Session Explorer; donor is the Welcome dialog):

- Edge to edge: under the caption, down to the window border, one 1 px divider. Never an
  inset rounded card.
- Rows are plain `ItemDelegate`s with an 18 px pack icon. **No coloured icon tiles, no mono
  glyphs.**
- Dialog buttons (Reset, Close) sit in the content column to the right of the sidebar.
- No caption text on these windows (`titleColor: "transparent"`); it never centres over the
  content.

Dialog footers and behaviour (from the 2027-01 consistency audit):

- Footer row: utilities and destructive actions on the left, a fill spacer, then Cancel/Close,
  then the one confirming button at the far right. `spacing: 8`, 20 px above the row
  (`Layout.topMargin` makes up what the parent spacing lacks), `Widgets.IconButton` with an
  icon at the default 18 px.
- A button that only closes is never `highlighted`. At most one highlighted button per window.
- `SmartDialog` closes on Escape (`closeOnEscape: false` for code editors and the assistant)
  and Return clicks `defaultButton`; set `defaultButton` to the highlighted button's id. Never
  set it on a consent or trust prompt.
- A destructive action from QML asks first:
  `Cpp_Misc_Utilities.confirmDestructive(headline, detail, windowTitle)` (Yes / Cancel,
  Cancel default). C++ prompts use the same button set with the Warning icon.
- Form labels carry no trailing colon. Labels that open a picker or another window end in
  "…" (typed inside `qsTr`; the linter rejects the character in C++ and in plain strings).
  Menus and buttons are Title Case; tooltips and placeholders are sentence case.
- Tooltip delay is 700 ms; `PushButton` and `IconButton` show a set `ToolTip.text` themselves.
- Secondary strips are 48 px, section headers `customUiFont(0.75, true)` uppercase, cards
  radius 8, scroll bars follow `Cpp_NativeWindow.overlayScrollBars`.
- A raw `ComboBox` becomes `Widgets.Combo` only when it is not `editable` and has no own
  `delegate`/`contentItem`; drop a hand-written toggle sound, Combo already plays it.

Rejected, do not re-propose: the one-row toolbar; a "connected" LED pill; an "Edited"
indicator; coloured rectangles behind icons; mono glyphs in settings sidebars; neutral icon
tiles.

## Recipes

### Edge-to-edge sidebar on a `Widgets.SmartDialog`

```qml
contentPadding: 0
captionOverlay: true          // Windows/Linux: content runs under the caption too
titleColor: "transparent"

dialogContent: RowLayout {
  spacing: 0                  // and no `clip: true` here: it cuts the caption extension

  Rectangle {
    Layout.fillHeight: true
    Layout.preferredWidth: 200
    color: root.sidebarColor

    Rectangle {               // paints under the caption
      color: parent.color
      width: parent.width
      y: -root.titlebarHeight
      height: root.titlebarHeight
    }
    // rows: ColumnLayout, anchors.margins: 10, spacing: 2
  }

  Rectangle {                 // divider, with the same caption extension
    implicitWidth: 1
    Layout.fillHeight: true
    color: Cpp_ThemeManager.colors["groupbox_border"]
  }

  ColumnLayout { Layout.margins: 16; Layout.topMargin: 8 /* content, then the button row */ }
}
```

- `SmartDialog.sidebarColor` is the tone: the panel colour where the theme separates it from
  the window, else a 6 % wash of the text colour (both Fluent themes need the wash).
- `captionOverlay` is read once by `CSD::Window` (`core/Ui/Platform/CSD.cpp`): the content
  container starts at y 0, `Cpp_NativeWindow.titlebarHeight()` returns the caption height and
  `frameTopInset()` returns 0, and the title bar paints only the window buttons. Every other
  window keeps the opaque strip. This path has never been run; check it on Windows first.
- A component that owns the pane (`SessionExplorerTraces.qml`) takes `captionHeight` and
  `paneColor` from the dialog instead of reaching for `root`.

### A dialog that comes out too wide

A `ColumnLayout` ignores an `implicitWidth` you assign; a wrapping `Label` reports its
one-line width and stretches the window. Give the intro label `Layout.preferredWidth: <width>`
and every other wrapping label `Layout.fillWidth: true` with `Layout.preferredWidth: 1`.

### One panel, two hosts

When a dialog's content must also appear as a Preferences page, move it into a panel `Item`
(`Dialogs/LicensePanel.qml`), anchor its column top/left/right (not `fill`, or it stretches),
and load it from both. Inside a `Loader` use a relative `source: "Panel.qml"`. Register the
file in `app/CMakeLists.txt`; a lint allowlist keyed on the old file (`_TRIAL_PARITY_ALLOWED`
in `scripts/code-verify.py`) moves with the content.

### Motion

Contract: `qt-qml` "Motion contract". What was added and why it is safe:

- **Switch** (`Style/Switch.qml`): knob slide and pill colour fade, 140 ms, enabled only while
  pressed or for 200 ms after release (a `Timer` restarted in `onPressedChanged`), so a switch
  a recycled row rebinds snaps. The slide is gated on `reduceMotion`; the fade is not.
- **Sliding selection wash**: do not put a `Behavior on x` on it, or every pane resize
  animates. Keep `x` a plain binding, and in `onTargetChanged` set a `Translate` to
  `previous.x - target.x` and animate it to 0 (180 ms, `OutCubic`). Guard the first call:
  `previous` and `target` are null while the component builds. The buttons then expose
  `Accessible.checked` instead of `checked`, so they draw no fill of their own.
- **Enabled/disabled dimming**: `Behavior on opacity` (140 ms) on the style control roots, and
  on the inner parts of Switch, CheckBox and RadioButton. Known cost: it also reaches controls
  inside `Widgets/Dashboard/` and recycled table rows; if a fade shows up on scroll, gate it
  there.

### A new colour icon, in every pack

Never reach for a stand-in icon (a menu glyph for "Taskbar") and never default a pack to the
Office fallback: find it, and where a style has none, draw it in that style.

The licensed icon repo is the sibling checkout `../Icons`. It is private and is what the
maintainer's local build compiles (`Icons/art.qrc`, not `app/rcc/art-free.qrc`). Never copy
its files into this repo, never rewrite a tracked file there, and leave its commit to him.

1. **Pick the metaphor and search** with the Icons8 MCP (`search_icons` is free). Platforms:
   `office` (house set, 40 px), `fluency` (Fluent), `color` (Flat Color), `ios` (Fine Line),
   `fluency-systems-regular` (Outline), `liquid-glass-color` (Glass), `deco-color` (Deco).
   Look at the free preview first:
   `https://img.icons8.com/?id=<id>&format=png&size=96`.
2. **Download** with `get_icon_svg` (one paid download each, 100 per hour). Do not retype the
   SVG: harvest it from the session transcript (`~/.claude/projects/<project>/<session>.jsonl`,
   pair each `tool_use` named `*get_icon_svg` with its `tool_result` and `json.loads` the
   text), check `QSvgRenderer.isValid()`, and write the raw file.
3. **Targets**: house `Icons/icons/<category>/32/<name>.svg`; packs
   `Icons/iconpacks/<pack>/<category>/48/<name>.svg`.
4. **Normalize and register**, from this repo:
   `python3 scripts/icon-packs.py --art-root ../Icons house-sync`, then
   `... normalize <pack>` for each pack touched, then `... qrc`, then `... check`.
5. **A style with no such icon**: draw it from that pack's own files.
   - Glass: 32 viewBox, each shape filled with a gradient of one colour from opacity .95 to
     .5, a white rim gradient (.6, 0, .3), white plates at .8 / .5 / .6.
   - Deco: 48 viewBox, flat shapes with diagonal gradients from a fixed set
     (`#faf3df`→`#5578b8`, `#e8e189`→`#8f4433`, `#cae8d4`→`#2d3352`, `#faf3df`→`#8784b8`).
   - Glass Translucent is derived from the Glass file: every non-white `stop-color` becomes
     the grey `round(138 + 0.28 * Y)` with `Y = 0.2126 R + 0.7152 G + 0.0722 B`, and its
     `stop-opacity` is multiplied by 0.75. Fitted from existing pairs, within one grey level.
6. **Basic pack and the public tree**: draw a 48 px SVG in the Basic look under
   `doc/art/drawn/` (soft radial ground shadow, vertical gradients, 1 px darker stroke at
   about .7 opacity, white top highlight; reuse shapes from a neighbour such as
   `menu-bar.svg`, `scatter.svg`, `notification-disabled.svg`). Then add, sorted:
   a row in `doc/claude/specs/0115-icon-packs/icons8-map.csv` (every style's id, the house
   id in the note), a line in `icon-bases.txt`, `base,<key>,drawn,<file>,final,<tabler>,` in
   `doc/claude/specs/0116-tango-public-icons/art-map.csv`, and `<category>/32/<name>` in
   `art-targets.txt`. Run `python3 scripts/basic-art.py --cache <scratch dir>` and
   `python3 scripts/art-verify.py` (must end `0 error(s), 0 stand-in(s)`).
7. **Render a sheet** of the new icon across all packs next to an existing one before handoff.

Mono button glyphs (`qrc:/icons/buttons/*.svg`) are a different lane: `button,<key>,tabler,
<name>` rows in `art-map.csv` for the public tree, Icons8 `fluency-systems-regular` in
`Icons/icons/buttons/`. A glyph that exists in only one tree shows as
`IconImage: Cannot open` in the other build. Remove glyphs a rejected design leaves unused.

## Workflow and checks

- **Mock gallery** lives outside the repo at `../ui-mocks` and renders the real QML files
  against fakes. Never open a window on the maintainer's screen; he runs `python3 run.py`
  himself. Offscreen grab, from `../ui-mocks`:
  `QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software QSG_RENDER_LOOP=basic python3 -u
  run.py --grab <dir> [--theme <name>] --only "<Spec name>"`.
  Spec names and states are in `dialogs.py`; an empty `--only` renders everything. Render a
  dark theme and a light one, and both Fluent themes when a surface tone is involved. A new
  page state (a new Preferences tab) needs its line in `dialogs.py`.
- The gallery cannot show motion, the GPU path, or Windows/Linux chrome, and several windows
  have no entry (Session Explorer, Compare With). Say so instead of implying a render.
- **Per edit**: `python3 scripts/code-verify.py --check --no-report <files>` (`--fix` on your
  own files reorders properties, so re-read before the next scripted edit);
  `qmllint <files> 2>&1 | grep -i "token\|expected\|syntax"` as a parse check;
  `python3 scripts/syntax-check.py <cpp files>` for C++.
- **A screenshot that still shows the old thing**: compare its timestamp with the edit before
  hunting for a bug. Icons need a resource rebuild as well.
- **Undoing a rejected port**: `git restore` and friends are off limits. Reverse each edit by
  hand and confirm `git diff -- <file>` is empty.
- **Frozen surfaces**: wording, default button and button order of consent and trust prompts;
  what the Deploy dialog generates, validates and warns about; anything behavioural in
  licensing. Restyle only, and name licensing failure modes in chat first.
- A user-facing rename ("Setup") touches QML, `WelcomeText.cpp`, command tooltips and
  `doc/help`; agree the name first, then change every surface in one pass.

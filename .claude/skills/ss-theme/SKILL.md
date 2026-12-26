---
name: ss-theme
description: >-
  Author, retune or review a Serial Studio theme (app/rcc/themes/*.json and its code-editor
  scheme). Use when asked to "make a theme", "new theme from these colours", "theme based on
  <brand/site/image>", "fix this theme", "why does this theme look off", or before touching any
  theme JSON. A theme is a lightness ladder with equality classes, not a list of colours: this
  skill starts from a structural donor, changes hue and chroma only, and scores the result against
  the bundled themes with theme-patterns.py. It does NOT build or launch the app.
argument-hint: "[theme-name] [source palette or donor]"
---

# Serial Studio — themes

**A palette is the smallest part of a theme.** The 114 colour keys are about 42 distinct values
arranged in a lightness order that the QML depends on: which surface is raised, which is recessed,
which border still shows on the lightest surface, which text tier is brightest. Fill the keys from
a brand palette by name ("their dark background goes in `window`") and every hex is on-brand while
the relationships are wrong. That is the failure this skill exists to stop; the first Deep Blue
draft made it (see "What the first Deep Blue draft got wrong").

So the method is fixed: **take the ladder from a donor theme, take hue and chroma from the
source.** Never choose a lightness.

## Procedure

1. **Read the source for four things only**: whether it is light or dark as a visitor sees it
   (open the page; a `--dark-*` variable block does not make a site dark), the hue of its
   neutrals, its accent, and its status or series colours. Ignore its lightness values and its
   surface chroma; a web page is a canvas, the app is an instrument (rule 1 below). Note which
   icon style it uses and name the matching pack in `parameters`.
2. **Pick the donor** of the same polarity: Starliner for a dark theme, Millennium Light for a
   light one (both were tuned by the maintainer by screenshot). Print its ladder:
   `python3 .claude/skills/ss-theme/theme-patterns.py ladder starliner`. Each line is one
   equality class: the keys on it share one value and must keep sharing one.
3. **Say the plan in chat before writing**: donor, neutral hue, surface chroma, and the signal
   map (donor signal colour to source colour, one line each, with both L* values).
4. **Recolour**: `theme-patterns.py recolor <donor> --hue H --chroma C [--ink-chroma C2]
   --map '#OLD=#NEW' ... --out <scratchpad>/draft.json`. Neutrals (chroma under 16) move to hue H
   at their own lightness. `--chroma` goes to the window's side of L* 60, `--ink-chroma` to the
   other side: lettering, and in a light theme the dark toolbar strip and pane captions too
   (the withdrawn Deep Blue: 15 and 6; the first Sky Blue: 4 and 22). Every signal colour needs a `--map` entry; the
   script names the ones still missing. Pick each replacement within about 5 L* of the colour it
   replaces. `widget_colors` and `device_colors` are written by hand (rules 6 and 7).
5. **Write the theme** from the draft: new title, the 21 translations, `code-editor-theme`, icon
   packs, and the materials (rule 8). Recolour the donor's `code-editor/<donor>.xml` the same way.
6. **Score it**: `theme-patterns.py check <name>` must report 0 broken relationships, and no step
   marked OUT that you cannot explain. Then `pytest scripts/tests/test_material_theme.py`
   (contrast 4.5:1 on 22 lettering pairs, complete colour table).
7. **Register it** (a theme missing one of these loads in no selector or fails the test):
   `app/rcc/rcc.qrc` (both files), `builtInThemeFiles()` in `core/Ui/Misc/ThemeCatalog.cpp`
   (append: stored selections are positional), `BUNDLED_THEMES` and `TITLES` in
   `scripts/tests/test_material_theme.py`, the `--theme` row in
   `doc/help/Command-Line-Interface.md`, `app/rcc/ai/skills/appearance.md` and
   `app/rcc/ai/skill_triggers.json`. Then `scripts/sanitize-commit.py` for the search index.
8. **Hand off with the numbers**, not adjectives: the check's section 4 line for the new theme,
   and the one deliberate deviation if there is one. Nobody has seen it rendered until the
   maintainer builds: say so.

## The relationships (dark themes; measured over Fluent Dark, Millennium Dark, Starliner)

1. **Chrome is quiet, signal is loud.** Surface chroma is 0 to 6, accent chroma 54 to 59: a ratio
   of 10 or more in every bundled theme. Data, alarms and selection must be the most saturated
   things on screen. A tinted theme may raise surface chroma, but past about 15 the accent and a
   same-hue series line start to sink into the panels.
2. **The surface ladder is compressed.** All surfaces sit between L* 4 and 28, and neighbours are
   about 4 L* apart: `console_base` < `dark` < `dashboard_background` < `base` =
   `pane_background` < `widget_base` < `alternate_base` < `window` = `widget_window` <
   `groupbox_background` < `button` < `window_toolbar_background` < `toolbar_top`. Brand palettes
   have steps of 9 to 15 L*, which reads as stripes.
3. **Raised and recessed have fixed signs.** `groupbox_background` is above `window`;
   `pane_caption_bg_bottom` is above `pane_caption_bg_top` (the caption lightens downward, into
   `window`); `base`, `pane_background` and `widget_base` are below `window`.
4. **Borders clear every surface.** Five tiers in a narrow band (L* 30 to 43): `console_border` <
   `groupbox_border` < `widget_border` = `window_border` < `toolbar_border` <
   `groupbox_hard_border`. All but `console_border` are lighter than `light`, and the toolbar
   ones are lighter than `window_caption_active_top`. `mid` is lighter than `light` (Qt's names
   are a light-theme inheritance). `notebox_border` is a neutral border, never the accent.
5. **Lettering has six tiers, and body text is not the top one.** `#FFFFFF` (`bright_text`,
   `highlighted_text`, `taskbar_indicator_active`) > caption and tooltip text (L* 97) > `text`
   (93) > `toolbar_text` (87) > `window_caption_inactive_text` (73) > `placeholder_text` (67).
   Coloured lettering sits below the neutral tier beside it: `toolbar_text` > `console_text` >
   `link` > `plot_cursor_b`. Pastel tints at L* 85 flatten all of this.
6. **Series colours** (`widget_colors`, 20): L* about 53 to 85, mean chroma about 50, at least 33
   L* from `widget_base`. The first is the light sibling of the accent; the second is far across
   the wheel; the first eight leave no hue gap wider than about 100 degrees.
7. **Device captions** (`device_colors`, 10): one lightness for every top (spread under 1 L*),
   about 1 L* above `widget_window`; bottom about 4.5 L* lower; chroma close to the surface
   chroma. Only the hue changes between devices.
8. **Materials restate the colour table.** `strip` is `toolbar_top`/`toolbar_bottom`; `header` is
   `window_toolbar_background`; `frame.top` is `polar_background` and `styles.instrument.face`;
   `panel` is its own value about 2 L* above `widget_window`; the `well` is the darkest thing in
   the theme (L* 1 to 5), darker than `console_base`. `styles.tab.indicator` equals
   `switch_highlight`, `taskbar_highlight`, `snap_indicator_border` and `alarm_info`.
9. **The widget window** (maintainer's rule, dark themes): both caption bottoms and the inactive
   top equal `window_toolbar_background`; the active top is lighter; the toolbar differs from the
   panel; the plot area is recessed against the panel.

Light themes share rules 1 and 6 to 8 in mirror image, with two differences in Millennium Light,
the light donor: the toolbar strip and the pane captions are dark (L* 22 to 40) with light
lettering, and the display well stays near black. Series colours sit at L* 33 to 61 there.

## Reading the check

- Sections 1 and 2 are learned from the peers, so they are leads, not law: a bundled theme checked
  against the others also reports breaks, because three peers agree on things by accident. A new
  theme built from a donor should report 0; each break in a hand-tuned one needs a reason.
- Section 3 marked OUT means a step far outside what any peer uses. Usually the source palette's
  step leaked in.
- Section 4 is the quadrant check: every surface and border belongs in low lightness and low
  chroma, lettering in high lightness and low chroma, accents and status in high chroma. A
  surface in the high-chroma quadrant is rule 1 broken.

## What the first Deep Blue draft got wrong

Filled key by key from the website's CSS variables, it passed the contrast test and the widget
window rule, and broke 6 equalities and about 80 orderings: surface chroma 24 against accent
chroma 42 (ratio 1.8, same hue); ladder steps of 9 to 15 L*; `groupbox_background` sunk and the
pane caption gradient inverted; borders darker than `light`; body text at the caption tier;
pastel signal colours lighter than the toolbar text; `notebox_border` in the accent colour; the
display well as light as the plot area; device captions at uneven lightness. Rebuilt on
Starliner's ladder (hue 267, chroma 15, website signals), it breaks none, and keeps one stated
deviation: surface chroma 14.8, ratio 2.8, because a theme named for the website has to read as
blue. It also missed two facts about the source: the website is light (its midnight blue is the
hero and the navigation, not the page), and it uses the Office icons. Sky Blue, on Millennium
Light's ladder, was the theme that matched the site. On 2026-12-25 Deep Blue was withdrawn and Sky
Blue became California Light, tuned by the maintainer by screenshot toward macOS: true greys,
every surface within 4 L* of the window, near-white strips, navy lettering and the site's accent.
Its toolbar is lighter than its window, which no other bundled theme does, so its check reports
orderings that are deliberate. California Dark is its counterpart on Starliner's ladder at chroma 0.

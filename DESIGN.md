---
name: Alexandrite
description: A Notepad++ style for Linux that takes its colours from your editor theme
colors:
  # Worked out from the editor background. These are the results for the Ebony theme (#202020).
  editor-background: "#202020"
  row-background: "#303030"
  tab-passive: "#383838"
  tab-hover: "#464646"
  line-active: "#666666"
  line-passive: "#252525"
  tab-text: "#999999"
  unsaved-orange: "#E57124"
  close-mark: "#808080"
  # Fixed
  close-hover: "#B24747"
  close-hover-line: "#5B2424"
  close-hover-mark: "#D0D0D0"
  # From Notepad++'s dark mode, as set up with Ebony
  window: "#303030"
  field: "#252525"
  window-text: "#BBBBBB"
  # Fallbacks, when the toolbar icons do not tell their colours (dark)
  icon-main: "#DEDEDE"
  icon-accent: "#4CC2FF"
typography:
  title:
    fontSize: "12pt"
    fontWeight: 600
  body:
    fontSize: "12pt"
    fontWeight: 400
  label:
    fontSize: "10pt"
    fontWeight: 400
rounded:
  none: "0px"
spacing:
  row: "2px"
  tab-padding: "6px"
  gap: "12px"
  indent: "22px"
  column: "24px"
components:
  tab-active:
    backgroundColor: "{colors.editor-background}"
    textColor: "{colors.tab-text}"
    typography: "{typography.label}"
    rounded: "{rounded.none}"
    height: "26px"
    width: "170px"
  tab-passive:
    backgroundColor: "{colors.tab-passive}"
    textColor: "{colors.tab-text}"
    typography: "{typography.label}"
    rounded: "{rounded.none}"
    height: "26px"
    width: "170px"
  tab-hover:
    backgroundColor: "{colors.tab-hover}"
  tab-unsaved:
    textColor: "{colors.unsaved-orange}"
  tab-close-hover:
    backgroundColor: "{colors.close-hover}"
    textColor: "{colors.close-hover-mark}"
    size: "14px"
  field:
    backgroundColor: "{colors.field}"
    textColor: "{colors.window-text}"
---

# Design System: Alexandrite

## 1. Overview

**Creative North Star: "The Stone in the Light"**

Alexandrite, the stone, has no single colour: it takes one from the light around it. The interface does the same. Tab shades, lines and text are worked out from the background of the editor theme, so the frame always belongs to the text inside it. It is quiet, exact and warm: flat surfaces, single-pixel lines, plain wording.

This is a native Qt 6 Widgets application, not a web page. The style is a proxy over Qt's Fusion, written in C++ (`alexandrite.cpp`, `picker.cpp`, `toolbar.cpp`, `window.cpp`, `themes.cpp`). Read web advice for its intent and express it in `QPainter`, `QStyle`, layouts and palettes. There is no CSS, no browser live mode and no responsive breakpoints. Colours are computed and compared in sRGB; don't convert them to OKLCH.

It rejects the web-app look of VS Code, the padding and missing options of GNOME, and the cramped checkbox grids of old Windows dialogs.

**Key Characteristics:**
- Colour comes from the editor theme, light or dark.
- Flat tabs with square corners; the active one opens into the text.
- Dense but readable, with text sizes the user sets.
- Changes show at once and can be undone.
- Sizes in this file are logical pixels; lines are drawn on whole device pixels.

## 2. Colors

Neutral steps from one source, with one warm signal colour. The hex values in the frontmatter are what the Ebony theme gives. **The formula is the token, not the hex value.**

### Primary
- **Unsaved Orange** (#E57124): the name of an unsaved file and its small square. Shifted towards white or black until it is readable on the current theme. The user can choose another colour for the square; it is then shown exactly as chosen, and the name stays orange.

### Secondary
- **Close Red** (#B24747, line #5B2424, X #D0D0D0): only behind the X under the mouse.
- **Icon Accent** (#4CC2FF dark, #0078D4 light): the second colour of toolbar icons. Read from Notepad++'s own icons when possible.

### Neutral
Each step is added to every RGB channel of the editor background, or subtracted on a light theme.

- **Editor Background** (step 0): the active tab.
- **Row Background** (0x10): the empty part of the tab row.
- **Passive Tab** (0x18): every other tab.
- **Hovered Tab** (0x26): the tab under the mouse.
- **Active Line** (0x46): the outline of the active tab and the line between the row and the text.
- **Passive Line** (0x05 dark, 0x30 light): the outline of other tabs.
- **Tab Text** (starts at #999999 dark, #404040 light): at least 4.1:1 on dark themes and 5.5:1 on light ones.
- **Close Mark** (starts at #808080): at least 2.9:1 dark, 3.5:1 light.
- **Window** (#303030), **Field** (#252525), **Window Text** (#BBBBBB): dialogs. These come from Notepad++'s dark mode palette; take them from `QPalette`.

### Named Rules
**The Borrowed Light Rule.** Never hard-code a colour next to the text. Derive it from the editor background with a step, or take it from the palette, then check its contrast.

**The Night Rule.** While a dark theme is in use nothing turns suddenly light: no white first frame of a window, no unfiltered light preview.

## 3. Typography

**Interface font:** the system font, or the one in Preferences > General > Dialog Font.
**Editor font:** the user's own. Alexandrite never changes it outside a preview.

**Character:** one family, few sizes. Weight marks headings, not size.

### Hierarchy
The point sizes are the maintainer's settings, not constants.
- **Title** (DemiBold, Dialog Font size, 12 pt): group headings in windows.
- **Body** (Regular, Dialog Font size, 12 pt): labels, fields, buttons.
- **Menu** (Regular, 11 pt; setting from 6 to 24): menu bar and menus.
- **Label** (Regular, 85% of Dialog Font, 10 pt; setting from 50 to 150%): tab names. Rounded to half a point.

### Named Rules
**The Follow the Setting Rule.** Every window sets its font through `dialogFont()`. Qt's 9 pt default is too small to read in dialogs, so text left at that size is a bug. Tooltips and windows opened from a window count too: Qt does not pass the font on.

## 4. Elevation

No shadows. Depth in the main window is tone alone: the active tab has the colour of the text area and opens into it, the others sit a step away. The toolbar and menu bar are flat, without Fusion's rules, because a line there touches the tabs and hides their outline. Dialogs keep Fusion's faint bevels on buttons and sliders.

### Named Rules
**The Open Tab Rule.** Nothing is drawn between the active tab and its text.

## 5. Components

### Navigation: document tabs
The signature component, after CudaText's.
- **Shape:** 170 x 26 px (width from 80 to 400), square corners, 1 px outline, 6 px padding. All tabs have the same width; long names are cut.
- **States:** active, passive, hover, unsaved. Hover changes only the background.
- **Close X:** 14 px square. The X keeps its size and place in every state; only the red square behind it appears.
- **Unsaved square:** 5 px at the top center by default; also left of the name, bottom center, or 7 px in place of the X. Space for it is kept on saved tabs, so names do not jump.
- **User colour:** a 4 px strip along the top, never a tint of the whole tab. In vertical tabs it is on the left.
- **Vertical:** a column with level names, open to the text on its right.
- **＋ ▼ ✕:** at the right end of the row, 24 px wide each. The ＋ has the weight of the X, and all three share one center line. The menu bar is an option.

### Toolbar icons
- 24 px by default (12 to 64), painted when needed, so they are sharp at any size.
- Two colours, main and accent, as in Notepad++'s own set. Lines are 1/18 of the icon size, with round ends.
- Outlined or filled, following Preferences. Disabled is 35% opacity. No colour change on hover.
- A command without an icon gets its initials in a rounded frame.
- **The gem** at the right end is a cut stone in the same two colours. It opens the settings window.
- These match Notepad++'s set today. If the look changes, change the whole set, so that old and new icons never mix.

### Buttons
Qt Fusion as it is, slightly raised and slightly rounded. Keep this: improve arrangement and wording, not the shape of the controls.
- In the settings window, Restore Defaults and Undo Changes are at the left and Close at the right.

### Inputs / Fields
- Fusion, darker than the window. Focus is Fusion's blue outline.
- **Checkboxes and round buttons** (in Notepad++'s dialogs a setting, on by default; in Alexandrite's own windows always; never in menus) get an outline in the text colour at 45% (20% disabled), because Fusion's empty box disappears on a dark window.
- **Placeholder text** is the text colour at 70%.
- **Numbers** are a 220 px slider and a number box together.
- A control that does nothing at the moment is disabled, with the reason next to it.

### Settings window
- Two pages. Groups have a DemiBold heading; what belongs to it is indented 22 px. 12 px between parts, 24 px above a heading on the second page, 2 px between rows of checkboxes, 24 px between columns. No group boxes, and no heading for a single row: put it with others.
- Opens below the toolbar and tabs, so that the changes are visible. Everything applies live.
- Both pages scroll when the screen is too small; the footer always stays in view.
- A search without a result says why, inside the field, so that nothing moves.
- When a setting is hard to picture, a painted sample is next to it (two sample tabs).

### Live preview lists
- Pointing at a theme or font shows it. Leaving the list or pressing Esc brings back the selected one. A click keeps the new one.
- Filters (dark or light, monospaced only) come before the list, so unwanted previews never show.

### Tab colour dialog
- A copy of CudaText's palettes: flat cells with a #B6FEFF line. The cells are data; the theme does not change them.

## 6. Do's and Don'ts

### Do:
- **Do** derive colours from the editor background, and look at every change in a dark theme and a light one.
- **Do** paint on device pixels and check at a scale of 1.25.
- **Do** keep names, X marks and buttons in place when a state changes.
- **Do** apply changes live, with a way back.
- **Do** write labels as plain statements: "Keep my font size when the theme changes". Interface text uses American spelling ("Color").
- **Do** say in a tooltip or a note what a setting depends on.

### Don't:
- **Don't** look like VS Code or an Electron app: no activity bars, no panel for everything, no notifications.
- **Don't** look like GNOME / libadwaita: no big padding, no hidden menus, no oversized header bars, no removing of options to look clean.
- **Don't** build old Windows dialogs: no cramped grids of checkboxes and group boxes, no tiny fixed-size text.
- **Don't** add shadows, gradients or decorative animation to the main window.
- **Don't** use orange for anything except unsaved files.
- **Don't** restyle Fusion's buttons and fields without asking the maintainer.
- **Don't** put design changes in the Notepad++ fork. That holds only fixes that could go upstream.

<h1>
<picture>
  <source media="(prefers-reduced-motion: reduce) and (prefers-color-scheme: dark)" srcset="docs/header-candle.png">
  <source media="(prefers-reduced-motion: reduce)" srcset="docs/header-day.png">
  <source media="(prefers-color-scheme: dark)" srcset="docs/header-candle.webp">
  <img src="docs/header-day.webp" width="600" alt="Alexandrite: a Notepad++ style for Linux that follows your theme">
</picture>
</h1>

Alexandrite is a gemstone that is blue-green in daylight and purple-red by candlelight. This one is a Qt style for the
[Notepad++ port to Linux](https://github.com/Alexander-r/notepad-plus-plus). Its tabs change colour with your editor
theme, and it lets you try themes and fonts just by pointing at them. It is a plugin, so Notepad++ itself is not modified.

**[Install](#install)** · [Settings](#settings) · [Disclaimer](#disclaimer) · [How it works](#how-it-works) · [Releases](https://github.com/onehalf/alexandrite/releases)

## Tabs that belong to the text

**Before**

![Stock tabs of the Qt port: grey tabs of uneven width, a pencil icon on the modified file, one tab tinted red all over](docs/before.png)

**After**

![Alexandrite tabs: even widths in shades of the editor background, the active tab open to the text, the modified file in orange, a red strip on one tab](docs/after.png)

- The active tab opens into the text, with no line between them.
- Unsaved files have an orange name and a small orange square. You can [choose another colour and place for the square](#settings).
- A coloured tab gets a strip along the top instead of a tint all over.
- ＋ ▼ ✕ (new file, list of open files, close) are at the right end of the tabs instead of in the menu bar, unless you [choose the menu bar](#settings). With two views each has its own.
- Every shade is worked out from the theme's background, and the text on it is adjusted to stay readable, on light
  themes too.

## Tabs down the side

![Vertical tabs: a column of level names to the left of the text, the active one open to it](docs/vertical-tabs.png)

Turn on **Settings > Preferences > Tab Bar > Vertical** and the tabs become a column on the left. The names stay level,
where Notepad++ on Windows turns them on their side. Everything else works as it does along the top.

## Point at a theme to try it

![Moving the mouse down the theme list recolours the editor and the tabs at once; moving it off the list brings the old theme back](docs/theme-preview.gif)

Open the theme list in **Settings > Style Configurator** and move over it. Move off the list, or press Esc, and your own
theme is back. Click to keep the new one.

- **All, dark or light:** show only dark themes, so that browsing at night has no white flashes.
- **Keep font size:** a new theme no longer resets the size you chose.

## Fonts, the same way

![Moving over the font list shows each font in the editor at once](docs/font-preview.gif)

**Monospaced only** hides the fonts you would never code in. Untick it to see them all.

## Right-click a tab without leaving your file

![Right-clicking an inactive tab and giving it a colour, while the file being edited stays in view](docs/right-click.gif)

The menu works on the tab you clicked, and the file you are reading stays where it is.

## Any colour for a tab

<p>
<img src="docs/palette-hexagon.png" width="32%" alt="The colour dialog with a hexagon of 142 colours">
<img src="docs/palette-dragon.png" width="32%" alt="The same dialog with the 216 web colours in the shape called dragon">
<img src="docs/palette-candles.png" width="32%" alt="The same dialog with the 216 web colours in four rows called candles">
</p>

"Set Tab Color..." in that menu opens a copy of CudaText's colour dialog in place of Notepad++'s five fixed colours. Press
**>>** for all nine palettes. The largest has over 1,400 named colours; type part of a name to see only those that match.

The colours are kept in the session. Started without Alexandrite, Notepad++ shows them as black.

## Only the buttons you use

![A shorter toolbar: half of the usual buttons are gone, Trim Trailing Space and Always on Top were added as TT and AO, and a small gem sits at the right end](docs/toolbar.png)

Hide the toolbar buttons you never click, and add one for any menu command, macro or Run entry. **TT** here is Trim
Trailing Space and **AO** is Always on Top. The gem at the right end opens the [settings](#settings).

## Smaller things

- Toolbar icons at 24 pixels, between Notepad++'s own 16 and 32. Any size from 12 to 64 works.
- Separate text sizes for tabs and menus.
- Sharp one-pixel lines at fractional scales such as 125%.

## Install

You need Linux, git, CMake and Qt 6. Install the packages for your distribution:

| Distribution | Command |
|---|---|
| Arch, Manjaro | `sudo pacman -S --needed git cmake gcc make qt6-base qt6-5compat` |
| Fedora | `sudo dnf install git cmake gcc-c++ qt6-qtbase-devel qt6-qt5compat-devel` |
| Ubuntu 24.04 or later | `sudo apt install git cmake g++ qt6-base-dev qt6-5compat-dev` |

Then:

```sh
git clone https://github.com/onehalf/alexandrite.git
cd alexandrite
./install.sh
```

That builds the Qt port of Notepad++ together with Alexandrite, which takes a few minutes. It uses
[a fork of the port](https://github.com/onehalf/notepad-plus-plus/tree/local-fixes) with bug fixes that the port itself
does not have yet, among them the one that vertical tabs need. It goes into `~/.local`, so
it needs no root and leaves an installed Notepad++ alone. Start **Notepad++ (Alexandrite)** from your applications menu,
or run `~/.local/bin/npp-alexandrite`.

**Already have the Qt port?** Put the style on it, without building Notepad++ again:

```sh
./install.sh --style-only
```

This has everything except the tools beside the theme list. Those fit only the exact Notepad++ they were compiled with.
Vertical tabs need [a fix](https://github.com/Alexander-r/notepad-plus-plus/issues/18) that your Notepad++ may not have.

**Update:** `git pull && ./install.sh`. **Remove:** `./install.sh --uninstall`, which leaves your Notepad++ settings in place.

> [!NOTE]
> Both ways use the normal settings folder of the Qt port, `~/.config/notepad++`. To keep them apart, make a folder and
> start with `npp-alexandrite -settingsDir=/path/to/folder`.

## Settings

Click the small gem at the right end of the toolbar, press **Ctrl+Alt+A**, or open **Settings > Alexandrite**. Every
change shows at once. **Undo Changes** goes back to how things were when you opened the window.

![The settings window: every toolbar button with a checkbox, in groups, and a search field that adds more](docs/settings.png)

- **Toolbar buttons:** untick the ones you never use, or right-click one on the toolbar and hide it there.
- **New buttons:** type part of any menu command, macro or Run entry, and press Enter. Its initials become the icon.
- **Sizes:** toolbar icons, tab width, tab text and menu text. The icon size applies when Notepad++ is set to large icons.
- **Scrolling:** lines per step of the mouse wheel. At 125%, multiples of 4 are the fastest.
- **Unsaved files:** any colour for their square, and its place: top center, left of the name, bottom center or in place of the X. On the second page.
- **＋ ▼ ✕ buttons:** right of the tabs, or in the menu bar. Vertical or hidden tabs always leave them in the menu bar.
- **Dialogs:** an outline makes empty checkboxes and round buttons easier to see on a dark window. It can be turned off.
- **The gem** can be hidden too. The shortcut and the menu entry stay.

<details>
<summary>The second page: tabs, menus, dialogs and previews</summary>

![Second page of the settings window: tab width and text size, menu text size, the colour and place of the square of unsaved files with two sample tabs, the place of the ＋ ▼ ✕ buttons, and checkboxes for the dialogs and the previews](docs/settings-sizes.png)
</details>

It is all kept in `alexandrite.ini`, in the settings folder of Notepad++.

To match the pictures, open **Settings > Preferences**:

- **Toolbar:** choose "Fluent UI: large".
- **Tab Bar:** turn on "Show buttons on inactive tabs" and turn off "Enable pin tab feature".

## Disclaimer

> [!WARNING]
> **This is version 0.3.0 of a hobby project.** It has been used on very few computers. It reaches into the internals of
> an editor that is itself a young port, so it can crash that editor. Keep backups of anything you care about. It comes
> with no warranty of any kind; see sections 15 to 17 of the [licence](LICENSE).

- Unofficial. It is not made, endorsed or supported by the [Notepad++](https://notepad-plus-plus.org) project, by the
  author of the Qt port, or by CudaText. Their names belong to their owners.
- Please report problems with Alexandrite [here](https://github.com/onehalf/alexandrite/issues), not to them. If it
  also happens with `ALEXANDRITE_OFF=1 npp-alexandrite`, which leaves the style out, it comes from the Qt port or from
  the fixes in the fork. Report that here too, unless you see it in the unmodified
  [Qt port](https://github.com/Alexander-r/notepad-plus-plus/issues).
- It does nothing for the Windows version of Notepad++.
- Tested on X11. Wayland has not been tested yet.
- Written with the help of an AI, Claude Code.

## How it works

Qt loads a style from a plugin when `QT_STYLE_OVERRIDE` names it. The launcher sets that, and the rest happens inside:

| File | What it does |
|---|---|
| [`alexandrite.cpp`](alexandrite.cpp) | The style, based on Qt's Fusion. Paints the tabs, and adds the font tools and the tab menu. It asks Notepad++ for colours through the functions that it exports for its plugins. |
| [`picker.cpp`](picker.cpp) | The colour dialog and its menu entries. The palettes are in [`palettes.cpp`](palettes.cpp). |
| [`toolbar.cpp`](toolbar.cpp) | Hides and adds toolbar buttons, and paints the gem. |
| [`window.cpp`](window.cpp) | The settings window. |
| [`themes.cpp`](themes.cpp) | The tools beside the theme list. Compiled against Notepad++'s own headers. It compares build IDs first and stays off in any other build. |
| [`install.sh`](install.sh) | Builds and installs. The version of the Qt port is pinned to [`b8053e8`](https://github.com/onehalf/notepad-plus-plus/commit/b8053e8), the one this release was tested with. |

If an update of Notepad++ renames something that Alexandrite looks for, that feature stops and Notepad++ goes back to
its own look there.

<details>
<summary>Build and test by hand</summary>

With the source of the Qt port in `npp` and its build in `npp/build`:

```sh
cmake -S . -B build -DNPP_SOURCE_DIR=$PWD/npp -DNPP_BUILD_DIR=$PWD/npp/build
cmake --build build
export NPP_SOURCE_DIR=$PWD/npp NPP_BUILD_DIR=$PWD/npp/build
./test-tabs && ./test-themes && ./test-settings
```

The tests run inside the real Notepad++, with throwaway settings and no window. They need the Qt Test module.
</details>

## Credits

- [Notepad++](https://github.com/notepad-plus-plus/notepad-plus-plus) by Don Ho and contributors.
- [The Qt port](https://github.com/Alexander-r/notepad-plus-plus) by Alexander-r, without which there would be nothing to style.
- [CudaText](https://github.com/Alexey-T/CudaText) by Alexey Torgashin. The shape of the tabs follows its
  [ATTabs](https://github.com/Alexey-T/ATFlatControls). The colour dialog follows its `cuda_palette` by Andrey
  Kvichansky; `palettes.cpp` holds that data and is under CudaText's licence, the
  [MPL 2.0](https://www.mozilla.org/MPL/2.0/).
- The lettering in the header is [Familjen Grotesk](https://fonts.google.com/specimen/Familjen+Grotesk). The code in the pictures is in
  [JetBrains Mono](https://www.jetbrains.com/lp/mono/).

## Licence

[GPL-3.0-or-later](LICENSE), like Notepad++.

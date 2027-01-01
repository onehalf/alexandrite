# Product

## Register

product

## Users

The maintainer first. This is their main editor, open all day, with many untitled and unsaved tabs, often on a dark theme at night, on Linux (X11, XFCE) at 1.25 scale. When the maintainer's taste and a stranger's needs differ, the maintainer's taste wins, defaults included.

People who install Alexandrite from GitHub are welcome, but they do not set the direction.

## Product Purpose

Make Notepad++ on Linux an editor worth looking at all day. Two parts:

- **The Qt port of Notepad++**, an [unofficial port](https://github.com/Alexander-r/notepad-plus-plus) by another author. Only bug fixes that could go upstream belong in our [fork](https://github.com/onehalf/notepad-plus-plus) of it.
- **Alexandrite** (this repository), a Qt style plugin in C++ where all design work happens: tabs, toolbar, menus, theme and font previews, the tab colour dialog, its settings window.

Alexandrite is its own design, not a restoration of the Windows look. Every surface is open to work: its own windows, the main window, Notepad++'s old dialogs, and the README with its pictures.

Success: the maintainer keeps choosing it over other editors, and stops noticing the interface while writing.

## Brand Personality

Quiet, exact, warm.

Calm surfaces, precise details, plain and friendly wording. The gemstone that changes colour with the light is the one signature, and it is used sparingly.

## Anti-references

- **VS Code and Electron apps:** web-app look, activity bars, a panel for everything, notifications.
- **GNOME / libadwaita:** big padding, few options, hidden menus, oversized header bars.
- **Old Windows dialogs:** cramped grids of checkboxes and group boxes, tiny fixed-size text.

## Design Principles

1. **The text is the loudest thing.** The interface takes its colours from the editor theme and stays behind the document.
2. **Nothing is sacred, but changes must earn it.** Any part of Notepad++ may change, including layout and icons, if the result is better and not just different.
3. **Show it live.** Point to preview, move away to go back, and undo is always there.
4. **Exact to the pixel.** Lines are sharp at fractional scales, and nothing jumps when a state changes.
5. **Options without clutter.** Keep the choices GNOME would remove, without the checkbox grids of old Windows.

## Accessibility & Inclusion

- **Large readable text.** Dialogs at 9 pt are unreadable for the maintainer. Text sizes follow the user's settings; never hard-code a small size.
- **No bright flashes.** While a dark theme is in use nothing turns suddenly light, previews, dialogs and newly opened windows included.
- No formal WCAG target.

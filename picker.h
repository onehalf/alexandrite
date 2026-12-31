// SPDX-License-Identifier: GPL-3.0-or-later
// "Set Tab Color...": a copy of CudaText's colour dialog, in place of the five fixed colours of Notepad++.
#pragma once

#include <QColor>
#include <QString>

#include <optional>

class QAbstractItemView;
class QMenu;
class QModelIndex;
class QTabBar;
class QWidget;

// Notepad++ keeps a number with each document and saves it in the session: -1 for no colour or 0 to 4 for one of its own.
// Any other colour is kept there as this bit and its RGB value.
constexpr int customColour = 0x1000000;

// The dialog for any other colour. Empty if cancelled, and an invalid colour if the button that means none was clicked.
std::optional<QColor> pickColour(QWidget* parent, const QColor& old, const QString& noColourText);

// The colour of a tab as its strip shows it. Invalid if it has none.
QColor tabColour(const QTabBar* bar, int index);

// The bar of a view (0 main, 1 sub), if it is on screen
QTabBar* barOfView(const QWidget* window, int view);

// Puts "Set Tab Color..." in a menu that is about to be shown, if it has the colours of Notepad++
void addTabColour(QMenu* menu);

// The background of a row in the Document List whose file has a custom colour: Notepad++ would paint it black.
// Invalid for all other rows.
QColor documentListColour(const QWidget* view, const QModelIndex& index);

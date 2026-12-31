// SPDX-License-Identifier: GPL-3.0-or-later
// What the parts of Alexandrite share: the way to Notepad++, the settings, and what the settings window calls.
#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFont>
#include <QLineEdit>
#include <QPainter>
#include <QPalette>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QVariant>
#include <QWidget>

#include <dlfcn.h>

// Notepad++ exports its functions for its plugins. If an update renames one, only what it gives is lost.
template <typename Function>
Function* exported(const char* name)
{
	return reinterpret_cast<Function*>(dlsym(RTLD_DEFAULT, name));
}

inline QWidget* nppWindow()
{
	static const auto mainWindow = exported<QWidget*()>("_Z13nppMainWindowv");
	return mainWindow ? mainWindow() : nullptr;
}

inline long askNpp(unsigned int message, unsigned long wParam, long lParam, long fallback)
{
	static const auto send = exported<long(QWidget*, unsigned int, unsigned long, long)>("_Z11SendMessageP7QWidgetjml");
	QWidget* window = send ? nppWindow() : nullptr;
	return window ? send(window, message, wParam, lParam) : fallback;
}

// A file in the settings folder of Notepad++: -settingsDir, or else the default one.
// "Settings on cloud" and doLocalConf.xml are not looked at.
inline QString settingsFile(const QString& name)
{
	const QString flag = QStringLiteral("-settingsDir=");
	for (const QString& arg : QCoreApplication::arguments())
	{
		if (arg.startsWith(flag))
			return QDir(arg.mid(flag.size())).filePath(name);
	}
	return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath(QStringLiteral("notepad++/") + name);
}

// alexandrite.ini, because Notepad++ rewrites its own config.ini
inline QVariant option(const char* key, const QVariant& fallback = {})
{
	return QSettings(settingsFile(QStringLiteral("alexandrite.ini")), QSettings::IniFormat).value(QLatin1String(key), fallback);
}

// An invalid value removes the key, so that its default counts again
inline void setOption(const char* key, const QVariant& value)
{
	QSettings settings(settingsFile(QStringLiteral("alexandrite.ini")), QSettings::IniFormat);
	if (value.isValid())
		settings.setValue(QLatin1String(key), value);
	else
		settings.remove(QLatin1String(key));
}

// Qt's own hint in an empty field is hard to read on a dark background. Again after a change of theme.
inline void showHintClearly(QLineEdit* field)
{
	field->setPalette(QPalette());
	QPalette palette;
	QColor hint = field->palette().color(QPalette::Text);
	hint.setAlphaF(0.7f);
	palette.setColor(QPalette::PlaceholderText, hint);
	field->setPalette(palette);
}

// The sizes, from alexandrite.ini or else from an environment variable of the launcher
struct Sizes
{
	int toolbarIcons, tabFontPercent, tabWidth, menuFont, wheelLines;

	static constexpr int minIcons = 12, maxIcons = 64;
	static constexpr int minTabFont = 50, maxTabFont = 150;
	static constexpr int minTabWidth = 80, maxTabWidth = 400;
	static constexpr int minMenuFont = 6, maxMenuFont = 24; // 0 leaves the font alone
	static constexpr int minWheel = 1, maxWheel = 20;       // 0 leaves it to Qt

	static Sizes read();
};

QFont dialogFont(QFont font);           // Preferences > General > Dialog Font
QFont tabFont(QFont font, int percent); // the same, scaled
bool hasLargeIcons();                   // Notepad++ is set to large toolbar icons, the ones that toolbarIcons replaces
void applySizes();                      // reads the sizes again and shows them at once
bool hasThemeTools();

// The square of an unsaved file; its name keeps the orange of the theme. Kept as #rrggbb; without it the orange that suits the theme.
constexpr char modifiedColourKey[] = "Tabs/modifiedColor";
QColor modifiedColour();

// Where that square is. Kept as a word; without it at the top, as in CudaText.
constexpr char modifiedPlaceKey[] = "Tabs/modifiedPlace";
enum class SquarePlace { topCentre, beforeName, bottomCentre, closeButton };
struct SquarePlaceName { SquarePlace place; const char* key; const char* text; };
constexpr SquarePlaceName squarePlaces[] = {
	{ SquarePlace::topCentre, "top-center", "Top center" },
	{ SquarePlace::beforeName, "before-name", "Left of the name" },
	{ SquarePlace::bottomCentre, "bottom-center", "Bottom center" },
	{ SquarePlace::closeButton, "close-button", "In place of the X" },
};
SquarePlace modifiedPlace();
void applyModified();                   // reads both settings again and shows them at once

// Where "+", "v" and "X" are: at the right end of the tabs, or in the menu bar as Notepad++ has them ("menu-bar")
constexpr char rowButtonsKey[] = "Tabs/buttonsPlace";
constexpr char inMenuBar[] = "menu-bar";
enum class RowButtonsState { free, verticalTabs, hiddenTabs, removed }; // only when free does the setting change anything
RowButtonsState rowButtonsState();
void applyRowButtons();                 // reads the setting again and shows it at once

// An outline around the checkboxes and round buttons of Notepad++'s own dialogs. Those of Alexandrite always have it.
constexpr char boxOutlineKey[] = "Dialogs/checkboxOutline";
void applyBoxOutline();                 // reads the setting again and shows it at once

// The tab of an unsaved file as the document tabs show it now, for the settings window. An invalid strip is a tab without a colour.
QSize sampleTabSize();
void paintSampleTab(QPainter* painter, const QRect& rect, const QString& name, const QColor& strip, bool isOver);

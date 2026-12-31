// SPDX-License-Identifier: GPL-3.0-or-later
// What the parts of Alexandrite share: the way to Notepad++, the settings, and what the settings window calls.
#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFont>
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

// The sizes, from alexandrite.ini or else from an environment variable of the launcher
struct Sizes
{
	int toolbarIcons, tabFontPercent, tabWidth, menuFont;

	static constexpr int minIcons = 12, maxIcons = 64;
	static constexpr int minTabFont = 50, maxTabFont = 150;
	static constexpr int minTabWidth = 80, maxTabWidth = 400;
	static constexpr int minMenuFont = 6, maxMenuFont = 24; // 0 leaves the font alone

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
void applyModifiedColour();             // reads the setting again and shows it at once

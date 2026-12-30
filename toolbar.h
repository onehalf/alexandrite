// SPDX-License-Identifier: GPL-3.0-or-later
// Hides buttons of the toolbar, and adds some for commands of the menus.
#pragma once

#include <QIcon>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QToolBar>

class QAction;
class QMenu;

class ToolbarTools final : public QObject
{
	Q_OBJECT
public:
	enum Group { File, Search, Edit, Macro, View, Panels, Plugins, Added };

	struct Button
	{
		QString key;
		QString name;
		QIcon icon;
		Group group;
		bool isShown;
		const QAction* action;
	};
	struct Command
	{
		QString key;
		QString name;
		QString menu; // "Edit > Blank Operations"
	};

	static void addTo(QToolBar* toolbar);
	static ToolbarTools* instance() { return _instance; }

	QList<Button> buttons() const;     // in the order of the toolbar, hidden ones too
	QList<Command> commands() const;   // of the menus, without those that have a button of Notepad++
	void setShown(const QStringList& keys, bool isShown); // an added button is removed by hiding it
	void addCommand(const QString& key);
	void refresh();                    // after a change in alexandrite.ini

	bool eventFilter(QObject* object, QEvent* event) override;

signals:
	void iconsChanged(); // Notepad++ has given its buttons other icons
	void changed(); // the buttons are others, also when that was not done in the settings window

private:
	explicit ToolbarTools(QToolBar* toolbar);
	void addMenuEntry();
	void showMenu(const QPoint& position, const QPoint& globalPosition);
	void openSettings();
	void tidySeparators();
	bool isOwn(const QAction* action) const { return _added.contains(action) || action == _addedSeparator || action == _space || action == _gem; }

	static inline ToolbarTools* _instance = nullptr;
	QToolBar* _toolbar;
	QTimer _later;
	QTimer _repaint;
	bool _isRefreshing = false;
	QList<QAction*> _added;
	QAction* _addedSeparator = nullptr;
	QAction* _space = nullptr;
	QAction* _gem = nullptr;
	QPointer<QAction> _menuEntry;
};

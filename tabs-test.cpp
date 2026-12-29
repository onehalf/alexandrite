// SPDX-License-Identifier: GPL-3.0-or-later
// Tests of the tab menu in alexandrite.cpp inside the real Notepad++: test-tabs preloads this. Runs once the window is
// up, then exits with the result.

#include "Buffer.h"
#include "Notepad_plus_msgs.h"
#include "Parameters.h"
#include "NppControls.h"
#include "menuCmdID.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDialog>
#include <QMenu>
#include <QSettings>
#include <QTabBar>
#include <QTest>
#include <QTimer>
#include <QToolButton>

#include <cstdio>
#include <functional>
#include <unistd.h>

namespace
{
	int failures = 0;
	#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL  line %d: %s\n", __LINE__, #condition); } } while (false)
	#define NEED(condition) do { if (!(condition)) { ++failures; std::printf("FAIL  line %d: %s (stopped)\n", __LINE__, #condition); return; } } while (false)

	LRESULT send(UINT message, WPARAM w = 0, LPARAM l = 0) { return ::SendMessage(nppMainWindow(), message, w, l); }
	QTabBar* bar(bool isSub = false) { return nppMainWindow()->findChild<QTabBar*>(isSub ? QStringLiteral("subTabBar") : QStringLiteral("mainTabBar")); }
	int tabOf(const QString& name, bool isSub = false)
	{
		for (int i = 0; i < bar(isSub)->count(); ++i)
			if (bar(isSub)->tabText(i) == name) return i;
		return -1;
	}
	QString current() { return QString::fromWCharArray(reinterpret_cast<Buffer*>(send(NPPM_GETCURRENTBUFFERID))->getFileName()); }
	void activate(const QString& name, bool isSub = false) { send(NPPM_ACTIVATEDOC, isSub, tabOf(name, isSub)); QTest::qWait(30); }
	int scroll() { return bar()->tabRect(0).left(); }

	QAction* find(QMenu* menu, int command)
	{
		for (QAction* action : menu->actions())
		{
			if (action->menu()) { if (QAction* found = find(action->menu(), command)) return found; }
			else if (action->data().toInt() == command) return action;
		}
		return nullptr;
	}

	// Opens the menu of a tab with real events and picks a command in it with the keyboard, or Esc for 0
	bool rightClick(const QString& name, int command, const std::function<void(QMenu*)>& look = {}, bool isSub = false)
	{
		QTabBar* tabs = bar(isSub);
		const int tab = tabOf(name, isSub);
		if (tab < 0) return false;
		for (const bool isLeft : { true, false }) // into view, as a user would
		{
			auto* arrow = tabs->findChild<QToolButton*>(isLeft ? QStringLiteral("ScrollLeftButton") : QStringLiteral("ScrollRightButton"));
			for (int i = 0; arrow && i < 20 && (isLeft ? tabs->tabRect(tab).left() < 0 : tabs->tabRect(tab).center().x() > tabs->width() - 60); ++i)
				arrow->click();
		}
		const int before = tabs->tabRect(0).left();
		bool hadMenu = false;
		QTimer::singleShot(100, nppMainWindow(), [&]()
		{
			auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
			if (!menu) return;
			hadMenu = true;
			if (tabs->tabRect(0).left() != before) std::printf("scroll of %s: %d, was %d, width %d, last tab ends at %d\n", qPrintable(name), tabs->tabRect(0).left(), before, tabs->width(), tabs->tabRect(tabs->count() - 1).right());
			CHECK(tabs->tabRect(0).left() == before);
			if (look) look(menu);
			QAction* action = command ? find(menu, command) : nullptr;
			if (!action) { QTest::keyClick(menu, Qt::Key_Escape); return; }
			auto* owner = qobject_cast<QMenu*>(action->parent());
			if (owner && owner != menu)
			{
				menu->setActiveAction(owner->menuAction());
				QTest::keyClick(menu, Qt::Key_Right);
				QTest::qWait(300);
				menu = owner;
			}
			menu->setActiveAction(action);
			QTest::keyClick(menu, Qt::Key_Return);
		});
		const QPoint pos = tabs->tabRect(tab).center();
		QTest::mousePress(tabs, Qt::RightButton, Qt::NoModifier, pos);
		QContextMenuEvent event(QContextMenuEvent::Mouse, pos, tabs->mapToGlobal(pos));
		QApplication::sendEvent(tabs, &event);
		QTest::mouseRelease(tabs, Qt::RightButton, Qt::NoModifier, pos);
		QTest::qWait(50);
		CHECK(nppMainWindow()->updatesEnabled());
		return hadMenu;
	}

	Buffer* bufferOf(const QString& name) { return static_cast<Buffer*>(bar()->tabData(tabOf(name)).value<void*>()); }

	void run()
	{
		NEED(bar() && bar(true) && bar()->count() == 14);
		nppMainWindow()->resize(1100, 600);
		QTest::qWait(100);
		const QString last = QStringLiteral("f14.txt");
		activate(last);
		NEED(current() == last && scroll() < 0);
		const int before = scroll();

		// Cancelled
		CHECK(rightClick(QStringLiteral("f12.txt"), 0, [&](QMenu*) { CHECK(current() == last); CHECK(scroll() == before); CHECK(nppMainWindow()->updatesEnabled()); }));
		CHECK(current() == last);
		CHECK(scroll() == before);

		// Commands work on the clicked tab, also in a submenu, and the menu tells its state
		CHECK(rightClick(QStringLiteral("f12.txt"), IDM_PINTAB) && current() == last);
		CHECK(bufferOf(QStringLiteral("f12.txt"))->isPinned() && !bufferOf(last)->isPinned());
		CHECK(rightClick(QStringLiteral("f12.txt"), IDM_PINTAB, [](QMenu* menu) { CHECK(find(menu, IDM_PINTAB)->text().startsWith(QStringLiteral("Unpin"))); }));
		CHECK(!bufferOf(QStringLiteral("f12.txt"))->isPinned() && current() == last);
		CHECK(rightClick(QStringLiteral("f13.txt"), IDM_VIEW_TAB_COLOUR_2) && current() == last);
		CHECK(bufferOf(QStringLiteral("f13.txt"))->getDocColorId() == 1 && bufferOf(last)->getDocColorId() == -1);
		CHECK(rightClick(QStringLiteral("f13.txt"), IDM_EDIT_TOGGLEREADONLY) && bufferOf(QStringLiteral("f13.txt"))->getUserReadOnly() && !bufferOf(last)->getUserReadOnly());
		CHECK(rightClick(QStringLiteral("f12.txt"), IDM_FILE_CLOSE) && current() == last);
		CHECK(tabOf(QStringLiteral("f12.txt")) == -1 && tabOf(last) != -1 && bar()->count() == 13);

		// The question about an unsaved document shows that document. Cancel keeps it.
		const QString unsaved = QStringLiteral("f11.txt");
		activate(unsaved);
		bufferOf(unsaved)->setDirty(true);
		activate(last);
		bool hadQuestion = false;
		QTimer::singleShot(600, nppMainWindow(), [&]()
		{
			auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
			if (!dialog) return;
			hadQuestion = true;
			CHECK(current() == unsaved && nppMainWindow()->updatesEnabled());
			dialog->reject();
		});
		CHECK(rightClick(unsaved, IDM_FILE_CLOSE));
		CHECK(hadQuestion && tabOf(unsaved) != -1 && current() == last);

		// The active tab
		CHECK(rightClick(last, IDM_FILE_CLOSE) && tabOf(last) == -1 && bar()->count() == 12);

		// Two views: the one that had the focus keeps it, and the other keeps its document
		activate(QStringLiteral("f2.txt"));
		send(WM_COMMAND, IDM_VIEW_GOTO_ANOTHER_VIEW);
		activate(QStringLiteral("f3.txt"));
		send(WM_COMMAND, IDM_VIEW_GOTO_ANOTHER_VIEW);
		QTest::qWait(100);
		NEED(bar(true)->count() == 2 && current() == QStringLiteral("f3.txt"));
		activate(QStringLiteral("f1.txt"));
		CHECK(rightClick(QStringLiteral("f2.txt"), 0, {}, true));
		CHECK(current() == QStringLiteral("f1.txt") && send(NPPM_GETCURRENTVIEW) == 0 && bar(true)->currentIndex() == tabOf(QStringLiteral("f3.txt"), true));
		CHECK(rightClick(QStringLiteral("f2.txt"), IDM_FILE_CLOSE, {}, true));
		CHECK(bar(true)->count() == 1 && current() == QStringLiteral("f1.txt"));
		CHECK(rightClick(QStringLiteral("f3.txt"), IDM_FILE_CLOSE, {}, true)); // the view goes away with its last tab
		CHECK(!bar(true)->isVisible() && current() == QStringLiteral("f1.txt"));

		// The setting, which works at once
		QSettings settings(qEnvironmentVariable("TABS_TEST_SETTINGS") + QStringLiteral("/alexandrite.ini"), QSettings::IniFormat);
		settings.setValue(QStringLiteral("Tabs/rightClickSelects"), true);
		settings.sync();
		CHECK(rightClick(QStringLiteral("f4.txt"), 0) && current() == QStringLiteral("f4.txt"));
		settings.setValue(QStringLiteral("Tabs/rightClickSelects"), false);
		settings.sync();

		// The original document is one of those that the command closes
		bufferOf(unsaved)->setDirty(false);
		CHECK(rightClick(QStringLiteral("f5.txt"), IDM_FILE_CLOSEALL_BUT_CURRENT));
		CHECK(bar()->count() == 1 && current() == QStringLiteral("f5.txt"));
	}

	void start()
	{
		QTimer::singleShot(1500, qApp, []()
		{
			run();
			std::printf(failures ? "%d failed\n" : "all passed\n", failures);
			std::fflush(stdout);
			_exit(failures != 0);
		});
	}
}
Q_COREAPP_STARTUP_FUNCTION(start)

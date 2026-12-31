// SPDX-License-Identifier: GPL-3.0-or-later
// Tests of the tab menu in alexandrite.cpp inside the real Notepad++: test-tabs preloads this. Runs once the window is
// up, then exits with the result.

#include "Buffer.h"
#include "Notepad_plus_msgs.h"
#include "Parameters.h"
#include "NppControls.h"
#include "menuCmdID.h"
#include "resource.h"

#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDialog>
#include <QMenu>
#include <QMenuBar>
#include <QSettings>
#include <QTabBar>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QClipboard>
#include <QComboBox>
#include <QCheckBox>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>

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
	const bool isColumn = qEnvironmentVariableIsSet("TABS_TEST_VERTICAL"); // all of it again with vertical tabs
	int scrollOf(const QTabBar* tabs) { return isColumn ? tabs->tabRect(0).top() : tabs->tabRect(0).left(); }
	int scroll() { return scrollOf(bar()); }

	// The entries of Alexandrite have no command
	constexpr int setColour = -1, removeColour = -2;

	QAction* find(QMenu* menu, int command)
	{
		if (command < 0)
		{
			auto* found = menu->findChild<QAction*>(command == setColour ? QStringLiteral("alexandriteSetTabColour") : QStringLiteral("alexandriteRemoveTabColour"));
			return found && found->isVisible() ? found : nullptr;
		}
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
			for (int i = 0; arrow && i < 20 && (isColumn
				? (isLeft ? tabs->tabRect(tab).top() < 0 : tabs->tabRect(tab).center().y() > tabs->height() - 50)
				: (isLeft ? tabs->tabRect(tab).left() < 0 : tabs->tabRect(tab).center().x() > tabs->width() - 60)); ++i)
				arrow->click();
		}
		const int before = scrollOf(tabs);
		bool hadMenu = false;
		QTimer::singleShot(100, nppMainWindow(), [&]()
		{
			auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
			if (!menu) return;
			hadMenu = true;
			if (scrollOf(tabs) != before) std::printf("scroll of %s: %d, was %d, width %d, last tab ends at %d\n", qPrintable(name), scrollOf(tabs), before, tabs->width(), tabs->tabRect(tabs->count() - 1).right());
			CHECK(scrollOf(tabs) == before);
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

	QDialog* picker() { return nppMainWindow()->findChild<QDialog*>(QStringLiteral("alexandriteTabColour")); }

	// A cell of a palette, counted in cells of this size from its top left corner
	void clickCell(const QString& widget, const QPoint& position, Qt::KeyboardModifiers keys = Qt::NoModifier)
	{
		auto* cells = picker()->findChild<QWidget*>(widget);
		QTest::mouseClick(cells, Qt::LeftButton, keys, position);
	}
	QPushButton* button(const QString& text)
	{
		for (QPushButton* found : picker()->findChildren<QPushButton*>())
			if (found->text() == text) return found;
		return nullptr;
	}
	void picture(const QString& name)
	{
		const QString folder = qEnvironmentVariable("TABS_TEST_PICTURES");
		if (!folder.isEmpty()) (picker() ? static_cast<QWidget*>(picker()) : nppMainWindow())->grab().save(folder + QLatin1Char('/') + name + QStringLiteral(".png"));
	}

	QColor pixel(QWidget* widget, const QPoint& position)
	{
		const QImage image = widget->grab().toImage();
		return image.pixelColor((QPointF(position) * image.devicePixelRatio()).toPoint());
	}

	// "Set Tab Color..." on a tab, then what a test does in the dialog
	void pick(const QString& name, const std::function<void()>& steps)
	{
		bool wasOpen = false;
		QTimer::singleShot(700, nppMainWindow(), [&]()
		{
			if (!picker()) return;
			wasOpen = true;
			steps();
			if (picker() && picker()->isVisible()) { CHECK(!"the dialog is still open"); picker()->reject(); }
		});
		CHECK(rightClick(name, setColour));
		QTest::qWait(900);
		CHECK(wasOpen);
	}

	void colours(const QString& last)
	{
		const QString name = QStringLiteral("f13.txt");
		const auto id = [&]() { return bufferOf(name)->getDocColorId(); };
		send(WM_COMMAND, IDM_VIEW_DOCLIST);
		QTest::qWait(100); // the panel gets its final width a moment later, and the tabs with it

		CHECK(rightClick(name, 0, [](QMenu* menu)
		{
			CHECK(!find(menu, IDM_VIEW_TAB_COLOUR_1)->associatedObjects().isEmpty() && find(menu, setColour) && !find(menu, removeColour));
			for (const QAction* action : menu->actions())
				CHECK(!action->isVisible() || action->text() != QStringLiteral("Apply Color to Tab"));
		}));

		// The first palette: 20 cells of 31 pixels, reds at the left. The other document stays in view.
		pick(name, [&]()
		{
			CHECK(current() == last);
			picture(QStringLiteral("60"));
			clickCell(QStringLiteral("cells"), QPoint(15, 45));
		});
		CHECK(id() == 0x1ff0000 && bufferOf(last)->getDocColorId() == -1 && current() == last);
		const QRect tab = bar()->tabRect(tabOf(name));
		CHECK(pixel(bar(), isColumn ? QPoint(tab.left() + 2, tab.center().y()) : QPoint(tab.center().x(), tab.top() + 2)) == QColor(255, 0, 0));

		// The Document List: red, but dimmed
		bool isListed = false;
		for (QTreeWidget* list : nppMainWindow()->findChildren<QTreeWidget*>())
			for (QTreeWidgetItemIterator i(list); *i; ++i)
				if ((*i)->text(0) == QStringLiteral("f13") || (*i)->text(0) == name)
				{
					isListed = true;
					list->scrollToItem(*i);
					const QRect row = list->visualItemRect(*i);
					const QColor c = pixel(list->viewport(), QPoint(row.right() - 3, row.center().y()));
					CHECK(c.red() > c.green() + 20 && c.green() == c.blue());
				}
		CHECK(isListed);
		picture(QStringLiteral("window"));

		// Cancelled; and all options
		pick(name, [] { button(QStringLiteral("Cancel"))->click(); });
		CHECK(id() == 0x1ff0000);
		pick(name, []() // a mark does not move the window
		{
			const QPoint place = picker()->pos();
			picker()->findChildren<QCheckBox*>()[0]->setChecked(true);
			QTest::qWait(30);
			CHECK(picker()->pos() == place);
			button(QStringLiteral("Cancel"))->click();
		});
		pick(name, [&]()
		{
			button(QStringLiteral("&>>"))->click();
			auto* palettes = picker()->findChild<QComboBox*>();
			auto* cells = picker()->findChild<QWidget*>(QStringLiteral("cells"));
			CHECK(palettes->count() == 10);
			for (int i = 0; i < 9; ++i)
			{
				palettes->setCurrentIndex(i);
				emit palettes->activated(i);
				QTest::qWait(30);
				CHECK(picker()->rect().contains(cells->geometry()));
				picture(QStringLiteral("palette%1").arg(i));
			}
			picker()->findChildren<QCheckBox*>()[0]->setChecked(true);
			picker()->findChildren<QCheckBox*>()[1]->setChecked(true);
			picture(QStringLiteral("marks"));
			picker()->findChildren<QCheckBox*>()[0]->setChecked(false);
			picker()->findChild<QLineEdit*>()->setText(QStringLiteral("olive"));
			picture(QStringLiteral("filter"));
			picker()->findChild<QLineEdit*>()->clear();
			palettes->setCurrentIndex(5); // the hexagon, with a white centre
			emit palettes->activated(5);
			QTest::qWait(30);
			const int hexagon = 13 * 29, greys = 35 * 11, width = 555;
			clickCell(QStringLiteral("cells"), QPoint((width - greys) / 2 + 5, 14 * 29 + 10));
			clickCell(QStringLiteral("cells"), QPoint((width - hexagon) / 2 + 6 * 29 + 14, 6 * 29 + 14), Qt::ControlModifier);
			CHECK(QApplication::clipboard()->text() == QStringLiteral("#FFFFFF\nRGB:255,255,255\nHSV:0,0,255\nWhite"));
			picture(QStringLiteral("chosen"));
			clickCell(QStringLiteral("newColour"), QPoint(10, 10));
		});
		CHECK(id() == 0x1ffffff);
		pick(name, [] { button(QStringLiteral("&<<"))->click(); picture(QStringLiteral("simple")); button(QStringLiteral("&No color"))->click(); });
		CHECK(id() == -1);

		// The commands of Notepad++, for shortcuts, and removing in the menu
		activate(name);
		send(WM_COMMAND, IDM_VIEW_TAB_COLOUR_2);
		activate(last);
		CHECK(id() == 1);
		CHECK(rightClick(name, removeColour) && id() == -1 && current() == last);

		// View > Tab, which works on the document in view
		QMenu* view = nullptr;
		for (QMenu* menu : nppMainWindow()->findChildren<QMenu*>())
			for (const QAction* action : menu->actions())
				if (action->data().toInt() == IDM_VIEW_TAB_COLOUR_1 && menu->actions().size() > 10) view = menu;
		NEED(view);
		for (int i = 0; i < 2; ++i) // no second entry the next time
		{
			view->popup(QPoint(0, 0));
			QTest::qWait(30);
			int entries = 0;
			for (const QAction* action : view->actions())
			{
				entries += action->text() == QStringLiteral("Set Tab Color...") && action->isVisible();
				CHECK(!action->isVisible() || action->data().toInt() <= IDM_VIEW_TAB_COLOUR_NONE || action->data().toInt() > IDM_VIEW_TAB_COLOUR_5);
			}
			CHECK(entries == 1);
			view->close();
		}
		bool wasOpen = false;
		QTimer::singleShot(300, nppMainWindow(), [&]() { if (picker()) { wasOpen = true; button(QStringLiteral("Cancel"))->click(); } });
		find(view, setColour)->trigger();
		QTest::qWait(500);
		CHECK(wasOpen && current() == last);

		// In the session
		bufferOf(name)->setDocColorId(0x1123456);
		send(NPPM_SAVECURRENTSESSION, 0, reinterpret_cast<LPARAM>((qEnvironmentVariable("TABS_TEST_SETTINGS") + QStringLiteral("/kept.xml")).toStdWString().c_str()));
		CHECK(rightClick(name, IDM_FILE_CLOSE) && tabOf(name) == -1);
		send(NPPM_LOADSESSION, 0, reinterpret_cast<LPARAM>((qEnvironmentVariable("TABS_TEST_SETTINGS") + QStringLiteral("/kept.xml")).toStdWString().c_str()));
		QTest::qWait(200);
		CHECK(tabOf(name) != -1 && id() == 0x1123456);
		activate(last);
		CHECK(rightClick(name, removeColour) && id() == -1);
		send(WM_COMMAND, IDM_VIEW_DOCLIST);
		QTest::qWait(50);
	}

	QWidget* rowButton(const char* name, bool isSub = false)
	{
		return bar(isSub)->parentWidget()->findChild<QWidget*>(QLatin1String(name));
	}

	// How many of "+", "v" and "X" the menu bar shows
	int inMenuBar()
	{
		int count = 0;
		for (const QAction* action : nppMainWindow()->findChild<QMenuBar*>()->actions())
			count += action->isVisible() && action->text().size() == 1 && QStringLiteral("\uFF0B\u25BC\u2715").contains(action->text());
		return count;
	}

	// At the right end of the tabs, or in the menu bar when there is no such row
	void rowButtons()
	{
		if (isColumn)
		{
			CHECK(inMenuBar() == 3 && (!rowButton("rowNew") || !rowButton("rowNew")->isVisible()));
			return;
		}
		QWidget *add = rowButton("rowNew"), *list = rowButton("rowList"), *close = rowButton("rowClose");
		NEED(add && list && close && add->isVisible() && list->isVisible() && close->isVisible());
		CHECK(inMenuBar() == 0);
		const auto left = [](const QWidget* w) { return w->mapTo(nppMainWindow(), QPoint(0, 0)).x(); };
		CHECK(left(add) == left(bar()) + bar()->width() && left(add) < left(list) && left(list) < left(close));
		CHECK(left(close) + close->width() == left(bar()->parentWidget()) + bar()->parentWidget()->width());
		CHECK(add->height() == bar()->height() && add->mapTo(nppMainWindow(), QPoint(0, 0)).y() == bar()->mapTo(nppMainWindow(), QPoint(0, 0)).y());
		picture(QStringLiteral("row"));

		const int count = bar()->count();
		const QString before = current();
		QTest::mouseClick(add, Qt::LeftButton);
		QTest::qWait(50);
		CHECK(bar()->count() == count + 1 && current() != before);
		QTest::mouseClick(close, Qt::LeftButton);
		QTest::qWait(50);
		CHECK(bar()->count() == count);
		activate(before);

		const auto listed = [](QWidget* button)
		{
			int entries = 0;
			QTimer::singleShot(100, nppMainWindow(), [&]()
			{
				auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
				if (!menu) return;
				for (const QAction* action : menu->actions()) entries += action->isVisible() && action->isEnabled();
				picture(QStringLiteral("row-list"));
				menu->close();
			});
			QTest::mouseClick(button, Qt::LeftButton);
			QTest::qWait(150);
			return entries;
		};
		CHECK(listed(list) == count);

		// Each view has its own, which work there although the other view has the focus
		send(WM_COMMAND, IDM_FILE_NEW);
		send(WM_COMMAND, IDM_VIEW_GOTO_ANOTHER_VIEW);
		QTest::qWait(100);
		NEED(bar(true)->isVisible() && rowButton("rowClose", true) && rowButton("rowClose", true)->isVisible());
		picture(QStringLiteral("row-two-views"));
		activate(before);
		CHECK(send(NPPM_GETCURRENTVIEW) == 0 && listed(rowButton("rowList", true)) == 1);
		activate(before);
		QTest::mouseClick(rowButton("rowNew", true), Qt::LeftButton);
		QTest::qWait(50);
		CHECK(bar(true)->count() == 2 && bar()->count() == count);
		for (int i = 0; i < 2; ++i)
		{
			activate(before);
			QTest::mouseClick(rowButton("rowClose", true), Qt::LeftButton);
			QTest::qWait(100);
		}
		CHECK(!bar(true)->isVisible() && bar()->count() == count);
		activate(before);

		// Hidden and vertical tabs, and back
		int& status = NppParameters::getInstance().getNppGUI()._tabStatus;
		for (const int change : { TAB_HIDE, TAB_VERTICAL })
		{
			const auto apply = [change](bool isOn) // the second message tells whether to hide them
			{
				if (change == TAB_HIDE) send(NPPM_HIDETABBAR, 0, isOn);
				else send(NPPM_INTERNAL_VERTICALTABBAR);
				QTest::qWait(100);
			};
			if (change == TAB_VERTICAL) status |= change;
			apply(true);
			CHECK(inMenuBar() == 3 && !close->isVisible());
			if (change == TAB_VERTICAL) status &= ~change;
			apply(false);
			CHECK(inMenuBar() == 0 && close->isVisible());
		}

		// Filled in again by Notepad++
		QMenuBar* menuBar = nppMainWindow()->findChild<QMenuBar*>();
		const QList<QAction*> actions = menuBar->actions();
		menuBar->clear();
		menuBar->addActions(actions);
		QTest::qWait(50);
		CHECK(inMenuBar() == 0 && close->isVisible());
	}

	void run()
	{
		NEED(bar() && bar(true) && bar()->count() == 14);
		nppMainWindow()->resize(1100, isColumn ? 400 : 600);
		if (isColumn)
		{
			NppParameters::getInstance().getNppGUI()._tabStatus |= TAB_VERTICAL;
			send(NPPM_INTERNAL_VERTICALTABBAR);
		}
		QTest::qWait(100);
		if (isColumn)
		{
			CHECK(bar()->tabRect(1).topLeft() == bar()->tabRect(0).topLeft() + QPoint(0, bar()->tabRect(0).height()));
			CHECK(bar()->tabRect(0).width() == bar()->width() && bar()->width() > 3 * bar()->tabRect(0).height());
			const QRect active = bar()->tabRect(bar()->currentIndex());
			const QPoint edge = bar()->mapTo(nppMainWindow(), QPoint(bar()->width(), active.center().y()));
			const QColor text = pixel(nppMainWindow(), edge + QPoint(4, 0));
			CHECK(pixel(nppMainWindow(), edge) == pixel(nppMainWindow(), edge - QPoint(1, 0))); // no line between the active tab and the text
			std::printf("next to the active tab: %s, margin %s\n", qPrintable(pixel(nppMainWindow(), edge).name()), qPrintable(text.name()));
		}
		rowButtons();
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
		CHECK(rightClick(QStringLiteral("f13.txt"), IDM_EDIT_FILENAMETOCLIP) && current() == last && QApplication::clipboard()->text() == QStringLiteral("f13.txt"));
		colours(last);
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

		// Preferences > General: without the shortcuts of the menu bar
		NppParameters::getInstance().getNppGUI()._hideMenuRightShortcuts = true;
		send(NPPM_INTERNAL_HIDEMENURIGHTSHORTCUTS);
		QTest::qWait(50);
		CHECK(inMenuBar() == 0 && (!rowButton("rowClose") || !rowButton("rowClose")->isVisible()));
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

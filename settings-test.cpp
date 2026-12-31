// SPDX-License-Identifier: GPL-3.0-or-later
// Tests of toolbar.cpp and window.cpp inside the real Notepad++: test-settings preloads this. Runs once the window is
// up, then exits with the result. SETTINGS_TEST_PICTURES names a folder for pictures of the window.

#include "Buffer.h"
#include "Notepad_plus_msgs.h"
#include "Parameters.h"
#include "NppControls.h"
#include "menuCmdID.h"
#include "resource.h"

#include <QAbstractScrollArea>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QContextMenuEvent>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QRadioButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QTabBar>
#include <QTabWidget>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QWheelEvent>

#include <cstdio>
#include <functional>
#include <string>
#include <unistd.h>

namespace
{
	int failures = 0;
	#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL  line %d: %s\n", __LINE__, #condition); } } while (false)
	#define NEED(condition) do { if (!(condition)) { ++failures; std::printf("FAIL  line %d: %s (stopped)\n", __LINE__, #condition); return; } } while (false)

	QToolBar* toolbar() { return nppMainWindow()->findChild<QToolBar*>(QStringLiteral("mainToolBar")); }
	QTabBar* tabs() { return nppMainWindow()->findChild<QTabBar*>(QStringLiteral("mainTabBar")); }
	QDialog* window() { return nppMainWindow()->findChild<QDialog*>(QStringLiteral("alexandriteSettings")); }
	QAction* button(int command)
	{
		for (QAction* action : toolbar()->actions())
			if (action->data().toInt() == command) return action;
		return nullptr;
	}
	QAction* named(const QString& tip)
	{
		for (QAction* action : toolbar()->actions())
			if (action->toolTip().startsWith(tip) && !action->isSeparator()) return action;
		return nullptr;
	}
	QCheckBox* box(const QString& text)
	{
		for (QCheckBox* found : window()->findChildren<QCheckBox*>())
			if (found->text() == text && found->isVisibleTo(window())) return found;
		return nullptr;
	}
	QPushButton* push(const QString& text)
	{
		for (QPushButton* found : window()->findChildren<QPushButton*>())
			if (found->text() == text) return found;
		return nullptr;
	}
	QSpinBox* spin(const QString& name)
	{
		for (QSpinBox* found : window()->findChildren<QSpinBox*>())
			if (found->accessibleName() == name) return found;
		return nullptr;
	}
	QVariant saved(const char* key)
	{
		return QSettings(qEnvironmentVariable("SETTINGS_TEST_SETTINGS") + QStringLiteral("/alexandrite.ini"), QSettings::IniFormat).value(QLatin1String(key));
	}
	bool separatorsAreTidy()
	{
		bool wasSeparator = true; // none at the start
		for (const QAction* action : toolbar()->actions())
		{
			if (!action->isVisible() || (action->text().isEmpty() && !action->isSeparator() && !action->data().isValid())) continue;
			if (action->isSeparator() && wasSeparator) return false;
			wasSeparator = action->isSeparator();
		}
		return true;
	}
	void picture(const QString& name)
	{
		const QString folder = qEnvironmentVariable("SETTINGS_TEST_PICTURES");
		if (folder.isEmpty()) return;
		QTest::qWait(150);
		if (window()) window()->grab().save(folder + QLatin1Char('/') + name + QStringLiteral(".png"));
		if (const QPixmap screen = nppMainWindow()->screen()->grabWindow(0); !screen.isNull())
			screen.save(folder + QLatin1Char('/') + name + QStringLiteral("-screen.png"));
		nppMainWindow()->grab().save(folder + QLatin1Char('/') + name + QStringLiteral("-main.png"));
	}

	// Right-clicks a button with real events and picks the entry that starts with the text
	bool rightClick(QAction* action, const QString& entry)
	{
		bool isPicked = false;
		QTimer::singleShot(150, nppMainWindow(), [&]()
		{
			auto* menu = qobject_cast<QMenu*>(QApplication::activePopupWidget());
			if (!menu) return;
			for (QAction* found : menu->actions())
			{
				if (!found->text().startsWith(entry)) continue;
				isPicked = true;
				menu->setActiveAction(found);
				QTest::keyClick(menu, Qt::Key_Return);
				return;
			}
			menu->close();
		});
		QWidget* widget = toolbar()->widgetForAction(action);
		const QPoint pos = widget->rect().center();
		QContextMenuEvent event(QContextMenuEvent::Mouse, pos, widget->mapToGlobal(pos));
		QApplication::sendEvent(widget, &event);
		QTest::qWait(50);
		return isPicked;
	}

	void run()
	{
		nppMainWindow()->resize(1200, 860);
		QTest::qWait(200);
		NEED(toolbar() && tabs());
		QAction* gem = named(QStringLiteral("Customize"));
		NEED(gem && toolbar()->widgetForAction(gem) && toolbar()->widgetForAction(gem)->isVisible());
		CHECK(toolbar()->widgetForAction(gem)->geometry().right() > toolbar()->width() - 20);
		CHECK(separatorsAreTidy());
		toolbar()->setIconSize(QSize(32, 32)); // as Notepad++ does for its large sets
		CHECK(toolbar()->iconSize() == QSize(24, 24));

		// The menu of a button
		CHECK(rightClick(button(IDM_FILE_PRINT), QStringLiteral("Hide \"Print")));
		CHECK(!button(IDM_FILE_PRINT)->isVisible() && saved("Toolbar/hidden").toStringList() == QStringList(QString::number(IDM_FILE_PRINT)));

		// The window, by the shortcut
		nppMainWindow()->activateWindow();
		QTest::qWait(50);
		QTest::keyClick(nppMainWindow(), Qt::Key_A, Qt::ControlModifier | Qt::AltModifier);
		QTest::qWait(150);
		NEED(window() && window()->isVisible());
		picture(QStringLiteral("toolbar"));
		CHECK(box(QStringLiteral("Print...")) && !box(QStringLiteral("Print..."))->isChecked());
		CHECK(!push(QStringLiteral("Undo Changes"))->isEnabled());

		// One button, and a group with its separators
		box(QStringLiteral("Print..."))->click();
		CHECK(button(IDM_FILE_PRINT)->isVisible() && !saved("Toolbar/hidden").isValid());
		CHECK(push(QStringLiteral("Undo Changes"))->isEnabled());
		NEED(box(QStringLiteral("Macro")));
		box(QStringLiteral("Macro"))->click();
		CHECK(!button(IDM_MACRO_STARTRECORDINGMACRO)->isVisible() && !button(IDM_MACRO_SAVECURRENTMACRO)->isVisible() && separatorsAreTidy());
		CHECK(box(QStringLiteral("Macro"))->checkState() == Qt::Unchecked);
		box(QStringLiteral("Cut"))->click();
		CHECK(!button(IDM_EDIT_CUT)->isVisible() && box(QStringLiteral("Edit"))->checkState() == Qt::PartiallyChecked);
		box(QStringLiteral("Edit"))->click();
		CHECK(button(IDM_EDIT_CUT)->isVisible() && box(QStringLiteral("Edit"))->checkState() == Qt::Checked);
		for (const QString& group : { QStringLiteral("File"), QStringLiteral("Edit"), QStringLiteral("Search"), QStringLiteral("View"), QStringLiteral("Panels") })
			box(group)->click();
		CHECK(!button(IDM_FILE_NEW)->isVisible() && !button(IDM_VIEW_WRAP)->isVisible());
		const QList<QAction*> all = toolbar()->actions();
		CHECK(std::none_of(all.begin(), all.end(), [](const QAction* a) { return a->isSeparator() && a->isVisible(); }));
		for (const QString& group : { QStringLiteral("File"), QStringLiteral("Edit"), QStringLiteral("Search"), QStringLiteral("View"), QStringLiteral("Panels") })
			box(group)->click();
		CHECK(button(IDM_FILE_NEW)->isVisible() && separatorsAreTidy());

		// Adding: typing and Enter, then down the list and Enter
		auto* search = window()->findChild<QLineEdit*>();
		for (QLineEdit* line : window()->findChildren<QLineEdit*>())
			if (line->completer()) search = line;
		search->setFocus();
		const auto* note = window()->findChild<QLabel*>(QStringLiteral("searchNote"));
		NEED(note);
		CHECK(!note->isVisible());
		QTest::keyClicks(search, QStringLiteral("zzzz"));
		CHECK(note->isVisible() && note->text().startsWith(QStringLiteral("No command")));
		search->clear();
		search->setText(QStringLiteral("word wr"));
		CHECK(note->isVisible() && note->text().startsWith(QStringLiteral("Already")));
		search->clear();
		CHECK(!note->isVisible());
		QTest::keyClicks(search, QStringLiteral("trim trail"));
		QTest::qWait(100);
		picture(QStringLiteral("search"));
		QTest::keyClick(search, Qt::Key_Return);
		QTest::qWait(100);
		CHECK(named(QStringLiteral("Trim Trailing Space")) && search->text().isEmpty());
		const QStringList first = saved("Toolbar/added").toStringList();
		CHECK(first.size() == 1 && first.value(0) == QString::number(IDM_EDIT_TRIMTRAILING));
		QTest::keyClicks(search, QStringLiteral("always on"));
		QTest::qWait(100);
		QTest::keyClick(QApplication::activePopupWidget() ? QApplication::activePopupWidget() : search, Qt::Key_Down);
		QTest::keyClick(QApplication::activePopupWidget() ? QApplication::activePopupWidget() : search, Qt::Key_Return);
		QTest::qWait(100);
		CHECK(saved("Toolbar/added").toStringList() == QStringList({ QString::number(IDM_EDIT_TRIMTRAILING), QString::number(IDM_VIEW_ALWAYSONTOP) }));
		CHECK(search->text().isEmpty() && separatorsAreTidy());
		picture(QStringLiteral("added"));

		// An added button runs its command, and shows its mark
		QAction* added = named(QStringLiteral("Trim Trailing Space"));
		NEED(added);
		HWND editor = nullptr;
		::SendMessage(nppMainWindow(), WM_COMMAND, IDM_FILE_NEW, 0);
		QTest::qWait(50);
		for (QWidget* w : nppMainWindow()->findChildren<QWidget*>())
			if (w->inherits("ScintillaEditBase") && w->isVisible() && w->width() > 300 && !editor) editor = w;
		NEED(editor);
		::SendMessage(editor, 2181, 0, reinterpret_cast<LPARAM>("word   ")); // SCI_SETTEXT
		added->trigger();
		CHECK(::SendMessage(editor, 2006, 0, 0) == 4); // SCI_GETLENGTH

		// Another icon colour in Preferences: the gem and the added buttons are painted again too
		struct Paints final : QObject
		{
			int count = 0;
			bool eventFilter(QObject*, QEvent* event) override { count += event->type() == QEvent::Paint; return false; }
		} gemPaints, addedPaints;
		const auto hasRed = [](const QIcon& icon)
		{
			const QImage image = icon.pixmap(QSize(48, 48), 1.0).toImage();
			for (int y = 0; y < image.height(); ++y)
				for (int x = 0; x < image.width(); ++x)
					if (image.pixelColor(x, y) == QColor(0xE8, 0x11, 0x23)) return true;
			return false;
		};
		::SendMessage(nppMainWindow(), NPPM_INTERNAL_TOOLBARENLARGE, TRUE, 0);
		QTest::qWait(100);
		gem = named(QStringLiteral("Customize"));
		added = named(QStringLiteral("Trim Trailing Space"));
		NEED(gem && added);
		toolbar()->widgetForAction(gem)->installEventFilter(&gemPaints);
		toolbar()->widgetForAction(added)->installEventFilter(&addedPaints);
		NppParameters::getInstance().getNppGUI()._tbIconInfo._tbColor = FluentColor::red;
		::SendMessage(nppMainWindow(), NPPM_INTERNAL_TOOLBARENLARGE, TRUE, 0);
		QTest::qWait(100);
		CHECK(gemPaints.count > 0 && addedPaints.count > 0);
		CHECK(hasRed(gem->icon()) && hasRed(added->icon()) && hasRed(box(QStringLiteral("Find..."))->icon()));

		// Sizes at once, and only the large icons
		NEED(spin(QStringLiteral("Icon size")) && spin(QStringLiteral("Tab width")) && spin(QStringLiteral("Tab text size")));
		for (const int size : { 16, 40, 32, 20 })
		{
			spin(QStringLiteral("Icon size"))->setValue(size);
			CHECK(toolbar()->iconSize() == QSize(size, size) && spin(QStringLiteral("Icon size"))->isEnabled());
		}
		window()->findChild<QTabWidget*>()->setCurrentIndex(1);
		QTest::qWait(50);
		for (QScrollArea* page : window()->findChildren<QScrollArea*>()) // opened large enough for the page that was hidden, too
			CHECK(!page->isVisible() || page->verticalScrollBar()->maximum() == 0 || window()->height() >= window()->screen()->availableGeometry().height() - 80);
		picture(QStringLiteral("text"));
		CHECK(spin(QStringLiteral("Tab width"))->width() == spin(QStringLiteral("Tab text size"))->width());
		const qreal points = tabs()->font().pointSizeF();
		spin(QStringLiteral("Tab width"))->setValue(240);
		CHECK(tabs()->tabRect(0).width() == 240);
		spin(QStringLiteral("Tab text size"))->setValue(150);
		CHECK(tabs()->font().pointSizeF() > points);
		spin(QStringLiteral("Tab text size"))->setValue(100);
		CHECK(tabs()->font().pointSizeF() == points);
		int& status = NppParameters::getInstance().getNppGUI()._tabStatus; // "Reduce" in Preferences has a font of its own
		const int before = status, height = tabs()->height();
		status &= ~TAB_REDUCE;
		::SendMessage(nppMainWindow(), NPPM_INTERNAL_REDUCETABBAR, 0, 0);
		QTest::qWait(30);
		CHECK(tabs()->font().pointSizeF() == points && !tabs()->font().bold() && tabs()->height() > height);
		status = before;
		::SendMessage(nppMainWindow(), NPPM_INTERNAL_REDUCETABBAR, 0, 0);
		QTest::qWait(30);
		CHECK(tabs()->font().pointSizeF() == points && tabs()->height() == height);
		QSpinBox* menuFont = spin(QStringLiteral("Menu text size"));
		NEED(menuFont);
		const auto menuBarPoints = []() { return nppMainWindow()->findChild<QMenuBar*>()->font().pointSize(); };
		CHECK(menuFont->value() == 13 && QApplication::font("QMenu").pointSize() == 13 && menuBarPoints() == 13); // from the start, see test-settings
		menuFont->setValue(17);
		CHECK(QApplication::font("QMenu").pointSize() == 17 && menuBarPoints() == 17);
		menuFont->setValue(menuFont->minimum());
		CHECK(QApplication::font("QMenu").pointSize() == QApplication::font().pointSize());
		{
			// The wheel, in the text itself. The start value is from test-settings.
			QSpinBox* wheel = spin(QStringLiteral("Lines per wheel step"));
			NEED(wheel && wheel->value() == 5);
			auto* area = qobject_cast<QAbstractScrollArea*>(editor);
			NEED(area);
			::SendMessage(editor, 2181, 0, reinterpret_cast<LPARAM>(std::string(500, '\n').c_str())); // SCI_SETTEXT
			QTest::qWait(50);
			const auto step = [area]()
			{
				area->verticalScrollBar()->setValue(0);
				const QPointF at(20, 20);
				QWheelEvent down(at, area->viewport()->mapToGlobal(at), {}, { 0, -120 }, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
				QApplication::sendEvent(area->viewport(), &down);
				return area->verticalScrollBar()->value();
			};
			CHECK(step() == 5);
			wheel->setValue(4);
			CHECK(step() == 4 && saved("Sizes/wheelLines").toInt() == 4);
			wheel->setValue(wheel->minimum());
			CHECK(step() == 3 && wheel->text() == QStringLiteral("Default")); // Qt's own
			wheel->setValue(4);
		}
		box(QStringLiteral("Right-clicking a tab also switches to it"))->click();
		{
			QCheckBox plain(QStringLiteral("x")); // as in a dialog of Notepad++
			plain.resize(80, 30);
			QRadioButton round(QStringLiteral("x"));
			round.resize(80, 30);
			const QImage with = plain.grab().toImage(), roundWith = round.grab().toImage();
			auto* outline = box(QStringLiteral("Outline checkboxes and round buttons in dialogs"));
			NEED(outline && outline->isChecked());
			outline->click();
			CHECK(!saved("Dialogs/checkboxOutline").toBool() && plain.grab().toImage() != with && round.grab().toImage() != roundWith);
			outline->click();
			CHECK(saved("Dialogs/checkboxOutline").toBool() && plain.grab().toImage() == with && round.grab().toImage() == roundWith);
		}
		CHECK(saved("Tabs/rightClickSelects").toBool());

		// The colour of unsaved files, on the tab at once
		auto* modified = window()->findChild<QPushButton*>(QStringLiteral("modifiedColour"));
		NEED(modified);
		static_cast<Buffer*>(tabs()->tabData(0).value<void*>())->setDirty(true);
		QTest::qWait(50);
		const auto square = []()
		{
			const QImage image = tabs()->grab().toImage();
			const QRect tab = tabs()->tabRect(0);
			return image.pixelColor((QPointF(tab.center().x(), tab.top() + 3) * image.devicePixelRatio()).toPoint());
		};
		const auto name = []() // the part of the tab with the text, without the square above it
		{
			const QImage image = tabs()->grab().toImage();
			const QRect tab = tabs()->tabRect(0).adjusted(0, 9, 0, 0);
			const qreal scale = image.devicePixelRatio();
			return image.copy(QRectF(tab.topLeft() * scale, tab.size() * scale).toRect());
		};
		const auto choose = [&](const std::function<void(QDialog*)>& steps)
		{
			bool wasOpen = false;
			QTimer::singleShot(200, nppMainWindow(), [&]()
			{
				auto* picker = nppMainWindow()->findChild<QDialog*>(QStringLiteral("alexandriteTabColour"));
				if (!picker) return;
				wasOpen = true;
				steps(picker);
				if (picker->isVisible()) { CHECK(!"the dialog is still open"); picker->reject(); }
			});
			modified->click();
			CHECK(wasOpen);
		};
		const auto press = [](QDialog* picker, const QString& text)
		{
			for (QPushButton* found : picker->findChildren<QPushButton*>())
				if (found->text() == text) return found->click();
		};
		const auto red = [](QDialog* picker) { QTest::mouseClick(picker->findChild<QWidget*>(QStringLiteral("cells")), Qt::LeftButton, Qt::NoModifier, QPoint(15, 45)); };
		const QColor orange = square();
		const QImage orangeName = name();
		CHECK(orange.red() > orange.green() + 40 && orange.green() > orange.blue() && modified->text() == QStringLiteral("Default"));
		choose(red);
		CHECK(square() == QColor(255, 0, 0) && saved("Tabs/modifiedColor").toString() == QStringLiteral("#ff0000") && modified->text() == QStringLiteral("#FF0000"));
		CHECK(name() == orangeName); // only the square changes
		picture(QStringLiteral("modified"));
		choose([&](QDialog* picker) { press(picker, QStringLiteral("Cancel")); });
		CHECK(square() == QColor(255, 0, 0));
		choose([&](QDialog* picker) { press(picker, QStringLiteral("&Default")); });
		CHECK(square() == orange && !saved("Tabs/modifiedColor").isValid() && modified->text() == QStringLiteral("Default"));
		choose(red); // for Undo Changes

		// Its place, on the tab at once
		auto* place = window()->findChild<QComboBox*>(QStringLiteral("modifiedPlace"));
		NEED(place && place->count() == 4 && place->currentIndex() == 0);
		const auto isRed = [](const QPoint& position)
		{
			const QImage image = tabs()->grab().toImage();
			return image.pixelColor((QPointF(position) * image.devicePixelRatio()).toPoint()) == QColor(255, 0, 0);
		};
		const char* const keys[] = { "", "before-name", "bottom-center", "close-button" };
		auto* other = static_cast<Buffer*>(tabs()->tabData(1).value<void*>()); // one with a strip, for the pictures
		other->setDirty(true);
		other->setDocColorId(0x1E05555);
		QPoint spots[4];
		const auto tryAll = [&](bool isColumn)
		{
			const QRect r = tabs()->tabRect(0);
			spots[0] = { r.center().x(), r.top() + 3 };
			spots[1] = { r.left() + (isColumn ? 12 : 8), r.center().y() + 1 };
			spots[2] = { r.center().x(), r.bottom() - 3 };
			spots[3] = { r.right() + 1 - 9, r.center().y() + 1 };
			for (const int i : { 1, 2, 3, 0, 3 })
			{
				place->setCurrentIndex(i);
				CHECK(saved("Tabs/modifiedPlace").toString() == QLatin1String(keys[i]));
				for (int spot = 0; spot < 4; ++spot)
					CHECK(isRed(spots[spot]) == (spot == i));
				picture(QStringLiteral("place%1%2").arg(i).arg(isColumn ? QStringLiteral("-vertical") : QString()));
			}
		};
		QTest::mouseMove(nppMainWindow(), QPoint(600, 800)); // not on a tab
		status |= TAB_VERTICAL;
		::SendMessage(nppMainWindow(), NPPM_INTERNAL_VERTICALTABBAR, 0, 0);
		QTest::qWait(100);
		tryAll(true);
		status &= ~TAB_VERTICAL;
		::SendMessage(nppMainWindow(), NPPM_INTERNAL_VERTICALTABBAR, 0, 0);
		QTest::qWait(100);
		tryAll(false);
		other->setDirty(false);
		other->setDocColorId(-1);
		// The name of a file stays where it is when it is saved
		const auto textLeft = []()
		{
			const QImage image = tabs()->grab().toImage();
			const qreal scale = image.devicePixelRatio();
			const QRect r = tabs()->tabRect(0);
			const QColor back = image.pixelColor((QPointF(r.center().x(), r.center().y()) * scale).toPoint());
			for (int x = qRound((r.left() + 13) * scale); x < r.center().x() * scale; ++x)
				for (int y = qRound((r.top() + 7) * scale); y < (r.bottom() - 6) * scale; ++y)
					if (std::abs(image.pixelColor(x, y).lightness() - back.lightness()) > 30) return x;
			return -1;
		};
		auto* saving = static_cast<Buffer*>(tabs()->tabData(0).value<void*>());
		place->setCurrentIndex(1);
		const int unsavedLeft = textLeft();
		saving->setDirty(false);
		QTest::qWait(50);
		CHECK(unsavedLeft > 0 && textLeft() == unsavedLeft && !isRed(spots[1]));
		saving->setDirty(true);
		QTest::qWait(50);
		place->setCurrentIndex(3);

		// The X is back under the mouse, and only there
		QTest::mouseMove(tabs(), tabs()->tabRect(0).center());
		QTest::qWait(50);
		CHECK(!isRed(spots[3]));
		picture(QStringLiteral("place-over"));
		QTest::mouseMove(tabs(), tabs()->tabRect(1).center());
		QTest::qWait(50);
		CHECK(isRed(spots[3]));
		// Without an X the square is still there
		QWidget* close = tabs()->tabButton(0, QTabBar::RightSide);
		NEED(close);
		const bool wasHidden = close->isHidden();
		close->hide();
		CHECK(isRed(spots[3]));
		close->setHidden(wasHidden);

		// The place of "+", "v" and "X", at once
		auto* row = window()->findChild<QComboBox*>(QStringLiteral("rowButtonsPlace"));
		NEED(row && row->count() == 2 && row->currentIndex() == 0 && row->isEnabled());
		const auto isInRow = []()
		{
			const auto* add = tabs()->parentWidget()->findChild<QToolButton*>(QStringLiteral("rowNew"));
			bool isInMenuBar = false;
			for (const QAction* action : nppMainWindow()->findChild<QMenuBar*>()->actions())
				isInMenuBar = isInMenuBar || (action->isVisible() && action->text() == QStringLiteral("\uFF0B"));
			CHECK((add && add->isVisible()) != isInMenuBar);
			return !isInMenuBar;
		};
		CHECK(isInRow());
		row->setCurrentIndex(1);
		CHECK(!isInRow() && saved("Tabs/buttonsPlace").toString() == QStringLiteral("menu-bar"));
		row->setCurrentIndex(0);
		CHECK(isInRow() && !saved("Tabs/buttonsPlace").isValid());
		row->setCurrentIndex(1); // for Undo Changes
		const auto reload = []() { QEvent activate(QEvent::WindowActivate); QApplication::sendEvent(window(), &activate); };
		for (const bool isOn : { true, false }) // no choice with vertical tabs
		{
			status = isOn ? status | TAB_VERTICAL : status & ~TAB_VERTICAL;
			::SendMessage(nppMainWindow(), NPPM_INTERNAL_VERTICALTABBAR, 0, 0);
			QTest::qWait(100);
			reload();
			CHECK(row->isEnabled() != isOn && row->currentIndex() == 1);
			if (isOn) picture(QStringLiteral("row-vertical"));
		}

		// Ctrl+Tab goes through the pages and leaves the document alone
		auto* pages = window()->findChild<QTabWidget*>();
		const int page = pages->currentIndex(), document = tabs()->currentIndex();
		window()->activateWindow();
		row->setFocus();
		QTest::qWait(50);
		QTest::keyClick(row, Qt::Key_Tab, Qt::ControlModifier);
		QTest::qWait(50);
		CHECK(pages->currentIndex() != page && tabs()->currentIndex() == document);
		pages->setCurrentIndex(page);

		// Undo: as it was when the window was opened, with Print hidden
		push(QStringLiteral("Undo Changes"))->click();
		CHECK(!button(IDM_FILE_PRINT)->isVisible() && button(IDM_MACRO_STARTRECORDINGMACRO)->isVisible());
		CHECK(!named(QStringLiteral("Trim Trailing Space")) && !saved("Toolbar/added").isValid());
		CHECK(toolbar()->iconSize() == QSize(24, 24) && tabs()->tabRect(0).width() == 170 && !saved("Tabs/rightClickSelects").isValid());
		CHECK(square() == orange && !saved("Tabs/modifiedColor").isValid() && modified->text() == QStringLiteral("Default"));
		CHECK(place->currentIndex() == 0 && !saved("Tabs/modifiedPlace").isValid());
		CHECK(row->currentIndex() == 0 && !saved("Tabs/buttonsPlace").isValid() && isInRow());
		static_cast<Buffer*>(tabs()->tabData(0).value<void*>())->setDirty(false);
		CHECK(!push(QStringLiteral("Undo Changes"))->isEnabled());
		push(QStringLiteral("Restore Defaults"))->click();
		CHECK(button(IDM_FILE_PRINT)->isVisible());
		push(QStringLiteral("Close"))->click();
		QTest::qWait(50);
		CHECK(!window());

		// The gem opens it too, and can be hidden
		gem = named(QStringLiteral("Customize"));
		NEED(gem);
		gem->trigger();
		QTest::qWait(50);
		CHECK(window());
		window()->close();
		CHECK(rightClick(gem, QStringLiteral("Hide This Button")) && !named(QStringLiteral("Customize")));
		nppMainWindow()->activateWindow();
		QTest::qWait(50);
		QTest::keyClick(nppMainWindow(), Qt::Key_A, Qt::ControlModifier | Qt::AltModifier);
		QTest::qWait(100);
		CHECK(window());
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

// SPDX-License-Identifier: GPL-3.0-or-later
// Tests of themes.cpp inside the real Notepad++: test-themes preloads this. Runs once the window is up, then exits with the result.

#include "Parameters.h"
#include "Notepad_plus_msgs.h"
#include "Scintilla.h"
#include "WordStyleDlg.h"
#include "WordStyleDlgRes.h"
#include "menuCmdID.h"
#include "NppControls.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QLabel>
#include <QListView>
#include <QListWidget>
#include <QTest>
#include <QTimer>

#include <cstdio>
#include <unistd.h>

namespace
{
	int failures = 0;
	#define CHECK(condition) do { if (!(condition)) { ++failures; std::printf("FAIL  line %d: %s\n", __LINE__, #condition); } } while (false)
	#define NEED(condition) do { if (!(condition)) { ++failures; std::printf("FAIL  line %d: %s (stopped)\n", __LINE__, #condition); return; } } while (false)

	LRESULT send(UINT message, WPARAM w = 0, LPARAM l = 0) { return ::SendMessage(nppMainWindow(), message, w, l); }

	LRESULT editor(UINT message, WPARAM w = 0)
	{
		int which = 0;
		send(NPPM_GETCURRENTSCINTILLA, 0, reinterpret_cast<LPARAM>(&which));
		HWND view = nppMainWindow()->findChild<QWidget*>(which == 0 ? QStringLiteral("mainEditView") : QStringLiteral("subEditView"));
		if (!view)
		{
			// The names are not promised, so fall back on asking for any visible Scintilla
			for (QWidget* w2 : nppMainWindow()->findChildren<QWidget*>())
				if (w2->isVisible() && w2->inherits("ScintillaEditBase")) { view = w2; break; }
		}
		return view ? ::SendMessage(view, message, w, 0) : -1;
	}
	LRESULT background() { return editor(SCI_STYLEGETBACK, 32); }
	LRESULT size() { return editor(SCI_STYLEGETSIZE, 32); }

	struct Dialog
	{
		QWidget* window = nullptr;
		QComboBox *themes = nullptr, *sizes = nullptr, *show = nullptr;
		QListWidget* styles = nullptr;
		QAbstractButton *save = nullptr, *cancel = nullptr, *preview = nullptr, *keepSize = nullptr;

		Dialog()
		{
			send(WM_COMMAND, IDM_LANGSTYLE_CONFIG_DLG);
			QTest::qWait(100);
			for (QDialog* dialog : nppMainWindow()->findChildren<QDialog*>())
				if (dialog->isVisible() && dialog->objectName() == QLatin1String("StylerDlg")) window = dialog;
			if (!window) return;
			themes = qobject_cast<QComboBox*>(nppFindControl(window, IDC_SWITCH2THEME_COMBO));
			sizes = qobject_cast<QComboBox*>(nppFindControl(window, IDC_FONTSIZE_COMBO));
			styles = qobject_cast<QListWidget*>(nppFindControl(window, IDC_STYLES_LIST));
			save = qobject_cast<QAbstractButton*>(nppFindControl(window, IDC_SAVECLOSE_BUTTON));
			cancel = qobject_cast<QAbstractButton*>(nppFindControl(window, IDCANCEL));
			show = window->findChild<QComboBox*>(QStringLiteral("themeFilterCombo"));
			preview = window->findChild<QAbstractButton*>(QStringLiteral("themePreviewCheck"));
			keepSize = window->findChild<QAbstractButton*>(QStringLiteral("keepFontSizeCheck"));
		}
		bool ok() const { return themes && sizes && styles && save && cancel && show && preview && keepSize; }
		void hover(int index) const
		{
			themes->view()->setCurrentIndex(themes->model()->index(index, 0));
			Q_EMIT themes->highlighted(index);
			QTest::qWait(150);
		}
		void close() const { themes->hidePopup(); QTest::qWait(50); }
		void pick(int index) const { themes->setCurrentIndex(index); Q_EMIT themes->activated(index); QTest::qWait(20); }
		void pickSize(const QString& text) const
		{
			const QList<QListWidgetItem*> found = styles->findItems(QStringLiteral("Default Style"), Qt::MatchExactly);
			if (!found.isEmpty()) styles->setCurrentItem(found.first());
			const int index = sizes->findText(text);
			sizes->setCurrentIndex(index);
			Q_EMIT sizes->activated(index);
		}
		bool shown(int index) const
		{
			return themes->model()->flags(themes->model()->index(index, 0)).testFlag(Qt::ItemIsEnabled)
				&& !qobject_cast<QListView*>(themes->view())->isRowHidden(index);
		}
	};

	QByteArray read(const QString& path)
	{
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
	}

	void previews()
	{
		Dialog d;
		NEED(d.ok());
		CHECK(d.preview->isChecked() && d.keepSize->isChecked() && d.show->currentIndex() == 0);
		const int zenburn = d.themes->findText(QStringLiteral("Zenburn"));
		const int unreadable = d.themes->findText(QStringLiteral("Unreadable"));
		const int current = d.themes->currentIndex();
		NEED(zenburn > 0 && unreadable > 0 && current != zenburn);
		const LRESULT oldBackground = background(), themeSize = size();
		NEED(oldBackground >= 0 && themeSize > 0 && themeSize != 18);

		// An unsaved size survives a preview and is carried into it
		d.pickSize(QStringLiteral("18"));
		CHECK(size() == 18);
		d.themes->showPopup();
		d.hover(zenburn);
		const LRESULT zenburnBackground = background();
		CHECK(zenburnBackground != oldBackground);
		CHECK(size() == 18);
		CHECK(d.themes->currentIndex() == current);
		d.hover(unreadable); // says nothing, and shows the selected theme
		CHECK(background() == oldBackground);
		d.hover(zenburn);
		CHECK(background() == zenburnBackground);
		d.close();
		CHECK(background() == oldBackground);
		CHECK(size() == 18);
		d.cancel->click();
		CHECK(size() == themeSize);

		// Cancelling with the preview still showing
		d = Dialog();
		d.pickSize(QStringLiteral("18"));
		d.themes->showPopup();
		d.hover(zenburn);
		d.window->close();
		QTest::qWait(50);
		CHECK(!d.window->isVisible());
		CHECK(background() == oldBackground);
		CHECK(size() == themeSize);

		// The theme's own size
		d = Dialog();
		d.pickSize(QStringLiteral("18"));
		d.keepSize->click();
		d.themes->showPopup();
		d.hover(zenburn);
		CHECK(size() != 18);
		d.close();
		CHECK(size() == 18);
		d.keepSize->click();

		// Off
		d.preview->click();
		d.themes->showPopup();
		d.hover(zenburn);
		CHECK(background() == oldBackground);
		d.close();
		d.preview->click();
		d.cancel->click();
		CHECK(size() == themeSize);
	}

	void picks()
	{
		std::puts("picks");
		const LRESULT oldBackground = background(), themeSize = size();
		Dialog d;
		NEED(d.ok());
		const int zenburn = d.themes->findText(QStringLiteral("Zenburn"));
		const int current = d.themes->currentIndex();

		// Through the real list: preview, then Return
		d.themes->showPopup();
		d.hover(zenburn);
		QTest::keyClick(d.themes->view(), Qt::Key_Return);
		QTest::qWait(50);
		CHECK(d.themes->currentIndex() == zenburn);
		CHECK(background() != oldBackground);
		CHECK(size() == themeSize);
		CHECK(d.save->isEnabled());
		d.pick(current);
		CHECK(background() == oldBackground);
		d.cancel->click();
		CHECK(background() == oldBackground);
		CHECK(size() == themeSize);

		// Saving writes the kept size to the picked theme, and leaves the old one alone
		const QString folder = qEnvironmentVariable("THEMES_TEST_SETTINGS");
		const QByteArray stylers = read(folder + QStringLiteral("/stylers.xml"));
		NEED(!stylers.isEmpty());
		// Another size, saved first, so that Zenburn's own differs from it
		d = Dialog();
		d.pickSize(QStringLiteral("18"));
		d.save->click();
		CHECK(size() == 18);
		const QByteArray saved = read(folder + QStringLiteral("/stylers.xml"));
		CHECK(saved != stylers);
		d = Dialog();
		d.themes->showPopup();
		d.hover(zenburn);
		d.close();
		d.pick(zenburn);
		CHECK(size() == 18);
		CHECK(d.sizes->currentText() == QLatin1String("18"));
		// Another change in the dialog does not bring back the theme's own size
		auto* bold = qobject_cast<QAbstractButton*>(nppFindControl(d.window, IDC_BOLD_CHECK));
		NEED(bold && bold->isEnabled());
		const LRESULT wasBold = editor(SCI_STYLEGETBOLD, 32);
		bold->click();
		CHECK(editor(SCI_STYLEGETBOLD, 32) != wasBold);
		CHECK(size() == 18);
		d.save->click();
		QTest::qWait(50);
		CHECK(size() == 18);
		CHECK(read(folder + QStringLiteral("/stylers.xml")) == saved);
		const QByteArray theme = read(folder + QStringLiteral("/themes/Zenburn.xml"));
		const qsizetype at = theme.indexOf("name=\"Default Style\"");
		CHECK(at > 0 && theme.mid(at, 300).contains("fontSize=\"18\""));
		d = Dialog();
		d.pick(current);
		d.save->click();
		CHECK(background() == oldBackground);
	}

	void filters()
	{
		std::puts("filters");
		Dialog d;
		NEED(d.ok());
		const int dark = d.themes->findText(QStringLiteral("Zenburn"));
		const int light = d.themes->findText(QStringLiteral("Solarized-light"));
		const int unreadable = d.themes->findText(QStringLiteral("Unreadable"));
		const int current = d.themes->currentIndex(); // a light one
		NEED(dark > 0 && light > 0 && unreadable > 0);
		CHECK(d.shown(dark) && d.shown(light));
		d.show->setCurrentIndex(1);
		CHECK(d.shown(dark) && !d.shown(light) && d.shown(unreadable) && d.shown(current));
		// Keys and wheel on the closed list reach only what is shown, and the light theme left behind goes
		QTest::keyClick(d.themes, Qt::Key_End);
		CHECK(d.themes->currentIndex() != current && d.shown(d.themes->currentIndex()) && !d.shown(current));
		d.pick(d.themes->findText(QStringLiteral("Bespin")));
		for (int i = 0; i < 12; ++i) // not as far as the unreadable one, which would ask
		{
			const QPointF at(5, 5);
			QWheelEvent wheel(at, d.themes->mapToGlobal(at), {}, QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
			QApplication::sendEvent(d.themes, &wheel);
			CHECK(d.shown(d.themes->currentIndex()));
			CHECK(d.themes->currentIndex() != light);
		}
		CHECK(d.themes->currentIndex() > d.themes->findText(QStringLiteral("Hello Kitty")));
		d.cancel->click();
		CHECK(d.themes->currentIndex() == current && d.shown(current));
		CHECK(read(qEnvironmentVariable("THEMES_TEST_SETTINGS") + QStringLiteral("/alexandrite.ini")).contains("show=dark"));
		d = Dialog();
		d.show->setCurrentIndex(2);
		CHECK(!d.shown(dark) && d.shown(light));
		d.show->setCurrentIndex(0);
		CHECK(d.shown(dark) && d.shown(light));
		d.cancel->click();
	}

	void start()
	{
		std::setvbuf(stdout, nullptr, _IONBF, 0);
		// No question is expected; one would wait forever
		auto* boxes = new QTimer(qApp);
		QObject::connect(boxes, &QTimer::timeout, []()
		{
			if (auto* box = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
			{
				++failures;
				QString text;
				for (QLabel* label : box->findChildren<QLabel*>()) text += label->text() + u' ';
				std::printf("FAIL  unexpected question: %s\n", qPrintable(text));
				box->reject();
			}
		});
		boxes->start(100);
		QTimer::singleShot(1500, qApp, []()
		{
			previews();
			picks();
			filters();
			std::printf(failures ? "%d checks failed\n" : "all theme checks passed\n", failures);
			std::fflush(stdout);
			_exit(failures ? 1 : 0);
		});
	}
}
Q_COREAPP_STARTUP_FUNCTION(start)

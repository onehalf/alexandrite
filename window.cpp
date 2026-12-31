// SPDX-License-Identifier: GPL-3.0-or-later
#include "window.h"
#include "npp.h"
#include "picker.h"
#include "toolbar.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace
{
	constexpr char iconsKey[] = "Sizes/toolbarIcons";
	constexpr char tabFontKey[] = "Sizes/tabFontPercent";
	constexpr char tabWidthKey[] = "Sizes/tabWidth";
	constexpr char menuFontKey[] = "Sizes/menuFont";
	constexpr char wheelKey[] = "Sizes/wheelLines";
	constexpr char hiddenKey[] = "Toolbar/hidden";
	constexpr char addedKey[] = "Toolbar/added";
	constexpr char gemKey[] = "Toolbar/showGem";
	constexpr char rightClickKey[] = "Tabs/rightClickSelects";
	constexpr char themePreviewKey[] = "ThemeList/livePreview";
	constexpr char keepSizeKey[] = "ThemeList/keepFontSize";
	constexpr char fontPreviewKey[] = "FontList/livePreview";
	constexpr char monospacedKey[] = "FontList/monospacedOnly";

	// Everything that the window can change, and so what Undo Changes and Restore Defaults are about
	constexpr const char* allKeys[] = { iconsKey, tabFontKey, tabWidthKey, menuFontKey, wheelKey, hiddenKey, addedKey, gemKey, rightClickKey, modifiedColourKey, modifiedPlaceKey, rowButtonsKey, boxOutlineKey,
		themePreviewKey, keepSizeKey, fontPreviewKey, monospacedKey };

	// As large as what is in it, if the screen allows
	class ListArea final : public QScrollArea
	{
	public:
		explicit ListArea(QWidget* content)
		{
			setFrameShape(QFrame::NoFrame);
			setWidgetResizable(true);
			setWidget(content);
			viewport()->setAutoFillBackground(false);
			content->setAutoFillBackground(false);
		}
		QSize sizeHint() const override { return widget()->sizeHint() + QSize(verticalScrollBar()->sizeHint().width(), 0); }
		QSize minimumSizeHint() const override { return sizeHint().boundedTo(QSize(320, 160)); }
	};

	// Two tabs of unsaved files, without and with a colour, because perhaps none is open
	class SampleTabs final : public QWidget
	{
	public:
		SampleTabs()
		{
			setMouseTracking(true);
			setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
		}
		QSize sizeHint() const override { return { 2 * sampleTabSize().width() + space, sampleTabSize().height() }; }

	protected:
		void paintEvent(QPaintEvent*) override
		{
			QPainter painter(this);
			paintSampleTab(&painter, tab(0), QStringLiteral("unsaved.txt"), {}, _over == 0);
			paintSampleTab(&painter, tab(1), QStringLiteral("colored.txt"), QColor(0xE0, 0x55, 0x55), _over == 1);
		}
		void mouseMoveEvent(QMouseEvent* event) override
		{
			const QPoint position = event->position().toPoint();
			setOver(tab(0).contains(position) ? 0 : tab(1).contains(position) ? 1 : -1);
		}
		void leaveEvent(QEvent*) override { setOver(-1); }

	private:
		static constexpr int space = 8;
		static QRect tab(int index) { return QRect(QPoint(index * (sampleTabSize().width() + space), 0), sampleTabSize()); }
		void setOver(int index)
		{
			if (_over != index)
				update();
			_over = index;
		}
		int _over = -1;
	};

	constexpr int columns = 3;
	constexpr int rowSpacing = 2;
	constexpr int gap = 12;      // between the parts of a page
	constexpr int groupGap = 24; // above a heading on the second page: clearly more than between two rows
	constexpr int indent = 22;   // what belongs to a heading

	QFont bold(QFont font)
	{
		font.setWeight(QFont::DemiBold);
		return font;
	}

	QString headingOf(ToolbarTools::Group group)
	{
		switch (group)
		{
			case ToolbarTools::File: return QStringLiteral("File");
			case ToolbarTools::Search: return QStringLiteral("Search");
			case ToolbarTools::Edit: return QStringLiteral("Edit");
			case ToolbarTools::Macro: return QStringLiteral("Macro");
			case ToolbarTools::View: return QStringLiteral("View");
			case ToolbarTools::Panels: return QStringLiteral("Panels");
			case ToolbarTools::Plugins: return QStringLiteral("Plugins");
			case ToolbarTools::Added: break;
		}
		return QStringLiteral("Added");
	}

	// The same setting as a checkbox in the Style Configurator, which may be open too
	void setTwin(const char* name, bool isOn)
	{
		const QWidgetList widgets = QApplication::topLevelWidgets();
		for (const QWidget* widget : widgets)
		{
			if (auto* twin = widget->findChild<QCheckBox*>(QLatin1String(name)))
				twin->setChecked(isOn);
		}
	}
}

void SettingsWindow::open(QWidget* parent)
{
	static QPointer<SettingsWindow> window;
	if (!window)
	{
		window = new SettingsWindow(parent);
		window->show();
		window->fit(); // the sizes are right only once it is shown
		window->place();
	}
	window->raise();
	window->activateWindow();
}

SettingsWindow::SettingsWindow(QWidget* parent) : QDialog(parent), _before(values())
{
	setObjectName(QStringLiteral("alexandriteSettings"));
	setWindowTitle(QStringLiteral("Alexandrite"));
	setAttribute(Qt::WA_DeleteOnClose);
	setFont(dialogFont(font()));

	auto* pages = new QTabWidget;
	pages->addTab(toolbarPage(), QStringLiteral("Toolbar"));
	pages->addTab(new ListArea(textPage()), QStringLiteral("Tabs, Menus and Previews"));

	_defaults = new QPushButton(QStringLiteral("Restore Defaults"));
	_defaults->setToolTip(QStringLiteral("For everything in this window, the toolbar buttons too. Undo Changes brings your choices back."));
	_undo = new QPushButton(QStringLiteral("Undo Changes"));
	_undo->setToolTip(QStringLiteral("Back to how everything was when this window was opened"));
	auto* close = new QPushButton(QStringLiteral("Close"));
	for (QPushButton* button : { _defaults, _undo, close })
		button->setAutoDefault(false); // Enter belongs to the search field
	connect(_defaults, &QPushButton::clicked, this, [this]() { put({}); });
	connect(_undo, &QPushButton::clicked, this, [this]() { put(_before); });
	connect(close, &QPushButton::clicked, this, &QDialog::close);

	auto* footer = new QHBoxLayout;
	footer->addWidget(_defaults);
	footer->addWidget(_undo);
	footer->addStretch();
	footer->addWidget(close);

	auto* layout = new QVBoxLayout(this);
	layout->addWidget(pages);
	layout->addLayout(footer);

	if (ToolbarTools* tools = ToolbarTools::instance())
		connect(tools, &ToolbarTools::changed, this, [this]() { load(); });
	if (ToolbarTools* tools = ToolbarTools::instance())
	{
		connect(tools, &ToolbarTools::iconsChanged, this, [this, tools]()
		{
			for (const ToolbarTools::Button& button : tools->buttons())
			{
				if (QCheckBox* box = _buttonBoxes.value(button.key))
					box->setIcon(button.icon);
			}
		});
	}
	load();
	_search->setFocus();
}

void SettingsWindow::fit()
{
	const QWidget* on = parentWidget() ? parentWidget() : this;
	// Layouts remember sizes from before the list was filled in and the fonts were set. Not updateGeometry():
	// that does nothing on the page that has not been shown yet.
	const QList<QWidget*> inside = findChildren<QWidget*>();
	for (QWidget* widget : inside)
	{
		widget->ensurePolished();
		widget->updateGeometry();
	}
	const QList<QLayout*> layouts = findChildren<QLayout*>();
	for (QLayout* layout : layouts)
		layout->invalidate();
	// One column of number boxes
	int width = 0;
	for (const char* key : { tabWidthKey, tabFontKey, menuFontKey, wheelKey })
		width = qMax(width, _sizes[key].box->sizeHint().width());
	for (const char* key : { tabWidthKey, tabFontKey, menuFontKey, wheelKey })
		_sizes[key].box->setMinimumWidth(width);
	// The slider and the search field start at the same place
	const int labels = qMax(_iconLabel->sizeHint().width(), _addLabel->sizeHint().width());
	_iconLabel->setMinimumWidth(labels);
	_addLabel->setMinimumWidth(labels);
	const QSize room = on->screen()->availableGeometry().size() - QSize(40, 80);
	resize(sizeHint().boundedTo(room).expandedTo(size()));
}

// Below the toolbar and the tabs, so that the changes can be seen
void SettingsWindow::place()
{
	const QWidget* parent = parentWidget();
	if (!parent)
		return;
	const QRect screen = parent->screen()->availableGeometry();
	const QRect owner = parent->frameGeometry();
	const int top = owner.bottom() - height() - 48;
	const int belowTabs = parent->mapToGlobal(QPoint(0, 150)).y();
	QPoint corner(owner.center().x() - width() / 2, qMax(top, belowTabs));
	corner.setX(qBound(screen.left(), corner.x(), qMax(screen.left(), screen.right() - width())));
	corner.setY(qBound(screen.top(), corner.y(), qMax(screen.top(), screen.bottom() - frameGeometry().height())));
	move(corner);
}

QWidget* SettingsWindow::sizeRow(const char* key, int min, int max, const QString& suffix, const QString& name, QLabel* note)
{
	auto* row = new QWidget;
	auto* layout = new QHBoxLayout(row);
	layout->setContentsMargins(0, 0, 0, 0);
	auto* slider = new QSlider(Qt::Horizontal);
	slider->setRange(min, max);
	slider->setFixedWidth(220);
	slider->setAccessibleName(name);
	auto* box = new QSpinBox;
	box->setRange(min, max);
	box->setSuffix(suffix);
	box->setAccessibleName(name);
	box->setKeyboardTracking(false); // not while a number is half typed
	layout->addWidget(slider);
	layout->addWidget(box);
	if (note)
		layout->addWidget(note);
	layout->addStretch();
	connect(slider, &QSlider::valueChanged, box, &QSpinBox::setValue);
	connect(box, &QSpinBox::valueChanged, this, [this, key, slider](int value)
	{
		const QSignalBlocker silent(slider);
		slider->setValue(value);
		sizeChanged(key, value);
	});
	_sizes.insert(key, { slider, box });
	return row;
}

QCheckBox* SettingsWindow::option(const QString& text, const char* key, bool fallback, const char* twin)
{
	auto* box = new QCheckBox(text);
	connect(box, &QCheckBox::toggled, this, [this, key, twin](bool isOn)
	{
		if (_isLoading)
			return;
		setOption(key, isOn);
		if (twin)
			setTwin(twin, isOn);
		if (key == gemKey && ToolbarTools::instance())
			ToolbarTools::instance()->refresh();
		if (key == boxOutlineKey)
			applyBoxOutline();
		updateFooter();
	});
	_checks.insert(key, { box, fallback, twin });
	return box;
}

QWidget* SettingsWindow::toolbarPage()
{
	auto* page = new QWidget;
	auto* layout = new QVBoxLayout(page);
	layout->setSpacing(gap);

	auto* sizeLine = new QHBoxLayout;
	_iconLabel = new QLabel(QStringLiteral("Icon size"));
	sizeLine->addWidget(_iconLabel);
	sizeLine->addSpacing(gap);
	sizeLine->addWidget(sizeRow(iconsKey, Sizes::minIcons, Sizes::maxIcons, QStringLiteral(" px"), QStringLiteral("Icon size")), 1);
	layout->addLayout(sizeLine);
	_smallIcons = new QLabel(QStringLiteral("Notepad++ is set to small icons. For other sizes, choose a large set in Settings > Preferences > Toolbar."));
	_smallIcons->setWordWrap(true);
	layout->addWidget(_smallIcons);

	// With many plugins the list can be longer than the screen
	_buttonArea = new QWidget;
	_buttonGrid = new QGridLayout(_buttonArea);
	_buttonGrid->setContentsMargins(0, 0, 0, 0);
	_buttonGrid->setHorizontalSpacing(24);
	layout->addWidget(new ListArea(_buttonArea), 1);

	auto* addLine = new QHBoxLayout;
	_search = new QLineEdit;
	_search->setPlaceholderText(QStringLiteral("Type part of a menu command, macro or Run entry"));
	_search->setClearButtonEnabled(true);
	_addLabel = new QLabel(QStringLiteral("&Add a button"));
	_addLabel->setBuddy(_search);
	addLine->addWidget(_addLabel);
	addLine->addSpacing(gap);
	addLine->addWidget(_search, 1);
	layout->addLayout(addLine);

	// In the field, so that nothing moves when it appears
	_searchNote = new QLabel;
	_searchNote->setObjectName(QStringLiteral("searchNote"));
	_searchNote->setAttribute(Qt::WA_TransparentForMouseEvents);
	_searchNote->setForegroundRole(QPalette::WindowText); // in a field it would be the colour of typed text
	_searchNote->hide();
	auto* inField = new QHBoxLayout(_search);
	inField->setContentsMargins(0, 0, 2 * gap + 4, 0); // left of the button that clears the field
	inField->addStretch();
	inField->addWidget(_searchNote);
	connect(_search, &QLineEdit::textChanged, this, &SettingsWindow::showSearchNote);

	auto* completer = new QCompleter(new QStandardItemModel(_search), _search);
	completer->setFilterMode(Qt::MatchContains);
	completer->setCaseSensitivity(Qt::CaseInsensitive);
	completer->setMaxVisibleItems(12);
	completer->popup()->setFont(font());
	if (auto* list = qobject_cast<QFrame*>(completer->popup())) // it lies on a window of nearly its own colour
		list->setFrameStyle(QFrame::Box | QFrame::Plain);
	_search->setCompleter(completer);
	connect(completer, qOverload<const QModelIndex&>(&QCompleter::activated), this, &SettingsWindow::addFound);
	connect(_search, &QLineEdit::returnPressed, this, [this, completer]()
	{
		// Enter without going down the list takes the first one
		if (_search->text().isEmpty() || completer->popup()->currentIndex().isValid() || completer->completionCount() == 0)
			return;
		completer->popup()->hide();
		addFound(completer->completionModel()->index(0, 0));
	});

	layout->addWidget(option(QStringLiteral("Show the gem at the end of the toolbar (Ctrl+Alt+A also opens this window)"), gemKey, true));
	return page;
}

QWidget* SettingsWindow::textPage()
{
	auto* page = new QWidget;
	auto* form = new QFormLayout(page);
	form->setHorizontalSpacing(gap);
	form->setLabelAlignment(Qt::AlignLeft);
	const auto heading = [&](const QString& text)
	{
		auto* label = new QLabel(text);
		label->setFont(bold(font()));
		label->setContentsMargins(0, form->rowCount() > 0 ? groupGap - form->verticalSpacing() : 0, 0, 0);
		form->addRow(label);
	};
	// What belongs to a heading is indented
	const auto row = [&](const QString& text, auto* field)
	{
		auto* label = new QLabel(text);
		label->setContentsMargins(indent, 0, 0, 0);
		form->addRow(label, field);
	};
	const auto indented = [&]()
	{
		auto* rows = new QVBoxLayout;
		rows->setContentsMargins(indent, 0, 0, 0);
		rows->setSpacing(rowSpacing);
		form->addRow(rows);
		return rows;
	};

	heading(QStringLiteral("Document tabs"));
	row(QStringLiteral("Width"), sizeRow(tabWidthKey, Sizes::minTabWidth, Sizes::maxTabWidth, QStringLiteral(" px"), QStringLiteral("Tab width")));
	_tabPoints = new QLabel;
	_tabPoints->setToolTip(QStringLiteral("In percent of Settings > Preferences > General > Dialog Font"));
	row(QStringLiteral("Text size"), sizeRow(tabFontKey, Sizes::minTabFont, Sizes::maxTabFont, QStringLiteral(" %"), QStringLiteral("Tab text size"), _tabPoints));
	_modified = new QPushButton;
	_modified->setObjectName(QStringLiteral("modifiedColour"));
	_modified->setAccessibleName(QStringLiteral("Color of the square of unsaved files"));
	_modified->setToolTip(QStringLiteral("The small square on the tab of an unsaved file. The name keeps its color.\nDefault is an orange that suits the theme."));
	_modified->setAutoDefault(false);
	_modified->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	connect(_modified, &QPushButton::clicked, this, [this]()
	{
		const std::optional<QColor> picked = pickColour(this, modifiedColour(), QStringLiteral("&Default"));
		if (!picked)
			return;
		setOption(modifiedColourKey, picked->isValid() ? QVariant(picked->name()) : QVariant());
		applyModified();
		showModified();
		updateFooter();
	});
	_place = new QComboBox;
	_place->setObjectName(QStringLiteral("modifiedPlace"));
	_place->installEventFilter(this);
	_place->setAccessibleName(QStringLiteral("Place of the square of unsaved files"));
	_place->setToolTip(QStringLiteral("Where the square is on the tab.\nIn place of the X: the X comes back when you point at the tab."));
	for (const SquarePlaceName& name : squarePlaces)
		_place->addItem(QLatin1String(name.text), QLatin1String(name.key));
	connect(_place, &QComboBox::currentIndexChanged, this, [this](int index)
	{
		if (_isLoading)
			return;
		setOption(modifiedPlaceKey, index == 0 ? QVariant() : _place->itemData(index)); // the first is the default
		applyModified();
		updateFooter();
	});
	auto* unsaved = new QHBoxLayout;
	unsaved->setSpacing(gap / 2);
	unsaved->addWidget(_modified);
	unsaved->addWidget(_place);
	unsaved->addStretch();
	row(QStringLiteral("Unsaved files"), unsaved);
	_sample = new SampleTabs;
	_sample->setObjectName(QStringLiteral("sampleTabs"));
	row(QString(), _sample);
	_rowButtons = new QComboBox;
	_rowButtons->setObjectName(QStringLiteral("rowButtonsPlace"));
	_rowButtons->installEventFilter(this);
	_rowButtons->setAccessibleName(QStringLiteral("Place of the New, Open documents and Close buttons"));
	_rowButtons->setToolTip(QStringLiteral("New file, list of open documents, and close.\nNext to the tabs, each of two views has its own."));
	_rowButtons->addItem(QStringLiteral("Right of the tabs"));
	_rowButtons->addItem(QStringLiteral("Menu bar"), QLatin1String(inMenuBar));
	connect(_rowButtons, &QComboBox::currentIndexChanged, this, [this](int index)
	{
		if (_isLoading)
			return;
		setOption(rowButtonsKey, _rowButtons->itemData(index)); // the first has none, as it is the default
		applyRowButtons();
		updateFooter();
	});
	_rowButtonsNote = new QLabel;
	auto* rowButtons = new QHBoxLayout;
	rowButtons->setSpacing(gap / 2);
	rowButtons->addWidget(_rowButtons);
	rowButtons->addWidget(_rowButtonsNote);
	rowButtons->addStretch();
	row(QStringLiteral("\uFF0B \u25BC \u2715 buttons"), rowButtons);
	indented()->addWidget(option(QStringLiteral("Right-clicking a tab also switches to it"), rightClickKey, false));

	heading(QStringLiteral("Menus, mouse wheel and dialogs"));
	auto* menuFont = new QSpinBox;
	menuFont->setRange(Sizes::minMenuFont - 1, Sizes::maxMenuFont);
	menuFont->setAccessibleName(QStringLiteral("Menu text size"));
	menuFont->setSpecialValueText(QStringLiteral("Default"));
	menuFont->setSuffix(QStringLiteral(" pt"));
	menuFont->setKeyboardTracking(false);
	connect(menuFont, &QSpinBox::valueChanged, this, [this](int value) { sizeChanged(menuFontKey, value < Sizes::minMenuFont ? 0 : value); });
	_sizes.insert(menuFontKey, { nullptr, menuFont });
	row(QStringLiteral("Menu text size"), menuFont);
	menuFont->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	auto* wheel = new QSpinBox;
	wheel->setRange(Sizes::minWheel - 1, Sizes::maxWheel);
	wheel->setAccessibleName(QStringLiteral("Lines per wheel step"));
	wheel->setToolTip(QStringLiteral("In the text and in lists.\nAt a scale of 125%, multiples of 4 scroll the text faster: only the new lines have to be drawn.\nAt 150% these are the multiples of 2."));
	wheel->setSpecialValueText(QStringLiteral("Default"));
	wheel->setKeyboardTracking(false);
	connect(wheel, &QSpinBox::valueChanged, this, [this](int value) { sizeChanged(wheelKey, value); });
	_sizes.insert(wheelKey, { nullptr, wheel });
	row(QStringLiteral("Lines per wheel step"), wheel);
	wheel->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

	QCheckBox* outline = option(QStringLiteral("Outline checkboxes and round buttons in dialogs"), boxOutlineKey, true);
	outline->setToolTip(QStringLiteral("In Preferences, Find and the other dialogs of Notepad++.\nWithout it, empty ones are hard to see on a dark window."));
	indented()->addWidget(outline);

	heading(QStringLiteral("Style Configurator"));
	QVBoxLayout* previews = indented(); // as close together as the buttons on the first page
	previews->addWidget(option(QStringLiteral("Preview fonts while pointing at the font list"), fontPreviewKey, true, "fontPreviewCheck"));
	previews->addWidget(option(QStringLiteral("List monospaced fonts only"), monospacedKey, true, "monospacedCheck"));
	if (hasThemeTools())
	{
		previews->addWidget(option(QStringLiteral("Preview themes while pointing at the theme list"), themePreviewKey, true, "themePreviewCheck"));
		previews->addWidget(option(QStringLiteral("Keep my font size when the theme changes"), keepSizeKey, true, "keepFontSizeCheck"));
	}
	return page;
}

void SettingsWindow::load()
{
	_isLoading = true;
	const Sizes now = Sizes::read();
	const auto show = [this](const char* key, int value)
	{
		const SizeControl& control = _sizes[key];
		const QSignalBlocker silentBox(control.box);
		control.box->setValue(value);
		if (control.slider)
		{
			const QSignalBlocker silentSlider(control.slider);
			control.slider->setValue(value);
		}
	};
	show(iconsKey, now.toolbarIcons);
	show(tabWidthKey, now.tabWidth);
	show(tabFontKey, now.tabFontPercent);
	show(menuFontKey, now.menuFont);
	show(wheelKey, now.wheelLines);
	for (auto check = _checks.cbegin(); check != _checks.cend(); ++check)
		check->box->setChecked(::option(check.key().constData(), check->fallback).toBool());

	showModified();
	showRowButtons();

	// Again at each load, as the theme can have changed
	showHintClearly(_search);
	const auto mixed = [this](QPalette::ColorRole back, float part)
	{
		const QColor a = _search->palette().color(back), b = _search->palette().color(QPalette::Text);
		return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * part, a.greenF() + (b.greenF() - a.greenF()) * part, a.blueF() + (b.blueF() - a.blueF()) * part);
	};
	QPalette note, edge;
	note.setColor(QPalette::WindowText, mixed(QPalette::Base, 0.7f));
	_searchNote->setPalette(note);
	edge.setColor(QPalette::WindowText, mixed(QPalette::Window, 0.45f)); // like the checkboxes
	_search->completer()->popup()->setPalette(edge);

	const bool isLarge = hasLargeIcons();
	_smallIcons->setVisible(!isLarge);
	_sizes[iconsKey].slider->setEnabled(isLarge);
	_sizes[iconsKey].box->setEnabled(isLarge);
	loadButtons();
	loadCommands();
	_isLoading = false;
	updateFooter();
}

void SettingsWindow::loadButtons()
{
	const ToolbarTools* tools = ToolbarTools::instance();
	const QList<ToolbarTools::Button> buttons = tools ? tools->buttons() : QList<ToolbarTools::Button>();

	// The same buttons as before: only the marks change, and the keyboard focus stays where it is
	const bool isSame = buttons.size() == _buttonBoxes.size()
		&& std::all_of(buttons.begin(), buttons.end(), [this](const ToolbarTools::Button& b) { return _buttonBoxes.contains(b.key); });
	if (!isSame)
	{
		while (QLayoutItem* item = _buttonGrid->takeAt(0))
		{
			if (item->widget())
			{
				item->widget()->hide();
				item->widget()->deleteLater(); // this can be running because of a click on it
			}
			delete item;
		}
		_buttonBoxes.clear();

		const auto addGroup = [&](const QList<ToolbarTools::Group>& groups, QVBoxLayout* column)
		{
			for (const ToolbarTools::Group group : groups)
			{
				QList<QCheckBox*> boxes;
				QStringList keys;
				auto* section = new QVBoxLayout;
				section->setContentsMargins(indent, 0, 0, 0);
				section->setSpacing(rowSpacing);
				for (const ToolbarTools::Button& button : buttons)
				{
					if (button.group != group)
						continue;
					QString text = button.name;
					text.replace(QLatin1Char('&'), QStringLiteral("&&"));
					auto* box = new QCheckBox(text);
					box->setIcon(button.icon);
					box->setIconSize(QSize(16, 16));
					box->setProperty("key", button.key);
					if (group == ToolbarTools::Added)
						box->setToolTip(QStringLiteral("Untick to remove"));
					connect(box, &QCheckBox::toggled, this, [this, key = button.key](bool isOn)
					{
						if (!_isLoading && ToolbarTools::instance())
							ToolbarTools::instance()->setShown({ key }, isOn);
					});
					_buttonBoxes.insert(button.key, box);
					boxes.append(box);
					keys.append(button.key);
					section->addWidget(box);
				}
				if (boxes.isEmpty())
				{
					delete section;
					continue;
				}

				// The heading ticks and unticks all of its group
				auto* all = new QCheckBox(headingOf(group));
				all->setFont(bold(font()));
				all->setObjectName(QStringLiteral("group"));
				all->setProperty("keys", keys);
				connect(all, &QCheckBox::clicked, this, [this, all, keys]()
				{
					const bool isOn = all->checkState() != Qt::Unchecked;
					if (ToolbarTools::instance())
						ToolbarTools::instance()->setShown(keys, isOn);
				});
				if (column->count() > 0)
					column->addSpacing(gap);
				column->addWidget(all);
				column->addLayout(section);
			}
		};

		auto* content = new QWidget;
		auto* line = new QHBoxLayout(content);
		line->setContentsMargins(0, 0, 0, 0);
		line->setSpacing(24);
		using Tools = ToolbarTools;
		const QList<Tools::Group> layoutOf[columns] = { { Tools::File, Tools::Search, Tools::Added }, { Tools::Edit, Tools::Macro }, { Tools::View, Tools::Panels } };
		for (const QList<Tools::Group>& groups : layoutOf)
		{
			auto* column = new QVBoxLayout;
			column->setSpacing(rowSpacing);
			addGroup(groups, column);
			column->addStretch();
			line->addLayout(column, 1);
		}
		_buttonGrid->addWidget(content, 0, 0);

		// As long as the user makes it
		auto* more = new QWidget;
		auto* moreLayout = new QVBoxLayout(more);
		moreLayout->setContentsMargins(0, gap, 0, 0);
		moreLayout->setSpacing(rowSpacing);
		addGroup({ Tools::Plugins }, moreLayout);
		if (moreLayout->count() > 0)
			_buttonGrid->addWidget(more, 1, 0);
		else
			delete more;
		_buttonGrid->setRowStretch(2, 1);
		if (isVisible())
			QTimer::singleShot(0, this, &SettingsWindow::fit);
	}

	const bool wasLoading = _isLoading;
	_isLoading = true;
	for (const ToolbarTools::Button& button : buttons)
		_buttonBoxes[button.key]->setChecked(button.isShown);
	const QList<QCheckBox*> headings = _buttonArea->findChildren<QCheckBox*>(QStringLiteral("group"));
	for (QCheckBox* heading : headings)
	{
		const QStringList keys = heading->property("keys").toStringList();
		const auto shown = std::count_if(keys.begin(), keys.end(), [this](const QString& key) { return _buttonBoxes.contains(key) && _buttonBoxes[key]->isChecked(); });
		heading->setCheckState(shown == 0 ? Qt::Unchecked : shown == keys.size() ? Qt::Checked : Qt::PartiallyChecked);
		if (shown == 0 || shown == keys.size())
			heading->setTristate(false); // a click must not stop at "some"
	}
	_isLoading = wasLoading;
}

void SettingsWindow::loadCommands()
{
	auto* model = static_cast<QStandardItemModel*>(_search->completer()->model());
	model->clear();
	const ToolbarTools* tools = ToolbarTools::instance();
	const QList<ToolbarTools::Command> commands = tools ? tools->commands() : QList<ToolbarTools::Command>();
	for (const ToolbarTools::Command& command : commands)
	{
		if (_buttonBoxes.contains(command.key))
			continue;
		auto* item = new QStandardItem(command.menu.isEmpty() ? command.name : QStringLiteral("%1   (%2)").arg(command.name, command.menu));
		item->setData(command.key, Qt::UserRole);
		model->appendRow(item);
	}
	showSearchNote();
}

void SettingsWindow::showSearchNote()
{
	const QString text = _search->text();
	const auto* model = static_cast<QStandardItemModel*>(_search->completer()->model());
	QString note;
	if (!text.isEmpty() && model->findItems(text, Qt::MatchContains).isEmpty())
	{
		const bool isListed = std::any_of(_buttonBoxes.cbegin(), _buttonBoxes.cend(), [&](const QCheckBox* box)
		{
			QString name = box->text();
			return name.replace(QStringLiteral("&&"), QStringLiteral("&")).contains(text, Qt::CaseInsensitive);
		});
		note = isListed ? QStringLiteral("Already in the list above") : QStringLiteral("No command with this text");
	}
	_searchNote->setText(note);
	_searchNote->setVisible(!note.isEmpty());
	_search->setTextMargins(0, 0, note.isEmpty() ? 0 : _searchNote->sizeHint().width() + gap, 0); // long text ends before it
}

void SettingsWindow::addFound(const QModelIndex& index)
{
	const QString key = index.data(Qt::UserRole).toString();
	if (key.isEmpty())
		return;
	// Later, because Qt still writes the chosen line into the field after this
	QTimer::singleShot(0, this, [this, key]()
	{
		_search->clear();
		if (ToolbarTools::instance())
			ToolbarTools::instance()->addCommand(key);
	});
}

void SettingsWindow::sizeChanged(const char* key, int value)
{
	if (_isLoading)
		return;
	setOption(key, value);
	applySizes();
	updateFooter();
}

void SettingsWindow::showModified()
{
	const int side = _modified->style()->pixelMetric(QStyle::PM_ButtonIconSize);
	QPixmap swatch(side + 4, side); // with room before the text
	swatch.fill(Qt::transparent);
	QPainter(&swatch).fillRect(0, 0, side, side, modifiedColour());
	_modified->setIconSize(swatch.size());
	_modified->setIcon(swatch);
	_modified->setText(::option(modifiedColourKey).isValid() ? modifiedColour().name().toUpper() : QStringLiteral("Default"));
	for (int i = 0; i < _place->count(); ++i)
	{
		if (squarePlaces[i].place == modifiedPlace())
			_place->setCurrentIndex(i);
	}
}

void SettingsWindow::showRowButtons()
{
	_rowButtons->setCurrentIndex(qMax(0, _rowButtons->findData(::option(rowButtonsKey))));
	QString note;
	switch (rowButtonsState())
	{
		case RowButtonsState::free: break;
		case RowButtonsState::verticalTabs: note = QStringLiteral("In the menu bar while the tabs are vertical"); break;
		case RowButtonsState::hiddenTabs: note = QStringLiteral("In the menu bar while the tabs are hidden"); break;
		case RowButtonsState::removed: note = QStringLiteral("Hidden in Settings > Preferences > General"); break;
	}
	_rowButtons->setEnabled(note.isEmpty());
	_rowButtonsNote->setText(note);
	_rowButtonsNote->setVisible(!note.isEmpty());
}

void SettingsWindow::updateFooter()
{
	const QFont font = tabFont(QApplication::font(), Sizes::read().tabFontPercent);
	_tabPoints->setText(QStringLiteral("%1 pt").arg(font.pointSizeF()));
	_sample->updateGeometry(); // the width and the text size are theirs too
	_sample->update();
	const Values now = values();
	_undo->setEnabled(now != _before);
	_defaults->setEnabled(!now.isEmpty());
}

SettingsWindow::Values SettingsWindow::values()
{
	Values found;
	for (const char* key : allKeys)
	{
		const QVariant value = ::option(key);
		if (!value.isValid())
			continue;
		// The file has only text; what was just set still has its type
		found.insert(key, key == hiddenKey || key == addedKey ? QVariant(value.toStringList()) : QVariant(value.toString()));
	}
	return found;
}

void SettingsWindow::put(const Values& values)
{
	const auto write = [&values]()
	{
		for (const char* key : allKeys)
			setOption(key, values.value(key));
	};
	write();
	for (auto check = _checks.cbegin(); check != _checks.cend(); ++check)
	{
		if (check->twin)
			setTwin(check->twin, ::option(check.key().constData(), check->fallback).toBool());
	}
	write(); // the Style Configurator has saved its own
	applySizes();
	applyModified();
	applyBoxOutline();
	applyRowButtons();
	if (ToolbarTools::instance())
		ToolbarTools::instance()->refresh(); // and this window follows
	else
		load();
}

static bool isPageKey(const QKeyEvent* key)
{
	return (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) && (key->modifiers() & Qt::ControlModifier);
}

// In Qt 6.4 a combo box keeps Ctrl+Tab, as if it were text to search for. Ignored here, the key goes on to the pages.
bool SettingsWindow::eventFilter(QObject* object, QEvent* event)
{
	if (event->type() == QEvent::KeyPress && isPageKey(static_cast<QKeyEvent*>(event)))
	{
		event->ignore();
		return true;
	}
	return QDialog::eventFilter(object, event);
}

// The Style Configurator or Preferences may have changed something meanwhile
bool SettingsWindow::event(QEvent* event)
{
	if (event->type() == QEvent::WindowActivate && _search)
		load();
	if (event->type() == QEvent::ShortcutOverride)
	{
		// Goes through the pages here. Otherwise Notepad++ takes it and switches the document behind this window.
		if (isPageKey(static_cast<QKeyEvent*>(event)))
		{
			event->accept();
			return true;
		}
	}
	return QDialog::event(event);
}

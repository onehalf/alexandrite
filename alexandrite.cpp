// SPDX-License-Identifier: GPL-3.0-or-later
// Qt style plugin: Fusion, but Notepad++'s document tabs look like CudaText's (theme "ebony").
// The settings window is in window.cpp and the toolbar buttons are in toolbar.cpp. Loaded by QT_STYLE_OVERRIDE=alexandrite and QT_PLUGIN_PATH; needs no change in Notepad++.
// Shapes follow CudaText's attabs.pas. The colours come from the background of the editor, in the steps that
// ebony.cuda-theme-ui has from its own (#202020), so that theme gives exactly CudaText's tabs.

#include "npp.h"
#include "picker.h"
#include "toolbar.h"

#include <QApplication>
#include <QBoxLayout>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHash>
#include <QHoverEvent>
#include <QContextMenuEvent>
#include <QDialog>
#include <QMenu>
#include <QPointer>
#include <QPointingDevice>
#include <QWheelEvent>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QListView>
#include <QMainWindow>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QProxyStyle>
#include <QScrollBar>
#include <QSettings>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QStyleOption>
#include <QStylePlugin>
#include <QTabBar>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QToolTip>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <typeinfo>

namespace
{
	// Logical pixels
	constexpr int defaultTabWidth = 170; // CudaText's; 212 device pixels at 120 dpi
	constexpr int tabHeight = 26;
	constexpr int padding = 6;
	constexpr int closeSize = 14;
	constexpr int closeInset = 3;   // from the edge of the X's square to the X itself
	constexpr int closeCentre = 9;  // from the right edge of the tab
	constexpr int iconSize = 14;
	constexpr int stripHeight = 4;
	constexpr int squareSize = 5;
	constexpr int squareRoom = squareSize + 4; // before a name
	constexpr int closeSquareSize = 7; // in place of the X, which is 8
	constexpr int rowButtonWidth = 24;

	const QColor cXBackOver(0xB2, 0x47, 0x47);
	const QColor cXBorderOver(0x5B, 0x24, 0x24);
	const QColor cXMarkOver(0xD0, 0xD0, 0xD0);

	// The document tabs only: docked panels and dialogs keep the normal style
	const QTabBar* docBar(const QWidget* widget)
	{
		const auto* bar = qobject_cast<const QTabBar*>(widget);
		if (!bar || !std::strstr(typeid(*bar).name(), "DocumentTabBar") || (bar->shape() != QTabBar::RoundedNorth && bar->shape() != QTabBar::RoundedWest))
			return nullptr;
		return bar;
	}

	// Preferences > Tab Bar > Vertical: a column to the left of the text. As in CudaText the names stay level.
	bool isColumn(const QTabBar* bar) { return bar->shape() == QTabBar::RoundedWest; }

	// Room at the left of a tab. In a column the strip with the tab's colour is there.
	int leftPadding(const QTabBar* bar) { return isColumn(bar) ? padding + stripHeight : padding; }

	// How far the tabs are scrolled
	int scrollOf(const QTabBar* bar) { return isColumn(bar) ? bar->tabRect(0).top() : bar->tabRect(0).left(); }

	// From Notepad_plus_msgs.h
	constexpr unsigned int NPPMSG = 0x0400 + 1000;
	constexpr unsigned int NPPM_ACTIVATEDOC = NPPMSG + 28;
	constexpr unsigned int NPPM_GETCURRENTVIEW = NPPMSG + 88;
	constexpr unsigned int NPPM_GETEDITORDEFAULTBACKGROUNDCOLOR = NPPMSG + 91;
	constexpr unsigned int NPPM_ISDARKMODEENABLED = NPPMSG + 107;

	QColor fromColorref(unsigned int c) { return QColor(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF); }

	qreal luminance(const QColor& c)
	{
		const auto linear = [](qreal v) { return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
		return 0.2126 * linear(c.redF()) + 0.7152 * linear(c.greenF()) + 0.0722 * linear(c.blueF());
	}

	qreal contrast(const QColor& a, const QColor& b)
	{
		const qreal la = luminance(a), lb = luminance(b);
		return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
	}

	struct Colours
	{
		QColor back, active, passive, over, borderActive, borderPassive, text, modified, x, arrowOver;

		explicit Colours(const QColor& editor) : active(editor)
		{
			const bool isDark = contrast(editor, Qt::white) >= contrast(editor, Qt::black);
			// Towards the text colour: lighter on a dark background and darker on a light one
			const auto step = [&](int by)
			{
				const int d = isDark ? by : -by;
				return QColor(qBound(0, editor.red() + d, 255), qBound(0, editor.green() + d, 255), qBound(0, editor.blue() + d, 255));
			};
			back = step(0x10);
			passive = step(0x18);
			over = step(0x26);
			borderActive = step(0x46);
			borderPassive = isDark ? step(0x05) : step(0x30); // a lighter line would not show between light tabs

			// Moves a colour towards white or black until it is readable on every tab
			const auto readable = [&](QColor c, qreal wanted)
			{
				const int end = isDark ? 255 : 0;
				for (int i = 0; i < 40 && std::min(contrast(c, active), contrast(c, passive)) < wanted; ++i)
				{
					const auto closer = [end](int v) { return v + (end - v) / 10 + (end > v ? 1 : end < v ? -1 : 0); };
					c = QColor(closer(c.red()), closer(c.green()), closer(c.blue()));
				}
				return c;
			};
			// Ebony itself has 4.1, 3.7 and 3.0. Dark text on a light tab needs more.
			text = readable(isDark ? QColor(0x99, 0x99, 0x99) : QColor(0x40, 0x40, 0x40), isDark ? 4.1 : 5.5);
			// On a middling background, enough for reading would leave it black, like the rest
			modified = readable(QColor(0xE5, 0x71, 0x24), isDark ? 3.7 : std::min(4.5, contrast(passive, Qt::black) / 2));
			x = readable(QColor(0x80, 0x80, 0x80), isDark ? 2.9 : 3.5);
			arrowOver = isDark ? QColor(0xD0, 0xD0, 0xD0) : QColor(0x20, 0x20, 0x20);
		}
	};

	// Asked at every painting, so a change of the theme shows at once
	const Colours& colours()
	{
		static Colours current(QColor(0x20, 0x20, 0x20));
		const QColor editor = fromColorref(static_cast<unsigned int>(askNpp(NPPM_GETEDITORDEFAULTBACKGROUNDCOLOR, 0, 0, 0x202020)));
		if (editor != current.active)
			current = Colours(editor);
		return current;
	}

	// What the user chose is shown as it is. Kept here because painting asks for it. Invalid if nothing was chosen.
	QColor& chosenModifiedColour()
	{
		static QColor chosen = QColor::fromString(option(modifiedColourKey).toString());
		return chosen;
	}

	bool& hasBoxOutline()
	{
		static bool isOn = option(boxOutlineKey, true).toBool();
		return isOn;
	}

	SquarePlace readPlace()
	{
		const QString key = option(modifiedPlaceKey).toString();
		for (const SquarePlaceName& name : squarePlaces)
		{
			if (key == QLatin1String(name.key))
				return name.place;
		}
		return SquarePlace::topCentre;
	}

	SquarePlace& chosenPlace()
	{
		static SquarePlace chosen = readPlace();
		return chosen;
	}

	// Notepad++ tints the whole tab after the style has painted it. This leaves that out: the strip shows the colour.
	struct PlainTabBar : QTabBar
	{
		static void paint(QTabBar* bar, QPaintEvent* event) { static_cast<PlainTabBar*>(bar)->QTabBar::paintEvent(event); }
		static void wheel(QTabBar* bar, QWheelEvent* event) { static_cast<PlainTabBar*>(bar)->QTabBar::wheelEvent(event); }
	};

	// The tab whose menu is open, if that is not the active one
	constexpr char menuTabProperty[] = "alexandriteMenuTab";

	// Opens the menu of an inactive tab without showing its document. Notepad++ fills that menu in for the current document
	// and its commands work on the current document. So the clicked one does become current, but only while the menu is
	// being filled in and while a command runs, and the window is not repainted meanwhile.
	class TabMenu final : public QObject
	{
	public:
		static bool isWanted()
		{
			const QString file = settingsFile(QStringLiteral("alexandrite.ini"));
			return !file.isEmpty() && !QSettings(file, QSettings::IniFormat).value(QStringLiteral("Tabs/rightClickSelects"), false).toBool();
		}

		static bool isOpen() { return _isOpen; }

		static void open(QTabBar* bar, int tab, QContextMenuEvent* event)
		{
			_isOpen = true;
			{
				TabMenu menu(bar, tab);
				menu.toClicked();
				qApp->installEventFilter(&menu);
				QCoreApplication::sendEvent(bar, event); // returns when the menu is closed and its command is done
				qApp->removeEventFilter(&menu);
				menu.toOriginal();
				if (menu._bar)
				{
					menu._bar->setProperty(menuTabProperty, QVariant());
					menu._bar->update();
				}
			}
			_isOpen = false;
		}

		bool eventFilter(QObject* object, QEvent* event) override
		{
			if (event->type() == QEvent::Show && !_menu && qobject_cast<QMenu*>(object))
			{
				_menu = object;
				toOriginal();
				if (_bar)
				{
					_bar->setProperty(menuTabProperty, indexOf(_bar, _clicked));
					_bar->update();
				}
			}
			else if (event->type() == QEvent::Hide && object == _menu && !_isClosed) // Qt runs the command after this
			{
				_isClosed = true;
				toClicked();
			}
			else if (event->type() == QEvent::Show && _isClosed && qobject_cast<QDialog*>(object))
				thaw(); // a question about the clicked document: let it be seen
			return false;
		}

	private:
		struct View
		{
			QPointer<QTabBar> bar;
			void* document = nullptr;
			int scroll = 0;
		};

		TabMenu(QTabBar* bar, int tab) : _window(bar->window()), _bar(bar), _clicked(documentAt(bar, tab))
		{
			_view = static_cast<int>(askNpp(NPPM_GETCURRENTVIEW, 0, 0, 0));
			for (int i = 0; i < 2; ++i)
			{
				_views[i].bar = barOfView(_window, i);
				if (_views[i].bar)
					_views[i].document = documentAt(_views[i].bar, _views[i].bar->currentIndex());
			}
		}
		~TabMenu() override { thaw(); }

		// Notepad++ keeps the document of each tab in its data
		static void* documentAt(const QTabBar* bar, int tab) { return bar->tabData(tab).value<void*>(); }

		static int indexOf(const QTabBar* bar, const void* document)
		{
			for (int i = 0; document && i < bar->count(); ++i)
			{
				if (documentAt(bar, i) == document)
					return i;
			}
			return -1;
		}

		void toClicked()
		{
			const int tab = _bar ? indexOf(_bar, _clicked) : -1;
			if (tab < 0)
				return;
			freeze();
			for (View& view : _views)
			{
				if (view.bar)
					view.scroll = scrollOf(view.bar);
			}
			activate(_bar->objectName() == QLatin1String("subTabBar") ? 1 : 0, tab);
			restoreScroll();
		}

		// A document that the command has closed or moved to the other view is not brought back
		void toOriginal()
		{
			for (const int i : { 1 - _view, _view }) // the view that had the focus last
			{
				const View& view = _views[i];
				const int tab = view.bar && view.bar->isVisibleTo(_window) ? indexOf(view.bar, view.document) : -1;
				if (tab >= 0 && (tab != view.bar->currentIndex() || i == _view))
					activate(i, tab);
			}
			restoreScroll();
			thaw();
		}

		static void activate(int view, int tab) { askNpp(NPPM_ACTIVATEDOC, view, tab, 0); }

		// Qt scrolls the bar to the tab that it activates. A touch pad's wheel event is the public way to an exact position.
		void restoreScroll()
		{
			static const QPointingDevice device(QStringLiteral("alexandrite"), 1, QInputDevice::DeviceType::TouchPad, QPointingDevice::PointerType::Finger,
				QInputDevice::Capability::Position | QInputDevice::Capability::Scroll | QInputDevice::Capability::PixelScroll, 1, 0);
			for (const View& view : _views)
			{
				if (!view.bar || view.bar->count() == 0)
					continue;
				const int by = view.scroll - scrollOf(view.bar);
				if (by == 0)
					continue;
				const QPoint delta = isColumn(view.bar) ? QPoint(0, by) : QPoint(by, 0);
				QWheelEvent wheel(QPointF(1, 1), view.bar->mapToGlobal(QPointF(1, 1)), delta, delta, Qt::NoButton, Qt::NoModifier,
					Qt::NoScrollPhase, false, Qt::MouseEventNotSynthesized, &device);
				PlainTabBar::wheel(view.bar, &wheel);
			}
		}

		void freeze()
		{
			if (!_isFrozen && _window)
				_window->setUpdatesEnabled(false);
			_isFrozen = true;
		}
		void thaw()
		{
			if (_isFrozen && _window)
				_window->setUpdatesEnabled(true);
			_isFrozen = false;
		}

		static inline bool _isOpen = false;
		QPointer<QWidget> _window;
		QPointer<QTabBar> _bar;
		void* _clicked;
		View _views[2];
		int _view = 0;
		QPointer<QObject> _menu;
		bool _isClosed = false;
		bool _isFrozen = false;
	};

	// Style Configurator: "Live preview" and "Monospaced only" under the font name.
	// Notepad++ applies the current font of the box whenever the box says "activated", so a preview only has to do both.
	class FontChooser final : public QObject
	{
		Q_OBJECT
	public:
		static void addTo(QComboBox* combo)
		{
			const QWidget* group = combo->parentWidget();
			auto* grid = group ? qobject_cast<QGridLayout*>(group->layout()) : nullptr;
			auto* model = qobject_cast<QStandardItemModel*>(combo->model());
			auto* list = qobject_cast<QListView*>(combo->view());
			if (grid && model && list && !combo->findChild<FontChooser*>())
				new FontChooser(combo, grid, model, list);
		}

		bool eventFilter(QObject* object, QEvent* event) override
		{
			if (object == _popup && event->type() == QEvent::Show)
			{
				_before = _combo->currentIndex();
				_isPicked = false;
				_isAway = true; // until the mouse moves over the list
			}
			else if (object == _popup && event->type() == QEvent::Hide)
			{
				_delay.stop();
				// Qt closes the list first and only then tells what was picked
				QTimer::singleShot(0, this, [this]()
				{
					if (!_isPicked && !_popup->isVisible())
						apply(_before);
				});
			}
			else if (object == _popup && event->type() == QEvent::Leave)
				leave();
			else if (event->type() == QEvent::MouseMove && _popup->isVisible())
			{
				// An open list also gets the moves outside it
				const QPoint mouse = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
				if (!_popup->rect().contains(_popup->mapFromGlobal(mouse)))
					leave();
				else if (_isAway)
					enter(_list->indexAt(_list->viewport()->mapFromGlobal(mouse)));
			}
			return QObject::eventFilter(object, event);
		}

	private:
		// Outside the list the selected font is back, so moving in and out compares the two
		void leave()
		{
			if (_isAway || !_preview->isChecked() || !_popup->isVisible()) // Qt also tells it after a pick has closed the list
				return;
			_isAway = true;
			_delay.stop();
			apply(_before);
		}

		// The row may still be the highlighted one, and Qt then does not tell
		void enter(const QModelIndex& index)
		{
			if (!index.isValid() || !_preview->isChecked())
				return;
			_isAway = false;
			_next = index.row();
			_delay.start();
		}

		FontChooser(QComboBox* combo, QGridLayout* grid, QStandardItemModel* model, QListView* list)
			: QObject(combo), _combo(combo), _model(model), _list(list), _popup(list->window())
		{
			_preview = new QCheckBox(QStringLiteral("Live preview"), combo->parentWidget());
			_preview->setToolTip(QStringLiteral("Show each font in the editor while moving through the open list. Moving the mouse out of the list, or Esc, puts the old one back."));
			_preview->setObjectName(QStringLiteral("fontPreviewCheck"));
			_monospaced = new QCheckBox(QStringLiteral("Monospaced only"), combo->parentWidget());
			_monospaced->setObjectName(QStringLiteral("monospacedCheck"));
			auto* row = new QHBoxLayout;
			row->addWidget(_preview);
			row->addWidget(_monospaced);
			row->addStretch();
			grid->addLayout(row, grid->rowCount(), 1, 1, -1);

			const QSettings settings(settingsFile(fileName), QSettings::IniFormat);
			_preview->setChecked(settings.value(previewKey, true).toBool());
			_monospaced->setChecked(settings.value(monospacedKey, true).toBool());
			filter();

			_delay.setSingleShot(true);
			_delay.setInterval(60); // not every font that the mouse passes over
			connect(&_delay, &QTimer::timeout, this, [this]() { apply(_next); });
			connect(combo, &QComboBox::highlighted, this, [this](int index)
			{
				if (_isApplying || !_preview->isChecked() || !_popup->isVisible())
					return;
				_next = index;
				_delay.start();
			});
			connect(combo, &QComboBox::activated, this, [this]()
			{
				if (!_isApplying)
					_isPicked = true;
			});
			connect(_preview, &QCheckBox::toggled, this, [this]() { save(); });
			connect(_monospaced, &QCheckBox::toggled, this, [this]() { filter(); save(); });
			// Counting in rows, Qt gets it wrong when some are hidden, and the list jumps under the mouse
			list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
			_popup->installEventFilter(this);
			list->viewport()->installEventFilter(this);
		}

		void apply(int index)
		{
			if (index < 0 || index == _combo->currentIndex())
				return;
			// The open list follows the box. Put it back, or another font ends up under the mouse.
			const QPersistentModelIndex row = _list->currentIndex();
			const int scroll = _list->verticalScrollBar()->value();
			_isApplying = true;
			_combo->setCurrentIndex(index);
			emit _combo->activated(index);
			if (_popup->isVisible())
			{
				_list->setCurrentIndex(row);
				_list->verticalScrollBar()->setValue(scroll);
			}
			_isApplying = false;
		}

		// Hidden rows are also disabled, because the arrow keys and typing in the closed box skip only those.
		// The empty name (the font of the default style) always stays.
		void filter()
		{
			const bool isOn = _monospaced->isChecked();
			for (int i = 0; i < _model->rowCount(); ++i)
			{
				const QString family = _model->item(i)->text();
				const bool isShown = !isOn || family.isEmpty() || QFontDatabase::isFixedPitch(family);
				_model->item(i)->setEnabled(isShown);
				_list->setRowHidden(i, !isShown);
			}
		}

		void save() const
		{
			const QString file = settingsFile(fileName);
			if (file.isEmpty())
				return;
			QSettings settings(file, QSettings::IniFormat);
			settings.setValue(previewKey, _preview->isChecked());
			settings.setValue(monospacedKey, _monospaced->isChecked());
		}

		static constexpr QLatin1String fileName{ "alexandrite.ini" }; // Notepad++ rewrites its own config.ini
		static constexpr QLatin1String previewKey{ "FontList/livePreview" };
		static constexpr QLatin1String monospacedKey{ "FontList/monospacedOnly" };

		QComboBox* _combo;
		QStandardItemModel* _model;
		QListView* _list;
		QWidget* _popup;
		QCheckBox* _preview;
		QCheckBox* _monospaced;
		QTimer _delay;
		int _next = -1;
		int _before = -1;
		bool _isPicked = false;
		bool _isAway = true;
		bool _isApplying = false;
	};

	// Live preview, "Keep font size" and the dark/light filter of the theme list. They are in a library of their own
	// (themes.cpp), because that fits only one build of Notepad++, and the rest here has to work without it.
	QString themeLibrary()
	{
		Dl_info self;
		if (!dladdr(reinterpret_cast<void*>(&themeLibrary), &self))
			return {};
		const QString folder = QFileInfo(QString::fromLocal8Bit(self.dli_fname)).absolutePath();
		return QDir::cleanPath(folder + QStringLiteral("/../alexandrite-themes.so"));
	}

	void addThemeTools(QComboBox* combo)
	{
		const QString path = themeLibrary();
		if (path.isEmpty())
			return;
		void* library = dlopen(path.toLocal8Bit().constData(), RTLD_NOW | RTLD_LOCAL);
		if (!library)
			qWarning("alexandrite: %s", dlerror());
		using Add = bool(QComboBox*, const QString&);
		auto* add = library ? reinterpret_cast<Add*>(dlsym(library, "alexandriteAddThemeTools")) : nullptr;
		if (add && add(combo, settingsFile(QStringLiteral("alexandrite.ini"))))
			return;
		auto* row = combo->window()->findChild<QHBoxLayout*>(QStringLiteral("themeLayout"));
		if (row && row->indexOf(combo) >= 0)
			row->insertWidget(row->indexOf(combo) + 1, new QLabel(QStringLiteral("Theme preview is off: Alexandrite was built for another Notepad++"), combo->parentWidget()));
	}

	// In use now. Changed by the settings window.
	Sizes& sizes()
	{
		static Sizes current = Sizes::read();
		return current;
	}

	// Notepad++ has only 16 and 32. The size in the settings is used in place of 32.
	constexpr char largeIconsProperty[] = "alexandriteLargeIcons";

	bool isOwnIconSize = false;

	void applyIconSize(QToolBar* toolbar)
	{
		if (!toolbar->property(largeIconsProperty).toBool())
			return;
		isOwnIconSize = true;
		toolbar->setIconSize(QSize(sizes().toolbarIcons, sizes().toolbarIcons));
		isOwnIconSize = false;
	}

	// Notepad++ has set a size
	void adjustIconSize(QToolBar* toolbar)
	{
		if (isOwnIconSize)
			return;
		toolbar->setProperty(largeIconsProperty, toolbar->iconSize().width() > 16);
		applyIconSize(toolbar);
	}

	QToolBar* mainToolBar()
	{
		const QWidget* window = nppWindow();
		return window ? window->findChild<QToolBar*>(QStringLiteral("mainToolBar")) : nullptr;
	}

	// Menus and the menu bar have no font setting in Notepad++. Qt forgets these fonts whenever a style is set, which
	// Notepad++ does once more while it starts, so what counts is the font in use and not what was applied before.
	void applyMenuFont()
	{
		static QHash<QByteArray, QFont> originals;
		const int size = sizes().menuFont;
		for (const char* name : { "QMenuBar", "QMenu" })
		{
			if (!originals.contains(name))
				originals.insert(name, QApplication::font(name));
			QFont font = originals.value(name);
			if (size > 0)
				font.setPointSize(size);
			if (QApplication::font(name) != font)
				QApplication::setFont(font, name);
		}
	}

	// Qt has one number for the text and all lists
	void applyWheel()
	{
		static const int original = QApplication::wheelScrollLines();
		const int lines = sizes().wheelLines > 0 ? sizes().wheelLines : original;
		if (QApplication::wheelScrollLines() != lines)
			QApplication::setWheelScrollLines(lines);
	}

	// Qt leaves tooltips at 9 points, whatever the size of the dialogs. It forgets this font too.
	void applyTipFont()
	{
		const QFont font = dialogFont(QApplication::font());
		if (QToolTip::font() != font)
			QToolTip::setFont(font);
	}

	void applyTabFont(QTabBar* bar)
	{
		const QFont font = tabFont(QApplication::font(bar), sizes().tabFontPercent); // not the bar's, which Notepad++ changes for "Reduce"
		if (bar->font() != font)
			bar->setFont(font);
	}

	// Paints in device pixels, so that lines are one sharp pixel also at a scale of 1.25
	class DevicePixels
	{
	public:
		explicit DevicePixels(QPainter* painter) : _painter(painter), _toDevice(painter->deviceTransform())
		{
			_painter->save();
			_painter->setTransform(_toDevice.inverted(), true);
		}
		~DevicePixels() { _painter->restore(); }
		QRect map(const QRect& r) const
		{
			const QRectF m = _toDevice.mapRect(QRectF(r));
			return QRect(QPoint(qRound(m.left()), qRound(m.top())), QPoint(qRound(m.right()) - 1, qRound(m.bottom()) - 1));
		}
		qreal scale() const { return _toDevice.m11(); }

	private:
		QPainter* _painter;
		QTransform _toDevice;
	};

	enum class Status { saved, modified, other };

	QImage imageOf(const QIcon& icon)
	{
		return icon.pixmap(QSize(16, 16), 1.0).toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
	}

	// Notepad++ tells the state of a document only by the icon of its tab
	Status statusOf(const QIcon& icon)
	{
		static QHash<qint64, Status> known;
		if (icon.isNull())
			return Status::saved;
		const auto found = known.constFind(icon.cacheKey());
		if (found != known.constEnd())
			return *found;

		const QImage image = imageOf(icon);
		const auto isOneOf = [&image](std::initializer_list<const char*> names)
		{
			for (const char* name : names)
			{
				const QIcon candidate(QStringLiteral(":/npp/icons/") + QLatin1String(name));
				if (imageOf(candidate) == image)
					return true;
			}
			return false;
		};
		Status status = Status::other;
		if (isOneOf({ "dark/tabbar/unsaved.ico", "standard/tabbar/unsaved.ico", "standard/tabbar/unsaved_alt.ico" }))
			status = Status::modified;
		else if (isOneOf({ "dark/tabbar/empty.ico", "standard/tabbar/saved.ico", "standard/tabbar/saved_alt.ico" }))
			status = Status::saved;
		known.insert(icon.cacheKey(), status);
		return status;
	}

	void paintRowButton(QPainter* painter, const QRect& rect, char16_t sign, bool isOver);

	// The "+", "v" and "X" that Notepad++ has at the end of its menu bar, at the right end of the tabs instead. With two
	// views each has its own, which work on that view. Vertical or hidden tabs leave them in the menu bar.
	class RowButtons final : public QWidget
	{
	public:
		static constexpr char16_t newSign = 0xFF0B, listSign = 0x25BC, closeSign = 0x2715;

		static void sync()
		{
			const auto* window = qobject_cast<const QMainWindow*>(nppWindow());
			auto* menuBar = window ? window->findChild<QMenuBar*>() : nullptr;
			if (!menuBar)
				return;

			const QList<QAction*> entries = entriesOf(menuBar);
			bool isInRow = false;
			const QList<QTabBar*> bars = window->findChildren<QTabBar*>();
			for (QTabBar* bar : bars)
			{
				if (!docBar(bar))
					continue;
				const bool isWanted = isChosen() && !entries.isEmpty() && !isColumn(bar) && !bar->isHidden();
				RowButtons* buttons = of(bar);
				if (!buttons && isWanted)
					buttons = addTo(bar);
				if (!buttons)
					continue;
				buttons->fill(entries);
				buttons->setVisible(isWanted);
				isInRow = isInRow || (isWanted && bar->isVisibleTo(window));
			}
			for (QAction* entry : entries)
				entry->setVisible(!isInRow);
		}

		static bool& isChosen()
		{
			static bool isInRow = option(rowButtonsKey).toString() != QLatin1String(inMenuBar);
			return isInRow;
		}

		// Preferences can have removed them
		static QList<QAction*> entriesOf(const QMenuBar* menuBar)
		{
			QList<QAction*> entries;
			const QList<QAction*> actions = menuBar->actions();
			for (QAction* action : actions)
			{
				const QString text = action->text();
				if (text.size() == 1 && (text[0] == newSign || text[0] == listSign || text[0] == closeSign))
					entries.append(action);
			}
			return entries;
		}

		static void syncLater()
		{
			static QPointer<QTimer> timer;
			if (!timer)
			{
				timer = new QTimer(qApp);
				timer->setSingleShot(true);
				connect(timer, &QTimer::timeout, qApp, [] { sync(); });
			}
			timer->start(0);
		}

	private:
		class Button final : public QToolButton
		{
		public:
			Button(char16_t sign, QTabBar* bar, QWidget* parent) : QToolButton(parent), _sign(sign), _bar(bar)
			{
				const QString name = sign == newSign ? QStringLiteral("New") : sign == listSign ? QStringLiteral("Open documents") : QStringLiteral("Close");
				setObjectName(sign == newSign ? QStringLiteral("rowNew") : sign == listSign ? QStringLiteral("rowList") : QStringLiteral("rowClose"));
				setToolTip(name);
				setAccessibleName(name);
				setFocusPolicy(Qt::NoFocus);
				setContextMenuPolicy(Qt::PreventContextMenu);
				setPopupMode(QToolButton::InstantPopup);
				setAttribute(Qt::WA_Hover);
				setFixedWidth(rowButtonWidth);
				setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored); // as high as the tabs
				if (sign != listSign)
				{
					connect(this, &QToolButton::clicked, this, [this]()
					{
						activateView();
						askNpp(WM_COMMAND, _sign == newSign ? IDM_FILE_NEW : IDM_FILE_CLOSE, 0, 0);
					});
				}
			}
			char16_t sign() const { return _sign; }
			QSize sizeHint() const override { return { rowButtonWidth, 0 }; }
			QSize minimumSizeHint() const override { return sizeHint(); }

		protected:
			void mousePressEvent(QMouseEvent* event) override
			{
				if (_sign == listSign && event->button() == Qt::LeftButton)
					activateView(); // Notepad++ lists the documents of the current view
				QToolButton::mousePressEvent(event);
			}
			void paintEvent(QPaintEvent*) override
			{
				QPainter painter(this);
				paintRowButton(&painter, rect(), _sign, underMouse() || isDown());
			}

		private:
			static constexpr unsigned int WM_COMMAND = 0x0111;
			static constexpr int IDM_FILE_NEW = 41001;
			static constexpr int IDM_FILE_CLOSE = 41003;

			void activateView() const
			{
				const int view = _bar && _bar->objectName() == QLatin1String("subTabBar") ? 1 : 0;
				if (_bar && _bar->currentIndex() >= 0 && askNpp(NPPM_GETCURRENTVIEW, 0, 0, view) != view)
					askNpp(NPPM_ACTIVATEDOC, view, _bar->currentIndex(), 0);
			}

			char16_t _sign;
			QPointer<QTabBar> _bar;
		};

		static RowButtons* of(const QTabBar* bar)
		{
			return static_cast<RowButtons*>(bar->parentWidget()->findChild<QWidget*>(QLatin1String(rowName), Qt::FindDirectChildrenOnly));
		}

		// Notepad++ has the tabs and the text in a box. The tabs stay in it, but in a row with the buttons.
		static RowButtons* addTo(QTabBar* bar)
		{
			auto* box = qobject_cast<QBoxLayout*>(bar->parentWidget()->layout());
			const int index = box ? box->indexOf(bar) : -1;
			if (index < 0)
				return nullptr;
			auto* buttons = new RowButtons(bar);
			auto* row = new QHBoxLayout;
			row->setContentsMargins(0, 0, 0, 0);
			row->setSpacing(0);
			box->removeWidget(bar);
			row->addWidget(bar, 1);
			row->addWidget(buttons);
			box->insertLayout(index, row);
			return buttons;
		}

		explicit RowButtons(QTabBar* bar) : QWidget(bar->parentWidget())
		{
			setObjectName(QLatin1String(rowName));
			setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
			auto* layout = new QHBoxLayout(this);
			layout->setContentsMargins(0, 0, 0, 0);
			layout->setSpacing(0);
			for (const char16_t sign : { newSign, listSign, closeSign })
			{
				_buttons.append(new Button(sign, bar, this));
				layout->addWidget(_buttons.last());
			}
		}

		void fill(const QList<QAction*>& entries)
		{
			for (Button* button : std::as_const(_buttons))
			{
				const auto entry = std::find_if(entries.begin(), entries.end(), [button](const QAction* action) { return action->text()[0] == button->sign(); });
				button->setVisible(entry != entries.end());
				if (entry != entries.end() && (*entry)->menu() && button->menu() != (*entry)->menu())
					button->setMenu((*entry)->menu());
			}
		}

		static constexpr char rowName[] = "alexandriteRowButtons";
		QList<Button*> _buttons;
	};

	class AlexandriteStyle final : public QProxyStyle
	{
		Q_OBJECT
	public:
		AlexandriteStyle() : QProxyStyle(QStringLiteral("fusion")) {}

		using QProxyStyle::polish;
		void polish(QApplication* app) override
		{
			QProxyStyle::polish(app);
			applyMenuFont();
			applyTipFont();
			applyWheel();
		}

		void polish(QWidget* widget) override
		{
			QProxyStyle::polish(widget);
			auto* toolbar = qobject_cast<QToolBar*>(widget);
			if (toolbar && toolbar->objectName() == QLatin1String("mainToolBar"))
			{
				// Also when another icon set is chosen in Preferences
				connect(toolbar, &QToolBar::iconSizeChanged, this, [toolbar] { adjustIconSize(toolbar); });
				if (!toolbar->property(largeIconsProperty).isValid()) // a style is also put on again
					adjustIconSize(toolbar);
				ToolbarTools::addTo(toolbar);
			}
			auto* combo = qobject_cast<QComboBox*>(widget);
			if (combo && combo->objectName() == QLatin1String("fontCombo") && combo->window()->objectName() == QLatin1String("StylerDlg"))
				QTimer::singleShot(0, combo, [combo]() { FontChooser::addTo(combo); }); // not while Qt is still showing the dialog
			if (combo && combo->objectName() == QLatin1String("switch2themeCombo") && !combo->property("alexandriteThemes").toBool())
			{
				combo->setProperty("alexandriteThemes", true);
				QTimer::singleShot(0, combo, [combo]() { addThemeTools(combo); });
			}
			if (auto* menu = qobject_cast<QMenu*>(widget))
				connect(menu, &QMenu::aboutToShow, this, &AlexandriteStyle::prepareMenu, Qt::UniqueConnection);
			if (qobject_cast<QMenuBar*>(widget))
			{
				widget->installEventFilter(this);
				RowButtons::syncLater();
			}
			if (qobject_cast<QTabBar*>(widget))
			{
				widget->setAttribute(Qt::WA_Hover); // Fusion does not ask for it, and Qt then never tells which tab is under the mouse
				widget->installEventFilter(this);
				if (docBar(widget))
					applyTabFont(static_cast<QTabBar*>(widget));
			}
		}

		using QProxyStyle::unpolish;
		void unpolish(QWidget* widget) override
		{
			if (auto* toolbar = qobject_cast<QToolBar*>(widget))
				disconnect(toolbar, &QToolBar::iconSizeChanged, this, nullptr);
			if (auto* menu = qobject_cast<QMenu*>(widget))
				disconnect(menu, &QMenu::aboutToShow, this, nullptr);
			if (qobject_cast<QTabBar*>(widget) || qobject_cast<QMenuBar*>(widget))
				widget->removeEventFilter(this);
			QProxyStyle::unpolish(widget);
		}

		// Qt does not tell the bar that the mouse left it while a menu was open, so its tab would stay lit
		bool eventFilter(QObject* object, QEvent* event) override
		{
			if ((event->type() == QEvent::ActionAdded || event->type() == QEvent::ActionRemoved) && qobject_cast<QMenuBar*>(object))
				RowButtons::syncLater(); // Notepad++ fills its menu bar in again now and then
			// Turning the tabs upright and back tells only of the new size
			if ((event->type() == QEvent::Show || event->type() == QEvent::Hide || event->type() == QEvent::Resize) && docBar(qobject_cast<QWidget*>(object)))
				RowButtons::syncLater();
			if (event->type() == QEvent::Paint && docBar(qobject_cast<QWidget*>(object)))
			{
				PlainTabBar::paint(static_cast<QTabBar*>(object), static_cast<QPaintEvent*>(event));
				return true;
			}
			if (event->type() == QEvent::FontChange && docBar(qobject_cast<QWidget*>(object)))
				applyTabFont(static_cast<QTabBar*>(object));
			const bool isRightPress = event->type() == QEvent::MouseButtonPress && static_cast<QMouseEvent*>(event)->button() == Qt::RightButton;
			const bool isMouseMenu = event->type() == QEvent::ContextMenu && static_cast<QContextMenuEvent*>(event)->reason() == QContextMenuEvent::Mouse;
			if ((isRightPress || isMouseMenu) && !TabMenu::isOpen() && docBar(qobject_cast<QWidget*>(object)))
			{
				auto* bar = static_cast<QTabBar*>(object);
				const int tab = bar->tabAt(isRightPress ? static_cast<QMouseEvent*>(event)->position().toPoint() : static_cast<QContextMenuEvent*>(event)->pos());
				const bool isShown = tab == bar->currentIndex() && barOfView(bar->window(), static_cast<int>(askNpp(NPPM_GETCURRENTVIEW, 0, 0, 0))) == bar;
				if (tab >= 0 && !isShown && !TabMenu::isWanted())
					askNpp(NPPM_ACTIVATEDOC, bar->objectName() == QLatin1String("subTabBar") ? 1 : 0, tab, 0); // the Qt port may leave this out, and its menu then works on the wrong document
				else if (tab >= 0 && !isShown)
				{
					if (isMouseMenu)
						TabMenu::open(bar, tab, static_cast<QContextMenuEvent*>(event));
					return true; // or Notepad++ may select the tab
				}
			}
			if (event->type() == QEvent::ContextMenu)
			{
				QTimer::singleShot(0, object, [object]() // runs once the menu is open
				{
					QHoverEvent leave(QEvent::HoverLeave, QPointF(-1, -1), QPointF(-1, -1), QPointF(-1, -1));
					QCoreApplication::sendEvent(object, &leave);
				});
			}
			return QProxyStyle::eventFilter(object, event);
		}

		int pixelMetric(PixelMetric metric, const QStyleOption* option, const QWidget* widget) const override
		{
			const QWidget* parent = widget ? widget->parentWidget() : nullptr;
			switch (metric)
			{
				case PM_TabCloseIndicatorWidth:
				case PM_TabCloseIndicatorHeight:
					if (docBar(widget) || docBar(parent))
						return closeSize;
					break;
				case PM_TabBarTabShiftHorizontal:
				case PM_TabBarTabShiftVertical:
				case PM_TabBarTabOverlap:
					if (docBar(widget))
						return 0;
					break;
				default:
					break;
			}
			return QProxyStyle::pixelMetric(metric, option, widget);
		}

		QSize sizeFromContents(ContentsType type, const QStyleOption* option, const QSize& size, const QWidget* widget) const override
		{
			if (type == CT_TabBarTab && docBar(widget))
				return QSize(sizes().tabWidth, qMax(tabHeight, option->fontMetrics.height() + 4));
			return QProxyStyle::sizeFromContents(type, option, size, widget);
		}

		QRect subElementRect(SubElement element, const QStyleOption* option, const QWidget* widget) const override
		{
			const auto* tab = qstyleoption_cast<const QStyleOptionTab*>(option);
			const QTabBar* bar = tab ? docBar(widget) : nullptr;
			if (bar)
			{
				const QRect r = tab->rect;
				if (element == SE_TabBarTabRightButton)
				{
					const QSize s = tab->rightButtonSize;
					return closeRect(r, s);
				}
				if (element == SE_TabBarTabLeftButton)
				{
					const QSize s = tab->leftButtonSize;
					return QRect(QPoint(r.left() + leftPadding(bar) - 2, r.center().y() + 1 - s.height() / 2), s);
				}
			}
			return QProxyStyle::subElementRect(element, option, widget);
		}

		void drawControl(ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override
		{
			const auto* tab = qstyleoption_cast<const QStyleOptionTab*>(option);
			const QTabBar* bar = tab ? docBar(widget) : nullptr;
			if (bar && element == CE_TabBarTabShape)
				return drawShape(tab, painter, bar);
			if (bar && element == CE_TabBarTabLabel)
				return drawLabel(tab, painter, bar);

			// Fusion rules off the toolbar and the menu bar. The line under the toolbar touches the tabs and hides their outline.
			const bool isInMainWindow = widget && qobject_cast<const QMainWindow*>(widget->parentWidget());
			if (isInMainWindow && ((element == CE_ToolBar && qobject_cast<const QToolBar*>(widget))
				|| (element == CE_MenuBarEmptyArea && qobject_cast<const QMenuBar*>(widget))))
			{
				painter->fillRect(option->rect, option->palette.window());
				return;
			}
			QProxyStyle::drawControl(element, option, painter, widget);
			if (const QTabBar* tabs = element == CE_ShapedFrame ? tabsAt(widget) : nullptr) // the border of the text would close off the active tab
			{
				DevicePixels device(painter);
				const QRect r = device.map(option->rect);
				const int height = device.map(QRect(0, 0, 1, pixelMetric(PM_DefaultFrameWidth, option, widget))).height();
				painter->fillRect(isColumn(tabs) ? QRect(r.left(), r.top() + 1, height, r.height() - 2) : QRect(r.left() + 1, r.top(), r.width() - 2, height), colours().active);
			}
			if (isInMainWindow && element == CE_MenuBarItem && !(option->state & State_Selected)) // its piece of the same line
				painter->fillRect(QRect(option->rect.left(), option->rect.bottom() - 1, option->rect.width(), 3), option->palette.window());
		}

		void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const override
		{
			if (element == PE_IndicatorTabClose && widget && docBar(widget->parentWidget()))
			{
				if (hasSquareAsClose(widget, option->state & (State_Raised | State_Sunken)))
					return; // the label has painted it
				return drawClose(option, painter);
			}
			if ((element == PE_IndicatorTabTearLeft || element == PE_IndicatorTabTearRight) && docBar(widget))
				return; // the jagged edge of a tab scrolled half out of view
			if (const auto* item = element == PE_PanelItemViewItem ? qstyleoption_cast<const QStyleOptionViewItem*>(option) : nullptr)
			{
				const QColor back = documentListColour(widget, item->index);
				if (back.isValid())
				{
					QStyleOptionViewItem copy(*item);
					copy.backgroundBrush = back;
					QProxyStyle::drawPrimitive(element, &copy, painter, widget);
					return;
				}
			}
			if (element == PE_FrameTabBarBase)
			{
				if (const QTabBar* bar = docBar(widget))
				{
					DevicePixels device(painter);
					const QRect r = device.map(bar->rect());
					painter->fillRect(r, colours().back);
					painter->fillRect(textEdge(r, bar), colours().borderActive);
					return;
				}
			}
			QProxyStyle::drawPrimitive(element, option, painter, widget);
			// Fusion's empty box is nearly as dark as a dark window
			if ((element == PE_IndicatorCheckBox || element == PE_IndicatorRadioButton) && widget && !qobject_cast<const QMenu*>(widget)
				&& (hasBoxOutline() || widget->window()->objectName().startsWith(QLatin1String("alexandrite"))))
			{
				QColor line = option->palette.color(QPalette::WindowText);
				line.setAlphaF(option->state & State_Enabled ? 0.45f : 0.2f);
				if (element == PE_IndicatorRadioButton)
				{
					// The circle that Fusion has drawn
					const QRect r = option->rect;
					const qreal radius = (r.width() + (r.width() + 1) % 2) / 2.0 - 1;
					painter->save();
					painter->setRenderHint(QPainter::Antialiasing);
					painter->setBrush(Qt::NoBrush);
					painter->setPen(QPen(line, 1)); // as wide as Fusion's; a thinner curve looks fainter than the squares
					painter->drawEllipse(QPointF(r.center() + QPoint(1, 1)), radius, radius);
					painter->restore();
					return;
				}
				DevicePixels device(painter);
				painter->setRenderHint(QPainter::Antialiasing, false);
				painter->setBrush(Qt::NoBrush);
				painter->setPen(line);
				painter->drawRect(device.map(option->rect).adjusted(0, 0, -1, -1));
			}
		}

		void drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter, const QWidget* widget) const override
		{
			const auto* button = qstyleoption_cast<const QStyleOptionToolButton*>(option);
			if (control == CC_ToolButton && button && widget && docBar(widget->parentWidget()))
				return drawScrollArrow(button, painter, docBar(widget->parentWidget()));
			QProxyStyle::drawComplexControl(control, option, painter, widget);
		}

		static void drawSample(QPainter* painter, const QRect& rect, const QString& name, const QColor& strip, bool isOver)
		{
			const QTabBar* bar = nppWindow() ? barOfView(nppWindow(), 0) : nullptr;
			const bool isInColumn = bar && isColumn(bar);
			drawTab(painter, rect, strip, false, isOver, isInColumn, true);
			const int left = isInColumn ? padding + stripHeight : padding;
			const int room = chosenPlace() == SquarePlace::beforeName ? squareRoom : 0;
			const QRect text = rect.adjusted(left + room, 0, -closeCentre - closeSize / 2 - 3, 0);
			painter->setPen(colours().modified);
			painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, painter->fontMetrics().elidedText(name, Qt::ElideMiddle, text.width()));
			if (chosenPlace() != SquarePlace::closeButton || isOver)
			{
				QStyleOption close;
				close.rect = closeRect(rect, QSize(closeSize, closeSize));
				close.state = State_Enabled;
				drawClose(&close, painter);
			}
			if (chosenPlace() != SquarePlace::closeButton || !isOver)
				drawSquare(painter, rect, rect.left() + left, strip.isValid() && !isInColumn, backOf(false, isOver));
		}

		static void drawRowButton(QPainter* painter, const QRect& rect, char16_t sign, bool isOver)
		{
			const QRect closeButton(QPoint(rect.center().x() + 1 - closeSize / 2, rect.center().y() + 1 - closeSize / 2), QSize(closeSize, closeSize));
			{
				DevicePixels device(painter);
				const QRect r = device.map(rect);
				painter->fillRect(r, colours().back);
				painter->fillRect(textEdge(r, false), colours().borderActive);
				const QColor colour = isOver ? colours().arrowOver : colours().x;
				const int half = qRound(4 * device.scale());
				const QPoint c = closeSquare(device, closeButton).center(); // on one line with the X
				if (sign == RowButtons::newSign)
				{
					const int line = qRound(1.5 * device.scale()); // as heavy as the slanted lines of the X
					const int length = 2 * half + line % 2;
					const auto from = [](int centre, int size) { return centre - size / 2; };
					painter->fillRect(from(c.x(), length), from(c.y(), line), length, line, colour);
					painter->fillRect(from(c.x(), line), from(c.y(), length), line, length, colour);
				}
				else if (sign == RowButtons::listSign)
				{
					painter->setRenderHint(QPainter::Antialiasing);
					painter->setPen(Qt::NoPen);
					painter->setBrush(colour);
					const QPointF middle = QPointF(c) + QPointF(0.5, 0.5);
					painter->drawPolygon(QPolygonF({ middle + QPointF(-half, -half / 2.0), middle + QPointF(half, -half / 2.0), middle + QPointF(0, half / 2.0) }));
				}
			}
			if (sign == RowButtons::closeSign) // the same as on a tab
			{
				QStyleOption close;
				close.rect = closeButton;
				close.state = isOver ? State_Enabled | State_Raised : State_Enabled;
				drawClose(&close, painter);
			}
		}

	private:
		static QRect closeRect(const QRect& tab, const QSize& size)
		{
			return QRect(QPoint(tab.right() + 1 - closeCentre - size.width() / 2, tab.center().y() + 1 - size.height() / 2), size);
		}

		static bool isUnderMouse(const QTabBar* bar, int tab)
		{
			return bar->underMouse() && bar->tabAt(bar->mapFromGlobal(QCursor::pos())) == tab;
		}

		// The X of an unsaved file gives its place to the square until the mouse is on the tab
		static bool hasSquareAsClose(const QWidget* button, bool isOver)
		{
			if (chosenPlace() != SquarePlace::closeButton || isOver)
				return false;
			const QTabBar* bar = docBar(button->parentWidget());
			for (int i = 0; i < bar->count(); ++i)
			{
				if (bar->tabButton(i, QTabBar::RightSide) == button)
					return statusOf(bar->tabIcon(i)) == Status::modified && !isUnderMouse(bar, i);
			}
			return false;
		}

		static void drawSquare(QPainter* painter, const QRect& tab, int labelLeft, bool hasStripAbove, const QColor& back)
		{
			DevicePixels device(painter);
			const QRect r = device.map(tab);
			const auto scaled = [&device](int size) { return qRound(size * device.scale()); };
			const SquarePlace place = chosenPlace();
			const int size = scaled(place == SquarePlace::closeButton ? closeSquareSize : squareSize);
			QPoint at(r.center().x() - size / 2, r.top() + 1);
			if (place == SquarePlace::beforeName)
				at = QPoint(device.map(QRect(labelLeft, tab.top(), 1, 1)).left(), r.top() + (r.height() - size + 1) / 2);
			else if (place == SquarePlace::bottomCentre)
				at.setY(r.bottom() - size);
			else if (place == SquarePlace::closeButton)
			{
				const QRect close = device.map(closeRect(tab, QSize(closeSize, closeSize)));
				at = QPoint(close.left() + (close.width() - size) / 2, close.top() + (close.height() - size) / 2);
			}
			const QRect square(at, QSize(size, size));
			// A gap, or a square on a strip of nearly its colour would not show
			if (hasStripAbove && place == SquarePlace::topCentre)
			{
				const int gap = scaled(2);
				painter->fillRect(square.adjusted(-gap, 0, gap, 0), back);
			}
			painter->fillRect(square, modifiedColour());
		}

		void prepareMenu() { addTabColour(static_cast<QMenu*>(sender())); }

		// The line of pixels at the side where the text is
		static QRect textEdge(const QRect& r, const QTabBar* bar) { return textEdge(r, isColumn(bar)); }
		static QRect textEdge(const QRect& r, bool isInColumn)
		{
			return isInColumn ? QRect(r.right(), r.top(), 1, r.height()) : QRect(r.left(), r.bottom(), r.width(), 1);
		}

		// The tabs right above a text view, or right at its left
		static const QTabBar* tabsAt(const QWidget* widget)
		{
			if (!widget || !widget->inherits("ScintillaEditBase"))
				return nullptr;
			const QPoint top = widget->mapTo(widget->window(), QPoint(0, 0));
			for (const int view : { 0, 1 })
			{
				const QTabBar* bar = barOfView(widget->window(), view);
				if (bar && bar->mapTo(bar->window(), isColumn(bar) ? QPoint(bar->width(), 0) : QPoint(0, bar->height())) == top)
					return bar;
			}
			return nullptr;
		}

		static void drawShape(const QStyleOptionTab* tab, QPainter* painter, const QTabBar* bar)
		{
			drawTab(painter, tab->rect, tabColour(bar, tab->tabIndex), tab->state & State_Selected, isLit(tab, bar), isColumn(bar), tab->tabIndex == bar->count() - 1);
		}

		static bool isLit(const QStyleOptionTab* tab, const QTabBar* bar)
		{
			const QVariant menuTab = bar->property(menuTabProperty);
			return (tab->state & State_MouseOver) || (menuTab.isValid() && menuTab.toInt() == tab->tabIndex);
		}

		static QColor backOf(bool isActive, bool isOver) { return isActive ? colours().active : isOver ? colours().over : colours().passive; }

		static void drawTab(QPainter* painter, const QRect& rect, const QColor& strip, bool isActive, bool isOver, bool isInColumn, bool isLast)
		{
			const Colours& c = colours();
			const QColor border = isActive ? c.borderActive : c.borderPassive;

			DevicePixels device(painter);
			const QRect r = device.map(rect);
			painter->fillRect(r, backOf(isActive, isOver));
			if (!isActive) // the active tab is open towards the text
				painter->fillRect(textEdge(r, isInColumn), c.borderActive);
			const int stripSize = qRound(stripHeight * device.scale());
			if (isInColumn)
			{
				const int length = isActive ? r.width() : r.width() - 1;
				painter->fillRect(QRect(r.left(), r.top(), 1, r.height()), border);
				painter->fillRect(QRect(r.left(), r.top(), length, 1), border);
				if (isActive || isLast) // otherwise the next tab has the line
					painter->fillRect(QRect(r.left(), r.bottom(), length, 1), border);
				if (strip.isValid())
					painter->fillRect(QRect(r.left() + 1, r.top() + 1, stripSize, r.height() - 1 - (isActive || isLast)), strip);
				return;
			}
			const int side = isActive ? r.height() : r.height() - 1;
			painter->fillRect(QRect(r.left(), r.top(), r.width(), 1), border);
			painter->fillRect(QRect(r.left(), r.top(), 1, side), border);
			painter->fillRect(QRect(r.right(), r.top(), 1, side), border);

			if (strip.isValid())
				painter->fillRect(QRect(r.left() + 1, r.top() + 1, r.width() - 2, stripSize), strip);
		}

		static void drawLabel(const QStyleOptionTab* tab, QPainter* painter, const QTabBar* bar)
		{
			// Notepad++ hides the buttons that do not apply, and they then take no room
			const auto isShown = [&](QTabBar::ButtonPosition side)
			{
				const QWidget* button = bar->tabButton(tab->tabIndex, side);
				return button && !button->isHidden();
			};

			QRect text = tab->rect.adjusted(leftPadding(bar), 0, -padding, 0);
			if (isShown(QTabBar::LeftSide))
				text.setLeft(tab->rect.left() + leftPadding(bar) + tab->leftButtonSize.width() + 1);
			const Status status = statusOf(tab->icon);
			const bool isAsClose = status == Status::modified && chosenPlace() == SquarePlace::closeButton;
			if (isShown(QTabBar::RightSide) || isAsClose)
				text.setRight(tab->rect.right() - closeCentre - closeSize / 2 - 3);

			const int labelLeft = text.left();
			if (chosenPlace() == SquarePlace::beforeName && status != Status::other) // on saved files too, or the name would jump at the first change
				text.setLeft(labelLeft + squareRoom);
			if (status == Status::other) // read-only or monitored
			{
				const QRect icon(text.left(), text.center().y() + 1 - iconSize / 2, iconSize, iconSize);
				tab->icon.paint(painter, icon);
				text.setLeft(icon.right() + 5);
			}

			// The names have their ampersands doubled
			QString name = tab->text;
			name.replace(QStringLiteral("&&"), QStringLiteral("&"));

			painter->save();
			if (painter->device()->devType() != QInternal::Widget) // Qt paints a dragged tab into a picture, with a smaller font
			{
				QFont font = bar->font();
				font.setPixelSize(QFontInfo(font).pixelSize());
				painter->setFont(font);
			}
			painter->setPen(status == Status::modified ? colours().modified : colours().text); // the chosen colour is for the square only
			painter->drawText(text, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine, tab->fontMetrics.elidedText(name, Qt::ElideMiddle, text.width()));
			painter->restore();

			// The X, if there is one, comes back under the mouse
			if (status == Status::modified && !(isAsClose && isShown(QTabBar::RightSide) && isUnderMouse(bar, tab->tabIndex)))
				drawSquare(painter, tab->rect, labelLeft, !isColumn(bar) && tabColour(bar, tab->tabIndex).isValid(), backOf(tab->state & State_Selected, isLit(tab, bar)));
		}

		// CudaText rounds its sizes down. The button can be a pixel larger, and not square, at a scale of 1.25.
		static int roundedDown(const DevicePixels& device, int size) { return static_cast<int>(size * device.scale() + 0.001); }
		static QRect closeSquare(const DevicePixels& device, const QRect& rect)
		{
			const QRect button = device.map(rect);
			const int size = qMin(roundedDown(device, closeSize), qMin(button.width(), button.height()));
			return QRect(button.left(), button.bottom() + 1 - size, size, size);
		}

		static void drawClose(const QStyleOption* option, QPainter* painter)
		{
			// The same size, X and colours in every state, as in CudaText: only the square appears under the mouse
			const bool isOver = option->state & (State_Raised | State_Sunken);
			DevicePixels device(painter);
			const QRect r = closeSquare(device, option->rect);
			if (isOver)
			{
				painter->fillRect(r, cXBorderOver);
				painter->fillRect(r.adjusted(1, 1, -1, -1), cXBackOver);
			}

			// CanvasPaintXMark in atcanvasprimitives.pas
			const int inset = roundedDown(device, closeInset);
			const int line = qMax(1, roundedDown(device, 1));
			const int x1 = r.left() + inset, x2 = r.right() - inset;
			const int y1 = r.top() + inset, y2 = r.bottom() - inset;
			const QColor mark = isOver ? cXMarkOver : colours().x;
			painter->setRenderHint(QPainter::Antialiasing, false);
			painter->setPen(mark);
			painter->setBrush(mark);
			painter->drawPolygon(QPolygon({ QPoint(x1, y1 + line), QPoint(x1, y1), QPoint(x1 + line, y1),
				QPoint(x2, y2 - line), QPoint(x2, y2), QPoint(x2 - line, y2) }));
			painter->drawPolygon(QPolygon({ QPoint(x2 - line, y1), QPoint(x2, y1), QPoint(x2, y1 + line),
				QPoint(x1 + line, y2), QPoint(x1, y2), QPoint(x1, y2 - line) }));
		}

		static void drawScrollArrow(const QStyleOptionToolButton* button, QPainter* painter, const QTabBar* bar)
		{
			DevicePixels device(painter);
			const QRect r = device.map(button->rect);
			painter->fillRect(r, colours().back);
			painter->fillRect(textEdge(r, bar), colours().borderActive);

			const bool isEnabled = button->state & State_Enabled;
			const bool isOver = isEnabled && (button->state & State_MouseOver);
			const qreal h = 4 * device.scale();
			const qreal w = (button->arrowType == Qt::LeftArrow || button->arrowType == Qt::UpArrow) ? -h / 2 : h / 2;
			const QPointF c = QRectF(r).center();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setPen(Qt::NoPen);
			painter->setBrush(isOver ? colours().arrowOver : isEnabled ? colours().x : colours().over);
			if (isColumn(bar))
				painter->drawPolygon(QPolygonF({ c + QPointF(-h, -w), c + QPointF(0, w), c + QPointF(h, -w) }));
			else
				painter->drawPolygon(QPolygonF({ c + QPointF(-w, -h), c + QPointF(w, 0), c + QPointF(-w, h) }));
		}
	};

	void paintRowButton(QPainter* painter, const QRect& rect, char16_t sign, bool isOver) { AlexandriteStyle::drawRowButton(painter, rect, sign, isOver); }

	class AlexandritePlugin final : public QStylePlugin
	{
		Q_OBJECT
		Q_PLUGIN_METADATA(IID QStyleFactoryInterface_iid FILE "alexandrite.json")
	public:
		QStyle* create(const QString& key) override
		{
			return key.compare(QLatin1String("alexandrite"), Qt::CaseInsensitive) == 0 ? new AlexandriteStyle : nullptr;
		}
	};
}

QTabBar* barOfView(const QWidget* window, int view)
{
	const QList<QTabBar*> bars = window->findChildren<QTabBar*>();
	for (QTabBar* bar : bars)
	{
		if (docBar(bar) && bar->isVisible() && (bar->objectName() == QLatin1String("subTabBar") ? 1 : 0) == view)
			return bar;
	}
	return nullptr;
}

Sizes Sizes::read()
{
	const auto size = [](const char* key, const char* variable, int fallback, int min, int max)
	{
		const QVariant value = option(key);
		bool isNumber = false;
		const int number = value.isValid() ? value.toInt(&isNumber) : qEnvironmentVariableIntValue(variable, &isNumber);
		return isNumber && number >= min && number <= max ? number : fallback;
	};
	return {
		size("Sizes/toolbarIcons", "NPP_TOOLBAR_ICON_SIZE", 24, minIcons, maxIcons),
		size("Sizes/tabFontPercent", "NPP_TAB_FONT_PERCENT", 100, minTabFont, maxTabFont),
		size("Sizes/tabWidth", "NPP_TAB_WIDTH", defaultTabWidth, minTabWidth, maxTabWidth),
		size("Sizes/menuFont", "NPP_MENU_FONT_SIZE", 0, minMenuFont, maxMenuFont),
		size("Sizes/wheelLines", "NPP_WHEEL_LINES", 0, minWheel, maxWheel),
	};
}

// Notepad++ itself also reads it only when it starts. Size 0 or no name means the default font.
QFont dialogFont(QFont font)
{
	const QSettings settings(settingsFile(QStringLiteral("config.ini")), QSettings::IniFormat);
	const QString name = settings.value(QStringLiteral("GUIConfigs/DialogFont/fontName")).toString();
	const int size = settings.value(QStringLiteral("GUIConfigs/DialogFont/size")).toInt();
	if (!name.isEmpty() && QFontDatabase::hasFamily(name))
		font.setFamily(name);
	if (size > 0)
		font.setPointSize(qBound(8, size, 24)); // the same limits as Notepad++
	return font;
}

// Rounded to half a point
QFont tabFont(QFont font, int percent)
{
	font = dialogFont(font);
	if (percent != 100 && font.pointSizeF() > 0)
		font.setPointSizeF(qBound(6.0, std::round(font.pointSizeF() * percent / 50) / 2, 24.0));
	return font;
}

bool hasLargeIcons()
{
	const QToolBar* toolbar = mainToolBar();
	return toolbar && toolbar->property(largeIconsProperty).toBool();
}

void applySizes()
{
	sizes() = Sizes::read();
	applyMenuFont();
	applyWheel();
	if (QToolBar* toolbar = mainToolBar())
		applyIconSize(toolbar);
	const QList<QTabBar*> bars = nppWindow() ? nppWindow()->findChildren<QTabBar*>() : QList<QTabBar*>();
	for (QTabBar* bar : bars)
	{
		if (!docBar(bar))
			continue;
		applyTabFont(bar);
		QEvent change(QEvent::StyleChange); // makes the bar measure its tabs again
		QCoreApplication::sendEvent(bar, &change);
	}
}

QColor modifiedColour() { return chosenModifiedColour().isValid() ? chosenModifiedColour() : colours().modified; }

SquarePlace modifiedPlace() { return chosenPlace(); }

QSize sampleTabSize()
{
	const QFontMetrics metrics(tabFont(QApplication::font(), sizes().tabFontPercent));
	return QSize(qMin(sizes().tabWidth, defaultTabWidth), qMax(tabHeight, metrics.height() + 4));
}

void paintSampleTab(QPainter* painter, const QRect& rect, const QString& name, const QColor& strip, bool isOver)
{
	painter->setFont(tabFont(QApplication::font(), sizes().tabFontPercent));
	AlexandriteStyle::drawSample(painter, rect, name, strip, isOver);
}

void applyModified()
{
	chosenPlace() = readPlace();
	chosenModifiedColour() = QColor::fromString(option(modifiedColourKey).toString());
	for (const int view : { 0, 1 })
	{
		if (QTabBar* bar = nppWindow() ? barOfView(nppWindow(), view) : nullptr)
			bar->update();
	}
}

RowButtonsState rowButtonsState()
{
	const QWidget* window = nppWindow();
	const auto* menuBar = window ? window->findChild<QMenuBar*>() : nullptr;
	if (menuBar && RowButtons::entriesOf(menuBar).isEmpty())
		return RowButtonsState::removed;
	const QList<QTabBar*> bars = window ? window->findChildren<QTabBar*>() : QList<QTabBar*>();
	for (const QTabBar* bar : bars)
	{
		if (!docBar(bar) || bar->objectName() == QLatin1String("subTabBar")) // the second view has the same settings, but may never have been shown
			continue;
		if (isColumn(bar))
			return RowButtonsState::verticalTabs;
		if (bar->isHidden())
			return RowButtonsState::hiddenTabs;
	}
	return RowButtonsState::free;
}

void applyBoxOutline()
{
	hasBoxOutline() = option(boxOutlineKey, true).toBool();
	const QWidgetList widgets = QApplication::allWidgets();
	for (QWidget* widget : widgets)
	{
		if (widget->isVisible())
			widget->update();
	}
}

void applyRowButtons()
{
	RowButtons::isChosen() = option(rowButtonsKey).toString() != QLatin1String(inMenuBar);
	RowButtons::sync();
}

bool hasThemeTools() { return QFileInfo::exists(themeLibrary()); }

#include "alexandrite.moc"

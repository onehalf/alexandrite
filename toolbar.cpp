// SPDX-License-Identifier: GPL-3.0-or-later
#include "toolbar.h"
#include "npp.h"
#include "window.h"

#include <QAction>
#include <QActionEvent>
#include <QApplication>
#include <QContextMenuEvent>
#include <QIconEngine>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QRegularExpression>

#include <algorithm>
#include <functional>

namespace
{
	constexpr char hiddenKey[] = "Toolbar/hidden";
	constexpr char addedKey[] = "Toolbar/added";
	constexpr char gemKey[] = "Toolbar/showGem";
	constexpr char keyProperty[] = "alexandriteKey";
	constexpr unsigned int WM_COMMAND = 0x0111;
	constexpr int IDM_SETTING_PREFERENCE = 48011;
	constexpr int IDM_VIEW_DOC_MAP = 44080;
	constexpr int IDM_SEARCH_FIND = 43001;

	QKeySequence settingsKeys() { return QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_A); }

	// The text of a menu entry without its shortcut and the marks of the access keys
	QString plainText(const QAction* action)
	{
		QString text = action->text().section(QLatin1Char('\t'), 0, 0);
		static const QRegularExpression accessKey(QStringLiteral("&(.)"));
		return text.replace(accessKey, QStringLiteral("\\1")).trimmed();
	}

	// "Zoom In (Ctrl+Mouse Wheel Up)" is too long for a list
	QString shortName(QString name)
	{
		static const QRegularExpression note(QStringLiteral("\\s*\\([^)]*\\)$"));
		const QString cut = QString(name).remove(note);
		return cut.isEmpty() ? name : cut;
	}

	// The numbers of macros, Run entries and plugin commands move when one is added, so these go by their name.
	// Empty for what is not a lasting command: recent files, open documents.
	QString keyOf(int command, const QString& name)
	{
		static const QRegularExpression recentFile(QStringLiteral("^\\d+: "));
		if (name.isEmpty())
			return {};
		if (command >= 20000 && command < 20500)
			return QStringLiteral("macro:") + name;
		if (command >= 21000 && command < 21500)
			return QStringLiteral("run:") + name;
		if (command >= 22000 && command < 25000)
			return QStringLiteral("plugin:") + name;
		if (command > 40000 && command < 50000 && !recentFile.match(name).hasMatch())
			return QString::number(command);
		return {};
	}

	struct MenuCommand
	{
		QAction* action;
		int id;
		ToolbarTools::Command command;
	};

	QMenuBar* menuBar()
	{
		const auto* window = qobject_cast<const QMainWindow*>(nppWindow());
		return window ? window->findChild<QMenuBar*>() : nullptr;
	}

	QList<MenuCommand> menuCommands()
	{
		QList<MenuCommand> found;
		const std::function<void(const QList<QAction*>&, const QString&)> collect = [&](const QList<QAction*>& actions, const QString& path)
		{
			for (QAction* action : actions)
			{
				if (action->isSeparator())
					continue;
				const QString name = plainText(action);
				if (const QMenu* menu = action->menu())
					collect(menu->actions(), path.isEmpty() ? name : path + QStringLiteral(" > ") + name);
				else if (path.isEmpty())
					continue; // "+" and "X" at the end of the menu bar
				else if (const QString key = keyOf(action->data().toInt(), name); !key.isEmpty())
					found.append({ action, action->data().toInt(), { key, name, path } });
			}
		};
		if (const QMenuBar* bar = menuBar())
			collect(bar->actions(), {});
		return found;
	}

	ToolbarTools::Group groupOf(int command)
	{
		switch (command)
		{
			case 42018: case 42019: case 42021: case 42032: case 42025:
				return ToolbarTools::Macro;
			case 46250: case 44080: case 44070: case 44084: case 44085: case 44097:
				return ToolbarTools::Panels;
			default:
				break;
		}
		switch (command / 1000)
		{
			case 41: return ToolbarTools::File;
			case 42: return ToolbarTools::Edit;
			case 43: return ToolbarTools::Search;
			case 44: return ToolbarTools::View;
			default: return ToolbarTools::Plugins;
		}
	}

	// How the icons of Notepad++ look now. Preferences > Toolbar has outlined and filled sets, and other colours for them.
	struct IconLook
	{
		QColor main, accent;
		bool isFilled = false;
	};

	// The colour that most of an icon has, invalid for the many-coloured ones of the standard set
	QColor mainColour(const QImage& image, qreal* covered = nullptr)
	{
		QHash<QRgb, int> counts;
		int all = 0;
		for (int y = 0; y < image.height(); ++y)
		{
			for (int x = 0; x < image.width(); ++x)
			{
				if (qAlpha(image.pixel(x, y)) < 250)
					continue;
				++counts[image.pixel(x, y) | 0xFF000000];
				++all;
			}
		}
		if (covered)
			*covered = static_cast<qreal>(all) / qMax(1, image.width() * image.height());
		const auto most = std::max_element(counts.cbegin(), counts.cend());
		return most != counts.cend() && *most * 2 > all ? QColor(most.key()) : QColor();
	}

	// Read from two of the icons: the document map has only the main colour, and the lens of Find has the accent
	IconLook iconLook()
	{
		QIcon map, find;
		const QWidget* window = nppWindow();
		const auto* toolbar = window ? window->findChild<QToolBar*>(QStringLiteral("mainToolBar")) : nullptr;
		const QList<QAction*> actions = toolbar ? toolbar->actions() : QList<QAction*>();
		for (const QAction* action : actions)
		{
			if (action->data().toInt() == IDM_VIEW_DOC_MAP)
				map = action->icon();
			else if (action->data().toInt() == IDM_SEARCH_FIND)
				find = action->icon();
		}

		static QPair<qint64, qint64> known(-1, -1);
		static IconLook look;
		const QPalette palette = QApplication::palette();
		const bool isDark = palette.color(QPalette::Window).lightness() < 128;
		const QPair<qint64, qint64> now(map.cacheKey(), find.cacheKey());
		if (map.isNull() || find.isNull() || now != known)
		{
			known = now;
			qreal covered = 0;
			const auto imageOf = [](const QIcon& icon) { return icon.pixmap(QSize(32, 32), 1.0).toImage().convertToFormat(QImage::Format_ARGB32); };
			look.main = map.isNull() ? QColor() : mainColour(imageOf(map), &covered);
			look.accent = find.isNull() ? QColor() : mainColour(imageOf(find));
			look.isFilled = look.main.isValid() && covered > 0.35;
		}
		// The standard set, or a set of the user
		IconLook result = look;
		if (!result.main.isValid() || !result.accent.isValid())
			result = { isDark ? QColor(0xDE, 0xDE, 0xDE) : QColor(0x21, 0x21, 0x21), isDark ? QColor(0x4C, 0xC2, 0xFF) : QColor(0x00, 0x78, 0xD4), false };
		return result;
	}

	// An icon in the manner of those of Notepad++. Painted when it is needed, so it follows them and is sharp in any size.
	class PaintedIcon : public QIconEngine
	{
	public:
		void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
		{
			const qreal ratio = painter->device()->devicePixelRatio();
			painter->drawPixmap(rect, pixmap(rect.size() * ratio, mode, state));
		}
		QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State) override
		{
			QPixmap picture(size);
			picture.fill(Qt::transparent);
			QPainter painter(&picture);
			painter.setRenderHint(QPainter::Antialiasing);
			if (mode == QIcon::Disabled)
				painter.setOpacity(0.35);
			const qreal side = qMin(size.width(), size.height());
			painter.translate(size.width() / 2.0, size.height() / 2.0);
			draw(painter, side, qMax(1.0, side / 18), iconLook());
			return picture;
		}

	protected:
		// The middle is at 0, 0
		virtual void draw(QPainter& painter, qreal side, qreal line, const IconLook& look) const = 0;
	};

	// A cut stone
	class GemIcon final : public PaintedIcon
	{
	public:
		QIconEngine* clone() const override { return new GemIcon(*this); }

	protected:
		void draw(QPainter& painter, qreal side, qreal line, const IconLook& look) const override
		{
			const auto at = [side](qreal x, qreal y) { return QPointF(x * side, y * side); };
			const QPointF left = at(-0.41, -0.09), right = at(0.41, -0.09), tip = at(0, 0.38);
			const QPointF topLeft = at(-0.24, -0.34), topRight = at(0.24, -0.34), innerLeft = at(-0.16, -0.09), innerRight = at(0.16, -0.09);
			const QPolygonF outline({ topLeft, topRight, right, tip, left });
			const QPolygonF front({ innerLeft, innerRight, tip });
			const auto pen = [line](const QColor& colour) { return QPen(colour, line, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin); };

			if (look.isFilled)
			{
				painter.setPen(pen(look.main));
				painter.setBrush(look.main);
				painter.drawPolygon(outline);
				painter.setPen(Qt::NoPen);
				painter.setBrush(look.accent);
				painter.drawPolygon(front);
				painter.setCompositionMode(QPainter::CompositionMode_Clear); // the facets are apart, as the folds of the map
				painter.setPen(pen(Qt::black));
				painter.setBrush(Qt::NoBrush);
				painter.drawLine(at(-0.5, -0.09), at(0.5, -0.09));
				painter.drawPolyline(QPolygonF({ innerLeft, tip, innerRight }));
				return;
			}
			painter.setPen(pen(look.accent));
			painter.drawPolygon(front);
			painter.setPen(pen(look.main));
			painter.drawLine(left, innerLeft);
			painter.drawLine(innerRight, right);
			painter.drawPolygon(outline);
		}
	};

	// Most menu commands have no icon. They get their initials in a frame, like the X of Close.
	class InitialsIcon final : public PaintedIcon
	{
	public:
		explicit InitialsIcon(const QString& name)
		{
			static const QRegularExpression notInWord(QStringLiteral("[^\\p{L}\\p{N}]+"));
			const QStringList words = name.split(notInWord, Qt::SkipEmptyParts);
			if (words.size() > 1)
				_initials = words[0].left(1).toUpper() + words[1].left(1).toUpper();
			else if (!words.isEmpty())
				_initials = words[0].left(1).toUpper() + words[0].mid(1, 1).toLower();
		}
		QIconEngine* clone() const override { return new InitialsIcon(*this); }

	protected:
		void draw(QPainter& painter, qreal side, qreal line, const IconLook& look) const override
		{
			const qreal half = side * 0.44 - line / 2;
			const QRectF frame(-half, -half, 2 * half, 2 * half);
			painter.setPen(QPen(look.main, line));
			if (look.isFilled)
				painter.setBrush(look.main);
			painter.drawRoundedRect(frame, side * 0.1, side * 0.1);
			QFont font = QApplication::font();
			font.setPixelSize(qMax(6, qRound(side * 0.48)));
			font.setWeight(QFont::DemiBold);
			painter.setFont(font);
			painter.setPen(look.accent);
			if (look.isFilled)
				painter.setCompositionMode(QPainter::CompositionMode_Clear);
			painter.drawText(frame, Qt::AlignCenter, _initials);
		}

	private:
		QString _initials;
	};
}

void ToolbarTools::addTo(QToolBar* toolbar)
{
	if (_instance)
		return;
	_instance = new ToolbarTools(toolbar);
}

ToolbarTools::ToolbarTools(QToolBar* toolbar) : QObject(toolbar), _toolbar(toolbar)
{
	connect(this, &QObject::destroyed, [] { _instance = nullptr; });
	toolbar->installEventFilter(this);
	_later.setSingleShot(true);
	_later.setInterval(0); // Notepad++ is still filling in the toolbar and the menus
	connect(&_later, &QTimer::timeout, this, &ToolbarTools::refresh);
	_later.start();
	_repaint.setSingleShot(true);
	_repaint.setInterval(0); // once for all the icons
	connect(&_repaint, &QTimer::timeout, this, [this]()
	{
		for (QAction* action : _added + QList<QAction*>{ _gem })
		{
			if (QWidget* button = action ? _toolbar->widgetForAction(action) : nullptr)
				button->update();
		}
		emit iconsChanged();
	});
}

bool ToolbarTools::eventFilter(QObject* object, QEvent* event)
{
	if (object == _toolbar && event->type() == QEvent::ActionAdded && !_isRefreshing)
		_later.start();
	else if (object == _toolbar && event->type() == QEvent::ActionChanged && !_isRefreshing)
	{
		// Notepad++ gives each of its buttons a new icon when the colour or the set changes, and Qt repaints only those
		const QAction* action = static_cast<QActionEvent*>(event)->action();
		if (action->data().toInt() == IDM_SEARCH_FIND || action->data().toInt() == IDM_VIEW_DOC_MAP)
			_repaint.start();
	}
	else if (object == _toolbar && event->type() == QEvent::ContextMenu)
	{
		// A button that has a menu of its own keeps it; the others pass the click on to here
		const auto* click = static_cast<QContextMenuEvent*>(event);
		showMenu(click->pos(), click->globalPos());
		return true;
	}
	return QObject::eventFilter(object, event);
}

QList<ToolbarTools::Button> ToolbarTools::buttons() const
{
	const QStringList hidden = option(hiddenKey).toStringList();
	QHash<int, QString> names;
	for (const MenuCommand& entry : menuCommands())
		names.insert(entry.id, entry.command.name);

	QList<Button> found;
	const QList<QAction*> actions = _toolbar->actions();
	for (const QAction* action : actions)
	{
		const int command = action->data().toInt();
		if (action->isSeparator() || isOwn(action) || !names.contains(command))
			continue;
		const QString name = names.value(command);
		const QString key = keyOf(command, name);
		found.append({ key, shortName(name), action->icon(), groupOf(command), !hidden.contains(key), action });
	}
	for (const QAction* action : _added)
		found.append({ action->property(keyProperty).toString(), action->toolTip(), action->icon(), Added, true, action });
	return found;
}

QList<ToolbarTools::Command> ToolbarTools::commands() const
{
	QStringList taken;
	for (const Button& button : buttons())
	{
		if (button.group != Added)
			taken.append(button.key);
	}
	QList<Command> found;
	for (const MenuCommand& entry : menuCommands())
	{
		if (!taken.contains(entry.command.key))
		{
			found.append(entry.command);
			taken.append(entry.command.key); // a few commands are in two menus
		}
	}
	return found;
}

void ToolbarTools::setShown(const QStringList& keys, bool isShown)
{
	QStringList hidden = option(hiddenKey).toStringList();
	QStringList added = option(addedKey).toStringList();
	for (const QString& key : keys)
	{
		if (!isShown && added.removeAll(key) > 0)
			continue;
		hidden.removeAll(key);
		if (!isShown)
			hidden.append(key);
	}
	setOption(hiddenKey, hidden.isEmpty() ? QVariant() : hidden);
	setOption(addedKey, added.isEmpty() ? QVariant() : added);
	refresh();
}

void ToolbarTools::addCommand(const QString& key)
{
	QStringList added = option(addedKey).toStringList();
	if (added.contains(key))
		return;
	added.append(key);
	setOption(addedKey, added);
	refresh();
}

void ToolbarTools::refresh()
{
	_isRefreshing = true;
	addMenuEntry();
	const QList<MenuCommand> commands = menuCommands();

	// Those of Notepad++
	const QStringList hidden = option(hiddenKey).toStringList();
	QHash<int, QString> keys;
	for (const MenuCommand& entry : commands)
		keys.insert(entry.id, entry.command.key);
	const QList<QAction*> actions = _toolbar->actions();
	for (QAction* action : actions)
	{
		if (!action->isSeparator() && !isOwn(action))
			action->setVisible(!hidden.contains(keys.value(action->data().toInt())));
	}

	// The added ones, always made anew: there are few
	for (QAction* action : std::as_const(_added))
	{
		_toolbar->removeAction(action);
		action->deleteLater();
	}
	_added.clear();
	for (QAction** action : { &_addedSeparator, &_space, &_gem })
	{
		if (*action)
		{
			_toolbar->removeAction(*action);
			(*action)->deleteLater();
			*action = nullptr;
		}
	}
	const QStringList added = option(addedKey).toStringList();
	for (const QString& key : added)
	{
		// One that is not there now, say of a plugin that is off, stays in the settings
		const auto entry = std::find_if(commands.begin(), commands.end(), [&key](const MenuCommand& c) { return c.command.key == key; });
		if (entry == commands.end())
			continue;
		if (!_addedSeparator)
		{
			_addedSeparator = new QAction(this);
			_addedSeparator->setSeparator(true);
			_toolbar->addAction(_addedSeparator);
		}
		const QString name = shortName(entry->command.name);
		auto* action = new QAction(QIcon(new InitialsIcon(name)), name, this);
		action->setToolTip(name);
		action->setProperty(keyProperty, key);
		QAction* original = entry->action;
		const auto follow = [action, original]()
		{
			action->setCheckable(original->isChecked());
			action->setChecked(original->isChecked());
		};
		follow();
		connect(original, &QAction::changed, action, follow);
		connect(action, &QAction::triggered, action, [command = entry->id, follow, source = QPointer<QAction>(original)]()
		{
			askNpp(WM_COMMAND, static_cast<unsigned long>(command), 0, 0);
			if (source)
				follow(); // Qt has flipped the mark, but only the command decides about it
		});
		_added.append(action);
		_toolbar->addAction(action);
	}

	if (option(gemKey, true).toBool())
	{
		auto* space = new QWidget(_toolbar);
		space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
		space->setAttribute(Qt::WA_TransparentForMouseEvents);
		_space = _toolbar->addWidget(space);
		_gem = new QAction(QIcon(new GemIcon), QStringLiteral("Alexandrite"), this);
		_gem->setToolTip(QStringLiteral("Customize Notepad++ (%1)").arg(settingsKeys().toString(QKeySequence::NativeText)));
		connect(_gem, &QAction::triggered, this, &ToolbarTools::openSettings);
		_toolbar->addAction(_gem);
	}
	tidySeparators();
	_isRefreshing = false;
	emit changed();
}

// Only between two buttons that are shown
void ToolbarTools::tidySeparators()
{
	QAction* waiting = nullptr;
	bool hasButton = false;
	const QList<QAction*> actions = _toolbar->actions();
	for (QAction* action : actions)
	{
		if (action == _space || action == _gem)
			continue;
		if (action->isSeparator())
		{
			action->setVisible(false);
			if (hasButton)
				waiting = action;
		}
		else if (action->isVisible())
		{
			if (waiting)
				waiting->setVisible(true);
			waiting = nullptr;
			hasButton = true;
		}
	}
}

// In the Settings menu, which also gives the shortcut
void ToolbarTools::addMenuEntry()
{
	QMenuBar* bar = menuBar();
	if (_menuEntry || !bar)
		return;
	const QList<QAction*> menus = bar->actions();
	for (const QAction* entry : menus)
	{
		QMenu* menu = entry->menu();
		const QList<QAction*> actions = menu ? menu->actions() : QList<QAction*>();
		if (std::none_of(actions.begin(), actions.end(), [](const QAction* a) { return a->data().toInt() == IDM_SETTING_PREFERENCE; }))
			continue;
		_menuEntry = new QAction(QStringLiteral("Alexandrite..."), menu);
		const QList<MenuCommand> commands = menuCommands();
		const bool isTaken = std::any_of(commands.begin(), commands.end(), [](const MenuCommand& c) { return c.action->shortcut() == settingsKeys(); });
		if (!isTaken) // Qt would run neither
			_menuEntry->setShortcut(settingsKeys());
		connect(_menuEntry, &QAction::triggered, this, &ToolbarTools::openSettings);
		menu->addSeparator();
		menu->addAction(_menuEntry);
		nppWindow()->addAction(_menuEntry); // the shortcut also works while the menu bar is hidden
		return;
	}
}

void ToolbarTools::showMenu(const QPoint& position, const QPoint& globalPosition)
{
	const QAction* clicked = _toolbar->actionAt(position);
	QMenu menu(_toolbar);
	QAction* hide = nullptr;
	QString key;
	if (clicked && clicked == _gem)
		hide = menu.addAction(QStringLiteral("Hide This Button"));
	else if (clicked && !clicked->isSeparator() && clicked != _space)
	{
		for (const Button& button : buttons())
		{
			if (button.action != clicked)
				continue;
			key = button.key;
			QString name = button.name;
			name.replace(QLatin1Char('&'), QStringLiteral("&&"));
			hide = menu.addAction((button.group == Added ? QStringLiteral("Remove \"%1\"") : QStringLiteral("Hide \"%1\"")).arg(name));
			break;
		}
	}
	const QAction* customize = menu.addAction(QStringLiteral("Customize Toolbar..."));
	const QAction* chosen = menu.exec(globalPosition);
	if (!chosen)
		return;
	if (chosen == customize)
		openSettings();
	else if (chosen == hide && !key.isEmpty())
		setShown({ key }, false);
	else if (chosen == hide)
	{
		setOption(gemKey, false);
		refresh();
	}
}

void ToolbarTools::openSettings()
{
	SettingsWindow::open(nppWindow());
}

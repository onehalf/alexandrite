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
#include <QPainterPath>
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

	// An icon painted in the colours of the moment, so it follows dark mode and is sharp in any size
	class PaintedIcon : public QIconEngine
	{
	public:
		QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
		{
			QPixmap picture(size);
			picture.fill(Qt::transparent);
			QPainter painter(&picture);
			paint(&painter, QRect(QPoint(0, 0), size), mode, state);
			return picture;
		}

	protected:
		static QColor textColour(QIcon::Mode mode, qreal opacity = 1)
		{
			QColor colour = QApplication::palette().color(QPalette::Active, QPalette::WindowText);
			colour.setAlphaF(static_cast<float>(mode == QIcon::Disabled ? opacity * 0.4 : opacity));
			return colour;
		}
		static bool isDark() { return QApplication::palette().color(QPalette::Window).lightness() < 128; }
	};

	// A cut stone: quiet like the text, and under the mouse blue-green in light mode and purple-red in dark mode,
	// as alexandrite is in daylight and by candlelight
	class GemIcon final : public PaintedIcon
	{
	public:
		QIconEngine* clone() const override { return new GemIcon(*this); }
		void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override
		{
			const qreal side = qMin(rect.width(), rect.height());
			const auto at = [&](qreal x, qreal y) { return QRectF(rect).center() + QPointF(x * side, y * side); };
			const QPointF left = at(-0.33, -0.08), right = at(0.33, -0.08), tip = at(0, 0.31);
			const QPointF topLeft = at(-0.19, -0.27), topRight = at(0.19, -0.27), innerLeft = at(-0.12, -0.08), innerRight = at(0.12, -0.08);

			const bool isOver = mode == QIcon::Active || mode == QIcon::Selected;
			const QColor lit = isDark() ? QColor(0xC0, 0x6A, 0x9C) : QColor(0x1F, 0x7F, 0x86);
			const QColor line = isOver ? lit : textColour(mode, 0.6);
			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			if (isOver)
			{
				QColor fill = lit;
				fill.setAlphaF(0.3f);
				painter->setPen(Qt::NoPen);
				painter->setBrush(fill);
				painter->drawPolygon(QPolygonF({ topLeft, topRight, right, tip, left }));
			}
			painter->setPen(QPen(line, qMax(1.0, side / 20), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			painter->setBrush(Qt::NoBrush);
			painter->drawPolygon(QPolygonF({ topLeft, topRight, right, tip, left }));
			painter->drawLine(left, right);
			painter->drawPolyline(QPolygonF({ topLeft, innerLeft, tip, innerRight, topRight }));
			painter->restore();
		}
	};

	// Most menu commands have no icon. They get their initials in a frame.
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
		void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State) override
		{
			const qreal side = qMin(rect.width(), rect.height());
			QRectF frame(0, 0, side * 0.84, side * 0.84);
			frame.moveCenter(QRectF(rect).center());
			painter->save();
			painter->setRenderHint(QPainter::Antialiasing);
			painter->setPen(QPen(textColour(mode, 0.45), qMax(1.0, side / 24)));
			painter->drawRoundedRect(frame, side * 0.12, side * 0.12);
			QFont font = QApplication::font();
			font.setPixelSize(qMax(6, qRound(side * 0.46)));
			font.setWeight(QFont::DemiBold);
			painter->setFont(font);
			painter->setPen(textColour(mode));
			painter->drawText(frame, Qt::AlignCenter, _initials);
			painter->restore();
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
}

bool ToolbarTools::eventFilter(QObject* object, QEvent* event)
{
	if (object == _toolbar && event->type() == QEvent::ActionAdded && !_isRefreshing)
		_later.start();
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

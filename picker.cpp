// SPDX-License-Identifier: GPL-3.0-or-later
// Follows dlg_color_palette in CudaText's cuda_palette by Andrey Kvichansky: the same palettes, sizes, marks and keys.

#include "picker.h"
#include "npp.h"
#include "palettes.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QHash>
#include <QHelpEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QTabBar>
#include <QTimer>
#include <QToolTip>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>

namespace
{
	constexpr char lastKey[] = "TabColor/palette";
	constexpr char greyKey[] = "TabColor/grey";
	constexpr char moreKey[] = "TabColor/advanced";
	constexpr char activeKey[] = "TabColor/palettes";

	constexpr int margin = 10;
	constexpr int minPaletteWidth = 555;
	constexpr int none = -1;
	const QColor cellBorder(0xB6, 0xFE, 0xFF);

	using Rows = std::vector<std::vector<int>>;

	Rows parse(const std::vector<const char*>& lines)
	{
		Rows rows;
		for (const char* line : lines)
		{
			std::vector<int> row;
			const QByteArray text(line);
			for (int i = 0; i + 6 <= text.size(); i += 6)
			{
				bool isColour = false;
				const int rgb = text.mid(i, 6).toInt(&isColour, 16);
				row.push_back(isColour ? rgb : none);
			}
			rows.push_back(row);
		}
		return rows;
	}

	// The hexagon that is made around a grey: its edge is given, and the rest lies between the edge and the centre
	void fill(Rows& rows, int grey)
	{
		rows[6][6] = grey;
		static constexpr int lines[][4] = {
			{ 0, 0, 6, 6 }, { 0, 6, 6, 6 }, { 6, 0, 6, 6 }, { 6, 12, 6, 6 }, { 12, 0, 6, 6 }, { 12, 6, 6, 6 },
			{ 1, 1, 1, 6 }, { 2, 2, 2, 6 }, { 3, 3, 3, 6 }, { 4, 4, 4, 6 },
			{ 2, 0, 2, 2 }, { 2, 6, 2, 8 }, { 3, 0, 3, 3 }, { 3, 6, 3, 9 }, { 4, 0, 4, 4 }, { 4, 6, 4, 10 }, { 5, 0, 5, 5 }, { 5, 6, 5, 11 },
			{ 7, 0, 7, 5 }, { 7, 6, 7, 11 }, { 8, 0, 8, 4 }, { 8, 6, 8, 10 }, { 9, 0, 9, 3 }, { 9, 6, 9, 9 }, { 10, 0, 10, 2 }, { 10, 6, 10, 8 },
			{ 8, 4, 8, 6 }, { 9, 3, 9, 6 }, { 10, 2, 10, 6 }, { 11, 1, 11, 6 },
		};
		for (const auto& [r1, c1, r2, c2] : lines)
		{
			const int steps = std::max(std::abs(r2 - r1), std::abs(c2 - c1));
			const int from = rows[r1][c1], to = rows[r2][c2];
			for (int i = 1; i < steps; ++i)
			{
				int rgb = 0;
				for (const int shift : { 16, 8, 0 })
				{
					const int a = (from >> shift) & 0xFF, b = (to >> shift) & 0xFF;
					rgb |= static_cast<int>(a + static_cast<double>(b - a) / steps * i) << shift;
				}
				rows[r1 + (r2 - r1) / steps * i][c1 + (c2 - c1) / steps * i] = rgb;
			}
		}
	}

	Rows coloursOf(const Palette& palette, int grey)
	{
		Rows rows = parse(palette.rows);
		if (!palette.greys.empty())
			fill(rows, grey);
		return rows;
	}

	QString hex(int rgb) { return QStringLiteral("#%1").arg(rgb, 6, 16, QLatin1Char('0')).toUpper(); }
	int red(int rgb) { return (rgb >> 16) & 0xFF; }
	int green(int rgb) { return (rgb >> 8) & 0xFF; }
	int blue(int rgb) { return rgb & 0xFF; }
	QColor colourOf(int rgb) { return QColor(red(rgb), green(rgb), blue(rgb)); }

	struct Name
	{
		QString text;
		int rgb = none;   // the colour that has this name
		int distance = 0; // from there to the one that was asked for
	};

	Name nameOf(int rgb, bool withNearby)
	{
		static const QHash<int, QString> names = []()
		{
			QHash<int, QString> all;
			for (const NamedColour& named : namedColours())
				all.insert(static_cast<int>(named.rgb), QString::fromLatin1(named.name));
			return all;
		}();
		const auto exact = names.constFind(rgb);
		if (exact != names.constEnd())
			return { *exact, rgb, 0 };
		if (!withNearby)
			return {};
		static QHash<int, Name> nearby;
		const auto known = nearby.constFind(rgb);
		if (known != nearby.constEnd())
			return *known;
		Name best;
		int bestSum = 0;
		for (const NamedColour& named : namedColours())
		{
			const int c = static_cast<int>(named.rgb);
			const int r = std::abs(red(rgb) - red(c)), g = std::abs(green(rgb) - green(c)), b = std::abs(blue(rgb) - blue(c));
			const int sum = r + g + b, distance = std::max({ r, g, b });
			if (best.rgb == none || sum < bestSum || (sum == bestSum && distance < best.distance))
			{
				best = { QString::fromLatin1(named.name), c, distance };
				bestSum = sum;
			}
		}
		nearby.insert(rgb, best);
		return best;
	}

	QString describe(int rgb, bool withNearby)
	{
		const double r = red(rgb) / 255.0, g = green(rgb) / 255.0, b = blue(rgb) / 255.0;
		const double high = std::max({ r, g, b }), low = std::min({ r, g, b }), range = high - low;
		double hue = 0;
		if (range > 0)
		{
			hue = r == high ? (g - b) / range : g == high ? 2 + (b - r) / range : 4 + (r - g) / range;
			hue = hue / 6 - std::floor(hue / 6);
		}
		QString text = QStringLiteral("%1\nRGB:%2,%3,%4\nHSV:%5,%6,%7").arg(hex(rgb)).arg(red(rgb)).arg(green(rgb)).arg(blue(rgb))
			.arg(static_cast<int>(255 * hue)).arg(static_cast<int>(high > 0 ? 255 * (range / high) : 0)).arg(static_cast<int>(255 * high));
		const Name name = nameOf(rgb, withNearby);
		if (!name.text.isEmpty())
			text += QLatin1Char('\n') + name.text;
		if (name.rgb != none && name.rgb != rgb)
			text += QStringLiteral("\n(%1)").arg(hex(name.rgb));
		return text;
	}

	// Cells with a border that they share. In device pixels, so that it is one sharp line at any scale.
	void paintCell(QPainter& painter, const QRect& cell, int rgb, const QString& mark)
	{
		const QTransform toDevice = painter.deviceTransform();
		const QRectF mapped = toDevice.mapRect(QRectF(cell));
		const int line = std::max(1, static_cast<int>(toDevice.m11()));
		const QRect r(QPoint(qRound(mapped.left()), qRound(mapped.top())), QPoint(qRound(mapped.right()) - 1 + line, qRound(mapped.bottom()) - 1 + line));
		painter.save();
		painter.setTransform(toDevice.inverted(), true);
		painter.fillRect(r, cellBorder);
		painter.fillRect(r.adjusted(line, line, -line, -line), colourOf(rgb));
		painter.restore();
		if (!mark.isEmpty())
		{
			const bool isLight = red(rgb) + green(rgb) + blue(rgb) > 128 * 3 || green(rgb) > 240;
			painter.setPen(isLight ? Qt::black : Qt::white);
			painter.drawText(cell, Qt::AlignCenter, mark);
		}
	}

	// The cells of a palette, or one alone
	class Cells final : public QWidget
	{
	public:
		struct Cell
		{
			QRect rect;
			int rgb;
			QString mark;
			bool isGrey; // chooses the centre of the hexagon
		};

		std::function<void(const Cell&, Qt::KeyboardModifiers)> clicked;
		std::function<QString(int)> hint;

		explicit Cells(QWidget* parent) : QWidget(parent) {}

		void setCells(std::vector<Cell> cells, const QSize& size)
		{
			_cells = std::move(cells);
			setFixedSize(size);
			update();
		}
		const std::vector<Cell>& cells() const { return _cells; }

	protected:
		void paintEvent(QPaintEvent*) override
		{
			QPainter painter(this);
			for (const Cell& cell : _cells)
				paintCell(painter, cell.rect, cell.rgb, cell.mark);
		}

		void mouseReleaseEvent(QMouseEvent* event) override
		{
			const Cell* pressed = _pressed.isNull() ? nullptr : at(_pressed);
			_pressed = {};
			const Cell* cell = at(event->position().toPoint());
			if (event->button() == Qt::LeftButton && cell && cell == pressed && clicked)
			{
				const Cell copy = *cell; // the click can put other cells here
				clicked(copy, event->modifiers());
			}
		}
		void mousePressEvent(QMouseEvent* event) override
		{
			if (event->button() == Qt::LeftButton)
				_pressed = event->position().toPoint();
		}

		bool event(QEvent* event) override
		{
			if (event->type() != QEvent::ToolTip)
				return QWidget::event(event);
			const auto* help = static_cast<QHelpEvent*>(event);
			const Cell* cell = at(help->pos());
			if (cell && hint)
				QToolTip::showText(help->globalPos(), hint(cell->rgb), this, cell->rect);
			else
				QToolTip::hideText();
			return true;
		}

	private:
		const Cell* at(const QPoint& position) const
		{
			const auto found = std::find_if(_cells.begin(), _cells.end(), [&](const Cell& cell) { return cell.rect.contains(position); });
			return found == _cells.end() ? nullptr : &*found;
		}

		std::vector<Cell> _cells;
		QPoint _pressed;
	};

	class Picker final : public QDialog
	{
	public:
		Picker(QWidget* parent, const QColor& old, const QString& noColourText = QStringLiteral("&No color")) : QDialog(parent), _old(old.isValid() ? static_cast<int>(old.rgb() & 0xFFFFFF) : none)
		{
			setObjectName(QStringLiteral("alexandriteTabColour"));
			setFont(dialogFont(font()));

			_cells = new Cells(this);
			_cells->setObjectName(QStringLiteral("cells"));
			_cells->hint = [this](int rgb) { return describe(rgb, withNearby()); };
			_cells->clicked = [this](const Cells::Cell& cell, Qt::KeyboardModifiers keys)
			{
				if (!cell.isGrey)
					return choose(cell.rgb, keys);
				_grey = cell.rgb;
				setOption(greyKey, hex(_grey));
				showCells();
			};
			_oldSwatch = swatch(QStringLiteral("Old color"), QStringLiteral("oldColour"));
			_newSwatch = swatch(QStringLiteral("New color"), QStringLiteral("newColour"));

			_palettes = new QComboBox(this);
			_palettes->setAccessibleName(QStringLiteral("Palette"));
			_filter = new QLineEdit(this);
			_filter->setToolTip(QStringLiteral("Show only the colors with this text in their name"));
			_filter->setPlaceholderText(QStringLiteral("Filter by name"));
			showHintClearly(_filter);
			_filter->setClearButtonEnabled(true);
			_filter->setFixedWidth(150);
			_named = new QCheckBox(QStringLiteral("M&ark named"), this);
			_named->setToolTip(QStringLiteral("Mark named colors with \"!\""));
			_nearby = new QCheckBox(QStringLiteral("N&earby"), this);
			_nearby->setToolTip(QStringLiteral("Give the other colors the name of the nearest named one. The mark tells how near it is:\n"
				"\"!\" very near\n\".\" near\n\"..\" farther away"));
			_nearby->setEnabled(false);
			_more = new QPushButton(this);
			_more->setFixedWidth(45);
			_noColour = new QPushButton(noColourText, this);
			_cancel = new QPushButton(QStringLiteral("Cancel"), this);
			for (QPushButton* button : { _more, _noColour, _cancel })
				button->setAutoDefault(false); // Enter in the filter must not remove the colour
			for (QPushButton* button : { _noColour, _cancel })
				button->setMinimumWidth(110);

			_box = new QVBoxLayout(this);
			_box->setContentsMargins(margin, margin, margin, margin);
			_box->setSpacing(margin);
			_box->setSizeConstraint(QLayout::SetFixedSize);
			_box->addWidget(_cells);

			bool isNumber = false;
			const int grey = option(greyKey).toString().mid(1).toInt(&isNumber, 16);
			_grey = isNumber && red(grey) == green(grey) && green(grey) == blue(grey) ? grey : 0;
			listPalettes(option(lastKey).toString());
			_isAdvanced = option(moreKey, false).toBool();
			arrange();

			connect(_palettes, &QComboBox::activated, this, [this](int index)
			{
				if (index == _palettes->count() - 1)
					choosePalettes();
				else
					setOption(lastKey, _palettes->currentText());
				_shown = _palettes->currentText();
				showCells();
			});
			connect(_filter, &QLineEdit::textChanged, this, [this] { showCells(); });
			connect(_named, &QCheckBox::toggled, this, [this](bool isOn) { _nearby->setEnabled(isOn); showCells(); });
			connect(_nearby, &QCheckBox::toggled, this, [this] { showCells(); });
			connect(_more, &QPushButton::clicked, this, [this]()
			{
				_isAdvanced = !_isAdvanced;
				setOption(moreKey, _isAdvanced);
				_filter->clear();
				_named->setChecked(false);
				_nearby->setChecked(false);
				arrange();
			});
			connect(_noColour, &QPushButton::clicked, this, [this] { _result = none; accept(); });
			connect(_cancel, &QPushButton::clicked, this, &QDialog::reject);
		}

		int colour() const { return _result; } // an RGB value, or none

	protected:
		void showEvent(QShowEvent* event) override
		{
			QDialog::showEvent(event);
			centre(); // Qt's own place is another one, and the first change would make the window jump
		}

	private:
		bool withNearby() const { return _isAdvanced && _named->isChecked() && _nearby->isChecked(); }

		Cells* swatch(const QString& title, const QString& name)
		{
			auto* cell = new Cells(this);
			cell->setObjectName(name);
			cell->hint = [this, title](int rgb) { return title + QLatin1Char('\n') + describe(rgb, withNearby()); };
			cell->clicked = [this](const Cells::Cell& c, Qt::KeyboardModifiers keys) { choose(c.rgb, keys); };
			return cell;
		}

		static void setSwatch(Cells* cell, int rgb)
		{
			std::vector<Cells::Cell> cells;
			if (rgb != none)
				cells.push_back({ QRect(0, 0, 49, 29), rgb, {}, false });
			cell->setCells(std::move(cells), QSize(50, 30));
		}

		void choose(int rgb, Qt::KeyboardModifiers keys)
		{
			keys &= Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier;
			_result = rgb;
			if (keys == Qt::NoModifier)
				return accept();
			if (keys == Qt::ControlModifier)
				QApplication::clipboard()->setText(describe(rgb, withNearby()));
			setSwatch(_newSwatch, rgb);
		}

		static QStringList activePalettes()
		{
			const QStringList wanted = option(activeKey).toString().split(QLatin1Char('|'));
			QStringList active, all;
			for (const Palette& palette : palettes())
			{
				all.append(QString::fromLatin1(palette.name));
				if (wanted.contains(all.last()))
					active.append(all.last());
			}
			return active.isEmpty() ? all : active;
		}

		void listPalettes(const QString& selected)
		{
			const QStringList active = activePalettes();
			_palettes->clear();
			_palettes->addItems(active);
			_palettes->addItem(QStringLiteral("Choose palettes..."));
			_palettes->setCurrentIndex(std::max(0, static_cast<int>(active.indexOf(selected))));
			_shown = _palettes->currentText();
		}

		void choosePalettes()
		{
			QDialog dialog(this);
			dialog.setObjectName(QStringLiteral("alexandritePalettes"));
			dialog.setWindowTitle(QStringLiteral("Palettes in the list"));
			dialog.setFont(font()); // a window does not take it from its parent
			auto* list = new QListWidget(&dialog);
			const QStringList active = activePalettes();
			for (const Palette& palette : palettes())
			{
				auto* item = new QListWidgetItem(QString::fromLatin1(palette.name), list);
				item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
				item->setCheckState(active.contains(item->text()) ? Qt::Checked : Qt::Unchecked);
			}
			list->setMinimumSize(list->sizeHintForColumn(0) + 30, list->sizeHintForRow(0) * list->count() + 10);
			auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
			for (QAbstractButton* button : buttons->buttons())
				button->setIcon({}); // no other button has one
			auto* box = new QVBoxLayout(&dialog);
			box->addWidget(list);
			box->addWidget(buttons);
			const auto chosen = [list]()
			{
				QStringList names;
				for (int i = 0; i < list->count(); ++i)
				{
					if (list->item(i)->checkState() == Qt::Checked)
						names.append(list->item(i)->text());
				}
				return names;
			};
			connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
			connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
			connect(list, &QListWidget::itemChanged, &dialog, [&]() // at least one
			{
				QPushButton* ok = buttons->button(QDialogButtonBox::Ok);
				ok->setEnabled(!chosen().isEmpty());
				ok->setToolTip(ok->isEnabled() ? QString() : QStringLiteral("Tick at least one palette"));
			});
			if (dialog.exec() == QDialog::Accepted)
				setOption(activeKey, chosen().join(QLatin1Char('|')));
			listPalettes(_shown);
			setOption(lastKey, _palettes->currentText());
		}

		// CudaText's two forms: one row of buttons, or two rows with all options
		void arrange()
		{
			delete _controls;
			_controls = new QGridLayout;
			_controls->setSpacing(6);
			_box->addLayout(_controls);
			for (QWidget* widget : std::initializer_list<QWidget*>{ _palettes, _filter, _named, _nearby, _newSwatch })
				widget->setVisible(_isAdvanced);
			_more->setToolTip(_isAdvanced ? QStringLiteral("Fewer options") : QStringLiteral("More options: palettes, and names of colors"));
			_more->setAccessibleName(_isAdvanced ? QStringLiteral("Fewer options") : QStringLiteral("More options"));
			_more->setText(_isAdvanced ? QStringLiteral("&<<") : QStringLiteral("&>>"));
			setWindowTitle(_isAdvanced ? QStringLiteral("Colors (Shift+Click to preview. Ctrl+Click to copy data)") : QStringLiteral("Colors"));
			_controls->setColumnStretch(3, 1);
			if (_isAdvanced)
			{
				_controls->addWidget(_palettes, 0, 0, 1, 3);
				_controls->addWidget(_newSwatch, 0, 5);
				_controls->addWidget(_noColour, 0, 6);
				_controls->addWidget(_filter, 1, 0);
				_controls->addWidget(_named, 1, 1);
				_controls->addWidget(_nearby, 1, 2);
				_controls->addWidget(_more, 1, 4);
				_controls->addWidget(_oldSwatch, 1, 5);
				_controls->addWidget(_cancel, 1, 6);
				_palettes->setFocus();
			}
			else
			{
				_controls->addWidget(_more, 0, 0);
				_controls->addWidget(_oldSwatch, 0, 4);
				_controls->addWidget(_noColour, 0, 5);
				_controls->addWidget(_cancel, 0, 6);
				_cancel->setFocus();
			}
			setSwatch(_oldSwatch, _old);
			setSwatch(_newSwatch, _result);
			showCells();
		}

		void showCells()
		{
			const std::vector<Palette>& all = palettes();
			const auto found = std::find_if(all.begin(), all.end(), [this](const Palette& p) { return _shown == QLatin1String(p.name); });
			const Palette& palette = found == all.end() ? all.front() : *found;
			const Rows rows = coloursOf(palette, _grey), greys = parse(palette.greys);
			const auto widest = [](const Rows& r)
			{
				std::size_t count = 0;
				for (const std::vector<int>& row : r)
					count = std::max(count, row.size());
				return static_cast<int>(count);
			};
			const int width = std::max({ widest(rows) * palette.cellWidth, widest(greys) * palette.greyWidth, minPaletteWidth });
			const QString filter = _isAdvanced ? _filter->text() : QString();
			const bool isMarked = _isAdvanced && _named->isChecked();

			std::vector<Cells::Cell> cells;
			int top = 0;
			for (const std::vector<int>& row : rows)
			{
				int left = (width - palette.cellWidth * static_cast<int>(row.size())) / 2;
				for (const int rgb : row)
				{
					const QRect rect(left, top, palette.cellWidth, palette.cellHeight);
					left += palette.cellWidth;
					if (rgb == none)
						continue;
					const Name name = nameOf(rgb, withNearby());
					if (!filter.isEmpty() && !name.text.contains(filter, Qt::CaseInsensitive))
						continue;
					QString mark;
					if (isMarked && name.rgb != none)
						mark = name.distance <= 3 ? QStringLiteral("!") : name.distance <= 9 ? QStringLiteral(".") : QStringLiteral("..");
					cells.push_back({ rect, rgb, mark, false });
				}
				top += palette.cellHeight;
			}
			for (const std::vector<int>& row : greys)
			{
				int left = (width - palette.greyWidth * static_cast<int>(row.size())) / 2;
				for (const int rgb : row)
				{
					cells.push_back({ QRect(left, top, palette.greyWidth, palette.greyHeight), rgb, rgb == _grey ? QStringLiteral("^") : QString(), true });
					left += palette.greyWidth;
				}
				top += palette.greyHeight;
			}
			_cells->setCells(std::move(cells), QSize(width + 2, top + 2)); // the last borders
			const QSize before = size();
			_box->activate();
			if (isVisible() && size() != before)
				centre();
		}

		// The palettes have very different sizes
		void centre()
		{
			const QRect place = parentWidget()->screen()->availableGeometry();
			QRect r = frameGeometry();
			r.moveCenter(parentWidget()->frameGeometry().center());
			r.moveLeft(std::max(place.left(), std::min(r.left(), place.right() - r.width())));
			r.moveTop(std::max(place.top(), std::min(r.top(), place.bottom() - r.height())));
			move(r.topLeft());
		}

		int _old;
		int _result = none;
		int _grey = 0;
		bool _isAdvanced = false;
		QString _shown;
		Cells* _cells;
		Cells* _oldSwatch;
		Cells* _newSwatch;
		QComboBox* _palettes;
		QLineEdit* _filter;
		QCheckBox* _named;
		QCheckBox* _nearby;
		QPushButton* _more;
		QPushButton* _noColour;
		QPushButton* _cancel;
		QVBoxLayout* _box;
		QGridLayout* _controls = nullptr;
	};

	// From Notepad_plus_msgs.h and menuCmdID.h
	constexpr unsigned int NPPMSG = 0x0400 + 1000;
	constexpr unsigned int NPPM_GETCURRENTVIEW = NPPMSG + 88;
	constexpr unsigned int NPPM_ISDARKMODEENABLED = NPPMSG + 107;
	constexpr unsigned int NPPM_GETTABCOLORID = NPPMSG + 114;
	constexpr int IDM_VIEW_TAB_COLOUR_NONE = 44110;

	using SetColour = void(void*, int);
	SetColour* setColour() { static const auto set = exported<SetColour>("_ZN10DocTabView22setIndividualTabColourEP6Bufferi"); return set; }

	// From VerticalFileSwitcherListView.cpp
	constexpr int bufferRole = Qt::UserRole + 1;
	constexpr int colourRole = Qt::UserRole + 4;

	int viewOf(const QTabBar* bar) { return bar->objectName() == QLatin1String("subTabBar") ? 1 : 0; }
	int colourId(const QTabBar* bar, int index) { return static_cast<int>(askNpp(NPPM_GETTABCOLORID, viewOf(bar), index, -1)); }
	QTabBar* currentBar() { return nppWindow() ? barOfView(nppWindow(), static_cast<int>(askNpp(NPPM_GETCURRENTVIEW, 0, 0, 0))) : nullptr; }

	void refreshList(const void* document, int id)
	{
		const QList<QTreeWidget*> lists = nppWindow()->findChildren<QTreeWidget*>();
		for (QTreeWidget* list : lists)
		{
			for (QTreeWidgetItemIterator i(list); *i; ++i)
			{
				const QVariant shown = (*i)->data(0, bufferRole);
				if (shown.metaType() != QMetaType::fromType<quintptr>() || shown.value<quintptr>() != reinterpret_cast<quintptr>(document))
					continue;
				(*i)->setData(0, colourRole, id);
				for (int column = 0; column < list->columnCount(); ++column)
					(*i)->setBackground(column, QBrush());
			}
		}
	}

	void pick(void* document)
	{
		QWidget* window = nppWindow();
		const auto find = [&](int& tab) -> QTabBar*
		{
			for (const int view : { 0, 1 })
			{
				QTabBar* bar = barOfView(window, view);
				for (tab = 0; bar && tab < bar->count(); ++tab)
				{
					if (bar->tabData(tab).value<void*>() == document)
						return bar;
				}
			}
			return nullptr;
		};
		int tab = 0;
		const QTabBar* bar = window ? find(tab) : nullptr;
		if (!bar)
			return;
		Picker picker(window, tabColour(bar, tab));
		if (picker.exec() != QDialog::Accepted || !find(tab)) // the file can be gone by now
			return;
		const int id = picker.colour() == none ? -1 : customColour | picker.colour();
		setColour()(document, id);
		refreshList(document, id);
		for (const int view : { 0, 1 }) // a cloned document is in both
		{
			if (QTabBar* shown = barOfView(window, view))
				shown->update();
		}
	}

	bool isPreset(const QAction* action)
	{
		const int id = action->data().toInt();
		return id > IDM_VIEW_TAB_COLOUR_NONE && id <= IDM_VIEW_TAB_COLOUR_NONE + 5;
	}
	bool isRemove(const QAction* action) { return action->data().toInt() == IDM_VIEW_TAB_COLOUR_NONE; }
}

std::optional<QColor> pickColour(QWidget* parent, const QColor& old, const QString& noColourText)
{
	Picker picker(parent, old, noColourText);
	if (picker.exec() != QDialog::Accepted)
		return {};
	return picker.colour() == none ? QColor() : colourOf(picker.colour());
}

QColor tabColour(const QTabBar* bar, int index)
{
	static const auto parameters = exported<void*()>("_ZN13NppParameters18getInstancePointerEv");
	static const auto preset = exported<unsigned int(void*, int, bool, bool)>("_ZN13NppParameters21getIndividualTabColorEibb");
	const int id = index < 0 ? -1 : colourId(bar, index);
	if (id < 0)
		return {};
	if (id & customColour)
		return colourOf(id & 0xFFFFFF);
	if (!parameters || !preset)
		return {};
	const unsigned int c = preset(parameters(), id, askNpp(NPPM_ISDARKMODEENABLED, 0, 0, 1) != 0, true);
	return QColor(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF);
}

void addTabColour(QMenu* menu)
{
	if (!setColour())
		return;
	constexpr char itemName[] = "alexandriteSetTabColour";
	constexpr char removeName[] = "alexandriteRemoveTabColour";
	const QTabBar* bar = currentBar();
	const bool hasColour = bar && colourId(bar, bar->currentIndex()) != -1;

	QAction* place = nullptr; // what the new entry goes before
	QAction* remove = nullptr;
	bool isSubmenu = false;
	const QList<QAction*> actions = menu->actions();
	for (QAction* action : actions)
	{
		if (action->objectName() == QLatin1String(itemName))
			continue;
		if (action->objectName() == QLatin1String(removeName))
		{
			action->setVisible(hasColour);
			continue;
		}
		// The menu of a tab has the colours in a submenu of their own
		const QList<QAction*> inner = action->menu() ? action->menu()->actions() : QList<QAction*>();
		const bool isColours = std::any_of(inner.begin(), inner.end(), isPreset)
			&& std::all_of(inner.begin(), inner.end(), [](const QAction* a) { return isPreset(a) || isRemove(a) || a->isSeparator(); });
		if (!isPreset(action) && !isColours)
			continue;
		action->setVisible(false);
		if (place)
			continue;
		place = action;
		isSubmenu = isColours;
		const auto found = std::find_if(inner.begin(), inner.end(), isRemove);
		remove = found == inner.end() ? nullptr : *found;
	}
	if (!place || menu->findChild<QAction*>(QLatin1String(itemName), Qt::FindDirectChildrenOnly))
		return;

	auto* set = new QAction(QStringLiteral("Set Tab Color..."), menu);
	set->setObjectName(QLatin1String(itemName));
	QObject::connect(set, &QAction::triggered, set, []()
	{
		const QTabBar* current = currentBar();
		void* document = current ? current->tabData(current->currentIndex()).value<void*>() : nullptr;
		// Later: the menu of an inactive tab makes that one current only while its command runs
		QTimer::singleShot(0, nppWindow(), [document] { pick(document); });
	});
	menu->insertAction(place, set);
	if (isSubmenu && remove)
	{
		auto* entry = new QAction(remove->text(), menu);
		entry->setObjectName(QLatin1String(removeName));
		entry->setVisible(hasColour);
		QObject::connect(entry, &QAction::triggered, remove, &QAction::trigger);
		menu->insertAction(place, entry);
	}
}

QColor documentListColour(const QWidget* view, const QModelIndex& index)
{
	if (!qobject_cast<const QTreeWidget*>(view) || !index.isValid())
		return {};
	const QModelIndex first = index.siblingAtColumn(0);
	if (first.data(bufferRole).metaType() != QMetaType::fromType<quintptr>())
		return {};
	const int id = first.data(colourRole).toInt();
	if (id < 0 || !(id & customColour))
		return {};
	// As light and as strong as Notepad++ makes its own colours there, so that the text stays readable
	const QColor colour = colourOf(id & 0xFFFFFF);
	const bool isDark = view->palette().color(QPalette::Base).lightnessF() < 0.5;
	const float strength = isDark ? 60 / 240.0f : 150 / 240.0f;
	return QColor::fromHslF(std::max(0.0f, colour.hslHueF()), std::min(colour.hslSaturationF(), strength), isDark ? 60 / 240.0f : 210 / 240.0f);
}

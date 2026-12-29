// SPDX-License-Identifier: GPL-3.0-or-later
// "Live preview", "Keep font size" and the dark/light filter beside the theme list of the Style Configurator.
//
// Unlike alexandrite.cpp this is compiled against the headers of Notepad++, because a preview has to put back unsaved
// style changes, which only Notepad++'s own objects hold. So it fits only the build of Notepad++ it was compiled for:
// it compares the build ID first, and does nothing if that differs.

#include "Parameters.h"
#include "WordStyleDlg.h"

#include "npp-build-id.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QListView>
#include <QListWidget>
#include <QMouseEvent>
#include <QSettings>
#include <QStandardItemModel>
#include <QTimer>

#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <typeinfo>

#include <link.h>

namespace
{
	// Some of what is needed is private. This is the standard's own way around that: access is not checked in an
	// explicit instantiation. First, the path of the loaded theme, to which saving writes.
	template <auto Member>
	struct LoadedTheme
	{
		friend const std::wstring& loadedThemePath(const NppParameters& params) { return (params.*Member)._path; }
	};
	const std::wstring& loadedThemePath(const NppParameters& params);
	template struct LoadedTheme<&NppParameters::_pXmlUserStylerDoc>;

	// The dialog's own copy of the global styles. Its next change replaces the ones in use with this.
	template <StyleArray WordStyleDlg::* Member>
	struct DialogStyles
	{
		friend StyleArray& dialogStyles(WordStyleDlg& dialog) { return dialog.*Member; }
	};
	StyleArray& dialogStyles(WordStyleDlg& dialog);
	template struct DialogStyles<&WordStyleDlg::_globalStyles>;

	// The object behind the window. NppDialogWidget (StaticDialog.cpp) is a QDialog with only this pointer added;
	// build-id.cmake stops the build if that changes.
	WordStyleDlg* dialogBehind(QWidget* window)
	{
		if (std::strcmp(typeid(*window).name(), "15NppDialogWidget") != 0)
			return nullptr;
		StaticDialog* owner = *reinterpret_cast<StaticDialog**>(reinterpret_cast<char*>(static_cast<QDialog*>(window)) + sizeof(QDialog));
		return owner && typeid(*owner) == typeid(WordStyleDlg) ? static_cast<WordStyleDlg*>(owner) : nullptr;
	}

	QByteArray runningBuildId()
	{
		QByteArray id;
		dl_iterate_phdr([](dl_phdr_info* info, size_t, void* result) -> int
		{
			for (int i = 0; i < info->dlpi_phnum; ++i)
			{
				const auto& header = info->dlpi_phdr[i];
				if (header.p_type != PT_NOTE)
					continue;
				const char* at = reinterpret_cast<const char*>(info->dlpi_addr + header.p_vaddr);
				const char* end = at + header.p_memsz;
				const size_t align = header.p_align == 8 ? 8 : 4;
				const auto padded = [align](size_t size) { return (size + align - 1) & ~(align - 1); };
				while (at + sizeof(ElfW(Nhdr)) <= end)
				{
					const auto* note = reinterpret_cast<const ElfW(Nhdr)*>(at);
					const char* name = at + sizeof(*note);
					const char* content = at + padded(sizeof(*note) + note->n_namesz);
					if (note->n_type == NT_GNU_BUILD_ID && note->n_namesz == 4 && !std::memcmp(name, "GNU", 4))
					{
						*static_cast<QByteArray*>(result) = QByteArray(content, note->n_descsz).toHex();
						return 1;
					}
					at = content + padded(note->n_descsz);
				}
			}
			return 1; // the first one is the program itself
		}, &id);
		return id;
	}

	// Dark: the background is darker than the text. Empty if the file does not tell.
	std::optional<bool> isDarkTheme(const std::wstring& path)
	{
		NppXml::NewDocument doc;
		if (!NppXml::loadFile(&doc, path))
			return std::nullopt;

		const NppXml::Element root = NppXml::firstChildElement(&doc, "NotepadPlus");
		const NppXml::Element styles = NppXml::firstChildElement(root, "GlobalStyles");
		for (NppXml::Element style = NppXml::firstChildElement(styles, "WidgetStyle"); style; style = NppXml::nextSiblingElement(style, "WidgetStyle"))
		{
			if (NppXml::intAttribute(style, "styleID", -1) != STYLE_DEFAULT)
				continue;
			const char* text = NppXml::attribute(style, "fgColor");
			const char* background = NppXml::attribute(style, "bgColor");
			if (!text || !background)
				return std::nullopt;
			const auto brightness = [](const char* hex)
			{
				const unsigned long rgb = std::strtoul(hex, nullptr, 16);
				return 299 * ((rgb >> 16) & 0xFF) + 587 * ((rgb >> 8) & 0xFF) + 114 * (rgb & 0xFF);
			};
			return brightness(background) < brightness(text);
		}
		return std::nullopt;
	}

	Style* defaultStyle() { return NppParameters::getInstance().getGlobalStylers().findByID(STYLE_DEFAULT); }

	int defaultFontSize()
	{
		const Style* style = defaultStyle();
		return style ? style->_fontSize : STYLE_NOT_USED;
	}

	void redraw() { ::SendMessage(nppMainWindow(), WM_UPDATESCINTILLAS, TRUE, 0); }

	class ThemeChooser final : public QObject
	{
	public:
		ThemeChooser(QComboBox* combo, QHBoxLayout* row, QStandardItemModel* model, QListView* list, const QString& settingsFile)
			: QObject(combo), _combo(combo), _model(model), _list(list), _popup(list->window()), _settingsFile(settingsFile)
		{
			setObjectName(QStringLiteral("alexandriteThemes"));
			QWidget* parent = combo->parentWidget();
			_show = new QComboBox(parent);
			_show->setObjectName(QStringLiteral("themeFilterCombo"));
			_show->addItems({ QStringLiteral("All themes"), QStringLiteral("Dark only"), QStringLiteral("Light only") });
			_show->setToolTip(QStringLiteral("Which themes the list offers, by their background. The selected theme always stays in it."));
			_preview = new QCheckBox(QStringLiteral("Live preview"), parent);
			_preview->setObjectName(QStringLiteral("themePreviewCheck"));
			_preview->setToolTip(QStringLiteral("Show each theme in the editor while moving through the open list. Moving the mouse out of the list, or Esc, puts the old one back."));
			_keepSize = new QCheckBox(QStringLiteral("Keep font size"), parent);
			_keepSize->setObjectName(QStringLiteral("keepFontSizeCheck"));
			_keepSize->setToolTip(QStringLiteral("Use the current font size of the Default Style in the other theme too. \"Save & Close\" then writes it to that theme."));
			int at = row->indexOf(combo);
			for (QWidget* widget : { static_cast<QWidget*>(_show), static_cast<QWidget*>(_preview), static_cast<QWidget*>(_keepSize) })
				row->insertWidget(++at, widget);

			const QSettings settings(settingsFile, QSettings::IniFormat);
			_preview->setChecked(settings.value(previewKey, true).toBool());
			_keepSize->setChecked(settings.value(keepSizeKey, true).toBool());
			const QString show = settings.value(showKey).toString();
			_show->setCurrentIndex(show == darkValue ? dark : show == lightValue ? light : all);
			_sizeBefore = defaultFontSize();
			filter();

			connect(_preview, &QCheckBox::toggled, this, [this]() { save(); });
			connect(_keepSize, &QCheckBox::toggled, this, [this]() { save(); });
			connect(_show, &QComboBox::currentIndexChanged, this, [this]() { filter(); save(); });
			connect(model, &QStandardItemModel::rowsInserted, this, [this]() { QTimer::singleShot(0, this, [this]() { filter(); }); });

			_delay.setSingleShot(true);
			_delay.setInterval(60); // not every theme that the mouse passes over
			connect(&_delay, &QTimer::timeout, this, [this]() { if (_popup->isVisible()) preview(_next); });
			connect(combo, &QComboBox::highlighted, this, [this](int index) { if (_popup->isVisible()) start(index); });
			// Comes before "activated", at which Notepad++ loads the picked theme
			connect(combo, &QComboBox::currentIndexChanged, this, [this]()
			{
				_sizeBefore = defaultFontSize();
				filter();
			});
			// Notepad++ connected to this first, so the theme is loaded by now
			connect(combo, &QComboBox::activated, this, [this]() { picked(); });
			// Counting in rows, Qt gets it wrong when some are hidden, and the list jumps under the mouse
			list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
			_popup->installEventFilter(this);
			list->viewport()->installEventFilter(this);
			combo->window()->installEventFilter(this);
		}

		bool eventFilter(QObject* object, QEvent* event) override
		{
			if (object == _combo->window())
			{
				// Cancelling puts back the saved styles, so the preview has to be gone by then
				if (event->type() == QEvent::Close && putBack())
					redraw();
			}
			else if (object == _popup && event->type() == QEvent::Show)
				_isAway = true; // until the mouse moves over the list
			else if (object == _popup && event->type() == QEvent::Hide)
			{
				_delay.stop();
				// Qt closes the list first and only then tells what was picked. The styles have to be back for that,
				// but drawing them can wait: after a pick it would only flash the old theme.
				if (putBack())
					QTimer::singleShot(0, this, []() { redraw(); });
				_sizeBefore = defaultFontSize();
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
				{
					// The row may still be the highlighted one, and Qt then does not tell
					const QModelIndex index = _list->indexAt(_list->viewport()->mapFromGlobal(mouse));
					if (index.isValid())
					{
						_isAway = false;
						start(index.row());
					}
				}
			}
			return QObject::eventFilter(object, event);
		}

	private:
		enum Show { all, dark, light };

		struct Before
		{
			std::wstring _path;
			LexerStylerArray _languages;
			StyleArray _globals;
			int _fontSize;
		};

		void start(int index)
		{
			_next = index;
			_delay.start();
		}

		void leave()
		{
			if (_isAway || !_popup->isVisible())
				return;
			_isAway = true;
			_delay.stop();
			if (putBack())
				redraw();
		}

		// Only the editors and panels show the previewed theme. The dialog, its unsaved changes included, stays as it is.
		void preview(int index)
		{
			NppParameters& params = NppParameters::getInstance();
			ThemeSwitcher& themes = params.getThemeSwitcher();
			if (!_preview->isChecked() || index < 0 || static_cast<size_t>(index) >= themes.size())
				return;

			// Notepad++ reports a file that it cannot read, which is for a pick and not for passing over it
			const std::wstring path = themes.getElementFromIndex(index).second;
			NppXml::NewDocument readable;
			if (index == _combo->currentIndex() || !NppXml::loadFile(&readable, path))
			{
				if (putBack())
					redraw();
				return;
			}

			if (!_before)
				_before = Before{ loadedThemePath(params), params.getLStylerArray(), params.getGlobalStylers(), defaultFontSize() };
			if (!params.reloadStylers(path.c_str()))
				return;
			keepSize(_before->_fontSize);
			redraw();
		}

		// Whether there was a preview
		bool putBack()
		{
			if (!_before)
				return false;
			const Before before = std::move(*_before);
			_before.reset();
			NppParameters& params = NppParameters::getInstance();
			params.reloadStylers(before._path.c_str());
			params.getLStylerArray() = before._languages;
			params.getGlobalStylers() = before._globals;
			return true;
		}

		// Whether the loaded theme had another size
		bool keepSize(int size) const
		{
			Style* style = defaultStyle();
			if (!style || size <= 0 || style->_fontSize == size || !_keepSize->isChecked())
				return false;
			style->_fontSize = size;
			return true;
		}

		void picked()
		{
			WordStyleDlg* dialog = dialogBehind(_combo->window());
			Style* shown = dialog ? dialogStyles(*dialog).findByID(STYLE_DEFAULT) : nullptr;
			if (!shown || !keepSize(_sizeBefore))
				return;
			shown->_fontSize = _sizeBefore;
			redraw();
			// Makes the dialog read the style again, for its box with the size
			if (auto* styles = _combo->window()->findChild<QListWidget*>(QStringLiteral("stylesList")))
				Q_EMIT styles->currentRowChanged(styles->currentRow());
		}

		// Hidden rows are also disabled, because the arrow keys and the wheel on the closed box skip only those.
		// The selected theme stays, and so does one that cannot be read: picking it tells why.
		void filter()
		{
			ThemeSwitcher& themes = NppParameters::getInstance().getThemeSwitcher();
			const int show = _show->currentIndex();
			for (int i = 0; i < _model->rowCount() && static_cast<size_t>(i) < themes.size(); ++i)
			{
				bool isShown = true;
				if (show != all && i != _combo->currentIndex())
				{
					const std::optional<bool> isDark = isDarkTheme(themes.getElementFromIndex(i).second);
					isShown = !isDark || *isDark == (show == dark);
				}
				_model->item(i)->setEnabled(isShown);
				_list->setRowHidden(i, !isShown);
			}
		}

		void save() const
		{
			if (_settingsFile.isEmpty())
				return;
			QSettings settings(_settingsFile, QSettings::IniFormat);
			settings.setValue(previewKey, _preview->isChecked());
			settings.setValue(keepSizeKey, _keepSize->isChecked());
			const int show = _show->currentIndex();
			settings.setValue(showKey, show == dark ? darkValue : show == light ? lightValue : QLatin1String("all"));
		}

		static constexpr QLatin1String previewKey{ "ThemeList/livePreview" };
		static constexpr QLatin1String keepSizeKey{ "ThemeList/keepFontSize" };
		static constexpr QLatin1String showKey{ "ThemeList/show" };
		static constexpr QLatin1String darkValue{ "dark" };
		static constexpr QLatin1String lightValue{ "light" };

		QComboBox* _combo;
		QStandardItemModel* _model;
		QListView* _list;
		QWidget* _popup;
		QString _settingsFile;
		QComboBox* _show;
		QCheckBox* _preview;
		QCheckBox* _keepSize;
		QTimer _delay;
		std::optional<Before> _before;
		int _sizeBefore = STYLE_NOT_USED;
		int _next = -1;
		bool _isAway = true;
	};
}

// Called by alexandrite.cpp. False if this was compiled for another build of Notepad++.
extern "C" __attribute__((visibility("default"))) bool alexandriteAddThemeTools(QComboBox* combo, const QString& settingsFile)
{
	if (runningBuildId() != NPP_BUILD_ID)
		return false;
	auto* row = combo->window()->findChild<QHBoxLayout*>(QStringLiteral("themeLayout"));
	auto* model = qobject_cast<QStandardItemModel*>(combo->model());
	auto* list = qobject_cast<QListView*>(combo->view());
	if (!row || row->indexOf(combo) < 0 || !model || !list || combo->findChild<QObject*>(QStringLiteral("alexandriteThemes")))
		return true;
	new ThemeChooser(combo, row, model, list, settingsFile);
	return true;
}

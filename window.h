// SPDX-License-Identifier: GPL-3.0-or-later
// The settings window. Every change shows and is saved at once, so there is no OK: Undo Changes goes back to how things
// were when the window was opened.
#pragma once

#include <QDialog>
#include <QHash>
#include <QMap>
#include <QVariant>

class QCheckBox;
class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSlider;
class QSpinBox;

class SettingsWindow final : public QDialog
{
	Q_OBJECT
public:
	static void open(QWidget* parent);

protected:
	bool event(QEvent* event) override;
	bool eventFilter(QObject* object, QEvent* event) override;

private:
	using Values = QMap<QByteArray, QVariant>;

	explicit SettingsWindow(QWidget* parent);
	QWidget* toolbarPage();
	QWidget* textPage();
	QWidget* sizeRow(const char* key, int min, int max, const QString& suffix, const QString& name, QLabel* note = nullptr);
	QCheckBox* option(const QString& text, const char* key, bool fallback, const char* twin = nullptr);
	void fit();
	void place();

	void load();           // what the settings say, into the controls
	void loadButtons();    // the list of the toolbar buttons
	void loadCommands();   // what the search offers
	void showSearchNote(); // why the search offers nothing
	void addFound(const QModelIndex& index);
	void sizeChanged(const char* key, int value);
	void updateFooter();
	void showModified();
	void showRowButtons();
	static Values values();
	void put(const Values& values);

	struct SizeControl { QSlider* slider; QSpinBox* box; };
	struct CheckControl { QCheckBox* box; bool fallback; const char* twin; };

	Values _before;
	QMap<QByteArray, SizeControl> _sizes;
	QMap<QByteArray, CheckControl> _checks;
	QHash<QString, QCheckBox*> _buttonBoxes;
	QWidget* _buttonArea = nullptr;
	QGridLayout* _buttonGrid = nullptr;
	QLineEdit* _search = nullptr;
	QLabel* _searchNote = nullptr;
	QLabel* _iconLabel = nullptr;
	QLabel* _addLabel = nullptr;
	QLabel* _smallIcons = nullptr;
	QLabel* _tabPoints = nullptr;
	QPushButton* _modified = nullptr;
	QComboBox* _place = nullptr;
	QWidget* _sample = nullptr;
	QComboBox* _rowButtons = nullptr;
	QLabel* _rowButtonsNote = nullptr;
	QPushButton* _undo = nullptr;
	QPushButton* _defaults = nullptr;
	bool _isLoading = false;
};

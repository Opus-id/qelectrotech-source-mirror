/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef PIDSELECTIONOPTIONSWIDGET_H
#define PIDSELECTIONOPTIONSWIDGET_H

#include "../ElementsCollection/elementslocation.h"

#include <PropertiesEditor/propertieseditorwidget.h>

#include <QIcon>
#include <QList>
#include <QPointer>
#include <QSet>
#include <QStringList>

class Element;
class QComboBox;
class QFormLayout;

/**
	@brief The PidSelectionOptionsWidget class
	The type, the options and the status of works of several symbols at once:
	the "Type and options" section of the P&ID tab of a selection
	(PidSelectionWidget), as ElementOptionsWidget is that of one symbol.
	- the type: the symbols which can replace all of them, when each has a
	  P&ID tab;
	- the options every symbol offers, with the values they all have
	  (ElementOptionsWidget::sharedOptions());
	- the status of works, for the symbols which have one.
	A list shows the value the symbols share. When they differ it says so,
	and offers first the values they have, a line, then the others; left
	alone, it changes nothing. A value picked goes to every symbol at once,
	in one undo step.
*/
class PidSelectionOptionsWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidSelectionOptionsWidget(const QList<Element *> &elements,
										   QWidget *parent = nullptr);

			/// @p elements has at least one symbol with options or a status of
			/// works: this section is shown
		static bool isWanted(const QList<Element *> &elements);

		void setElements(const QList<Element *> &elements);

		void apply() override {}
		void reset() override {updateUi();}
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// The list of the types, or nullptr
		QComboBox *typeList() const {return listOf(typeKey());}
			/// The list of the option @p name, or nullptr
		QComboBox *comboFor(const QString &name) const {return listOf(optionKey(name));}
			/// The list of the status of works, or nullptr
		QComboBox *statusList() const {return listOf(statusKey());}

	signals:
			/// A value picked is about to be given to the symbols: what is
			/// pending elsewhere in the panel goes first
		void aboutToApply();
			/// The symbols were changed by this section
		void applied();

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
			/// A line of a list
		struct Entry
		{
			QString text;
			QVariant data;
			QIcon icon;
			QString tool_tip;
		};
			/// A list and what it edits
		struct Row
		{
			QString key;
			QString label;
			QList<Entry> entries;
				/// The lines of @a entries the symbols have now
			QSet<int> present;
				/// The symbols differ, though one line only may be in the list
			bool mixed = false;
			QString tool_tip;
			QComboBox *list = nullptr;
		};

		static QString typeKey() {return QStringLiteral("type");}
		static QString optionKey(const QString &name) {return QStringLiteral("option:") + name;}
		static QString statusKey() {return QStringLiteral("status");}

		QList<Element *> elements() const;
		QList<Element *> withStatus() const;
		QList<Row> rows();
		Row typeRow();
		QList<Row> optionRows() const;
		Row statusRow() const;
		void fillList(const Row &row);
		QComboBox *listOf(const QString &key) const;
		void picked(const QString &key, int index);
		void refreshLater();

		QFormLayout *m_layout = nullptr;
		QList<QPointer<Element>> m_elements;
			/// The rows shown, their list with them
		QList<Row> m_rows;
			/// The symbol of each line of the list of the types (Entry::data)
		QList<ElementsLocation> m_types;
		bool m_refresh_pending = false;
};

#endif // PIDSELECTIONOPTIONSWIDGET_H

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
#ifndef PIDSELECTIONDATAWIDGET_H
#define PIDSELECTIONDATAWIDGET_H

#include <PropertiesEditor/propertieseditorwidget.h>
#include <pidcodification.h>

#include <QList>
#include <QPointer>

class Element;
class QETProject;
class QFormLayout;

/**
	@brief The PidSelectionDataWidget class
	The data of several symbols at once: the "Data" section of the P&ID tab
	of a selection (PidSelectionWidget), as ElementDataWidget is that of one
	symbol. It has a line for each datum every symbol has (sharedFields()),
	and a list offers the values the options of every symbol allow.

	A line shows the value the symbols share, or says that they differ: in
	grey for a text, a number and a list (PidValueList), half ticked for a
	check box. Left alone it changes nothing; a value typed, picked or ticked
	goes to every symbol, in one undo step, with the text of a spare kept in
	its crate under those which become one.
*/
class PidSelectionDataWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidSelectionDataWidget(const QList<Element *> &elements,
										QWidget *parent = nullptr);

			/// The data which are a line of every symbol of @p elements
			/// (ElementDataWidget::fieldsOf()), as the project declares them
		static QList<PidCodification::DataField> sharedFields(const QList<Element *> &elements);
			/// There is one at least: this section is shown
		static bool isWanted(const QList<Element *> &elements);

			/// Edit @p elements, forgetting any pending change
		void setElements(const QList<Element *> &elements);

		void apply() override;
		void reset() override {updateUi();}
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// The section has lines now
		bool hasLines() const {return !m_rows.isEmpty();}
			/// The field of the information @p key (a QLineEdit, a QComboBox
			/// or a QCheckBox), nullptr when there is none
		QWidget *fieldOf(const QString &key) const;

	signals:
			/// The symbols were changed by this section
		void applied();
			/// The symbols were read again: the section may have come to have
			/// lines, or to have none
		void refreshed();

	private:
		struct Row
		{
			PidCodification::DataField field;
			QWidget *editor = nullptr;
				/// What the editor was given: while it has it, the line was
				/// not touched
			QString shown;
			Qt::CheckState state = Qt::Unchecked;
			bool mixed = false;
		};

		QList<Element *> elements() const;
		void buildRows(const QList<PidCodification::DataField> &fields);
		void fillRow(Row &row, const QList<Element *> &edited);
		static bool isTouched(const Row &row);
		static QString valueOf(const Row &row, const QString &held);
		void fieldDone();
		void refreshLater();

		QFormLayout *m_form = nullptr;
		QList<QPointer<Element>> m_elements;
		QPointer<QETProject> m_project;
		QList<Row> m_rows;
		bool m_refresh_pending = false;
};

#endif // PIDSELECTIONDATAWIDGET_H

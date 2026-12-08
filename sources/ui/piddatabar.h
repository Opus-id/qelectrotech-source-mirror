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
#ifndef PIDDATABAR_H
#define PIDDATABAR_H

#include "pidnextpipe.h"
#include "pidnextpipelists.h"

#include <QComboBox>
#include <QHash>
#include <QObject>
#include <QPointer>

class Conductor;
class Diagram;
class Element;
class QETProject;
class QLabel;

/**
	@brief The PidCodeList class
	A list of the "P&ID data" toolbar: closed, it shows the code alone
	(Qt::UserRole + 1 of the item, its text without it), so that seven lists
	hold on one toolbar; open, the code and the name, as the panel of a pipe
	(decision of the user, 07/12/2026).
*/
class PidCodeList : public QComboBox
{
		Q_OBJECT

	public:
			/// The role of the text shown by the list closed
		static constexpr int shortRole() { return PidNextPipeLists::shortRole(); }

		explicit PidCodeList(QWidget *parent = nullptr);
			/// The text the list shows closed
		QString shownText() const;
			/// The list open as wide as its longest item
		void showPopup() override;

	protected:
		void paintEvent(QPaintEvent *event) override;
};

/**
	@brief The PidDataBar class
	The widgets of the "P&ID data" toolbar (step 9b-2a of the P&ID fork), as
	Revit shows the properties of what comes next: a title, then seven lists,
	Fluid, Piping class, Material, PN, DN, Kind of line and Unit, each with
	its short title. They show and set what the next pipe drawn and the next
	symbol placed in the project shown take (PidNextPipe), by the rules of
	PidNextPipeLists, which the panel "Next pipe" follows too: the codes of
	the codification of the project, an empty entry first, which gives
	nothing. A piping class of the project chosen gives its material and its
	PN; the DN offered are those of the material, in the range of the class.
	Each widget is one of the toolbar widgets of the window
	(DiagramToolbarSettings::widgetIds()); hidden by default since the panel
	shows the next pipe (step 9b-2e).

	With something selected on the folio shown, as the Properties palette of
	Revit (decision of 06/12/2026): the lists show what the selection has in
	common, none for a field which differs, and a choice changes it only, by
	the functions of its panels: the pipes selected, and the line of an
	inline symbol selected (ElementLineWidget::linePipes()), as the page of a
	pipe line does (PipePropertiesWidget), their line following; the symbols
	which have a tag, their unit, as the page of a selection does
	(PidSelectionTagWidget), nothing numbered. The setting of the next pipe
	is left as it is, and shown again once nothing is selected. A list which
	means nothing for the selection is greyed, the empty entry changes
	nothing (decisions of 07/12/2026); so are the DN for a reducer, and the
	class, material and PN for a spec break, which the symbol breaks by
	nature. Nothing for a wire or an electrical symbol.
*/
class PidDataBar : public QObject
{
		Q_OBJECT

	public:
		using Field = PidNextPipeLists::Field;
		static constexpr Field Fluid = PidNextPipeLists::Fluid;
		static constexpr Field PipingClass = PidNextPipeLists::PipingClass;
		static constexpr Field Material = PidNextPipeLists::Material;
		static constexpr Field NominalPressure = PidNextPipeLists::NominalPressure;
		static constexpr Field Nominal = PidNextPipeLists::Nominal;
		static constexpr Field LineKind = PidNextPipeLists::LineKind;
		static constexpr Field Unit = PidNextPipeLists::Unit;

		explicit PidDataBar(QWidget *parent);

			/// The ids of its widgets, in their order: the title, then the
			/// lists, in the order of Field
		static QStringList widgetIds();
			/// The id of the widget of the list @p field
		static QString widgetId(Field field);
		QWidget *widget(const QString &id) const { return m_widgets.value(id); }

			/// Show the setting of @p project, nothing without one
		void setProject(QETProject *project);
		QETProject *project() const { return m_project; }
			/// Follow the selection of @p diagram, the folio shown, a folio
			/// of the project shown (setProject())
		void setDiagram(Diagram *diagram);

			/// The list of @p field, and the title
		QComboBox *list(Field field) const { return m_lists.value(field); }
		QLabel *title() const { return m_title; }

			/// Something is selected: the lists show it and change it
		bool editsSelection() const { return m_editing; }
			/// The pipes a choice changes, with their line, and the symbols
			/// whose unit it changes
		QList<Conductor *> editedPipes() const;
		QList<Element *> editedSymbols() const;

	signals:
			/// What a change of the selection says, as its panel would
		void said(const QString &message);

	private:
		void fill();
		void picked(Field field);
		QString codeOf(Field field) const;
		void showTip(Field field);
		bool fieldEnabled(Field field) const;
			/// What is selected read again: the pipes and symbols edited,
			/// what they share
		void readSelection();
			/// readSelection() once what changes them is done
		void readLater();
			/// A choice in the list of @p field given to the selection
		void changeSelection(Field field);

		QPointer<QETProject> m_project;
		QHash<QString, QWidget *> m_widgets;
		QHash<Field, QComboBox *> m_lists;
		QLabel *m_title = nullptr;
		bool m_filling = false;

		QWidget *m_window = nullptr;
		QPointer<Diagram> m_diagram;
		bool m_editing = false;
		QList<QPointer<Conductor>> m_pipes;
		QList<QPointer<Element>> m_symbols;
			/// The pipes and the symbols selected, which the title counts
		int m_pipes_selected = 0;
		int m_symbols_selected = 0;
			/// A reducer, a spec break among the symbols selected
		bool m_reducer = false;
		bool m_spec_break = false;
			/// The fields, material or PN, which the piping class of every
			/// pipe edited gives, greyed (step 9f-c); the class of the first
			/// one, for the tool tip
		QList<Field> m_by_class;
		QString m_class_code;
			/// What the selection shares, and the fields where it differs
		PidNextPipe::Setting m_shared;
		QList<Field> m_mixed;
		bool m_read_pending = false;
};

#endif // PIDDATABAR_H

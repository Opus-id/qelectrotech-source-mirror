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
#ifndef PIDSELECTIONNOZZLESWIDGET_H
#define PIDSELECTIONNOZZLESWIDGET_H

#include "../pidcodification.h"
#include "../pipeconnection.h"
#include "../undocommand/fillunsizedpipescommand.h"

#include <PropertiesEditor/propertieseditorwidget.h>

#include <QList>
#include <QMap>
#include <QPointer>
#include <QStringList>

#include <optional>

class Element;
class QETProject;
class QComboBox;
class QGridLayout;
class QLabel;
class QToolButton;

/**
	@brief The PidSelectionNozzlesWidget class
	The section "Nozzles" of a selection of several symbols (step 5l-1e), as
	ElementNozzlesWidget for one: a line per nozzle, by name, which every
	symbol has, with its connection, its size and the drawing of its
	connection. A value they share is shown; when they differ, that they do,
	and nothing changes until one is given. The rules are those of one symbol:
	- a size is greyed when the nozzle of one of them follows its pipe, or is
	  a side of a reducer, whose size resizes its line, with questions;
	- a link stands beside a header when each symbol has it and they have the
	  same first nozzle. It is linked when it is in every symbol: the first
	  nozzle then gives its value to the others of its symbol, those the
	  section does not show included. Clicked, it links or unlinks them all;
	- a size given goes to the pipes without a size of the lines.
	A gesture is one undo step. In the window which waits for Apply, what the
	lists show is what Apply would give.
*/
class PidSelectionNozzlesWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidSelectionNozzlesWidget(const QList<Element *> &elements, QWidget *parent = nullptr);

			/// The names of the nozzles every one of @p elements has, by name
		static QStringList sharedNames(const QList<Element *> &elements);
			/// There is one: the section is worth showing
		static bool isWanted(const QList<Element *> &elements);

		void setElements(const QList<Element *> &elements);
		bool hasLines() const {return !m_rows.isEmpty();}

			/// The lists of the nozzle @p name, or nullptr
		QComboBox *connectionFor(const QString &name) const;
		QComboBox *sizeFor(const QString &name) const;
		QComboBox *markFor(const QString &name) const;
			/// The link of the header @p which, or nullptr
		QToolButton *linkFor(NozzleLink which) const {return m_links.value(which);}
			/// What was said of the last value given
		QString message() const;

		void apply() override;
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

	signals:
			/// The nozzles were read again: there may be lines or none
		void refreshed();

	private:
			/// The line of a nozzle
		struct Row
		{
			QString name;
			QLabel *label = nullptr;
			QComboBox *connection = nullptr;
			QComboBox *size = nullptr;
			QComboBox *mark = nullptr;
				/// The size shown, and whether one was typed since
			QString shown;
			bool typed = false;
		};
			/// What the user gave a nozzle, not applied yet
		struct Given
		{
			std::optional<PipeConnection::Type> connection;
			std::optional<PipeConnection::MarkChoice> mark;
			std::optional<QString> size;
				/// The size was given before the connection, which converts it
			bool size_first = false;
		};
			/// The nozzles of a symbol once given what is pending
		struct State
		{
			NozzleDiameters diameters;
			NozzleConnections connections;
			NozzleMarks marks;
			NozzleLinks unlinked;
				/// The sizes its nozzles give their lines
			QList<FillUnsizedPipesCommand::NozzleSize> sizes;
		};

		QList<Element *> elements() const;
		PidCodification codification() const;
		Row *rowOf(const QString &name);
		void buildRows(const QStringList &names, NozzleLinks offered);
		void showRows();
		void showMessage(const QStringList &notes);
			/// The links linked now in every symbol, or by a click
		NozzleLinks linkedNow() const;
		State stateOf(Element *element, NozzleLinks linked, const PidCodification &codes,
					  QStringList *notes) const;
			/// The change what is pending makes, or nullptr; what is to be
			/// said of it in @p notes
		QUndoCommand *change(QStringList *notes) const;
			/// Something was given: applied when live, else shown
		void given();
		void sizeLeft(const QString &name);
		void refreshLater();

		QList<QPointer<Element>> m_elements;
		QPointer<QETProject> m_project;
		QGridLayout *m_layout = nullptr;
		QLabel *m_message = nullptr;
		QList<Row> m_rows;
		QMap<NozzleLink, QToolButton *> m_links;
			/// The headers which have a link
		NozzleLinks m_offered;
		QMap<QString, Given> m_given;
			/// The links clicked, not applied yet: linked or not
		QMap<NozzleLink, bool> m_clicked;
		bool m_refresh_pending = false;
};

#endif // PIDSELECTIONNOZZLESWIDGET_H

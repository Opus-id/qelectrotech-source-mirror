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
#ifndef ELEMENTLINEWIDGET_H
#define ELEMENTLINEWIDGET_H

#include "abstractelementpropertieseditorwidget.h"

#include <QList>

class Conductor;
class PipePropertiesWidget;
class Terminal;

/**
	@brief The ElementLineWidget class
	A section of the P&ID tab of an inline symbol, "Line" (step 10-h, E2):
	the line number, fluid, piping class, material, diameter and nominal
	pressure of the line it stands on, typed without leaving the symbol. It
	is the page of a pipe line in its fields of the line only
	(PipePropertiesWidget::Fields::Line), on the pipes either side of the
	symbol (Terminal::nearestPipes(): with a pipe of no length between two
	symbols placed against each other, the pipes beyond): its rules, its
	steps of undo and what it says are those of that page. Whatever is typed
	goes on the pipes; the symbol keeps nothing (step 5l-1j): no attribute,
	nothing in the file of the symbol.

	For a symbol a line runs through, of two nozzles (Element::pipeRun():
	a valve, an inline instrument, a spec break), or a reducer, with at least
	one pipe on either side. Not for a tee or a cross, whose branch is
	another line, nor for equipment. What the symbol breaks by nature is read
	only: the two DN of a reducer, typed on its nozzles; the piping class,
	material and nominal pressure either side of a spec break.
*/
class ElementLineWidget : public AbstractElementPropertiesEditorWidget
{
		Q_OBJECT
	public:
		explicit ElementLineWidget(Element *element, QWidget *parent = nullptr);

			/// Whether @p element is a symbol the section is for, with a pipe
		static bool isWanted(const Element *element);
			/// The two nozzles of @p element its line runs through, the large
			/// one of a reducer first when it says which; none when it is not
			/// a symbol the section is for
		static QList<Terminal *> sides(const Element *element);
			/// The pipes either side of @p element (Terminal::nearestPipes())
		static QList<Conductor *> linePipes(const Element *element);

		void setElement(Element *element) override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// The fields of the line, for the tests
		PipePropertiesWidget *page() const { return m_page; }

	private:
			/// The fields the symbol breaks shown read only, the others
			/// editable
		void fixFields();

		PipePropertiesWidget *m_page = nullptr;
};

#endif // ELEMENTLINEWIDGET_H

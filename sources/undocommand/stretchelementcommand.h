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
#ifndef STRETCHELEMENTCOMMAND_H
#define STRETCHELEMENTCOMMAND_H

#include "../ElementsCollection/elementslocation.h"
#include "../conductorprofile.h"
#include "../qetgraphicsitem/conductor.h"

#include <QCoreApplication>
#include <QDomDocument>
#include <QFont>
#include <QList>
#include <QPointF>
#include <QPointer>
#include <QSizeF>
#include <QUndoCommand>

class DynamicElementTextItem;
class Element;
class ElementTextItemGroup;

/**
	@brief The StretchElementCommand class
	Give a placed symbol which stretches (ElementStretch), such as a tank,
	another width or height.

	The collection of the project takes a copy of the symbol at that size,
	the same file name in a folder named after the size, next to the symbol:
	import/tanks/tank.elmt gives import/tanks/200x150/tank.elmt. Two elements
	of the same size share the copy, and any version of QElectroTech draws
	it. At the size of the symbol itself, the element takes the symbol again.

	The copies stay in the project on undo, as an imported symbol does; those
	no element uses go when the project is cleaned.
*/
class StretchElementCommand : public QUndoCommand
{
		Q_DECLARE_TR_FUNCTIONS(StretchElementCommand)

	public:
			/// The command which gives the symbol of @p element the size the
			/// nearest to @p wanted (ElementStretch::size()). nullptr when it
			/// has it already, or cannot take it: @p refusal then says why.
			/// @p dragged: the sides of the symbol, before it is turned or
			/// mirrored, which go away from the opposite ones; those stay in
			/// place, the element moves for it. Without any, the axis and the
			/// bottom stay, and the element where it is.
		static StretchElementCommand *toSize(Element *element, const QSizeF &wanted,
											 QString *refusal = nullptr, Qt::Edges dragged = {});
			/// The symbol the sizes of @p element are worked out from: its own,
			/// or the one it is a copy of, in the project else in the library.
			/// Null when it is in neither.
		static ElementsLocation origin(const Element *element);
			/// Why an element without origin() keeps its size
		static QString noOriginText();

		void undo() override;
		void redo() override;

	private:
		struct Symbol
		{
			ElementsLocation location;
				/// Put back in the project if it was cleaned meanwhile
			QDomDocument definition;
			void embed() const;
		};
		struct TextPlace
		{
			QPointer<DynamicElementTextItem> text;
			QPointF pos;
			QFont font;
			qreal width;
		};
		struct Route
		{
			QPointer<Conductor> conductor;
			ConductorProfilesGroup profiles;
			bool text_moved;
			QPointF text_pos;
		};

		StretchElementCommand(Element *element, const Symbol &symbol, const QPointF &pos);

		QPointer<Element> m_element;
		Symbol m_old, m_new;
		QPointF m_old_pos, m_new_pos;
		QList<TextPlace> m_texts;
		QList<QPair<QPointer<ElementTextItemGroup>, QPointF>> m_groups;
		QList<Route> m_routes;
};

#endif // STRETCHELEMENTCOMMAND_H

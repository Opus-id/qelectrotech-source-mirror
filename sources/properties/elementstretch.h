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
#ifndef ELEMENT_STRETCH_H
#define ELEMENT_STRETCH_H

#include "elementoptions.h"

#include <QDomDocument>
#include <QDomElement>
#include <QPointF>
#include <QSizeF>
#include <QStringList>
#include <QUuid>

/**
	@brief The ElementStretch class
	How a symbol such as a tank is given another width and height: between
	which lines its drawing stretches. Without it a symbol has one size.

	In a definition (.elmt), a <stretch> block says it:
	@code
	<stretch>
	    <x from="-60" to="60" min="40"/>
	    <y from="-85" to="85"/>
	</stretch>
	@endcode
	<x> holds two vertical lines, left and right, <y> two horizontal ones, top
	and bottom; a direction left out does not stretch. min is the least
	distance between the two lines, two grid steps when it is not written.
	beyond is the length of the body past its lines, such as the two heads of
	a vessel: the size told to the user counts it (shownSize()).

	The copy a project holds of a symbol at another size has the same block,
	with its lines where they are now, and an attribute "origin": the path of
	that symbol in the collection of the project. Another size is always
	worked out from it, never from the copy (StretchElementCommand).

	stretched() works out the definition at another size:
	- the axis of the symbol and its bottom line stay in place, so the width
	  changes by two grid steps and the height by one;
	- a point between the two lines keeps its relative place, a point beyond
	  moves with the nearest line: a dished head keeps its height;
	- a terminal between the lines goes to the nearest point of the grid, one
	  step at least from a corner. The line drawn from a terminal goes with it,
	  and still ends on the arc it ended on;
	- what is drawn outside the body and reaches none of its corners, as the
	  flange of a manhole, keeps its size and goes with its terminal;
	- a text is moved, never stretched; so are the strokes of a letter
	  (attribute "readable").

	Some parts are a pattern the drawing repeats: the plates of a lamella pack,
	the diffusers of an aeration ramp. Every one of them carries the attribute
	repeat="x:20", drawn every 20 units across (y: down), at the size of the
	definition. A longer body has more patterns at the same step, a shorter one
	fewer, one at least: the pattern itself keeps its size in that direction.
	What is left of the length is shared between both ends. Two patterns of the
	same step are told apart by a name: repeat="x:20:nozzles". No terminal goes
	in a pattern.

	A body which leans, as the same lamella pack, has the attribute slant on
	the block: the way its sides go to the right for one unit down. It keeps
	it at any height, its bottom line staying in place. Its left and right
	lines are where its sides meet its bottom line. Its terminals, if any, are
	on that line: higher, the grid may put them beside the side.

	A version of QElectroTech that knows nothing of this draws the symbol at
	the size of its definition.
*/
class ElementStretch
{
	public:
			/// The grid of the folio, in units of a definition
		static constexpr qreal grid = 10;

			/// The two lines of a direction
		struct Direction
		{
			qreal from = 0;
			qreal to = 0;
				/// The least distance between the lines
			qreal min = 0;
				/// The length of the body past the lines, both sides together
			qreal beyond = 0;

			bool isValid() const { return to > from; }
			qreal length() const { return to - from; }
			bool operator==(const Direction &other) const;
		};

			/// Left and right lines; not valid: the width does not change
		Direction horizontal;
			/// Top and bottom lines; not valid: the height does not change
		Direction vertical;
			/// In the copy of a symbol at another size: the path of that
			/// symbol in the collection of the project
		QString origin;
			/// How far the sides of the body go to the right for one unit
			/// down; 0, they are upright
		qreal slant = 0;

			/// Whether the symbol has one size only
		bool isEmpty() const { return !horizontal.isValid() && !vertical.isValid(); }

			/// Reads the <stretch> block of @p definition. A direction whose
			/// lines cannot be read, or are not in order, is left out.
		void fromXml(const QDomElement &definition);
			/// The <stretch> block, to append to a definition
		QDomElement toXml(QDomDocument &document) const;

			/// The distance between the lines of each direction, 0 for one
			/// that does not stretch
		QSizeF size() const;
			/// The size of the body, what is past the lines counted: the one
			/// told to the user
		QSizeF shownSize() const;
			/// The distance between the lines which gives the body the size
			/// @p shown
		QSizeF sizeFor(const QSizeF &shown) const;
			/// The size nearest to @p wanted the symbol may take: a whole
			/// number of steps away from its own, not under the minimum
		QSizeF allowed(const QSizeF &wanted) const;

			/// @p definition at the size allowed() gives for @p wanted, its
			/// terminals with the uuid they had and its own uuid made from the
			/// old one and the size: the same size gives the same symbol.
			/// A plain copy when the size does not change.
		static QDomDocument stretched(const QDomElement &definition, const QSizeF &wanted);
			/// The uuid stretched() gives the symbol @p uuid at the size @p size
		static QUuid uuidAt(const QUuid &uuid, const QSizeF &size);
			/// The same lines for a drawing moved by @p offset
		ElementStretch translated(const QPointF &offset) const;
			/// Where the point @p point of the drawing goes when its lines
			/// become those of @p to
		QPointF mapped(const QPointF &point, const ElementStretch &to) const;
			/// The point @p point of an upright body, where it is in this one
			/// which leans (slant)
		QPointF leaned(const QPointF &point) const;
			/// The names of two terminals which came to the same place from
			/// two different ones between @p before and @p after, or an empty
			/// list. A terminal the options @p resolved hide does not count.
		static QStringList meetingTerminals(const QDomElement &before, const QDomElement &after,
											const ElementOptions::Choices &resolved = {});

		bool operator==(const ElementStretch &other) const;
		bool operator!=(const ElementStretch &other) const { return !(*this == other); }
};

#endif

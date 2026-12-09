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
#ifndef PIDLINEMAGNET_H
#define PIDLINEMAGNET_H

#include <QLineF>
#include <QList>
#include <QPointer>
#include <QPointF>

class Conductor;
class Element;
class QGraphicsLineItem;
class QGraphicsScene;
class Terminal;

/**
	@brief The PidLineMagnet class
	The magnet of the lines (P&ID, step 8r-4 a, b): a symbol of a line (a
	valve, a check valve, a reducer, a mark on the line, a tee or a cross by
	their straight run: Element::pipeRun(), or a reducer) placed or dragged
	with the mouse near a straight segment of a pipe comes onto its axis,
	its two nozzles of the run on the pipe, so that the drop breaks it
	there (autoBreakConductors()). It turns a quarter by itself when its run
	lies across the segment, horizontal or vertical. Only when the two
	nozzles of the run are free, and only a pipe of no symbol moved. The
	segment caught is shown while the mouse moves. The magnet of the
	nozzles comes first; Ctrl held places without either.
	A symbol of two nozzles at a right angle (an angle valve, an angle
	safety valve), free, comes the same way onto a bend of a pipe, one
	nozzle on each of its two segments (10-d-2): turned and mirrored as
	it must, its own top kept up when it can, else on a side, never on a
	segment; the drop breaks the pipe there.
*/
class PidLineMagnet
{
	public:
		struct Snap
		{
				/// What brings the run of the symbol onto the axis of the
				/// segment, once turned by turn
			QPointF step;
				/// From find(), 90 when the symbol must turn a quarter
				/// first, else 0; from catchOn(), the quarter it took, -90
				/// or 90; on a bend, the turn it takes, from -90 to 180
			qreal turn = 0;
				/// On a bend: whether the symbol changes its horizontal
				/// mirror, and its vertical one (Element::setMirror())
			bool flip_h = false;
			bool flip_v = false;
				/// Caught on a bend: segment and segment2 are its two
			bool bend = false;
			QPointer<Conductor> pipe;
				/// The segment caught, on the folio
			QLineF segment;
			QLineF segment2;
			bool isNull() const { return pipe.isNull(); }
		};

			/// The two nozzles of the straight run of @p element facing away
			/// from each other, both free (no pipe yet), whose axis is
			/// horizontal when @p horizontal, vertical otherwise; false when
			/// it has none such
		static bool run(const Element *element, bool horizontal, Terminal **first, Terminal **second);
			/// The nearest straight segment within @p radius (in units of the
			/// folio) of the middle of a run of @p element, which the run
			/// fits on; @p moved are the symbols placed or dragged, whose
			/// pipes are never caught. Null when none, or @p radius is not
			/// positive
		static Snap find(Element *element, qreal radius, const QList<Element *> &moved);
			/// find(), and the quarter turn it asks for given to @p element
			/// (Element rotation, about its point of insertion), with the
			/// mirrors on a bend: the step then left to do. The quarter
			/// turn makes it stand or lie, its top on the left or up
			/// (PidOrientation::uprightTurn(), step 9b-2f): the turn of the
			/// snap returned is -90 or 90. A symbol turned which then finds
			/// nothing is turned back. Null when nothing is caught.
		static Snap catchOn(Element *element, qreal radius, const QList<Element *> &moved);
			/// What catchOn() gave @p element by @p snap taken back: its
			/// turn and its mirrors
		static void takeBack(Element *element, const Snap &snap);

		static void mark(const Snap &snap);
		static void clearMark();
			/// The segment shown as caught; null when none
		static QLineF marked();
			/// The second segment shown, on a bend; null when none
		static QLineF markedSecond();

	private:
		static QGraphicsLineItem *s_line;
		static QGraphicsLineItem *s_line2;
		static QPointer<QGraphicsScene> s_line_folio;
};

#endif // PIDLINEMAGNET_H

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
#include "pidlinemagnet.h"

#include "diagram.h"
#include "pidorientation.h"
#include "properties/terminaldata.h"
#include "qet.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"

#include <QColor>
#include <QGraphicsLineItem>
#include <QGraphicsScene>
#include <QPainterPath>
#include <QPen>
#include <QRectF>

QGraphicsLineItem *PidLineMagnet::s_line = nullptr;
QGraphicsLineItem *PidLineMagnet::s_line2 = nullptr;
QPointer<QGraphicsScene> PidLineMagnet::s_line_folio;

namespace {
	/// Two values nearer than this, in units of the folio, are one
constexpr qreal kSame = 0.01;

	/// A symbol of a line: its straight run (a tee, a cross, a valve...), or
	/// a reducer, whose two nozzles are its run all the same
QList<Terminal *> runNozzles(const Element *element)
{
	QList<Terminal *> nozzles;
	const QStringList names = element->pipeRun();
	int pipe_nozzles = 0;
	for (Terminal *terminal : element->terminals()) {
		if (terminal->medium() == TerminalData::Pipe) {
			++pipe_nozzles;
		}
	}
	const bool reducer = element->isReducer() && pipe_nozzles == 2;
	for (Terminal *terminal : element->terminals())
	{
		if (terminal->medium() != TerminalData::Pipe) {
			continue;
		}
		if (reducer || names.contains(terminal->baseName())) {
			nozzles << terminal;
		}
	}
	return nozzles;
}

	/// A nozzle with no pipe yet, which may take one
bool isFree(const Terminal *terminal)
{
	return terminal->isVisible() && terminal->hasRoomForWire() && terminal->conductors().isEmpty();
}

	/// The way @p orientation points, one unit long
QPointF way(Qet::Orientation orientation)
{
	switch (orientation) {
		case Qet::North: return QPointF(0, -1);
		case Qet::East:  return QPointF(1, 0);
		case Qet::South: return QPointF(0, 1);
		case Qet::West:  return QPointF(-1, 0);
	}
	return QPointF();
}

	/// @p p, rounded to a whole number of units on each axis
QPointF rounded(const QPointF &p)
{
	return QPointF(qRound(p.x()), qRound(p.y()));
}

	/// @p p of a symbol, mirrored left to right when @p mirror, then turned
	/// by @p quarters quarters, clockwise on the folio: where the symbol
	/// puts it, from its point of insertion (Element::setMirror())
QPointF placed(const QPointF &p, int quarters, bool mirror)
{
	const QPointF m(mirror ? -p.x() : p.x(), p.y());
	switch (((quarters % 4) + 4) % 4) {
		case 1: return QPointF(-m.y(), m.x());
		case 2: return QPointF(-m.x(), -m.y());
		case 3: return QPointF(m.y(), -m.x());
	}
	return m;
}

	/// The two nozzles of an angle symbol: two pipe nozzles only, at a right
	/// angle, both free; the symbol of a line (its run of two: an angle
	/// valve) or of the valve family (an angle safety valve, which has no
	/// run). @p across faces east or west, @p along north or south
bool angleNozzles(const Element *element, Terminal **across, Terminal **along)
{
	QList<Terminal *> nozzles;
	for (Terminal *terminal : element->terminals()) {
		if (terminal->medium() == TerminalData::Pipe) {
			nozzles << terminal;
		}
	}
	if (nozzles.size() != 2 || !isFree(nozzles[0]) || !isFree(nozzles[1])
		|| (element->pipeRun().size() != 2 && element->pidFamily() != QLatin1String("valve"))) {
		return false;
	}
	const auto sideways = [](const Terminal *t) {
		return t->orientation() == Qet::East || t->orientation() == Qet::West;
	};
	if (sideways(nozzles[0]) == sideways(nozzles[1])) {
		return false;
	}
	*across = sideways(nozzles[0]) ? nozzles[0] : nozzles[1];
	*along = sideways(nozzles[0]) ? nozzles[1] : nozzles[0];
	return true;
}

	/**
		The nearest bend of a pipe within @p radius of the corner of
		@p element, an angle symbol (angleNozzles()), which it fits on: one
		nozzle on each of its two segments, the symbol turned and mirrored
		as it must, its own top up when it can, else on a side (never on a
		segment, where a nozzle is); among those, the mirror it has, then the
		least turn. Pipes of @p moved are never caught.
	*/
PidLineMagnet::Snap findBend(Element *element, qreal radius, const QList<Element *> &moved)
{
	PidLineMagnet::Snap nearest;
	Diagram *folio = element->diagram();
	Terminal *across = nullptr, *along = nullptr;
	if (!folio || !angleNozzles(element, &across, &along)) {
		return nearest;
	}
		//The symbol as it is drawn: its nozzles, their ways and its corner,
		//where their axes cross, from its point of insertion
	const QPointF at_a = element->mapFromScene(across->dockConductor());
	const QPointF at_b = element->mapFromScene(along->dockConductor());
	const QPointF way_a = rounded(element->mapFromScene(across->dockConductor() + way(across->orientation())) - at_a);
	const QPointF way_b = rounded(element->mapFromScene(along->dockConductor() + way(along->orientation())) - at_b);
	if (qAbs(way_a.x()) + qAbs(way_a.y()) != 1 || qAbs(way_b.x()) + qAbs(way_b.y()) != 1
		|| QPointF::dotProduct(way_a, way_b) != 0) {
		return nearest;
	}
	const QPointF corner = way_a.x() != 0 ? QPointF(at_b.x(), at_a.y()) : QPointF(at_a.x(), at_b.y());
	const qreal reach_a = QLineF(corner, at_a).length();
	const qreal reach_b = QLineF(corner, at_b).length();
	const QPointF corner_now = element->mapToScene(corner);
		//What it has now, as a mirror left to right and a turn
	const bool mirror_now = element->hasHorizontalMirror() != element->hasVerticalMirror();
	const int quarters_now = qRound(element->rotation() / 90)
							 + (element->hasVerticalMirror() ? 2 : 0);

	qreal nearest_distance = 0;
	const QRectF area(corner_now.x() - radius, corner_now.y() - radius, 2 * radius, 2 * radius);
	for (QGraphicsItem *item : folio->items(area))
	{
		Conductor *pipe = qgraphicsitem_cast<Conductor *>(item);
		if (!pipe || !pipe->isVisible() || pipe->medium() != TerminalData::Pipe || pipe->endsTouch()
			|| moved.contains(pipe->terminal1->parentElement())
			|| moved.contains(pipe->terminal2->parentElement())) {
			continue;
		}
		const QPainterPath path = pipe->path();
		for (int i = 1 ; i + 1 < path.elementCount() ; ++i)
		{
			const QPointF before = pipe->mapToScene(QPointF(path.elementAt(i - 1).x, path.elementAt(i - 1).y));
			const QPointF bend = pipe->mapToScene(QPointF(path.elementAt(i).x, path.elementAt(i).y));
			const QPointF after = pipe->mapToScene(QPointF(path.elementAt(i + 1).x, path.elementAt(i + 1).y));
			const qreal distance = QLineF(corner_now, bend).length();
			if (distance > radius || (!nearest.isNull() && distance >= nearest_distance)) {
				continue;
			}
			const QLineF one(bend, before), two(bend, after);
			const QPointF u = rounded(QPointF(one.dx(), one.dy()) / qMax(one.length(), kSame));
			const QPointF v = rounded(QPointF(two.dx(), two.dy()) / qMax(two.length(), kSame));
				//Two segments at a right angle, along the axes
			if (qAbs(u.x()) + qAbs(u.y()) != 1 || qAbs(v.x()) + qAbs(v.y()) != 1
				|| QPointF::dotProduct(u, v) != 0
				|| qAbs(one.dx() * one.dy()) > kSame || qAbs(two.dx() * two.dy()) > kSame) {
				continue;
			}
			int best_score = -100;
			int best_quarters = 0;
			bool best_mirror = false;
			for (const bool mirror : {false, true}) {
				for (int quarters = 0 ; quarters < 4 ; ++quarters)
				{
					const QPointF a = placed(way_a, quarters, mirror);
					const QPointF b = placed(way_b, quarters, mirror);
					const bool a_on_one = a == u && b == v;
					const bool a_on_two = a == v && b == u;
					if (!a_on_one && !a_on_two) {
						continue;
					}
						//Each nozzle on its segment
					if (reach_a > (a_on_one ? one.length() : two.length()) + kSame
						|| reach_b > (a_on_one ? two.length() : one.length()) + kSame) {
						continue;
					}
						//Its top up first, then the mirror it has, then the
						//least turn
					const int up = qRound(-placed(QPointF(0, -1), quarters, mirror).y());
					const int turn = ((quarters - quarters_now) % 4 + 4) % 4;
					const int score = up * 100 + (mirror == mirror_now ? 10 : 0)
									  - (turn == 0 ? 0 : (turn == 2 ? 2 : 1));
					if (score > best_score) {
						best_score = score;
						best_quarters = quarters;
						best_mirror = mirror;
					}
				}
			}
			if (best_score == -100) {
				continue;
			}
			nearest = PidLineMagnet::Snap();
			nearest.pipe = pipe;
			nearest.bend = true;
			nearest.segment = QLineF(bend, before);
			nearest.segment2 = QLineF(bend, after);
				//Given as a horizontal mirror and a turn: a vertical mirror
				//it has goes, so the turn is from its rotation alone
			const int turn = ((best_quarters - qRound(element->rotation() / 90)) % 4 + 4) % 4;
			nearest.turn = turn == 3 ? -90 : turn * 90;
			nearest.flip_v = element->hasVerticalMirror();
			nearest.flip_h = element->hasHorizontalMirror() != best_mirror;
			nearest.step = bend - placed(corner, best_quarters, best_mirror) - element->pos();
			nearest_distance = distance;
		}
	}
	return nearest;
}
}

/**
	@brief PidLineMagnet::run
	See the declaration
*/
bool PidLineMagnet::run(const Element *element, bool horizontal, Terminal **first, Terminal **second)
{
	if (!element || !element->isVisible()) {
		return false;
	}
	const QList<Terminal *> nozzles = runNozzles(element);
	for (int i = 0 ; i < nozzles.size() ; ++i)
	{
		for (int j = i + 1 ; j < nozzles.size() ; ++j)
		{
			Terminal *a = nozzles.at(i);
			Terminal *b = nozzles.at(j);
			if (!Qet::isOpposed(a->orientation(), b->orientation()) || !isFree(a) || !isFree(b)) {
				continue;
			}
			const QPointF da = a->dockConductor();
			const QPointF db = b->dockConductor();
			const bool across_x = qAbs(da.y() - db.y()) < kSame;
			const bool across_y = qAbs(da.x() - db.x()) < kSame;
			if ((horizontal && across_x) || (!horizontal && across_y)) {
				*first = a;
				*second = b;
				return true;
			}
		}
	}
	return false;
}

/**
	@brief PidLineMagnet::find
	See the declaration
*/
PidLineMagnet::Snap PidLineMagnet::find(Element *element, qreal radius, const QList<Element *> &moved)
{
	Snap nearest;
	Diagram *folio = element ? element->diagram() : nullptr;
	if (!folio || radius <= 0) {
		return nearest;
	}
		//The runs it has, along x and along y (a cross has both)
	struct Run { QPointF middle; qreal half = 0; bool horizontal = true; };
	QList<Run> runs;
	for (const bool horizontal : {true, false}) {
		Terminal *a = nullptr, *b = nullptr;
		if (run(element, horizontal, &a, &b)) {
			const QPointF da = a->dockConductor(), db = b->dockConductor();
			runs << Run{(da + db) / 2, QLineF(da, db).length() / 2, horizontal};
		}
	}
	if (runs.isEmpty()) {
			//An angle symbol, onto a bend (10-d-2)
		return findBend(element, radius, moved);
	}
	qreal nearest_distance = 0;
	auto consider = [&](Conductor *pipe, const QPointF &p1, const QPointF &p2) {
		const bool horizontal = qAbs(p1.y() - p2.y()) < kSame;
		const bool vertical = qAbs(p1.x() - p2.x()) < kSame;
		if (horizontal == vertical) {
				//Slanted, or of no length
			return;
		}
			//A run along the segment, else one to turn a quarter: the
			//other of a cross, or the only one
		const Run *along = nullptr;
		for (const Run &r : std::as_const(runs)) {
			if (r.horizontal == horizontal) along = &r;
		}
		const Run &r = along ? *along : runs.constFirst();
		const qreal across = horizontal ? r.middle.y() - p1.y() : r.middle.x() - p1.x();
		const qreal at = horizontal ? r.middle.x() : r.middle.y();
		const qreal low = horizontal ? qMin(p1.x(), p2.x()) : qMin(p1.y(), p2.y());
		const qreal high = horizontal ? qMax(p1.x(), p2.x()) : qMax(p1.y(), p2.y());
			//The whole run on the segment, the symbol turned or not
		const qreal distance = qAbs(across);
		if (distance > radius || at - r.half < low - kSame || at + r.half > high + kSame) {
			return;
		}
		if (!nearest.isNull() && distance >= nearest_distance) {
			return;
		}
		nearest.pipe = pipe;
		nearest.segment = QLineF(p1, p2);
		nearest.turn = along ? 0 : 90;
		nearest.step = along ? (horizontal ? QPointF(0, -across) : QPointF(-across, 0)) : QPointF();
		nearest_distance = distance;
	};
	for (const Run &r : std::as_const(runs))
	{
		const QRectF area(r.middle.x() - radius - r.half, r.middle.y() - radius - r.half,
						  2 * (radius + r.half), 2 * (radius + r.half));
		for (QGraphicsItem *item : folio->items(area))
		{
			Conductor *pipe = qgraphicsitem_cast<Conductor *>(item);
			if (!pipe || !pipe->isVisible() || pipe->medium() != TerminalData::Pipe || pipe->endsTouch()
				|| moved.contains(pipe->terminal1->parentElement())
				|| moved.contains(pipe->terminal2->parentElement())) {
				continue;
			}
			const QPainterPath path = pipe->path();
			for (int i = 0 ; i + 1 < path.elementCount() ; ++i)
			{
				const QPainterPath::Element &e1 = path.elementAt(i);
				const QPainterPath::Element &e2 = path.elementAt(i + 1);
				consider(pipe, pipe->mapToScene(QPointF(e1.x, e1.y)),
						 pipe->mapToScene(QPointF(e2.x, e2.y)));
			}
		}
	}
	return nearest;
}

/**
	@brief PidLineMagnet::catchOn
	See the declaration
*/
PidLineMagnet::Snap PidLineMagnet::catchOn(Element *element, qreal radius, const QList<Element *> &moved)
{
	Snap snap = find(element, radius, moved);
	if (!snap.isNull() && snap.bend) {
			//On a bend: turned and mirrored as find() says, the step found
			//for it so
		element->setRotation(PidOrientation::turned(element->rotation(), snap.turn));
		if (snap.flip_h) {
			element->setHorizontalMirror(!element->hasHorizontalMirror());
		}
		if (snap.flip_v) {
			element->setVerticalMirror(!element->hasVerticalMirror());
		}
		return snap;
	}
	if (snap.isNull() || snap.turn == 0) {
		return snap;
	}
		//Turned a quarter, then the run along the segment brought onto it:
		//standing, its top on the left, lying, its top up (step 9b-2f)
	const qreal before = element->rotation();
	const int quarter = PidOrientation::uprightTurn(element);
	element->setRotation(PidOrientation::turned(before, quarter));
	Snap turned = find(element, radius, moved);
	if (turned.isNull() || turned.turn != 0) {
		element->setRotation(before);
		return Snap();
	}
	turned.turn = quarter;
	return turned;
}

/**
	@brief PidLineMagnet::takeBack
	See the declaration
*/
void PidLineMagnet::takeBack(Element *element, const Snap &snap)
{
	if (!element) {
		return;
	}
	if (snap.flip_v) {
		element->setVerticalMirror(!element->hasVerticalMirror());
	}
	if (snap.flip_h) {
		element->setHorizontalMirror(!element->hasHorizontalMirror());
	}
	if (snap.turn != 0) {
		element->setRotation(PidOrientation::turned(element->rotation(), -snap.turn));
	}
}

/**
	@brief PidLineMagnet::mark
	Show the segment of @p snap as the one caught, and no other: a broad
	line over it, on top of everything, as the nozzle caught by the magnet
	of the nozzles (PidNozzleMagnet::mark())
*/
void PidLineMagnet::mark(const Snap &snap)
{
	if (snap.isNull() || !snap.pipe->scene()) {
		clearMark();
		return;
	}
	if (s_line && s_line_folio == snap.pipe->scene()) {
		s_line->setLine(snap.segment);
		s_line2->setLine(snap.segment2);
		s_line2->setVisible(!snap.segment2.isNull());
		return;
	}
	clearMark();
	QColor ink = Terminal::allowedColor;
	ink.setAlpha(110);
	const auto shown = [&ink, &snap](const QLineF &segment) {
		auto *line = new QGraphicsLineItem(segment);
		line->setPen(QPen(ink, 6, Qt::SolidLine, Qt::RoundCap));
		line->setAcceptedMouseButtons(Qt::NoButton);
		line->setAcceptHoverEvents(false);
		line->setZValue(1000000);
		snap.pipe->scene()->addItem(line);
		return line;
	};
	s_line = shown(snap.segment);
		//The second segment of a bend
	s_line2 = shown(snap.segment2);
	s_line2->setVisible(!snap.segment2.isNull());
	s_line_folio = snap.pipe->scene();
}

/**
	@brief PidLineMagnet::clearMark
	No segment shown as caught any more
*/
void PidLineMagnet::clearMark()
{
		//Gone with its folio, when the folio went first
	if (s_line && s_line_folio) {
		s_line_folio->removeItem(s_line);
		delete s_line;
		s_line_folio->removeItem(s_line2);
		delete s_line2;
	}
	s_line = nullptr;
	s_line2 = nullptr;
	s_line_folio.clear();
}

/**
	@brief PidLineMagnet::marked
	See the declaration
*/
QLineF PidLineMagnet::marked()
{
	return s_line && s_line_folio ? s_line->line() : QLineF();
}

/**
	@brief PidLineMagnet::markedSecond
	See the declaration
*/
QLineF PidLineMagnet::markedSecond()
{
	return s_line2 && s_line_folio && s_line2->isVisible() ? s_line2->line() : QLineF();
}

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
#include "autobreakconductor.h"

#include "diagram.h"
#include "qetproject.h"
#include "conductorautonumerotation.h"
#include "pidfreeend.h"
#include "pidnozzlemagnet.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetgraphicsitem/conductor.h"
#include "ui/splitwirenumbersdialog.h"
#include "undocommand/addgraphicsobjectcommand.h"
#include "undocommand/deleteqgraphicsitemcommand.h"
#include "QPropertyUndoCommand/qpropertyundocommand.h"
#include "utils/qetsettings.h"

#include <QGraphicsView>
#include <QLineF>
#include <QPainterPath>
#include <QMap>
#include <QRectF>
#include <limits>

namespace {

/**
	@brief distanceToSegment
	@param point : point to measure from
	@param segment : the finite segment (not the infinite line through it)
	@return the distance from @a point to the closest point actually on
	@a segment.  Unlike QET::orthogonalProjection(), which reports a hit
	for any point on the segment's infinite extension, this clamps the
	projection to the segment itself: a point collinear with a wire but
	past its actual drawn end is correctly reported as far away, not "on"
	the wire.
*/
qreal distanceToSegment(const QPointF &point, const QLineF &segment)
{
	const QPointF a = segment.p1();
	const QPointF b = segment.p2();
	const QPointF ab = b - a;
	const qreal len2 = QPointF::dotProduct(ab, ab);

	if (len2 <= 0.0)
		return QLineF(point, a).length();

	qreal t = QPointF::dotProduct(point - a, ab) / len2;
	t = qBound(0.0, t, 1.0);
	return QLineF(point, a + t * ab).length();
}

	/// Two nozzles against each other, facing: they touch, no pipe between
bool inContact(const Terminal *a, const Terminal *b)
{
	return a && b && PidNozzleMagnet::faces(a, b)
			&& QLineF(a->dockConductor(), b->dockConductor()).length() < PidNozzleMagnet::kSamePoint;
}

	/// @p nozzle is the free end which ends @p pipe
bool isFreeEndOf(const Terminal *nozzle, const Conductor *pipe)
{
	return pipe && PidFreeEnd::pipeOf(nozzle) == pipe;
}

	/// @p element stands on @p nozzle (P&ID, 10-d-2): its nozzle lies
	/// within the symbol, or as far from it as a pipe may lie from a
	/// symbol placed on it (liesOnConductor())
bool standsOn(const Element *element, const Terminal *nozzle)
{
	const qreal tolerance = qMax(5.0, qMax(Diagram::xGrid, Diagram::yGrid) / 2.0) + 0.01;
	return element->sceneBoundingRect()
			.adjusted(-tolerance, -tolerance, tolerance, tolerance)
			.contains(nozzle->dockConductor());
}

	/// The free end of a line on @p nozzle of @p element, facing the same
	/// way: the symbol takes the line on there (P&ID, 5l-1c)
Terminal *freeEndOn(Diagram *diagram, const Element *element, Terminal *nozzle,
		    const QList<Conductor *> &conductors_handled)
{
	const QPointF dock = nozzle->dockConductor();
	const qreal near = PidNozzleMagnet::kSamePoint;
	const QRectF area(dock.x() - near, dock.y() - near, 2 * near, 2 * near);
	for (QGraphicsItem *item : diagram->items(area))
	{
		Terminal *end = qgraphicsitem_cast<Terminal *>(item);
		if (!end || end->parentElement() == element) {
			continue;
		}
		const Conductor *held = PidFreeEnd::pipeOf(end);
		if (held && !conductors_handled.contains(held)
			&& end->orientation() == nozzle->orientation()
			&& QLineF(end->dockConductor(), dock).length() < near
			&& PidFreeEnd::mayJoin(end, nozzle)) {
			return end;
		}
	}
	return nullptr;
}

	/// The route of @p line kept for a new piece from @p from, one of its
	/// terminals, to @p nozzle, a terminal of the symbol placed on it
	/// (P&ID, 7c): the points of @p line from @p from up to where @p nozzle
	/// stands on it, then @p nozzle, so that the line keeps its route, its
	/// bends moved by hand included. The first stretch from @p from which
	/// runs into @p nozzle the way it faces and passes it within the
	/// tolerance of liesOnConductor() is cut there; a stretch a little off
	/// the nozzle (a line brought off the grid by the magnet) is moved onto
	/// it, unless it is the first one. Empty when no stretch fits: the new
	/// piece then takes the route of a new conductor, as before.
	/// See keptRoute() below: for a nozzle at @p dock, facing @p way
QList<QPointF> keptRouteTo(const Conductor *line, const Terminal *from, const QPointF &dock,
			   Qet::Orientation way)
{
	if (!line || !from || (line->terminal1 != from && line->terminal2 != from)) {
		return {};
	}
	const Terminal *far = line->terminal1 == from ? line->terminal2 : line->terminal1;
	QList<QPointF> points = PidFreeEnd::cleaned(PidFreeEnd::pathTo(line, far));
	const qreal off = qMax(5.0, qMax(Diagram::xGrid, Diagram::yGrid) / 2.0) + 0.01;
	const bool across_x = way == Qet::East || way == Qet::West;
		//Outwards from the symbol: the line runs the other way into it
	QPointF out;
	switch (way) {
		case Qet::North: out = QPointF(0, -1); break;
		case Qet::South: out = QPointF(0, 1);  break;
		case Qet::East:  out = QPointF(1, 0);  break;
		case Qet::West:  out = QPointF(-1, 0); break;
	}
	for (int i = 0 ; i < points.size() - 1 ; ++i)
	{
		const QPointF a = points.at(i), b = points.at(i + 1);
		const bool along_x = qAbs(a.y() - b.y()) < 0.01;
		const bool along_y = qAbs(a.x() - b.x()) < 0.01;
		if ((across_x && !along_x) || (!across_x && !along_y)
			|| QPointF::dotProduct(b - a, out) >= 0) {
			continue;
		}
		const qreal from_a = across_x ? dock.x() - a.x() : dock.y() - a.y();
		const qreal length = across_x ? b.x() - a.x() : b.y() - a.y();
		const qreal aside = across_x ? dock.y() - a.y() : dock.x() - a.x();
		if (from_a / length < -0.001 || from_a / length > 1.001 || qAbs(aside) >= off) {
			continue;
		}
		if (qAbs(aside) >= 0.01) {
			if (i == 0) {
				return {};
			}
				//The stretch moved onto the nozzle: the one before it,
				//across, gets longer or shorter
			if (across_x) points[i].setY(dock.y());
			else          points[i].setX(dock.x());
		}
		QList<QPointF> kept = points.mid(0, i + 1);
		kept << dock;
		return PidFreeEnd::cleaned(kept);
	}
	return {};
}

QList<QPointF> keptRoute(const Conductor *line, const Terminal *from, const Terminal *nozzle)
{
	return nozzle ? keptRouteTo(line, from, nozzle->dockConductor(), nozzle->orientation())
		      : QList<QPointF>();
}

	/// The length of @p route
qreal lengthOf(const QList<QPointF> &route)
{
	qreal length = 0;
	for (int i = 0 ; i + 1 < route.size() ; ++i) {
		length += QLineF(route.at(i), route.at(i + 1)).length();
	}
	return length;
}

	/// The data of the pipe @p line for @p piece, one of the pieces a symbol
	/// cuts it into: all of them, but a piece of no length (two nozzles
	/// which touch), which nobody sees, never writes the designation nor
	/// the mark of insulation (written once, D1, 10-d-2)
ConductorProperties dataFor(Conductor *line, Conductor *piece)
{
	ConductorProperties data = line->properties();
	if (piece->endsTouch()) {
		data.m_show_text = false;
		data.m_pipe.insulation_mark = false;
	}
	return data;
}

	/// The nozzle a pipe which came in by @p in goes on from when none of
	/// @p element faces it: the other nozzle of a symbol with two pipe
	/// nozzles, as an angle valve (P&ID, 10-b-bis), free and not taken
	/// yet, for the piece which ends on @p far. None for a symbol with more
	/// nozzles: a pipe never goes on through a branch.
Terminal *angleExit(Element *element, const Terminal *in, const Terminal *far,
		    const QSet<Terminal *> &used_terminals)
{
	Terminal *exit = nullptr;
	for (Terminal *nozzle : element->terminals())
	{
		if (nozzle == in || nozzle->medium() != TerminalData::Pipe) {
			continue;
		}
		if (exit) {
			return nullptr;
		}
		exit = nozzle;
	}
	if (!exit || used_terminals.contains(exit) || !exit->hasRoomForWire()
		|| !far->sameMediumAs(exit)) {
		return nullptr;
	}
	return exit;
}

	/// An end of a line (a symbol of the pipe family with a single nozzle,
	/// free: a free end, an arrow, a vent, a closure...) dropped with its
	/// nozzle on another nozzle turns the way it must (P&ID, 6b-3c2): on a
	/// free end, the same way, to take its line on (freeEndOn()); on a free
	/// nozzle of another symbol, facing it, the two touching; a closure, on
	/// a nozzle which holds a process connection too, which it takes over
	/// (joinNozzlesInContact(), 10-d-1). Turned about its nozzle, in the undo
	/// step of @p parent.
void turnLineEnd(Diagram *diagram, Element *element, QUndoCommand *parent)
{
	Terminal *nozzle = PidNozzleMagnet::lineEndNozzle(element);
	if (!nozzle || !nozzle->hasRoomForWire()) {
		return;
	}
	const QPointF dock = nozzle->dockConductor();
	const qreal near = PidNozzleMagnet::kSamePoint;
	const QRectF area(dock.x() - near, dock.y() - near, 2 * near, 2 * near);
	Terminal *target = nullptr;
	for (QGraphicsItem *item : diagram->items(area))
	{
		Terminal *other = qgraphicsitem_cast<Terminal *>(item);
		if (!other || !other->parentElement() || other->parentElement() == element
			|| other->medium() != TerminalData::Pipe
			|| QLineF(other->dockConductor(), dock).length() >= near) {
			continue;
		}
		if (PidFreeEnd::pipeOf(other)) {
			target = other;
			break;
		}
		if (!target && other->hasRoomForWire() && other->conductors().isEmpty()) {
			target = other;
		}
		if (!target && element->isClosure() && PidNozzleMagnet::processConnectionOn(other)) {
			target = other;
		}
	}
	if (!target) {
		return;
	}
		//Already done when the magnet of the nozzles brought it there
	const int turns = PidNozzleMagnet::lineEndTurns(nozzle, target);
	if (turns == 0) {
		return;
	}
	const qreal old_rotation = element->rotation();
	const QPointF old_pos = element->pos();
	element->setRotation(old_rotation + 90.0 * turns);
	element->setPos(old_pos + dock - nozzle->dockConductor());
	new QPropertyUndoCommand(element, "rotation", old_rotation, element->rotation(), parent);
	new QPropertyUndoCommand(element, "pos", old_pos, element->pos(), parent);
}

	/// A new pipe of no length between @p a and @p b, two nozzles which
	/// touch: nobody sees it, it writes no designation, and it takes the
	/// data of the line it goes on (Conductor::takeLineSpec()). In the undo
	/// step of @p parent.
void addContactPipe(Diagram *diagram, Terminal *a, Terminal *b, QUndoCommand *parent)
{
	auto *pipe = new Conductor(a, b);
	ConductorProperties data = pipe->properties();
	data.m_show_text = false;
	pipe->setProperties(data);
	new AddGraphicsObjectCommand(pipe, diagram, QPointF(), parent);
	ConductorAutoNumerotation numbering(pipe, diagram, parent);
	numbering.numerate();
	if (diagram->freezeNewConductors() || diagram->project()->isFreezeNewConductors()) {
		pipe->setFreezeLabel(true);
	}
}

	/// The signal terminal of @p closure nearest to its nozzle @p nozzle,
	/// with room for a line: at the same place on a blind flange
Terminal *closureSignal(const Element *closure, const Terminal *nozzle)
{
	Terminal *signal = nullptr;
	qreal nearest = 0;
	for (Terminal *t : closure->terminals())
	{
		if (t->medium() != TerminalData::Signal || !t->hasRoomForWire()) {
			continue;
		}
		const qreal distance = QLineF(t->dockConductor(), nozzle->dockConductor()).length();
		if (!signal || distance < nearest) {
			signal = t;
			nearest = distance;
		}
	}
	return signal;
}

	/// P&ID (10-d-1): a free nozzle of @p element against a nozzle of
	/// another symbol, the two facing, is joined to it by a pipe of no
	/// length (addContactPipe()), whether the project connects by itself
	/// or not: two symbols placed against each other are connected, and
	/// the lists see it. The other nozzle is free too; or, for a closure,
	/// it holds a process connection, which goes over to the signal
	/// terminal of the closure with its route and its data: the measure is
	/// taken on the closure. Never the free end of a line, which the symbol
	/// takes on (freeEndOn()). In the undo step of @p parent.
void joinNozzlesInContact(Diagram *diagram, Element *element, QUndoCommand *parent,
			  QSet<Terminal *> &used_terminals)
{
	for (Terminal *own : element->terminals())
	{
		if (own->medium() != TerminalData::Pipe || used_terminals.contains(own)
			|| !own->conductors().isEmpty() || !own->hasRoomForWire()) {
			continue;
		}
		const QPointF dock = own->dockConductor();
		const qreal near = PidNozzleMagnet::kSamePoint;
		const QRectF area(dock.x() - near, dock.y() - near, 2 * near, 2 * near);
		Terminal *against = nullptr;
		Conductor *process = nullptr;
		for (QGraphicsItem *item : diagram->items(area))
		{
			Terminal *other = qgraphicsitem_cast<Terminal *>(item);
			if (!other || !other->parentElement() || other->parentElement() == element
				|| other->medium() != TerminalData::Pipe || other->isHiddenByOptions()
				|| PidFreeEnd::pipeOf(other) || !inContact(own, other)) {
				continue;
			}
			if (other->conductors().isEmpty() && other->hasRoomForWire()) {
				against = other;
				process = nullptr;
				break;
			}
			if (!against && element->isClosure()) {
				process = PidNozzleMagnet::processConnectionOn(other);
				if (process) {
					against = other;
				}
			}
		}
		if (!against) {
			continue;
		}

		if (process)
		{
			Terminal *signal = closureSignal(element, own);
			Terminal *instrument = process->terminal1 == against ? process->terminal2
									     : process->terminal1;
			if (!signal || !instrument || instrument->parentElement() == element) {
				continue;
			}
				//The same line from its instrument, ending on the closure:
				//its route kept, which ends where the nozzle is
			QList<QPointF> route = PidFreeEnd::pathTo(process, against);
			if (!route.isEmpty()) {
				route.last() = signal->dockConductor();
			}
			auto *line = new Conductor(instrument, signal);
			if (!line->isValid()) {
				delete line;
				continue;
			}
			line->setProperties(process->properties());
			line->setPathPoints(PidFreeEnd::cleaned(route));
			DiagramContent content;
			content.m_other_conductors << process;
			new DeleteQGraphicsItemCommand(diagram, content, parent);
			new AddGraphicsObjectCommand(line, diagram, QPointF(), parent);
		}
		addContactPipe(diagram, against, own, parent);
		used_terminals.insert(own);
	}
}

	/// A pipe or a signal has no potential to take its properties from, as
	/// numerate() does for a wire: @p piece has those of the line @p cut.
	/// The data of a pipe are given before (dataFor()), with its designation
	/// written once and the size of its nozzle (P&ID)
void keepLineProperties(Conductor *piece, const Conductor *cut)
{
	if (piece->medium() == TerminalData::Electrical)
		return;
	piece->replaceSequenceNum(cut->sequenceNum());
	if (piece->medium() == TerminalData::Pipe)
		return;
	piece->setProperties(cut->properties().withoutBlock());
}

/**
	@brief The WiresOff class
	Takes wires off their terminals while it lives. The old wires of a
	step go only when it is pushed: until then they join the two sides
	of each cut.
*/
class WiresOff
{
	public:
		explicit WiresOff(const QList<Conductor *> &wires) :
			m_wires(wires)
		{
			for (Conductor *wire : m_wires) {
				wire->terminal1->removeConductor(wire);
				wire->terminal2->removeConductor(wire);
			}
		}
		~WiresOff()
		{
			for (Conductor *wire : m_wires) {
				wire->terminal1->addConductor(wire);
				wire->terminal2->addConductor(wire);
			}
		}
		Q_DISABLE_COPY(WiresOff)

	private:
		const QList<Conductor *> m_wires;
};

/**
	@brief splitNumber
	@return the number both sides of @a cut carry, empty if there is none
	or if they are one potential. The old wires must be off.
*/
QString splitNumber(const BrokenConductor &cut)
{
	const ConductorProperties properties = cut.side_1->properties();
	const QString text = properties.text;
	if (properties.type != ConductorProperties::Multi
	    || text.isEmpty() || text == QLatin1String("_")
	    || text != cut.side_2->properties().text
	    || cut.side_1->relatedPotentialConductors().contains(cut.side_2))
		return QString();
	return text;
}

/**
	@brief The CutSides class
	The two sides of a cut as the user sees them: the first is the top
	one, or the left one of a horizontal wire. The old wires must be off.
*/
struct CutSides
{
	struct Side {
		Conductor *wire = nullptr;
			/// Joined to wires that were there before the step
		bool joined = false;
			/// One of them has its number frozen
		bool frozen = false;
	};
	Side first, second;
	bool horizontal = false;

	explicit CutSides(const BrokenConductor &cut) :
		first(side(cut.side_1)),
		second(side(cut.side_2))
	{
			//The end of the old wire is terminal1 of both
		const QPointF across = cut.side_2->terminal1->dockConductor()
				- cut.side_1->terminal1->dockConductor();
		horizontal = qAbs(across.x()) > qAbs(across.y());
		if ((horizontal ? across.x() : across.y()) < 0)
			qSwap(first, second);
	}

	static Side side(Conductor *wire)
	{
		Side s;
		s.wire = wire;
			//The wires of the step are not on the folio yet
		for (Conductor *c : wire->relatedPotentialConductors()) {
			if (!c->diagram())
				continue;
			s.joined = true;
			s.frozen = s.frozen || c->isFreezeLabel();
		}
		return s;
	}

	/**
		@return the sides that get a new number by @a numbers, the first
		one first. A side with a frozen number keeps it whatever
		@a numbers says, and the other then gets the new one.
	*/
	QList<Conductor *> toNumber(QetSettings::SplitWireNumbers numbers) const
	{
		using Numbers = QetSettings::SplitWireNumbers;
		bool keep_first = first.frozen;
		bool keep_second = second.frozen;
		if (!keep_first && !keep_second) {
			keep_first = numbers == Numbers::FirstKeeps;
			keep_second = numbers == Numbers::SecondKeeps;
		}
		QList<Conductor *> sides;
		if (!keep_first)
			sides << first.wire;
		if (!keep_second)
			sides << second.wire;
		return sides;
	}

		/// @return true if what @a numbers says can be done here
	bool allows(QetSettings::SplitWireNumbers numbers) const
	{
		using Numbers = QetSettings::SplitWireNumbers;
		return !(first.frozen && numbers != Numbers::FirstKeeps)
			&& !(second.frozen && numbers != Numbers::SecondKeeps);
	}
};

/**
	@brief askSplitNumbers
	Ask which numbers the sides of the wires of @a broken take: one
	question for the step, showing one of its wires, if it can be one
	without a frozen number. The old wires must not be off.
	@return the answer; SplitWireNumbers::Keep when cancelled or when
	there is nothing to ask
*/
QetSettings::SplitWireNumbers askSplitNumbers(
	Diagram *diagram,
	const QString &symbol,
	const QList<BrokenConductor> &broken,
	const QList<Conductor *> &step,
	const QList<Conductor *> &conductors_handled)
{
	using Numbers = QetSettings::SplitWireNumbers;

	SplitWireNumbersDialog::Example example;
	example.symbol = symbol;
	{
		const WiresOff off(conductors_handled);
		const BrokenConductor *shown = nullptr;
		bool shown_frozen = false;
		for (const BrokenConductor &cut : broken)
		{
			if (splitNumber(cut).isEmpty())
				continue;
			const CutSides sides(cut);
			if (sides.first.frozen && sides.second.frozen)
				continue;
			++example.wires;
			const bool frozen = sides.first.frozen || sides.second.frozen;
			if (!shown || (shown_frozen && !frozen)) {
				shown = &cut;
				shown_frozen = frozen;
			}
		}
		if (!shown)
			return Numbers::Keep;

		const CutSides sides(*shown);
		example.number = splitNumber(*shown);
		example.horizontal = sides.horizontal;
			//The side still joined to other wires is proposed to keep
			//the number, the first one if both or neither are
		example.proposed = sides.second.joined && !sides.first.joined
				? Numbers::SecondKeeps : Numbers::FirstKeeps;
		for (Numbers numbers : {Numbers::FirstKeeps, Numbers::SecondKeeps,
					Numbers::BothNew})
		{
			const QList<Conductor *> wires = sides.toNumber(numbers);
			const QStringList next = ConductorAutoNumerotation::nextTexts(
				diagram, wires, step, conductors_handled);
			SplitWireNumbersDialog::Answer answer;
			answer.numbers = numbers;
			answer.possible = sides.allows(numbers);
			answer.first = next.value(wires.indexOf(sides.first.wire),
						  example.number);
			answer.second = next.value(wires.indexOf(sides.second.wire),
						   example.number);
			example.answers << answer;
		}
	}
	return SplitWireNumbersDialog::ask(example, diagram->views().value(0));
}

} // anonymous namespace

/**
	@brief liesOnConductor
	See the declaration
*/
bool liesOnConductor(const Conductor *conductor, const QPointF &scene_point)
{
	if (!conductor) {
		return false;
	}
		//A wire as before; a pipe up to half the grid away as well: a
		//symbol placed with the mouse stands on the grid, a pipe from a
		//nozzle brought off it by the magnet may run half a grid away
	const qreal tolerance = conductor->medium() == TerminalData::Pipe
			? qMax(5.0, qMax(Diagram::xGrid, Diagram::yGrid) / 2.0) + 0.01
			: 5.0;
	const QPointF local = conductor->mapFromScene(scene_point);
	const QPainterPath path = conductor->path();
	for (int i = 0; i < path.elementCount() - 1; ++i)
	{
		const QPainterPath::Element &e1 = path.elementAt(i);
		const QPainterPath::Element &e2 = path.elementAt(i + 1);
		if (distanceToSegment(local, QLineF(QPointF(e1.x, e1.y), QPointF(e2.x, e2.y))) < tolerance) {
			return true;
		}
	}
	return false;
}

/**
	@brief keptPipeRoute
	See the declaration
*/
QList<QPointF> keptPipeRoute(const Conductor *line, const Terminal *from, const Terminal *nozzle)
{
	return keptRoute(line, from, nozzle);
}

/**
	@brief keptPipeRoute
	See the declaration
*/
QList<QPointF> keptPipeRoute(const Conductor *line, const Terminal *from, const QPointF &dock,
			     Qet::Orientation way)
{
	return keptRouteTo(line, from, dock, way);
}

/**
	@brief autoBreakConductors
	For each terminal of @a element, check if its dock point lies on an
	existing conductor.  If so, break the conductor and reconnect through
	the element's terminal.  Broken conductors from the same circuit
	(sharing the same far-end endpoint) are broken together; independent
	crossing conductors are left untouched.
	A pipe is broken whatever the project says (a pipe line never goes
	through a symbol unbroken); a wire or a signal line only when the
	project asks for it (QETProject::autoBreakConductor()).
*/
QSet<Terminal *> autoBreakConductors(
	Diagram *diagram,
	Element *element,
	QUndoCommand *parent,
	QList<Conductor *> &conductors_handled,
	QSet<Terminal *> &used_terminals,
	QList<BrokenConductor> *broken)
{
	QSet<Terminal *> broken_endpoints;

		//A pipe is always broken by a symbol dropped or moved on it: the
		//project's switch only rules the other media (a wire, a signal)
	const bool all_media = diagram->project()->autoBreakConductor();

		//An end of a line dropped on a nozzle turns the way it must first
	turnLineEnd(diagram, element, parent);

	foreach (Terminal *t, element->terminals())
	{
		if (used_terminals.contains(t))
			continue;
		if (!all_media && t->medium() != TerminalData::Pipe)
			continue;
			//A nozzle which has its pipe takes no other
		if (t->medium() == TerminalData::Pipe && !t->hasRoomForWire())
			continue;

		QPointF t_dock = t->dockConductor();

			//P&ID: a nozzle on the free end of a line, facing the same way,
			//takes the line on: the free end goes, the pipe comes to the
			//nozzle with its route and data (PidFreeEnd::join())
		if (t->medium() == TerminalData::Pipe && t->hasRoomForWire()) {
			if (Terminal *end = freeEndOn(diagram, element, t, conductors_handled)) {
				Conductor *held = PidFreeEnd::pipeOf(end);
				if (PidFreeEnd::join(diagram, end, t, parent)) {
					conductors_handled.append(held);
					used_terminals.insert(t);
					continue;
				}
			}
		}

		struct ConductorMatch {
			Conductor *conductor;
			Terminal *connect_to;
			Terminal *other;
		};
		QList<ConductorMatch> all_matches;

		foreach (Conductor *c, diagram->conductors())
		{
			if (conductors_handled.contains(c) ||
			    c->terminal1->parentElement() == element ||
			    c->terminal2->parentElement() == element)
				continue;
			if (!all_media && c->medium() != TerminalData::Pipe)
				continue;

			if (!liesOnConductor(c, t_dock))
				continue;

			Terminal *c1 = c->terminal1;
			Terminal *c2 = c->terminal2;
			QPointF c1_dock = c1->dockConductor();
			QPointF c2_dock = c2->dockConductor();

			Terminal *connect_to = nullptr;
			Terminal *other = nullptr;

			switch (t->orientation()) {
				case Qet::North:
					if (c1_dock.y() < t_dock.y()) { connect_to = c1; other = c2; }
					else if (c2_dock.y() < t_dock.y()) { connect_to = c2; other = c1; }
					break;
				case Qet::South:
					if (c1_dock.y() > t_dock.y()) { connect_to = c1; other = c2; }
					else if (c2_dock.y() > t_dock.y()) { connect_to = c2; other = c1; }
					break;
				case Qet::East:
					if (c1_dock.x() > t_dock.x()) { connect_to = c1; other = c2; }
					else if (c2_dock.x() > t_dock.x()) { connect_to = c2; other = c1; }
					break;
				case Qet::West:
					if (c1_dock.x() < t_dock.x()) { connect_to = c1; other = c2; }
					else if (c2_dock.x() < t_dock.x()) { connect_to = c2; other = c1; }
					break;
			}

			if (!connect_to) {
				qreal d1 = QLineF(t_dock, c1_dock).length();
				qreal d2 = QLineF(t_dock, c2_dock).length();
				if (d1 <= d2) { connect_to = c1; other = c2; }
				else { connect_to = c2; other = c1; }
			}

				//A pipe or a signal line comes to the terminal by its route,
				//wherever its ends lie: the end from which it runs into the
				//terminal the way it faces. A line which goes round (a U
				//over a tank) has both ends on one side (10-b-bis)
			if (c->medium() != TerminalData::Electrical) {
				const bool from_c1 = !keptRoute(c, c1, t).isEmpty();
				const bool from_c2 = !keptRoute(c, c2, t).isEmpty();
				if (from_c1 != from_c2) {
					connect_to = from_c1 ? c1 : c2;
					other = from_c1 ? c2 : c1;
				}
			}

				//A wire of another medium is left whole: an automatic
				//wire never joins two media
			if (!t->sameMediumAs(connect_to))
				continue;

			all_matches.append({c, connect_to, other});
		}

		if (all_matches.isEmpty())
			continue;

		QMap<Terminal *, QList<ConductorMatch>> groups;
		for (const auto &m : all_matches) {
			groups[m.other].append(m);
		}
		Terminal *best_other = nullptr;
		int best_count = 0;
		for (auto it = groups.constBegin(); it != groups.constEnd(); ++it) {
			if (it.value().size() > best_count) {
				best_count = it.value().size();
				best_other = it.key();
			}
		}

		const QList<ConductorMatch> &matches = groups[best_other];
			//Two pipes one nozzle has from an older file: this one takes one
		if (t->medium() == TerminalData::Pipe && matches.size() > 1)
			continue;

		used_terminals.insert(t);

			//The terminal the far side of the cut goes to, sought first: when
			//only a terminal of another medium faces it, the wire is left
			//whole rather than cut with a loose end, as an automatic wire
			//never joins two media
		QPointF other_dock = best_other->dockConductor();
		Terminal *other_terminal = nullptr;
		bool other_medium_faces = false;
		qreal best_dist = std::numeric_limits<qreal>::max();
		foreach (Terminal *ot, element->terminals())
		{
			if (used_terminals.contains(ot))
				continue;

			QPointF ot_dock = ot->dockConductor();
			if (t->medium() == TerminalData::Pipe) {
					//A pipe goes on through the nozzle facing the one it came
					//in by (N2 after N1): never through a branch (the N3 of a
					//tee), however near it lies to the other end
				if (!Qet::isOpposed(ot->orientation(), t->orientation()))
					continue;
			} else {
				bool orientation_ok = false;
				switch (ot->orientation()) {
					case Qet::North: orientation_ok = other_dock.y() < ot_dock.y(); break;
					case Qet::South: orientation_ok = other_dock.y() > ot_dock.y(); break;
					case Qet::East:  orientation_ok = other_dock.x() > ot_dock.x(); break;
					case Qet::West:  orientation_ok = other_dock.x() < ot_dock.x(); break;
				}
				if (!orientation_ok)
					continue;
			}
			if (!best_other->sameMediumAs(ot)) {
				other_medium_faces = true;
				continue;
			}
			if (ot->medium() == TerminalData::Pipe && !ot->hasRoomForWire())
				continue;

			qreal dist = QLineF(ot_dock, other_dock).length();
			if (dist < best_dist) {
				best_dist = dist;
				other_terminal = ot;
			}
		}

			//A pipe has its own rules below, which never lose a piece of it
		if (!other_terminal && other_medium_faces && t->medium() != TerminalData::Pipe) {
			used_terminals.remove(t);
			continue;
		}

			//P&ID (10-b-bis): no nozzle faces the one the pipe came in by, on
			//a symbol with two nozzles (an angle valve on a bend): the pipe
			//goes on from the other one, a piece for each nozzle
		const bool straight_on = other_terminal != nullptr;
		if (t->medium() == TerminalData::Pipe && !other_terminal) {
			other_terminal = angleExit(element, t, best_other, used_terminals);
		}

			//P&ID (5l-1c): a free end the symbol stands on or passes over
			//goes, the symbol ending the line; never a pipe going back from
			//the far end to the symbol. Against a nozzle of the line the two
			//touch: a pipe of no length joins them, which nobody sees and
			//which keeps the data of the line (10-b-bis)
		bool join_near = true;
		bool join_far = other_terminal != nullptr;
		QList<Element *> free_ends_taken;
		if (t->medium() == TerminalData::Pipe)
		{
			const Conductor *line = matches.first().conductor;
			Terminal *near = matches.first().connect_to;
			const bool against_near = inContact(near, t);
			if (against_near && isFreeEndOf(near, line)) {
				join_near = false;
				free_ends_taken << near->parentElement();
			}
				//How far the line goes on from the other nozzle: along its
				//route when it runs into that nozzle (a line which goes
				//round ends behind the nozzle and yet goes on from it);
				//else as the crow flies, ahead of a nozzle facing the one it
				//came in by, whatever the way from the nozzle of an angle
			qreal ahead = 0;
			if (other_terminal) {
				const QList<QPointF> route = keptRoute(line, best_other, other_terminal);
				if (route.size() > 1) {
					ahead = lengthOf(route);
				} else if (straight_on) {
					ahead = PidNozzleMagnet::ahead(other_terminal->orientation(),
								       other_terminal->dockConductor(), other_dock);
				} else {
					ahead = QLineF(other_terminal->dockConductor(), other_dock).length();
				}
			}
			if (isFreeEndOf(best_other, line)) {
				if (!other_terminal || ahead < PidNozzleMagnet::kSamePoint) {
					join_far = false;
					if (!free_ends_taken.contains(best_other->parentElement())) {
						free_ends_taken << best_other->parentElement();
					}
				}
			} else if (other_terminal && ahead < -PidNozzleMagnet::kSamePoint) {
				join_far = false;
			}
				//Never a piece of the line lost: a symbol with no nozzle to
				//carry the line on (a closure facing away from it, dropped
				//on its free end, 6b-3c2; the branch of a tee or a symbol
				//with a single nozzle dropped in the middle of it, 10-d-2)
				//is only placed there; the line is left whole. But for a
				//free end beyond it which the symbol stands on: the symbol
				//ends the line there, and takes it
			if (!other_terminal
				&& !(isFreeEndOf(best_other, line) && standsOn(element, best_other))) {
				used_terminals.remove(t);
				continue;
			}
		}

		DiagramContent content;
		for (const auto &m : matches) {
			content.m_other_conductors.append(m.conductor);
			conductors_handled.append(m.conductor);
		}
		content.m_elements << free_ends_taken;
		new DeleteQGraphicsItemCommand(diagram, content, parent);

		Conductor *first_half = nullptr;
		Conductor *first_side = nullptr;
		for (const auto &m : matches) {
			if (!join_near) {
				broken_endpoints.insert(m.connect_to);
				continue;
			}
			Conductor *new_c = new Conductor(m.connect_to, t);
				//The two halves of a pipe are the same line: they keep its
				//data, which no potential brings back as for a wire
			if (m.conductor->medium() == TerminalData::Pipe) {
				new_c->setProperties(dataFor(m.conductor, new_c));
				new_c->takeNozzleDiameter();
			}
				//A pipe or a signal line keeps its route up to the symbol
				//(7c); a wire takes a new one, as always
			if (m.conductor->medium() != TerminalData::Electrical) {
				new_c->setPathPoints(keptRoute(m.conductor, m.connect_to, t));
			}
			if (m.conductor == matches.first().conductor) {
				first_half = new_c;
			}
			new AddGraphicsObjectCommand(new_c, diagram, QPointF(), parent);
			new_c->applySeparatedNodePropertiesIfEmpty();
			keepLineProperties(new_c, m.conductor);
			ConductorAutoNumerotation can(new_c, diagram, parent);
			can.numerate();
			if (diagram->freezeNewConductors() || diagram->project()->isFreezeNewConductors())
				new_c->setFreezeLabel(true);
			if (!first_side)
				first_side = new_c;

			broken_endpoints.insert(m.connect_to);
		}

		if (other_terminal && join_far) {
			Conductor *new_c2 = new Conductor(best_other, other_terminal);
			if (matches.first().conductor->medium() != TerminalData::Electrical) {
				new_c2->setPathPoints(keptRoute(matches.first().conductor, best_other, other_terminal));
			}
			if (matches.first().conductor->medium() == TerminalData::Pipe) {
				new_c2->setProperties(dataFor(matches.first().conductor, new_c2));
				new_c2->takeNozzleDiameter();
					//Its designation written once (step 7b), on a piece which
					//is drawn: never on one of no length
				QList<Conductor *> drawn;
				for (Conductor *piece : {first_half, new_c2}) {
					if (piece && !piece->endsTouch()) {
						drawn << piece;
					}
				}
				Conductor::keepOneDesignation(drawn, matches.first().conductor);
			}
			new AddGraphicsObjectCommand(new_c2, diagram, QPointF(), parent);
			new_c2->applySeparatedNodePropertiesIfEmpty();
			keepLineProperties(new_c2, matches.first().conductor);
			ConductorAutoNumerotation can2(new_c2, diagram, parent);
			can2.numerate();
			if (diagram->freezeNewConductors() || diagram->project()->isFreezeNewConductors())
				new_c2->setFreezeLabel(true);
				//Two wires, two numbers; the two halves of a pipe or of a
				//signal line are the same line, and keep its designation
			if (broken && first_side && new_c2->medium() == TerminalData::Electrical)
				broken->append(BrokenConductor {first_side, new_c2});

			broken_endpoints.insert(best_other);
			used_terminals.insert(other_terminal);
		}
	}

		//P&ID: what stands against a nozzle of another symbol is joined to it
	joinNozzlesInContact(diagram, element, parent, used_terminals);

	return broken_endpoints;
}

void numberBrokenConductors(
	Diagram *diagram,
	const QString &symbol,
	const QList<BrokenConductor> &broken,
	const QList<Conductor *> &conductors_handled,
	QUndoCommand *parent)
{
	using Numbers = QetSettings::SplitWireNumbers;

	Numbers numbers = QetSettings::splitWireNumbers();
	if (numbers == Numbers::Keep || broken.isEmpty()
	    || !ConductorAutoNumerotation::isActive(diagram))
		return;

		//The wires of the step: their numbers are taken too
	QList<Conductor *> step;
	for (const BrokenConductor &cut : broken)
		step << cut.side_1 << cut.side_2;

	if (numbers == Numbers::Ask)
		numbers = askSplitNumbers(diagram, symbol, broken, step,
					  conductors_handled);
	if (numbers == Numbers::Keep)
		return;

	const WiresOff off(conductors_handled);
	for (const BrokenConductor &cut : broken)
	{
			//The sides of an earlier cut may be these sides too
		if (splitNumber(cut).isEmpty())
			continue;
		const QList<Conductor *> sides = CutSides(cut).toNumber(numbers);
		for (Conductor *side : sides)
			ConductorAutoNumerotation(side, diagram, parent)
				.numerateAnew(step, conductors_handled);
	}
}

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
// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef PIDSIZECORRECTIONS_H
#define PIDSIZECORRECTIONS_H

#include "pipediameter.h"

#include <QList>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>

class Conductor;
class Element;
class QGraphicsItem;
class QUndoCommand;
class Terminal;
class QWidget;

/**
	What the "Correct" submenu offers on a size reported (step 8r-3 a):
	proposals, never anything done unasked, one undo step each.

	A diamond of two sizes at a nozzle (Terminal::diameterGap()): a nozzle
	with a size of its own which its line has not offers "Give DN x to the
	line" (its size to the pipes of its line, up to the first break, as the
	pipe properties panel gives a size typed) and "Give DN y to the nozzle
	N1" (the size of its line as its own, as the tab of its nozzles does);
	an inline item between two sizes offers "Change the line to DN x" for
	each of them, the whole line through the item. A size which is not one
	of the material of the line is never offered (a diamond stays then).
	A pipe whose size is not one of its material (Conductor::offSeriesNote())
	offers "Change the line to" each of the two sizes of its material which
	frame it, the one below and the one above (one at an end of the series).

	A pipe which goes against its piping class, a class of the project
	(Conductor::classNotes(), step 9f-b), offers "Apply the class A10 again"
	when its material or its nominal pressure differs, as when the class is
	chosen again in its panel, on the whole spec of the line; and, for a
	size out of the range of the class, the sizes of the range which frame
	it, as for a size out of the series.

	A reducer laid the wrong way (Terminal::reducerReversed()) offers
	"Reverse the reducer" (step 8r-3 b): mirrored about the axis of its
	pipes, which go over to the nozzle facing them (5l-1h), as a flow arrow
	is; its nozzles swap their own sizes, if they have any, in the same
	undo step, so that each keeps the size of its pipe. A reducer which
	reduces nothing offers nothing (choice of the user of 25/11).

	A diamond between exactly two sizes face to face offers "Insert a
	reducer here" (step 8r-3 d, choices of the user of 25/11): a nozzle
	with a size of its own against the size of its pipe, or an inline item
	between two sizes on the side of the click. The reducer is the symbol
	of the project (PidCodification::tool_symbols, role "reducer"), taken
	into the project; it goes on the first straight stretch of the pipe
	from the nozzle, four steps of the grid away from it (10 mm, room for
	the text of its sizes; closer, down to one step, on a shorter
	stretch), its large side toward the large size. The piece between the nozzle and it takes the
	other size (that of the nozzle, or of the other side of the inline
	item); the rest of the pipe keeps its own. One undo step. Nothing is
	offered without a reducer set, with a stretch too short, or a size
	which is not one of the material of the line.

	A right click on a pipe looks at its end nearest to the click among
	those which show a diamond; on a symbol, at its nozzle nearest to the
	click among those.
*/
namespace PidSizeCorrections {

	/// One proposal of the submenu
struct Proposal {
		/// LineSize: @c size given to the line of @c pipes, as the panel of
		/// these pipes would give it; NozzleSize: @c size given to the nozzle
		/// @c nozzle of @c element as its own; ReverseReducer: the reducer
		/// @c element mirrored about the axis of its pipes; InsertReducer:
		/// a reducer on the pipe of @c pipes at the nozzle @c nozzle of
		/// @c element, the piece between them taking @c size; TakeClass: the
		/// piping class @c piping_class given again to the line of @c pipes
	enum Kind { LineSize, NozzleSize, ReverseReducer, InsertReducer, TakeClass };
	Kind kind = LineSize;
		/// What the submenu shows, the name of the undo step too
	QString text;
		/// TakeClass: the code of the class
	QString piping_class;
	PipeDiameter size;
	QList<QPointer<Conductor>> pipes;
	QPointer<Element> element;
	QString nozzle;
		/// InsertReducer: the nozzle of the diamond
	QPointer<Terminal> at;
};

	/// The proposals for @p item, a pipe or a symbol, right clicked at
	/// @p scene_pos; none on anything else, or with nothing reported
QList<Proposal> proposals(QGraphicsItem *item, const QPointF &scene_pos);

	/// What asks which size goes with another when a line gets a size
	/// (PipePropertiesWidget::setChooser()); none for a list in a dialog
using Chooser = std::function<int(const QString &, const QStringList &)>;

	/// The undo step of @p proposal, null when there is nothing to do any
	/// more (its pipes or its symbol gone, the question cancelled, the size
	/// already there). The panel asks its usual questions, with @p parent
	/// as their parent; @p said gets what it says of the change.
QUndoCommand *apply(const Proposal &proposal, QWidget *parent,
					QString *said = nullptr, const Chooser &chooser = Chooser());

} // namespace PidSizeCorrections

#endif // PIDSIZECORRECTIONS_H

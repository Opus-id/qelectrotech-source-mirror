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
#ifndef PIDDATAOPTIONS_H
#define PIDDATAOPTIONS_H

#include "diagramcontext.h"
#include "pidcodification.h"
#include "properties/elementoptions.h"

#include <QList>
#include <QPointF>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QStringList>

class Element;
class QGraphicsItem;
class QPainter;
class QUndoCommand;

/**
	The data of a P&ID symbol which follow its options (step 9a-bis): the
	project may say, in its codification, that a value of a list goes with
	some options of the symbol only ("drive[speed=variable]"), or that a
	whole datum does ("bypass[speed=variable]"), with the words of show_if
	(PidCodification::DataField::condition, value_conditions). QElectroTech
	knows none of these words: the rule is the project's.

	- The Data section offers the values the options allow, and hides a datum
	  they do not, unless it is filled (ElementDataWidget).
	- An option changed (the Type and options section, several symbols at
	  once, "Correct") changes the data with it, in the same undo step
	  (optionsCommand()): a value allowed before and not after goes, replaced
	  by the one value the options leave if there is one; an empty list which
	  the options leave one value fills with it. A datum the options do not
	  have keeps its value. A symbol placed takes these values at once
	  (takeData()).
	- A value they do not allow, or a datum they do not have which is filled,
	  come from elsewhere (a script, a file, "Change type"): reported, never
	  changed unasked; an orange veil over the parts of the drawing those
	  options show, a tool tip, and proposals in the "Correct" submenu.
*/
namespace PidDataOptions {

		/// The data the project of @p element declares for its class,
		/// nothing for one which is not a P&ID symbol in a project
	QList<PidCodification::DataField> fieldsOf(const Element *element);

		/// The information of a symbol of class @p pid_class whose options
		/// go from @p old_resolved to @p new_resolved
		/// (ElementOptions::resolved()), once its data follow them: see the
		/// description of the namespace
	DiagramContext followed(const QList<PidCodification::DataField> &fields,
							const ElementOptions::Choices &old_resolved,
							const ElementOptions::Choices &new_resolved,
							const DiagramContext &information);

		/// The undo step giving @p element the choices @p choices, its
		/// data following them, under @p parent; null when the choices are
		/// those it has. A motor which comes to have two speeds gets its
		/// text in the same step (needsSpeedText()). The choice of an
		/// option the others hide is left out (ElementOptions::withoutHidden(),
		/// step 10-g-ter)
	QUndoCommand *optionsCommand(Element *element, const ElementOptions::Choices &choices,
								 QUndoCommand *parent = nullptr);

		/// What giving @p element the value @p value of its option @p option
		/// does to its data, in a sentence ("This choice: sets Starter to
		/// "Drive"; adds Bypass."), the values by their labels; none when it
		/// does nothing to them, or is the value it has (step 9a-quinquies)
	QString choiceEffect(const Element *element, const QString &option, const QString &value);

		/// Give @p element, a symbol placed new and not yet on a folio of
		/// project @p codification belongs to, the one value its options
		/// leave each empty list; no undo
	void takeData(Element *element, const PidCodification &codification);

		/// The undo step placing on @p element, under @p parent, a text
		/// showing the information @p info_name (Element::newPidText()),
		/// made when the step is first done: the element has its value by
		/// then, and a step which is never done leaves nothing behind
	QUndoCommand *addTextCommand(Element *element, const QString &info_name, QUndoCommand *parent);

		/// @p element, a P&ID symbol whose options go from @p old_resolved
		/// to @p new_resolved, comes to have a motor with two speeds and
		/// has no text showing it yet (step 9a-quater)
	bool needsSpeedText(const Element *element, const ElementOptions::Choices &old_resolved,
						const ElementOptions::Choices &new_resolved);
		/// Give @p element, a symbol placed new, now on its folio, the text
		/// of a motor with two speeds when its options say so; no undo
	void takeSpeedText(Element *element);
		/// @p element, a valve whose options go from @p old_resolved to
		/// @p new_resolved, comes to be a controlled valve with a fail
		/// position and has no text showing it yet (step 10-f-2): the
		/// text is placed whatever its project shows, empty while it
		/// draws the arrow alone (PidValveTag::failText())
	bool needsFailText(const Element *element, const ElementOptions::Choices &old_resolved,
					   const ElementOptions::Choices &new_resolved);
		/// Give @p element, a symbol placed new, now on its folio, the text
		/// of its fail position when its options say so; no undo
	void takeFailText(Element *element);

		/// @p element, whose information goes from @p old_information to
		/// @p new_information, becomes a spare kept in its crate and has no
		/// text saying so yet
	bool needsStandbyText(const Element *element, const DiagramContext &old_information,
						  const DiagramContext &new_information);
		/// @p element, a safety valve whose information goes from
		/// @p old_information to @p new_information, comes to have a set
		/// pressure and has no text showing it yet (step 10-f-2)
	bool needsSafetyText(const Element *element, const DiagramContext &old_information,
						 const DiagramContext &new_information);
		/// @p element, whose information goes from @p old_information to
		/// @p new_information, comes to have a slope and has no text showing
		/// it yet (step 10-g)
	bool needsSlopeText(const Element *element, const DiagramContext &old_information,
						const DiagramContext &new_information);

		/// What is wrong with a datum of a symbol: a value its options do not
		/// allow (Value), or a datum they do not have, filled (Datum)
	struct Fault {
		enum Kind { Value, Datum };
		Kind kind = Value;
		PidCodification::DataField field;
		QString value;
			/// The options the condition speaks of, which the symbol has
		QStringList options;
	};
	QList<Fault> faults(const Element *element);

		/// What the tool tip of @p element says of its faults, one line each
	QStringList warnings(const Element *element);
		/// The line of @p fault of @p element
	QString warning(const Element *element, const Fault &fault);

		/// Where the veil of @p element goes: over the parts of its drawing
		/// which the options the data at fault speak of show or hide (the
		/// motor, its arrow, its gear), else over all of it; empty without
		/// a fault
	QRectF veilRect(const Element *element);
		/// The veil, on the screen only, as the other orange marks
	void drawVeil(const Element *element, QPainter *painter);

		/// A proposal of the "Correct" submenu for a symbol at fault
	struct Proposal {
			/// SetValue: the datum @c key of @c element given @c value
			/// (none: emptied); SetOption: @c element given @c choices
		enum Kind { SetValue, SetOption };
		Kind kind = SetValue;
		QString text;   ///< what the submenu shows, the name of the undo step
		QPointer<Element> element;
		QString key;
		QString value;
		ElementOptions::Choices choices;
	};
		/// The proposals for @p item, a symbol at fault: each value the
		/// options allow, each value of one option of the condition which
		/// makes the datum right, emptying a datum the options do not have;
		/// none for anything else
	QList<Proposal> proposals(QGraphicsItem *item);
		/// The undo step of @p proposal, null when there is nothing to do
		/// any more
	QUndoCommand *apply(const Proposal &proposal);

} // namespace PidDataOptions

#endif // PIDDATAOPTIONS_H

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
#ifndef PID_VALVE_TAG_H
#define PID_VALVE_TAG_H

#include <QString>

class DiagramContext;
class Element;

/**
	@brief The PidValveTag namespace
	The tag of a valve (step 10-f). A controlled valve (PidTag::isControlled())
	joined by a signal line to one instrument bubble belongs to its loop: it
	takes the first letter of the bubble and V ("PICSA 4712.02" gives
	"PV 4712.02"), and the unit, the train and the order of the bubble,
	and follows them as the bubble changes (ANSI/ISA-5.1: the final control
	element of a loop has its number). Letters typed on the valve
	(PidTag::lettersKey()) stop that: its tag is then its own.

	What the valve takes is written in its information, as any field of
	a tag, so that the lists and the database have it, folios not built
	included; the letters taken go under PidTag::loopLettersKey(), apart
	from those typed. It is worked out again whenever the information of
	the valve or of its bubble changes, or a signal line joins them or
	leaves them, and never while a project is read: opening a file never
	changes it. Nothing of it is undone on its own: it follows the bubble,
	which is. A valve whose signal line goes keeps the tag it had.
*/
namespace PidValveTag
{
		/// @p element is being read (a project opened, a folio built
		/// late, its information read), or is on no folio: nothing is
		/// worked out then
	bool reading(const Element *element);

		/// @p element is a valve whose actuator is driven (PidTag::isControlled())
	bool isControlledValve(const Element *element);

		/// The instrument bubble @p valve is joined to by its signal lines
		/// (a process connection left aside), when it is a controlled valve
		/// and there is one only; nullptr else
	Element *bubbleOf(const Element *valve);

		/// @p valve follows the bubble bubbleOf() finds: it has no letters
		/// typed, and the bubble has an identifier
	bool follows(const Element *valve);

		/// @p information of @p valve with what it takes from its bubble
		/// when it follows one (follows()): the letters (loopLettersKey()),
		/// the unit, the train and the order; as it is else
	DiagramContext followed(const Element *valve, const DiagramContext &information);

		/// The DN of the pipes on the nozzles of @p valve, as {dn} writes
		/// them ("80"): those which differ joined by "/" in the order of
		/// its nozzles ("25/50"); "?" for a nozzle without a pipe or whose
		/// pipe has no size; empty when it has no nozzle
	QString dnOf(const Element *valve);

		/// What the safety valve @p valve writes under its tag (step
		/// 10-f-2): its set pressure (QETInformation::PID_SET_PRESSURE)
		/// after the text of its project ("P = 6 barg"), and on a second
		/// line the DN of its nozzles, dnOf() ("DN = 25/50"); nothing for
		/// another symbol, or while it has no set pressure
	QString safetyText(const Element *valve);

		/// What the controlled valve @p valve writes of its fail position
		/// (option PidCodification::failPositionOption()): the text of its
		/// project ("F.C.") when the project writes it
		/// (PidCodification::writesFailText()); nothing else, or for no
		/// position
	QString failText(const Element *valve);

		/// Give each valve following @p bubble what it takes from it now
	void refreshValvesOf(Element *bubble);

		/// Give @p element, a valve, its tag again: what it takes from its
		/// bubble, and its DN when its model writes it ({dn}); nothing
		/// while it is read (reading())
	void refresh(Element *element);
}

#endif

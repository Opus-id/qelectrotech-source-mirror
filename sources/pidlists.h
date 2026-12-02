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
#ifndef PID_LISTS_H
#define PID_LISTS_H

#include <QSqlDatabase>
#include <QString>
#include <QStringList>

/**
	@brief The PidLists namespace
	The lists of a P&ID, as views of the project database beside the public
	ones (projectDataBase::publicViews()): what a spreadsheet, a script or
	another program reads the equipment of a project from. Their names and
	their columns are meant to stay: a column is only ever added, at the end.

	- equipmentView(): the placed symbols of the families equipment, valve
	  and instrument that have a label (their tag, PidTag), one row each.
	  uuid is the placed symbol's and the key of any exchange, never the
	  label; unit, train and number are the fields of the tag as typed,
	  unit_name the name the codification of the project gives the unit,
	  identifier the letters of an instrument, else the prefix of its symbol;
	  family and role are those of the symbol's definition; type is the name
	  of its file ("pump_centrifugal"); description its information of that
	  name; then its folio and its place on it, as qet_devices has them;
	  then class, the kind of object its definition says it is ("pump",
	  ElementData::m_pid_class), whatever its file is called; last, for a
	  valve or an instrument, what the pipes on its nozzles say of it, as
	  pipeEndsView() has them: dn, nominal_pressure, piping_class, material
	  and line_number, the values found joined by " / " (a size lives on
	  the pipe, a symbol in line follows it: none is saved on the symbol).
	- equipmentDataView(): what each of these symbols holds besides, one row
	  per value (uuid, name, value): its information whose name starts with
	  "pid_" (a power, a voltage: data the project chose to keep), the
	  fields of the tag left out, and its own choices, named "option_" then
	  the name of the option. Only what is filled.
	- codesTable(): the codes of the project's codification with their
	  names (list, code, name), list being "unit", "fluid", "material",
	  "letters" or "analysis" as in a file of codes (PidCodification::fromCsv()).
	- pipesView(): the pipes (medium pipe; no signal line), one row per
	  pipe drawn between two nozzles: its data as typed (the flow too, a
	  text), the names of its fluid and its material, then its two ends as
	  drawn -- not the direction of flow, worked out on the folio only --
	  each the uuid, label, type and nozzle of the symbol, then its folio.
	- pipeDataView(): what each pipe holds besides, one row per value
	  (uuid, name, value): its "pid_" data the columns above leave out.
	- pipeEndsView(): where the pipes end, one row per end (pipe_uuid,
	  line_number, element_uuid, nozzle, dn): dn is that of the nozzle when
	  the placed symbol gives it one (<pid_nozzles>), else the pipe's.
	- lineElementsView(): the symbols a numbered line touches, one row per
	  line and symbol: "on_line" when two ends of the line or more meet
	  there (a valve, the run of a tee, a reducer), "end" when one does
	  (equipment, the branch of a tee, a page reference, a free end); dn,
	  the sizes of its ends on that line.
	- linesView(): the lines, one row per line number ('' for the pipes
	  without one, all together): each datum of their pipes, the values
	  found joined by " / ", the symbols where it ends (label, else type)
	  and their uuids, its number of pipes and its folios.

	All of them are TEMP, as the potential check's (projectDataBase::
	refreshPotentialMembersOf()): a .qetdb that holds a view outside the
	fixed list is refused by every QElectroTech that does not know it
	(QetDbFile), so nothing here is ever saved in a file. They are made on
	request: a query that names one (namedIn()) has them made first
	(refresh()). Every row comes from a table filled when the project is
	opened, so a folio not built gives the same rows.

	Three of them are tables, not views: pipesView(), pipeEndsView() and
	lineElementsView(), which the others read once per line or per symbol.
	As views they were worked out again at each of these reads, and the
	line list of 400 pipes took seconds, four times as long for twice the
	pipes. refresh() fills them, with indexes, from the SELECT a view would
	have: the same names, columns and rows, as the project stands at that
	read. A reader sees no difference but the time.

	The same lists with the direction of flow (step 9f-ter). The direction
	is never written: it is worked out on the built folios (PidFlow), so a
	query that names one of what follows (flowNamedIn()) has every folio
	built first, as a read of the drawing tables has
	(projectDataBase::newQuery()), then the table filled (refreshFlow()).
	The views above stay as they are and build nothing: a script chooses.
	- flowDirectionsTable(): (pipe_uuid, direction), one row per pipe whose
	  direction is known: "forward" (from its first end to its last one, as
	  drawn), "backward", "both" (both ways in turn) or "conflict".
	- pipeFlowView(): pipesView(), then direction ("unknown" for the pipes
	  the table leaves out) and its two ends in the direction of flow,
	  flow_from_... and flow_to_... (uuid, label, type, nozzle): from_...
	  and to_... as they are when forward, swapped when backward, empty
	  otherwise.
	- lineElementFlowView(): lineElementsView(), then flow_side: "from" for
	  an end the line leaves, "to" for an end it reaches, empty on the line
	  and for an end whose pipe has no direction of one way.
	- lineFlowView(): linesView(), then flow_from and flow_to, the ends of
	  each side joined by ", " in the order of ends, flow_state, and the
	  uuids of the same symbols (flow_from_uuids, flow_to_uuids). An end is
	  written by its label; without one, by the other line numbers which
	  end on it joined by " / " (the branch of a tee: "102"), but equipment
	  (a tank not tagged yet is no line); else by its type. Two off-page
	  connectors linked to each other, both ends of the line, are no end of
	  it: the line goes on. flow_state is empty when every pipe of the line
	  goes one way, else what was found among "both", "conflict" and
	  "unknown", joined by " / ": the list never says a direction the
	  drawing does not give. All empty for the pipes without a line number.
*/
class QETProject;

namespace PidLists
{
	QString equipmentView();
	QString equipmentDataView();
	QString codesTable();
	QString pipesView();
	QString pipeDataView();
	QString pipeEndsView();
	QString lineElementsView();
	QString linesView();
	QString flowDirectionsTable();
	QString pipeFlowView();
	QString lineElementFlowView();
	QString lineFlowView();

		/// The columns of each view, in order
	QStringList equipmentColumns();
	QStringList equipmentDataColumns();
	QStringList pipeColumns();
	QStringList pipeEndColumns();
	QStringList lineElementColumns();
	QStringList lineColumns();
		/// Those of the views with the direction of flow: the columns of
		/// the view each one is made of, then its own
	QStringList pipeFlowColumns();
	QStringList lineElementFlowColumns();
	QStringList lineFlowColumns();

		/// @p sql names one of them: refresh() is to run before it
	bool namedIn(const QString &sql);
		/// @p sql names one of those which hold the direction of flow: the
		/// folios are to be built, then refreshFlow() run after refresh()
	bool flowNamedIn(const QString &sql);

		/// Make the tables and the views on @p db, a project database
		/// (that of an open project, or a .qetdb read itself), and fill the
		/// tables: the codes from the codification @p db holds, then the
		/// pipes, their ends and the symbols of each line. The views are
		/// made again each time, so an old definition never outlives a
		/// change; the tables are emptied and filled again.
		/// @return false if one of them could not be made
	bool refresh(QSqlDatabase db);
		/// Fill flowDirectionsTable() on @p db, which refresh() made, with
		/// the direction of each pipe of the built folios of @p project,
		/// those not known left out; emptied first, so never out of date.
		/// @return false if a row could not be written
	bool refreshFlow(QSqlDatabase db, const QETProject *project);
}

#endif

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
#include "pidlists.h"

#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "pidcodification.h"
#include "pidflow.h"
#include "pidtag.h"
#include "properties/elementdata.h"
#include "properties/terminaldata.h"
#include "qetgraphicsitem/conductor.h"
#include "qetproject.h"

#include <QDebug>
#include <QDomDocument>
#include <QPair>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>

namespace
{
		/// The information @p name of the placed symbol e, '' for none
	QString information(const QString &name)
	{
		return QStringLiteral("COALESCE((SELECT i.value FROM main.element_information i "
							  "WHERE i.element_uuid = e.uuid AND i.name = '%1' LIMIT 1), '')").arg(name);
	}

		/// The value @p name of the placed symbol e in @p section of
		/// element_value, '' for none
	QString ownValue(const QString &section, const QString &name)
	{
		return QStringLiteral("COALESCE((SELECT v.value FROM main.element_value v "
							  "WHERE v.element_uuid = e.uuid AND v.section = '%1' AND v.name = '%2' LIMIT 1), '')")
				.arg(section, name);
	}

		/// The datum @p name of the pipe c, as its attribute in the file
		/// ("pid_dn"), '' for none
	QString pipeValue(const QString &name)
	{
		return QStringLiteral("COALESCE((SELECT cp.value FROM main.conductor_properties cp "
							  "WHERE cp.conductor_uuid = c.uuid AND cp.name = '%1' LIMIT 1), '')").arg(name);
	}

		/// The type of the placed symbol @p alias: what follows the last '/'
		/// of its location, without its extension -- RTRIM() takes from its
		/// end every character that is no '/', which leaves the folders
	QString typeOf(const QString &alias)
	{
		return QStringLiteral("COALESCE(REPLACE(REPLACE(%1.definition, "
							  "RTRIM(%1.definition, REPLACE(%1.definition, '/', '')), ''), '.elmt', ''), '')")
				.arg(alias);
	}

		/// The values @p column takes in the rows of @p from where @p where
		/// holds, each once, joined by " / ": a size, the largest first, else
		/// in the order of the text; '' for none
	QString joined(const QString &column, const QString &from, const QString &where, bool size,
				   const QString &separator = QStringLiteral(" / "))
	{
		return QStringLiteral("COALESCE((SELECT GROUP_CONCAT(joined_value, '%5') FROM (SELECT DISTINCT %1 AS joined_value "
							  "FROM %2 WHERE %3 AND %1 <> '' ORDER BY %4)), '')")
				.arg(column, from, where,
					 size ? QStringLiteral("CAST(joined_value AS REAL) DESC, joined_value") : QStringLiteral("joined_value"),
					 separator);
	}

		/// The sizes the placed symbols give their nozzles (<pid_nozzles>,
		/// element_value): (element_uuid, nozzle, dn), to be joined
	QString nozzleSizes()
	{
		return QStringLiteral("(SELECT nz_name.element_uuid AS element_uuid, nz_name.value AS nozzle, "
							  "nz_dn.value AS dn FROM main.element_value nz_name "
							  "JOIN main.element_value nz_dn ON nz_dn.element_uuid = nz_name.element_uuid "
							  "AND nz_dn.section = nz_name.section AND nz_dn.ord = nz_name.ord AND nz_dn.name = 'dn' "
							  "WHERE nz_name.section = 'pid_nozzles/nozzle' AND nz_name.name = 'name' "
							  "AND TRIM(COALESCE(nz_dn.value, '')) <> '')");
	}

		/// The data of a pipe that have a column of their own in
		/// pipesView(), column then attribute; the others go to pipeDataView()
	const QList<QPair<QString, QString>> &pipeData()
	{
		static const QList<QPair<QString, QString>> data{
			{QStringLiteral("line_number"), QStringLiteral("pid_line_number")},
			{QStringLiteral("dn"), QStringLiteral("pid_dn")},
			{QStringLiteral("od"), QStringLiteral("pid_od")},
			{QStringLiteral("fluid"), QStringLiteral("pid_fluid")},
			{QStringLiteral("material"), QStringLiteral("pid_material")},
			{QStringLiteral("piping_class"), QStringLiteral("pid_piping_class")},
			{QStringLiteral("nominal_pressure"), QStringLiteral("pid_nominal_pressure")},
			{QStringLiteral("flow"), QStringLiteral("pid_flow")},
			{QStringLiteral("line_kind"), QStringLiteral("pid_line_kind")},
			{QStringLiteral("status"), QStringLiteral("pid_status")},
			{QStringLiteral("insulation_kind"), QStringLiteral("pid_insulation_kind")},
			{QStringLiteral("insulation"), QStringLiteral("pid_insulation")}};
		return data;
	}

		/// The codification the project database @p db holds: the project
		/// keeps its <pid_codification> block there whole, among the blocks
		/// under the project (QETProject::setPidCodification())
	PidCodification codificationOf(QSqlDatabase db)
	{
		PidCodification codification;
		QSqlQuery query(db);
		query.prepare(QStringLiteral("SELECT content FROM main.foreign_block WHERE owner = :owner ORDER BY ord"));
		query.bindValue(QStringLiteral(":owner"), QString::fromLatin1(projectDataBase::project_owner));
		if (!query.exec()) return codification;
		while (query.next()) {
			const QString block = query.value(0).toString();
			if (!block.startsWith(QLatin1String("<pid_codification"))) continue;
			QDomDocument document;
			if (!document.setContent(QStringLiteral("<project>") + block + QStringLiteral("</project>")))
				continue;
			codification.fromXml(document.documentElement());
			break;
		}
		return codification;
	}
}

QString PidLists::equipmentView()     { return QStringLiteral("qet_pid_equipment"); }
QString PidLists::equipmentDataView() { return QStringLiteral("qet_pid_equipment_data"); }
QString PidLists::codesTable()        { return QStringLiteral("qet_pid_codes"); }
QString PidLists::pipesView()         { return QStringLiteral("qet_pid_pipes"); }
QString PidLists::pipeDataView()      { return QStringLiteral("qet_pid_pipe_data"); }
QString PidLists::pipeEndsView()      { return QStringLiteral("qet_pid_pipe_ends"); }
QString PidLists::lineElementsView()  { return QStringLiteral("qet_pid_line_elements"); }
QString PidLists::linesView()         { return QStringLiteral("qet_pid_lines"); }
QString PidLists::flowDirectionsTable() { return QStringLiteral("qet_pid_flow_directions"); }
QString PidLists::pipeFlowView()        { return QStringLiteral("qet_pid_pipe_flow"); }
QString PidLists::lineElementFlowView() { return QStringLiteral("qet_pid_line_element_flow"); }
QString PidLists::lineFlowView()        { return QStringLiteral("qet_pid_line_flow"); }

QStringList PidLists::equipmentColumns()
{
	return {QStringLiteral("uuid"), QStringLiteral("label"), QStringLiteral("unit"),
			QStringLiteral("unit_name"), QStringLiteral("train"), QStringLiteral("identifier"),
			QStringLiteral("number"), QStringLiteral("family"), QStringLiteral("role"),
			QStringLiteral("type"), QStringLiteral("description"), QStringLiteral("folio_number"),
			QStringLiteral("folio"), QStringLiteral("position"), QStringLiteral("folio_uuid"),
			QStringLiteral("class"), QStringLiteral("dn"), QStringLiteral("nominal_pressure"),
			QStringLiteral("piping_class"), QStringLiteral("material"), QStringLiteral("line_number")};
}

QStringList PidLists::equipmentDataColumns()
{
	return {QStringLiteral("uuid"), QStringLiteral("name"), QStringLiteral("value")};
}

QStringList PidLists::pipeColumns()
{
	QStringList columns{QStringLiteral("uuid")};
	for (const auto &datum : pipeData()) {
		columns << datum.first;
		if (datum.first == QLatin1String("fluid") || datum.first == QLatin1String("material"))
			columns << datum.first + QStringLiteral("_name");
	}
	for (const QString &end : {QStringLiteral("from"), QStringLiteral("to")})
		for (const QString &part : {QStringLiteral("uuid"), QStringLiteral("label"),
									QStringLiteral("type"), QStringLiteral("nozzle")})
			columns << end + QLatin1Char('_') + part;
	return columns << QStringLiteral("folio_number") << QStringLiteral("folio") << QStringLiteral("folio_uuid");
}

QStringList PidLists::pipeEndColumns()
{
	return {QStringLiteral("pipe_uuid"), QStringLiteral("line_number"), QStringLiteral("element_uuid"),
			QStringLiteral("nozzle"), QStringLiteral("dn")};
}

QStringList PidLists::lineElementColumns()
{
	return {QStringLiteral("line_number"), QStringLiteral("uuid"), QStringLiteral("label"),
			QStringLiteral("type"), QStringLiteral("family"), QStringLiteral("place"), QStringLiteral("dn"),
			QStringLiteral("folio_number"), QStringLiteral("folio"), QStringLiteral("position")};
}

QStringList PidLists::lineColumns()
{
	QStringList columns;
	for (const QString &column : pipeColumns()) {
		if (column == QLatin1String("uuid")) continue;
		if (column.startsWith(QLatin1String("from_"))) break;
		columns << column;
	}
	return columns << QStringLiteral("ends") << QStringLiteral("end_uuids")
				   << QStringLiteral("pipes") << QStringLiteral("folios");
}

QStringList PidLists::pipeFlowColumns()
{
	QStringList columns = pipeColumns() << QStringLiteral("direction");
	for (const QString &end : {QStringLiteral("flow_from"), QStringLiteral("flow_to")})
		for (const QString &part : {QStringLiteral("uuid"), QStringLiteral("label"),
									QStringLiteral("type"), QStringLiteral("nozzle")})
			columns << end + QLatin1Char('_') + part;
	return columns;
}

QStringList PidLists::lineElementFlowColumns()
{
	return lineElementColumns() << QStringLiteral("flow_side");
}

QStringList PidLists::lineFlowColumns()
{
	return lineColumns() << QStringLiteral("flow_from") << QStringLiteral("flow_to")
						 << QStringLiteral("flow_state") << QStringLiteral("flow_from_uuids")
						 << QStringLiteral("flow_to_uuids");
}

bool PidLists::namedIn(const QString &sql)
{
	static const QRegularExpression objects(
			QStringLiteral("\\bqet_pid_(equipment|equipment_data|codes|pipes|pipe_data|pipe_ends"
						   "|line_elements|lines)\\b"),
			QRegularExpression::CaseInsensitiveOption);
	return objects.match(sql).hasMatch() || flowNamedIn(sql);
}

bool PidLists::flowNamedIn(const QString &sql)
{
		//Whole names: qet_pid_pipes is not in qet_pid_pipe_flow, nor
		//qet_pid_line_flow in qet_pid_lines
	static const QRegularExpression objects(
			QStringLiteral("\\bqet_pid_(flow_directions|pipe_flow|line_element_flow|line_flow)\\b"),
			QRegularExpression::CaseInsensitiveOption);
	return objects.match(sql).hasMatch();
}

bool PidLists::refresh(QSqlDatabase db)
{
	QSqlQuery query(db);
	bool ok = true;
	const auto run = [&](const QString &sql) {
		if (!query.exec(sql)) {
			qDebug() << "PidLists::refresh" << query.lastError();
			ok = false;
		}
	};

	run(QStringLiteral("CREATE TEMP TABLE IF NOT EXISTS %1 ("
					   "list TEXT NOT NULL, code TEXT NOT NULL, name TEXT, "
					   "PRIMARY KEY (list, code))").arg(codesTable()));

		//The pipes, their ends and the symbols of each line are read many
		//times by the lists made of them, once per line or per symbol: as
		//views, each read worked them all out again, and a line list took
		//the square of the size of the project. They are TEMP tables with
		//indexes, filled below at each refresh from the SELECT a view would
		//have: same names, same columns, same rows. Made empty from that
		//SELECT, so each column keeps the type a view would give it; never
		//dropped (a query still open on one would refuse it), emptied.
	QList<QPair<QString, QString>> kept;
	const auto keep = [&](const QString &name, const QString &select, const QList<QStringList> &indexes) {
		run(QStringLiteral("CREATE TEMP TABLE IF NOT EXISTS %1 AS SELECT * FROM (%2) LIMIT 0").arg(name, select));
		for (const QStringList &columns : indexes)
			run(QStringLiteral("CREATE INDEX IF NOT EXISTS temp.%1_by_%2 ON %1 (%3)")
				.arg(name, columns.join(QLatin1Char('_')), columns.join(QStringLiteral(", "))));
		kept << qMakePair(name, select);
	};

		//The pipes, one row per pipe drawn: the inner SELECT reads its data
		//and its two ends, the outer one names its fluid and its material
	QString pipe = QStringLiteral("SELECT c.uuid AS uuid");
	for (const auto &datum : pipeData())
		pipe += QStringLiteral(", ") + pipeValue(datum.second) + QStringLiteral(" AS ") + datum.first;
	for (const QString &n : {QStringLiteral("1"), QStringLiteral("2")}) {
		const QString end = n == QLatin1String("1") ? QStringLiteral("from") : QStringLiteral("to");
		pipe += QStringLiteral(", c.terminal%1_element_uuid AS %2_uuid, COALESCE(ei%1.label, '') AS %2_label, ")
					.arg(n, end)
				+ typeOf(QStringLiteral("e") + n)
				+ QStringLiteral(" AS %2_type, COALESCE(t%1.name, '') AS %2_nozzle").arg(n, end);
	}
	pipe += QStringLiteral(
			", d.pos AS folio_number, di.folio AS folio, c.diagram_uuid AS folio_uuid "
			"FROM main.conductor c "
			"LEFT JOIN main.terminal t1 ON t1.uuid = c.terminal1_uuid AND t1.element_uuid = c.terminal1_element_uuid "
			"LEFT JOIN main.terminal t2 ON t2.uuid = c.terminal2_uuid AND t2.element_uuid = c.terminal2_element_uuid "
			"LEFT JOIN main.element e1 ON e1.uuid = c.terminal1_element_uuid "
			"LEFT JOIN main.element e2 ON e2.uuid = c.terminal2_element_uuid "
			"LEFT JOIN main.element_info ei1 ON ei1.element_uuid = c.terminal1_element_uuid "
			"LEFT JOIN main.element_info ei2 ON ei2.element_uuid = c.terminal2_element_uuid "
			"LEFT JOIN main.diagram d ON d.uuid = c.diagram_uuid "
			"LEFT JOIN main.diagram_info di ON di.diagram_uuid = c.diagram_uuid "
			"WHERE EXISTS (SELECT 1 FROM main.conductor_properties m WHERE m.conductor_uuid = c.uuid "
			"AND m.name = 'medium' AND m.value = '%1')").arg(TerminalData::mediumToString(TerminalData::Pipe));
	QStringList pipe_columns;
	for (const QString &column : pipeColumns()) {
		if (column.endsWith(QLatin1String("_name")))
			pipe_columns << QStringLiteral("COALESCE((SELECT k.name FROM temp.%1 k WHERE k.list = '%2' "
										   "AND k.code = p.%2), '') AS %3")
							.arg(codesTable(), column.chopped(5), column);
		else
			pipe_columns << QStringLiteral("p.%1 AS %1").arg(column);
	}
	keep(pipesView(),
		 QStringLiteral("SELECT ") + pipe_columns.join(QStringLiteral(", ")) + QStringLiteral(" FROM (") + pipe
		 + QStringLiteral(") p"),
		 {{QStringLiteral("uuid")}, {QStringLiteral("line_number")}, {QStringLiteral("from_uuid")},
		  {QStringLiteral("to_uuid")}});

		//What each pipe holds besides: its other "pid_" data
	QStringList fixed;
	for (const auto &datum : pipeData())
		fixed << QStringLiteral("'%1'").arg(datum.second);
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(pipeDataView()));
	run(QStringLiteral(
			"CREATE TEMP VIEW %1 AS SELECT cp.conductor_uuid AS uuid, cp.name AS name, cp.value AS value "
			"FROM main.conductor_properties cp "
			"WHERE cp.name LIKE 'pid\\_%' ESCAPE '\\' AND cp.name NOT IN (%2) "
			"AND TRIM(COALESCE(cp.value, '')) <> '' "
			"AND cp.conductor_uuid IN (SELECT uuid FROM temp.%3)")
		.arg(pipeDataView(), fixed.join(QStringLiteral(", ")), pipesView()));

		//Where the pipes end, one row per end; the size of a nozzle given
		//one by the placed symbol is its own (a nozzle which follows its
		//pipe, as those of a valve in line, never keeps one:
		//Element::setNozzleDiameters())
	QStringList ends;
	for (const QString &end : {QStringLiteral("from"), QStringLiteral("to")})
		ends << QStringLiteral("SELECT p.uuid AS pipe_uuid, p.line_number AS line_number, "
							   "p.%1_uuid AS element_uuid, p.%1_nozzle AS nozzle, "
							   "COALESCE(nz.dn, p.dn) AS dn FROM temp.%2 p LEFT JOIN ").arg(end, pipesView())
				+ nozzleSizes()
				+ QStringLiteral(" nz ON nz.element_uuid = p.%1_uuid AND nz.nozzle = p.%1_nozzle "
								 "WHERE COALESCE(p.%1_uuid, '') <> ''").arg(end);
	keep(pipeEndsView(), ends.join(QStringLiteral(" UNION ALL ")),
		 {{QStringLiteral("line_number"), QStringLiteral("element_uuid")}, {QStringLiteral("element_uuid")}});

		//The symbols a numbered line touches: on it where two of its ends
		//meet or more, else one of its ends
	keep(lineElementsView(),
		 QStringLiteral(
			"SELECT x.line_number AS line_number, x.element_uuid AS uuid, "
			"COALESCE(ei.label, '') AS label, ")
		+ typeOf(QStringLiteral("e")) + QStringLiteral(" AS type, ")
		+ ownValue(QStringLiteral("pid_symbol"), QStringLiteral("family")) + QStringLiteral(" AS family, "
			"CASE WHEN x.ends > 1 THEN 'on_line' ELSE 'end' END AS place, ")
		+ joined(QStringLiteral("y.dn"), QStringLiteral("temp.%1 y").arg(pipeEndsView()),
				 QStringLiteral("y.line_number = x.line_number AND y.element_uuid = x.element_uuid"), true)
		+ QStringLiteral(" AS dn, d.pos AS folio_number, di.folio AS folio, e.pos AS position "
			"FROM (SELECT line_number, element_uuid, COUNT(*) AS ends FROM temp.%1 "
			"WHERE line_number <> '' GROUP BY line_number, element_uuid) x "
			"LEFT JOIN main.element e ON e.uuid = x.element_uuid "
			"LEFT JOIN main.element_info ei ON ei.element_uuid = x.element_uuid "
			"LEFT JOIN main.diagram d ON d.uuid = e.diagram_uuid "
			"LEFT JOIN main.diagram_info di ON di.diagram_uuid = e.diagram_uuid").arg(pipeEndsView()),
		 {{QStringLiteral("line_number")}, {QStringLiteral("uuid")}});

		//The lines: each datum of their pipes, the symbols they end on
	QStringList line_columns{QStringLiteral("l.line_number AS line_number")};
	const QString of_line = QStringLiteral("q.line_number = l.line_number");
	const QString pipes_q = QStringLiteral("temp.%1 q").arg(pipesView());
	for (const QString &column : lineColumns()) {
		if (column == QLatin1String("line_number")) continue;
		if (column == QLatin1String("ends")) break;
		const bool size = column == QLatin1String("dn") || column == QLatin1String("od")
				|| column == QLatin1String("nominal_pressure");
		line_columns << joined(QStringLiteral("q.") + column, pipes_q, of_line, size)
						+ QStringLiteral(" AS ") + column;
	}
	const QString ends_of = QStringLiteral(
			"COALESCE((SELECT GROUP_CONCAT(n, ', ') FROM (SELECT %1 AS n FROM temp.%2 z "
			"WHERE z.line_number = l.line_number AND z.place = 'end' "
			"ORDER BY z.folio_number, z.position, z.uuid)), '') AS %3");
	line_columns << ends_of.arg(QStringLiteral("CASE WHEN z.label <> '' THEN z.label ELSE z.type END"),
								lineElementsView(), QStringLiteral("ends"))
				 << ends_of.arg(QStringLiteral("z.uuid"), lineElementsView(), QStringLiteral("end_uuids"))
				 << QStringLiteral("l.pipes AS pipes")
				 << joined(QStringLiteral("q.folio_number"), pipes_q, of_line, true, QStringLiteral(", "))
					+ QStringLiteral(" AS folios");
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(linesView()));
	run(QStringLiteral("CREATE TEMP VIEW %1 AS SELECT ").arg(linesView())
		+ line_columns.join(QStringLiteral(", "))
		+ QStringLiteral(" FROM (SELECT line_number, COUNT(*) AS pipes FROM temp.%1 GROUP BY line_number) l")
			.arg(pipesView()));

		//The same lists with the direction of flow (step 9f-ter). The
		//directions are those of the built folios, written by refreshFlow():
		//a pipe which has no row there has no known direction.
	run(QStringLiteral("CREATE TEMP TABLE IF NOT EXISTS %1 ("
					   "pipe_uuid TEXT PRIMARY KEY NOT NULL, direction TEXT NOT NULL)").arg(flowDirectionsTable()));

		//The pipes: their two ends in the direction of flow, those drawn
		//swapped for a pipe drawn against it
	QStringList pipe_flow_columns;
	for (const QString &column : pipeColumns())
		pipe_flow_columns << QStringLiteral("p.%1 AS %1").arg(column);
	pipe_flow_columns << QStringLiteral("COALESCE(f.direction, 'unknown') AS direction");
	const QList<QPair<QString, QString>> flow_ends{{QStringLiteral("from"), QStringLiteral("to")},
												   {QStringLiteral("to"), QStringLiteral("from")}};
	for (const auto &end : flow_ends)
		for (const QString &part : {QStringLiteral("uuid"), QStringLiteral("label"),
									QStringLiteral("type"), QStringLiteral("nozzle")})
			pipe_flow_columns << QStringLiteral("CASE f.direction WHEN 'forward' THEN COALESCE(p.%1_%3, '') "
												"WHEN 'backward' THEN COALESCE(p.%2_%3, '') ELSE '' END AS flow_%1_%3")
								 .arg(end.first, end.second, part);
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(pipeFlowView()));
	run(QStringLiteral("CREATE TEMP VIEW %1 AS SELECT ").arg(pipeFlowView())
		+ pipe_flow_columns.join(QStringLiteral(", "))
		+ QStringLiteral(" FROM temp.%1 p LEFT JOIN temp.%2 f ON f.pipe_uuid = p.uuid")
			.arg(pipesView(), flowDirectionsTable()));

		//The symbols of a line: the side of each of its ends, which receives
		//one pipe of the line only
	QStringList element_flow_columns;
	for (const QString &column : lineElementColumns())
		element_flow_columns << QStringLiteral("x.%1 AS %1").arg(column);
	const QString pipe_of_end = QStringLiteral(
			"EXISTS (SELECT 1 FROM temp.%1 pf WHERE pf.line_number = x.line_number AND pf.flow_%2_uuid = x.uuid)");
	element_flow_columns << QStringLiteral("CASE WHEN x.place <> 'end' THEN '' WHEN %1 THEN 'from' "
										   "WHEN %2 THEN 'to' ELSE '' END AS flow_side")
							.arg(pipe_of_end.arg(pipeFlowView(), QStringLiteral("from")),
								 pipe_of_end.arg(pipeFlowView(), QStringLiteral("to")));
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(lineElementFlowView()));
	run(QStringLiteral("CREATE TEMP VIEW %1 AS SELECT ").arg(lineElementFlowView())
		+ element_flow_columns.join(QStringLiteral(", "))
		+ QStringLiteral(" FROM temp.%1 x").arg(lineElementsView()));

		//The lines: where each one comes from and where it goes. An end is
		//written by its label; without one, by the other lines which end on
		//it (the branch of a tee), but equipment; else by its type. Two
		//off-page connectors linked to each other, both ends of the line, are
		//no end of it: a link is one row or two, read both ways.
	const QString other_lines = joined(
			QStringLiteral("y.line_number"), QStringLiteral("temp.%1 y").arg(pipeEndsView()),
			QStringLiteral("y.element_uuid = z.uuid AND y.line_number <> z.line_number"), false);
	const QString written = QStringLiteral("CASE WHEN z.label <> '' THEN z.label WHEN z.family <> 'equipment' AND ")
			+ other_lines + QStringLiteral(" <> '' THEN ") + other_lines + QStringLiteral(" ELSE z.type END");
	const QString linked_pair = QStringLiteral(
			"(COALESCE(ze.type, '') IN ('%1', '%2') AND EXISTS (SELECT 1 FROM main.link k JOIN temp.%3 w "
			"ON w.uuid = CASE WHEN k.element_uuid = z.uuid THEN k.linked_uuid ELSE k.element_uuid END "
			"WHERE (k.element_uuid = z.uuid OR k.linked_uuid = z.uuid) "
			"AND w.line_number = z.line_number AND w.place = 'end'))")
			.arg(ElementData::typeToString(ElementData::NextReport),
				 ElementData::typeToString(ElementData::PreviousReport), lineElementsView());
	const auto side_of = [&](const QString &value, const QString &side, const QString &column) {
		return QStringLiteral("CASE WHEN l.line_number = '' THEN '' ELSE COALESCE((SELECT GROUP_CONCAT(n, ', ') FROM (SELECT ")
				+ value
				+ QStringLiteral(" AS n FROM temp.%1 z LEFT JOIN main.element ze ON ze.uuid = z.uuid "
								 "WHERE z.line_number = l.line_number AND z.flow_side = '%2' AND NOT ")
					.arg(lineElementFlowView(), side)
				+ linked_pair
				+ QStringLiteral(" ORDER BY z.folio_number, z.position, z.uuid)), '') END AS ") + column;
	};
	QStringList line_flow_columns;
	for (const QString &column : lineColumns())
		line_flow_columns << QStringLiteral("l.%1 AS %1").arg(column);
	line_flow_columns << side_of(written, QStringLiteral("from"), QStringLiteral("flow_from"))
					  << side_of(written, QStringLiteral("to"), QStringLiteral("flow_to"))
					  << QStringLiteral("CASE WHEN l.line_number = '' THEN '' ELSE ")
						 + joined(QStringLiteral("pf.direction"), QStringLiteral("temp.%1 pf").arg(pipeFlowView()),
								  QStringLiteral("pf.line_number = l.line_number "
												 "AND pf.direction NOT IN ('forward', 'backward')"), false)
						 + QStringLiteral(" END AS flow_state")
					  << side_of(QStringLiteral("z.uuid"), QStringLiteral("from"), QStringLiteral("flow_from_uuids"))
					  << side_of(QStringLiteral("z.uuid"), QStringLiteral("to"), QStringLiteral("flow_to_uuids"));
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(lineFlowView()));
	run(QStringLiteral("CREATE TEMP VIEW %1 AS SELECT ").arg(lineFlowView())
		+ line_flow_columns.join(QStringLiteral(", "))
		+ QStringLiteral(" FROM temp.%1 l").arg(linesView()));

		//One row per placed symbol of a family that has a tag, once it has
		//one. The inner SELECT reads the fields, the outer one names the
		//unit and chooses the identifier (PidTag::identifier()); last, for
		//a valve or an instrument, what the pipes on its nozzles say.
	const QString in_line = QStringLiteral("CASE WHEN s.family IN ('valve', 'instrument') THEN %1 ELSE '' END AS %2");
	const QString on_symbol = QStringLiteral("(q.from_uuid = s.uuid OR q.to_uuid = s.uuid)");
	const QString pipe_side = QStringList{
			in_line.arg(joined(QStringLiteral("y.dn"), QStringLiteral("temp.%1 y").arg(pipeEndsView()),
							   QStringLiteral("y.element_uuid = s.uuid"), true), QStringLiteral("dn")),
			in_line.arg(joined(QStringLiteral("q.nominal_pressure"), pipes_q, on_symbol, true),
						QStringLiteral("nominal_pressure")),
			in_line.arg(joined(QStringLiteral("q.piping_class"), pipes_q, on_symbol, false),
						QStringLiteral("piping_class")),
			in_line.arg(joined(QStringLiteral("q.material"), pipes_q, on_symbol, false), QStringLiteral("material")),
			in_line.arg(joined(QStringLiteral("q.line_number"), pipes_q, on_symbol, false),
						QStringLiteral("line_number"))}.join(QStringLiteral(", "));
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(equipmentView()));
	run(QStringLiteral(
			"CREATE TEMP VIEW %1 AS SELECT "
			"s.uuid AS uuid, s.label AS label, s.unit AS unit, "
			"COALESCE((SELECT c.name FROM temp.%2 c WHERE c.list = 'unit' AND c.code = s.unit), '') AS unit_name, "
			"s.train AS train, "
			"CASE WHEN s.letters <> '' THEN s.letters ELSE s.prefix END AS identifier, "
			"s.number AS number, s.family AS family, s.role AS role, s.type AS type, "
			"s.description AS description, s.folio_number AS folio_number, s.folio AS folio, "
			"s.position AS position, s.folio_uuid AS folio_uuid, s.class AS class, ")
		.arg(equipmentView(), codesTable())
		+ pipe_side
		+ QStringLiteral(" FROM (SELECT e.uuid AS uuid, ei.label AS label, ")
		+ information(PidTag::unitKey()) + QStringLiteral(" AS unit, ")
		+ information(PidTag::trainKey()) + QStringLiteral(" AS train, ")
		+ information(PidTag::lettersKey()) + QStringLiteral(" AS letters, ")
		+ information(PidTag::orderKey()) + QStringLiteral(" AS number, ")
		+ ownValue(QStringLiteral("element"), QStringLiteral("prefix")) + QStringLiteral(" AS prefix, ")
		+ ownValue(QStringLiteral("pid_symbol"), QStringLiteral("family")) + QStringLiteral(" AS family, ")
		+ ownValue(QStringLiteral("pid_symbol"), QStringLiteral("role")) + QStringLiteral(" AS role, ")
		+ ownValue(QStringLiteral("pid_symbol"), QStringLiteral("class")) + QStringLiteral(" AS class, ")
		+ QStringLiteral(
			"COALESCE(REPLACE(REPLACE(e.definition, "
				"RTRIM(e.definition, REPLACE(e.definition, '/', '')), ''), '.elmt', ''), '') AS type, "
			"COALESCE(ei.description, '') AS description, "
			"d.pos AS folio_number, di.folio AS folio, e.pos AS position, e.diagram_uuid AS folio_uuid "
			"FROM main.element e "
			"JOIN main.element_info ei ON ei.element_uuid = e.uuid "
			"LEFT JOIN main.diagram d ON d.uuid = e.diagram_uuid "
			"LEFT JOIN main.diagram_info di ON di.diagram_uuid = e.diagram_uuid) s "
			"WHERE s.family IN ('equipment', 'valve', 'instrument') "
			"AND TRIM(COALESCE(s.label, '')) <> ''"));

		//What each of them holds besides: its "pid_" information but the
		//fields of its tag, which the view above has, then its own choices,
		//the two rows of an <option> (name, value) made one
	run(QStringLiteral("DROP VIEW IF EXISTS temp.%1").arg(equipmentDataView()));
	run(QStringLiteral(
			"CREATE TEMP VIEW %1 AS "
			"SELECT i.element_uuid AS uuid, i.name AS name, i.value AS value "
			"FROM main.element_information i "
			"WHERE i.name LIKE 'pid\\_%' ESCAPE '\\' "
			"AND i.name NOT IN ('%3', '%4', '%5', '%6') "
			"AND TRIM(COALESCE(i.value, '')) <> '' "
			"AND i.element_uuid IN (SELECT uuid FROM temp.%2) "
			"UNION ALL "
			"SELECT n.element_uuid, 'option_' || n.value, v.value "
			"FROM main.element_value n JOIN main.element_value v "
			"ON v.element_uuid = n.element_uuid AND v.section = n.section AND v.ord = n.ord "
			"AND v.name = 'value' "
			"WHERE n.section = 'options/option' AND n.name = 'name' "
			"AND TRIM(COALESCE(v.value, '')) <> '' "
			"AND n.element_uuid IN (SELECT uuid FROM temp.%2)")
		.arg(equipmentDataView(), equipmentView(), PidTag::unitKey(), PidTag::trainKey(),
			 PidTag::orderKey(), PidTag::lettersKey()));

		//The codes, as the project has them now
	const PidCodification codification = codificationOf(db);
	const QList<QPair<QString, QList<PidCodification::Entry>>> lists{
		{QStringLiteral("unit"), codification.functional_units},
		{QStringLiteral("fluid"), codification.fluids},
		{QStringLiteral("material"), codification.materials},
		{QStringLiteral("letters"), codification.instrument_letters},
		{QStringLiteral("analysis"), codification.analysis_parameters}};
	const bool own_transaction = db.transaction();
	run(QStringLiteral("DELETE FROM temp.%1").arg(codesTable()));
	query.prepare(QStringLiteral("INSERT OR IGNORE INTO temp.%1 (list, code, name) "
								 "VALUES (:list, :code, :name)").arg(codesTable()));
	for (const auto &list : lists) {
		for (const PidCodification::Entry &entry : list.second) {
			query.bindValue(QStringLiteral(":list"), list.first);
			query.bindValue(QStringLiteral(":code"), entry.code);
			query.bindValue(QStringLiteral(":name"), entry.name);
			if (!query.exec()) {
				qDebug() << "PidLists::refresh insert" << query.lastError();
				ok = false;
			}
		}
	}
		//The tables, in the order each one reads the one before it, the
		//pipes after the codes which name their fluid and their material
	for (const auto &table : std::as_const(kept)) {
		run(QStringLiteral("DELETE FROM temp.%1").arg(table.first));
		run(QStringLiteral("INSERT INTO temp.%1 SELECT * FROM (%2)").arg(table.first, table.second));
	}
	if (own_transaction && !db.commit()) {
		qDebug() << "PidLists::refresh commit" << db.lastError();
		ok = false;
	}
	return ok;
}

bool PidLists::refreshFlow(QSqlDatabase db, const QETProject *project)
{
	QSqlQuery query(db);
	bool ok = true;
	const bool own_transaction = db.transaction();
	if (!query.exec(QStringLiteral("DELETE FROM temp.%1").arg(flowDirectionsTable()))) {
		qDebug() << "PidLists::refreshFlow" << query.lastError();
		ok = false;
	}
	if (project) {
		query.prepare(QStringLiteral("INSERT OR REPLACE INTO temp.%1 (pipe_uuid, direction) "
									 "VALUES (:pipe_uuid, :direction)").arg(flowDirectionsTable()));
			//One build per folio (PidFlow::directions()), never one per pipe;
			//a folio is built by the caller, never here
		for (const Diagram *folio : project->folios()) {
			if (!folio->isLoaded()) continue;
			const QHash<const Conductor *, PidFlow::Direction> directions = PidFlow::directions(folio);
			for (auto it = directions.cbegin() ; it != directions.cend() ; ++it) {
				QString direction;
				switch (it.value()) {
					case PidFlow::Direction::Forward:  direction = QStringLiteral("forward"); break;
					case PidFlow::Direction::Backward: direction = QStringLiteral("backward"); break;
					case PidFlow::Direction::Both:     direction = QStringLiteral("both"); break;
					case PidFlow::Direction::Conflict: direction = QStringLiteral("conflict"); break;
					case PidFlow::Direction::Unknown:  break;
				}
				if (direction.isEmpty()) continue;
					//As the project database writes conductor.uuid
				query.bindValue(QStringLiteral(":pipe_uuid"), it.key()->uuid().toString());
				query.bindValue(QStringLiteral(":direction"), direction);
				if (!query.exec()) {
					qDebug() << "PidLists::refreshFlow insert" << query.lastError();
					ok = false;
				}
			}
		}
	}
	if (own_transaction && !db.commit()) {
		qDebug() << "PidLists::refreshFlow commit" << db.lastError();
		ok = false;
	}
	return ok;
}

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
#include "projectreports.h"

#include "../autoNum/assignvariables.h"
#include "../dataBase/projectdatabase.h"
#include "../pidlists.h"
#include "../qetproject.h"

#include <QCoreApplication>
#include <QFile>
#include <QFontMetricsF>
#include <QObject>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QSettings>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTextStream>

#include <algorithm>

namespace ProjectReports
{
	namespace
	{
			/// Where the titles of the reports are translated
		struct Text
		{
			Q_DECLARE_TR_FUNCTIONS(ProjectReports)
		};

			/// A device and its pin: =P+L-K1:13
		QString pin(const QString &device, const QString &terminal)
		{
				//A strip terminal's designation already ends with its number
			return QStringLiteral("%1 || CASE WHEN COALESCE(%2, '') = '' "
								  "OR substr(%1, -length(%2) - 1) = ':' || %2 THEN '' ELSE ':' || %2 END")
					.arg(device, terminal);
		}

		QString quoted(QString text)
		{
			text.replace(QLatin1Char('\''), QStringLiteral("''"));
			return QLatin1Char('\'') + text + QLatin1Char('\'');
		}

		/// "==A1=P1": the plant with its == level, as a designation starts
		QString plantText(const Place &place)
		{
			return autonum::AssignVariables::buildStructureId(
						autonum::AssignVariables::withHigherLevel(
							QLatin1Char('='), place.higher_plant, place.plant),
						QString(), QString());
		}

		/// "++S1+L1": the location with its ++ level
		QString locationText(const Place &place)
		{
			return autonum::AssignVariables::buildStructureId(
						QString(),
						autonum::AssignVariables::withHigherLevel(
							QLatin1Char('+'), place.higher_location, place.location),
						QString());
		}

			/// How a designation starts in @p place: "=P+L-", or "=P+" and "=P-"
		QStringList prefixes(const Place &place)
		{
				//"==A1=P", the == level in front of the plant; "++S1+L"
			const QString start = plantText(place);
			const QString location = locationText(place);
			if (!location.isEmpty())
				return {start + location + QLatin1Char('-')};
				//"=P+" also starts "=P++S1+L-"
			return {start + QLatin1Char('+'), start + QLatin1Char('-')};
		}

			/// Whether a sheet is shown by its own number, the one its title
			/// block shows (%F), or by its position in the project (%f): the
			/// setting "Use sheet numbers instead of their position in the
			/// project", which the Projects panel and cross references follow
		bool sheetLabels()
		{
			return QSettings().value(QStringLiteral("genericpanel/folio"), true).toBool();
		}
			/// The sheet at position @p position: its own number when the
			/// setting is on and that number was typed by hand (no %
			/// variable in it, like "20a"), else its position. A number made by
			/// a formula, like the default %id/%total, keeps the position, so
			/// reports of projects that never typed one stay as they were (#2088)
		QString sheetAt(const QString &position)
		{
			if (!sheetLabels())
				return position;
			return QStringLiteral(
				"COALESCE((SELECT NULLIF(TRIM(sf.folio), '') FROM qet_folios sf "
				"WHERE sf.folio_number = %1 AND (SELECT instr(ft.value, '%') FROM folio_titleblock ft "
				"WHERE ft.diagram_uuid = sf.folio_uuid AND ft.name = 'folio') = 0), %1)").arg(position);
		}
			/// The sheet column of the view @p view, which has folio_number.
			/// A subquery, "(SELECT ...) AS name", by its name: the P&ID fork
			/// leaves pipes and P&ID symbols out of some lists that way
		QString sheet(const QString &view)
		{
			const QString as = QStringLiteral(") AS ");
			const QString name = view.startsWith(QLatin1Char('(')) && view.lastIndexOf(as) > 0
					? view.mid(view.lastIndexOf(as) + as.size())
					: view;
			return sheetAt(name + QStringLiteral(".folio_number"));
		}
		QString csvField(const QString &value)
		{
			if (value.contains(QLatin1Char(';')) || value.contains(QLatin1Char('"'))
					|| value.contains(QLatin1Char('\n'))) {
				QString escaped = value;
				escaped.replace(QLatin1Char('"'), QStringLiteral("\"\""));
				return QLatin1Char('"') + escaped + QLatin1Char('"');
			}
			return value;
		}

			/// A field holding a plain number, else NULL: as the parts
			/// list's costing reads a price (BomExport::groupedQuery()),
			/// so "45 mm" or "1,2,3" is no size rather than a wrong one
		QString number(const QString &field)
		{
			const QString value = QStringLiteral("REPLACE(TRIM(%1), ',', '.')").arg(field);
			return QStringLiteral(
				"CASE WHEN %1 GLOB '*[0-9]*' AND %1 NOT GLOB '*[^0-9.]*' "
				"AND %1 NOT GLOB '*.*.*' THEN CAST(%1 AS REAL) END").arg(value);
		}

			/// @p value written with at most @p places decimals, no trailing zeros
		QString decimal(const QString &value, int places)
		{
			return QStringLiteral(
				"CASE WHEN %1 IS NULL THEN NULL "
				"ELSE RTRIM(RTRIM(PRINTF('%.%2f', %1), '0'), '.') END").arg(value).arg(places);
		}

			/// The date @p text holds as 2026-11-28, from 2026-11-28 or
			/// 28/11/2026; NULL otherwise (a year of two digits is left
			/// out: 01/02/03 says nothing sure)
		QString dateKeySql(const QString &text)
		{
			return QStringLiteral(
				"CASE WHEN %1 GLOB '[0-9][0-9][0-9][0-9]-[0-9][0-9]-[0-9][0-9]*' THEN substr(%1, 1, 10) "
				"WHEN %1 GLOB '[0-9][0-9]/[0-9][0-9]/[0-9][0-9][0-9][0-9]' "
					"THEN substr(%1, 7, 4) || '-' || substr(%1, 4, 2) || '-' || substr(%1, 1, 2) "
				"END").arg(text);
		}

			/// "clouds AS (...)": one row per revision cloud or review note
			/// (RevisionCloudItem), from the rows of its <shape> in
			/// drawing_item, so folios not built yet are read too; a field
			/// not written is ''. No place on the folio ("B3"): the shape
			/// table holds it, and reading that table builds every folio
			/// (projectDataBase::newQuery()).
		QString cloudRowsSql()
		{
			const auto field = [](const char *name) {
				return QStringLiteral("COALESCE(MAX(CASE WHEN d.name = '%1' THEN d.value END), '')")
						.arg(QLatin1String(name));
			};
			return QStringLiteral(
				"clouds AS (SELECT d.item_uuid AS uuid, %1 AS cloud, %2 AS revision, %3 AS comment, "
				"%4 AS author, %5 AS date, %6 AS reply, %7 = 'true' AS done, "
				"f.folio_number AS folio_number, COALESCE(f.title, '') AS folio_title "
				"FROM drawing_item d LEFT JOIN qet_folios f ON f.folio_uuid = d.folio_uuid "
				"WHERE d.section = 'shape' GROUP BY d.item_uuid, d.folio_uuid)")
					.arg(field("cloud"), field("revision"), field("comment"), field("author"),
						 field("date"), field("reply"), field("done"));
		}
	}

	QString Place::text() const
	{
		return plantText(*this) + locationText(*this);
	}

	/**
		@return every report, in the order they are offered
	*/
	QList<Report> all()
	{
		const QString number_order = QStringLiteral(
				"CASE WHEN wire_number GLOB '[0-9]*' THEN 0 ELSE 1 END, "
				"CAST(wire_number AS INTEGER), wire_number");

		QList<Report> list;
		{
			Report r;
			r.id = QStringLiteral("parts");
			r.title = Text::tr("Parts list");
				//No symbol of a P&ID: the P&ID equipment list has them
			r.source = QStringLiteral("(SELECT * FROM qet_device_list WHERE %1) AS qet_device_list")
					.arg(projectDataBase::notPidSymbolSql(QStringLiteral("head_uuid")));
			r.places = {QStringLiteral("structure_id")};
			r.order = QStringLiteral("structure_id");
			r.columns = {{QStringLiteral("structure_id"), Text::tr("Device")},
						 {QStringLiteral("description"), Text::tr("Description")},
						 {QStringLiteral("model"), Text::tr("Model")},
						 {QStringLiteral("articles"), Text::tr("Part number")},
						 {QStringLiteral("symbols"), Text::tr("Symbols")},
						 {sheet(r.source), Text::tr("Sheet")},
						 {QStringLiteral("position"), Text::tr("Position")}};
			list << r;
		}
		{
			Report r;
			r.id = QStringLiteral("wires");
			r.title = Text::tr("Wire list");
				//No pipe and no signal line: they are no wires
			r.source = QStringLiteral("(SELECT * FROM qet_wires WHERE %1) AS qet_wires")
					.arg(projectDataBase::electricalWireSql(QStringLiteral("medium")));
			r.places = {QStringLiteral("from_structure_id"), QStringLiteral("to_structure_id")};
			r.order = QStringLiteral("folio_number, ") + number_order;
			r.columns = {{QStringLiteral("wire_number"), Text::tr("Wire")},
						 {QStringLiteral("section"), Text::tr("Section")},
						 {QStringLiteral("colour"), Text::tr("Colour")},
						 {pin(QStringLiteral("from_structure_id"), QStringLiteral("from_terminal")), Text::tr("From")},
						 {pin(QStringLiteral("to_structure_id"), QStringLiteral("to_terminal")), Text::tr("To")},
						 {QStringLiteral("cable"), Text::tr("Cable")},
						 {sheet(QStringLiteral("qet_wires")), Text::tr("Sheet")}};
			list << r;
		}
		{
				//The devices' pins, not the folio reports which only carry
				//the potential across folios: their labels are its names
			Report r;
			r.id = QStringLiteral("potentials");
			r.title = Text::tr("Potential list");
			r.potentials = true;
			r.source = QStringLiteral(
				"(WITH ends AS ("
					"SELECT m.potential_id AS id, w.from_device_uuid AS device, %1 AS pin "
					"FROM qet_wires w JOIN temp.potential_member m ON m.wire_uuid = w.wire_uuid "
					"UNION SELECT m.potential_id, w.to_device_uuid, %2 "
					"FROM qet_wires w JOIN temp.potential_member m ON m.wire_uuid = w.wire_uuid), "
				"pins AS (SELECT id, group_concat(pin, ', ') AS pins, COUNT(*) AS count FROM "
					"(SELECT e.id, e.pin FROM ends e JOIN element d ON d.uuid = e.device "
					"WHERE d.type NOT IN ('next_report', 'previous_report') ORDER BY e.id, e.pin) "
					"GROUP BY id) "
				"SELECT v.wire_numbers, v.names, v.wires, v.first_folio_number, v.folios, "
				"p.pins, COALESCE(p.count, 0) AS count "
				"FROM temp.potential_view v LEFT JOIN pins p ON p.id = v.potential_id)")
					.arg(pin(QStringLiteral("w.from_structure_id"), QStringLiteral("w.from_terminal")),
						 pin(QStringLiteral("w.to_structure_id"), QStringLiteral("w.to_terminal")));
			r.places = {QStringLiteral("pins")};
			r.places_inside = true;
			r.order = QStringLiteral("first_folio_number, wire_numbers");
			r.columns = {{QStringLiteral("wire_numbers"), Text::tr("Wire numbers")},
						 {QStringLiteral("names"), Text::tr("Names")},
						 {QStringLiteral("count"), Text::tr("Pins")},
						 {QStringLiteral("pins"), Text::tr("Connected")},
						 {sheetAt(QStringLiteral("first_folio_number")), Text::tr("First sheet")},
						 {QStringLiteral("folios"), Text::tr("Sheets")}};
			list << r;
		}
		{
			Report r;
			r.id = QStringLiteral("terminals");
			r.title = Text::tr("Terminal list");
			r.source = QStringLiteral("qet_terminals");
			r.places = {QStringLiteral("strip_id")};
			r.order = QStringLiteral("strip_id, strip_uuid, position, level");
			r.columns = {{QStringLiteral("strip_id"), Text::tr("Strip")},
						 {QStringLiteral("position + 1"), Text::tr("Position")},
						 {QStringLiteral("label"), Text::tr("Terminal")},
						 {QStringLiteral("wires"), Text::tr("Wires")},
						 {QStringLiteral("connected_to"), Text::tr("Connected")},
						 {sheet(r.source), Text::tr("Sheet")}};
			list << r;
		}
		{
			Report r;
			r.id = QStringLiteral("cables");
			r.title = Text::tr("Cable list");
			r.source = QStringLiteral("qet_cables");
			r.places = {QStringLiteral("structure_id")};
			r.order = QStringLiteral("structure_id");
			r.columns = {{QStringLiteral("structure_id"), Text::tr("Cable")},
						 {QStringLiteral("type"), Text::tr("Type")},
						 {QStringLiteral("cores"), Text::tr("Cores")},
						 {QStringLiteral("wired_cores"), Text::tr("Wired")},
						 {QStringLiteral("length"), Text::tr("Length")},
						 {sheet(r.source), Text::tr("Sheet")},
						 {QStringLiteral("comment"), Text::tr("Comment"), true}};
			list << r;
		}
		{
			Report r;
			r.id = QStringLiteral("cores");
			r.title = Text::tr("Cable core list");
			r.source = QStringLiteral("qet_cable_cores");
			r.places = {QStringLiteral("structure_id")};
			r.order = QStringLiteral("structure_id, cable_uuid, position");
			r.columns = {{QStringLiteral("structure_id"), Text::tr("Cable")},
						 {QStringLiteral("core"), Text::tr("Core")},
						 {QStringLiteral("wire_number"), Text::tr("Wire")},
						 {QStringLiteral("section"), Text::tr("Section")},
						 {pin(QStringLiteral("from_structure_id"), QStringLiteral("from_terminal")), Text::tr("From")},
						 {pin(QStringLiteral("to_structure_id"), QStringLiteral("to_terminal")), Text::tr("To")},
						 {sheet(r.source), Text::tr("Sheet")},
							//A core marked as a spare (#2043); the column is
							//left out while the project marks none
						 {QStringLiteral("CASE WHEN spare = 1 THEN '%1' END")
							  .arg(Text::tr("spare", "a cable core kept free on purpose")
									   .replace(QLatin1Char('\''), QLatin1String("''"))),
						  Text::tr("Spare"), true}};
			list << r;
		}
		{
			Report r;
			r.id = QStringLiteral("plc");
			r.title = Text::tr("PLC input and output list");
			r.source = QStringLiteral("qet_plc_io");
			r.places = {QStringLiteral("structure_id")};
			r.order = QStringLiteral("structure_id, plc_uuid, entry");
			r.columns = {{QStringLiteral("structure_id"), Text::tr("PLC")},
						 {QStringLiteral("article"), Text::tr("Part number")},
						 {QStringLiteral("entry"), Text::tr("Entry")},
						 {QStringLiteral("address"), Text::tr("Address")},
						 {QStringLiteral("type"), Text::tr("Type")},
						 {QStringLiteral("function"), Text::tr("Function")},
						 {sheet(r.source), Text::tr("Sheet")},
						 {QStringLiteral("position"), Text::tr("Position")}};
			list << r;
		}
		{
				//How much mounting space the parts of each place take
				//(#1878 A5): width x height of each part, from its part
				//data (Width [mm], Height [mm]), times its quantity read
				//as the parts list reads it (BomExport::groupedQuery()).
				//A device counts once, as in the parts list: a coil and
				//its contacts are one part, with or without a label, and
				//the largest size any of its symbols gives is its size, so
				//part data copied onto a contact is not counted twice. It
				//is in the place of its head (the coil), and left out with
				//it when the head is left out of the parts list. Any other
				//symbol without a label is a part of its own. Folio reports
				//are not parts. A part with a part number but no size is
				//counted apart, so a total that misses some parts says so.
			Report r;
			r.id = QStringLiteral("space");
			r.title = Text::tr("Panel space list");
			r.source = QStringLiteral(
				"(WITH symbol AS (SELECT d.device_uuid, d.kind, d.structure_id, "
					"COALESCE(d.plant, '') AS plant, COALESCE(d.location, '') AS location, "
						//Its == and ++, as qet_locations splits by them
					"d.higher_plant, d.higher_location, "
					"COALESCE(d.label, '') AS label, d.folio_number, d.position, "
					"(SELECT l.linked_uuid FROM link l JOIN element m ON m.uuid = l.linked_uuid "
					"WHERE l.element_uuid = d.device_uuid AND m.type = 'master' LIMIT 1) AS master_uuid, "
					"%1 AS w, %2 AS h, %3 AS depth, "
					"CAST(REPLACE(COALESCE(NULLIF(TRIM(ei.quantity), ''), '1'), ',', '.') AS REAL) AS q, "
					"TRIM(COALESCE(ei.manufacturer_reference, '')) AS article, "
					"COALESCE(LOWER(TRIM(ei.exclude_from_bom)), '') IN ('true', '1', 'yes', 'on') AS excluded "
					"FROM qet_devices d LEFT JOIN element_info ei ON ei.element_uuid = d.device_uuid "
					"WHERE COALESCE(d.kind, '') NOT IN ('next_report', 'previous_report')), "
				"member AS (SELECT s.*, "
					"CASE WHEN s.master_uuid IS NOT NULL THEN "
						"CASE WHEN COALESCE(m.label, '') = '' THEN 'symbol:' || s.master_uuid ELSE m.structure_id END "
					"WHEN s.label = '' THEN 'symbol:' || s.device_uuid ELSE s.structure_id END AS device, "
					"CASE WHEN s.kind = 'master' THEN 0 WHEN s.master_uuid IS NULL THEN 1 ELSE 2 END AS rank, "
					"CASE WHEN NOT s.excluded AND s.w > 0 AND s.h > 0 AND s.q > 0 "
						"THEN s.w * s.h * s.q END AS area "
					"FROM symbol s LEFT JOIN qet_devices m ON m.device_uuid = s.master_uuid), "
				"part AS (SELECT plant, location, higher_plant, higher_location, excluded, "
					"MAX(area) OVER (PARTITION BY device) AS area, "
					"MAX(CASE WHEN NOT excluded THEN depth END) OVER (PARTITION BY device) AS depth, "
					"MAX(NOT excluded AND article <> '') OVER (PARTITION BY device) AS has_article, "
					"ROW_NUMBER() OVER (PARTITION BY device "
						"ORDER BY rank, folio_number, position, device_uuid) AS n FROM member), "
				"place AS (SELECT plant, location, higher_plant, higher_location, COUNT(area) AS sized, "
					"SUM(area IS NULL AND has_article) AS unsized, "
					"TOTAL(area) AS area, MAX(depth) AS depth "
					"FROM part WHERE n = 1 AND NOT excluded GROUP BY plant, location, higher_plant, higher_location) "
					//The place's name as every other list writes it
				"SELECT p.*, COALESCE(k.structure_id, '') AS structure_id FROM place p "
				"LEFT JOIN qet_locations k ON k.plant = p.plant AND k.location = p.location "
					"AND k.higher_plant = p.higher_plant AND k.higher_location = p.higher_location "
				"WHERE p.sized > 0 OR p.unsized > 0)")
					.arg(number(QStringLiteral("ei.width")), number(QStringLiteral("ei.height")),
						 number(QStringLiteral("ei.depth")));
				//A designation of the place starts so: "=P+L-K1"
			r.places = {QStringLiteral("(structure_id || '-')")};
			r.order = QStringLiteral("plant, location");
			r.columns = {{QStringLiteral("CASE WHEN structure_id = '' THEN %1 ELSE structure_id END")
							  .arg(quoted(Text::tr("(no place)"))), Text::tr("Place")},
						 {QStringLiteral("sized"), Text::tr("Parts with a size")},
						 {decimal(QStringLiteral("area / 1000000.0"), 6), Text::tr("Area [m²]")},
						 {decimal(QStringLiteral("depth"), 1), Text::tr("Deepest [mm]")},
						 {QStringLiteral("unsized"), Text::tr("Parts without a size")}};
			list << r;
		}
		{
				//The equipment of a P&ID (PidLists): the symbols with a tag,
				//then one column per value they hold. An exchange file read
				//by a spreadsheet or another program: its columns keep the
				//names of the view, in every language. The places of the
				//electrical structure do not apply to it.
			Report r;
			r.id = QStringLiteral("pid_equipment");
			r.title = Text::tr("P&ID equipment list");
			r.source = PidLists::equipmentView();
			r.pivot = PidLists::equipmentDataView();
			r.order = QStringLiteral("unit, CAST(train AS INTEGER), train, label, uuid");
			for (const QString &column : PidLists::equipmentColumns())
				if (column != QLatin1String("folio_uuid"))
					r.columns << Column{column, column};
			list << r;
		}
		{
				//The lines of a P&ID, one row per line number, those without
				//one last, together; same exchange columns as above. With
				//the direction of flow (where each line comes from and
				//goes): the window has every folio built already.
			Report r;
			r.id = QStringLiteral("pid_lines");
			r.title = Text::tr("P&ID line list");
			r.source = PidLists::lineFlowView();
			r.order = QStringLiteral("line_number = '', line_number");
			for (const QString &column : PidLists::lineFlowColumns())
				r.columns << Column{column == QLatin1String("line_number")
									? QStringLiteral("CASE WHEN line_number = '' THEN %1 ELSE line_number END")
										  .arg(quoted(Text::tr("(no number)")))
									: column, column};
			list << r;
		}
		{
				//What each numbered line runs through, then where it ends,
				//and on which side of the flow
			Report r;
			r.id = QStringLiteral("pid_line_elements");
			r.title = Text::tr("P&ID elements by line");
			r.source = PidLists::lineElementFlowView();
			r.order = QStringLiteral("line_number, place = 'end', folio_number, position, uuid");
			for (const QString &column : PidLists::lineElementFlowColumns())
				r.columns << Column{column, column};
			list << r;
		}
		{
				//The pipes one by one, their direction of flow, then one
				//column per other datum. The source stays the name of a
				//view: pivoted() reads its uuid by that name.
			Report r;
			r.id = QStringLiteral("pid_pipes");
			r.title = Text::tr("P&ID pipes");
			r.source = PidLists::pipeFlowView();
			r.pivot = PidLists::pipeDataView();
			r.order = QStringLiteral("line_number = '', line_number, folio_number, uuid");
			for (const QString &column : PidLists::pipeFlowColumns())
				if (column != QLatin1String("folio_uuid"))
					r.columns << Column{column, column};
			list << r;
		}
		{
				//The revision clouds (RevisionCloudItem), read from the rows
				//of their <shape> in drawing_item, folios not built included:
				//its index, and the date and description of that revision in
				//the project's list, found by its text (a revision has no
				//other name). By revision, the latest first, then by folio;
				//an index the list does not hold comes last.
			Report r;
			r.id = QStringLiteral("revision_clouds");
			r.title = Text::tr("Revision clouds");
			r.source = QStringLiteral(
				"(WITH %1, "
				"listed AS (SELECT TRIM(revision) AS revision, MAX(position) AS position "
					"FROM qet_revisions GROUP BY TRIM(revision)) "
				"SELECT c.*, l.position AS revision_position, "
				"COALESCE(q.date, '') AS revision_date, COALESCE(q.description, '') AS revision_description "
				"FROM clouds c LEFT JOIN listed l ON l.revision = TRIM(c.revision) "
				"LEFT JOIN qet_revisions q ON q.position = l.position "
				"WHERE c.cloud = 'revision')").arg(cloudRowsSql());
			r.order = QStringLiteral("revision_position IS NULL, revision_position DESC, "
									 "folio_number, uuid");
			r.columns = {{QStringLiteral("revision"), Text::tr("Revision")},
						 {QStringLiteral("revision_date"), Text::tr("Date")},
						 {QStringLiteral("revision_description"), Text::tr("Description")},
						 {QStringLiteral("folio_number"), Text::tr("Sheet")},
						 {QStringLiteral("folio_title"), Text::tr("Title")}};
			list << r;
		}
		{
				//The review notes, those still to do first, then by sheet and
				//by date: a free text, read as a date when it is 2026-11-28
				//or 28/11/2026 (the short format of a French system), else
				//after them, as text
			Report r;
			r.id = QStringLiteral("review_notes");
			r.title = Text::tr("Review notes");
			r.source = QStringLiteral("(WITH %1 SELECT *, %2 AS date_key FROM clouds WHERE cloud = 'review')")
					.arg(cloudRowsSql(), dateKeySql(QStringLiteral("TRIM(date)")));
			r.order = QStringLiteral("done, folio_number, date_key IS NULL, date_key, date, uuid");
			r.columns = {{QStringLiteral("folio_number"), Text::tr("Sheet")},
						 {QStringLiteral("comment"), Text::tr("Comment")},
						 {QStringLiteral("author"), Text::tr("Author")},
						 {QStringLiteral("date"), Text::tr("Date")},
						 {QStringLiteral("CASE WHEN done THEN %1 ELSE %2 END")
							  .arg(quoted(Text::tr("Done", "review note")),
								   quoted(Text::tr("To do", "review note"))), Text::tr("State")},
						 {QStringLiteral("reply"), Text::tr("Reply")}};
			list << r;
		}
		return list;
	}

		/// @p report with one column more per name its pivot view holds in
		/// @p project, and no pivot left to do
	static Report pivoted(QETProject *project, Report report)
	{
		QSqlQuery names = project->dataBase()->newQuery(
				QStringLiteral("SELECT DISTINCT name FROM %1 ORDER BY name").arg(report.pivot));
		while (names.next()) {
			const QString name = names.value(0).toString();
			report.columns << Column{QStringLiteral("SELECT p.value FROM %1 p WHERE p.uuid = %2.uuid "
													"AND p.name = %3 LIMIT 1")
									 .arg(report.pivot, report.source, quoted(name)), name};
		}
		report.pivot.clear();
		return report;
	}

	Report report(const QString &id)
	{
		for (const Report &r : all())
			if (r.id == id) return r;
		return Report();
	}

	/**
		@return the plants and the locations of the project, a plant before
		its locations
	*/
	QList<Place> places(QETProject *project)
	{
		QList<Place> list;
		if (!project || !project->dataBase()) return list;
		project->dataBase()->updateDB();
		QSqlQuery query = project->dataBase()->newQuery(QStringLiteral(
				"SELECT DISTINCT plant, location, higher_plant, higher_location FROM qet_locations "
				"ORDER BY higher_plant, plant, higher_location, location"));
		Place last_plant;
		bool first = true;
		while (query.next()) {
			Place place{query.value(0).toString().trimmed(), query.value(1).toString().trimmed(),
						query.value(2).toString().trimmed(), query.value(3).toString().trimmed()};
				//The plant under its ==, before its locations
			const Place plant{place.plant, QString(), place.higher_plant, QString()};
			if ((first || plant.text() != last_plant.text()) && !plant.text().isEmpty())
				list << plant;
			first = false;
			last_plant = plant;
			if (!place.location.isEmpty() || !place.higher_location.isEmpty())
				list << place;
		}
		return list;
	}

	/**
		@return the query behind the plants and locations screen: qet_locations
		with nothing added, so the screen and the database cannot disagree.
		The columns are, in order: plant, location, designation, symbols,
		folios, the position of the first folio.
	*/
	QString locationsSql()
	{
		return QStringLiteral(
			"SELECT plant, location, structure_id, symbols, folios, first_folio_number "
			"FROM qet_locations ORDER BY plant, location");
	}

	/**
		@return every plant and location of @p project with how many symbols
		and folios each holds. A symbol or folio with neither is the row whose
		plant and location are both empty.
	*/
	Table locations(QETProject *project)
	{
		Table table;
		table.headers = {Text::tr("Plant"), Text::tr("Location"), Text::tr("Designation"),
						 Text::tr("Symbols"), Text::tr("Folios"), Text::tr("First folio")};
		if (!project || !project->dataBase()) {
			table.error = Text::tr("The project has no database.");
			return table;
		}
		project->dataBase()->updateDB();
		QSqlQuery query = project->dataBase()->newQuery(locationsSql());
		while (query.next()) {
			QStringList row;
			for (int i = 0 ; i < 6 ; ++i)
				row << query.value(i).toString();
			table.rows << row;
		}
		if (query.lastError().isValid())
			table.error = query.lastError().text();
		return table;
	}

	/**
		@return the query of @p report, limited to @p place
	*/
	QString sql(const Report &report, const Place &place)
	{
		QStringList columns;
		for (int i = 0 ; i < report.columns.size() ; ++i)
			columns << QStringLiteral("(%1) AS c%2").arg(report.columns.at(i).sql).arg(i);
		QString text = QStringLiteral("SELECT %1 FROM %2").arg(columns.join(QStringLiteral(", ")), report.source);
		if (!report.places.isEmpty() && (!place.plant.isEmpty() || !place.location.isEmpty())) {
			QStringList tests;
			const QStringList starts = prefixes(place);
			for (const QString &column : report.places) {
				for (const QString &start : starts) {
					if (report.places_inside)
						tests << QStringLiteral("instr(%1, %2) > 0").arg(column, quoted(start));
					else
						tests << QStringLiteral("substr(%1, 1, %2) = %3")
								 .arg(column).arg(start.size()).arg(quoted(start));
				}
			}
			text += QStringLiteral(" WHERE ") + tests.join(QStringLiteral(" OR "));
		}
		if (!report.order.isEmpty())
			text += QStringLiteral(" ORDER BY ") + report.order;
		return text;
	}

	/**
		@return @p report as it stands now, limited to @p place
	*/
	Table read(QETProject *project, const Report &report, const Place &place)
	{
			//Its columns depend on the project: found first
		if (!report.pivot.isEmpty() && project && project->dataBase()) {
			project->dataBase()->updateDB();
			return read(project, pivoted(project, report), place);
		}
		Table table;
		for (const Column &column : report.columns)
			table.headers << column.title;
		if (!project || !project->dataBase()) {
			table.error = QObject::tr("The project has no database.");
			return table;
		}
		project->dataBase()->updateDB();
		if (report.potentials)
			projectDataBase::refreshPotentialMembersOf(project->dataBase()->database());
		QSqlQuery query = project->dataBase()->newQuery(sql(report, place), &table.error);
		if (!table.error.isEmpty()) return table;
		while (query.next()) {
			QStringList row;
			for (int i = 0 ; i < report.columns.size() ; ++i)
				row << query.value(i).toString();
			table.rows << row;
		}

			//A column shown only when used goes while nothing in the whole
			//project fills it -- the project, not the place asked for, so
			//every place's list has the same columns. From the right, so
			//the indexes still to be read hold.
		for (int i = report.columns.size() - 1 ; i >= 0 ; --i) {
			if (!report.columns.at(i).when_used) continue;
			QString error;
			QSqlQuery used = project->dataBase()->newQuery(
				QStringLiteral("SELECT 1 FROM %1 WHERE TRIM(COALESCE(%2, '')) <> '' LIMIT 1")
					.arg(report.source, report.columns.at(i).sql), &error);
			if (!error.isEmpty() || used.next()) continue;
			table.headers.removeAt(i);
			for (QStringList &row : table.rows) row.removeAt(i);
		}
		return table;
	}

	/**
		@brief writeCsv
		Semicolon separated, as the project's other lists.
	*/
	bool writeCsv(const Table &table, const QString &path, QString *error)
	{
		QSaveFile file(path);
		if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
			if (error) *error = file.errorString();
			return false;
		}
		QTextStream out(&file);
		const auto line = [&out](const QStringList &fields) {
			QStringList cells;
			for (const QString &field : fields) cells << csvField(field);
			out << cells.join(QLatin1Char(';')) << '\n';
		};
		line(table.headers);
		for (const QStringList &row : table.rows) line(row);
		out.flush();
		if (!file.commit()) {
			if (error) *error = file.errorString();
			return false;
		}
		return true;
	}

	/**
		@brief writePdf
		The list on landscape A4 pages: its title and the column titles on
		each page, long cells wrapped, the page number at the foot.
		@return the number of pages, 0 on failure
	*/
	int writePdf(const Table &table, const QString &title, const QString &subtitle,
				 const QString &path, QString *error)
	{
		QPdfWriter writer(path);
		writer.setTitle(title);
		writer.setResolution(300);
		writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), QPageLayout::Landscape,
										 QMarginsF(10, 10, 10, 10), QPageLayout::Millimeter));
		QPainter painter;
		if (!painter.begin(&writer)) {
			if (error) *error = QObject::tr("Cannot write the file.");
			return 0;
		}
		QFont font = painter.font();
		font.setPointSizeF(8);
		QFont bold = font;
		bold.setBold(true);
		QFont heading = font;
		heading.setPointSizeF(12);
		heading.setBold(true);
		const QFontMetricsF metrics(font, &writer);
		const QFontMetricsF bold_metrics(bold, &writer);
		const QRectF page(QPointF(0, 0), QSizeF(writer.width(), writer.height()));
		const qreal gap = metrics.averageCharWidth();
		const int columns = int(table.headers.size());
		if (!columns) {
			painter.end();
			return 0;
		}

			//Each column as wide as its text, a long one not more than a
			//third of the page; what is over or left is shared out
		QList<qreal> widths(columns, 0);
		for (int c = 0 ; c < columns ; ++c)
			widths[c] = bold_metrics.horizontalAdvance(table.headers.at(c));
		for (const QStringList &row : table.rows)
			for (int c = 0 ; c < columns ; ++c)
				widths[c] = std::max(widths.at(c), std::min(metrics.horizontalAdvance(row.at(c)),
															page.width() / 3));
		qreal total = 0;
		for (qreal &width : widths) {
			width += 2 * gap;
			total += width;
		}
		const qreal scale = page.width() / total;
		for (qreal &width : widths) width *= scale;

		const int flags = Qt::TextWordWrap | Qt::TextWrapAnywhere | Qt::AlignLeft | Qt::AlignTop;
		const auto heightOf = [&](const QStringList &row, const QFontMetricsF &m) {
			qreal height = m.height();
			for (int c = 0 ; c < columns ; ++c)
				height = std::max(height, m.boundingRect(QRectF(0, 0, widths.at(c) - 2 * gap, 1e7),
														 flags, row.at(c)).height());
			return height + gap / 2;
		};

			//Which rows go on which page, before anything is drawn: each
			//page says how many there are
		const qreal title_height = QFontMetricsF(heading, &writer).height() * 1.4
				+ (subtitle.isEmpty() ? 0 : metrics.height() * 1.4);
		const qreal header_height = heightOf(table.headers, bold_metrics);
		const qreal foot_height = metrics.height() * 1.4;
		const qreal body = page.height() - title_height - header_height - foot_height;
		QList<qreal> heights;
		heights.reserve(table.rows.size());
		QList<int> first_of_page{0};
		qreal used = 0;
		for (int r = 0 ; r < table.rows.size() ; ++r) {
			const qreal height = std::min(heightOf(table.rows.at(r), metrics), body);
			heights << height;
			if (used + height > body) {
				first_of_page << r;
				used = 0;
			}
			used += height;
		}

		const auto drawRow = [&](const QStringList &row, qreal y, qreal height) {
			qreal x = 0;
			for (int c = 0 ; c < columns ; ++c) {
				painter.drawText(QRectF(x + gap, y, widths.at(c) - 2 * gap, height), flags, row.at(c));
				x += widths.at(c);
			}
		};
		const int pages = int(first_of_page.size());
		for (int p = 0 ; p < pages ; ++p) {
			if (p) writer.newPage();
			painter.setFont(heading);
			qreal y = 0;
			painter.drawText(QRectF(0, y, page.width(), title_height), Qt::AlignLeft | Qt::AlignTop, title);
			y += QFontMetricsF(heading, &writer).height() * 1.4;
			painter.setFont(font);
			if (!subtitle.isEmpty())
				painter.drawText(QRectF(0, y, page.width(), metrics.height() * 1.4),
								 Qt::AlignLeft | Qt::AlignTop, subtitle);
			y = title_height;
			painter.setFont(bold);
			drawRow(table.headers, y, header_height);
			y += header_height;
			painter.drawLine(QPointF(0, y), QPointF(page.width(), y));
			painter.setFont(font);
			const int end = p + 1 < pages ? first_of_page.at(p + 1) : int(table.rows.size());
			for (int r = first_of_page.at(p) ; r < end ; ++r) {
				drawRow(table.rows.at(r), y, heights.at(r));
				y += heights.at(r);
			}
			painter.drawText(QRectF(0, page.height() - foot_height, page.width(), foot_height),
							 Qt::AlignRight | Qt::AlignBottom,
							 QObject::tr("Page %1 of %2", "project report").arg(p + 1).arg(pages));
		}
		painter.end();
		return pages;
	}
}

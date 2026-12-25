// SPDX-License-Identifier: GPL-2.0-or-later
#include "ElementsCollection/elementslocation.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "SearchAndReplace/ui/searchandreplacewidget.h"
#include "TerminalStrip/realterminal.h"
#include "TerminalStrip/terminalstrip.h"
#include "autoNum/numerotationcontext.h"
#include "autoNum/renumberconductorscommand.h"
#include "autoNum/wirenumberpattern.h"
#include "autobreakconductor.h"
#include "bomexport.h"
#include "bridge/bridge.h"
#include "bridge/bridgemanager.h"
#include "cable/cablemanager.h"
#include "conductorautonumerotation.h"
#include "conductornumexport.h"
#include "conductorsegment.h"
#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "diagramview.h"
#include "duplicatelabels.h"
#include "elementsmover.h"
#include "factory/elementfactory.h"
#include "factory/ui/listquerywidget.h"
#include "panel/panelbuilder.h"
#include "panel/panellayout.h"
#include "panel/panelwiring.h"
#include "pidcodification.h"
#include "projectcheck.h"
#include "projectview.h"
#include "qetapptest.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/conductorendlabels.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "qetresult.h"
#include "qettesttimeout.h"
#include "reports/projectreports.h"
#include "scripting/qetscriptapi.h"
#include "ui/conductorcolortoolbutton.h"
#include "utils/qetsettings.h"
#include "wiringlistdb.h"
#include "wiringlistexport.h"
#include "wiringrules.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QProcess>
#include <QProcessEnvironment>
#include <QPushButton>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QUndoStack>
#include <QUuid>
#include <QtTest>

/**
	The functions of wires that came with upstream after the medium was
	added leave the pipes alone, as every other function of wires does: a
	potential is electrical, and a pipe or a signal line is never
	part of one (Conductor::relatedPotentialConductors()).
	- Renumber conductors gives no pipe a wire number, and the text of a
	  pipe on a folio not chosen keeps no wire number from being given.
	- The duplicate check never calls the pipes of one line duplicates,
	  and never follows a potential through a pipe.
	- potential_view lists no pipe.
	- The electrical lists leave out pipes and signal lines (wiring list,
	  --export-cables, wire numbers, --export-nets, the wire list of the
	  reports and of a table on a folio) and the symbols of a P&ID (the
	  nomenclature, --export-bom, the parts list of the reports and of a
	  table on a folio); a command says how many it left out. qet_wires
	  keeps every line and tells its medium in its last column (9l-bis).
	- The cabinet layout (10-j): its wire list and duct fill follow no
	  pipe and no signal line, and "Place devices" never offers a symbol
	  of a P&ID, nor lets one hide a device of the same label.
	- The numbers by a pattern (47th merge) number no pipe and no signal
	  line, and the text of one reserves no number; a symbol put on a pipe
	  never has it numbered anew, as the two sides of a cut wire may be.
	- The stub taken out of a wire dragged back on its terminal (50th
	  merge) is kept by a pipe, which leaves its nozzles straight.
	- The text at each end of a wire and the colour of its cable core are
	  for wires; the checks of circuits see no symbol of a P&ID (and no
	  pipe nor signal line: tst_circuitcheck).
	- A cable, a bridge, the terminal strips, Search and replace, the
	  colour button and the scripts take wires only; so do the checks of
	  the wires of a terminal and of the terminals left free. A spare kept
	  in its crate is no symbol left without a wire.
*/
class tst_mediumguards : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	int m_run = 0;

		//A symbol 20 x 40, terminals north and south, of @p medium ("" for
		//electrical); of the P&ID family @p family when one is given
	static Element *symbol(Diagram *diagram, QPointF at, const QString &medium = {},
						   const QString &family = {})
	{
		auto *collection = diagram->project()->embeddedElementCollection();
		QString name = medium.isEmpty() ? QStringLiteral("wire") : medium;
		if (!family.isEmpty()) name += QLatin1Char('_') + family;
		const QString file = QStringLiteral("import/%1.elmt").arg(name);
		if (!collection->exist(file)) {
			const QString attr = medium.isEmpty()
					? QString() : QStringLiteral(" medium=\"%1\"").arg(medium);
			const QString family_attr = family.isEmpty()
					? QString() : QStringLiteral(" pid_family=\"%1\"").arg(family);
			QDomDocument definition;
			definition.setContent(QString(
				R"(<definition type="element" link_type="simple" uuid="%1" width="20" height="40" hotspot_x="10" hotspot_y="20"%5>
<names><name lang="en">Test symbol</name></names>
<description><line x1="0" y1="-10" x2="0" y2="10"/>
<terminal x="0" y="-20" orientation="n" uuid="%2"%4/><terminal x="0" y="20" orientation="s" uuid="%3"%4/>
</description></definition>)").arg(QUuid::createUuid().toString(), QUuid::createUuid().toString(),
								   QUuid::createUuid().toString(), attr, family_attr));
			if (!collection->addElementDefinition(QStringLiteral("import"), name,
												  definition.documentElement()))
				return nullptr;
		}
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(
			ElementsLocation(QStringLiteral("embed://") + file, diagram->project()),
			nullptr, &state);
		if (state || !element) return nullptr;
		diagram->addItem(element);
		element->setPos(at);
		return element;
	}

		//A conductor from @p from to @p to, with the text @p text; its medium
		//is the one of @p from. The text of a pipe is its designation: there
		//its line number, written by the model "{line_number}" (step 7b)
	static Conductor *draw(Terminal *from, Terminal *to, const QString &text)
	{
		auto *c = new Conductor(from, to);
		from->diagram()->addItem(c);
		auto p = c->properties();
		if (c->medium() == TerminalData::Pipe) {
			QETProject *project = from->diagram()->project();
			PidCodification codes = project->pidCodification();
			if (codes.tag_models.value(QStringLiteral("line")).isEmpty()) {
				codes.tag_models.insert(QStringLiteral("line"), QStringLiteral("{line_number}"));
				project->setPidCodification(codes);
			}
			p.m_pipe.line_number = text;
		} else {
			p.text = text;
		}
		c->setProperties(p);
		return c;
	}

		//A conductor of its own at @p at, between two symbols of @p medium
	static Conductor *lone(Diagram *d, QPointF at, const QString &text,
						   const QString &medium = {})
	{
		Element *a = symbol(d, at, medium);
		Element *b = symbol(d, at + QPointF(0, 60), medium);
		if (!a || !b) return nullptr;
		return draw(a->terminals().last(), b->terminals().first(), text);
	}

	static void numbering(QETProject &project)
	{
		NumerotationContext rule;
		rule.addValue(QStringLiteral("string"), QStringLiteral("W"));
		rule.addValue(QStringLiteral("unit"), 1, 1, 1);
		project.addConductorAutoNum(QStringLiteral("wires"), rule);
	}

	static QString text(Conductor *c) {return c->properties().text;}

		//The labels of the wire number groups the duplicate check finds
	static QStringList signalGroups(QETProject &project)
	{
		QStringList labels;
		for (const auto &group : DuplicateLabels::find(&project))
			if (group.kind == DuplicateLabels::Kind::Signal)
				labels << group.label;
		labels.sort();
		return labels;
	}

	static int count(QETProject &project, const QString &sql)
	{
		project.dataBase()->updateDB();
		QString error;
		QSqlQuery query = project.dataBase()->newQuery(sql, &error);
		if (!error.isEmpty() || !query.next()) return -1;
		return query.value(0).toInt();
	}

		//How many rows @p sql gives, -1 on an error
	static int rows(QETProject &project, const QString &sql)
	{
		project.dataBase()->updateDB();
		QString error;
		QSqlQuery query = project.dataBase()->newQuery(sql, &error);
		if (!error.isEmpty()) return -1;
		if (!query.isActive() && !query.exec()) return -1;
		int n = 0;
		while (query.next()) ++n;
		return n;
	}

	static void label(Element *element, const QString &text)
	{
		auto info = element->elementInformations();
		info.addValue(QStringLiteral("label"), text);
		info.remove(QStringLiteral("formula"));
		element->setElementInformations(info);
	}

		//One folio of a project with both: a wire W1 between K1 and K2, a
		//pipe L100 between the pump P01 and the tee T1, a signal line S1
		//between two symbols of signal; @p wire, @p pipe and @p signal_line
		//are what it drew
	struct Mixed { Conductor *wire = nullptr, *pipe = nullptr, *signal_line = nullptr; };
	static Mixed mixed(QETProject &project)
	{
		Mixed m;
		Diagram *d = project.addNewDiagram();
		Element *k1 = symbol(d, {100, 100});
		Element *k2 = symbol(d, {100, 200});
		Element *pump = symbol(d, {300, 100}, QStringLiteral("pipe"), QStringLiteral("equipment"));
		Element *tee = symbol(d, {300, 200}, QStringLiteral("pipe"), QStringLiteral("pipe"));
		Element *s1 = symbol(d, {500, 100}, QStringLiteral("signal"));
		Element *s2 = symbol(d, {500, 200}, QStringLiteral("signal"));
		if (!k1 || !k2 || !pump || !tee || !s1 || !s2) return m;
		label(k1, QStringLiteral("K1"));
		label(k2, QStringLiteral("K2"));
		label(pump, QStringLiteral("P01"));
		label(tee, QStringLiteral("T1"));
		m.wire = draw(k1->terminals().last(), k2->terminals().first(), QStringLiteral("W1"));
		m.pipe = draw(pump->terminals().last(), tee->terminals().first(), QStringLiteral("L100"));
		m.signal_line = draw(s1->terminals().last(), s2->terminals().first(), QStringLiteral("S1"));
		return m;
	}

		//The binary on @p args, in a sandbox of its own: its exit code and
		//what it wrote on its standard output
	QPair<int, QString> run(const QStringList &args)
	{
		const QString home = m_dir.filePath(QStringLiteral("home%1").arg(m_run++));
		QDir().mkpath(home);
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
		env.insert(QStringLiteral("HOME"), home);
		env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/config"));
		env.insert(QStringLiteral("XDG_DATA_HOME"), home + QStringLiteral("/data"));
		QProcess proc;
		proc.setProcessEnvironment(env);
		proc.start(QStringLiteral(QET_TEST_BINARY_PATH), args);
		if (!proc.waitForFinished(QetTest::timeout(120000))) return {-1, QString()};
		return {proc.exitCode(), QString::fromUtf8(proc.readAllStandardOutput())};
	}

private slots:
	void renumberGivesNoPipeAWireNumber()
	{
		QETProject project;
		numbering(project);
		Diagram *chosen = project.addNewDiagram();
		Diagram *other = project.addNewDiagram();
		Conductor *pipe = lone(chosen, {100, 100}, QStringLiteral("L100"), QStringLiteral("pipe"));
		Conductor *wire = lone(chosen, {300, 100}, QStringLiteral("x"));
			//On the folio not chosen, a pipe whose text looks like a wire
			//number: it reserves nothing
		Conductor *far_pipe = lone(other, {100, 100}, QStringLiteral("W1"), QStringLiteral("pipe"));
		QVERIFY(pipe && wire && far_pipe);
		QCOMPARE(pipe->medium(), TerminalData::Pipe);
		QCOMPARE(wire->medium(), TerminalData::Electrical);

		auto plan = RenumberConductorsCommand::plan(&project, QStringLiteral("wires"), {chosen});
		QCOMPARE(plan.potentials, 1);
		for (const auto &change : std::as_const(plan.changes))
			QCOMPARE(change.wire.data(), wire);
		project.undoStack()->push(new RenumberConductorsCommand(
				&project, QStringLiteral("wires"), std::move(plan), QStringLiteral("renumber")));
		QCOMPARE(text(wire), QStringLiteral("W1"));
		QCOMPARE(text(pipe), QStringLiteral("L100"));
		QCOMPARE(text(far_pipe), QStringLiteral("W1"));
	}

	void theDuplicateCheckLeavesPipesAlone()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
			//Two pipes of one line: the same number, no duplicate
		QVERIFY(lone(d, {100, 100}, QStringLiteral("L100"), QStringLiteral("pipe")));
		QVERIFY(lone(d, {300, 100}, QStringLiteral("L100"), QStringLiteral("pipe")));
			//Two wires apart with one number: still a duplicate
		QVERIFY(lone(d, {500, 100}, QStringLiteral("W7")));
		QVERIFY(lone(d, {700, 100}, QStringLiteral("W7")));
		QCOMPARE(signalGroups(project), QStringList{QStringLiteral("W7")});
	}

		//Two wires numbered alike, joined only through a pipe drawn to one of
		//them by hand: two potentials, so a duplicate
	void theDuplicateCheckNeverGoesThroughAPipe()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
		Element *e1 = symbol(d, {100, 100});
		Element *e2 = symbol(d, {100, 200});
		Element *e3 = symbol(d, {300, 100});
		Element *p = symbol(d, {300, 300}, QStringLiteral("pipe"));
		QVERIFY(e1 && e2 && e3 && p);
		Conductor *w1 = draw(e1->terminals().last(), e2->terminals().first(), QStringLiteral("W8"));
		Conductor *pipe = draw(p->terminals().first(), e1->terminals().last(), QString());
		Conductor *w2 = draw(e3->terminals().last(), p->terminals().first(), QStringLiteral("W8"));
		QCOMPARE(w1->medium(), TerminalData::Electrical);
		QCOMPARE(pipe->medium(), TerminalData::Pipe);
		QCOMPARE(w2->medium(), TerminalData::Electrical);
		QCOMPARE(signalGroups(project), QStringList{QStringLiteral("W8")});
	}

	void potentialViewListsNoPipe()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
		Conductor *pipe = lone(d, {100, 100}, QStringLiteral("L100"), QStringLiteral("pipe"));
		Conductor *wire = lone(d, {300, 100}, QStringLiteral("W1"));
		QVERIFY(pipe && wire);
		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM potential_view")), 1);
		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM potential_member WHERE wire_uuid = '%1'")
					   .arg(pipe->uuid().toString())), 0);
		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM potential_member WHERE wire_uuid = '%1'")
					   .arg(wire->uuid().toString())), 1);
	}

		//qet_wires keeps every line, and its last column says which are no
		//wires: empty for a wire, as the file writes none
	void qetWiresTellsTheMedium()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		QCOMPARE(m.signal_line->medium(), TerminalData::Signal);
		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM qet_wires")), 3);
		const QString medium = QStringLiteral(
			"SELECT COUNT(*) FROM qet_wires WHERE wire_uuid = '%1' AND COALESCE(medium, '') = '%2'");
		QCOMPARE(count(project, medium.arg(m.wire->uuid().toString(), QString())), 1);
		QCOMPARE(count(project, medium.arg(m.pipe->uuid().toString(), QStringLiteral("pipe"))), 1);
		QCOMPARE(count(project, medium.arg(m.signal_line->uuid().toString(), QStringLiteral("signal"))), 1);
	}

		//The wiring list (window and --export-wiring), the CSV of
		//--export-cables, the wire numbers, the wire list of the reports and
		//of a table on a folio: the wire alone
	void wireListsLeaveOtherMediaOut()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);

		int other_media = -1;
		QString error;
		const QVector<WiringListRow> list = wiringListRows(&project, nullptr, &error, &other_media);
		QVERIFY2(error.isEmpty(), qPrintable(error));
		QCOMPARE(list.size(), 1);
		QCOMPARE(list.first().wire_number, QStringLiteral("W1"));
		QCOMPARE(other_media, 2);

		int csv_other_media = -1;
		const QString csv = WiringListExport(&project).toCsvString(nullptr, &csv_other_media);
		QCOMPARE(csv.trimmed().split(QLatin1Char('\n')).size(), 2);	//its header, the wire
		QCOMPARE(csv_other_media, 2);
			//The rows of a workbook (.xlsx), the same list
		int rows_other_media = -1;
		QCOMPARE(WiringListExport(&project).toRows(nullptr, &rows_other_media).size(), 2);
		QCOMPARE(rows_other_media, 2);

		ConductorNumExport numbers(&project);
		const QString nums = numbers.wiresNum();
		QVERIFY2(nums.contains(QStringLiteral("W1")), qPrintable(nums));
		QVERIFY2(!nums.contains(QStringLiteral("L100")) && !nums.contains(QStringLiteral("S1")), qPrintable(nums));
		QCOMPARE(numbers.otherMediaCount(), 2);
		QCOMPARE(numbers.wiresRows(), QList<QStringList>{{QStringLiteral("W1")}});

		const auto table = ProjectReports::read(&project, ProjectReports::report(QStringLiteral("wires")));
		QVERIFY2(table.error.isEmpty(), qPrintable(table.error));
		QCOMPARE(table.rows.size(), 1);
		QCOMPARE(table.rows.first().first(), QStringLiteral("W1"));

		QCOMPARE(rows(project, ListQueryWidget::queryStr(ListQueryWidget::Wiring)), 1);
	}

		//The nomenclature (window, --export-bom, a nomenclature table), the
		//parts list of the reports and of a table on a folio: K1 and K2,
		//neither the pump nor the tee
	void electricalNomenclatureLeavesPidSymbolsOut()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);

		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM element_nomenclature_view "
											   "WHERE label IN ('P01', 'T1')")), 0);
		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM element_nomenclature_view "
											   "WHERE label IN ('K1', 'K2')")), 2);
		QCOMPARE(rows(project, BomExport::defaultQuery()), 4);	//K1, K2 and the two of signal

		const auto table = ProjectReports::read(&project, ProjectReports::report(QStringLiteral("parts")));
		QVERIFY2(table.error.isEmpty(), qPrintable(table.error));
		QCOMPARE(table.rows.size(), 2);
		for (const QStringList &row : table.rows)
			QVERIFY2(row.first().endsWith(QStringLiteral("K1")) || row.first().endsWith(QStringLiteral("K2")),
					 qPrintable(row.first()));

		QCOMPARE(rows(project, ListQueryWidget::queryStr(ListQueryWidget::Device)), 2);
			//The views other tools read keep them all
		QCOMPARE(count(project, QStringLiteral("SELECT COUNT(*) FROM qet_device_list "
											   "WHERE label IN ('P01', 'T1')")), 2);
	}

		//The commands write the lists without them and say how many they
		//left out; a net is never a pipe
	void commandsSayWhatTheyLeftOut()
	{
		QVERIFY(m_dir.isValid());
		QVERIFY(QFile::exists(QStringLiteral(QET_TEST_BINARY_PATH)));
		QETProject::setBackupEnabled(false);
		const QString path = m_dir.filePath(QStringLiteral("mixed.qet"));
		{
			QETProject project;
			const Mixed m = mixed(project);
			QVERIFY(m.wire && m.pipe && m.signal_line);
			project.setFilePath(path);
			QVERIFY(project.write().isOk());
		}
		const QString lines = QStringLiteral("2 line(s) of another medium (pipes, signal lines) left out.");

		auto result = run({QStringLiteral("--export-wiring"), path, m_dir.filePath(QStringLiteral("wiring.csv"))});
		QCOMPARE(result.first, 0);
		QVERIFY2(result.second.contains(QStringLiteral("Exported 1 conductor(s)")), qPrintable(result.second));
		QVERIFY2(result.second.contains(lines), qPrintable(result.second));

		result = run({QStringLiteral("--export-cables"), path, m_dir.filePath(QStringLiteral("cables.csv"))});
		QCOMPARE(result.first, 0);
		QVERIFY2(result.second.contains(lines), qPrintable(result.second));

		result = run({QStringLiteral("--export-wires"), path, m_dir.filePath(QStringLiteral("wires.csv"))});
		QCOMPARE(result.first, 0);
		QVERIFY2(result.second.contains(lines), qPrintable(result.second));

		const QString nets = m_dir.filePath(QStringLiteral("nets.json"));
		result = run({QStringLiteral("--export-nets"), path, nets});
		QCOMPARE(result.first, 0);
		QVERIFY2(result.second.contains(lines), qPrintable(result.second));
		QFile file(nets);
		QVERIFY(file.open(QIODevice::ReadOnly));
		const QJsonArray list = QJsonDocument::fromJson(file.readAll()).object()
				.value(QStringLiteral("list")).toArray();
		QCOMPARE(list.size(), 1);
		QCOMPARE(list.first().toObject().value(QStringLiteral("wire_no")).toString(), QStringLiteral("W1"));

		result = run({QStringLiteral("--export-bom"), path, m_dir.filePath(QStringLiteral("bom.csv"))});
		QCOMPARE(result.first, 0);
		QVERIFY2(result.second.contains(QStringLiteral("Exported 4 component(s)")), qPrintable(result.second));
		QVERIFY2(result.second.contains(QStringLiteral("2 P&ID symbol(s) left out.")), qPrintable(result.second));

			//An electrical project: no word of it
		const QString electrical = m_dir.filePath(QStringLiteral("electrical.qet"));
		{
			QETProject project;
			Diagram *d = project.addNewDiagram();
			QVERIFY(lone(d, {100, 100}, QStringLiteral("W1")));
			project.setFilePath(electrical);
			QVERIFY(project.write().isOk());
		}
		result = run({QStringLiteral("--export-wiring"), electrical, m_dir.filePath(QStringLiteral("wiring2.csv"))});
		QCOMPARE(result.first, 0);
		QVERIFY2(!result.second.contains(QStringLiteral("left out")), qPrintable(result.second));
		result = run({QStringLiteral("--export-bom"), electrical, m_dir.filePath(QStringLiteral("bom2.csv"))});
		QCOMPARE(result.first, 0);
		QVERIFY2(!result.second.contains(QStringLiteral("left out")), qPrintable(result.second));
	}

		//A mounting surface of 600 x 800 mm on a folio of its own, with a
		//device for each of the symbols of mixed() and two of signal: the
		//wire K1 - K2 is the only wire of the cabinet
	void cabinetWiringLeavesOtherMediaOut()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		label(m.signal_line->terminal1->parentElement(), QStringLiteral("S1"));
		label(m.signal_line->terminal2->parentElement(), QStringLiteral("S2"));

		Diagram *layout_folio = project.addNewDiagram();
		PanelData data = PanelData::defaults(PanelData::Surface);
		data.designation = QStringLiteral("-MP1");
		data.mm_per_unit = 1;
		QetShapeItem *plate = PanelBuilder::addSurface(layout_folio, 600, 800, data);
		QVERIFY(plate);
		double x = 50;
		for (const QString &device : {QStringLiteral("K1"), QStringLiteral("K2"), QStringLiteral("P01"),
									  QStringLiteral("T1"), QStringLiteral("S1"), QStringLiteral("S2")}) {
			QDomDocument doc;
			const QDomElement def = PanelBuilder::deviceDefinition(doc, device, device, 50, 50, 0, 1, device);
			QVERIFY(PanelBuilder::addDevice(layout_folio, def, device, PanelLayout(plate).toScene(QPointF(x, 100))));
			x += 80;
		}
		QCOMPARE(PanelLayout(plate).devices().size(), 6);

		const PanelWiring wiring = PanelWiring::route(PanelLayout(plate));
		QCOMPARE(wiring.runs.size(), 1);
		const PanelWireRun run = wiring.runs.first();
		QCOMPARE(QSet<QString>({run.from, run.to}), QSet<QString>({QStringLiteral("K1"), QStringLiteral("K2")}));
		QCOMPARE(run.wire, QStringLiteral("W1"));
		QVERIFY2(!wiring.wireListCsv().contains(QStringLiteral("L100")), qPrintable(wiring.wireListCsv()));
	}

		//"Place devices" offers K1, K2 and the electrical P01, never the
		//pump P01 nor the tee T1 of the P&ID
	void cabinetCandidatesLeavePidSymbolsOut()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		Diagram *schematic = project.addNewDiagram();
		Element *motor = symbol(schematic, {100, 100});
		QVERIFY(motor);
		label(motor, QStringLiteral("P01"));
			//the pump first, so that without the guard it would take the label
		QVERIFY(!m.pipe->terminal1->parentElement()->pidFamily().isEmpty());

		QStringList labels;
		Element *offered_p01 = nullptr;
		for (const PanelBuilder::Candidate &c : PanelBuilder::candidates(schematic)) {
			labels << c.label;
			if (c.label == QStringLiteral("P01")) offered_p01 = c.element;
		}
		QCOMPARE(labels, QStringList({QStringLiteral("K1"), QStringLiteral("K2"), QStringLiteral("P01")}));
		QCOMPARE(offered_p01, motor);
	}

		//Numbers by a pattern: the wire alone is numbered, the pipe and the
		//signal line without a text get none
	void numbersByPatternLeaveOtherMediaOut()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
		Conductor *pipe = lone(d, {100, 100}, QString(), QStringLiteral("pipe"));
		Conductor *line = lone(d, {200, 100}, QString(), QStringLiteral("signal"));
		Conductor *wire = lone(d, {300, 100}, QString());
		QVERIFY(pipe && line && wire);

		WireNumberPattern::Settings settings;
		settings.active = true;
		settings.pattern = QStringLiteral("{n}");
		const auto plan = WireNumberPattern::plan(&project, settings);
		QCOMPARE(plan.potentials, 1);
		QCOMPARE(plan.changes.size(), 1);
		QCOMPARE(plan.changes.first().wires, QList<Conductor *>{wire});
		QCOMPARE(plan.changes.first().new_text, QStringLiteral("1"));
	}

		//A pipe or a signal line written as a number would be reserves none,
		//on the folio of the wire or on another
	void theTextOfAPipeReservesNoNumber()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
		Diagram *other = project.addNewDiagram();
		QVERIFY(lone(d, {100, 100}, QStringLiteral("1"), QStringLiteral("pipe")));
		QVERIFY(lone(other, {100, 100}, QStringLiteral("2"), QStringLiteral("pipe")));
		QVERIFY(lone(other, {200, 100}, QStringLiteral("1"), QStringLiteral("signal")));
		Conductor *wire = lone(d, {300, 100}, QString());
		QVERIFY(wire);

		WireNumberPattern::Settings settings;
		settings.active = true;
		settings.pattern = QStringLiteral("{n}");
		const auto plan = WireNumberPattern::plan(&project, settings, {wire});
		QCOMPARE(plan.changes.size(), 1);
		QCOMPARE(plan.changes.first().new_text, QStringLiteral("1"));
	}

		//A symbol put on a line, both sides to be numbered anew: the two
		//wires are, the two halves of the pipe stay the line L100
	void aCutPipeIsNeverNumberedAnew()
	{
		QETProject project;
		numbering(project);
		Diagram *d = project.addNewDiagram();
		d->setConductorsAutonumName(QStringLiteral("wires"));
		QVERIFY(ConductorAutoNumerotation::isActive(d));
		project.setAutoBreakConductor(true);
		const auto before = QetSettings::splitWireNumbers();
		QetSettings::setSplitWireNumbers(QetSettings::SplitWireNumbers::BothNew);
		const auto restore = qScopeGuard([before]() { QetSettings::setSplitWireNumbers(before); });

		qreal x = 100;
		for (const QString &medium : {QString(), QStringLiteral("pipe")})
		{
			Element *top = symbol(d, {x, 100}, medium);
			Element *bottom = symbol(d, {x, 400}, medium);
			QVERIFY(top && bottom);
			QVERIFY(draw(top->terminals().last(), bottom->terminals().first(), QStringLiteral("L100")));
			Element *valve = symbol(d, {x, 250}, medium);
			QVERIFY(valve);

			auto *step = new QUndoCommand(QStringLiteral("cut"));
			QList<Conductor *> handled;
			QSet<Terminal *> used;
			QList<BrokenConductor> broken;
			autoBreakConductors(d, valve, step, handled, used, &broken);
			QCOMPARE(broken.size(), medium.isEmpty() ? 1 : 0);
			numberBrokenConductors(d, valve->name(), broken, handled, step);
			d->undoStack().push(step);

			QStringList texts;
			for (Terminal *t : valve->terminals()) {
				QCOMPARE(t->conductors().size(), 1);
				Conductor *side = t->conductors().first();
				texts << (medium.isEmpty() ? text(side) : side->properties().m_pipe.line_number);
					//Asked directly, it leaves a pipe alone too
				if (!medium.isEmpty()) {
					const QString written = text(side);
					QUndoCommand parent;
					ConductorAutoNumerotation(side, d, &parent).numerateAnew({}, {});
					QCOMPARE(text(side), written);
					QCOMPARE(parent.childCount(), 0);
				}
			}
			if (medium.isEmpty()) {
				QVERIFY2(!texts.contains(QStringLiteral("L100")), qPrintable(texts.join(QLatin1Char(' '))));
			} else {
				QCOMPARE(texts, QStringList({QStringLiteral("L100"), QStringLiteral("L100")}));
			}
			x += 200;
		}
	}

		//The text at each end, asked for in the properties: on the wire alone
	void endTextsAreForWires()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		for (Conductor *c : {m.wire, m.pipe, m.signal_line})
		{
			ConductorProperties p = c->properties();
			p.m_end_labels = true;
			c->setProperties(p);
			c->calculateTextItemPosition();
			int found = 0;
			for (QGraphicsItem *child : c->childItems())
				if (dynamic_cast<ConductorEndLabels *>(child)) ++found;
			QCOMPARE(found, c == m.wire ? 1 : 0);
		}
	}

		//The colour of a cable core, shown when the user asks for it: on the
		//wire alone, a pipe and a signal line keep those of the project
	void coreColorsAreForWires()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		const bool before = Conductor::drawsCoreColors();
		const auto restore = qScopeGuard([before]() { Conductor::setDrawsCoreColors(before); });
		for (Conductor *c : {m.wire, m.pipe, m.signal_line})
		{
			ConductorProperties p = c->properties();
			p.m_cable = QStringLiteral("C1:RD");
			p.m_cable_uuid = QUuid::createUuid();
			c->setProperties(p);
			Conductor::setDrawsCoreColors(false);
			const QColor own = c->drawnColor();
			QVERIFY(own != QColor(Qt::red));
			Conductor::setDrawsCoreColors(true);
			QCOMPARE(c->drawnColor(), c == m.wire ? QColor(Qt::red) : own);
		}
	}

		//The check of residual current devices knows a socket-outlet by its
		//name: an outlet of a P&ID is none
	void circuitChecksLeavePidSymbolsOut()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
		Element *outlet = symbol(d, {100, 100}, QStringLiteral("pipe"), QStringLiteral("outlet"));
		QVERIFY(outlet);
		QVERIFY(!outlet->pidFamily().isEmpty());
		const auto result = ProjectCheck::run(&project, ProjectCheck::Kind::ResidualCurrent);
		QVERIFY(result.findings.isEmpty());
		QVERIFY2(result.note.isEmpty(), qPrintable(result.note));
	}

		//The middle segment pulled down behind the terminals, which face up
		//(forum topic 3274): a wire and a signal line leave them on the line
		//they were dragged to; a pipe stops above its nozzle, its exit straight
	void aPipeDraggedBackKeepsItsExit()
	{
		for (const QString &medium : {QString(), QStringLiteral("signal"), QStringLiteral("pipe")})
		{
			QETProject project;
			Diagram *d = project.addNewDiagram();
			Element *a = symbol(d, {100, 100}, medium);
			Element *b = symbol(d, {300, 200}, medium);
			QVERIFY(a && b);
			Terminal *from = a->terminals().first();
			QCOMPARE(from->orientation(), Qet::North);
			Conductor *c = draw(from, b->terminals().first(), QString());
			auto middle = [c]() {
				const QList<ConductorSegment *> segments = c->segmentsList();
				for (int i = 0 ; i < segments.size() ; ++i)
					if (segments.at(i)->isHorizontal() && !segments.at(i)->isStatic()) return i;
				return -1;
			};
			for (int step = 0 ; step < 12 && middle() >= 0 ; ++step)
				QVERIFY(c->moveSegment(middle(), 0, 10));

			bool back = false;
			qreal top = from->dockConductor().y();
			const QList<ConductorSegment *> segments = c->segmentsList();
			for (int i = 0 ; i < segments.size() ; ++i)
			{
				top = qMin(top, c->mapToScene(segments.at(i)->secondPoint()).y());
				if (i == 0) continue;
				const QPointF was = segments.at(i - 1)->secondPoint() - segments.at(i - 1)->firstPoint();
				const QPointF now = segments.at(i)->secondPoint() - segments.at(i)->firstPoint();
				back = back || QPointF::dotProduct(was, now) < 0;
			}
			QVERIFY2(!back, qPrintable(medium));
			const bool pipe = medium == QLatin1String("pipe");
			QVERIFY2((top <= from->dockConductor().y() - 20) == pipe, qPrintable(medium));
		}
	}

		//In a project which keeps the routes (#2279), the bends of a pipe and
		//of a signal line stay where they are, as those of a wire. A pipe
		//leaves its nozzle on its room all the same: routed anew while the
		//nozzle is too near the first bend, it finds its route again after
	void aKeptRouteLeavesAPipeItsExit()
	{
		for (const QString &medium : {QString(), QStringLiteral("signal"), QStringLiteral("pipe")})
		{
			QETProject project;
			project.setKeepsWireRoutes(true);
			Diagram *d = project.addNewDiagram();
			Element *a = symbol(d, {100, 300}, medium);
			Element *b = symbol(d, {400, 300}, medium);
			QVERIFY(a && b);
			Terminal *from = a->terminals().first();
			Terminal *to = b->terminals().first();
			QCOMPARE(from->orientation(), Qet::North);
			Conductor *c = draw(from, to, QString());
			const QPointF p1 = from->dockConductor(), p2 = to->dockConductor();
			const QList<QPointF> shape {p1, {p1.x(), 100}, {250, 100}, {250, 180}, {p2.x(), 180}, p2};
			QVERIFY(c->setPathPoints(shape));

			const auto drawn = [c]() {
				QList<QPointF> points;
				for (const QPointF &point : c->pathPoints()) points << c->mapToScene(point);
				return points;
			};
			const auto drag = [d](Element *element, const QPointF &by) {
				d->clearSelection();
				element->setSelected(true);
				ElementsMover mover;
				mover.beginMovement(d);
				mover.continueMovement(by);
				mover.endMovement();
			};
			const auto exitOf = [&drawn]() {
				const QList<QPointF> points = drawn();
				qreal length = 0;
				for (int i = 1 ; i < points.size() && qAbs(points.at(i).x() - points.at(0).x()) < 0.01 ; ++i)
					length = points.at(0).y() - points.at(i).y();
				return length;
			};
			const QList<QPointF> before = drawn();
			QVERIFY(before.contains(QPointF(250, 100)) && before.contains(QPointF(250, 180)));

			drag(b, {30, 0});
			QVERIFY2(drawn().contains(QPointF(250, 100)) && drawn().contains(QPointF(250, 180)),
					 qPrintable(medium));
			drag(b, {-30, 0});
			QCOMPARE(drawn(), before);

				//The first nozzle 10 under its first bend
			const QPointF near_bend(0, 110 - p1.y());
			drag(a, near_bend);
			const bool pipe = medium == QLatin1String("pipe");
			QVERIFY2((exitOf() >= 20) == pipe, qPrintable(medium + QString::number(exitOf())));
			drag(a, -near_bend);
			QCOMPARE(drawn(), before);
		}
	}

		//A cable drawn across the three lines takes the wire for its core,
		//neither the pipe nor the signal line
	void aCableCrossesWiresOnly()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		const auto crossings = CableManager::crossedConductors(m.wire->diagram(), QLineF(50, 150, 600, 150));
		QCOMPARE(crossings.size(), 1);
		QCOMPARE(crossings.first().conductor, m.wire);
	}

		//A script gives a field of wires to a line of a folio not built
		//(lazy folios): a wire takes it, folio left unbuilt; a pipe and a
		//signal line take none, as when their folio is built
	void aScriptGivesOtherMediaNoFieldOfAWire()
	{
		QVERIFY(m_dir.isValid());
		QETProject::setBackupEnabled(false);
		const QString path = m_dir.filePath(QStringLiteral("scripted.qetz"));
		QString wire, pipe, signal_line;
		int folio = -1;
		{
			QETProject project;
			project.addNewDiagram();
			project.addNewDiagram();
			const Mixed m = mixed(project);
			QVERIFY(m.wire && m.pipe && m.signal_line);
			folio = project.folioIndex(m.wire->diagram());
			wire = m.wire->uuid().toString();
			pipe = m.pipe->uuid().toString();
			signal_line = m.signal_line->uuid().toString();
			QString error;
			QVERIFY2(project.writeContainerFile(path, &error), qPrintable(error));
		}
		const QString color = QStringLiteral("conductor_color");
		for (const QString &line : {wire, pipe, signal_line})
		{
			QETProject project(path);
			QCOMPARE(project.state(), QETProject::Ok);
			QVERIFY(!project.folios().at(folio)->isLoaded());
			QetScriptApi api(&project);
			api.setConductorPropertyByUuid(folio, line, color, QStringLiteral("BN"));
			QCOMPARE(project.folios().at(folio)->isLoaded(), line != wire);
			QCOMPARE(api.conductorPropertyByUuid(folio, line, color),
					 line == wire ? QStringLiteral("BN") : QString());
		}
	}

		//Search and replace, by a script: the wire alone
	void searchAndReplaceLeavesOtherMediaAlone()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		QetScriptApi api(&project);
		QCOMPARE(api.searchAndReplace(QStringLiteral("conductor"), QStringLiteral("num"),
									  QStringLiteral("1"), QStringLiteral("9"), false, true), 1);
		QCOMPARE(text(m.wire), QStringLiteral("W9"));
		QCOMPARE(text(m.pipe), QStringLiteral("L100"));
		QCOMPARE(text(m.signal_line), QStringLiteral("S1"));
	}

		//The panel lists the wire under "Conductors", so that it replaces
		//nothing in the two others
	void thePanelOfSearchListsWiresOnly()
	{
		QVERIFY(m_dir.isValid());
		QETProject::setBackupEnabled(false);
		const QString path = m_dir.filePath(QStringLiteral("searched.qet"));
		{
			QETProject project;
			const Mixed m = mixed(project);
			QVERIFY(m.wire && m.pipe && m.signal_line);
			project.setFilePath(path);
			QVERIFY(project.write().isOk());
		}
		QETDiagramEditor *editor = QetAppTest::editor();
		QVERIFY(editor);
		QVERIFY(editor->openAndAddProject(path, false));
		SearchAndReplaceWidget panel;
		panel.setEditor(editor);
		auto *reload = panel.findChild<QPushButton *>(QStringLiteral("m_reload_pb"));
		auto *tree = panel.findChild<QTreeWidget *>(QStringLiteral("m_tree_widget"));
		QVERIFY(reload && tree);
		reload->click();
		const auto found = tree->findItems(QStringLiteral("Conductors"), Qt::MatchExactly | Qt::MatchRecursive);
		QCOMPARE(found.size(), 1);
		QStringList listed;
		for (int i = 0 ; i < found.first()->childCount() ; ++i)
			listed << found.first()->child(i)->text(0);
		QCOMPARE(listed, QStringList{QStringLiteral("W1")});
	}

		//The colour button, with everything selected: the wire alone is
		//recoloured
	void theColorButtonIsForWires()
	{
		QETDiagramEditor *editor = QetAppTest::editor();
		QVERIFY(editor && editor->currentProjectView() && editor->currentProjectView()->currentDiagram());
		Diagram *d = editor->currentProjectView()->currentDiagram()->diagram();
		QCOMPARE(d->conductors().size(), 3);
		d->selectAll();
		ConductorColorToolButton button(editor);
		QVERIFY(!button.menu()->actions().isEmpty());
		const QHash<Conductor *, QColor> before = [d]() {
			QHash<Conductor *, QColor> colors;
			for (Conductor *c : d->conductors()) colors.insert(c, c->properties().color);
			return colors;
		}();
		QAction *red = nullptr;
		for (QAction *action : button.menu()->actions())
			if (action->text().contains(QStringLiteral("RD")) && !red) red = action;
		QVERIFY(red);
		red->trigger();
		for (Conductor *c : d->conductors())
			QCOMPARE(c->properties().color != before.value(c), c->medium() == TerminalData::Electrical);
	}

		//A bridge between two terminal blocks: it joins the numbers of
		//wires, never the text of a signal line, and reads no value there
	void aBridgeReadsWiresOnly()
	{
		QETProject project(QFINDTESTDATA("fixtures/bridge_tracks.qet"));
		QCOMPARE(project.state(), QETProject::Ok);
		project.setBridgesJoinPotential(true);
		QVERIFY(!project.terminalStrip().isEmpty());
		QList<Element *> blocks;
		for (const auto &real : project.terminalStrip().first()->realTerminals())
			if (real && real->element() && real->element()->conductors().isEmpty()) blocks << real->element();
		QVERIFY(blocks.size() >= 2);
		Element *first = blocks.at(0);
		Element *second = blocks.at(1);
		Diagram *d = first->diagram();
		Element *device = symbol(d, {900, 900});
		Element *sensor = symbol(d, {1000, 900}, QStringLiteral("signal"));
		QVERIFY(device && sensor);
		Conductor *line = draw(sensor->terminals().first(), second->terminals().last(), QStringLiteral("S1"));
		QCOMPARE(line->medium(), TerminalData::Signal);

		Bridge *bridge = project.newBridge();
		BridgePartData part;
		part.uuid = QUuid::createUuid();
		part.diagram = d->uuid();
		part.p1 = first->terminals().first()->dockConductor();
		part.p2 = second->terminals().first()->dockConductor();
		bridge->addPart(part);
		QList<BridgeTerminal> landings;
		for (Element *block : {second, first}) {
			BridgeTerminal landing;
			landing.element = block->uuid();
			landing.terminal = block->terminals().first()->stableUuid().toString();
			landings << landing;
		}
		bridge->setTerminals(landings);
		QCOMPARE(BridgeManager::wireOfBridgeAt(&project, first), nullptr);

		Conductor *wire = draw(device->terminals().first(), first->terminals().last(), QStringLiteral("101"));
		QCOMPARE(BridgeManager::wireOfBridgeAt(&project, first), wire);

			//Asked, the question is cancelled
		bool asked = false;
		QTimer closer;
		connect(&closer, &QTimer::timeout, this, [&asked]() {
			if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
				asked = true;
				dialog->reject();
			}
		});
		closer.start(20);
		BridgeManager::JoinedNumber answer;
		QVERIFY(BridgeManager::chooseJoinedNumber(&project, {first, second}, &answer));
		QVERIFY(!asked);
		QVERIFY(answer.isEmpty());
	}

		//A terminal of a strip: its number, its wires and those of its pins
		//are wires, a signal line drawn to it by hand is none
	void aStripTerminalNamesWiresOnly()
	{
		QETProject project(QFINDTESTDATA("fixtures/bridge_tracks.qet"));
		QCOMPARE(project.state(), QETProject::Ok);
		QVERIFY(!project.terminalStrip().isEmpty());
		QSharedPointer<RealTerminal> free;
		for (const auto &real : project.terminalStrip().first()->realTerminals())
			if (!free && real && real->element() && real->element()->conductors().isEmpty()) free = real;
		QVERIFY(free);
		Diagram *d = free->element()->diagram();
		Terminal *pin = free->element()->terminals().first();

		Element *sensor = symbol(d, {900, 900}, QStringLiteral("signal"));
		QVERIFY(sensor);
		Conductor *line = draw(sensor->terminals().first(), pin, QStringLiteral("S1"));
		QCOMPARE(line->medium(), TerminalData::Signal);
		QVERIFY(!free->hasWire());
		QVERIFY(free->wires().isEmpty());
		QVERIFY(free->clampedWires().isEmpty());
		QVERIFY(RealTerminal::wiresOfPin(pin).isEmpty());
		QCOMPARE(free->conductor(), QString());

		Element *device = symbol(d, {1000, 900});
		QVERIFY(device);
		QVERIFY(draw(device->terminals().first(), pin, QStringLiteral("W1")));
		QVERIFY(free->hasWire());
		QCOMPARE(free->wires().size(), 1);
		QCOMPARE(free->clampedWires().size(), 1);
		QCOMPARE(RealTerminal::wiresOfPin(pin).size(), 1);
		QCOMPARE(free->conductor(), QStringLiteral("W1"));
	}

		//The limit of wires on a terminal counts its wires, not a signal
		//line on the same terminal
	void theLimitOfWiresCountsWiresOnly()
	{
		QETProject project;
		Diagram *d = project.addNewDiagram();
		Element *device = symbol(d, {100, 100});
		Element *other = symbol(d, {100, 200});
		Element *third = symbol(d, {200, 200});
		Element *sensor = symbol(d, {300, 200}, QStringLiteral("signal"));
		QVERIFY(device && other && third && sensor);
		Terminal *pin = device->terminals().last();
		QVERIFY(draw(other->terminals().first(), pin, QStringLiteral("W1")));
		QVERIFY(draw(sensor->terminals().first(), pin, QStringLiteral("S1")));

		const bool before = WiringRules::masterEnabled();
		const auto restore = qScopeGuard([before]() { WiringRules::setMasterEnabled(before); });
		WiringRules::setMasterEnabled(true);
		WiringRules::Settings one;
		one.own = true;
		one.max_wires = 1;
		project.setWiringRules(one);
		project.dataBase()->updateDB();
		auto result = ProjectCheck::run(&project, ProjectCheck::Kind::WiresPerTerminal);
		QVERIFY2(result.note.isEmpty(), qPrintable(result.note));
		QCOMPARE(result.findings.size(), 0);

		QVERIFY(draw(third->terminals().first(), pin, QStringLiteral("W1")));
		project.dataBase()->updateDB();
		result = ProjectCheck::run(&project, ProjectCheck::Kind::WiresPerTerminal);
		QCOMPARE(result.findings.size(), 1);
	}

		//The terminals left free are those of wires: a tank has nozzles
		//free on purpose
	void aFreeNozzleIsNoFreeTerminal()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		const auto result = ProjectCheck::run(&project, ProjectCheck::Kind::UnconnectedTerminals);
		QSet<QGraphicsObject *> listed;
		for (const auto &finding : result.findings)
			for (const auto &place : finding.places) listed << place.item.data();
		QCOMPARE(listed, QSet<QGraphicsObject *>({m.wire->terminal1->parentElement(),
												  m.wire->terminal2->parentElement()}));
	}

		//A pump joined to nothing is listed as a symbol without a wire, but
		//not a spare kept in its crate, which nothing is joined to
	void aSpareInItsCrateIsNotForgotten()
	{
		QETProject project;
		const Mixed m = mixed(project);
		QVERIFY(m.wire && m.pipe && m.signal_line);
		Element *forgotten = symbol(m.wire->diagram(), {700, 100}, QStringLiteral("pipe"), QStringLiteral("equipment"));
		Element *spare = symbol(m.wire->diagram(), {800, 100}, QStringLiteral("pipe"), QStringLiteral("equipment"));
		QVERIFY(forgotten && spare);
		auto info = spare->elementInformations();
		info.addValue(PidCodification::standbyKey(), PidCodification::standbySpare());
		spare->setElementInformations(info);
		info = forgotten->elementInformations();
		info.addValue(PidCodification::standbyKey(), PidCodification::standbyInstalled());
		forgotten->setElementInformations(info);
		project.dataBase()->updateDB();
		const auto result = ProjectCheck::run(&project, ProjectCheck::Kind::UnwiredSymbols);
		QCOMPARE(result.findings.size(), 1);
		QCOMPARE(result.findings.first().places.first().element, forgotten->uuid());
	}
};

QET_APP_TEST_MAIN(tst_mediumguards)
#include "tst_mediumguards.moc"

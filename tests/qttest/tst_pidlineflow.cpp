// SPDX-License-Identifier: GPL-2.0-or-later
#include "ElementsCollection/xmlelementcollection.h"
#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "diagramcontext.h"
#include "factory/elementfactory.h"
#include "pidlists.h"
#include "properties/terminaldata.h"
#include "qetapptest.h"
#include "qetgraphicsitem/ViewItem/projectdbmodel.h"
#include "qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "qetresult.h"
#include "qettesttimeout.h"
#include "reports/projectreports.h"
#include "utils/qetutils.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTemporaryDir>
#include <QtTest>

// "From ... to ..." along the direction of flow (step 9f-ter): the lists of a
// P&ID with the direction of their pipes, never written, worked out on the
// built folios (PidFlow) when a query names one of the three views
// qet_pid_pipe_flow, qet_pid_line_element_flow and qet_pid_line_flow, or the
// table qet_pid_flow_directions. The views of the step 9f-bis stay as they
// are and build no folio.
//
// The project is drawn here by QElectroTech itself, then saved: its file is
// one QElectroTech writes. Two folios; the lines:
// 101  B01 - V101 - P101, the second pipe drawn against the flow
// 102  P101 - a tee - C102 - an off-page connector, then on the second folio
//      its twin - B02: one line, the pair is no end of it
// 103  the branch of the tee - a flow arrow - B03: "from 102"
// 104  B03 - V104 - B04: nothing gives it a direction
// 105  B04 - the arrow of both ways - B05
// 106  B05 - two arrows facing each other - B06: a disagreement
// 107  B06 - C107 - B07 - V107 - B08: known up to the tank B07 only
// 108  P108 - a tank without a tag; 109 that tank - C109 - B09
// 110  P110 - a cross - C110 - B10; 111 and 112 the branches of the cross
// 113  P113 - a connector whose twin, on the second folio, is on the line 114
// 115  P115 - a connector without a twin
// 120  P120 - a tee - C120 - B20, and its branch - an arrow - B21
// two pipes without a number (B21 - C0 - B00), and a signal line "999".
namespace {

	//A terminal of a definition
QString terminal(const QString &name, int x, int y, const QString &orientation,
				 const QString &role = QString(), const QString &medium = QStringLiteral("pipe"))
{
	return QStringLiteral("<terminal uuid=\"%1\" name=\"%2\" x=\"%3\" y=\"%4\" orientation=\"%5\""
						  " type=\"Generic\" medium=\"%6\"%7/>")
			.arg(QUuid::createUuid().toString(), name).arg(x).arg(y)
			.arg(orientation, medium,
				 role.isEmpty() ? QString() : QStringLiteral(" pid_flow_role=\"%1\"").arg(role));
}
QString west(const QString &role = QString())  { return terminal(QStringLiteral("N1"), -20, 0, QStringLiteral("w"), role); }
QString east(const QString &role = QString())  { return terminal(QStringLiteral("N2"), 20, 0, QStringLiteral("e"), role); }
QString south() { return terminal(QStringLiteral("N3"), 0, 20, QStringLiteral("s")); }
QString north() { return terminal(QStringLiteral("N4"), 0, -20, QStringLiteral("n")); }

	//A symbol 40 x 40 with @p attributes and @p terminals
QString definition(const QString &attributes, const QString &terminals,
				   const QString &link_type = QStringLiteral("simple"))
{
	return QStringLiteral(
				"<definition version=\"0.100.0\" type=\"element\" link_type=\"%1\" %2 "
				"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
				"<uuid uuid=\"%3\"/>"
				"<names><name lang=\"en\">Piece</name></names><description>"
				"<rect x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" antialias=\"false\""
				" style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>%4"
				"</description></definition>")
			.arg(link_type, attributes, QUuid::createUuid().toString(), terminals);
}

	//The symbols of the project's collection, by the name of their file:
	//the roles of the nozzles are in the definitions, as in a collection
QList<QPair<QString, QString>> symbols()
{
	const QString in = QStringLiteral("in"), out = QStringLiteral("out"), both = QStringLiteral("both");
	const QString valve = QStringLiteral("pid_family=\"valve\" pid_inline=\"true\"");
	const QString arrow = QStringLiteral("pid_family=\"pipe\" pid_inline=\"true\" pid_role=\"flow_arrow\"");
	return {
		{QStringLiteral("tank"), definition(QStringLiteral("pid_family=\"equipment\""), west() + east())},
		{QStringLiteral("pump"), definition(QStringLiteral("pid_family=\"equipment\""), west(in) + east(out))},
		{QStringLiteral("valve"), definition(valve, west() + east())},
		{QStringLiteral("check"), definition(valve, west(in) + east(out))},
		{QStringLiteral("arrow"), definition(arrow, west(in) + east(out))},
		{QStringLiteral("both"), definition(arrow, west(both) + east(both))},
		{QStringLiteral("tee"), definition(QStringLiteral("pid_family=\"pipe\" pid_role=\"junction\" pid_run=\"N1 N2 N3\""),
										   west() + east() + south())},
		{QStringLiteral("cross"), definition(QStringLiteral("pid_family=\"pipe\" pid_role=\"junction\""
															" pid_run=\"N1 N2 N3 N4\""),
											 west() + east() + south() + north())},
			//The off-page connectors of a pipe: each folio has its source
		{QStringLiteral("outlet"), definition(QStringLiteral("pid_family=\"pipe\""), west(in),
											  QStringLiteral("next_report"))},
		{QStringLiteral("inlet"), definition(QStringLiteral("pid_family=\"pipe\""), west(out),
											 QStringLiteral("previous_report"))},
		{QStringLiteral("bubble"), definition(QStringLiteral("pid_family=\"instrument\""),
											  terminal(QStringLiteral("S1"), -20, 0, QStringLiteral("w"), QString(),
													   QStringLiteral("signal")))}};
}

	//What is drawn: a folio at a time, the symbols one after the other
struct Drawing {
	QETProject project;
	Diagram *folio = nullptr;
	int placed = 0;
	QHash<QString, QString> uuids;    //by label
	QList<Conductor *> pipes;

	Drawing()
	{
		project.embeddedElementCollection()->createDir(QStringLiteral("import"), QStringLiteral("flow"), NamesList());
		for (const auto &symbol : symbols()) {
			QDomDocument doc;
			doc.setContent(symbol.second);
			project.embeddedElementCollection()->addElementDefinition(
						QStringLiteral("import/flow"), symbol.first + QStringLiteral(".elmt"), doc.documentElement());
		}
		folio = project.addNewDiagram();
	}

	Element *add(const char *file, const char *label = nullptr)
	{
		const ElementsLocation location(QStringLiteral("embed://import/flow/%1.elmt").arg(QLatin1String(file)),
										&project);
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		folio->addItem(element);
		element->setPos(QPointF(100 + 100 * (placed % 12), 100 + 100 * (placed / 12)));
		++placed;
		if (label) {
			DiagramContext information = element->elementInformations();
			information.addValue(QStringLiteral("label"), QString::fromLatin1(label));
			element->setElementInformations(information);
			uuids.insert(QString::fromLatin1(label), element->uuid().toString());
		}
		return element;
	}

	static Terminal *nozzle(const Element *element, const char *name)
	{
		if (!element) return nullptr;
		for (Terminal *t : element->terminals())
			if (t->baseName() == QLatin1String(name)) return t;
		return nullptr;
	}

		//A line from @p na of @p a to @p nb of @p b, of the line @p number
	Conductor *pipe(Element *a, const char *na, Element *b, const char *nb, const char *number)
	{
		Terminal *from = nozzle(a, na);
		Terminal *to = nozzle(b, nb);
		if (!from || !to) return nullptr;
		auto *conductor = new Conductor(from, to);
		folio->addItem(conductor);
		ConductorProperties properties = conductor->properties();
		properties.m_pipe.line_number = QString::fromLatin1(number);
		conductor->setProperties(properties);
		pipes << conductor;
		return conductor;
	}
};

const QString lines_query = QStringLiteral(
		"SELECT line_number, flow_from, flow_to, flow_state FROM qet_pid_line_flow "
		"ORDER BY line_number = '', line_number");

QStringList expectedLines()
{
	return {QStringLiteral("101|B01|P101|"),
			QStringLiteral("102|P101|B02|"),
			QStringLiteral("103|102|B03|"),
			QStringLiteral("104|||unknown"),
			QStringLiteral("105|||both"),
			QStringLiteral("106|||conflict"),
			QStringLiteral("107|B06||unknown"),
			QStringLiteral("108|P108|tank|"),
			QStringLiteral("109|tank|B09|"),
			QStringLiteral("110|P110|B10|"),
			QStringLiteral("111|110 / 112|B11|"),
			QStringLiteral("112|110 / 111|B12|"),
			QStringLiteral("113|P113|outlet|"),
			QStringLiteral("114|inlet|B13|"),
			QStringLiteral("115|P115|outlet|"),
			QStringLiteral("120|P120|B20, B21|"),
			QStringLiteral("|||")};
}

} // namespace

class tst_pidlineflow : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	int m_run = 0;
	QString m_file;
	QHash<QString, QString> m_uuids;
	QString m_forward, m_backward, m_unknown, m_both, m_conflict;

	struct Result {
		int code = -1;
		QString out, err;
	};

	Result run(const QStringList &args, const QStringList &set = {})
	{
		const QString home = m_dir.filePath(QStringLiteral("home%1").arg(m_run++));
		QDir().mkpath(home);
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
		env.insert(QStringLiteral("HOME"), home);
		env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/config"));
		env.insert(QStringLiteral("XDG_DATA_HOME"), home + QStringLiteral("/data"));
		env.remove(QStringLiteral("QET_EAGER_FOLIOS"));
		env.remove(QStringLiteral("QET_QUERY_OPEN_PROJECT"));
		for (const QString &name : set) env.insert(name, QStringLiteral("1"));
		QProcess proc;
		proc.setProcessEnvironment(env);
		proc.start(QStringLiteral(QET_TEST_BINARY_PATH), args);
		Result result;
		if (!proc.waitForFinished(QetTest::timeout(180000))) return result;
		result.code = proc.exitCode();
		result.out = QString::fromUtf8(proc.readAllStandardOutput());
		result.err = QString::fromUtf8(proc.readAllStandardError());
		return result;
	}

	// The rows --query gives for @p sql on @p file, as JSON, the name of the
	// file left out: the same text whatever the format of the file
	QString queried(const QString &sql, const QString &file, const QStringList &set = {})
	{
		const Result r = run({QStringLiteral("--query"), sql, QStringLiteral("--json"), file}, set);
		if (r.code != 0) return QStringLiteral("failed: ") + r.err.right(400);
		QString out = r.out;
		return out.replace(file, QStringLiteral("FILE"));
	}

	// The rows of @p sql on @p project, the values of each joined by "|"
	static QStringList rows(QETProject &project, const QString &sql)
	{
		QString error;
		QSqlQuery query = project.dataBase()->newQuery(sql, &error);
		if (!error.isEmpty()) return {QStringLiteral("failed: ") + error};
		if (query.lastError().isValid()) return {QStringLiteral("failed: ") + query.lastError().text()};
		QStringList found;
		const int columns = query.record().count();
		while (query.next()) {
			QStringList values;
			for (int i = 0 ; i < columns ; ++i) values << query.value(i).toString();
			found << values.join(QLatin1Char('|'));
		}
		return found;
	}

	// A project opened with its folios not built
	struct Lazy {
		QByteArray previous = qgetenv("QET_EAGER_FOLIOS");
		Lazy() { qputenv("QET_EAGER_FOLIOS", "0"); }
		~Lazy()
		{
			if (previous.isNull()) qunsetenv("QET_EAGER_FOLIOS");
			else qputenv("QET_EAGER_FOLIOS", previous);
		}
	};

private slots:
	void initTestCase()
	{
		QVERIFY(m_dir.isValid());
		QVERIFY(QFile::exists(QStringLiteral(QET_TEST_BINARY_PATH)));
		QETProject::setBackupEnabled(false);

		Drawing d;
		QVERIFY(d.folio);
			// 101: the second pipe drawn from the pump back to the valve
		Element *b01 = d.add("tank", "B01");
		Element *v101 = d.add("valve", "V101");
		Element *p101 = d.add("pump", "P101");
		Conductor *forward = d.pipe(b01, "N2", v101, "N1", "101");
		Conductor *backward = d.pipe(p101, "N1", v101, "N2", "101");
		QVERIFY(forward && backward);
			// 102, as far as its off-page connector
		Element *tee = d.add("tee");
		Element *c102 = d.add("check", "C102");
		Element *out1 = d.add("outlet");
		QVERIFY(d.pipe(p101, "N2", tee, "N1", "102"));
		QVERIFY(d.pipe(tee, "N2", c102, "N1", "102"));
		QVERIFY(d.pipe(c102, "N2", out1, "N1", "102"));
			// 103: the branch of the tee
		Element *a103 = d.add("arrow");
		Element *b03 = d.add("tank", "B03");
		QVERIFY(d.pipe(tee, "N3", a103, "N1", "103"));
		QVERIFY(d.pipe(a103, "N2", b03, "N1", "103"));
			// 104: no source
		Element *v104 = d.add("valve", "V104");
		Element *b04 = d.add("tank", "B04");
		Conductor *unknown = d.pipe(b03, "N2", v104, "N1", "104");
		QVERIFY(unknown);
		QVERIFY(d.pipe(v104, "N2", b04, "N1", "104"));
			// 105: both ways
		Element *both_ways = d.add("both");
		Element *b05 = d.add("tank", "B05");
		Conductor *both = d.pipe(b04, "N2", both_ways, "N1", "105");
		QVERIFY(both);
		QVERIFY(d.pipe(both_ways, "N2", b05, "N1", "105"));
			// 106: the second arrow points back
		Element *a106 = d.add("arrow");
		Element *back = d.add("arrow");
		Element *b06 = d.add("tank", "B06");
		Conductor *conflict = d.pipe(b05, "N2", a106, "N1", "106");
		QVERIFY(conflict);
		QVERIFY(d.pipe(a106, "N2", back, "N2", "106"));
		QVERIFY(d.pipe(back, "N1", b06, "N1", "106"));
			// 107: a check valve, then a tank on the line, then nothing
		Element *c107 = d.add("check", "C107");
		Element *b07 = d.add("tank", "B07");
		Element *v107 = d.add("valve", "V107");
		Element *b08 = d.add("tank", "B08");
		QVERIFY(d.pipe(b06, "N2", c107, "N1", "107"));
		QVERIFY(d.pipe(c107, "N2", b07, "N1", "107"));
		QVERIFY(d.pipe(b07, "N2", v107, "N1", "107"));
		QVERIFY(d.pipe(v107, "N2", b08, "N1", "107"));
			// 108 and 109: a tank without a tag between them
		Element *p108 = d.add("pump", "P108");
		Element *tank = d.add("tank");
		Element *c109 = d.add("check", "C109");
		Element *b09 = d.add("tank", "B09");
		QVERIFY(d.pipe(p108, "N2", tank, "N1", "108"));
		QVERIFY(d.pipe(tank, "N2", c109, "N1", "109"));
		QVERIFY(d.pipe(c109, "N2", b09, "N1", "109"));
			// 110 through a cross, 111 and 112 its branches
		Element *p110 = d.add("pump", "P110");
		Element *cross = d.add("cross");
		Element *c110 = d.add("check", "C110");
		Element *b10 = d.add("tank", "B10");
		Element *a111 = d.add("arrow");
		Element *b11 = d.add("tank", "B11");
		Element *a112 = d.add("arrow");
		Element *b12 = d.add("tank", "B12");
		QVERIFY(d.pipe(p110, "N2", cross, "N1", "110"));
		QVERIFY(d.pipe(cross, "N2", c110, "N1", "110"));
		QVERIFY(d.pipe(c110, "N2", b10, "N1", "110"));
		QVERIFY(d.pipe(cross, "N3", a111, "N1", "111"));
		QVERIFY(d.pipe(a111, "N2", b11, "N1", "111"));
		QVERIFY(d.pipe(cross, "N4", a112, "N1", "112"));
		QVERIFY(d.pipe(a112, "N2", b12, "N1", "112"));
			// 113 to a connector whose twin is on another line; 115 to one
			// without a twin
		Element *p113 = d.add("pump", "P113");
		Element *out2 = d.add("outlet");
		Element *p115 = d.add("pump", "P115");
		Element *out3 = d.add("outlet");
		QVERIFY(d.pipe(p113, "N2", out2, "N1", "113"));
		QVERIFY(d.pipe(p115, "N2", out3, "N1", "115"));
			// 120: two ends on the side it goes to
		Element *p120 = d.add("pump", "P120");
		Element *tee2 = d.add("tee");
		Element *c120 = d.add("check", "C120");
		Element *b20 = d.add("tank", "B20");
		Element *a120 = d.add("arrow");
		Element *b21 = d.add("tank", "B21");
		QVERIFY(d.pipe(p120, "N2", tee2, "N1", "120"));
		QVERIFY(d.pipe(tee2, "N2", c120, "N1", "120"));
		QVERIFY(d.pipe(c120, "N2", b20, "N1", "120"));
		QVERIFY(d.pipe(tee2, "N3", a120, "N1", "120"));
		QVERIFY(d.pipe(a120, "N2", b21, "N1", "120"));
			// no number: a direction, no line
		Element *c0 = d.add("check", "C0");
		Element *b00 = d.add("tank", "B00");
		QVERIFY(d.pipe(b21, "N2", c0, "N1", ""));
		QVERIFY(d.pipe(c0, "N2", b00, "N1", ""));
			// a signal line: in none of the lists
		Element *bubble = d.add("bubble", "FT 101");
		Element *other_bubble = d.add("bubble", "FC 101");
		Conductor *signal = d.pipe(bubble, "S1", other_bubble, "S1", "999");
		QVERIFY(signal);
		QVERIFY(signal->medium() != TerminalData::Pipe);
		QCOMPARE(forward->medium(), TerminalData::Pipe);

			// the second folio: the twins
		d.folio = d.project.addNewDiagram();
		Element *in1 = d.add("inlet");
		Element *b02 = d.add("tank", "B02");
		Element *in2 = d.add("inlet");
		Element *b13 = d.add("tank", "B13");
		QVERIFY(d.pipe(in1, "N1", b02, "N1", "102"));
		QVERIFY(d.pipe(in2, "N1", b13, "N1", "114"));
		out1->linkToElement(in1);
		out2->linkToElement(in2);
		QCOMPARE(out1->linkedElements().size(), 1);
		QCOMPARE(out2->linkedElements().size(), 1);

			// a datum which has no column of its own: one more in the list
			// of the pipes of Project > Reports
		ConductorProperties properties = forward->properties();
		properties.m_pipe.spool = QStringLiteral("S1");
		forward->setProperties(properties);

		m_uuids = d.uuids;
		m_forward = forward->uuid().toString();
		m_backward = backward->uuid().toString();
		m_unknown = unknown->uuid().toString();
		m_both = both->uuid().toString();
		m_conflict = conflict->uuid().toString();
		m_file = m_dir.filePath(QStringLiteral("flow.qet"));
		d.project.setFilePath(m_file);
		QVERIFY(d.project.write().isOk());
	}

	// The columns of the views, in order: those of the view each is made of,
	// then its own. Renaming or removing one fails here.
	void theColumnsArePinned()
	{
		const QString pipe_flow = QStringLiteral(
				"direction,flow_from_uuid,flow_from_label,flow_from_type,flow_from_nozzle,"
				"flow_to_uuid,flow_to_label,flow_to_type,flow_to_nozzle");
		const QString line_flow = QStringLiteral("flow_from,flow_to,flow_state,flow_from_uuids,flow_to_uuids");
		QCOMPARE(PidLists::pipeFlowColumns().join(QLatin1Char(',')),
				 PidLists::pipeColumns().join(QLatin1Char(',')) + QLatin1Char(',') + pipe_flow);
		QCOMPARE(PidLists::lineElementFlowColumns().join(QLatin1Char(',')),
				 PidLists::lineElementColumns().join(QLatin1Char(',')) + QStringLiteral(",flow_side"));
		QCOMPARE(PidLists::lineFlowColumns().join(QLatin1Char(',')),
				 PidLists::lineColumns().join(QLatin1Char(',')) + QLatin1Char(',') + line_flow);

		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);
		const QList<QPair<QString, QStringList>> views{
			{PidLists::pipeFlowView(), PidLists::pipeFlowColumns()},
			{PidLists::lineElementFlowView(), PidLists::lineElementFlowColumns()},
			{PidLists::lineFlowView(), PidLists::lineFlowColumns()},
			{PidLists::flowDirectionsTable(), {QStringLiteral("pipe_uuid"), QStringLiteral("direction")}}};
		for (const auto &view : views) {
			QString error;
			QSqlQuery query = project.dataBase()->newQuery(
						QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(view.first), &error);
			QVERIFY2(error.isEmpty(), qPrintable(view.first + QLatin1Char(' ') + error));
			QStringList names;
			for (int i = 0 ; i < query.record().count() ; ++i) names << query.record().fieldName(i);
			QCOMPARE(names, view.second);
		}
	}

	// Which queries have the folios built: those which name the direction,
	// by whole names
	void whatAsksForTheDirection()
	{
		for (const QString &name : {PidLists::pipeFlowView(), PidLists::lineElementFlowView(),
									PidLists::lineFlowView(), PidLists::flowDirectionsTable()}) {
			const QString sql = QStringLiteral("SELECT * FROM %1 WHERE 1").arg(name);
			QVERIFY2(PidLists::flowNamedIn(sql), qPrintable(name));
			QVERIFY2(PidLists::namedIn(sql), qPrintable(name));
			QVERIFY(PidLists::flowNamedIn(sql.toUpper()));
		}
		for (const QString &name : {PidLists::pipesView(), PidLists::pipeDataView(), PidLists::pipeEndsView(),
									PidLists::lineElementsView(), PidLists::linesView(),
									PidLists::equipmentView(), PidLists::equipmentDataView(),
									PidLists::codesTable()}) {
			const QString sql = QStringLiteral("SELECT * FROM %1").arg(name);
			QVERIFY2(!PidLists::flowNamedIn(sql), qPrintable(name));
			QVERIFY2(PidLists::namedIn(sql), qPrintable(name));
		}
		QVERIFY(!PidLists::flowNamedIn(QStringLiteral("SELECT * FROM qet_pid_pipe_flows")));
		QVERIFY(!PidLists::flowNamedIn(QStringLiteral("SELECT flow FROM qet_pid_pipes")));

			// the lists of an electrical project ask for none of it
		int electrical = 0;
		for (const ProjectReports::Report &report : ProjectReports::all()) {
			if (report.id.startsWith(QLatin1String("pid_"))) continue;
			++electrical;
			QVERIFY2(!PidLists::flowNamedIn(ProjectReports::sql(report)), qPrintable(report.id));
		}
		QVERIFY(electrical > 5);
	}

	// The pipes: their direction, and their two ends along it
	void thePipesAlongTheFlow()
	{
		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);
		const QString sql = QStringLiteral(
				"SELECT line_number, direction, from_label, to_label, flow_from_label, flow_from_type, "
				"flow_from_nozzle, flow_to_label, flow_to_type, flow_to_nozzle FROM qet_pid_pipe_flow WHERE uuid = '%1'");
		QCOMPARE(rows(project, sql.arg(m_forward)),
				 QStringList{QStringLiteral("101|forward|B01|V101|B01|tank|N2|V101|valve|N1")});
			// drawn from the pump to the valve: its ends swapped
		QCOMPARE(rows(project, sql.arg(m_backward)),
				 QStringList{QStringLiteral("101|backward|P101|V101|V101|valve|N2|P101|pump|N1")});
		QCOMPARE(rows(project, sql.arg(m_unknown)), QStringList{QStringLiteral("104|unknown|B03|V104||||||")});
		QCOMPARE(rows(project, sql.arg(m_both)), QStringList{QStringLiteral("105|both|B04|||||||")});
		QCOMPARE(rows(project, sql.arg(m_conflict)), QStringList{QStringLiteral("106|conflict|B05|||||||")});
			// the uuids are those of the symbols
		QCOMPARE(rows(project, QStringLiteral("SELECT flow_from_uuid, flow_to_uuid FROM qet_pid_pipe_flow "
											  "WHERE uuid = '%1'").arg(m_backward)),
				 QStringList{m_uuids.value(QStringLiteral("V101")) + QLatin1Char('|')
							 + m_uuids.value(QStringLiteral("P101"))});

			// every pipe is there once, the signal line is not
		QCOMPARE(rows(project, QStringLiteral("SELECT direction, COUNT(*) FROM qet_pid_pipe_flow "
											  "GROUP BY direction ORDER BY direction")),
				 QStringList({QStringLiteral("backward|1"), QStringLiteral("both|2"), QStringLiteral("conflict|3"),
							  QStringLiteral("forward|29"), QStringLiteral("unknown|4")}));
		QCOMPARE(rows(project, QStringLiteral("SELECT COUNT(*) FROM qet_pid_pipe_flow WHERE line_number = '999'")),
				 QStringList{QStringLiteral("0")});
			// the table: the pipes whose direction is known, by their uuid
		QCOMPARE(rows(project, QStringLiteral("SELECT COUNT(*), SUM(direction = 'unknown') FROM qet_pid_flow_directions")),
				 QStringList{QStringLiteral("35|0")});
		QCOMPARE(rows(project, QStringLiteral("SELECT direction FROM qet_pid_flow_directions WHERE pipe_uuid = '%1'")
							   .arg(m_backward)),
				 QStringList{QStringLiteral("backward")});
	}

	// The lines: where each one comes from and where it goes
	void theLinesFromAndTo()
	{
		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);
		QCOMPARE(rows(project, lines_query), expectedLines());

			// the uuids of the same symbols, in the same order
		const QString uuids = QStringLiteral("SELECT flow_from_uuids, flow_to_uuids FROM qet_pid_line_flow "
											 "WHERE line_number = '%1'");
		QCOMPARE(rows(project, uuids.arg(QStringLiteral("101"))),
				 QStringList{m_uuids.value(QStringLiteral("B01")) + QLatin1Char('|')
							 + m_uuids.value(QStringLiteral("P101"))});
		QCOMPARE(rows(project, uuids.arg(QStringLiteral("120"))),
				 QStringList{m_uuids.value(QStringLiteral("P120")) + QLatin1Char('|')
							 + m_uuids.value(QStringLiteral("B20")) + QStringLiteral(", ")
							 + m_uuids.value(QStringLiteral("B21"))});
			// two ends of one side: in the order of the column ends
		QCOMPARE(rows(project, QStringLiteral("SELECT flow_to FROM qet_pid_line_flow WHERE line_number = '120'")),
				 QStringList{rows(project, QStringLiteral(
										  "SELECT label FROM qet_pid_line_elements WHERE line_number = '120' "
										  "AND label IN ('B20', 'B21') ORDER BY folio_number, position, uuid"))
							 .join(QStringLiteral(", "))});
			// the pair of connectors is no end of 102 along the flow, and
			// still two of its ends as drawn; the columns of the step 9f-bis
			// do not change
		QCOMPARE(rows(project, QStringLiteral("SELECT ends = (SELECT ends FROM qet_pid_lines WHERE line_number = '102'), "
											  "ends LIKE '%outlet%', ends LIKE '%inlet%', pipes "
											  "FROM qet_pid_line_flow WHERE line_number = '102'")),
				 QStringList{QStringLiteral("1|1|1|4")});
	}

	// The symbols of a line: on which side each of its ends is
	void theSideOfEachEnd()
	{
		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);
		const QString sql = QStringLiteral(
				"SELECT CASE WHEN label <> '' THEN label ELSE type END AS name, place, flow_side "
				"FROM qet_pid_line_element_flow WHERE line_number = '%1' ORDER BY name, folio_number");
		QCOMPARE(rows(project, sql.arg(QStringLiteral("101"))),
				 QStringList({QStringLiteral("B01|end|from"), QStringLiteral("P101|end|to"),
							  QStringLiteral("V101|on_line|")}));
			// known up to the tank on the line only: the last end has no side
		QCOMPARE(rows(project, sql.arg(QStringLiteral("107"))),
				 QStringList({QStringLiteral("B06|end|from"), QStringLiteral("B07|on_line|"),
							  QStringLiteral("B08|end|"), QStringLiteral("C107|on_line|"),
							  QStringLiteral("V107|on_line|")}));
			// the connectors of a pair keep their side: only the list of the
			// lines leaves them out
		QCOMPARE(rows(project, sql.arg(QStringLiteral("102"))),
				 QStringList({QStringLiteral("B02|end|to"), QStringLiteral("C102|on_line|"),
							  QStringLiteral("P101|end|from"), QStringLiteral("inlet|end|from"),
							  QStringLiteral("outlet|end|to"), QStringLiteral("tee|on_line|")}));
		QCOMPARE(rows(project, sql.arg(QStringLiteral("105"))),
				 QStringList({QStringLiteral("B04|end|"), QStringLiteral("B05|end|"), QStringLiteral("both|on_line|")}));
	}

	// The views of the step 9f-bis give the rows they gave, and the views
	// with the direction the same rows in their first columns
	void theFormerColumnsAreTheSame()
	{
		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);
		const QList<QPair<QPair<QString, QString>, QPair<QStringList, QString>>> views{
			{{PidLists::pipesView(), PidLists::pipeFlowView()}, {PidLists::pipeColumns(), QStringLiteral("uuid")}},
			{{PidLists::lineElementsView(), PidLists::lineElementFlowView()},
			 {PidLists::lineElementColumns(), QStringLiteral("line_number, uuid")}},
			{{PidLists::linesView(), PidLists::lineFlowView()}, {PidLists::lineColumns(), QStringLiteral("line_number")}}};
		for (const auto &view : views) {
			const QString sql = QStringLiteral("SELECT %1 FROM %2 ORDER BY %3")
					.arg(view.second.first.join(QStringLiteral(", ")), QStringLiteral("%1"), view.second.second);
			const QStringList former = rows(project, sql.arg(view.first.first));
			QVERIFY2(former.size() > 10, qPrintable(view.first.first + QLatin1Char(' ') + former.value(0)));
			QCOMPARE(rows(project, sql.arg(view.first.second)), former);
		}
	}

	// Only a query which names the direction builds the folios; the rows are
	// those of the folios built on opening
	void onlyTheDirectionBuildsTheFolios()
	{
		const QString file = m_dir.filePath(QStringLiteral("lazy.qetz"));
		const Result saved = run({QStringLiteral("--resave"), m_file, file});
		QVERIFY2(saved.code == 0, qPrintable(saved.err.right(400)));

		const Lazy lazy;
		QETProject project(file);
		QCOMPARE(project.state(), QETProject::Ok);
		QCOMPARE(project.unloadedFolioCount(), 2);
		QCOMPARE(rows(project, QStringLiteral("SELECT COUNT(*) FROM qet_pid_lines")), QStringList{QStringLiteral("17")});
		QCOMPARE(rows(project, QStringLiteral("SELECT COUNT(*) FROM qet_pid_pipes")), QStringList{QStringLiteral("39")});
		QCOMPARE(rows(project, QStringLiteral("SELECT COUNT(*) FROM qet_pid_line_elements WHERE place = 'end'")).size(), 1);
		QCOMPARE(project.unloadedFolioCount(), 2);

		QCOMPARE(rows(project, lines_query), expectedLines());
		QCOMPARE(project.unloadedFolioCount(), 0);
	}

	// The same rows from the three formats by --query: a .qetdb which is
	// asked the direction is opened as a project, where read itself it would
	// say "unknown" of every pipe
	void theSameFromAQetzAndAQetdb()
	{
		const QString expected = queried(lines_query, m_file);
		QVERIFY2(expected.contains(QLatin1String("\"flow_from\": \"B01\"")), qPrintable(expected.left(600)));
		QVERIFY(expected.contains(QLatin1String("\"flow_to\": \"B20, B21\"")));
		QVERIFY(expected.contains(QLatin1String("\"flow_state\": \"conflict\"")));
		QCOMPARE(queried(lines_query, m_file, {QStringLiteral("QET_EAGER_FOLIOS")}), expected);
		const QString pipes = QStringLiteral("SELECT line_number, direction, flow_from_label, flow_to_label "
											 "FROM qet_pid_pipe_flow ORDER BY uuid");
		const QString expected_pipes = queried(pipes, m_file);
		QVERIFY(expected_pipes.contains(QLatin1String("\"direction\": \"backward\"")));
		for (const QString &suffix : {QStringLiteral("qetz"), QStringLiteral("qetdb")}) {
			const QString file = m_dir.filePath(QStringLiteral("out.") + suffix);
			const Result saved = run({QStringLiteral("--resave"), m_file, file});
			QVERIFY2(saved.code == 0, qPrintable(suffix + QLatin1Char(' ') + saved.err.right(400)));
			QCOMPARE(queried(lines_query, file), expected);
			QCOMPARE(queried(pipes, file), expected_pipes);
		}
			// the views without the direction are still read from the
			// .qetdb itself
		const QString file = m_dir.filePath(QStringLiteral("out.qetdb"));
		const QString former = QStringLiteral("SELECT line_number, ends FROM qet_pid_lines ORDER BY line_number");
		QCOMPARE(queried(former, file), queried(former, file, {QStringLiteral("QET_QUERY_OPEN_PROJECT")}));
	}

	// Asked for, the table and the views are TEMP: the project database,
	// which a .qetdb is, holds none of them
	void nothingIsKeptInTheDatabase()
	{
		const QString count = QStringLiteral("SELECT COUNT(*) FROM %1 WHERE name LIKE 'qet!_pid%' ESCAPE '!'");
		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);
		QCOMPARE(rows(project, lines_query).size(), 17);
		QCOMPARE(rows(project, count.arg(QStringLiteral("main.sqlite_master"))), QStringList{QStringLiteral("0")});
		QVERIFY(rows(project, count.arg(QStringLiteral("temp.sqlite_master"))).value(0).toInt() >= 12);

			// a .qetdb saved once the direction was asked has none either
		const QString file = m_dir.filePath(QStringLiteral("kept.qetdb"));
		const Result saved = run({QStringLiteral("--resave"), m_file, file});
		QVERIFY2(saved.code == 0, qPrintable(saved.err.right(400)));
		QVERIFY(queried(lines_query, file).contains(QLatin1String("\"flow_from\": \"B01\"")));
		const QString kept = queried(count.arg(QStringLiteral("sqlite_master")), file);
		QVERIFY2(kept.contains(QLatin1String("\"COUNT(*)\": 0")), qPrintable(kept));
	}

	// The three lists of Project > Reports: the columns of the direction
	// after those they had, the other data of the pipes still last
	void theReports()
	{
		QETProject project(m_file);
		QCOMPARE(project.state(), QETProject::Ok);

		const ProjectReports::Report lines = ProjectReports::report(QStringLiteral("pid_lines"));
		QCOMPARE(lines.source, PidLists::lineFlowView());
		const ProjectReports::Table line_table = ProjectReports::read(&project, lines);
		QVERIFY2(line_table.error.isEmpty(), qPrintable(line_table.error));
		QCOMPARE(line_table.headers, PidLists::lineFlowColumns());
		QCOMPARE(line_table.rows.size(), 17);
		const int from = int(line_table.headers.indexOf(QStringLiteral("flow_from")));
		const int to = int(line_table.headers.indexOf(QStringLiteral("flow_to")));
		const int state = int(line_table.headers.indexOf(QStringLiteral("flow_state")));
		QVERIFY(from > int(line_table.headers.indexOf(QStringLiteral("folios"))));
		QCOMPARE(line_table.rows.at(0).at(0), QStringLiteral("101"));
		QCOMPARE(line_table.rows.at(0).at(from), QStringLiteral("B01"));
		QCOMPARE(line_table.rows.at(0).at(to), QStringLiteral("P101"));
		QCOMPARE(line_table.rows.at(2).at(from), QStringLiteral("102"));
		QCOMPARE(line_table.rows.at(5).at(state), QStringLiteral("conflict"));
			// the pipes without a number: no line, nothing said
		QCOMPARE(line_table.rows.at(16).at(0), QStringLiteral("(no number)"));
		QCOMPARE(line_table.rows.at(16).at(from), QString());
		QCOMPARE(line_table.rows.at(16).at(state), QString());

		const ProjectReports::Report elements = ProjectReports::report(QStringLiteral("pid_line_elements"));
		QCOMPARE(elements.source, PidLists::lineElementFlowView());
		const ProjectReports::Table element_table = ProjectReports::read(&project, elements);
		QVERIFY2(element_table.error.isEmpty(), qPrintable(element_table.error));
		QCOMPARE(element_table.headers, PidLists::lineElementFlowColumns());
		QCOMPARE(element_table.headers.last(), QStringLiteral("flow_side"));
			// 101: the valve on the line first, then its two ends
		QCOMPARE(element_table.rows.at(0).last(), QString());
		QStringList sides{element_table.rows.at(1).last(), element_table.rows.at(2).last()};
		sides.sort();
		QCOMPARE(sides, QStringList({QStringLiteral("from"), QStringLiteral("to")}));

		const ProjectReports::Report pipes = ProjectReports::report(QStringLiteral("pid_pipes"));
		QCOMPARE(pipes.source, PidLists::pipeFlowView());
		QCOMPARE(pipes.pivot, PidLists::pipeDataView());
		const ProjectReports::Table pipe_table = ProjectReports::read(&project, pipes);
		QVERIFY2(pipe_table.error.isEmpty(), qPrintable(pipe_table.error));
		QCOMPARE(pipe_table.rows.size(), 39);
		QStringList fixed = PidLists::pipeFlowColumns();
		fixed.removeAll(QStringLiteral("folio_uuid"));
		QCOMPARE(pipe_table.headers.mid(0, fixed.size()), fixed);
			// one column per other datum, after them
		QCOMPARE(pipe_table.headers.mid(fixed.size()), QStringList{QStringLiteral("pid_spool")});
		const int uuid = int(pipe_table.headers.indexOf(QStringLiteral("uuid")));
		const int direction = int(pipe_table.headers.indexOf(QStringLiteral("direction")));
		const int flow_from = int(pipe_table.headers.indexOf(QStringLiteral("flow_from_label")));
		int met = 0;
		for (const QStringList &row : pipe_table.rows) {
			if (row.at(uuid) == m_forward) {
				++met;
				QCOMPARE(row.at(direction), QStringLiteral("forward"));
				QCOMPARE(row.last(), QStringLiteral("S1"));
			} else if (row.at(uuid) == m_backward) {
				++met;
				QCOMPARE(row.at(direction), QStringLiteral("backward"));
				QCOMPARE(row.at(flow_from), QStringLiteral("V101"));
				QCOMPARE(row.last(), QString());
			}
		}
		QCOMPARE(met, 2);

			// written to CSV as the other lists
		const QString csv = m_dir.filePath(QStringLiteral("lines.csv"));
		QString error;
		QVERIFY2(ProjectReports::writeCsv(line_table, csv, &error), qPrintable(error));
		QFile written(csv);
		QVERIFY(written.open(QIODevice::ReadOnly | QIODevice::Text));
		const QStringList text = QString::fromUtf8(written.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
		QCOMPARE(text.size(), 18);
		QVERIFY2(text.at(0).endsWith(QLatin1String("flow_from;flow_to;flow_state;flow_from_uuids;flow_to_uuids")),
				 qPrintable(text.at(0)));
		QVERIFY2(text.at(1).startsWith(QLatin1String("101;")) && text.at(1).contains(QLatin1String(";B01;P101;;")),
				 qPrintable(text.at(1)));
	}

	// A table placed on a folio may ask for the direction: its query is read
	// while its folio is being built, which has the others built from there,
	// as a table which reads the drawing tables has
	void aTableOnAFolioAsksForTheDirection()
	{
		const QString query = QStringLiteral("SELECT line_number, flow_from, flow_to, flow_state "
											 "FROM qet_pid_line_flow ORDER BY line_number = '', line_number");
		const QString with_table = m_dir.filePath(QStringLiteral("table.qet"));
		{
			QETProject project(m_file);
			QCOMPARE(project.state(), QETProject::Ok);
			project.loadFolios();
			Diagram *folio = project.addNewDiagram();
			auto *model = new ProjectDBModel(&project, &project);
			model->setQuery(query);
			QCOMPARE(model->rowCount(), 17);
				// laid out as the window which adds a table lays it out
			const QString margins = QETUtils::marginsToString(QMargins(5, 5, 10, 5));
			model->setData(model->index(0, 0), int(Qt::AlignLeft | Qt::AlignVCenter), Qt::TextAlignmentRole);
			model->setData(model->index(0, 0), QFont(), Qt::FontRole);
			model->setData(model->index(0, 0), margins, Qt::UserRole + 1);
			model->setHeaderData(0, Qt::Horizontal, int(Qt::AlignHCenter | Qt::AlignVCenter), Qt::TextAlignmentRole);
			model->setHeaderData(0, Qt::Horizontal, QFont(), Qt::FontRole);
			model->setHeaderData(0, Qt::Horizontal, margins, Qt::UserRole + 1);
			auto *table = new QetGraphicsTableItem();
			table->setModel(model);
			folio->addItem(table);
			table->setPos(50, 50);
			project.setFilePath(with_table);
			QVERIFY(project.write().isOk());
		}
		const QString file = m_dir.filePath(QStringLiteral("table.qetz"));
		const Result saved = run({QStringLiteral("--resave"), with_table, file});
		QVERIFY2(saved.code == 0, qPrintable(saved.err.right(400)));

		const auto tableOf = [](Diagram *folio) -> QetGraphicsTableItem * {
			for (QGraphicsItem *item : folio->items())
				if (auto *table = qgraphicsitem_cast<QetGraphicsTableItem *>(item)) return table;
			return nullptr;
		};
		const auto firstRow = [](const QAbstractItemModel *model) {
			QStringList values;
			for (int column = 0 ; column < model->columnCount() ; ++column)
				values << model->index(0, column).data().toString();
			return values.join(QLatin1Char('|'));
		};

			// the folio of the table built alone, the two others waiting
		{
			const Lazy lazy;
			QETProject project(file);
			QCOMPARE(project.state(), QETProject::Ok);
			QCOMPARE(project.folios().size(), 3);
			QCOMPARE(project.unloadedFolioCount(), 3);
			project.buildFolios({project.folios().at(2)});
			QCOMPARE(project.unloadedFolioCount(), 0);
			QetGraphicsTableItem *table = tableOf(project.folios().at(2));
			QVERIFY(table && table->model());
			QCOMPARE(table->model()->rowCount(), 17);
			QCOMPARE(firstRow(table->model()), QStringLiteral("101|B01|P101|"));
			QCOMPARE(rows(project, lines_query), expectedLines());
		}
			// and every folio built at once
		{
			const Lazy lazy;
			QETProject project(file);
			QCOMPARE(project.state(), QETProject::Ok);
			project.loadFolios();
			QCOMPARE(project.unloadedFolioCount(), 0);
			QetGraphicsTableItem *table = tableOf(project.folios().at(2));
			QVERIFY(table && table->model());
			QCOMPARE(table->model()->rowCount(), 17);
			QCOMPARE(firstRow(table->model()), QStringLiteral("101|B01|P101|"));
		}
	}
};

QET_APP_TEST_MAIN(tst_pidlineflow)
#include "tst_pidlineflow.moc"

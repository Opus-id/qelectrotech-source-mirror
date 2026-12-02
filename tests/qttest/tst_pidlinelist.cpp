// SPDX-License-Identifier: GPL-2.0-or-later
#include "dataBase/projectdatabase.h"
#include "pidlists.h"
#include "qetapptest.h"
#include "qetproject.h"
#include "qettesttimeout.h"
#include "reports/projectreports.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtTest>

// The line list of a P&ID (step 9f-bis), read from the project database
// through TEMP views (PidLists), folios built or not: the pipes one by one
// (their data as typed, their two ends as drawn), where they end, the
// symbols each numbered line touches (on it, or one of its ends), the lines
// one row per line number, and for a valve or an instrument the size,
// pressure, class, material and line of the pipes on its nozzles. A signal
// line is in none of them.
//
// A tank B01, a valve V101, a pump P101 (its outlet N2 has a size of its own,
// 80: a valve in line never keeps one), a tee, a valve V102 on the run, a
// valve V103 on the branch, a tank B02; the
// pipes: 101 (B01 to V101 to P101, DN 150), 102 (P101 to the tee to V102,
// DN 100), 103 (the tee to V103, DN 50), one without a number (V103 to B02);
// a signal line from a bubble to V101.
namespace {

QString id(int n) { return QStringLiteral("{88888888-8888-4888-8888-8888888888%1}").arg(n, 2, 10, QLatin1Char('0')); }
QString nozzle(int n) { return QStringLiteral("{99999999-9999-4999-8999-9999999999%1}").arg(n, 2, 10, QLatin1Char('0')); }

const QString b01 = id(1), v101 = id(2), p101 = id(3), tee = id(4), v102 = id(5), v103 = id(6), b02 = id(7),
		bubble = id(8);

	//A terminal of a definition: its uuid, its name, its medium
QString terminal(int n, const QString &name, const QString &medium = QStringLiteral("pipe"))
{
	return QStringLiteral("<terminal uuid=\"%1\" name=\"%2\" x=\"0\" y=\"0\" orientation=\"e\""
						  " type=\"Generic\" medium=\"%3\"/>").arg(nozzle(n), name, medium);
}

	//A symbol of the project's collection, with @p terminals
QString definition(int n, const QString &name, const QString &attributes, const QString &terminals)
{
	return QStringLiteral(
				"<element name=\"%2.elmt\">"
				"<definition width=\"20\" hotspot_y=\"10\" version=\"0.100.0\" type=\"element\""
				" link_type=\"simple\" hotspot_x=\"10\" height=\"20\"%3>"
				"<uuid uuid=\"{88888888-8888-4888-8888-8888888888a%1}\"/>"
				"<names><name lang=\"en\">%2</name></names>"
				"<kindInformations/><informations/>"
				"<description><rect x=\"-5\" y=\"-6\" width=\"10\" height=\"12\" antialias=\"true\""
				" style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>%4"
				"</description></definition></element>").arg(n).arg(name, attributes, terminals);
}

	//A placed symbol, labelled @p label (none if empty)
QString placed(const QString &uuid, const QString &type, int x, const QString &label, const QString &own = QString())
{
	QString text = QStringLiteral("<element type=\"embed://import/%1.elmt\" uuid=\"%2\" x=\"%3\" y=\"100\" z=\"10\""
								  " orientation=\"0\"><terminals/><inputs/>").arg(type, uuid).arg(x);
	if (!label.isEmpty())
		text += QStringLiteral("<elementInformations><elementInformation name=\"label\" show=\"1\">%1"
							   "</elementInformation></elementInformations>").arg(label);
	return text + own + QStringLiteral("</element>");
}

	//A line between the terminal @p t1 of @p e1 and @p t2 of @p e2
QString line(int n, const QString &e1, int t1, const QString &e2, int t2, const QString &attributes)
{
	return QStringLiteral("<conductor uuid=\"{77777777-7777-4777-8777-7777777777%1}\" element1=\"%2\" terminal1=\"%3\""
						  " element2=\"%4\" terminal2=\"%5\" type=\"multi\" num=\"\" displaytext=\"0\" x=\"0\" y=\"0\"%6/>")
			.arg(n, 2, 10, QLatin1Char('0')).arg(e1, nozzle(t1), e2, nozzle(t2), attributes);
}

QString pipeUuid(int n) { return QStringLiteral("{77777777-7777-4777-8777-7777777777%1}").arg(n, 2, 10, QLatin1Char('0')); }

QString project()
{
	const QString spec = QStringLiteral(" medium=\"pipe\" pid_fluid=\"EB\" pid_material=\"M01\""
										" pid_piping_class=\"A10\" pid_nominal_pressure=\"10\"");
	return QStringLiteral(
				"<project title=\"lines\" version=\"0.100.1\">"
				"<pid_codification><fluid code=\"EB\" name=\"Raw water\"/>"
				"<material code=\"M01\" name=\"Steel\"/></pid_codification>"
				"<diagram title=\"f\" cols=\"12\" rows=\"4\" colsize=\"60\" rowsize=\"80\">"
				"<elements>")
		+ placed(b01, QStringLiteral("tank"), 50, QStringLiteral("B01"))
		+ placed(v101, QStringLiteral("valve_gate"), 110, QStringLiteral("V101"))
		+ placed(p101, QStringLiteral("pump"), 170, QStringLiteral("P101"),
				 QStringLiteral("<pid_nozzles><nozzle name=\"N2\" dn=\"80\"/></pid_nozzles>"))
		+ placed(tee, QStringLiteral("fitting_tee"), 230, QString())
		+ placed(v102, QStringLiteral("valve_check"), 290, QStringLiteral("V102"))
		+ placed(v103, QStringLiteral("valve_ball"), 350, QStringLiteral("V103"))
		+ placed(b02, QStringLiteral("tank_2"), 410, QStringLiteral("B02"))
		+ placed(bubble, QStringLiteral("bubble"), 470, QStringLiteral("FT 101"))
		+ QStringLiteral("</elements><conductors>")
		+ line(1, b01, 1, v101, 2, spec + QStringLiteral(" pid_line_number=\"101\" pid_dn=\"150\""
														  " pid_flow=\"120 m3/h\" pid_spool=\"S1\""))
		+ line(2, v101, 3, p101, 5, spec + QStringLiteral(" pid_line_number=\"101\" pid_dn=\"150\" pid_flow=\"120 m3/h\""))
		+ line(3, p101, 6, tee, 7, spec + QStringLiteral(" pid_line_number=\"102\" pid_dn=\"100\" pid_flow=\"120 m3/h\""))
		+ line(4, tee, 8, v102, 10, spec + QStringLiteral(" pid_line_number=\"102\" pid_dn=\"100\" pid_flow=\"80 m3/h\""))
		+ line(5, tee, 9, v103, 12, spec + QStringLiteral(" pid_line_number=\"103\" pid_dn=\"50\" pid_flow=\"40 m3/h\""))
		+ line(6, v103, 13, b02, 14, QStringLiteral(" medium=\"pipe\" pid_dn=\"50\""))
		+ line(7, bubble, 15, v101, 4, QStringLiteral(" medium=\"signal\" pid_line_number=\"999\""))
		+ QStringLiteral("</conductors></diagram>"
						 "<collection><category name=\"import\">"
						 "<names><name lang=\"en\">Imported</name></names>")
		+ definition(1, QStringLiteral("tank"), QStringLiteral(" pid_family=\"equipment\""), terminal(1, QStringLiteral("N1")))
		+ definition(2, QStringLiteral("valve_gate"), QStringLiteral(" pid_family=\"valve\" pid_inline=\"true\""),
					 terminal(2, QStringLiteral("N1")) + terminal(3, QStringLiteral("N2"))
					 + terminal(4, QStringLiteral("S1"), QStringLiteral("signal")))
		+ definition(3, QStringLiteral("pump"), QStringLiteral(" pid_family=\"equipment\""),
					 terminal(5, QStringLiteral("N1")) + terminal(6, QStringLiteral("N2")))
		+ definition(4, QStringLiteral("fitting_tee"), QStringLiteral(" pid_family=\"pipe\" pid_run=\"N1 N2\""),
					 terminal(7, QStringLiteral("N1")) + terminal(8, QStringLiteral("N2")) + terminal(9, QStringLiteral("N3")))
		+ definition(5, QStringLiteral("valve_check"), QStringLiteral(" pid_family=\"valve\" pid_inline=\"true\""),
					 terminal(10, QStringLiteral("N1")) + terminal(11, QStringLiteral("N2")))
		+ definition(6, QStringLiteral("valve_ball"), QStringLiteral(" pid_family=\"valve\" pid_inline=\"true\""),
					 terminal(12, QStringLiteral("N1")) + terminal(13, QStringLiteral("N2")))
		+ definition(7, QStringLiteral("tank_2"), QStringLiteral(" pid_family=\"equipment\""), terminal(14, QStringLiteral("N1")))
		+ definition(8, QStringLiteral("bubble"), QStringLiteral(" pid_family=\"instrument\""),
					 terminal(15, QStringLiteral("S1"), QStringLiteral("signal")))
		+ QStringLiteral("</category></collection></project>");
}

const QString pipes_query = QStringLiteral(
		"SELECT uuid, line_number, dn, fluid, fluid_name, material_name, flow, from_label, from_type, from_nozzle, "
		"to_label, to_type, to_nozzle FROM qet_pid_pipes ORDER BY uuid");
const QString lines_query = QStringLiteral(
		"SELECT line_number, dn, fluid, fluid_name, material, piping_class, nominal_pressure, flow, ends, pipes, folios "
		"FROM qet_pid_lines ORDER BY line_number = '', line_number");
const QString elements_query = QStringLiteral(
		"SELECT line_number, label, type, family, place, dn FROM qet_pid_line_elements "
		"ORDER BY line_number, folio_number, position, uuid");
const QString valves_query = QStringLiteral(
		"SELECT label, dn, nominal_pressure, piping_class, material, line_number FROM qet_pid_equipment ORDER BY label");

QStringList expectedPipes()
{
	return {pipeUuid(1) + QStringLiteral(",101,150,EB,Raw water,Steel,120 m3/h,B01,tank,N1,V101,valve_gate,N1"),
			pipeUuid(2) + QStringLiteral(",101,150,EB,Raw water,Steel,120 m3/h,V101,valve_gate,N2,P101,pump,N1"),
			pipeUuid(3) + QStringLiteral(",102,100,EB,Raw water,Steel,120 m3/h,P101,pump,N2,,fitting_tee,N1"),
			pipeUuid(4) + QStringLiteral(",102,100,EB,Raw water,Steel,80 m3/h,,fitting_tee,N2,V102,valve_check,N1"),
			pipeUuid(5) + QStringLiteral(",103,50,EB,Raw water,Steel,40 m3/h,,fitting_tee,N3,V103,valve_ball,N1"),
			pipeUuid(6) + QStringLiteral(",,50,,,,,V103,valve_ball,N2,B02,tank_2,N1")};
}

	//The CSV of --query quotes a field that holds a comma
QStringList expectedLines()
{
	return {QStringLiteral("101,150,EB,Raw water,M01,A10,10,120 m3/h,\"B01, P101\",2,1"),
			QStringLiteral("102,100,EB,Raw water,M01,A10,10,120 m3/h / 80 m3/h,\"P101, V102\",2,1"),
			QStringLiteral("103,50,EB,Raw water,M01,A10,10,40 m3/h,\"fitting_tee, V103\",1,1"),
			QStringLiteral(",50,,,,,,,,1,1")};
}

QStringList expectedElements()
{
	return {QStringLiteral("101,B01,tank,equipment,end,150"),
			QStringLiteral("101,V101,valve_gate,valve,on_line,150"),
			QStringLiteral("101,P101,pump,equipment,end,150"),
			QStringLiteral("102,P101,pump,equipment,end,80"),
			QStringLiteral("102,,fitting_tee,pipe,on_line,100"),
			QStringLiteral("102,V102,valve_check,valve,end,100"),
			QStringLiteral("103,,fitting_tee,pipe,end,50"),
			QStringLiteral("103,V103,valve_ball,valve,end,50")};
}

	//The valves have what their pipes say; the pumps, the tanks and the
	//bubble (on a signal line only) nothing
QStringList expectedValves()
{
	return {QStringLiteral("B01,,,,,"),
			QStringLiteral("B02,,,,,"),
			QStringLiteral("FT 101,,,,,"),
			QStringLiteral("P101,,,,,"),
			QStringLiteral("V101,150,10,A10,M01,101"),
			QStringLiteral("V102,100,10,A10,M01,102"),
			QStringLiteral("V103,50,10,A10,M01,103")};
}

} // namespace

class tst_pidlinelist : public QObject
{
	Q_OBJECT

	QTemporaryDir m_dir;
	int m_run = 0;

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

	// The rows @p sql gives for @p file, without the project column, in order
	QStringList rowsOf(const QString &sql, const QString &file, const QStringList &set = {})
	{
		const Result r = run({QStringLiteral("--query"), sql, file}, set);
		if (r.code != 0) return {QStringLiteral("failed: ") + r.err.right(400)};
		QStringList rows = r.out.split(QLatin1Char('\n'), Qt::SkipEmptyParts).mid(1);
		for (QString &row : rows) row = row.section(QLatin1Char(','), 1).trimmed();
		return rows;
	}

	QString writeProject()
	{
		const QString in = m_dir.filePath(QStringLiteral("in.qet"));
		if (QFile::exists(in)) return in;
		QFile f(in);
		if (!f.open(QIODevice::WriteOnly)) return QString();
		f.write(project().toUtf8());
		return in;
	}

	void compareAll(const QString &file, const QStringList &set = {})
	{
		QCOMPARE(rowsOf(pipes_query, file, set), expectedPipes());
		QCOMPARE(rowsOf(lines_query, file, set), expectedLines());
		QCOMPARE(rowsOf(elements_query, file, set), expectedElements());
		QCOMPARE(rowsOf(valves_query, file, set), expectedValves());
	}

private slots:
	void initTestCase()
	{
		QVERIFY(m_dir.isValid());
		QVERIFY(QFile::exists(QStringLiteral(QET_TEST_BINARY_PATH)));
		QVERIFY(!writeProject().isEmpty());
		QETProject::setBackupEnabled(false);
	}

	// The columns of the views, in order: renaming or removing one fails
	// here. A column is only ever added (at the end).
	void theColumnsArePinned()
	{
		const QString pipes = QStringLiteral(
				"uuid,line_number,dn,od,fluid,fluid_name,material,material_name,piping_class,nominal_pressure,"
				"flow,line_kind,status,insulation_kind,insulation,from_uuid,from_label,from_type,from_nozzle,"
				"to_uuid,to_label,to_type,to_nozzle,folio_number,folio,folio_uuid");
		const QString lines = QStringLiteral(
				"line_number,dn,od,fluid,fluid_name,material,material_name,piping_class,nominal_pressure,"
				"flow,line_kind,status,insulation_kind,insulation,ends,end_uuids,pipes,folios");
		const QString ends = QStringLiteral("pipe_uuid,line_number,element_uuid,nozzle,dn");
		const QString elements = QStringLiteral("line_number,uuid,label,type,family,place,dn,folio_number,folio,position");
		QCOMPARE(PidLists::pipeColumns().join(QLatin1Char(',')), pipes);
		QCOMPARE(PidLists::lineColumns().join(QLatin1Char(',')), lines);
		QCOMPARE(PidLists::pipeEndColumns().join(QLatin1Char(',')), ends);
		QCOMPARE(PidLists::lineElementColumns().join(QLatin1Char(',')), elements);
		const QList<QPair<QString, QString>> views{
			{PidLists::pipesView(), pipes}, {PidLists::linesView(), lines},
			{PidLists::pipeEndsView(), ends}, {PidLists::lineElementsView(), elements},
			{PidLists::pipeDataView(), QStringLiteral("uuid,name,value")}};
		for (const auto &view : views) {
			const Result r = run({QStringLiteral("--query"),
								  QStringLiteral("SELECT * FROM %1 LIMIT 0").arg(view.first), writeProject()});
			QVERIFY2(r.code == 0, qPrintable(view.first + QLatin1Char(' ') + r.err.right(400)));
			QCOMPARE(r.out.section(QLatin1Char('\n'), 0, 0).trimmed(), QStringLiteral("project,") + view.second);
		}
	}

	// From the document alone, no folio built; then with the folios built
	void theListsFromAQet()
	{
		compareAll(writeProject());
		compareAll(writeProject(), {QStringLiteral("QET_EAGER_FOLIOS")});
	}

	// The same rows from a .qetz, read itself then opened as a project
	void theSameListsFromAQetz()
	{
		const QString file = m_dir.filePath(QStringLiteral("out.qetz"));
		const Result saved = run({QStringLiteral("--resave"), writeProject(), file});
		QVERIFY2(saved.code == 0, qPrintable(saved.err.right(400)));
		compareAll(file);
		compareAll(file, {QStringLiteral("QET_QUERY_OPEN_PROJECT")});
	}

	// Where the pipes end: the size of P101's N2 is its own; the signal line
	// has no end here
	void theEndsOfThePipes()
	{
		QCOMPARE(rowsOf(QStringLiteral("SELECT pipe_uuid, line_number, nozzle, dn FROM qet_pid_pipe_ends "
									   "WHERE element_uuid IN ('%1', '%2') ORDER BY pipe_uuid, nozzle")
							.arg(p101, v101), writeProject()),
				 QStringList({pipeUuid(1) + QStringLiteral(",101,N1,150"), pipeUuid(2) + QStringLiteral(",101,N1,150"),
							  pipeUuid(2) + QStringLiteral(",101,N2,150"), pipeUuid(3) + QStringLiteral(",102,N2,80")}));
	}

	// The lists of Project > Reports: the lines under their own column
	// names, those without a number last and called so; the pipes, then one
	// column per other datum
	void theReports()
	{
		QETProject project(writeProject());
		QCOMPARE(project.state(), QETProject::Ok);

		const ProjectReports::Report lines = ProjectReports::report(QStringLiteral("pid_lines"));
			//with the direction of flow since the step 9f-ter (tst_pidlineflow):
			//the same columns first
		QCOMPARE(lines.source, PidLists::lineFlowView());
		const ProjectReports::Table line_table = ProjectReports::read(&project, lines);
		QVERIFY2(line_table.error.isEmpty(), qPrintable(line_table.error));
		QCOMPARE(line_table.headers, PidLists::lineFlowColumns());
		QCOMPARE(line_table.headers.mid(0, PidLists::lineColumns().size()), PidLists::lineColumns());
		QCOMPARE(line_table.rows.size(), 4);
		QCOMPARE(line_table.rows.at(0).at(0), QStringLiteral("101"));
		QCOMPARE(line_table.rows.at(3).at(0), QStringLiteral("(no number)"));
		const int ends = int(line_table.headers.indexOf(QStringLiteral("ends")));
		QCOMPARE(line_table.rows.at(1).at(ends), QStringLiteral("P101, V102"));
		const int end_uuids = int(line_table.headers.indexOf(QStringLiteral("end_uuids")));
		QCOMPARE(line_table.rows.at(1).at(end_uuids), p101 + QStringLiteral(", ") + v102);

		const ProjectReports::Table elements = ProjectReports::read(
				&project, ProjectReports::report(QStringLiteral("pid_line_elements")));
		QVERIFY2(elements.error.isEmpty(), qPrintable(elements.error));
		QCOMPARE(elements.rows.size(), 8);
			//on the line first, then its ends
		const int place = int(elements.headers.indexOf(QStringLiteral("place")));
		QCOMPARE(elements.rows.at(0).at(place), QStringLiteral("on_line"));

		const ProjectReports::Report pipes = ProjectReports::report(QStringLiteral("pid_pipes"));
		QCOMPARE(pipes.pivot, PidLists::pipeDataView());
		const ProjectReports::Table pipe_table = ProjectReports::read(&project, pipes);
		QVERIFY2(pipe_table.error.isEmpty(), qPrintable(pipe_table.error));
		QCOMPARE(pipe_table.rows.size(), 6);
		QCOMPARE(pipe_table.headers.last(), QStringLiteral("pid_spool"));
		QCOMPARE(pipe_table.rows.at(0).at(0), pipeUuid(1));
		QCOMPARE(pipe_table.rows.at(0).last(), QStringLiteral("S1"));
		QCOMPARE(pipe_table.rows.at(1).last(), QString());
	}
};

QET_APP_TEST_MAIN(tst_pidlinelist)
#include "tst_pidlinelist.moc"

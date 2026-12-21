// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "autobreakconductor.h"
#include "conductorautonumerotation.h"
#include "conductorproperties.h"
#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "elementsmover.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidfreeend.h"
#include "signalmark.h"
#include "wirehops.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "utils/conductorcreator.h"

#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QGraphicsSceneHoverEvent>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QTemporaryDir>

// The medium a conductor carries: electrical, as every conductor was, or a
// pipe, a signal, a drive, with the words of the terminals. A conductor
// takes it from the terminal it starts from, keeps it whatever properties
// are applied to it afterwards, and saves it only when it is not
// electrical; opening a file keeps what the file says.
class tst_conductormedium : public QObject
{
	Q_OBJECT

		// A symbol 40 x 40 with two terminals N1 (west) and N2 (east), both
		// with the medium @p medium ("" for none)
	static QDomElement definition(QDomDocument &doc, const QString &uuid,
				      const QString &medium)
	{
		const QString attr = medium.isEmpty()
				? QString()
				: QStringLiteral(" medium=\"%1\"").arg(medium);
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"%2/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"%2/>"
			"</description></definition>").arg(uuid, attr));
		return doc.documentElement();
	}

		// A tee: nozzles N1 (west), N2 (east) on the run, N3 (south) the branch
	static QDomElement teeDefinition(QDomDocument &doc)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{73333333-3333-3333-3333-333333333333}\"/>"
			"<names><name lang=\"en\">Tee</name></names><description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\" medium=\"pipe\"/>"
			"<terminal name=\"N3\" x=\"0\" y=\"10\" orientation=\"s\" type=\"Generic\" medium=\"pipe\"/>"
			"</description></definition>"));
		return doc.documentElement();
	}

		// An angle valve: nozzles N1 (south) and N2 (west), none facing the other
	static QDomElement angleDefinition(QDomDocument &doc)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{75555555-5555-5555-5555-555555555555}\"/>"
			"<names><name lang=\"en\">Angle</name></names><description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"0\" y2=\"10\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"0\" y=\"10\" orientation=\"s\" type=\"Generic\" medium=\"pipe\"/>"
			"<terminal name=\"N2\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
			"</description></definition>"));
		return doc.documentElement();
	}

		// A symbol with a single nozzle N1 (west), as a vent or an arrow
	static QDomElement endDefinition(QDomDocument &doc)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{76666666-6666-6666-6666-666666666666}\"/>"
			"<names><name lang=\"en\">End</name></names><description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"0\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
			"</description></definition>"));
		return doc.documentElement();
	}

	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_electrical, m_pipe, m_tee, m_signal, m_angle, m_end;
	qreal m_next_y = 0;

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/cmedium"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/cmedium/") + file, &m_project);
	}

	Element *place(const ElementsLocation &location, const QPointF &pos)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		m_folio->addItem(element);
		element->setPos(pos);
		return element;
	}

		// Two symbols side by side on a row of their own; the east terminal
		// of the first, then the west terminal of the second
	QPair<Terminal *, Terminal *> pair(const ElementsLocation &first,
					   const ElementsLocation &second)
	{
		m_next_y += 100;
		Element *a = place(first, QPointF(0, m_next_y));
		Element *b = place(second, QPointF(200, m_next_y));
		if (!a || !b) return {};
		return {a->terminals().at(1), b->terminals().at(0)};
	}

		// The real binary's --resave from @p in to @p out, in a sandbox of
		// its own (so a running QElectroTech cannot answer instead)
	static bool resave(const QTemporaryDir &dir, const QString &in, const QString &out)
	{
		const QString home = dir.filePath(QStringLiteral("home"));
		QDir().mkpath(home);
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
		env.insert(QStringLiteral("HOME"), home);
		env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/config"));
		env.insert(QStringLiteral("XDG_DATA_HOME"), home + QStringLiteral("/data"));
		QProcess proc;
		proc.setProcessEnvironment(env);
		proc.start(QStringLiteral(QET_TEST_BINARY_PATH), {QStringLiteral("--resave"), in, out});
		return proc.waitForFinished(120000) && proc.exitCode() == 0 && QFile::exists(out);
	}

		// A conductor drawn from @p from to @p to, on the folio
	Conductor *draw(Terminal *from, Terminal *to)
	{
		auto *conductor = new Conductor(from, to);
		m_folio->addItem(conductor);
		return conductor;
	}

	private slots:
		void initTestCase()
		{
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("cmedium"), NamesList());
			QDomDocument a, b, c, d, e, f;
			m_electrical = add("electrical.elmt",
					   definition(a, "71111111-1111-1111-1111-111111111111", ""));
			m_pipe = add("pipe.elmt",
				     definition(b, "72222222-2222-2222-2222-222222222222", "pipe"));
			m_tee = add("tee.elmt", teeDefinition(c));
			m_signal = add("signal.elmt",
				       definition(d, "74444444-4444-4444-4444-444444444444", "signal"));
			m_angle = add("angle.elmt", angleDefinition(e));
			m_end = add("end.elmt", endDefinition(f));
			QVERIFY(m_electrical.exist() && m_pipe.exist() && m_tee.exist() && m_signal.exist()
				&& m_angle.exist() && m_end.exist());
			m_folio = m_project.addNewDiagram();
		}

			// ---- the properties ----
		void thePropertiesWriteTheMediumOnlyWhenNotElectrical()
		{
			QDomDocument doc;
			ConductorProperties electrical;
			QDomElement e = doc.createElement(QStringLiteral("conductor"));
			electrical.toXml(e);
			QVERIFY(!e.hasAttribute(QStringLiteral("medium")));

			ConductorProperties pipe;
			pipe.m_medium = TerminalData::Pipe;
			QDomElement p = doc.createElement(QStringLiteral("conductor"));
			pipe.toXml(p);
			QCOMPARE(p.attribute(QStringLiteral("medium")), QStringLiteral("pipe"));

				// read back
			ConductorProperties in;
			in.fromXml(p);
			QCOMPARE(in.m_medium, TerminalData::Pipe);
				// a word this version does not know: electrical, said in the log
			p.setAttribute(QStringLiteral("medium"), QStringLiteral("steam"));
			QTest::ignoreMessage(QtWarningMsg, "Unknown medium \"steam\", read as electrical");
			in.fromXml(p);
			QCOMPARE(in.m_medium, TerminalData::Electrical);
				// the word electrical, and no word at all, are read silently
			QTest::failOnWarning(QRegularExpression(QStringLiteral("Unknown medium")));
			p.setAttribute(QStringLiteral("medium"), QStringLiteral("electrical"));
			in.fromXml(p);
			QCOMPARE(in.m_medium, TerminalData::Electrical);
			p.removeAttribute(QStringLiteral("medium"));
			in.fromXml(p);
			QCOMPARE(in.m_medium, TerminalData::Electrical);
				// the medium makes two sets of properties differ
			QVERIFY(pipe != electrical);
		}

			// ---- a new conductor ----
		void aConductorTakesTheMediumOfTheTerminalItStartsFrom_data()
		{
			QTest::addColumn<bool>("from_pipe");
			QTest::addColumn<bool>("to_pipe");
			QTest::addColumn<int>("expected");
			QTest::newRow("two electrical terminals") << false << false << int(TerminalData::Electrical);
			QTest::newRow("two nozzles")              << true  << true  << int(TerminalData::Pipe);
			QTest::newRow("from a nozzle")            << true  << false << int(TerminalData::Pipe);
			QTest::newRow("from an electrical one")   << false << true  << int(TerminalData::Electrical);
		}

		void aConductorTakesTheMediumOfTheTerminalItStartsFrom()
		{
			QFETCH(bool, from_pipe);
			QFETCH(bool, to_pipe);
			QFETCH(int, expected);
			const auto ends = pair(from_pipe ? m_pipe : m_electrical,
					       to_pipe ? m_pipe : m_electrical);
			QVERIFY(ends.first && ends.second);
			Conductor *conductor = draw(ends.first, ends.second);
			QCOMPARE(int(conductor->medium()), expected);
		}

			// The defaults of the folio, or the properties of any other
			// wire, never change the medium; setMedium() does
		void otherPropertiesKeepTheMedium()
		{
			const auto ends = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(ends.first, ends.second);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);

			ConductorProperties others = m_folio->defaultConductorProperties;
			others.color = Qt::blue;
			QCOMPARE(others.m_medium, TerminalData::Electrical);
			pipe->setProperties(others);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QCOMPARE(pipe->properties().color, QColor(Qt::blue));

			pipe->setMedium(TerminalData::Signal);
			QCOMPARE(pipe->medium(), TerminalData::Signal);
			QCOMPARE(pipe->properties().m_medium, TerminalData::Signal);
		}

			// ---- the file ----
			// Saved and read back with its medium; a conductor saved without
			// one is electrical, even between two nozzles: opening a file
			// changes nothing
		void theFileSaysTheMedium()
		{
			const auto ends = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(ends.first, ends.second);
			QHash<Terminal *, int> ids;
			QDomDocument doc;
			QDomElement saved = pipe->toXml(doc, ids, {});
			QCOMPARE(saved.attribute(QStringLiteral("medium")), QStringLiteral("pipe"));

				// read again onto a conductor between the same nozzles
			m_folio->removeItem(pipe);
			delete pipe;
			auto *again = new Conductor(ends.first, ends.second);
			again->fromXml(saved);
			QCOMPARE(again->medium(), TerminalData::Pipe);
			delete again;

				// a wire of before, between two nozzles: stays a wire
			saved.removeAttribute(QStringLiteral("medium"));
			auto *old = new Conductor(ends.first, ends.second);
			QCOMPARE(old->medium(), TerminalData::Pipe);
			old->fromXml(saved);
			QCOMPARE(old->medium(), TerminalData::Electrical);
			delete old;
		}

			// ---- the potential ----
			// A pipe has no potential: the pipes of a tee share nothing.
			// (Two pipes on one nozzle can no longer be drawn, see
			// aNozzleTakesOnePipe(), but a file may still hold them.)
		void pipesHaveNoPotential()
		{
			m_next_y += 100;
			Element *a = place(m_pipe, QPointF(0, m_next_y));
			Element *b = place(m_pipe, QPointF(200, m_next_y));
			Element *c = place(m_pipe, QPointF(400, m_next_y));
			QVERIFY(a && b && c);
				// a tee on the west nozzle of b
			Conductor *one = draw(a->terminals().at(1), b->terminals().at(0));
			Conductor *two = draw(b->terminals().at(0), c->terminals().at(0));
			QCOMPARE(one->medium(), TerminalData::Pipe);
			QCOMPARE(two->medium(), TerminalData::Pipe);
			QVERIFY(one->relatedPotentialConductors().isEmpty());
			QVERIFY(one->relatedPotentialConductors(true).isEmpty());
			QVERIFY(two->relatedPotentialConductors().isEmpty());
			QVERIFY(one->functionSeparatedConductors().isEmpty());
		}

			// The potential of a wire never goes through a pipe, even one on
			// the same terminal; it still goes from wire to wire as before
		void aPotentialNeverGoesThroughAPipe()
		{
			m_next_y += 100;
			Element *e1 = place(m_electrical, QPointF(0, m_next_y));
			Element *e2 = place(m_electrical, QPointF(200, m_next_y));
			Element *e3 = place(m_electrical, QPointF(400, m_next_y));
			Element *p = place(m_pipe, QPointF(600, m_next_y));
			Element *e4 = place(m_electrical, QPointF(800, m_next_y));
			QVERIFY(e1 && e2 && e3 && p && e4);
			Terminal *hub = e2->terminals().at(0);
				// two wires meet on hub, a pipe drawn from a nozzle ends there
				// too, and a fourth wire goes on from the far nozzle
			Conductor *w1 = draw(e1->terminals().at(1), hub);
			Conductor *w2 = draw(hub, e3->terminals().at(0));
			Conductor *pipe = draw(p->terminals().at(0), hub);
			Conductor *w3 = draw(e4->terminals().at(0), p->terminals().at(0));
			QCOMPARE(w1->medium(), TerminalData::Electrical);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QCOMPARE(w3->medium(), TerminalData::Electrical);

			QCOMPARE(w1->relatedPotentialConductors(true), QSet<Conductor *>{w2});
			QCOMPARE(w2->relatedPotentialConductors(true), QSet<Conductor *>{w1});
			QVERIFY(w3->relatedPotentialConductors(true).isEmpty());
			QVERIFY(pipe->relatedPotentialConductors(true).isEmpty());

				// the project database follows the potential the same way
			projectDataBase *db = m_project.dataBase();
			db->updateDB();
			const auto of_w1 = db->potentialWires(w1->uuid());
			QVERIFY(of_w1.has_value());
			QCOMPARE(*of_w1, (QSet<QUuid>{w1->uuid(), w2->uuid()}));
			const auto of_pipe = db->potentialWires(pipe->uuid());
			QVERIFY(of_pipe.has_value());
			QCOMPARE(*of_pipe, QSet<QUuid>{pipe->uuid()});
			const auto of_w3 = db->potentialWires(w3->uuid());
			QVERIFY(of_w3.has_value());
			QCOMPARE(*of_w3, QSet<QUuid>{w3->uuid()});
		}

			// ---- what is only for wires ----
			// Properties with every wire field set
		static ConductorProperties wireFields()
		{
			ConductorProperties p;
			p.type = ConductorProperties::Single;
			p.m_definition_mark = true;
			p.m_cable = QStringLiteral("W1:bn");
			p.m_cable_uuid = QUuid::createUuid();
			p.m_cable_slot = 2;
			p.m_wire_color = QStringLiteral("BN");
			p.m_wire_section = QStringLiteral("1.5");
			p.m_conductor_type = QStringLiteral("H07V-K");
			p.m_potential_type = QStringLiteral("L1");
			p.m_tension_protocol = QStringLiteral("400V");
			p.m_bus = QStringLiteral("L1");
			p.m_function = QStringLiteral("power");
			p.m_bicolor = true;
				// and fields a pipe uses too
			p.color = Qt::blue;
			p.text = QStringLiteral("W01");
			p.cond_size = 2;
			return p;
		}

		static void checkNoWireFields(const ConductorProperties &p)
		{
			QCOMPARE(p.type, ConductorProperties::Multi);
			QVERIFY(!p.m_definition_mark);
			QVERIFY(p.m_cable.isEmpty());
			QVERIFY(p.m_cable_uuid.isNull());
			QCOMPARE(p.m_cable_slot, -1);
			QVERIFY(p.m_wire_color.isEmpty());
			QVERIFY(p.m_wire_section.isEmpty());
			QVERIFY(p.m_conductor_type.isEmpty());
			QVERIFY(p.m_potential_type.isEmpty());
			QVERIFY(p.m_tension_protocol.isEmpty());
			QVERIFY(p.m_bus.isEmpty());
			QVERIFY(p.m_function.isEmpty());
			QVERIFY(!p.m_bicolor);
		}

			// A pipe given the properties of a wire keeps only what a pipe
			// uses; a wire keeps them all, as before
		void aPipeTakesNoneOfTheWireFields()
		{
			const auto nozzles = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(nozzles.first, nozzles.second);
			pipe->setProperties(wireFields());
			checkNoWireFields(pipe->properties());
			QCOMPARE(pipe->properties().color, QColor(Qt::blue));
				//Its text is its designation, which the model of the lines
				//makes: none in this project (step 7b)
			QVERIFY(pipe->properties().text.isEmpty());
			QCOMPARE(pipe->properties().cond_size, 2.0);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);

			const auto wires = pair(m_electrical, m_electrical);
			Conductor *wire = draw(wires.first, wires.second);
			wire->setProperties(wireFields());
			QCOMPARE(wire->properties().type, ConductorProperties::Single);
			QCOMPARE(wire->properties().m_wire_color, QStringLiteral("BN"));
			QCOMPARE(wire->properties().m_cable, QStringLiteral("W1:bn"));
			QVERIFY(wire->properties().m_definition_mark);

				// a wire turned into a pipe loses them
			wire->setMedium(TerminalData::Pipe);
			checkNoWireFields(wire->properties());
				//and its wire number: its text is now its designation
			QVERIFY(wire->properties().text.isEmpty());
		}

			// A cable is made of wires: a pipe or a signal line is never one
			// of its cores
		void aPipeIsNoCoreOfACable()
		{
			const auto nozzles = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(nozzles.first, nozzles.second);
			const QUuid cable = QUuid::createUuid();
			pipe->setCableReference(QStringLiteral("W2:bk"), cable, 1);
			QVERIFY(pipe->properties().m_cable_uuid.isNull());
			QVERIFY(pipe->properties().m_cable.isEmpty());

			const auto ends = pair(m_signal, m_signal);
			Conductor *line = draw(ends.first, ends.second);
			QCOMPARE(line->medium(), TerminalData::Signal);
			line->setCableReference(QStringLiteral("W2:bk"), cable, 1);
			QVERIFY(line->properties().m_cable_uuid.isNull());
			QVERIFY(line->properties().m_cable.isEmpty());

			const auto wires = pair(m_electrical, m_electrical);
			Conductor *wire = draw(wires.first, wires.second);
			wire->setCableReference(QStringLiteral("W2:bk"), cable, 1);
			QCOMPARE(wire->properties().m_cable_uuid, cable);
		}

			// ---- one pipe per nozzle ----
			// A nozzle takes one pipe, whatever the wiring rules; an
			// electrical terminal still takes as many wires as before
		void aNozzleTakesOnePipe()
		{
			m_next_y += 100;
			Element *a = place(m_pipe, QPointF(0, m_next_y));
			Element *b = place(m_pipe, QPointF(200, m_next_y));
			Element *c = place(m_pipe, QPointF(400, m_next_y));
			QVERIFY(a && b && c);
			Terminal *nozzle = b->terminals().at(0);
			QCOMPARE(nozzle->wireLimit(), 1);
			QVERIFY(nozzle->hasRoomForWire());
			QVERIFY(a->terminals().at(1)->canBeLinkedTo(nozzle));
			draw(a->terminals().at(1), nozzle);
			QVERIFY(!nozzle->hasRoomForWire());
			QVERIFY(!c->terminals().at(0)->canBeLinkedTo(nozzle));
			QVERIFY(!nozzle->canBeLinkedTo(c->terminals().at(0)));
				// nor is it wired automatically
			for (const auto &pair : c->AlignedFreeTerminals())
				QVERIFY(pair.second != nozzle);

			m_next_y += 100;
			Element *e1 = place(m_electrical, QPointF(0, m_next_y));
			Element *e2 = place(m_electrical, QPointF(200, m_next_y));
			Element *e3 = place(m_electrical, QPointF(400, m_next_y));
			QVERIFY(e1 && e2 && e3);
			Terminal *wire_end = e2->terminals().at(0);
			QCOMPARE(wire_end->wireLimit(), 0);
			draw(e1->terminals().at(1), wire_end);
			QVERIFY(wire_end->hasRoomForWire());
			QVERIFY(e3->terminals().at(0)->canBeLinkedTo(wire_end));
		}

			// A tee dropped on a pipe takes the pipe through its run, N1 then
			// N2, never through its branch N3, even when the far end of the
			// pipe lies nearer to N3 (further down than to the right)
		void aTeeDroppedOnAPipeKeepsItsBranchFree()
		{
			m_next_y += 200;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(200, y + 300));
			QVERIFY(a && b);
				// from a's east nozzle to b's west one: along y, down, along
			Conductor *pipe = draw(a->terminals().at(1), b->terminals().at(0));
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			ConductorProperties data = pipe->properties();
			data.m_pipe.fluid = QStringLiteral("W01");
			data.m_pipe.nominal = PipeDiameter::nominal(80);
			data.m_pipe.line_number = QStringLiteral("L1");
			pipe->setProperties(data);

			Element *tee = place(m_tee, QPointF(50, y));
			QVERIFY(tee);
			Terminal *n1 = nullptr, *n2 = nullptr, *n3 = nullptr;
			for (Terminal *t : tee->terminals()) {
				if (t->name() == QLatin1String("N1")) n1 = t;
				if (t->name() == QLatin1String("N2")) n2 = t;
				if (t->name() == QLatin1String("N3")) n3 = t;
			}
			QVERIFY(n1 && n2 && n3);

			const bool was = m_project.autoBreakConductor();
			m_project.setAutoBreakConductor(true);
			QList<Conductor *> handled;
			QSet<Terminal *> used;
			auto *undo = new QUndoCommand();
			autoBreakConductors(m_folio, tee, undo, handled, used);
			m_folio->undoStack().push(undo);
			m_project.setAutoBreakConductor(was);

			QCOMPARE(n1->conductors().size(), 1);
			QCOMPARE(n2->conductors().size(), 1);
			QCOMPARE(n3->conductors().size(), 0);
			QCOMPARE(n1->conductors().first()->medium(), TerminalData::Pipe);
			QCOMPARE(n2->conductors().first()->medium(), TerminalData::Pipe);

				// the two halves are the same line: they keep its data
			QVERIFY(n1->conductors().first()->properties().m_pipe == data.m_pipe);
			QVERIFY(n2->conductors().first()->properties().m_pipe == data.m_pipe);

				// and undoing brings the pipe back whole
			m_folio->undoStack().undo();
			QVERIFY(n1->conductors().isEmpty() && n2->conductors().isEmpty());
			QCOMPARE(a->terminals().at(1)->conductors().size(), 1);
			QVERIFY(a->terminals().at(1)->conductors().first()->properties().m_pipe == data.m_pipe);
		}

			// A pipe without a DN takes the one given to the symbol dropped on
			// it, a pipe with a DN keeps its own (above)
		void aSymbolDroppedOnAnEmptyPipeGivesItsDiameter()
		{
			m_next_y += 600;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(200, y + 300));
			QVERIFY(a && b);
			Conductor *pipe = draw(a->terminals().at(1), b->terminals().at(0));
			QVERIFY(!pipe->properties().m_pipe.hasSize());

			Element *tee = place(m_tee, QPointF(50, y));
			QVERIFY(tee);
			tee->setNozzleDiameters({{QStringLiteral("N1"), PipeDiameter::nominal(65)}});
			Terminal *n1 = nullptr;
			for (Terminal *t : tee->terminals()) {
				if (t->name() == QLatin1String("N1")) n1 = t;
			}
			QVERIFY(n1);

			const bool was = m_project.autoBreakConductor();
			m_project.setAutoBreakConductor(true);
			QList<Conductor *> handled;
			QSet<Terminal *> used;
			auto *undo = new QUndoCommand();
			autoBreakConductors(m_folio, tee, undo, handled, used);
			m_folio->undoStack().push(undo);
			m_project.setAutoBreakConductor(was);

			QCOMPARE(n1->conductors().size(), 1);
			QCOMPARE(n1->conductors().first()->properties().m_pipe.nominal, PipeDiameter::nominal(65));

				// undone, the pipe is back without a DN
			m_folio->undoStack().undo();
			QVERIFY(!a->terminals().at(1)->conductors().first()->properties().m_pipe.hasSize());
		}

			// ---- a pipe is always broken (5l-1y) ----
			// A symbol dropped on a pipe breaks it even when the project's
			// switch is off: the two halves keep the data of the line
		void aPipeIsBrokenWhateverTheSwitch()
		{
			m_next_y += 600;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(200, y));
			QVERIFY(a && b);
			Conductor *pipe = draw(a->terminals().at(1), b->terminals().at(0));
			ConductorProperties data = pipe->properties();
			data.m_pipe.fluid = QStringLiteral("W01");
			data.m_pipe.nominal = PipeDiameter::nominal(80);
			pipe->setProperties(data);

			Element *valve = place(m_pipe, QPointF(100, y));
			QVERIFY(valve);
			const bool was = m_project.autoBreakConductor();
			m_project.setAutoBreakConductor(false);
			QList<Conductor *> handled;
			QSet<Terminal *> used;
			auto *undo = new QUndoCommand();
			autoBreakConductors(m_folio, valve, undo, handled, used);
			m_folio->undoStack().push(undo);
			m_project.setAutoBreakConductor(was);

			for (Terminal *nozzle : valve->terminals()) {
				QCOMPARE(nozzle->conductors().size(), 1);
				QVERIFY(nozzle->conductors().first()->properties().m_pipe == data.m_pipe);
			}

			m_folio->undoStack().undo();
			QVERIFY(valve->terminals().at(0)->conductors().isEmpty());
			QCOMPARE(a->terminals().at(1)->conductors().size(), 1);
		}

			// A wire follows the switch, as always: left whole when it is
			// off, broken when it is on
		void aWireFollowsTheSwitch()
		{
			for (const bool on : {false, true}) {
				m_next_y += 200;
				const qreal y = m_next_y;
				Element *a = place(m_electrical, QPointF(0, y));
				Element *b = place(m_electrical, QPointF(200, y));
				QVERIFY(a && b);
				draw(a->terminals().at(1), b->terminals().at(0));
				Element *middle = place(m_electrical, QPointF(100, y));
				QVERIFY(middle);

				const bool was = m_project.autoBreakConductor();
				m_project.setAutoBreakConductor(on);
				QList<Conductor *> handled;
				QSet<Terminal *> used;
				auto *undo = new QUndoCommand();
				autoBreakConductors(m_folio, middle, undo, handled, used);
				m_folio->undoStack().push(undo);
				m_project.setAutoBreakConductor(was);

				QCOMPARE(middle->terminals().at(0)->conductors().size(), on ? 1 : 0);
				QCOMPARE(middle->terminals().at(1)->conductors().size(), on ? 1 : 0);
			}
		}

			// ---- the route kept when a symbol breaks a line (7c) ----
			// A line from a's east terminal to b's west one, 300 lower, its
			// riser moved by hand to x = @p riser_x (a new line bends half
			// way, at x = 100); with @p jog, a step down of 40 at x = 60
			// before the riser, which no new route makes
		Conductor *lineWithRiser(const ElementsLocation &kind, qreal riser_x,
					 Element **a, Element **b, bool jog = false)
		{
			m_next_y += 600;
			const qreal y = m_next_y;
			*a = place(kind, QPointF(0, y));
			*b = place(kind, QPointF(200, y + 300));
			if (!*a || !*b) return nullptr;
			Conductor *line = draw((*a)->terminals().at(1), (*b)->terminals().at(0));
			const QPointF from = (*a)->terminals().at(1)->dockConductor();
			const QPointF to = (*b)->terminals().at(0)->dockConductor();
			QList<QPointF> points{from};
			if (jog) {
				points << QPointF(60, from.y()) << QPointF(60, from.y() + 40);
			}
			points << QPointF(riser_x, points.constLast().y()) << QPointF(riser_x, to.y()) << to;
			if (!line->setPathPoints(points)) {
				return nullptr;
			}
			return line;
		}

			// The route of @p conductor on the folio, from its terminal1
		static QList<QPointF> routeOf(const Conductor *conductor)
		{
			QList<QPointF> points;
			const QPainterPath path = conductor->path();
			for (int i = 0 ; i < path.elementCount() ; ++i) {
				const QPainterPath::Element &e = path.elementAt(i);
				points << conductor->mapToScene(QPointF(e.x, e.y));
			}
			return PidFreeEnd::cleaned(points);
		}

			// @p element broken into the lines under it, in one undo step
		void breakUnder(Element *element, bool all_media)
		{
			const bool was = m_project.autoBreakConductor();
			m_project.setAutoBreakConductor(all_media);
			QList<Conductor *> handled;
			QSet<Terminal *> used;
			auto *undo = new QUndoCommand();
			autoBreakConductors(m_folio, element, undo, handled, used);
			m_folio->undoStack().push(undo);
			m_project.setAutoBreakConductor(was);
		}

			// A valve dropped on the first run of a pipe: the piece from the
			// far end keeps the riser moved by hand, through undo and redo
		void aPipeBrokenKeepsTheRouteMovedByHand()
		{
			Element *a = nullptr, *b = nullptr;
			QVERIFY(lineWithRiser(m_pipe, 150, &a, &b));
			const qreal y = a->pos().y();
			Element *valve = place(m_pipe, QPointF(50, y));
			QVERIFY(valve);
			breakUnder(valve, false);

			Terminal *n2 = valve->terminals().at(1);
			QCOMPARE(n2->conductors().size(), 1);
			const QList<QPointF> expected{b->terminals().at(0)->dockConductor(),
						      QPointF(150, y + 300), QPointF(150, y),
						      n2->dockConductor()};
			QCOMPARE(routeOf(n2->conductors().first()), expected);
			QCOMPARE(routeOf(valve->terminals().at(0)->conductors().first()),
				 (QList<QPointF>{a->terminals().at(1)->dockConductor(),
						 valve->terminals().at(0)->dockConductor()}));

			m_folio->undoStack().undo();
			m_folio->undoStack().redo();
			QCOMPARE(routeOf(n2->conductors().first()), expected);
		}

			// The case of the 7m trial: a valve turned upright on the riser
			// of a pipe, which neither piece moves
		void aValveOnTheRiserKeepsItInPlace()
		{
			Element *a = nullptr, *b = nullptr;
			QVERIFY(lineWithRiser(m_pipe, 150, &a, &b, true));
			const qreal y = a->pos().y();
			Element *valve = place(m_pipe, QPointF(150, y + 150));
			QVERIFY(valve);
			valve->setRotation(90);
			Terminal *up = nullptr, *down = nullptr;
			for (Terminal *t : valve->terminals()) {
				if (t->orientation() == Qet::North) up = t;
				if (t->orientation() == Qet::South) down = t;
			}
			QVERIFY(up && down);
			breakUnder(valve, false);

			QCOMPARE(up->conductors().size(), 1);
			QCOMPARE(down->conductors().size(), 1);
			QCOMPARE(routeOf(up->conductors().first()),
				 (QList<QPointF>{a->terminals().at(1)->dockConductor(), QPointF(60, y),
						 QPointF(60, y + 40), QPointF(150, y + 40), up->dockConductor()}));
			QCOMPARE(routeOf(down->conductors().first()),
				 (QList<QPointF>{b->terminals().at(0)->dockConductor(), QPointF(150, y + 300),
						 down->dockConductor()}));
		}

			// A riser half a grid off the valve (a line brought there by the
			// magnet) is moved onto its nozzles, its runs kept
		void aRiserOffTheGridIsMovedOntoTheValve()
		{
			Element *a = nullptr, *b = nullptr;
			QVERIFY(lineWithRiser(m_pipe, 155, &a, &b, true));
			const qreal y = a->pos().y();
			Element *valve = place(m_pipe, QPointF(150, y + 150));
			QVERIFY(valve);
			valve->setRotation(90);
			Terminal *up = nullptr;
			for (Terminal *t : valve->terminals()) {
				if (t->orientation() == Qet::North) up = t;
			}
			QVERIFY(up);
			breakUnder(valve, false);

			QCOMPARE(up->conductors().size(), 1);
			QCOMPARE(routeOf(up->conductors().first()),
				 (QList<QPointF>{a->terminals().at(1)->dockConductor(), QPointF(60, y),
						 QPointF(60, y + 40), QPointF(150, y + 40), up->dockConductor()}));
		}

			// A signal line broken (the switch on) keeps its route too; a
			// wire takes a new one, as before
		void aSignalLineKeepsItsRouteAWireDoesNot()
		{
			Element *a = nullptr, *b = nullptr;
			QVERIFY(lineWithRiser(m_signal, 150, &a, &b));
			Element *middle = place(m_signal, QPointF(50, a->pos().y()));
			QVERIFY(middle);
			breakUnder(middle, true);
			Terminal *n2 = middle->terminals().at(1);
			QCOMPARE(n2->conductors().size(), 1);
			QCOMPARE(n2->conductors().first()->medium(), TerminalData::Signal);
			QVERIFY(routeOf(n2->conductors().first()).contains(QPointF(150, a->pos().y())));

			QVERIFY(lineWithRiser(m_electrical, 150, &a, &b));
			middle = place(m_electrical, QPointF(50, a->pos().y()));
			QVERIFY(middle);
			breakUnder(middle, true);
			n2 = middle->terminals().at(1);
			QCOMPARE(n2->conductors().size(), 1);
			QVERIFY(!routeOf(n2->conductors().first()).contains(QPointF(150, a->pos().y())));
		}

			// ---- a symbol dropped on a line which goes round (10-b-bis) ----
			// The nozzle of @p element which faces @p way on the folio
		static Terminal *facing(Element *element, Qet::Orientation way)
		{
			for (Terminal *t : element->terminals()) {
				if (t->orientation() == way) return t;
			}
			return nullptr;
		}

			// A pipe L1 in a U over what stands between its ends, as the
			// line from a heat exchanger to the top of a tank: from a's
			// east nozzle along to x = 100, up 300, along to x = 300, down
			// into the nozzle on top of b, which faces up. Both ends lie
			// below most of the line, and b beside it
		Conductor *lineInAU(Element **a, Element **b)
		{
			m_next_y += 900;
			const qreal y = m_next_y;
			*a = place(m_pipe, QPointF(0, y));
			*b = place(m_pipe, QPointF(300, y - 100));
			if (!*a || !*b) return nullptr;
			(*b)->setRotation(90);
			Terminal *top = facing(*b, Qet::North);
			if (!top) return nullptr;
			Conductor *line = draw((*a)->terminals().at(1), top);
			ConductorProperties data = line->properties();
			data.m_pipe.line_number = QStringLiteral("L1");
			line->setProperties(data);
			const QPointF from = (*a)->terminals().at(1)->dockConductor();
			if (!line->setPathPoints({from, QPointF(100, y), QPointF(100, y - 300),
						  QPointF(300, y - 300), top->dockConductor()})) {
				return nullptr;
			}
			return line;
		}

			//Two terminals facing each other, closer than both stubs (#2201), or
			//their docks past one another: no line goes out and back, and the
			//route shown while a signal line is drawn is the one it takes
		void aShortLineGoesStraightWhateverItsMedium_data()
		{
			QTest::addColumn<QString>("medium");
			QTest::addColumn<int>("gap");
			QTest::newRow("wire") << QString() << 10;
			QTest::newRow("signal") << QStringLiteral("signal") << 10;
			QTest::newRow("pipe") << QStringLiteral("pipe") << 10;
			QTest::newRow("wire, docks past one another") << QString() << -10;
			QTest::newRow("signal, docks past one another") << QStringLiteral("signal") << -10;
		}

		void aShortLineGoesStraightWhateverItsMedium()
		{
			QFETCH(QString, medium);
			QFETCH(int, gap);
			const ElementsLocation &symbol = medium.isEmpty() ? m_electrical
					: medium == QLatin1String("pipe") ? m_pipe : m_signal;
			m_next_y += 100;
			Element *a = place(symbol, QPointF(0, m_next_y));
			Element *b = place(symbol, QPointF(20 + gap, m_next_y));
			QVERIFY(a && b);
			Terminal *from = a->terminals().at(1);
			Terminal *to = b->terminals().at(0);
			const QPointF start = from->dockConductor();
			const QPointF end = to->dockConductor();
			QCOMPARE(end - start, QPointF(gap, 0));

			const auto isStraight = [&](const QList<QPointF> &points) {
				if (points.size() < 2 || points.first() != start || points.last() != end) return false;
				for (int i = 1 ; i < points.size() ; ++i) {
					const QPointF step = points.at(i) - points.at(i - 1);
					if (step.y() != 0 || step.x() * gap <= 0) return false;
				}
				return true;
			};

			Conductor *line = draw(from, to);
			const QPainterPath path = line->path();
			QList<QPointF> points;
			for (int i = 0 ; i < path.elementCount() ; ++i)
				points << line->mapToScene(path.elementAt(i));
			QVERIFY(isStraight(points));

			if (gap > 0) {
				const qreal exit_room = medium == QLatin1String("pipe") ? 25 : 0;
				QVERIFY(isStraight(Conductor::defaultRoute(start, from->orientation(),
														   end, to->orientation(), exit_room)));
			}
		}

		void aSymbolOnALineWhichGoesRoundKeepsEachPiece_data()
		{
			QTest::addColumn<qreal>("dx");
			QTest::addColumn<qreal>("dy");
			QTest::addColumn<bool>("upright");
			QTest::addColumn<int>("stretch");
			QTest::newRow("first stretch, out of the nozzle") << 50.0  << 0.0    << false << 0;
			QTest::newRow("riser")                            << 100.0 << -150.0 << true  << 1;
			QTest::newRow("top")                              << 200.0 << -300.0 << false << 2;
			QTest::newRow("last stretch, into the nozzle")    << 300.0 << -200.0 << true  << 3;
		}

			// A valve dropped on any stretch of the U: the nozzle on the
			// side the line comes from takes the piece of that end, the
			// other one the piece of the other end, each with its route;
			// where the ends lie on the folio does not matter (cases a and
			// b of the C01 trial: on the last stretch the pieces were
			// crossed and took a new route, through the tank)
		void aSymbolOnALineWhichGoesRoundKeepsEachPiece()
		{
			QFETCH(qreal, dx);
			QFETCH(qreal, dy);
			QFETCH(bool, upright);
			QFETCH(int, stretch);
			Element *a = nullptr, *b = nullptr;
			Conductor *line = lineInAU(&a, &b);
			QVERIFY(line);
			const qreal y = a->pos().y();
			const QList<QPointF> whole = routeOf(line);
			QCOMPARE(whole.size(), 5);
			Terminal *from = a->terminals().at(1);
			Terminal *top = facing(b, Qet::North);

			Element *valve = place(m_pipe, QPointF(dx, y + dy));
			QVERIFY(valve);
			if (upright) valve->setRotation(90);
			Terminal *first = valve->terminals().at(0), *second = valve->terminals().at(1);
			const QPointF before = whole.at(stretch);
			Terminal *to_a = QLineF(first->dockConductor(), before).length()
					< QLineF(second->dockConductor(), before).length() ? first : second;
			Terminal *to_b = to_a == first ? second : first;
			breakUnder(valve, false);

			QCOMPARE(to_a->conductors().size(), 1);
			QCOMPARE(to_b->conductors().size(), 1);
			QCOMPARE(from->conductors().size(), 1);
			QCOMPARE(top->conductors().size(), 1);
			QCOMPARE(from->conductors().first(), to_a->conductors().first());
			QCOMPARE(top->conductors().first(), to_b->conductors().first());
			QList<QPointF> a_route = whole.mid(0, stretch + 1);
			a_route << to_a->dockConductor();
			QList<QPointF> b_route;
			for (int i = whole.size() - 1 ; i > stretch ; --i) b_route << whole.at(i);
			b_route << to_b->dockConductor();
			QCOMPARE(routeOf(to_a->conductors().first()), a_route);
			QCOMPARE(routeOf(to_b->conductors().first()), b_route);
			QCOMPARE(to_a->conductors().first()->properties().m_pipe.line_number, QStringLiteral("L1"));
			QCOMPARE(to_b->conductors().first()->properties().m_pipe.line_number, QStringLiteral("L1"));

				// undone, the line is back whole on its route; done again,
				// the two pieces on theirs
			m_folio->undoStack().undo();
			QVERIFY(to_a->conductors().isEmpty() && to_b->conductors().isEmpty());
			QCOMPARE(from->conductors().size(), 1);
			QCOMPARE(routeOf(from->conductors().first()), whole);
			m_folio->undoStack().redo();
			QCOMPARE(routeOf(to_a->conductors().first()), a_route);
			QCOMPARE(routeOf(to_b->conductors().first()), b_route);
		}

			// A second valve dropped on the same line: the piece between
			// the two stays, on its route (case b: it was deleted, its far
			// end lying behind the nozzle as the crow flies)
		void aSecondSymbolKeepsThePieceBetweenTheTwo()
		{
			Element *a = nullptr, *b = nullptr;
			QVERIFY(lineInAU(&a, &b));
			const qreal y = a->pos().y();
			Element *on_riser = place(m_pipe, QPointF(100, y - 150));
			Element *on_last = place(m_pipe, QPointF(300, y - 200));
			QVERIFY(on_riser && on_last);
			on_riser->setRotation(90);
			on_last->setRotation(90);
			breakUnder(on_riser, false);
			breakUnder(on_last, false);

			for (Element *valve : {on_riser, on_last}) {
				for (Terminal *nozzle : valve->terminals()) {
					QCOMPARE(nozzle->conductors().size(), 1);
				}
			}
			Terminal *out_of_riser = facing(on_riser, Qet::North);
			Terminal *into_last = facing(on_last, Qet::North);
			QCOMPARE(out_of_riser->conductors().first(), into_last->conductors().first());
			QCOMPARE(routeOf(out_of_riser->conductors().first()),
				 (QList<QPointF>{out_of_riser->dockConductor(), QPointF(100, y - 300),
						 QPointF(300, y - 300), into_last->dockConductor()}));
			QCOMPARE(facing(on_riser, Qet::South)->conductors().first(),
				 a->terminals().at(1)->conductors().first());
			QCOMPARE(facing(on_last, Qet::South)->conductors().first(),
				 facing(b, Qet::North)->conductors().first());
		}

			// The same on a line nobody moved: two nozzles facing up, which
			// a new pipe joins by a U of its own, no route saved
		void aSymbolOnAnAutomaticUKeepsBothPieces()
		{
			m_next_y += 900;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(100, y));
			Element *b = place(m_pipe, QPointF(300, y + 50));
			QVERIFY(a && b);
			a->setRotation(90);
			b->setRotation(90);
			Terminal *from = facing(a, Qet::North);
			Terminal *top = facing(b, Qet::North);
			QVERIFY(from && top);
			Conductor *line = draw(from, top);
			const QList<QPointF> whole = routeOf(line);
			QCOMPARE(whole.size(), 4);
			QCOMPARE(whole.at(2).x(), 300.0);
			QVERIFY(whole.at(2).y() < from->dockConductor().y());

				// on the stretch which comes down into the nozzle of b
			const qreal middle = qRound((whole.at(2).y() + whole.at(3).y()) / 20.0) * 10.0;
			Element *valve = place(m_pipe, QPointF(300, middle));
			QVERIFY(valve);
			valve->setRotation(90);
			Terminal *up = facing(valve, Qet::North);
			Terminal *down = facing(valve, Qet::South);
			breakUnder(valve, false);

			QCOMPARE(up->conductors().size(), 1);
			QCOMPARE(down->conductors().size(), 1);
			QCOMPARE(up->conductors().first(), from->conductors().first());
			QCOMPARE(down->conductors().first(), top->conductors().first());
			QCOMPARE(routeOf(up->conductors().first()),
				 (QList<QPointF>{whole.at(0), whole.at(1), whole.at(2), up->dockConductor()}));
			QCOMPARE(routeOf(down->conductors().first()),
				 (QList<QPointF>{top->dockConductor(), down->dockConductor()}));
		}

		void anAngleValveOnABendTakesAPieceOnEachNozzle_data()
		{
			QTest::addColumn<int>("rotation");
			QTest::addColumn<bool>("fits");
			QTest::newRow("each nozzle towards its stretch") << 0   << true;
			QTest::newRow("a nozzle turned away")            << 270 << false;
		}

			// An angle valve (two nozzles, none facing the other) dropped on
			// the bend of a pipe: the pipe goes on from its other nozzle, a
			// piece for each (case c: the second piece was deleted). Each
			// piece keeps its route when the nozzle looks towards it; a
			// nozzle turned away is joined all the same, by a new route
		void anAngleValveOnABendTakesAPieceOnEachNozzle()
		{
			QFETCH(int, rotation);
			QFETCH(bool, fits);
			m_next_y += 900;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(200, y + 200));
			QVERIFY(a && b);
			b->setRotation(90);
			Terminal *from = a->terminals().at(1);
			Terminal *top = facing(b, Qet::North);
			QVERIFY(top);
			Conductor *line = draw(from, top);
			ConductorProperties data = line->properties();
			data.m_pipe.line_number = QStringLiteral("L1");
			line->setProperties(data);
			const QList<QPointF> whole{from->dockConductor(), QPointF(200, y), top->dockConductor()};
			QVERIFY(line->setPathPoints(whole));

			Element *angle = place(m_angle, QPointF(200, y));
			QVERIFY(angle);
			angle->setRotation(rotation);
			Terminal *down = facing(angle, Qet::South);
			QVERIFY(down);
			Terminal *side = angle->terminals().at(0) == down ? angle->terminals().at(1)
									   : angle->terminals().at(0);
			QCOMPARE(side->orientation(), fits ? Qet::West : Qet::East);
			breakUnder(angle, false);

			QCOMPARE(down->conductors().size(), 1);
			QCOMPARE(side->conductors().size(), 1);
			QCOMPARE(from->conductors().size(), 1);
			QCOMPARE(top->conductors().size(), 1);
			QCOMPARE(down->conductors().first(), top->conductors().first());
			QCOMPARE(side->conductors().first(), from->conductors().first());
			QCOMPARE(routeOf(down->conductors().first()),
				 (QList<QPointF>{top->dockConductor(), down->dockConductor()}));
			if (fits) {
				QCOMPARE(routeOf(side->conductors().first()),
					 (QList<QPointF>{from->dockConductor(), side->dockConductor()}));
			}
			for (Terminal *nozzle : {down, side}) {
				QCOMPARE(nozzle->conductors().first()->properties().m_pipe.line_number,
					 QStringLiteral("L1"));
			}

			m_folio->undoStack().undo();
			QVERIFY(down->conductors().isEmpty() && side->conductors().isEmpty());
			QCOMPARE(from->conductors().size(), 1);
			QCOMPARE(routeOf(from->conductors().first()), whole);
		}

			// The other nozzle is for a symbol with two of them only: a tee
			// keeps its rule, its branch dropped on a pipe never sends the
			// pipe on through a nozzle of its run
		void theBranchOfATeeStillCarriesNoPipeOn()
		{
			m_next_y += 900;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(0, y + 200));
			QVERIFY(a && b);
			a->setRotation(90);
			b->setRotation(90);
			Terminal *from = facing(a, Qet::South);
			Terminal *to = facing(b, Qet::North);
			draw(from, to);
			Element *tee = place(m_tee, QPointF(0, y + 80));
			QVERIFY(tee);
			breakUnder(tee, false);
			Terminal *n1 = nullptr, *n2 = nullptr;
			for (Terminal *t : tee->terminals()) {
				if (t->name() == QLatin1String("N1")) n1 = t;
				if (t->name() == QLatin1String("N2")) n2 = t;
			}
			QVERIFY(n1 && n2);
			QVERIFY(n1->conductors().isEmpty() && n2->conductors().isEmpty());
				// nor does its branch take a piece of it: no nozzle carries the
				// line on, so it is left whole, never lost beyond the tee (D7,
				// 10-d-2: the piece from a was deleted)
			Terminal *n3 = facing(tee, Qet::South);
			QVERIFY(n3);
			QVERIFY(n3->conductors().isEmpty());
			QCOMPARE(from->conductors().size(), 1);
			QCOMPARE(to->conductors().size(), 1);
			QCOMPARE(from->conductors().first(), to->conductors().first());
		}

			// A symbol with a single nozzle dropped in the middle of a pipe,
			// its nozzle on the line: nothing carries the line on from it, so
			// the line is left whole with its data, the symbol only placed
			// (D7, 10-d-2: the piece beyond the symbol was deleted)
		void aSymbolWithOneNozzleLeavesTheLineWhole()
		{
			m_next_y += 300;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(300, y));
			Element *end = place(m_end, QPointF(160, y));
			QVERIFY(a && b && end);
			Terminal *from = a->terminals().at(1);
			Terminal *to = b->terminals().at(0);
			Conductor *line = draw(from, to);
			ConductorProperties data = line->properties();
			data.m_pipe.line_number = QStringLiteral("L7");
			line->setProperties(data);
			Terminal *nozzle = end->terminals().first();
			QVERIFY(liesOnConductor(line, nozzle->dockConductor()));
			breakUnder(end, false);

			QVERIFY(nozzle->conductors().isEmpty());
			QCOMPARE(from->conductors().size(), 1);
			QCOMPARE(to->conductors().size(), 1);
			QCOMPARE(from->conductors().first(), line);
			QCOMPARE(to->conductors().first(), line);
			QCOMPARE(line->properties().m_pipe.line_number, QStringLiteral("L7"));
		}

			// A valve dropped on a pipe with a nozzle on the nozzle the pipe
			// ends on: the two touch and a pipe of no length joins them,
			// which is not drawn, keeps the data of the line and never
			// writes its designation (case d: nothing joined them, the file
			// and the lists lost the end of the line). Either end of the line
		void aSymbolAgainstANozzleOfTheLineIsJoinedByAPipeOfNoLength()
		{
			for (const bool at_the_far_end : {false, true}) {
				m_next_y += 300;
				const qreal y = m_next_y;
				Element *a = place(m_pipe, QPointF(0, y));
				Element *b = place(m_pipe, QPointF(200, y));
				QVERIFY(a && b);
				Terminal *from = a->terminals().at(1);
				Terminal *to = b->terminals().at(0);
				Conductor *line = draw(from, to);
				ConductorProperties data = line->properties();
				data.m_pipe.line_number = QStringLiteral("L1");
				data.m_show_text = true;
				line->setProperties(data);

				Element *valve = place(m_pipe, QPointF(at_the_far_end ? 180 : 20, y));
				QVERIFY(valve);
				Terminal *against = valve->terminals().at(at_the_far_end ? 1 : 0);
				Terminal *open = valve->terminals().at(at_the_far_end ? 0 : 1);
				Terminal *touched = at_the_far_end ? to : from;
				Terminal *far = at_the_far_end ? from : to;
				QCOMPARE(against->dockConductor(), touched->dockConductor());
				breakUnder(valve, false);

				QCOMPARE(against->conductors().size(), 1);
				QCOMPARE(open->conductors().size(), 1);
				Conductor *hidden = against->conductors().first();
				Conductor *drawn = open->conductors().first();
				QCOMPARE(touched->conductors().size(), 1);
				QCOMPARE(touched->conductors().first(), hidden);
				QCOMPARE(far->conductors().first(), drawn);
				QVERIFY(hidden->endsTouch());
				QVERIFY(!drawn->endsTouch());
				QCOMPARE(touched->contactNozzle(), against);
				QCOMPARE(hidden->properties().m_pipe.line_number, QStringLiteral("L1"));
				QCOMPARE(drawn->properties().m_pipe.line_number, QStringLiteral("L1"));
				QVERIFY(!hidden->properties().m_show_text);
				QVERIFY(drawn->properties().m_show_text);

				m_folio->undoStack().undo();
				QVERIFY(against->conductors().isEmpty() && open->conductors().isEmpty());
				QCOMPARE(from->conductors().size(), 1);
				QCOMPARE(from->conductors().first(), to->conductors().first());
			}
		}

			// ---- crossings and branches (7c) ----
			// A signal line across a pipe, the project drawing the thinner
			// line with a gap: the signal line stops either side of the
			// pipe, the pipe is drawn whole; with no crossing drawn, both
			// are their plain path
		void aSignalLineGivesWayToAPipe()
		{
			m_next_y += 600;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(200, y));
			Element *c = place(m_signal, QPointF(100, y - 100));
			Element *d = place(m_signal, QPointF(100, y + 100));
			QVERIFY(a && b && c && d);
			c->setRotation(90);
			d->setRotation(90);
			Conductor *pipe = draw(a->terminals().at(1), b->terminals().at(0));
			Terminal *south = nullptr, *north = nullptr;
			for (Terminal *t : c->terminals()) if (t->orientation() == Qet::South) south = t;
			for (Terminal *t : d->terminals()) if (t->orientation() == Qet::North) north = t;
			QVERIFY(south && north);
			Conductor *signal = draw(south, north);
			QCOMPARE(signal->medium(), TerminalData::Signal);
			QVERIFY(pipe->properties().lineWidth() > signal->properties().lineWidth());

			const auto was_mode = m_project.wireHops();
			const auto was_shape = m_project.wireHopsShape();
			m_project.setWireHops(WireHops::Mode::Thinner);
			m_project.setWireHopsShape(WireHops::Shape::Gap);

			QCOMPARE(pipe->paintedPath(), pipe->path());
			const QPainterPath cut = signal->paintedPath();
			int moves = 0;
			bool over_pipe = false;
			for (int i = 0 ; i < cut.elementCount() ; ++i) {
				const QPointF p = signal->mapToScene(QPointF(cut.elementAt(i)));
				if (i > 0 && cut.elementAt(i).isMoveTo()) ++moves;
				if (qAbs(p.y() - y) < pipe->properties().lineWidth() / 2 + 1) over_pipe = true;
			}
			QCOMPARE(moves, 1);
			QVERIFY(!over_pipe);

				// a signal line whose mark stands in it (open circles): its
				// circles kept clear of the pipe, and the gap at the pipe
			const PidCodification codification = m_project.pidCodification();
			PidCodification circles = codification;
			circles.setSignalMark(signal->properties().m_signal.signal_type, SignalMark::Circle);
			m_project.setPidCodification(circles);
			QCOMPARE(signal->signalMark(), SignalMark::Circle);
			const QPainterPath broken = signal->brokenSignalLine(SignalMark::Circle);
			const QPainterPath plain_broken = SignalMark::brokenLine(SignalMark::Circle, routeOf(signal));
			QVERIFY(broken != plain_broken);
			for (int i = 0 ; i < broken.elementCount() ; ++i) {
				const QPointF p = signal->mapToScene(QPointF(broken.elementAt(i)));
				QVERIFY2(qAbs(p.y() - y) >= pipe->properties().lineWidth() / 2 + 1,
						 qPrintable(QString::number(p.y() - y)));
			}
			for (const SignalMark::Place &place :
				 SignalMark::places(routeOf(signal), SignalMark::length(SignalMark::Circle),
									SignalMark::pitch, {QPointF(100, y)})) {
				QVERIFY(qAbs(place.at.y() - y) >= SignalMark::crossingRoom);
			}
			m_project.setPidCodification(codification);

				// drawn dashed, each crosses on a dash (ISO 128-20): the
				// signal line each side of its gap, the pipe over the
				// crossing; nothing for a solid line
			QPen dashed(Qt::black, 1.0);
			dashed.setDashPattern({6, 4});
			QPainterPath dashes = signal->dashesAtCrossings(dashed);
			QCOMPARE(dashes.elementCount(), 4);
			for (int i = 0 ; i < dashes.elementCount() ; ++i) {
				const QPointF p = signal->mapToScene(QPointF(dashes.elementAt(i)));
				QVERIFY(qAbs(p.y() - y) >= pipe->properties().lineWidth() / 2 + WireHops::gapClearance - 0.01);
			}
			dashes = pipe->dashesAtCrossings(dashed);
			QCOMPARE(dashes.elementCount(), 2);
			const QPointF crossing = pipe->mapFromScene(QPointF(100, y));
			QVERIFY(dashes.boundingRect().left() < crossing.x() - 2
					&& dashes.boundingRect().right() > crossing.x() + 2
					&& qAbs(dashes.boundingRect().top() - crossing.y()) < 0.01);
			QVERIFY(signal->dashesAtCrossings(QPen(Qt::black, 1.0)).isEmpty());

				// the horizontal line giving way: the signal line, vertical,
				// is drawn whole
			m_project.setWireHops(WireHops::Mode::Horizontal);
			QCOMPARE(signal->paintedPath(), signal->path());
				// upstream's hops, an arc by the way the wire runs: drawn as
				// they were, no dash added
			m_project.setWireHopsShape(WireHops::Shape::Arc);
			QVERIFY(signal->dashesAtCrossings(dashed).isEmpty());
			QVERIFY(pipe->dashesAtCrossings(dashed).isEmpty());
			m_project.setWireHopsShape(WireHops::Shape::Gap);
			m_project.setWireHops(WireHops::Mode::None);
			QCOMPARE(signal->paintedPath(), signal->path());
			QCOMPARE(pipe->paintedPath(), pipe->path());
			m_project.setWireHops(was_mode);
			m_project.setWireHopsShape(was_shape);
		}

			// Two wires from one terminal, the second bending on the first:
			// a junction dot, as always. Two signal lines (or pipes) the
			// same way: none, a branch of a pipe is a tee
		void aBranchOfAPipeOrASignalHasNoDot()
		{
			const QList<ElementsLocation> kinds{m_electrical, m_signal, m_pipe};
			for (int k = 0 ; k < kinds.size() ; ++k) {
				const ElementsLocation &kind = kinds.at(k);
				m_next_y += 300;
				const qreal y = m_next_y;
				Element *a = place(kind, QPointF(0, y));
				Element *b = place(kind, QPointF(200, y));
				Element *c = place(kind, QPointF(200, y + 100));
				QVERIFY(a && b && c);
				draw(a->terminals().at(1), b->terminals().at(0));
				Conductor *branch = draw(a->terminals().at(1), c->terminals().at(0));
				const QPointF from = a->terminals().at(1)->dockConductor();
				const QPointF to = c->terminals().at(0)->dockConductor();
				QVERIFY(branch->setPathPoints({from, QPointF(100, from.y()), QPointF(100, to.y()), to}));
				QCOMPARE(branch->junctions().size(), k == 0 ? 1 : 0);
			}
		}

			// A symbol moved onto a pipe breaks it too, the switch off; one
			// undo brings the symbol back and the pipe whole
		void aSymbolMovedOnAPipeBreaksIt()
		{
			m_next_y += 400;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *b = place(m_pipe, QPointF(200, y));
			QVERIFY(a && b);
			draw(a->terminals().at(1), b->terminals().at(0));
			Element *valve = place(m_pipe, QPointF(100, y + 100));
			QVERIFY(valve);

			const bool was = m_project.autoBreakConductor();
			m_project.setAutoBreakConductor(false);
			m_folio->clearSelection();
			valve->setSelected(true);
			ElementsMover &mover = m_folio->elementsMover();
			mover.beginMovement(m_folio);
			mover.continueMovement(QPointF(0, -100));
			mover.endMovement();
			m_folio->clearSelection();
			m_project.setAutoBreakConductor(was);

			QCOMPARE(valve->pos(), QPointF(100, y));
			QCOMPARE(valve->terminals().at(0)->conductors().size(), 1);
			QCOMPARE(valve->terminals().at(1)->conductors().size(), 1);

			m_folio->undoStack().undo();
			QCOMPARE(valve->pos(), QPointF(100, y + 100));
			QVERIFY(valve->terminals().at(0)->conductors().isEmpty());
			QCOMPARE(a->terminals().at(1)->conductors().size(), 1);
		}

			// ---- the defaults and the number of a new conductor ----
			// A wire takes the defaults of its folio, as always; a pipe takes
			// none of them (no wire number, color, size...)
		void aPipeTakesNoneOfTheWireDefaults()
		{
			const ConductorProperties before = m_folio->defaultConductorProperties;
			ConductorProperties defaults = before;
			defaults.text = QStringLiteral("X1");
			defaults.color = Qt::red;
			defaults.cond_size = 2;
			m_folio->defaultConductorProperties = defaults;

			const auto wires = pair(m_electrical, m_electrical);
			Conductor *wire = draw(wires.first, wires.second);
			QCOMPARE(wire->properties().text, QStringLiteral("X1"));
			QCOMPARE(wire->properties().color, QColor(Qt::red));
			QCOMPARE(wire->properties().cond_size, 2.0);

			const auto nozzles = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(nozzles.first, nozzles.second);
			QCOMPARE(pipe->properties().text, QString());
			QVERIFY(!pipe->properties().m_show_text);
			QCOMPARE(pipe->properties().color, QColor(Qt::black));
			QCOMPARE(pipe->properties().cond_size, 1.0);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);

				// the numbering of a new conductor leaves a pipe alone
			const ConductorProperties drawn = pipe->properties();
			ConductorAutoNumerotation numbering(pipe, m_folio);
			numbering.numerate();
			QVERIFY(pipe->properties() == drawn);

				// nor does a signal line take any of them
			const auto ends = pair(m_signal, m_signal);
			Conductor *line = draw(ends.first, ends.second);
			QCOMPARE(line->medium(), TerminalData::Signal);
			QCOMPARE(line->properties().text, QString());
			QCOMPARE(line->properties().color, QColor(Qt::black));
			const ConductorProperties line_drawn = line->properties();
			ConductorAutoNumerotation line_numbering(line, m_folio);
			line_numbering.numerate();
			QVERIFY(line->properties() == line_drawn);

			m_folio->defaultConductorProperties = before;
		}

			// The creation of conductors between selected terminals gives a
			// pipe the defaults of its medium, not the wire properties
		void createdConductorsBetweenNozzlesArePipes()
		{
			const ConductorProperties before = m_folio->defaultConductorProperties;
			ConductorProperties defaults = before;
			defaults.text = QStringLiteral("X2");
			m_folio->defaultConductorProperties = defaults;

			const auto nozzles = pair(m_pipe, m_pipe);
			ConductorCreator creator(m_folio, {nozzles.first, nozzles.second});
			QCOMPARE(nozzles.first->conductors().size(), 1);
			Conductor *pipe = nozzles.first->conductors().first();
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QCOMPARE(pipe->properties().text, QString());

			m_folio->defaultConductorProperties = before;
		}

			// ---- the data of a pipe ----
		static PipeProperties someData()
		{
			PipeProperties p;
			p.nominal = PipeDiameter::nominal(150);
			p.fluid = QStringLiteral("W01");
			p.material = QStringLiteral("M01");
			p.flow = QStringLiteral("120 m3/h");
			p.line_number = QStringLiteral("0110");
			p.piping_class = QStringLiteral("75HB13");
			p.nominal_pressure = QStringLiteral("PN16");
			p.line_kind = PipeProperties::Secondary;
			p.spool = QStringLiteral("1");
			p.external_finish = QStringLiteral("EA");
			return p;
		}

			// Step 7d: the insulation of a pipe, three attributes written
			// only when set; a word this version does not know is an
			// insulation, so its stubs are still drawn
		void theInsulationOfAPipeIsWrittenWhenSet()
		{
			PipeProperties p;
			p.insulation_kind = PipeProperties::InsulationAndTracing;
			p.insulation = QStringLiteral("Q 80");
			p.insulation_mark = true;
			QHash<QString, QString> a;
			for (const auto &pair : p.attributes()) a.insert(pair.first, pair.second);
			QCOMPARE(a.size(), 3);
			QCOMPARE(a.value("pid_insulation_kind"), QStringLiteral("insulation_tracing"));
			QCOMPARE(a.value("pid_insulation"), QStringLiteral("Q 80"));
			QCOMPARE(a.value("pid_insulation_mark"), QStringLiteral("true"));
			QVERIFY(p.insulated() && p.traced());

			QDomDocument doc;
			QDomElement e = doc.createElement(QStringLiteral("conductor"));
			for (const auto &pair : p.attributes()) e.setAttribute(pair.first, pair.second);
			PipeProperties in;
			in.fromXml(e);
			QVERIFY(in == p);

			for (const auto &word : {qMakePair(QStringLiteral("insulation"), PipeProperties::Insulation),
									 qMakePair(QStringLiteral("tracing"), PipeProperties::Tracing),
									 qMakePair(QStringLiteral("steam_jacket"), PipeProperties::Insulation)}) {
				e.setAttribute(QStringLiteral("pid_insulation_kind"), word.first);
				in.fromXml(e);
				QCOMPARE(in.insulation_kind, word.second);
			}
			QVERIFY(!PipeProperties().insulated() && !PipeProperties().traced());
			PipeProperties traced;
			traced.insulation_kind = PipeProperties::Tracing;
			QVERIFY(!traced.insulated() && traced.traced());
				// a pipe without insulation writes nothing of it
			e.removeAttribute(QStringLiteral("pid_insulation_kind"));
			e.removeAttribute(QStringLiteral("pid_insulation"));
			e.removeAttribute(QStringLiteral("pid_insulation_mark"));
			in.fromXml(e);
			QVERIFY(in.attributes().isEmpty());
		}

			// Only what is set is written, each attribute prefixed "pid_";
			// the words of the format are part of the files
		void theDataOfAPipeAreItsPipeAttributes()
		{
			QVERIFY(PipeProperties().attributes().isEmpty());
			QHash<QString, QString> a;
			for (const auto &pair : someData().attributes()) a.insert(pair.first, pair.second);
			QCOMPARE(a.size(), 10);
			QCOMPARE(a.value("pid_dn"), QStringLiteral("150"));
			QCOMPARE(a.value("pid_fluid"), QStringLiteral("W01"));
			QCOMPARE(a.value("pid_material"), QStringLiteral("M01"));
			QCOMPARE(a.value("pid_flow"), QStringLiteral("120 m3/h"));
			QCOMPARE(a.value("pid_line_number"), QStringLiteral("0110"));
			QCOMPARE(a.value("pid_piping_class"), QStringLiteral("75HB13"));
			QCOMPARE(a.value("pid_nominal_pressure"), QStringLiteral("PN16"));
			QCOMPARE(a.value("pid_line_kind"), QStringLiteral("secondary"));
			QCOMPARE(a.value("pid_spool"), QStringLiteral("1"));
			QCOMPARE(a.value("pid_external_finish"), QStringLiteral("EA"));
			QCOMPARE(PipeProperties::lineKindToString(PipeProperties::Main), QStringLiteral("main"));
			QCOMPARE(PipeProperties::lineKindToString(PipeProperties::Auxiliary), QStringLiteral("auxiliary"));

				// a main line is not written: the default
			PipeProperties main;
			main.nominal = PipeDiameter::nominal(80);
			QCOMPARE(main.attributes().size(), 1);

				// read back; what cannot be read is left unset
			QDomDocument doc;
			QDomElement e = doc.createElement(QStringLiteral("conductor"));
			for (const auto &pair : someData().attributes()) e.setAttribute(pair.first, pair.second);
			PipeProperties in;
			in.fromXml(e);
			QVERIFY(in == someData());
			e.setAttribute(QStringLiteral("pid_dn"), QStringLiteral("abc"));
			e.setAttribute(QStringLiteral("pid_line_kind"), QStringLiteral("steam"));
			in.fromXml(e);
			QVERIFY(!in.hasSize());
				// a kind of line the project may add (8r-6): kept, written
				// back, drawn as a main line without a project
			QCOMPARE(in.line_kind, QStringLiteral("steam"));
			bool written = false;
			for (const auto &pair : in.attributes()) {
				if (pair.first == QLatin1String("pid_line_kind")) {
					written = pair.second == QLatin1String("steam");
				}
			}
			QVERIFY(written);
			ConductorProperties steam;
			steam.m_medium = TerminalData::Pipe;
			steam.m_pipe = in;
			QCOMPARE(steam.lineWidth(), 4.0);
				// none: the main line
			e.setAttribute(QStringLiteral("pid_line_kind"), QString());
			in.fromXml(e);
			QCOMPARE(in.line_kind, PipeProperties::Main);

				// the DN is the size of the line, pid_dn; a plastic pipe has
				// its outside diameter too, pid_od: each one written only
				// when it is set
			PipeProperties plastic;
			plastic.nominal = PipeDiameter::nominal(100);
			plastic.outside = PipeDiameter::outside(110);
			QCOMPARE(plastic.attributes().size(), 2);
			QCOMPARE(plastic.attributes().at(0), qMakePair(QStringLiteral("pid_dn"), QStringLiteral("100")));
			QCOMPARE(plastic.attributes().at(1), qMakePair(QStringLiteral("pid_od"), QStringLiteral("110")));
			QCOMPARE(plastic.lineSize(), PipeDiameter::nominal(100));
				// the material chooses what is written
			QCOMPARE(plastic.writtenSize(true), PipeDiameter::outside(110));
			QCOMPARE(plastic.writtenSize(false), PipeDiameter::nominal(100));
			QDomElement both = doc.createElement(QStringLiteral("conductor"));
			for (const auto &pair : plastic.attributes()) both.setAttribute(pair.first, pair.second);
			in.fromXml(both);
			QVERIFY(in == plastic);
			QCOMPARE(in.nominal, PipeDiameter::nominal(100));
			QCOMPARE(in.outside, PipeDiameter::outside(110));

				// a pipe saved with its outside diameter alone, before both
				// were kept: read as it is, without a DN, and written back
				// the same
			QDomElement od = doc.createElement(QStringLiteral("conductor"));
			od.setAttribute(QStringLiteral("pid_od"), QStringLiteral("88.9"));
			in.fromXml(od);
			QVERIFY(!in.nominal.isSet());
			QCOMPARE(in.outside, PipeDiameter::outside(88.9));
			QCOMPARE(in.lineSize(), PipeDiameter::outside(88.9));
			QCOMPARE(in.writtenSize(false), PipeDiameter::outside(88.9));
			QCOMPARE(in.attributes().size(), 1);
			QCOMPARE(in.attributes().first(), qMakePair(QStringLiteral("pid_od"), QStringLiteral("88.9")));
				// a DN alone on a plastic: written until its outside diameter
				// is chosen
			PipeProperties waiting;
			waiting.nominal = PipeDiameter::nominal(100);
			QCOMPARE(waiting.writtenSize(true), PipeDiameter::nominal(100));
				// a value of the other kind is never written
			PipeProperties wrong;
			wrong.nominal = PipeDiameter::outside(110);
			wrong.outside = PipeDiameter::nominal(100);
			QVERIFY(wrong.attributes().isEmpty());
		}

			// A pipe keeps its data through a file; a wire never has any
		void aPipeKeepsItsDataAWireHasNone()
		{
			const auto nozzles = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(nozzles.first, nozzles.second);
			ConductorProperties p = pipe->properties();
			p.m_pipe = someData();
			pipe->setProperties(p);
			QVERIFY(pipe->properties().m_pipe == someData());

			QHash<Terminal *, int> ids;
			QDomDocument doc;
			QDomElement saved = pipe->toXml(doc, ids, {});
			QCOMPARE(saved.attribute(QStringLiteral("pid_dn")), QStringLiteral("150"));
			QCOMPARE(saved.attribute(QStringLiteral("pid_fluid")), QStringLiteral("W01"));
			m_folio->removeItem(pipe);
			delete pipe;
			auto *again = new Conductor(nozzles.first, nozzles.second);
			again->fromXml(saved);
			QVERIFY(again->properties().m_pipe == someData());
			delete again;

			const auto wires = pair(m_electrical, m_electrical);
			Conductor *wire = draw(wires.first, wires.second);
			ConductorProperties w = wire->properties();
			w.m_pipe = someData();
			wire->setProperties(w);
			QVERIFY(wire->properties().m_pipe.isDefault());
			QHash<Terminal *, int> ids2;
			QDomDocument doc2;
			QVERIFY(!wire->toXml(doc2, ids2, {}).hasAttribute(QStringLiteral("pid_dn")));
		}

			// The data of a pipe go through a .qetdb file and back, with the
			// other attributes of the conductor: no code of their own
		void theDataOfAPipeGoThroughAQetdbFile()
		{
			const auto nozzles = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(nozzles.first, nozzles.second);
			ConductorProperties p = pipe->properties();
			p.m_pipe = someData();
			pipe->setProperties(p);

			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString qet = dir.filePath(QStringLiteral("pipes.qet"));
			{
				QFile f(qet);
				QVERIFY(f.open(QIODevice::WriteOnly));
				f.write(m_project.toXml().toByteArray());
			}
			const QString qetdb = dir.filePath(QStringLiteral("pipes.qetdb"));
			const QString back = dir.filePath(QStringLiteral("back.qet"));
			QVERIFY(resave(dir, qet, qetdb));
			QVERIFY(resave(dir, qetdb, back));

			QFile f(back);
			QVERIFY(f.open(QIODevice::ReadOnly));
			QDomDocument doc;
			QVERIFY(doc.setContent(&f));
			bool found = false;
			const QDomNodeList conductors = doc.elementsByTagName(QStringLiteral("conductor"));
			for (int i = 0 ; i < conductors.size() ; ++i) {
				const QDomElement c = conductors.at(i).toElement();
				if (c.attribute(QStringLiteral("uuid")) != pipe->uuid().toString()) continue;
				found = true;
				QCOMPARE(c.attribute(QStringLiteral("medium")), QStringLiteral("pipe"));
				PipeProperties read;
				read.fromXml(c);
				QVERIFY(read == someData());
			}
			QVERIFY2(found, "the pipe is not in the file read back from the .qetdb");
		}

			// ---- how a pipe is drawn ----
			// A wire: its own width, style and pattern, as always. A pipe: its
			// kind of line only (ISO 10628-1), a main line twice as wide as a
			// secondary one, an auxiliary line dashed
		void aPipeIsDrawnAfterItsKindOfLine()
		{
			ConductorProperties wire;
			wire.cond_size = 3;
			wire.style = Qt::DashDotLine;
			wire.m_dash_pattern.enabled = true;
			QCOMPARE(wire.lineWidth(), 3.0);
			QCOMPARE(wire.lineStyle(), Qt::DashDotLine);
			QVERIFY(wire.usesDashPattern());

			ConductorProperties pipe = wire;
			pipe.m_medium = TerminalData::Pipe;
			QVERIFY(!pipe.usesDashPattern());

			pipe.m_pipe.line_kind = PipeProperties::Main;
			QCOMPARE(pipe.lineWidth(), 4.0);
			QCOMPARE(pipe.lineStyle(), Qt::SolidLine);

			pipe.m_pipe.line_kind = PipeProperties::Secondary;
			QCOMPARE(pipe.lineWidth(), 2.0);
			QCOMPARE(pipe.lineStyle(), Qt::SolidLine);

			pipe.m_pipe.line_kind = PipeProperties::Auxiliary;
			QCOMPARE(pipe.lineWidth(), 2.0);
			QCOMPARE(pipe.lineStyle(), Qt::DashLine);
		}

			// The width of the click area of a straight horizontal conductor,
			// hovered or not
		qreal clickWidth(Conductor *conductor, bool hovered)
		{
			QGraphicsSceneHoverEvent event(hovered ? QEvent::GraphicsSceneHoverEnter
												   : QEvent::GraphicsSceneHoverLeave);
			m_folio->sendEvent(conductor, &event);
			return conductor->shape().boundingRect().height();
		}

			// The click area of a pipe or a signal line follows the width it
			// is drawn with (5l-1k-bis): a little wider, never thinner than
			// Conductor::min_click_width, and hovered as wide as then drawn.
			// A wire keeps its own: 1, 5 hovered, whatever its width.
		void theClickAreaFollowsTheWidthOfAPipe()
		{
			const auto ends = pair(m_pipe, m_pipe);
			Conductor *pipe = draw(ends.first, ends.second);
			ConductorProperties properties = pipe->properties();
			properties.m_pipe.line_kind = PipeProperties::Main;
			pipe->setProperties(properties);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QCOMPARE(clickWidth(pipe, false), 6.0);
			QCOMPARE(clickWidth(pipe, true), 8.0);
				// its width changed: its area too
			properties.m_pipe.line_kind = PipeProperties::Secondary;
			pipe->setProperties(properties);
			QCOMPARE(clickWidth(pipe, false), 4.0);
			QCOMPARE(clickWidth(pipe, true), 6.0);
			QVERIFY(clickWidth(pipe, false) >= pipe->properties().lineWidth());

				// a thin signal line: the narrowest area
			const auto line_ends = pair(m_pipe, m_pipe);
			Conductor *signal = draw(line_ends.first, line_ends.second);
			signal->setMedium(TerminalData::Signal);
			ConductorProperties thin = signal->properties();
			thin.cond_size = 1;
			signal->setProperties(thin);
			QCOMPARE(clickWidth(signal, false), Conductor::min_click_width);
			QCOMPARE(clickWidth(signal, true), 5.0);

				// a wide wire: as before
			const auto wire_ends = pair(m_electrical, m_electrical);
			Conductor *wire = draw(wire_ends.first, wire_ends.second);
			ConductorProperties wide = wire->properties();
			wide.cond_size = 4;
			wire->setProperties(wide);
			QCOMPARE(clickWidth(wire, false), 1.0);
			QCOMPARE(clickWidth(wire, true), 5.0);
		}

			// An electrical conductor is saved exactly as before: no medium
		void anElectricalConductorIsSavedAsBefore()
		{
			const auto ends = pair(m_electrical, m_electrical);
			Conductor *wire = draw(ends.first, ends.second);
			QHash<Terminal *, int> ids;
			QDomDocument doc;
			QVERIFY(!wire->toXml(doc, ids, {}).hasAttribute(QStringLiteral("medium")));
		}
};

QET_APP_TEST_MAIN(tst_conductormedium)
#include "tst_conductormedium.moc"

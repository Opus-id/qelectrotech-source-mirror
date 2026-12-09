// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "diagramevent/diagrameventaddlineend.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidorientation.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"

#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QPointer>
#include <QSettings>
#include <QUndoStack>

// The tool "Line end" of the "P&ID" toolbar (step 9b-2d): a click on a free
// end puts there, in its place, an arrow, an off-page connector or a limit
// of supply, the arrival or the departure after the direction of flow when
// it is known, else after the way the line was drawn. The symbol takes the
// way of the free end, its top up or on the left; the pipe keeps its route
// and its data; one undo step.
class tst_pidlineendtool : public QObject
{
	Q_OBJECT

		// A symbol 20 x 20 of link type @p link with the terminals
		// @p terminals, and the attributes @p extra on its definition
	static QDomElement symbol(QDomDocument &doc, const QString &uuid, const QString &link,
							  const QString &extra, const QString &terminals)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"%4\" %2 "
			"width=\"20\" height=\"20\" hotspot_x=\"10\" hotspot_y=\"10\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<rect x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" style=\"line-style:normal;"
			"line-weight:normal;filling:white;color:black\" antialias=\"false\"/>"
			"%3</description></definition>").arg(uuid, extra, terminals, link));
		return doc.documentElement();
	}

	static QString nozzle(const QString &name, int x, const QString &facing, const QString &flow = QString())
	{
		const QString role = flow.isEmpty() ? QString() : QStringLiteral(" pid_flow_role=\"%1\"").arg(flow);
		return QStringLiteral("<terminal name=\"%1\" x=\"%2\" y=\"0\" orientation=\"%3\" "
							  "type=\"Generic\" medium=\"pipe\"%4/>").arg(name).arg(x).arg(facing, role);
	}

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/ends"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/ends/") + file, m_project);
	}

	static QString path(const QString &file) { return QStringLiteral("embed://import/ends/") + file; }

	Element *place(const ElementsLocation &location, const QPointF &pos, qreal rotation = 0)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		element->setRotation(rotation);
		m_folio->addItem(element);
		element->setPos(pos);
		return element;
	}

	void setRole(const QString &role, const QString &location)
	{
		PidCodification codification = m_project->pidCodification();
		if (location.isEmpty()) codification.tool_symbols.remove(role);
		else codification.tool_symbols.insert(role, location);
		m_project->setPidCodification(codification);
	}

	static Terminal *terminalNamed(const Element *element, const QString &name)
	{
		for (Terminal *t : element->terminals()) {
			if (t->name() == name) return t;
		}
		return nullptr;
	}

		// The symbol at @p location on the folio whose nozzle is at @p dock
	Element *symbolAt(const ElementsLocation &location, const QPointF &dock) const
	{
		for (Element *element : m_folio->elements()) {
			if (element->location() != location) continue;
			for (Terminal *t : element->terminals()) {
				if (QLineF(t->dockConductor(), dock).length() < 0.5) return element;
			}
		}
		return nullptr;
	}

		// A pipe from @p from to @p to, line number W01
	static Conductor *pipe(Terminal *from, Terminal *to)
	{
		Conductor *line = from->connectTo(to);
		if (line) {
			ConductorProperties properties = line->properties();
			properties.m_pipe.line_number = QStringLiteral("W01");
			line->setProperties(properties);
		}
		return line;
	}

	void mouse(QEvent::Type type, const QPointF &at, Qt::MouseButton button, Qt::MouseButtons buttons)
	{
		QGraphicsSceneMouseEvent event(type);
		event.setScenePos(at);
		event.setButton(button);
		event.setButtons(buttons);
		QCoreApplication::sendEvent(m_folio, &event);
	}

	void click(const QPointF &at, Qt::MouseButton button = Qt::LeftButton)
	{
		mouse(QEvent::GraphicsSceneMousePress, at, button, button);
		mouse(QEvent::GraphicsSceneMouseRelease, at, button, Qt::NoButton);
	}

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
	ElementsLocation m_equipment, m_pump, m_free_end, m_arrow_in, m_arrow_out, m_page_in, m_page_out,
			m_limit_in, m_limit_out;
	qreal m_y = 0;

	private slots:
		void initTestCase()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("ends"), NamesList());
			QDomDocument a, b, c, d, e, f, g, h, i;
			const QString simple = QStringLiteral("simple");
			m_equipment = add("equipment.elmt", symbol(a, "c1111111-1111-1111-1111-111111111111", simple,
				"pid_family=\"equipment\"", nozzle("N1", -10, "w") + nozzle("N2", 10, "e")));
				// A pump: the fluid comes in at N1, goes out at N2
			m_pump = add("pump.elmt", symbol(b, "c2222222-2222-2222-2222-222222222222", simple,
				"pid_family=\"equipment\"", nozzle("N1", -10, "w", "in") + nozzle("N2", 10, "e", "out")));
			m_free_end = add("freeend.elmt", symbol(c, "c3333333-3333-3333-3333-333333333333", simple,
				"pid_family=\"pipe\" pid_role=\"free_end\"", nozzle("N1", 0, "w")));
				// As in the library: an arrival gives the fluid to the line
				// (its nozzle to the east), a departure takes it (to the west)
			m_arrow_in = add("arrowin.elmt", symbol(d, "c4444444-4444-4444-4444-444444444444", simple,
				"pid_family=\"pipe\"", nozzle("N1", 0, "e", "out")));
			m_arrow_out = add("arrowout.elmt", symbol(e, "c5555555-5555-5555-5555-555555555555", simple,
				"pid_family=\"pipe\"", nozzle("N1", 0, "w", "in")));
			m_page_in = add("pagein.elmt", symbol(f, "c6666666-6666-6666-6666-666666666666",
				QStringLiteral("previous_report"), "pid_family=\"pipe\"", nozzle("N1", 0, "e", "out")));
			m_page_out = add("pageout.elmt", symbol(g, "c7777777-7777-7777-7777-777777777777",
				QStringLiteral("next_report"), "pid_family=\"pipe\"", nozzle("N1", 0, "w", "in")));
			m_limit_in = add("limitin.elmt", symbol(h, "c8888888-8888-8888-8888-888888888888", simple,
				"pid_family=\"pipe\"", nozzle("N1", 0, "e", "out")));
			m_limit_out = add("limitout.elmt", symbol(i, "c9999999-9999-9999-9999-999999999999", simple,
				"pid_family=\"pipe\"", nozzle("N1", 0, "w", "in")));
			QVERIFY(m_equipment.exist() && m_pump.exist() && m_free_end.exist() && m_arrow_in.exist()
					&& m_arrow_out.exist() && m_page_in.exist() && m_page_out.exist() && m_limit_in.exist()
					&& m_limit_out.exist());
			m_folio = m_project->addNewDiagram();
		}

		void init()
		{
			setRole(PidCodification::freeEndRole(), path("freeend.elmt"));
			setRole(QStringLiteral("arrow_inlet"), path("arrowin.elmt"));
			setRole(QStringLiteral("arrow_outlet"), path("arrowout.elmt"));
			setRole(QStringLiteral("off_page_inlet"), path("pagein.elmt"));
			setRole(QStringLiteral("off_page_outlet"), path("pageout.elmt"));
			setRole(QStringLiteral("limit_inlet"), path("limitin.elmt"));
			setRole(QStringLiteral("limit_outlet"), path("limitout.elmt"));
		}

		void cleanupTestCase()
		{
			delete m_project;
		}

			// The six symbols: settings of the project, written in its file
			// and in its CSV of presentation; a kind is offered when both
			// of its symbols are set
		void theSymbolsAreSettingsOfTheProject()
		{
			PidCodification codification;
			for (const QString &role : PidCodification::lineEndRoles()) {
				QVERIFY(PidCodification::toolSymbolRoles().contains(role));
				codification.tool_symbols.insert(role, QStringLiteral("custom://pid/50_pipe_ends/") + role);
			}
			QCOMPARE(PidCodification::lineEndRoles().size(), 6);
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(codification.toXml(doc));
			PidCodification read;
			read.fromXml(holder);
			const QString csv = codification.presentationToCsv();
			int skipped = 0;
			const PidCodification back = PidCodification::fromCsv(csv, &skipped);
			QCOMPARE(skipped, 0);
			for (const QString &role : PidCodification::lineEndRoles()) {
				QCOMPARE(read.toolSymbol(role), codification.toolSymbol(role));
				QCOMPARE(back.toolSymbol(role), codification.toolSymbol(role));
				QVERIFY(csv.contains(QStringLiteral("tool_symbol;") + role + QLatin1Char(';')));
			}

			using Kind = DiagramEventAddLineEnd::Kind;
			QCOMPARE(DiagramEventAddLineEnd::role(Kind::OffPage, true), QStringLiteral("off_page_outlet"));
			QCOMPARE(DiagramEventAddLineEnd::role(Kind::Limit, false), QStringLiteral("limit_inlet"));
			QVERIFY(DiagramEventAddLineEnd::isSet(m_folio, Kind::Arrow));
			setRole(QStringLiteral("limit_outlet"), QString());
			QVERIFY(!DiagramEventAddLineEnd::isSet(m_folio, Kind::Limit));
		}

			// The last kind chosen, on the computer; one the project does not
			// set gives way to the first one it sets
		void theButtonRemembersTheLastKind()
		{
			using Kind = DiagramEventAddLineEnd::Kind;
			const QVariant before = QSettings().value(QStringLiteral("pidlineends/last"));
			DiagramEventAddLineEnd::rememberKind(Kind::Limit);
			QCOMPARE(int(DiagramEventAddLineEnd::lastKind(m_folio)), int(Kind::Limit));
			setRole(QStringLiteral("limit_inlet"), QString());
			QCOMPARE(int(DiagramEventAddLineEnd::lastKind(m_folio)), int(Kind::Arrow));
			setRole(QStringLiteral("arrow_inlet"), QString());
			QCOMPARE(int(DiagramEventAddLineEnd::lastKind(m_folio)), int(Kind::OffPage));
			if (before.isValid()) QSettings().setValue(QStringLiteral("pidlineends/last"), before);
			else QSettings().remove(QStringLiteral("pidlineends/last"));
		}

			// Drawn up to the free end, no direction of flow: a departure,
			// lying as drawn; the pipe keeps its data; one undo step
		void theEndOfTheDrawingIsADeparture()
		{
			m_y += 200;
			Element *equipment = place(m_equipment, QPointF(0, m_y));
			Element *free_end = place(m_free_end, QPointF(100, m_y));
			Terminal *end = terminalNamed(free_end, QStringLiteral("N1"));
			QVERIFY(pipe(terminalNamed(equipment, QStringLiteral("N2")), end));
			bool from_flow = true;
			QVERIFY(DiagramEventAddLineEnd::isDeparture(end, &from_flow));
			QVERIFY(!from_flow);

			const QPointF dock = end->dockConductor();
			const int steps = m_folio->undoStack().count();
			QString message;
			Element *placed = DiagramEventAddLineEnd::place(m_folio, end, DiagramEventAddLineEnd::Kind::Arrow,
															&message);
			QVERIFY2(placed, qPrintable(message));
			QCOMPARE(placed->location(), m_arrow_out);
			QVERIFY(message.contains(QStringLiteral("departure")));
			QCOMPARE(m_folio->undoStack().count(), steps + 1);
			Terminal *n1 = terminalNamed(placed, QStringLiteral("N1"));
			QCOMPARE(n1->dockConductor(), dock);
			QCOMPARE(n1->orientation(), Qet::West);
			QVERIFY(!placed->hasHorizontalMirror());
			QCOMPARE(n1->conductors().size(), 1);
			QCOMPARE(n1->conductors().first()->properties().m_pipe.line_number, QStringLiteral("W01"));
			QVERIFY(!m_folio->elements().contains(free_end));

			m_folio->undoStack().undo();
			QVERIFY(!m_folio->elements().contains(placed));
			QVERIFY(m_folio->elements().contains(free_end));
			QCOMPARE(end->conductors().size(), 1);
			m_folio->undoStack().redo();
			QVERIFY(m_folio->elements().contains(placed));
		}

			// Drawn from the free end: an arrival; on the right of the line,
			// mirrored, its top still up
		void theStartOfTheDrawingIsAnArrival()
		{
			m_y += 200;
			Element *equipment = place(m_equipment, QPointF(0, m_y));
			Element *free_end = place(m_free_end, QPointF(100, m_y));
			Terminal *end = terminalNamed(free_end, QStringLiteral("N1"));
			QVERIFY(pipe(end, terminalNamed(equipment, QStringLiteral("N2"))));
			QVERIFY(!DiagramEventAddLineEnd::isDeparture(end));
			const QPointF dock = end->dockConductor();
			QString message;
			Element *placed = DiagramEventAddLineEnd::place(m_folio, end, DiagramEventAddLineEnd::Kind::Limit,
															&message);
			QVERIFY2(placed, qPrintable(message));
			QCOMPARE(placed->location(), m_limit_in);
			QVERIFY(message.contains(QStringLiteral("arrival")));
			Terminal *n1 = terminalNamed(placed, QStringLiteral("N1"));
			QCOMPARE(n1->dockConductor(), dock);
			QCOMPARE(n1->orientation(), Qet::West);
			QVERIFY(placed->hasHorizontalMirror());
			QVERIFY(!placed->hasVerticalMirror());
			QVERIFY(!PidOrientation::isStanding(placed));
		}

			// A line which goes up to its end: standing, its top on the left
		void aVerticalLineGivesAStandingSymbol()
		{
			m_y += 200;
				// The nozzle N1 of the equipment faces north, the free end
				// above it faces south
			Element *equipment = place(m_equipment, QPointF(0, m_y), 90);
			Element *free_end = place(m_free_end, QPointF(0, m_y - 100), 270);
			Terminal *end = terminalNamed(free_end, QStringLiteral("N1"));
			QCOMPARE(end->orientation(), Qet::South);
			QVERIFY(pipe(end, terminalNamed(equipment, QStringLiteral("N1"))));
			QString message;
			Element *placed = DiagramEventAddLineEnd::place(m_folio, end, DiagramEventAddLineEnd::Kind::Arrow,
															&message);
			QVERIFY2(placed, qPrintable(message));
			QCOMPARE(placed->location(), m_arrow_in);
			QCOMPARE(terminalNamed(placed, QStringLiteral("N1"))->orientation(), Qet::South);
			QVERIFY(PidOrientation::isStanding(placed));
			QCOMPARE(qRound(placed->rotation()), 270);
		}

			// The direction of flow known goes before the way it was drawn:
			// drawn from the free end, but the pump sends the fluid there
		void theDirectionOfFlowGoesFirst()
		{
			m_y += 200;
			Element *pump = place(m_pump, QPointF(0, m_y));
			Element *free_end = place(m_free_end, QPointF(100, m_y));
			Terminal *end = terminalNamed(free_end, QStringLiteral("N1"));
			QVERIFY(pipe(end, terminalNamed(pump, QStringLiteral("N2"))));
			bool from_flow = false;
			QVERIFY(DiagramEventAddLineEnd::isDeparture(end, &from_flow));
			QVERIFY(from_flow);
			QString message;
			Element *placed = DiagramEventAddLineEnd::place(m_folio, end,
															DiagramEventAddLineEnd::Kind::OffPage, &message);
			QVERIFY2(placed, qPrintable(message));
			QCOMPARE(placed->location(), m_page_out);
			QVERIFY(message.contains(QStringLiteral("goes out")));
		}

			// Nothing without its symbol, nor away from a free end
		void refusals()
		{
			m_y += 200;
			Element *equipment = place(m_equipment, QPointF(0, m_y));
			Element *free_end = place(m_free_end, QPointF(100, m_y));
			Terminal *end = terminalNamed(free_end, QStringLiteral("N1"));
			QVERIFY(pipe(terminalNamed(equipment, QStringLiteral("N2")), end));
			setRole(QStringLiteral("arrow_outlet"), QString());
			const int steps = m_folio->undoStack().count();
			QString message;
			QVERIFY(!DiagramEventAddLineEnd::place(m_folio, end, DiagramEventAddLineEnd::Kind::Arrow, &message));
			QVERIFY(!message.isEmpty());
			QCOMPARE(m_folio->undoStack().count(), steps);
			QVERIFY(m_folio->elements().contains(free_end));
				// A nozzle of equipment is no free end; nor an empty place
			QVERIFY(!DiagramEventAddLineEnd::freeEndAt(m_folio, terminalNamed(equipment, QStringLiteral("N1"))
														->dockConductor()));
			QVERIFY(!DiagramEventAddLineEnd::freeEndAt(m_folio, QPointF(500, m_y + 50)));
				// On the symbol of the free end, or near its nozzle
			QCOMPARE(DiagramEventAddLineEnd::freeEndAt(m_folio, QPointF(105, m_y + 5)), end);
			QCOMPARE(DiagramEventAddLineEnd::freeEndAt(m_folio, end->dockConductor() + QPointF(-4, 3)), end);
		}

			// With the mouse: a click on a free end, then the next one; a
			// right click leaves the tool
		void withTheMouse()
		{
			QPointer<DiagramEventAddLineEnd> tool =
					new DiagramEventAddLineEnd(m_folio, DiagramEventAddLineEnd::Kind::Limit);
			m_folio->setEventInterface(tool);
			m_y += 200;
			Element *equipment = place(m_equipment, QPointF(0, m_y));
			Element *free_end = place(m_free_end, QPointF(100, m_y));
			Terminal *end = terminalNamed(free_end, QStringLiteral("N1"));
			QVERIFY(pipe(terminalNamed(equipment, QStringLiteral("N2")), end));
			const QPointF dock = end->dockConductor();
			mouse(QEvent::GraphicsSceneMouseMove, QPointF(105, m_y + 5), Qt::NoButton, Qt::NoButton);
			click(QPointF(105, m_y + 5));
			QVERIFY(tool);
			QVERIFY(symbolAt(m_limit_out, dock));
			tool->setKind(DiagramEventAddLineEnd::Kind::Arrow);
			click(QPointF(500, m_y + 50));
			QVERIFY(tool);
			click(QPointF(500, m_y + 50), Qt::RightButton);
			QVERIFY(!tool);
		}
};

QET_APP_TEST_MAIN(tst_pidlineendtool)
#include "tst_pidlineendtool.moc"

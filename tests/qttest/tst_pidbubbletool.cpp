// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "diagramevent/diagrameventaddbubble.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidnextpipe.h"
#include "pidorientation.h"
#include "pidtag.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "signalproperties.h"

#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QPointer>
#include <QUndoStack>

// The tool "Linked bubble" of the "P&ID" toolbar (step 9b-2d): a click on
// what is measured or controlled, a click where the bubble goes. The bubble
// of the project is placed and linked in one undo step: a signal line to a
// free signal terminal, a process connection to a free nozzle or a free end
// (closed by the blind flange), or, on a pipe, the instrument tap of the
// project put there and a process connection to it. Nothing for a wire nor
// an electrical symbol.
class tst_pidbubbletool : public QObject
{
	Q_OBJECT

		// A symbol 20 x 20 with the terminals @p terminals, and the
		// attributes @p extra on its definition
	static QDomElement symbol(QDomDocument &doc, const QString &uuid, const QString &extra,
							  const QString &terminals)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %2 "
			"width=\"20\" height=\"20\" hotspot_x=\"10\" hotspot_y=\"10\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<rect x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" style=\"line-style:normal;"
			"line-weight:normal;filling:white;color:black\" antialias=\"false\"/>"
			"%3</description></definition>").arg(uuid, extra, terminals));
		return doc.documentElement();
	}

	static QString terminal(const QString &name, int x, int y, const QString &facing,
							const QString &medium)
	{
		const QString attr = medium.isEmpty() ? QString() : QStringLiteral(" medium=\"%1\"").arg(medium);
		return QStringLiteral("<terminal name=\"%1\" x=\"%2\" y=\"%3\" orientation=\"%4\" "
							  "type=\"Generic\"%5/>").arg(name).arg(x).arg(y).arg(facing, attr);
	}

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/bubble"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/bubble/") + file, m_project);
	}

	static QString path(const QString &file) { return QStringLiteral("embed://import/bubble/") + file; }

	Element *place(const ElementsLocation &location, const QPointF &pos)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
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

	QList<Element *> bubbles() const
	{
		QList<Element *> found;
		for (Element *element : m_folio->elements()) {
			if (element->location() == m_bubble) found << element;
		}
		return found;
	}

	QList<Element *> taps() const
	{
		QList<Element *> found;
		for (Element *element : m_folio->elements()) {
			if (element->location() == m_tap) found << element;
		}
		return found;
	}

	static bool isProcessConnection(const Conductor *line)
	{
		return line && line->medium() == TerminalData::Signal
				&& line->properties().m_signal.signal_type == SignalProperties::ProcessConnection;
	}

		// A pipe between two symbols on a row of its own: from (10, y) to
		// (190, y), line number W01
	Conductor *pipeRow()
	{
		m_y += 200;
		Element *a = place(m_pipe_symbol, QPointF(0, m_y));
		Element *b = place(m_pipe_symbol, QPointF(200, m_y));
		Conductor *pipe = terminalNamed(a, QStringLiteral("N2"))->connectTo(terminalNamed(b, QStringLiteral("N1")));
		if (pipe) {
			ConductorProperties properties = pipe->properties();
			properties.m_pipe.line_number = QStringLiteral("W01");
			pipe->setProperties(properties);
		}
		return pipe;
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
	ElementsLocation m_bubble, m_tap, m_pipe_symbol, m_actuator, m_vessel, m_electric, m_free_end,
			m_flange;
	qreal m_y = 0;

	private slots:
		void initTestCase()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("bubble"), NamesList());
			QDomDocument a, b, c, d, e, f, g, h;
				// The bubble: S1 above, S2 below
			m_bubble = add("bubble.elmt", symbol(a, "b1111111-1111-1111-1111-111111111111",
				"pid_family=\"instrument\" pid_class=\"instrument\"",
				terminal("S1", 0, -10, "n", "signal") + terminal("S2", 0, 10, "s", "signal")));
				// The instrument tap: the line through, its signal terminal above
			m_tap = add("tap.elmt", symbol(b, "b2222222-2222-2222-2222-222222222222",
				"pid_family=\"instrument\" pid_role=\"junction\" pid_run=\"N1 N2\"",
				terminal("N1", -10, 0, "w", "pipe") + terminal("N2", 10, 0, "e", "pipe")
				+ terminal("S1", 0, -10, "n", "signal")));
			m_pipe_symbol = add("pipe.elmt", symbol(c, "b3333333-3333-3333-3333-333333333333",
				"pid_family=\"equipment\"",
				terminal("N1", -10, 0, "w", "pipe") + terminal("N2", 10, 0, "e", "pipe")));
			m_actuator = add("actuator.elmt", symbol(d, "b4444444-4444-4444-4444-444444444444",
				"pid_family=\"valve\"", terminal("S1", 0, -10, "n", "signal")));
			m_vessel = add("vessel.elmt", symbol(e, "b5555555-5555-5555-5555-555555555555",
				"pid_family=\"equipment\"", terminal("N1", -10, 0, "w", "pipe")));
			m_electric = add("electric.elmt", symbol(f, "b6666666-6666-6666-6666-666666666666", QString(),
				terminal("1", -10, 0, "w", QString()) + terminal("2", 10, 0, "e", QString())));
			m_free_end = add("freeend.elmt", symbol(g, "b7777777-7777-7777-7777-777777777777",
				"pid_family=\"pipe\" pid_role=\"free_end\"", terminal("N1", 0, 0, "w", "pipe")));
			m_flange = add("flange.elmt", symbol(h, "b8888888-8888-8888-8888-888888888888",
				"pid_family=\"pipe\" pid_role=\"closure\"",
				terminal("N1", 0, 0, "w", "pipe") + terminal("S1", 0, 0, "e", "signal")));
			QVERIFY(m_bubble.exist() && m_tap.exist() && m_pipe_symbol.exist() && m_actuator.exist()
					&& m_vessel.exist() && m_electric.exist() && m_free_end.exist() && m_flange.exist());
			m_folio = m_project->addNewDiagram();
		}

		void init()
		{
			setRole(PidCodification::bubbleRole(), path("bubble.elmt"));
			setRole(PidCodification::instrumentTapRole(), path("tap.elmt"));
			setRole(PidCodification::blindFlangeRole(), path("flange.elmt"));
			PidNextPipe::set(m_project, PidNextPipe::Setting());
		}

		void cleanupTestCase()
		{
			delete m_project;
		}

			// The bubble and the instrument tap: symbols a tool places, set by
			// the project, written in its file and in its CSV of presentation
		void theSymbolsAreSettingsOfTheProject()
		{
			QVERIFY(PidCodification::toolSymbolRoles().contains(QStringLiteral("bubble")));
			QVERIFY(PidCodification::toolSymbolRoles().contains(QStringLiteral("instrument_tap")));
			const QString bubble = QStringLiteral("custom://pid/88_instruments/instrument_bubble.elmt");
			const QString tap = QStringLiteral("custom://pid/88_instruments/instrument_tap.elmt");
			PidCodification codification;
			codification.tool_symbols.insert(PidCodification::bubbleRole(), bubble);
			codification.tool_symbols.insert(PidCodification::instrumentTapRole(), tap);
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(codification.toXml(doc));
			PidCodification read;
			read.fromXml(holder);
			QCOMPARE(read.toolSymbol(PidCodification::bubbleRole()), bubble);
			QCOMPARE(read.toolSymbol(PidCodification::instrumentTapRole()), tap);
			const QString csv = codification.presentationToCsv();
			QVERIFY(csv.contains(QStringLiteral("tool_symbol;bubble;") + bubble));
			QVERIFY(csv.contains(QStringLiteral("tool_symbol;instrument_tap;") + tap));
			int skipped = 0;
			const PidCodification back = PidCodification::fromCsv(csv, &skipped);
			QCOMPARE(back.toolSymbol(PidCodification::bubbleRole()), bubble);
			QCOMPARE(back.toolSymbol(PidCodification::instrumentTapRole()), tap);
			QCOMPARE(skipped, 0);
		}

			// A free signal terminal: a signal line from the bubble, one
			// undo step for both
		void aSignalTerminalTakesASignalLine()
		{
			m_y += 200;
			Element *actuator = place(m_actuator, QPointF(0, m_y));
			Terminal *s1 = terminalNamed(actuator, QStringLiteral("S1"));
			const DiagramEventAddBubble::Target target =
					DiagramEventAddBubble::targetAt(m_folio, s1->dockConductor() + QPointF(3, 0));
			QCOMPARE(int(target.link), int(DiagramEventAddBubble::Link::Signal));
			QCOMPARE(target.terminal.data(), s1);

			const int steps = m_folio->undoStack().count();
			QString message;
			Element *bubble = DiagramEventAddBubble::place(m_folio, target, QPointF(0, m_y - 80), &message);
			QVERIFY2(bubble, qPrintable(message));
			QCOMPARE(bubble->pos(), QPointF(0, m_y - 80));
			QCOMPARE(s1->conductors().size(), 1);
			Conductor *line = s1->conductors().first();
			QCOMPARE(line->medium(), TerminalData::Signal);
			QVERIFY(!isProcessConnection(line));
				// From the terminal of the bubble nearest to the actuator
			QVERIFY(line->terminal1 == terminalNamed(bubble, QStringLiteral("S2"))
					|| line->terminal2 == terminalNamed(bubble, QStringLiteral("S2")));
			QCOMPARE(m_folio->undoStack().count(), steps + 1);

			m_folio->undoStack().undo();
			QVERIFY(!bubbles().contains(bubble));
			QVERIFY(s1->conductors().isEmpty());
			m_folio->undoStack().redo();
			QVERIFY(bubbles().contains(bubble));
			QCOMPARE(s1->conductors().size(), 1);
		}

			// A click on the symbol, away from its terminals: its free signal
			// terminal
		void aSymbolClickedGivesItsSignalTerminal()
		{
			m_y += 200;
			Element *actuator = place(m_actuator, QPointF(0, m_y));
			const DiagramEventAddBubble::Target target =
					DiagramEventAddBubble::targetAt(m_folio, QPointF(6, m_y + 6));
			QCOMPARE(int(target.link), int(DiagramEventAddBubble::Link::Signal));
			QCOMPARE(target.terminal.data(), terminalNamed(actuator, QStringLiteral("S1")));
		}

			// A free nozzle: a process connection from the bubble
		void aFreeNozzleTakesAProcessConnection()
		{
			m_y += 200;
			Element *vessel = place(m_vessel, QPointF(0, m_y));
			Terminal *n1 = terminalNamed(vessel, QStringLiteral("N1"));
			const DiagramEventAddBubble::Target target =
					DiagramEventAddBubble::targetAt(m_folio, n1->dockConductor() + QPointF(-2, 2));
			QCOMPARE(int(target.link), int(DiagramEventAddBubble::Link::Process));
			const int steps = m_folio->undoStack().count();
			QString message;
			Element *bubble = DiagramEventAddBubble::place(m_folio, target, QPointF(-80, m_y - 60), &message);
			QVERIFY2(bubble, qPrintable(message));
			QCOMPARE(n1->conductors().size(), 1);
			QVERIFY(isProcessConnection(n1->conductors().first()));
			QCOMPARE(m_folio->undoStack().count(), steps + 1);
			m_folio->undoStack().undo();
			QVERIFY(n1->conductors().isEmpty());
			QVERIFY(!bubbles().contains(bubble));
		}

			// A free end: closed by the blind flange of the project, refused
			// without one
		void aFreeEndIsClosedByTheBlindFlange()
		{
			m_y += 200;
			Element *symbol = place(m_pipe_symbol, QPointF(0, m_y));
			Element *free_end = place(m_free_end, QPointF(110, m_y));
			Terminal *nozzle = free_end->terminals().first();
			QVERIFY(terminalNamed(symbol, QStringLiteral("N2"))->connectTo(nozzle));

			setRole(PidCodification::blindFlangeRole(), QString());
			DiagramEventAddBubble::Target target = DiagramEventAddBubble::targetAt(m_folio, nozzle->dockConductor());
			QVERIFY(!target.isValid());
			QVERIFY(target.refusal.contains(QStringLiteral("blind flange")));

			setRole(PidCodification::blindFlangeRole(), path("flange.elmt"));
			target = DiagramEventAddBubble::targetAt(m_folio, nozzle->dockConductor());
			QCOMPARE(int(target.link), int(DiagramEventAddBubble::Link::Process));
			const int steps = m_folio->undoStack().count();
			QString message;
			QVERIFY2(DiagramEventAddBubble::place(m_folio, target, QPointF(160, m_y - 60), &message),
					 qPrintable(message));
			QCOMPARE(m_folio->undoStack().count(), steps + 1);
			bool flanged = false;
			for (Element *element : m_folio->elements()) {
				if (element->location() == m_flange && element->isToolPlaced()) {
					flanged = true;
				}
			}
			QVERIFY(flanged);
		}

			// A pipe: the instrument tap put where clicked, the pipe cut
			// through it, its two pieces keeping its data; the process
			// connection from the tap, turned toward the bubble. One step
		void aPipeTakesAnInstrumentTap()
		{
			Conductor *pipe = pipeRow();
			QVERIFY(pipe);
			const DiagramEventAddBubble::Target target =
					DiagramEventAddBubble::targetAt(m_folio, QPointF(101, m_y + 1));
			QCOMPARE(int(target.link), int(DiagramEventAddBubble::Link::Tap));
			QVERIFY2(target.isValid(), qPrintable(target.refusal));
			QCOMPARE(target.spot.point, QPointF(100, m_y));

			const int steps = m_folio->undoStack().count();
			const int lines = m_folio->conductors().size();
			QString message;
			Element *bubble = DiagramEventAddBubble::place(m_folio, target, QPointF(100, m_y - 60), &message);
			QVERIFY2(bubble, qPrintable(message));
			QCOMPARE(taps().size(), 1);
			Element *tap = taps().first();
			Terminal *signal = terminalNamed(tap, QStringLiteral("S1"));
			QCOMPARE(signal->orientation(), Qet::North);
			QCOMPARE(signal->dockConductor(), QPointF(100, m_y - 10));
				// Two pieces of the pipe and the process connection
			QCOMPARE(m_folio->conductors().size(), lines + 2);
			for (const QString &name : {QStringLiteral("N1"), QStringLiteral("N2")}) {
				Terminal *nozzle = terminalNamed(tap, name);
				QCOMPARE(nozzle->conductors().size(), 1);
				QCOMPARE(nozzle->conductors().first()->properties().m_pipe.line_number, QStringLiteral("W01"));
			}
			QCOMPARE(signal->conductors().size(), 1);
			QVERIFY(isProcessConnection(signal->conductors().first()));
			QCOMPARE(m_folio->undoStack().count(), steps + 1);

			m_folio->undoStack().undo();
			QVERIFY(taps().isEmpty());
			QVERIFY(!bubbles().contains(bubble));
			QCOMPARE(m_folio->conductors().size(), lines);
			m_folio->undoStack().redo();
			QCOMPARE(taps().size(), 1);
			m_folio->undoStack().undo();
		}

			// A bubble below the pipe: the tap turned toward it
		void theTapFacesTheBubble()
		{
			pipeRow();
			const DiagramEventAddBubble::Target target =
					DiagramEventAddBubble::targetAt(m_folio, QPointF(100, m_y));
			QString message;
			QVERIFY2(DiagramEventAddBubble::place(m_folio, target, QPointF(100, m_y + 60), &message),
					 qPrintable(message));
			Element *tap = nullptr;
			for (Element *element : taps()) {
				if (qAbs(element->scenePos().y() - m_y) < 0.5) tap = element;
			}
			QVERIFY(tap);
			QCOMPARE(terminalNamed(tap, QStringLiteral("S1"))->orientation(), Qet::South);
			m_folio->undoStack().undo();
		}

			// Too near a nozzle, no tap set, no bubble set: refused, nothing done
		void refusals()
		{
			pipeRow();
			DiagramEventAddBubble::Target target = DiagramEventAddBubble::targetAt(m_folio, QPointF(25, m_y));
			QCOMPARE(int(target.link), int(DiagramEventAddBubble::Link::Tap));
			QVERIFY(!target.isValid());

			setRole(PidCodification::instrumentTapRole(), QString());
			target = DiagramEventAddBubble::targetAt(m_folio, QPointF(100, m_y));
			QVERIFY(!target.isValid());
			QVERIFY(target.refusal.contains(QStringLiteral("instrument tap")));
			setRole(PidCodification::instrumentTapRole(), path("tap.elmt"));

			target = DiagramEventAddBubble::targetAt(m_folio, QPointF(100, m_y));
			QVERIFY(target.isValid());
			setRole(PidCodification::bubbleRole(), QString());
			const int steps = m_folio->undoStack().count();
			QString message;
			QVERIFY(!DiagramEventAddBubble::place(m_folio, target, QPointF(100, m_y - 60), &message));
			QVERIFY(message.contains(QStringLiteral("bubble")));
			QCOMPARE(m_folio->undoStack().count(), steps);
			QVERIFY(taps().isEmpty());

				// Empty place
			target = DiagramEventAddBubble::targetAt(m_folio, QPointF(100, m_y + 100));
			QVERIFY(!target.isValid());
		}

			// The electrical drawing is left alone: a wire, a symbol with
			// electrical terminals only
		void nothingForAWireNorAnElectricalSymbol()
		{
			m_y += 200;
			Element *a = place(m_electric, QPointF(0, m_y));
			Element *b = place(m_electric, QPointF(200, m_y));
			QVERIFY(terminalNamed(a, QStringLiteral("2"))->connectTo(terminalNamed(b, QStringLiteral("1"))));
			DiagramEventAddBubble::Target target = DiagramEventAddBubble::targetAt(m_folio, QPointF(100, m_y));
			QVERIFY(!target.isValid());
			QVERIFY(target.refusal.contains(QStringLiteral("wire")));
			target = DiagramEventAddBubble::targetAt(m_folio, QPointF(200, m_y + 5));
			QVERIFY(!target.isValid());
			QVERIFY(!target.terminal);
		}

			// The unit of the "P&ID data" toolbar, nothing numbered
		void theBubbleTakesTheUnitOfTheToolbar()
		{
			PidCodification codes = m_project->pidCodification();
			codes.tag_models.insert(QStringLiteral("instrument"), QStringLiteral("{unit}-{order:2}"));
			m_project->setPidCodification(codes);
			PidNextPipe::Setting setting;
			setting.unit = QStringLiteral("U10");
			PidNextPipe::set(m_project, setting);

			m_y += 200;
			Element *actuator = place(m_actuator, QPointF(0, m_y));
			const DiagramEventAddBubble::Target target = DiagramEventAddBubble::targetAt(
						m_folio, terminalNamed(actuator, QStringLiteral("S1"))->dockConductor());
			QString message;
			Element *bubble = DiagramEventAddBubble::place(m_folio, target, QPointF(0, m_y - 80), &message);
			QVERIFY2(bubble, qPrintable(message));
			QCOMPARE(bubble->elementInformations().value(PidTag::unitKey()).toString(), QStringLiteral("U10"));
			QVERIFY(bubble->elementInformations().value(PidTag::orderKey()).toString().isEmpty());

			codes.tag_models.remove(QStringLiteral("instrument"));
			m_project->setPidCodification(codes);
		}

			// With the mouse: a click on what is measured, a click where the
			// bubble goes; the tool then waits for the next one. A right click
			// takes back the first click, a second one leaves the tool
		void withTheMouse()
		{
			QPointer<DiagramEventAddBubble> tool = new DiagramEventAddBubble(m_folio);
			m_folio->setEventInterface(tool);
			m_y += 200;
			Element *actuator = place(m_actuator, QPointF(0, m_y));
			Terminal *s1 = terminalNamed(actuator, QStringLiteral("S1"));
			const int before = bubbles().size();

			click(s1->dockConductor());
			mouse(QEvent::GraphicsSceneMouseMove, QPointF(3, m_y - 78), Qt::NoButton, Qt::NoButton);
				// The bubble which follows the mouse is no bubble of the folio
			click(QPointF(3, m_y - 78));
			QVERIFY(tool);
			QCOMPARE(bubbles().size(), before + 1);
			QCOMPARE(s1->conductors().size(), 1);
				// On the grid
			Element *placed = nullptr;
			for (Element *b : bubbles()) {
				if (QLineF(b->pos(), QPointF(0, m_y - 80)).length() < 0.5) placed = b;
			}
			QVERIFY(placed);

				// A first click taken back: nothing left of it
			m_y += 200;
			Element *other = place(m_actuator, QPointF(0, m_y));
			click(terminalNamed(other, QStringLiteral("S1"))->dockConductor());
			click(QPointF(50, m_y - 80), Qt::RightButton);
			QVERIFY(tool);
			QCOMPARE(bubbles().size(), before + 1);
			click(QPointF(50, m_y - 80), Qt::RightButton);
			QVERIFY(!tool);
			QVERIFY(terminalNamed(other, QStringLiteral("S1"))->conductors().isEmpty());
		}

			// Between the two clicks, Space makes the bubble stand or lie (step
			// 9b-2f); it is the tool's key only then, and each bubble starts lying
		void spaceMakesTheBubbleStand()
		{
				// The bubble goes where the mouse moved, then a click
			const auto placeAt = [this](const QPointF &at) {
				mouse(QEvent::GraphicsSceneMouseMove, at, Qt::NoButton, Qt::NoButton);
				click(at);
			};
			QPointer<DiagramEventAddBubble> tool = new DiagramEventAddBubble(m_folio);
			m_folio->setEventInterface(tool);
			QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
			QVERIFY(!tool->handlesShortcutOverride(&space));

			m_y += 200;
			Element *actuator = place(m_actuator, QPointF(0, m_y));
			Terminal *s1 = terminalNamed(actuator, QStringLiteral("S1"));
			click(s1->dockConductor());
			QVERIFY(tool->handlesShortcutOverride(&space));
			QCoreApplication::sendEvent(m_folio, &space);
			placeAt(QPointF(-100, m_y - 100));
			QCOMPARE(s1->conductors().size(), 1);
			Element *standing = nullptr;
			for (Element *b : bubbles()) {
				if (QLineF(b->pos(), QPointF(-100, m_y - 100)).length() < 0.5) standing = b;
			}
			QVERIFY(standing);
			QVERIFY(PidOrientation::isStanding(standing));

				// Twice: lying again
			m_y += 200;
			Element *other = place(m_actuator, QPointF(0, m_y));
			click(terminalNamed(other, QStringLiteral("S1"))->dockConductor());
			QKeyEvent again(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
			QCoreApplication::sendEvent(m_folio, &again);
			QKeyEvent back(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
			QCoreApplication::sendEvent(m_folio, &back);
			placeAt(QPointF(-100, m_y - 100));
			Element *lying = nullptr;
			for (Element *b : bubbles()) {
				if (QLineF(b->pos(), QPointF(-100, m_y - 100)).length() < 0.5) lying = b;
			}
			QVERIFY(lying);
			QVERIFY(!PidOrientation::isStanding(lying));
			QCOMPARE(qRound(lying->rotation()) % 360, 0);

				// The next bubble starts lying, whatever the last one was
			m_y += 200;
			Element *third = place(m_actuator, QPointF(0, m_y));
			click(terminalNamed(third, QStringLiteral("S1"))->dockConductor());
			QKeyEvent once(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "));
			QCoreApplication::sendEvent(m_folio, &once);
			placeAt(QPointF(-100, m_y - 100));
			m_y += 200;
			Element *fourth = place(m_actuator, QPointF(0, m_y));
			click(terminalNamed(fourth, QStringLiteral("S1"))->dockConductor());
			placeAt(QPointF(-100, m_y - 100));
			Element *last = nullptr;
			for (Element *b : bubbles()) {
				if (QLineF(b->pos(), QPointF(-100, m_y - 100)).length() < 0.5) last = b;
			}
			QVERIFY(last);
			QVERIFY(!PidOrientation::isStanding(last));
			m_folio->clearEventInterface();
		}
};

QET_APP_TEST_MAIN(tst_pidbubbletool)
#include "tst_pidbubbletool.moc"

// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "autobreakconductor.h"
#include "undocommand/addgraphicsobjectcommand.h"

#include "diagram.h"
#include "diagramcontent.h"
#include "diagramevent/diagrameventaddpipe.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidprocessconnection.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "signalproperties.h"
#include "undocommand/deleteqgraphicsitemcommand.h"

#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QPointer>
#include <QUndoStack>

// A process connection (step 6b-3c2): the thin line from the process to an
// instrument bubble, drawn in one gesture with the tool "Draw a pipe". From
// a signal terminal while the tool draws process connections, or from a
// free nozzle or a free end to a signal terminal. Two rules: a free end of a
// pipe is closed by the blind flange of the project, placed by the tool,
// and the line leaves from that flange; any other free nozzle takes the
// line itself. One undo step. The blind flange placed by the tool goes with
// the pipe it closes; one placed by hand stays.
class tst_processconnection : public QObject
{
	Q_OBJECT

		// A symbol 40 x 40 with two terminals N1 (west) and N2 (east), both
		// with the medium @p medium
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &medium)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<rect x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" style=\"line-style:normal;"
			"line-weight:normal;filling:white;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"%2\"/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\" medium=\"%2\"/>"
			"</description></definition>").arg(uuid, medium));
		return doc.documentElement();
	}

		// A free end: one nozzle N1 at its point of insertion, facing west
	static QDomElement freeEndDefinition(QDomDocument &doc)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"pid_family=\"pipe\" pid_role=\"free_end\" "
			"width=\"20\" height=\"20\" hotspot_x=\"10\" hotspot_y=\"10\">"
			"<uuid uuid=\"{a3333333-3333-3333-3333-333333333333}\"/>"
			"<names><name lang=\"en\">Free end</name></names>"
			"<description>"
			"<terminal name=\"N1\" x=\"0\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
			"</description></definition>"));
		return doc.documentElement();
	}

		// A blind flange: its nozzle N1 facing west and its signal terminal
		// S1 at the same place, facing east (step 6b-3c1); its flange on the
		// nozzle and its plate 4 units behind (step 10-d-1)
	static QDomElement blindFlangeDefinition(QDomDocument &doc)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"pid_family=\"pipe\" pid_role=\"closure\" width=\"20\" height=\"20\" hotspot_x=\"10\" hotspot_y=\"10\">"
			"<uuid uuid=\"{a5555555-5555-5555-5555-555555555555}\"/>"
			"<names><name lang=\"en\">Blind flange</name></names>"
			"<description>"
			"<line x1=\"0\" y1=\"-5\" x2=\"0\" y2=\"5\" antialias=\"false\" "
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
			"<line x1=\"4\" y1=\"-5\" x2=\"4\" y2=\"5\" antialias=\"false\" "
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
			"<terminal name=\"N1\" x=\"0\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
			"<terminal name=\"S1\" x=\"0\" y=\"0\" orientation=\"e\" type=\"Generic\" medium=\"signal\"/>"
			"</description></definition>"));
		return doc.documentElement();
	}

	static QString blindFlangePath() { return QStringLiteral("embed://import/process/blindflange.elmt"); }

		// The blind flange of the project: @p path, none when empty
	void setBlindFlange(const QString &path)
	{
		PidCodification codification = m_project->pidCodification();
		if (path.isEmpty()) {
			codification.tool_symbols.remove(PidCodification::blindFlangeRole());
		} else {
			codification.tool_symbols.insert(PidCodification::blindFlangeRole(), path);
		}
		m_project->setPidCodification(codification);
	}

		// The free end of the project: that of the tests, or none
	void setFreeEnd(bool set)
	{
		PidCodification codification = m_project->pidCodification();
		if (set) {
			codification.tool_symbols.insert(PidCodification::freeEndRole(),
											 QStringLiteral("embed://import/process/freeend.elmt"));
		} else {
			codification.tool_symbols.remove(PidCodification::freeEndRole());
		}
		m_project->setPidCodification(codification);
	}

		// The free end on the folio whose nozzle is at @p dock
	Element *freeEndAt(const QPointF &dock) const
	{
		for (Element *element : m_folio->elements()) {
			if (element->isFreeEnd()
				&& QLineF(element->terminals().first()->dockConductor(), dock).length() < 0.5) {
				return element;
			}
		}
		return nullptr;
	}

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/process"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/process/") + file, m_project);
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

		// A line to close: a symbol with its nozzle N2 piped to a free end
		// 100 to the east, and a bubble above the free end; on a row of
		// their own. The pipe has the line number W01.
	struct Line
	{
		Element *symbol = nullptr;
		Element *free_end = nullptr;
		Element *bubble = nullptr;
		Conductor *pipe = nullptr;
		Terminal *nozzle() const { return free_end->terminals().first(); }
		Terminal *signal() const { return bubble->terminals().at(1); }
	};
	Line lineWithAFreeEnd()
	{
		m_next_y += 200;
		Line line;
		line.symbol = place(m_pipe, QPointF(0, m_next_y));
		line.free_end = place(m_free_end, QPointF(110, m_next_y));
		line.bubble = place(m_signal, QPointF(150, m_next_y - 80));
		if (!line.symbol || !line.free_end || !line.bubble) return line;
		line.pipe = line.symbol->terminals().at(1)->connectTo(line.nozzle());
		if (line.pipe) {
			ConductorProperties properties = line.pipe->properties();
			properties.m_pipe.line_number = QStringLiteral("W01");
			line.pipe->setProperties(properties);
		}
		return line;
	}

		// A blind flange placed by hand (free_end holds it), its nozzle
		// piped from a symbol 100 to the west, a bubble above it; on a row
		// of their own. The pipe has the line number W02.
	Line lineWithAFlange()
	{
		m_next_y += 200;
		Line line;
		line.symbol = place(m_pipe, QPointF(0, m_next_y));
		line.free_end = place(m_flange, QPointF(110, m_next_y));
		line.bubble = place(m_signal, QPointF(150, m_next_y - 80));
		if (!line.symbol || !line.free_end || !line.bubble) return line;
		line.pipe = line.symbol->terminals().at(1)->connectTo(terminalOf(line.free_end, TerminalData::Pipe));
		if (line.pipe) {
			ConductorProperties properties = line.pipe->properties();
			properties.m_pipe.line_number = QStringLiteral("W02");
			line.pipe->setProperties(properties);
		}
		return line;
	}

		// A pipe drawn with the tool from an empty place to another: two
		// free ends (symbol: the left one, free_end: the right one)
	Line lineBetweenTwoFreeEnds()
	{
		m_next_y += 200;
		Line line;
		click(QPointF(0, m_next_y));
		click(QPointF(200, m_next_y));
		for (Element *element : m_folio->elements()) {
			if (!element->isFreeEnd()) continue;
			const QPointF dock = element->terminals().first()->dockConductor();
			if (QLineF(dock, QPointF(0, m_next_y)).length() < 0.5) line.symbol = element;
			if (QLineF(dock, QPointF(200, m_next_y)).length() < 0.5) line.free_end = element;
		}
		if (line.symbol && line.free_end && !line.free_end->terminals().first()->conductors().isEmpty()) {
			line.pipe = line.free_end->terminals().first()->conductors().first();
		}
		return line;
	}

		// A blind flange placed by hand on the free end of @p nozzle, turned
		// as it, as a double click places a symbol (autoBreakConductors())
	Element *dropFlange(Terminal *nozzle, int more_turns = 0, const ElementsLocation &symbol = {})
	{
		Element *flange = place(symbol.isNull() ? m_flange : symbol, QPointF());
		if (!flange) return nullptr;
		Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
		const int turns = (int(nozzle->orientation()) - int(n1->orientation()) + 4 + more_turns) % 4;
		flange->setRotation(90.0 * turns);
		flange->setPos(QPointF());
		flange->setPos(nozzle->dockConductor() - n1->dockConductor());
		QList<Conductor *> handled;
		QSet<Terminal *> used;
		auto *undo = new QUndoCommand();
		new AddGraphicsObjectCommand(flange, m_folio, flange->pos(), undo);
		autoBreakConductors(m_folio, flange, undo, handled, used);
		m_folio->undoStack().push(undo);
		return flange;
	}

		// The blind flange the tool placed whose nozzle is at @p dock
	Element *toolFlangeAt(const QPointF &dock) const
	{
		for (Element *element : m_folio->elements()) {
			if (!element->isToolPlaced()) continue;
			for (Terminal *t : element->terminals()) {
				if (t->medium() == TerminalData::Pipe && QLineF(t->dockConductor(), dock).length() < 0.5) {
					return element;
				}
			}
		}
		return nullptr;
	}

	static Terminal *terminalOf(const Element *element, TerminalData::Medium medium)
	{
		for (Terminal *t : element->terminals()) {
			if (t->medium() == medium) return t;
		}
		return nullptr;
	}

	void mouse(QEvent::Type type, const QPointF &at, Qt::MouseButton button, Qt::MouseButtons buttons)
	{
		QGraphicsSceneMouseEvent event(type);
		event.setScenePos(at);
		event.setButton(button);
		event.setButtons(buttons);
		QCoreApplication::sendEvent(m_folio, &event);
	}

	void click(const QPointF &at)
	{
		mouse(QEvent::GraphicsSceneMousePress, at, Qt::LeftButton, Qt::LeftButton);
		mouse(QEvent::GraphicsSceneMouseRelease, at, Qt::LeftButton, Qt::NoButton);
	}

	void move(const QPointF &at)
	{
		mouse(QEvent::GraphicsSceneMouseMove, at, Qt::NoButton, Qt::NoButton);
	}

		// A line drawn the way wires are, without the tool: the mouse
		// pressed on @p from, released at @p to
	void drag(Terminal *from, const QPointF &to)
	{
		QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
		press.setButton(Qt::LeftButton);
		press.setButtons(Qt::LeftButton);
		press.setScenePos(from->dockConductor());
		m_folio->sendEvent(from, &press);

		QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
		release.setButton(Qt::LeftButton);
		release.setScenePos(to);
		m_folio->sendEvent(from, &release);
	}

	void key(int k)
	{
		QKeyEvent event(QEvent::KeyPress, k, Qt::NoModifier);
		QCoreApplication::sendEvent(m_folio, &event);
	}

		// A point near @p t but not on it: 10 units below its docking point
	static QPointF nearBelow(const Terminal *t) { return t->dockConductor() + QPointF(0, 10); }

		// Deleted as the editor does when the user asks it
	void removeAsTheUser(const QList<QGraphicsItem *> &items)
	{
		m_folio->clearSelection();
		for (QGraphicsItem *item : items) item->setSelected(true);
		DiagramContent content(m_folio);
		DeleteQGraphicsItemCommand::addLonelyFreeEnds(content);
		m_folio->clearSelection();
		m_folio->undoStack().push(new DeleteQGraphicsItemCommand(m_folio, content));
	}

		// A process connection from the bubble to the free end of @p line:
		// the blind flange placed, @return it
	Element *closeFromTheBubble(const Line &line)
	{
		m_tool->setSignalType(SignalProperties::ProcessConnection);
		click(nearBelow(line.signal()));
		click(nearBelow(line.nozzle()));
		return toolFlangeAt(line.nozzle()->dockConductor());
	}

	static bool isProcessConnection(const Conductor *line)
	{
		return line && line->medium() == TerminalData::Signal
				&& line->properties().m_signal.signal_type == SignalProperties::ProcessConnection;
	}

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
	ElementsLocation m_pipe, m_signal, m_free_end, m_flange, m_vessel;
	qreal m_next_y = 0;
	QPointer<DiagramEventAddPipe> m_tool;

	private slots:
		void initTestCase()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("process"), NamesList());
			QDomDocument a, b, c, d;
			m_pipe = add("pipe.elmt", definition(a, "a2222222-2222-2222-2222-222222222222", "pipe"));
			m_signal = add("signal.elmt", definition(b, "a4444444-4444-4444-4444-444444444444", "signal"));
			m_free_end = add("freeend.elmt", freeEndDefinition(c));
			m_flange = add("blindflange.elmt", blindFlangeDefinition(d));
				// a symbol of the equipment family with one nozzle, facing west
			QDomDocument e;
			e.setContent(QStringLiteral(
				"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
				"pid_family=\"equipment\" width=\"20\" height=\"20\" hotspot_x=\"10\" hotspot_y=\"10\">"
				"<uuid uuid=\"{a6666666-6666-6666-6666-666666666666}\"/>"
				"<names><name lang=\"en\">Vessel</name></names><description>"
				"<terminal name=\"N1\" x=\"0\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
				"</description></definition>"));
			m_vessel = add("vessel.elmt", e.documentElement());
			QVERIFY(m_pipe.exist() && m_signal.exist() && m_free_end.exist() && m_flange.exist()
					&& m_vessel.exist());
			m_folio = m_project->addNewDiagram();
		}

		void init()
		{
			setBlindFlange(blindFlangePath());
			m_tool = new DiagramEventAddPipe(m_folio);
			m_folio->setEventInterface(m_tool);
			QVERIFY(m_tool);
		}

		void cleanup()
		{
			m_folio->clearEventInterface();
			QVERIFY(!m_tool);
			setFreeEnd(false);
		}

			// The blind flange: a symbol a tool places, set by the project
		void theBlindFlangeIsASettingOfTheProject()
		{
			QVERIFY(PidCodification::toolSymbolRoles().contains(QStringLiteral("blind_flange")));
			const QString flange = QStringLiteral("custom://pid/52_closures/closure_blind_flange.elmt");
			PidCodification codification;
			codification.tool_symbols.insert(PidCodification::blindFlangeRole(), flange);
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(codification.toXml(doc));
			PidCodification read;
			read.fromXml(holder);
			QCOMPARE(read.toolSymbol(PidCodification::blindFlangeRole()), flange);
			QVERIFY(codification.presentationToCsv().contains(QStringLiteral("tool_symbol;blind_flange;") + flange));
			int skipped = 0;
			const PidCodification csv = PidCodification::fromCsv(
						QStringLiteral("tool_symbol;blind_flange;") + flange + QStringLiteral("\n"), &skipped);
			QCOMPARE(csv.toolSymbol(PidCodification::blindFlangeRole()), flange);
			QCOMPARE(skipped, 0);
		}

			// Rule 2: from the bubble to a free nozzle, the line on the nozzle
			// itself, which takes no pipe any more
		void fromTheBubbleToAFreeNozzle()
		{
			m_next_y += 200;
			Element *bubble = place(m_signal, QPointF(0, m_next_y));
			Element *symbol = place(m_pipe, QPointF(200, m_next_y));
			QVERIFY(bubble && symbol);
			Terminal *signal = bubble->terminals().at(1);
			Terminal *nozzle = symbol->terminals().at(0);
			const int steps = m_folio->undoStack().index();
			const int elements = m_folio->elements().size();

			m_tool->setSignalType(SignalProperties::ProcessConnection);
			click(nearBelow(signal));
			QVERIFY(m_tool->drawsSignalLine());
				// the nozzle catches the line, shown as a thin line
			move(nearBelow(nozzle));
			QVERIFY(!m_tool->signalPreview().isEmpty());
			QCOMPARE(m_tool->signalPreviewRoute().constLast(), nozzle->dockConductor());
			click(nearBelow(nozzle));

			QCOMPARE(nozzle->conductors().size(), 1);
			Conductor *line = nozzle->conductors().first();
			QVERIFY(signal->isLinkedTo(nozzle));
			QVERIFY(isProcessConnection(line));
				// no flange: nothing placed
			QCOMPARE(m_folio->elements().size(), elements);
				// a nozzle with a process connection takes no pipe
			QVERIFY(!DiagramEventAddPipe::isFreeNozzle(nozzle));
				// one step
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QCOMPARE(nozzle->conductors().size(), 0);
			QVERIFY(DiagramEventAddPipe::isFreeNozzle(nozzle));
		}

			// Whatever the type of signal of the tool, the line from the bubble
			// to a free nozzle is a process connection, as a drag between
			// them (step 10-d-1); the tool keeps its type for the next lines
		void fromTheBubbleWhateverTheTypeOfTheTool()
		{
			m_next_y += 200;
			Element *bubble = place(m_signal, QPointF(0, m_next_y));
			Element *symbol = place(m_pipe, QPointF(200, m_next_y));
			QVERIFY(bubble && symbol);
			Terminal *signal = bubble->terminals().at(1);
			Terminal *nozzle = symbol->terminals().at(0);
			const int steps = m_folio->undoStack().index();

			m_tool->setSignalType(SignalProperties::Pneumatic);
			click(nearBelow(signal));
			QVERIFY(m_tool->drawsSignalLine());
				// the nozzle catches the line
			move(nearBelow(nozzle));
			QCOMPARE(m_tool->signalPreviewRoute().constLast(), nozzle->dockConductor());
			click(nearBelow(nozzle));
			QCOMPARE(nozzle->conductors().size(), 1);
			QVERIFY(signal->isLinkedTo(nozzle));
			QVERIFY(isProcessConnection(nozzle->conductors().first()));
			QVERIFY(!nozzle->joinsAnotherMedium());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			QCOMPARE(int(m_tool->signalType()), int(SignalProperties::Pneumatic));

				// and to a free end, closed by the blind flange
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			const QPointF dock = line.nozzle()->dockConductor();
			m_tool->setSignalType(SignalProperties::Undefined);
			click(nearBelow(line.signal()));
			click(dock + QPointF(0, 10));
			Element *flange = toolFlangeAt(dock);
			QVERIFY(flange);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QCOMPARE(s1->conductors().size(), 1);
			QVERIFY(isProcessConnection(s1->conductors().first()));
		}

			// Rule 2 the other way: from a free nozzle, a signal terminal ends
			// the line as a process connection, whatever the type of the tool
		void fromAFreeNozzleToTheBubble()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *bubble = place(m_signal, QPointF(200, m_next_y));
			QVERIFY(bubble && symbol);
			Terminal *nozzle = symbol->terminals().at(1);
			Terminal *signal = bubble->terminals().at(0);
			const int steps = m_folio->undoStack().index();

			QCOMPARE(int(m_tool->signalType()), int(SignalProperties::Undefined));
			click(nearBelow(nozzle));
			QCOMPARE(m_tool->startNozzle(), nozzle);
				// near the bubble: the thin line in place of the pipe
			move(nearBelow(signal));
			QVERIFY(!m_tool->signalPreview().isEmpty());
			QCOMPARE(m_tool->signalPreviewRoute().constLast(), signal->dockConductor());
				// away from it: the pipe again
			move(QPointF(100, m_next_y + 150));
			QVERIFY(m_tool->signalPreview().isEmpty());
			move(nearBelow(signal));
			click(nearBelow(signal));

			QCOMPARE(signal->conductors().size(), 1);
			Conductor *line = signal->conductors().first();
			QVERIFY(nozzle->isLinkedTo(signal));
			QVERIFY(isProcessConnection(line));
				// a signal line, whichever end it was drawn from
			QCOMPARE(line->terminal1, signal);
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			QVERIFY(!m_tool->startNozzle());
		}

			// Rule 1: from the bubble to a free end, which the blind flange
			// of the project closes; the line leaves from the flange
		void aFreeEndIsClosedByTheBlindFlange()
		{
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			const QPointF dock = line.nozzle()->dockConductor();
			Terminal *start = line.symbol->terminals().at(1);
			const int steps = m_folio->undoStack().index();
			const int elements = m_folio->elements().size();

			Element *flange = closeFromTheBubble(line);
			QVERIFY(flange);
				// the free end gone, the flange in its place, turned the same way
			QVERIFY(!line.free_end->scene());
			QCOMPARE(m_folio->elements().size(), elements);
			Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QCOMPARE(n1->orientation(), Qet::West);
				// the pipe goes on to it, its data kept
			QCOMPARE(start->conductors().size(), 1);
			Conductor *pipe = start->conductors().first();
			QVERIFY(start->isLinkedTo(n1));
			QCOMPARE(pipe->properties().m_pipe.line_number, QStringLiteral("W01"));
				// the process connection from its signal terminal
			QVERIFY(s1->isLinkedTo(line.signal()));
			QVERIFY(isProcessConnection(s1->conductors().first()));
			QVERIFY(QLineF(s1->dockConductor(), dock).length() < 0.01);

				// one step
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QVERIFY(line.free_end->scene());
			QVERIFY(!flange->scene());
			QVERIFY(start->isLinkedTo(line.nozzle()));
			QCOMPARE(line.signal()->conductors().size(), 0);
			m_folio->undoStack().redo();
			QVERIFY(!line.free_end->scene());
			QVERIFY(flange->scene());
			QVERIFY(start->isLinkedTo(n1));
			QVERIFY(s1->isLinkedTo(line.signal()));
		}

			// Rule 1 the other way: from the free end to the bubble; the free
			// end, hidden while a pipe goes on from it, is shown again while
			// the bubble catches the line
		void fromTheFreeEndToTheBubble()
		{
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			const QPointF dock = line.nozzle()->dockConductor();

			click(nearBelow(line.nozzle()));
			QVERIFY(m_tool->startsOnFreeEnd());
			QCOMPARE(line.free_end->opacity(), 0.0);
			move(nearBelow(line.signal()));
			QVERIFY(!m_tool->signalPreview().isEmpty());
			QCOMPARE(line.free_end->opacity(), 1.0);
				// it leaves out of the flange, away from the pipe
			const QList<QPointF> route = m_tool->signalPreviewRoute();
			QVERIFY(route.size() >= 2);
			QVERIFY(QLineF(route.first(), dock).length() < 0.01);
			QVERIFY(route.at(1).x() >= dock.x());
			click(nearBelow(line.signal()));

			Element *flange = toolFlangeAt(dock);
			QVERIFY(flange);
			QVERIFY(!line.free_end->scene());
			QVERIFY(terminalOf(flange, TerminalData::Signal)->isLinkedTo(line.signal()));
		}

			// No blind flange set: nothing done, the status bar says where to
			// choose one
		void withoutABlindFlangeNothingIsDrawn()
		{
			setBlindFlange(QString());
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			const int steps = m_folio->undoStack().index();

			QVERIFY(!closeFromTheBubble(line));
			QVERIFY(line.free_end->scene());
			QCOMPARE(line.signal()->conductors().size(), 0);
			QCOMPARE(m_folio->undoStack().index(), steps);
			QString message;
			QVERIFY(!PidProcessConnection::draw(line.signal(), line.nozzle(), &message));
			QVERIFY(message.contains(QStringLiteral("P&ID")));
		}

			// The blind flange placed by the tool goes with the pipe it closes,
			// its process connection with it; the process connection deleted
			// alone, it stays
		void theToolFlangeGoesWithItsPipe()
		{
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			Element *flange = closeFromTheBubble(line);
			QVERIFY(flange);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			Conductor *measure = s1->conductors().first();
			Conductor *pipe = terminalOf(flange, TerminalData::Pipe)->conductors().first();

			removeAsTheUser({measure});
			QVERIFY(flange->scene());
			m_folio->undoStack().undo();
			QVERIFY(measure->scene());

			removeAsTheUser({pipe});
			QVERIFY(!flange->scene());
			QVERIFY(!measure->scene());
			QCOMPARE(line.signal()->conductors().size(), 0);
			m_folio->undoStack().undo();
			QVERIFY(flange->scene());
			QVERIFY(measure->scene());
		}

			// A blind flange placed by hand stays when its pipe goes
		void aFlangePlacedByHandStays()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *flange = place(m_flange, QPointF(110, m_next_y));
			QVERIFY(symbol && flange);
			Conductor *pipe = symbol->terminals().at(1)->connectTo(terminalOf(flange, TerminalData::Pipe));
			QVERIFY(pipe);
			QVERIFY(!flange->isToolPlaced());
			removeAsTheUser({pipe});
			QVERIFY(flange->scene());
		}

			// The blind flange the tool placed, deleted alone, leaves the line
			// open again: a free end where it was, the same pipe to it; its
			// process connection goes with it. One step to undo.
		void deletingTheToolFlangeReopensTheLine()
		{
			setFreeEnd(true);
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			const QPointF dock = line.nozzle()->dockConductor();
			Terminal *start = line.symbol->terminals().at(1);
			Element *flange = closeFromTheBubble(line);
			QVERIFY(flange);
			const int steps = m_folio->undoStack().index();

			removeAsTheUser({flange});
			QVERIFY(!flange->scene());
			Element *free_end = freeEndAt(dock);
			QVERIFY(free_end);
			Terminal *nozzle = free_end->terminals().first();
			QCOMPARE(nozzle->orientation(), Qet::West);
			QVERIFY(start->isLinkedTo(nozzle));
			QCOMPARE(start->conductors().first()->properties().m_pipe.line_number, QStringLiteral("W01"));
			QCOMPARE(line.signal()->conductors().size(), 0);

			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QVERIFY(flange->scene());
			QVERIFY(!free_end->scene());
			QVERIFY(start->isLinkedTo(terminalOf(flange, TerminalData::Pipe)));
			QCOMPARE(line.signal()->conductors().size(), 1);
		}

			// A closure placed by hand the same; without a free end set, the
			// pipe goes with it, as before; picked with its pipe, both go
		void deletingAClosureReopensTheLine()
		{
			setFreeEnd(true);
			Line line = lineWithAFlange();
			QVERIFY(line.pipe);
			Terminal *start = line.symbol->terminals().at(1);
			const QPointF dock = terminalOf(line.free_end, TerminalData::Pipe)->dockConductor();
			removeAsTheUser({line.free_end});
			Element *free_end = freeEndAt(dock);
			QVERIFY(free_end);
			QVERIFY(start->isLinkedTo(free_end->terminals().first()));
			QCOMPARE(start->conductors().first()->properties().m_pipe.line_number, QStringLiteral("W02"));

			line = lineWithAFlange();
			QVERIFY(line.pipe);
			removeAsTheUser({line.free_end, line.pipe});
			QCOMPARE(line.symbol->terminals().at(1)->conductors().size(), 0);
			QVERIFY(!freeEndAt(terminalOf(line.free_end, TerminalData::Pipe)->dockConductor()));

			setFreeEnd(false);
			line = lineWithAFlange();
			QVERIFY(line.pipe);
			removeAsTheUser({line.free_end});
			QCOMPARE(line.symbol->terminals().at(1)->conductors().size(), 0);
		}

			// The signal terminal of a closure takes one line, a process
			// connection, whatever the type of signal of the tool (step
			// 10-d-1), which keeps its type
		void theSignalTerminalOfAClosureTakesOneProcessConnection()
		{
			const Line line = lineWithAFlange();
			QVERIFY(line.pipe);
			Terminal *s1 = terminalOf(line.free_end, TerminalData::Signal);

			m_tool->setSignalType(SignalProperties::Pneumatic);
			click(nearBelow(line.signal()));
			click(nearBelow(s1));
			QCOMPARE(s1->conductors().size(), 1);
			QVERIFY(isProcessConnection(s1->conductors().first()));
			QCOMPARE(int(m_tool->signalType()), int(SignalProperties::Pneumatic));
				// full: no second line
			QVERIFY(!DiagramEventAddPipe::isFreeSignalTerminal(s1));
			QVERIFY(!line.bubble->terminals().at(0)->canBeLinkedTo(s1));
		}

			// From the signal terminal of a closure, the tool draws a process
			// connection; a drag to it gives one too
		void fromAClosureTheLineIsAProcessConnection()
		{
			Line line = lineWithAFlange();
			QVERIFY(line.pipe);
			Terminal *s1 = terminalOf(line.free_end, TerminalData::Signal);
			QCOMPARE(int(m_tool->signalType()), int(SignalProperties::Undefined));
			click(nearBelow(s1));
			QCOMPARE(m_tool->startNozzle(), s1);
			QCOMPARE(int(m_tool->signalType()), int(SignalProperties::ProcessConnection));
			click(nearBelow(line.signal()));
			QCOMPARE(s1->conductors().size(), 1);
			QVERIFY(isProcessConnection(s1->conductors().first()));

			line = lineWithAFlange();
			QVERIFY(line.pipe);
			s1 = terminalOf(line.free_end, TerminalData::Signal);
			Conductor *dragged = line.signal()->connectTo(s1);
			QVERIFY(isProcessConnection(dragged));
		}

			// Bugs found by the user (19/11): a pipe drawn from an empty place
			// to another (two free ends), a blind flange placed by hand on one
			// free end (as a double click does), then deleted alone: the line
			// must stay, open again on a free end
		void aFlangePlacedOnAFreeEndThenDeletedReopensTheLine()
		{
			setFreeEnd(true);
			const Line line = lineBetweenTwoFreeEnds();
			QVERIFY(line.pipe);
			Element *flange = dropFlange(line.free_end->terminals().first());
			QVERIFY(flange);
			Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
			QCOMPARE(n1->conductors().size(), 1);
			const QPointF dock = n1->dockConductor();
			Terminal *start = line.symbol->terminals().first();

			removeAsTheUser({flange});
			QVERIFY(start->scene());
			QCOMPARE(start->conductors().size(), 1);
			Element *free_end = freeEndAt(dock);
			QVERIFY(free_end);
			QVERIFY(start->isLinkedTo(free_end->terminals().first()));
		}

			// The same line closed at both ends: one pipe between two flanges
		void aLineClosedAtBothEnds()
		{
			setFreeEnd(true);
			const Line line = lineBetweenTwoFreeEnds();
			QVERIFY(line.pipe);
			Terminal *a = line.symbol->terminals().first();
			Element *right = dropFlange(line.free_end->terminals().first());
			QVERIFY(right);
			Element *left = dropFlange(a);
			QVERIFY(left);
			Terminal *left_n1 = terminalOf(left, TerminalData::Pipe);
			Terminal *right_n1 = terminalOf(right, TerminalData::Pipe);
			QCOMPARE(left_n1->conductors().size(), 1);
			QVERIFY(left_n1->isLinkedTo(right_n1));
		}

			// A flange dropped on a free end facing the other way (not turned
			// before the double click) turns and takes the line on; one undo
			// step puts it back as it was dropped
		void aFlangeFacingAwayTurnsOntoTheFreeEnd()
		{
			setFreeEnd(true);
			const Line line = lineBetweenTwoFreeEnds();
			QVERIFY(line.pipe);
			Terminal *a = line.symbol->terminals().first();
			Terminal *b = line.free_end->terminals().first();
			Element *right = dropFlange(b);
			QVERIFY(right);
			Terminal *right_n1 = terminalOf(right, TerminalData::Pipe);
				// the left end faces east: a flange facing west there
			const QPointF dock = a->dockConductor();
			const int steps = m_folio->undoStack().index();
			Element *left = dropFlange(a, 2);
			QVERIFY(left);
			Terminal *left_n1 = terminalOf(left, TerminalData::Pipe);
			QCOMPARE(left_n1->orientation(), Qet::East);
			QVERIFY(QLineF(left_n1->dockConductor(), dock).length() < 0.01);
			QVERIFY(left_n1->isLinkedTo(right_n1));
			QVERIFY(!a->parentElement()->scene());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QCOMPARE(left_n1->orientation(), Qet::West);
			QVERIFY(a->isLinkedTo(right_n1));
		}

			// A flange dropped on a free nozzle of a symbol, facing away:
			// it turns to face it, the two touching, and is joined to it by
			// its nozzle, with a pipe of no length (step 10-d-1)
		void aFlangeTurnsToFaceAFreeNozzle()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			QVERIFY(symbol);
			Terminal *n2 = symbol->terminals().at(1);
			const int steps = m_folio->undoStack().index();
				// N2 faces east: a flange facing east there, turned to west
			Element *flange = dropFlange(n2, 2);
			QVERIFY(flange);
			Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QCOMPARE(n1->orientation(), Qet::West);
			QVERIFY(QLineF(n1->dockConductor(), n2->dockConductor()).length() < 0.01);
			QCOMPARE(n1->conductors().size(), 1);
			QVERIFY(n2->isLinkedTo(n1));
			Conductor *pipe = n1->conductors().first();
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QVERIFY(pipe->endsTouch());
			QVERIFY(!pipe->properties().m_show_text);
				// by its nozzle, never by its signal terminal at the same place
			QCOMPARE(s1->conductors().size(), 0);
			QVERIFY(!s1->joinsAnotherMedium());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QCOMPARE(n2->conductors().size(), 0);
		}

			// Two symbols placed against each other, away from any line: joined
			// by a pipe of no length, whether the project connects by itself
			// or not (step 10-d-1)
		void twoSymbolsAgainstEachOtherAreJoined()
		{
			m_next_y += 200;
			Element *left = place(m_pipe, QPointF(0, m_next_y));
			QVERIFY(left);
			QVERIFY(!m_project->liveAutoConnect());
			Terminal *left_n2 = left->terminals().at(1);
				// its N1, facing west, against the N2 of the first one
			Element *right = dropFlange(left_n2, 2, m_pipe);
			QVERIFY(right);
			Terminal *right_n1 = right->terminals().at(0);
			QVERIFY(QLineF(right_n1->dockConductor(), left_n2->dockConductor()).length() < 0.01);
			QVERIFY(left_n2->isLinkedTo(right_n1));
			QCOMPARE(left_n2->conductors().size(), 1);
			QVERIFY(left_n2->conductors().first()->endsTouch());
				// the far nozzles stay free
			QCOMPARE(left->terminals().at(0)->conductors().size(), 0);
			QCOMPARE(right->terminals().at(1)->conductors().size(), 0);
				// moved away, they stay connected: the pipe is seen
			right->setPos(right->pos() + QPointF(60, 0));
			QVERIFY(left_n2->isLinkedTo(right_n1));
			QVERIFY(!left_n2->conductors().first()->endsTouch());
		}

			// A drag from a terminal to another, as wires are drawn, between a
			// bubble and a free nozzle: a process connection, as with the tool,
			// from either end; never a pipe between them (step 10-d-1)
		void aDragBetweenABubbleAndANozzleIsAProcessConnection()
		{
			m_next_y += 200;
			Element *bubble = place(m_signal, QPointF(0, m_next_y));
			Element *symbol = place(m_pipe, QPointF(200, m_next_y));
			QVERIFY(bubble && symbol);
			Terminal *signal = bubble->terminals().at(1);
			Terminal *nozzle = symbol->terminals().at(0);
			const int steps = m_folio->undoStack().index();

			drag(signal, nozzle->dockConductor());
			QCOMPARE(nozzle->conductors().size(), 1);
			QVERIFY(signal->isLinkedTo(nozzle));
			QVERIFY(isProcessConnection(nozzle->conductors().first()));
			QVERIFY(!nozzle->joinsAnotherMedium());
			QVERIFY(!signal->joinsAnotherMedium());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QCOMPARE(nozzle->conductors().size(), 0);

				// the other way: still a signal line, from the bubble
			drag(nozzle, signal->dockConductor());
			QCOMPARE(signal->conductors().size(), 1);
			Conductor *line = signal->conductors().first();
			QVERIFY(isProcessConnection(line));
			QCOMPARE(line->terminal1, signal);
			QVERIFY(!signal->joinsAnotherMedium());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
		}

			// The same drag to a free end: the blind flange of the project
			// closes the line, the process connection leaves from it
		void aDragFromTheBubbleToAFreeEndClosesIt()
		{
			const Line line = lineWithAFreeEnd();
			QVERIFY(line.pipe);
			const QPointF dock = line.nozzle()->dockConductor();
			Terminal *signal = line.signal();
			const int steps = m_folio->undoStack().index();
			drag(signal, dock);
			Element *flange = toolFlangeAt(dock);
			QVERIFY(flange);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QVERIFY(signal->isLinkedTo(s1));
			QVERIFY(isProcessConnection(s1->conductors().first()));
			QVERIFY(line.symbol->terminals().at(1)->isLinkedTo(terminalOf(flange, TerminalData::Pipe)));
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
		}

			// Where the nozzle and the signal terminal of a blind flange share
			// their point, a line drawn there ends on the terminal of its
			// medium: a pipe on the nozzle, a signal line on the signal
			// terminal (the flange of C01 joined the wrong way round)
		void aLineDrawnToAFlangeTakesTheTerminalOfItsMedium()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *flange = place(m_flange, QPointF(110, m_next_y));
			Element *bubble = place(m_signal, QPointF(150, m_next_y - 80));
			QVERIFY(symbol && flange && bubble);
			Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QCOMPARE(n1->dockConductor(), s1->dockConductor());

			drag(symbol->terminals().at(1), n1->dockConductor());
			QCOMPARE(n1->conductors().size(), 1);
			QCOMPARE(n1->conductors().first()->medium(), TerminalData::Pipe);
			QCOMPARE(s1->conductors().size(), 0);

			drag(bubble->terminals().at(1), s1->dockConductor());
			QCOMPARE(s1->conductors().size(), 1);
			QVERIFY(isProcessConnection(s1->conductors().first()));
			QCOMPARE(n1->conductors().size(), 1);
			QVERIFY(!n1->joinsAnotherMedium());
			QVERIFY(!s1->joinsAnotherMedium());
		}

			// The nozzle and the signal terminal of a flange are drawn either
			// side of their point: a drag released on the nozzle, beside the
			// signal terminal, still takes the terminal of its medium
		void aDragReleasedOnTheNozzleOfAFlangeTakesItsSignalTerminal()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *bubble = place(m_signal, QPointF(150, m_next_y - 80));
			QVERIFY(symbol && bubble);
			Element *flange = dropFlange(symbol->terminals().at(1));
			QVERIFY(flange);
			Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
				// a point on the nozzle which is not on the signal terminal
				// (each takes the mouse 3 units around its line of 4 units)
			QPointF on_nozzle;
			bool found = false;
			for (const qreal dx : {6.0, -6.0}) {
				const QPointF point = n1->dockConductor() + QPointF(dx, 0);
				const QList<QGraphicsItem *> there = m_folio->items(point);
				if (there.contains(n1) && !there.contains(s1)) {
					on_nozzle = point;
					found = true;
				}
			}
			QVERIFY(found);
			drag(bubble->terminals().at(0), on_nozzle);
			QCOMPARE(s1->conductors().size(), 1);
			QVERIFY(isProcessConnection(s1->conductors().first()));
			QCOMPARE(n1->conductors().size(), 1);
			QVERIFY(n1->conductors().first()->endsTouch());
		}

			// The process connection of a closure leaves through the drawing
			// of the closure (the plate of a blind flange, behind its signal
			// terminal): that is no line running over a symbol; a line which
			// ends elsewhere and runs over the flange is still said
		void theLineOfAClosureMayCrossItsOwnDrawing()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *bubble = place(m_signal, QPointF(150, m_next_y));
			Element *other = place(m_signal, QPointF(-150, m_next_y));
			QVERIFY(symbol && bubble && other);
			Element *flange = dropFlange(symbol->terminals().at(1));
			QVERIFY(flange);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QCOMPARE(s1->orientation(), Qet::East);

				// straight to the east, through the plate
			drag(bubble->terminals().at(0), s1->dockConductor());
			QCOMPARE(s1->conductors().size(), 1);
			Conductor *line = s1->conductors().first();
			QVERIFY(isProcessConnection(line));
			QVERIFY(line->traversedSymbols().isEmpty());

				// from one bubble to the other, over the symbol and the flange
			Conductor *over = other->terminals().at(1)->connectTo(bubble->terminals().at(1));
			QVERIFY(over);
			over->setPathPoints({other->terminals().at(1)->dockConductor(),
								 bubble->terminals().at(1)->dockConductor()});
			QVERIFY(over->traversedSymbols().contains(flange));
		}

			// A flange dropped against a nozzle which holds the process
			// connection of a bubble: it turns to face the nozzle, is joined
			// to it, and the process connection goes over to its signal
			// terminal, its route and its type kept; one undo step
		void aFlangeAgainstANozzleTakesItsProcessConnectionOver()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *bubble = place(m_signal, QPointF(150, m_next_y - 80));
			QVERIFY(symbol && bubble);
			Terminal *n2 = symbol->terminals().at(1);
			Terminal *signal = bubble->terminals().at(0);
			Conductor *before = PidProcessConnection::draw(signal, n2);
			QVERIFY(isProcessConnection(before));
			const QPainterPath route = before->path();
			const int steps = m_folio->undoStack().index();

			Element *flange = dropFlange(n2, 2);
			QVERIFY(flange);
			Terminal *n1 = terminalOf(flange, TerminalData::Pipe);
			Terminal *s1 = terminalOf(flange, TerminalData::Signal);
			QCOMPARE(n1->orientation(), Qet::West);
			QVERIFY(n2->isLinkedTo(n1));
			QCOMPARE(n2->conductors().size(), 1);
			QVERIFY(n2->conductors().first()->endsTouch());
			QVERIFY(!signal->isLinkedTo(n2));
			QVERIFY(signal->isLinkedTo(s1));
			QCOMPARE(s1->conductors().size(), 1);
			Conductor *after = s1->conductors().first();
			QVERIFY(isProcessConnection(after));
				// the same way (points on a straight part are dropped)
			QCOMPARE(after->path().boundingRect(), route.boundingRect());
			QVERIFY(after->path().elementCount() <= route.elementCount());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);

			m_folio->undoStack().undo();
			QVERIFY(signal->isLinkedTo(n2));
			QVERIFY(isProcessConnection(n2->conductors().first()));
			QCOMPARE(n2->conductors().size(), 1);
		}

			// A line of another medium on a terminal is marked, as long as it
			// is there: a pipe on a signal terminal, a signal line on a nozzle
			// unless it is a process connection (step 10-d-1)
		void aLineOfAnotherMediumIsMarked()
		{
			m_next_y += 200;
			Element *symbol = place(m_pipe, QPointF(0, m_next_y));
			Element *bubble = place(m_signal, QPointF(200, m_next_y));
			QVERIFY(symbol && bubble);
			Terminal *n1 = symbol->terminals().at(0);
			Terminal *n2 = symbol->terminals().at(1);
			Terminal *signal = bubble->terminals().at(0);
			QVERIFY(!n2->joinsAnotherMedium() && !signal->joinsAnotherMedium());

				// a pipe, from the nozzle, ending on the signal terminal
			Conductor *pipe = new Conductor(n2, signal);
			m_folio->addItem(pipe);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QVERIFY(signal->joinsAnotherMedium());
			QVERIFY(!n2->joinsAnotherMedium());
			QVERIFY(signal->boundingRect().contains(
						signal->mapFromScene(signal->dockConductor()) + QPointF(Terminal::keptMarkRadius, 0)));
			m_folio->removeItem(pipe);
			delete pipe;
			QVERIFY(!signal->joinsAnotherMedium());

				// a process connection on a nozzle is no mixture; another type is
			Conductor *line = PidProcessConnection::draw(bubble->terminals().at(1), n1);
			QVERIFY(isProcessConnection(line));
			QVERIFY(!n1->joinsAnotherMedium());
			ConductorProperties properties = line->properties();
			properties.m_signal.signal_type = SignalProperties::Pneumatic;
			line->setProperties(properties);
			QVERIFY(n1->joinsAnotherMedium());
			properties.m_signal.signal_type = SignalProperties::ProcessConnection;
			line->setProperties(properties);
			QVERIFY(!n1->joinsAnotherMedium());
		}

			// A safety valve is no symbol a line runs through (neither
			// pid_inline nor pid_run): the piping class of its inlet never
			// goes on to its outlet, straight valve or angle valve (C10)
		void aSymbolWhichIsNotInlineStopsTheSpec()
		{
			m_next_y += 200;
			Element *left = place(m_pipe, QPointF(0, m_next_y));
			Element *valve = place(m_pipe, QPointF(200, m_next_y));
			Element *right = place(m_pipe, QPointF(400, m_next_y));
			QVERIFY(left && valve && right);
			QVERIFY(!valve->isPipeInline());
			QVERIFY(valve->pipeRun().isEmpty());
			Conductor *inlet = left->terminals().at(1)->connectTo(valve->terminals().at(0));
			Conductor *outlet = valve->terminals().at(1)->connectTo(right->terminals().at(0));
			QVERIFY(inlet && outlet);
			QCOMPARE(inlet->inlineRun(Conductor::LineReach::Spec), QList<Conductor *>{inlet});
			QCOMPARE(inlet->inlineRun(Conductor::LineReach::Fluid), QList<Conductor *>{inlet});
		}

			// A symbol of another family with one nozzle, facing away from the
			// free end it is dropped on, is not turned: the line is never lost
		void aSymbolFacingAwayNeverLosesTheLine()
		{
			setFreeEnd(true);
			const Line line = lineBetweenTwoFreeEnds();
			QVERIFY(line.pipe);
			Terminal *a = line.symbol->terminals().first();
			Terminal *b = line.free_end->terminals().first();
			Element *right = dropFlange(b);
			QVERIFY(right);
			Terminal *right_n1 = terminalOf(right, TerminalData::Pipe);
			Element *vessel = dropFlange(a, 2, m_vessel);
			QVERIFY(vessel);
			QCOMPARE(terminalOf(vessel, TerminalData::Pipe)->orientation(), Qet::West);
			QVERIFY(a->isLinkedTo(right_n1));
		}

			// The mark of the flange placed by the tool, saved only when set
		void theMarkIsSavedOnlyWhenSet()
		{
			m_next_y += 200;
			Element *flange = place(m_flange, QPointF(0, m_next_y));
			QVERIFY(flange);
			QDomDocument doc;
			QHash<Terminal *, int> ids;
			QVERIFY(!flange->toXml(doc, ids).hasAttribute(QStringLiteral("pid_tool_placed")));
			flange->setToolPlaced(true);
			ids.clear();
			QDomElement xml = flange->toXml(doc, ids);
			QCOMPARE(xml.attribute(QStringLiteral("pid_tool_placed")), QStringLiteral("true"));

			int state = 0;
			Element *read = ElementFactory::Instance()->createElement(m_flange, nullptr, &state);
			QVERIFY(read && !state);
			QHash<int, Terminal *> terminals;
			QVERIFY(read->fromXml(xml, terminals));
			QVERIFY(read->isToolPlaced());
			delete read;
		}
};

QET_APP_TEST_MAIN(tst_processconnection)
#include "tst_processconnection.moc"

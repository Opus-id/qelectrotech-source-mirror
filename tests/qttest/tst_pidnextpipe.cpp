// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "autoconnect.h"
#include "diagram.h"
#include "diagramevent/diagrameventaddelement.h"
#include "elementsmover.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidnextpipe.h"
#include "pidtag.h"
#include "qetapp.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"

#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStatusBar>
#include <QUndoStack>

// Step 9b-2a: a pipe drawn takes what the "P&ID data" toolbar sets for the
// next pipe, where its line leaves it without (plan\conception-10h-9b2.md,
// § 1): its line first, then the size of a nozzle, then the toolbar; what
// the line or a nozzle has other than the toolbar is said, never changed.
// The kind of line only for a pipe which carries on no line. The DN of the
// toolbar goes on to the pipes without a size of its line, in the same undo
// step. Nothing for a wire, a signal line, a pipe made otherwise than drawn.
class tst_pidnextpipe : public QObject
{
	Q_OBJECT

	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &medium,
								  const QString &extra = QString())
	{
		const QString attr = medium.isEmpty() ? QString()
											  : QStringLiteral(" medium=\"%1\"").arg(medium);
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %3"
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"%2/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"%2/>"
			"</description></definition>")
			.arg(uuid, attr, extra));
		return doc.documentElement();
	}

	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_tank, m_valve, m_electrical, m_instrument;
	qreal m_next_y = 0;

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/next"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/next/") + file, &m_project);
	}

		// The symbols @p locations on a row of their own, 200 apart
	QList<Element *> row(const QList<ElementsLocation> &locations)
	{
		m_next_y += 200;
		QList<Element *> elements;
		qreal x = 0;
		for (const ElementsLocation &location : locations) {
			int state = 0;
			Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
			if (!element || state) return {};
			m_folio->addItem(element);
			element->setPos(x, m_next_y);
			elements << element;
			x += 200;
		}
		return elements;
	}

	static Terminal *nozzle(const Element *element, const QString &name)
	{
		for (Terminal *t : element->terminals()) {
			if (t->baseName() == name) return t;
		}
		return nullptr;
	}

		// What the pipe drawn from N2 of @p a to N1 of @p b says
	static Conductor *draw(const Element *a, const Element *b, QStringList *notes = nullptr)
	{
		QStringList said;
		Conductor *pipe = nozzle(a, QStringLiteral("N2"))->connectTo(nozzle(b, QStringLiteral("N1")), &said);
		if (notes) *notes = said;
		return pipe;
	}

	void setNext(const PidNextPipe::Setting &setting) { PidNextPipe::set(&m_project, setting); }

		// The ways a pipe is made by the automatic connections
	enum Joined { ByAutoConnect, ByPlacing, ByMoving };

		// A tank, a valve, a tank on a row, the pipe from the valve to the
		// second tank of fluid EU and material ST; the first tank joined to
		// the valve by @p way: the automatic connections (makeWire()), the
		// tank placed in line with the project's "auto conductor"
		// (DiagramEventAddElement::addElement()), or moved in line with it
		// (ElementsMover). @return the pipe made, nullptr for none
	Conductor *joinedTo(Joined way)
	{
		const QList<Element *> r = row({m_tank, m_valve, m_tank});
		if (r.size() != 3) return nullptr;
		Conductor *line = draw(r.at(1), r.at(2));
		ConductorProperties data = line->properties();
		data.m_pipe.fluid = QStringLiteral("EU");
		data.m_pipe.material = QStringLiteral("ST");
		line->setProperties(data);
		const qreal y = r.at(0)->pos().y();

		const bool auto_conductor = m_project.autoConductor();
		const bool auto_break = m_project.autoBreakConductor();
		const bool live = m_project.liveAutoConnect();
		m_project.setAutoConductor(way != ByAutoConnect);
		m_project.setAutoBreakConductor(false);
		m_project.setLiveAutoConnect(false);
		const auto restore = qScopeGuard([&]() {
			m_project.setAutoConductor(auto_conductor);
			m_project.setAutoBreakConductor(auto_break);
			m_project.setLiveAutoConnect(live);
		});

		Element *tank = r.at(0);
		if (way == ByAutoConnect) {
			auto *undo = new QUndoCommand();
			AutoConnect::connectOnce(m_folio, {tank}, undo);
			m_folio->undoStack().push(undo);
		} else if (way == ByMoving) {
			tank->setPos(0, y + 100);
			m_folio->clearSelection();
			tank->setSelected(true);
			ElementsMover &mover = m_folio->elementsMover();
			mover.beginMovement(m_folio);
			mover.continueMovement(QPointF(0, -100));
			mover.endMovement();
			m_folio->clearSelection();
		} else {
				// placed where the first tank stood: known by the
				// application, the tool places the symbol by its project
			m_folio->removeItem(tank);
			delete tank;
			QETApp::registerProject(&m_project);
			const auto registered = qScopeGuard([this]() { QETApp::unregisterProject(&m_project); });
			DiagramEventAddElement tool(m_tank, m_folio);
			if (!tool.pendingElement()) return nullptr;
			const QList<Element *> before = m_folio->elements();
			for (QEvent::Type type : {QEvent::GraphicsSceneMouseMove, QEvent::GraphicsSceneMousePress,
									  QEvent::GraphicsSceneMouseRelease}) {
				QGraphicsSceneMouseEvent event(type);
				event.setButton(Qt::LeftButton);
				event.setButtons(type == QEvent::GraphicsSceneMousePress ? Qt::LeftButton : Qt::NoButton);
				event.setScenePos(QPointF(0, y));
				if (type == QEvent::GraphicsSceneMouseMove) tool.mouseMoveEvent(&event);
				else if (type == QEvent::GraphicsSceneMousePress) tool.mousePressEvent(&event);
				else tool.mouseReleaseEvent(&event);
			}
			tank = nullptr;
			for (Element *element : m_folio->elements()) {
				if (!before.contains(element) && element != tool.pendingElement()) tank = element;
			}
			if (!tank) return nullptr;
		}
		const QList<Conductor *> made = nozzle(tank, QStringLiteral("N2"))->conductors();
		return made.isEmpty() ? nullptr : made.first();
	}

	private slots:
		void initTestCase()
		{
			m_folio = m_project.addNewDiagram();
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("next"), NamesList());
			QDomDocument a, b, c, d;
			m_tank = add(QStringLiteral("tank.elmt"),
						 definition(a, "e9111111-1111-1111-1111-111111111111", "pipe",
									"pid_family=\"equipment\" "));
			m_valve = add(QStringLiteral("valve.elmt"),
						  definition(b, "e9222222-2222-2222-2222-222222222222", "pipe",
									 "pid_inline=\"true\" "));
			m_electrical = add(QStringLiteral("electrical.elmt"),
							   definition(c, "e9333333-3333-3333-3333-333333333333", ""));
			m_instrument = add(QStringLiteral("instrument.elmt"),
							   definition(d, "e9444444-4444-4444-4444-444444444444", "signal"));

			PidCodification codes = m_project.pidCodification();
			PidCodification::Entry steel;
			steel.code = QStringLiteral("ST");
			steel.addSize(0, 25);
			steel.addSize(0, 50);
			steel.addSize(0, 80);
			codes.materials << steel;
			PidCodification::PipingClass a10;
			a10.code = QStringLiteral("A10");
			a10.material = QStringLiteral("ST");
			a10.nominal_pressure = QStringLiteral("10");
			codes.piping_classes << a10;
			m_project.setPidCodification(codes);
		}

		void cleanup() { setNext(PidNextPipe::Setting()); }

			// Nothing set: the pipe drawn as before
		void nothingSetNothingGiven()
		{
			const QList<Element *> r = row({m_tank, m_tank});
			Conductor *pipe = draw(r.at(0), r.at(1));
			QVERIFY(pipe);
			QVERIFY(pipe->properties().m_pipe.fluid.isEmpty());
			QVERIFY(!pipe->properties().m_pipe.hasSize());
		}

			// A pipe on its own takes it all
		void aPipeOnItsOwnTakesTheToolbar()
		{
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			next.material = QStringLiteral("ST");
			next.nominal_pressure = QStringLiteral("16");
			next.nominal = PipeDiameter::nominal(80);
			next.line_kind = QStringLiteral("secondary");
			setNext(next);
			const QList<Element *> r = row({m_tank, m_tank});
			QStringList notes;
			Conductor *pipe = draw(r.at(0), r.at(1), &notes);
			const PipeProperties &p = pipe->properties().m_pipe;
			QCOMPARE(p.fluid, QStringLiteral("EB"));
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal_pressure, QStringLiteral("16"));
			QCOMPARE(p.nominal, PipeDiameter::nominal(80));
			QCOMPARE(PipeProperties::lineKindToString(p.line_kind), QStringLiteral("secondary"));
			QVERIFY(notes.isEmpty());
		}

			// A class of the project chosen gives its material and its PN
		void aClassChosen()
		{
			setNext(PidNextPipe::withClass(PidNextPipe::Setting(), QStringLiteral("A10"),
										   m_project.pidCodification()));
			const QList<Element *> r = row({m_tank, m_tank});
			const PipeProperties &p = draw(r.at(0), r.at(1))->properties().m_pipe;
			QCOMPARE(p.piping_class, QStringLiteral("A10"));
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal_pressure, QStringLiteral("10"));
		}

			// The line wins; the toolbar fills what it leaves empty, and
			// what differs is said
		void theLineWins()
		{
			const QList<Element *> r = row({m_tank, m_valve, m_tank});
			Conductor *first = draw(r.at(0), r.at(1));
			ConductorProperties line = first->properties();
			line.m_pipe.fluid = QStringLiteral("EU");
			line.m_pipe.material = QStringLiteral("ST");
			first->setProperties(line);

			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			next.nominal_pressure = QStringLiteral("16");
			next.line_kind = QStringLiteral("secondary");
			setNext(next);
			QStringList notes;
			const PipeProperties &p = draw(r.at(1), r.at(2), &notes)->properties().m_pipe;
			QCOMPARE(p.fluid, QStringLiteral("EU"));
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal_pressure, QStringLiteral("16"));
				//It carries on a line: the kind of its line
			QCOMPARE(PipeProperties::lineKindToString(p.line_kind),
					 PipeProperties::lineKindToString(first->properties().m_pipe.line_kind));
			QCOMPARE(notes.size(), 1);
				//Said against the next pipe, the title of the panel and of
				//the toolbar, the latter hidden by default (step 10-h-ter)
			QCOMPARE(notes.first(), QStringLiteral("Fluid of the line: EU; next pipe: EB."));
		}

			// The size of a nozzle goes before the DN of the toolbar, said
		void aNozzleSizeWins()
		{
			const QList<Element *> r = row({m_tank, m_tank});
			r.at(0)->setNozzleDiameters({{QStringLiteral("N2"), PipeDiameter::nominal(50)}});
			PidNextPipe::Setting next;
			next.nominal = PipeDiameter::nominal(80);
			setNext(next);
			QStringList notes;
			const PipeProperties &p = draw(r.at(0), r.at(1), &notes)->properties().m_pipe;
			QCOMPARE(p.nominal, PipeDiameter::nominal(50));
			QCOMPARE(notes.size(), 1);
			const QString &note = notes.first();
			QVERIFY2(note.startsWith(QStringLiteral("Size of its nozzle: "))
						 && note.contains(QStringLiteral("50; next pipe: ")) && note.endsWith(QStringLiteral("80.")),
					 qPrintable(note));
		}

			// The DN of the toolbar goes on to the pipes without a size of
			// its line, in the step of the pipe drawn, undone with it
		void theDnGoesOnToTheLine()
		{
			const QList<Element *> r = row({m_tank, m_valve, m_tank});
			Conductor *first = draw(r.at(0), r.at(1));
			QVERIFY(!first->properties().m_pipe.hasSize());
			PidNextPipe::Setting next;
			next.nominal = PipeDiameter::nominal(80);
			setNext(next);
			const int before = m_folio->undoStack().count();
			QStringList notes;
			Conductor *second = draw(r.at(1), r.at(2), &notes);
			QCOMPARE(second->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(first->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(m_folio->undoStack().count(), before + 1);
			QVERIFY(!notes.isEmpty());
			m_folio->undoStack().undo();
			QVERIFY(!first->properties().m_pipe.hasSize());
		}

			// A wire and a signal line take nothing
		void wiresAndSignalLinesTakeNothing()
		{
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			next.nominal = PipeDiameter::nominal(80);
			next.line_kind = QStringLiteral("secondary");
			setNext(next);
			for (const ElementsLocation &kind : {m_electrical, m_instrument}) {
				const QList<Element *> r = row({kind, kind});
				Conductor *line = draw(r.at(0), r.at(1));
				QVERIFY(line);
				QVERIFY(line->properties().m_pipe.fluid.isEmpty());
				QVERIFY(!line->properties().m_pipe.hasSize());
			}
		}

			// A pipe made otherwise than drawn (read from a file, pasted, cut
			// in two) takes nothing from the toolbar
		void aPipeNotDrawnTakesNothing()
		{
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			next.nominal = PipeDiameter::nominal(80);
			setNext(next);
			const QList<Element *> r = row({m_tank, m_tank});
			auto *pipe = new Conductor(nozzle(r.at(0), QStringLiteral("N2")), nozzle(r.at(1), QStringLiteral("N1")));
			m_folio->addItem(pipe);
			QVERIFY(pipe->properties().m_pipe.fluid.isEmpty());
			QVERIFY(!pipe->properties().m_pipe.hasSize());
		}

			// A pipe the automatic connections make keeps the data of its
			// line, as one drawn: nothing put it back to the defaults
		void autoConnectionKeepsTheLine_data()
		{
			QTest::addColumn<int>("way");
			QTest::newRow("automatic connections") << int(ByAutoConnect);
			QTest::newRow("placed in line") << int(ByPlacing);
			QTest::newRow("moved in line") << int(ByMoving);
		}

		void autoConnectionKeepsTheLine()
		{
			QFETCH(int, way);
			Conductor *pipe = joinedTo(Joined(way));
			QVERIFY(pipe);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QCOMPARE(pipe->properties().m_pipe.fluid, QStringLiteral("EU"));
			QCOMPARE(pipe->properties().m_pipe.material, QStringLiteral("ST"));
		}

			// The automatic connections, by their three ways, follow the
			// rule of a pipe drawn: its line first, then the toolbar; what
			// differs is said for the status bar (step 9b-2a)
		void autoConnectionTakesTheToolbar_data() { autoConnectionKeepsTheLine_data(); }

		void autoConnectionTakesTheToolbar()
		{
			QFETCH(int, way);
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			next.nominal_pressure = QStringLiteral("16");
			next.nominal = PipeDiameter::nominal(80);
			setNext(next);
			QSignalSpy noted(&PidNextPipe::instance(), &PidNextPipe::noted);
			Conductor *pipe = joinedTo(Joined(way));
			QVERIFY(pipe);
			const PipeProperties &p = pipe->properties().m_pipe;
			QCOMPARE(p.fluid, QStringLiteral("EU"));
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal_pressure, QStringLiteral("16"));
			QCOMPARE(p.nominal, PipeDiameter::nominal(80));
			QCOMPARE(noted.count(), 1);
			QCOMPARE(noted.first().at(0).value<QETProject *>(), &m_project);
			const QString message = noted.first().at(1).toString();
			QVERIFY2(message.contains(QStringLiteral("EU")) && message.contains(QStringLiteral("EB")),
					 qPrintable(message));
		}

			// What is said stays in the status bar for its time: the hints
			// of a symbol placed or moved do not take its place while the bar
			// shows it, and do once it is gone (step 9b-2a)
		void aNoteStaysInTheStatusBar()
		{
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			setNext(next);
			QSignalSpy noted(&PidNextPipe::instance(), &PidNextPipe::noted);
			QVERIFY(joinedTo(ByAutoConnect));
			QCOMPARE(noted.count(), 1);
			QStatusBar bar;
			QVERIFY(!PidNextPipe::noteShownIn(&bar));
			bar.showMessage(noted.first().at(1).toString(), 10000);
			QVERIFY(PidNextPipe::noteShownIn(&bar));
			bar.showMessage(QStringLiteral("x 10 : y 20"));
			QVERIFY(!PidNextPipe::noteShownIn(&bar));
			QVERIFY(!PidNextPipe::noteShownIn(nullptr));
		}

			// A wire joined automatically takes nothing of the toolbar, and
			// nothing is said
		void aWireJoinedAutomaticallyTakesNothing()
		{
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EB");
			next.nominal = PipeDiameter::nominal(80);
			setNext(next);
			QSignalSpy noted(&PidNextPipe::instance(), &PidNextPipe::noted);
			const QList<Element *> r = row({m_electrical, m_electrical});
			auto *undo = new QUndoCommand();
			QCOMPARE(AutoConnect::connectOnce(m_folio, {r.at(0)}, undo), 1);
			m_folio->undoStack().push(undo);
			const QList<Conductor *> made = nozzle(r.at(0), QStringLiteral("N2"))->conductors();
			QCOMPARE(made.size(), 1);
			QCOMPARE(made.first()->medium(), TerminalData::Electrical);
			QVERIFY(made.first()->properties().m_pipe.fluid.isEmpty());
			QVERIFY(!made.first()->properties().m_pipe.hasSize());
			QCOMPARE(noted.count(), 0);
		}

			// A symbol placed takes the functional unit of the toolbar, when a
			// model of tag of its project labels it; nothing numbered. Not an
			// electrical symbol, not without a unit set, not a "Create
			// similar" (its copies take the unit of their model)
		void aSymbolPlacedTakesTheUnit()
		{
			QETProject project;
				// known by the application: the tool places the symbol by the
				// path of the project
			QETApp::registerProject(&project);
			const auto registered = qScopeGuard([&project]() { QETApp::unregisterProject(&project); });
			Diagram *folio = project.addNewDiagram();
			project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("unit"), NamesList());
			auto add = [&project](const QString &file, const QDomElement &definition) {
				project.embeddedElementCollection()->addElementDefinition(
							QStringLiteral("import/unit"), file, definition);
				return ElementsLocation(QStringLiteral("embed://import/unit/") + file, &project);
			};
			QDomDocument a, b;
			const ElementsLocation tank = add(QStringLiteral("tank.elmt"),
											  definition(a, "e9555555-5555-5555-5555-555555555555", "pipe",
														 "pid_family=\"equipment\" prefix=\"TK\" "));
			const ElementsLocation electrical = add(QStringLiteral("electrical.elmt"),
													definition(b, "e9666666-6666-6666-6666-666666666666", ""));
			PidCodification codes = project.pidCodification();
			codes.tag_models.insert(QStringLiteral("equipment"), QStringLiteral("{unit}-{id}{order:2}"));
			project.setPidCodification(codes);

			auto placed = [folio](ElementsLocation location, const QPointF &at,
								  const Element *like = nullptr) -> Element * {
				DiagramEventAddElement tool(location, folio);
				if (!tool.pendingElement()) return nullptr;
				if (like) tool.setLike(like);
				const QList<Element *> before = folio->elements();
				for (QEvent::Type type : {QEvent::GraphicsSceneMouseMove, QEvent::GraphicsSceneMousePress,
										  QEvent::GraphicsSceneMouseRelease}) {
					QGraphicsSceneMouseEvent event(type);
					event.setButton(Qt::LeftButton);
					event.setButtons(type == QEvent::GraphicsSceneMousePress ? Qt::LeftButton : Qt::NoButton);
					event.setScenePos(at);
					if (type == QEvent::GraphicsSceneMouseMove) tool.mouseMoveEvent(&event);
					else if (type == QEvent::GraphicsSceneMousePress) tool.mousePressEvent(&event);
					else tool.mouseReleaseEvent(&event);
				}
				for (Element *element : folio->elements()) {
					if (!before.contains(element) && element != tool.pendingElement()) return element;
				}
				return nullptr;
			};
			auto unitOf = [](const Element *element) {
				return element->elementInformations().value(PidTag::unitKey()).toString();
			};

				// no unit set: as before
			Element *first = placed(tank, QPointF(100, 100));
			QVERIFY(first);
			QVERIFY(unitOf(first).isEmpty());

			PidNextPipe::Setting next;
			next.unit = QStringLiteral("U02");
			PidNextPipe::set(&project, next);
			Element *second = placed(tank, QPointF(300, 100));
			QVERIFY(second);
			QCOMPARE(unitOf(second), QStringLiteral("U02"));
				// nothing numbered: no tag yet, rather than a part of one
				// (PidTag::label())
			QVERIFY(second->elementInformations().value(PidTag::orderKey()).toString().isEmpty());
			QVERIFY2(second->elementInformations().value(QStringLiteral("label")).toString().isEmpty(),
					 qPrintable(second->elementInformations().value(QStringLiteral("label")).toString()));
				// undone with the symbol, in one step
			folio->undoStack().undo();
			QVERIFY(!folio->elements().contains(second));

				// an electrical symbol: nothing
			Element *relay = placed(electrical, QPointF(500, 100));
			QVERIFY(relay);
			QVERIFY(unitOf(relay).isEmpty());

				// a "Create similar" of a symbol without a unit: its copies
				// are like it, the toolbar gives nothing
			Element *similar = placed(tank, QPointF(700, 100), first);
			QVERIFY(similar);
			QVERIFY(unitOf(similar).isEmpty());
		}
};

QET_APP_TEST_MAIN(tst_pidnextpipe)
#include "tst_pidnextpipe.moc"

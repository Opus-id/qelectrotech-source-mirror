// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "diagramevent/diagrameventaddpipe.h"
#include "diagramevent/diagrameventmatchapply.h"
#include "diagramtoolbarsettings.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidnextpipe.h"
#include "pidtag.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"

#include <QCoreApplication>
#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QPointer>
#include <QUndoStack>
#include <QWidget>

// Step 9b-2b: the tools Match and Apply of the "P&ID" toolbar. Match, an
// eyedropper: a click on a pipe makes its six data the setting of the next
// pipe, empty ones included; on an inline symbol, those of the side of its
// line nearest the click; on a symbol which has a tag, its unit; on a valve,
// both; one click, then the tool stops. Alt+click does the same in the tool
// Pipe and in the tool Apply. Apply: each click gives what is clicked the
// lists filled, class, material, PN, DN, fluid, kind of line, then the unit,
// as the panel does, its line following, in one undo step. Nothing for a
// wire or a signal line.
class tst_pidmatchapply : public QObject
{
	Q_OBJECT

	QWidget m_window;
	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_tank, m_valve, m_tagged_valve, m_reducer, m_relay;
	qreal m_next_y = 0;

	static PidCodification codification()
	{
		PidCodification codes;
		codes.fluids << PidCodification::Entry{QStringLiteral("EB"), QStringLiteral("Raw water"), QString()}
					 << PidCodification::Entry{QStringLiteral("EU"), QStringLiteral("Sewage"), QString()};
		PidCodification::Entry steel;
		steel.code = QStringLiteral("ST");
		steel.name = QStringLiteral("Steel");
		steel.addSize(0, 25);
		steel.addSize(0, 50);
		steel.addSize(0, 80);
		codes.materials << steel;
		PidCodification::PipingClass a10;
		a10.code = QStringLiteral("A10");
		a10.material = QStringLiteral("ST");
		a10.nominal_pressure = QStringLiteral("10");
		a10.dn_min = 25;
		a10.dn_max = 80;
		codes.piping_classes << a10;
		codes.functional_units << PidCodification::Entry{QStringLiteral("U01"), QStringLiteral("Lifting"), QString()}
							   << PidCodification::Entry{QStringLiteral("U02"), QStringLiteral("Filters"), QString()};
		codes.tag_models.insert(QStringLiteral("equipment"), QStringLiteral("{unit}-{id}{order:2}"));
		codes.tag_models.insert(QStringLiteral("valve"), QStringLiteral("{unit}-V{order:2}"));
		return codes;
	}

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

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/match"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/match/") + file, &m_project);
	}

		// The symbols @p locations on a row of their own, 200 apart, each
		// joined to the next by a pipe (a wire for electrical ones), in
		// @p pipes; the pipe between the symbols i and i + 1 runs from
		// x = 200 i + 10 to x = 200 i + 190
	QList<Element *> row(const QList<ElementsLocation> &locations, QList<Conductor *> *pipes = nullptr)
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
			if (!elements.isEmpty()) {
				Conductor *pipe = nozzle(elements.last(), QStringLiteral("N2"))
								  ->connectTo(nozzle(element, QStringLiteral("N1")));
				if (pipes) *pipes << pipe;
			}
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

	static void giveData(Conductor *pipe, const QString &fluid, const QString &material, int dn)
	{
		ConductorProperties properties = pipe->properties();
		properties.m_pipe.fluid = fluid;
		properties.m_pipe.material = material;
		properties.m_pipe.nominal = dn ? PipeDiameter::nominal(dn) : PipeDiameter();
		pipe->setProperties(properties);
	}

	static QString unitOf(const Element *element)
	{
		return element->elementInformations().value(PidTag::unitKey()).toString();
	}

	void mouse(QEvent::Type type, const QPointF &at, Qt::MouseButton button, Qt::MouseButtons buttons,
			   Qt::KeyboardModifiers modifiers)
	{
		QGraphicsSceneMouseEvent event(type);
		event.setScenePos(at);
		event.setButton(button);
		event.setButtons(buttons);
		event.setModifiers(modifiers);
		QCoreApplication::sendEvent(m_folio, &event);
	}

	void click(const QPointF &at, Qt::MouseButton button = Qt::LeftButton,
			   Qt::KeyboardModifiers modifiers = Qt::NoModifier)
	{
		mouse(QEvent::GraphicsSceneMousePress, at, button, button, modifiers);
		mouse(QEvent::GraphicsSceneMouseRelease, at, button, Qt::NoButton, modifiers);
	}

	private slots:
		void initTestCase()
		{
			m_folio = m_project.addNewDiagram();
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("match"), NamesList());
			QDomDocument a, b, c, d, e;
			m_tank = add(QStringLiteral("tank.elmt"),
						 definition(a, "ec111111-1111-1111-1111-111111111111", "pipe",
									"pid_family=\"equipment\" prefix=\"TK\" "));
			m_valve = add(QStringLiteral("valve.elmt"),
						  definition(b, "ec222222-2222-2222-2222-222222222222", "pipe",
									 "pid_inline=\"true\" "));
			m_tagged_valve = add(QStringLiteral("tagged_valve.elmt"),
								 definition(c, "ec333333-3333-3333-3333-333333333333", "pipe",
											"pid_inline=\"true\" pid_family=\"valve\" "));
			m_reducer = add(QStringLiteral("reducer.elmt"),
							definition(d, "ec444444-4444-4444-4444-444444444444", "pipe",
									   "pid_family=\"pipe\" pid_role=\"reducer\" pid_large=\"N1\" "));
			m_relay = add(QStringLiteral("relay.elmt"),
						  definition(e, "ec555555-5555-5555-5555-555555555555", ""));
			m_project.setPidCodification(codification());
		}

		void cleanup()
		{
			m_folio->clearEventInterface();
			m_folio->clearSelection();
			PidNextPipe::set(&m_project, PidNextPipe::Setting());
		}

			// A pipe clicked: its six data become the setting, the unit of
			// the setting stays; nothing on the folio
		void matchAPipe()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			ConductorProperties properties = pipes.at(0)->properties();
			properties.m_pipe.fluid = QStringLiteral("EB");
			properties.m_pipe.piping_class = QStringLiteral("A10");
			properties.m_pipe.material = QStringLiteral("ST");
			properties.m_pipe.nominal_pressure = QStringLiteral("10");
			properties.m_pipe.nominal = PipeDiameter::nominal(50);
			properties.m_pipe.line_kind = PipeProperties::lineKindFromString(QStringLiteral("secondary"));
			pipes.at(0)->setProperties(properties);
			PidNextPipe::Setting before;
			before.unit = QStringLiteral("U01");
			before.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, before);
			const int steps = m_folio->undoStack().count();

			QString message;
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(100, m_next_y), &message),
					 DiagramEventMatchApply::Outcome::Taken);
			const PidNextPipe::Setting setting = PidNextPipe::of(&m_project);
			QCOMPARE(setting.fluid, QStringLiteral("EB"));
			QCOMPARE(setting.piping_class, QStringLiteral("A10"));
			QCOMPARE(setting.material, QStringLiteral("ST"));
			QCOMPARE(setting.nominal_pressure, QStringLiteral("10"));
			QCOMPARE(setting.nominal, PipeDiameter::nominal(50));
			QCOMPARE(setting.line_kind, QStringLiteral("secondary"));
			QCOMPARE(setting.unit, QStringLiteral("U01"));
			QVERIFY2(message.contains(QStringLiteral("EB")) && message.contains(QStringLiteral("DN 50")),
					 qPrintable(message));
			QCOMPARE(m_folio->undoStack().count(), steps);
		}

			// A copy: a field the pipe has not empties the setting
		void matchCopiesTheEmptyFields()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			PidNextPipe::Setting before;
			before.fluid = QStringLiteral("EU");
			before.nominal = PipeDiameter::nominal(80);
			PidNextPipe::set(&m_project, before);
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(100, m_next_y)),
					 DiagramEventMatchApply::Outcome::Taken);
			const PidNextPipe::Setting setting = PidNextPipe::of(&m_project);
			QVERIFY(setting.fluid.isEmpty());
			QVERIFY(!setting.nominal.isSet());
			QCOMPARE(setting.line_kind, QStringLiteral("main"));
		}

			// An inline symbol: its line, on the side nearest the click
		void matchTheSideClicked()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_reducer, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 80);
			giveData(pipes.at(1), QStringLiteral("EB"), QStringLiteral("ST"), 50);
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(196, m_next_y)),
					 DiagramEventMatchApply::Outcome::Taken);
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(80));
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(204, m_next_y)),
					 DiagramEventMatchApply::Outcome::Taken);
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(50));
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
		}

			// A symbol which has a tag gives its unit; a valve, its line too
		void matchASymbolWithATag()
		{
			QList<Conductor *> pipes;
			const QList<Element *> r = row({m_tank, m_tagged_valve, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EU"), QStringLiteral("ST"), 50);
			DiagramContext info = r.at(0)->elementInformations();
			info.addValue(PidTag::unitKey(), QStringLiteral("U02"));
			r.at(0)->setElementInformations(info);
			info = r.at(1)->elementInformations();
			info.addValue(PidTag::unitKey(), QStringLiteral("U01"));
			r.at(1)->setElementInformations(info);

				//The tank: its unit, the data of the pipe untouched
			PidNextPipe::Setting before;
			before.fluid = QStringLiteral("EB");
			PidNextPipe::set(&m_project, before);
			QString message;
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(0, m_next_y), &message),
					 DiagramEventMatchApply::Outcome::Taken);
			QCOMPARE(PidNextPipe::of(&m_project).unit, QStringLiteral("U02"));
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
			QVERIFY2(message.contains(QStringLiteral("U02")), qPrintable(message));

				//The valve: its line and its unit
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(196, m_next_y)),
					 DiagramEventMatchApply::Outcome::Taken);
			QCOMPARE(PidNextPipe::of(&m_project).unit, QStringLiteral("U01"));
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EU"));
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(50));
		}

			// A wire, an electrical symbol, an empty place: nothing taken
		void matchRefused()
		{
			QList<Conductor *> wires;
			row({m_relay, m_relay}, &wires);
			PidNextPipe::Setting before;
			before.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, before);
			QString message;
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(100, m_next_y), &message),
					 DiagramEventMatchApply::Outcome::Refused);
			QVERIFY(!message.isEmpty());
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(0, m_next_y)),
					 DiagramEventMatchApply::Outcome::Refused);
			QCOMPARE(DiagramEventMatchApply::matchAt(m_folio, QPointF(-5000, -5000)),
					 DiagramEventMatchApply::Outcome::Nothing);
			QVERIFY(PidNextPipe::of(&m_project) == before);
		}

			// The lists filled given to a pipe and its line, in one step
		void applyToAPipe()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_valve, m_tank}, &pipes);
			PidNextPipe::Setting setting;
			setting.piping_class = QStringLiteral("A10");
			setting.material = QStringLiteral("ST");
			setting.nominal_pressure = QStringLiteral("10");
			setting.nominal = PipeDiameter::nominal(50);
			setting.fluid = QStringLiteral("EU");
			setting.line_kind = QStringLiteral("secondary");
			PidNextPipe::set(&m_project, setting);
			const int steps = m_folio->undoStack().count();

			QString message;
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(100, m_next_y), &m_window, &message),
					 DiagramEventMatchApply::Outcome::Applied);
			for (Conductor *pipe : pipes) {
				const PipeProperties &p = pipe->properties().m_pipe;
				QCOMPARE(p.piping_class, QStringLiteral("A10"));
				QCOMPARE(p.material, QStringLiteral("ST"));
				QCOMPARE(p.nominal_pressure, QStringLiteral("10"));
				QCOMPARE(p.nominal, PipeDiameter::nominal(50));
				QCOMPARE(p.fluid, QStringLiteral("EU"));
				QCOMPARE(PipeProperties::lineKindToString(p.line_kind), QStringLiteral("secondary"));
			}
			QCOMPARE(m_folio->undoStack().count(), steps + 1);
			QVERIFY2(message.contains(QStringLiteral("EU")), qPrintable(message));

				//Again: nothing to change, no step
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(100, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Nothing);
			QCOMPARE(m_folio->undoStack().count(), steps + 1);

				//Undone in one step
			m_folio->undoStack().undo();
			for (Conductor *pipe : pipes) {
				QVERIFY(pipe->properties().m_pipe.fluid.isEmpty());
				QVERIFY(pipe->properties().m_pipe.piping_class.isEmpty());
				QVERIFY(!pipe->properties().m_pipe.nominal.isSet());
			}
		}

			// Step 9f-c: the material and the PN of the lists are not given to
			// a pipe whose class of the project gives them; it is said
		void applyKeepsTheClass()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			ConductorProperties classed = pipes.at(0)->properties();
			classed.m_pipe.piping_class = QStringLiteral("A10");
			classed.m_pipe.material = QStringLiteral("ST");
			classed.m_pipe.nominal_pressure = QStringLiteral("10");
			pipes.at(0)->setProperties(classed);
			PidNextPipe::Setting setting;
			setting.material = QStringLiteral("PE");
			setting.nominal_pressure = QStringLiteral("16");
			setting.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, setting);
			QString message;
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(100, m_next_y), &m_window, &message),
					 DiagramEventMatchApply::Outcome::Applied);
			const PipeProperties p = pipes.at(0)->properties().m_pipe;
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal_pressure, QStringLiteral("10"));
			QCOMPARE(p.fluid, QStringLiteral("EU"));
			QVERIFY(pipes.at(0)->classNotes().isEmpty());
			QVERIFY2(message.contains(QStringLiteral("keep the material of their piping class"))
					 && message.contains(QStringLiteral("keep the nominal pressure of their piping class")),
					 qPrintable(message));
		}

			// An empty list gives nothing; all empty: nothing, no step
		void applyGivesTheListsFilled()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 80);
			const int steps = m_folio->undoStack().count();
			QString message;
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(100, m_next_y), &m_window, &message),
					 DiagramEventMatchApply::Outcome::Nothing);
			QVERIFY(!message.isEmpty());
			QCOMPARE(m_folio->undoStack().count(), steps);

			PidNextPipe::Setting setting;
			setting.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, setting);
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(100, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Applied);
			const PipeProperties &p = pipes.at(0)->properties().m_pipe;
			QCOMPARE(p.fluid, QStringLiteral("EU"));
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal, PipeDiameter::nominal(80));
		}

			// A reducer keeps its DN, the rest is given to its line
		void applyToAReducer()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_reducer, m_tank}, &pipes);
			giveData(pipes.at(0), QString(), QStringLiteral("ST"), 80);
			giveData(pipes.at(1), QString(), QStringLiteral("ST"), 50);
			PidNextPipe::Setting setting;
			setting.nominal = PipeDiameter::nominal(25);
			setting.fluid = QStringLiteral("EB");
			PidNextPipe::set(&m_project, setting);
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(196, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Applied);
			QCOMPARE(pipes.at(0)->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(pipes.at(1)->properties().m_pipe.nominal, PipeDiameter::nominal(50));
			QCOMPARE(pipes.at(0)->properties().m_pipe.fluid, QStringLiteral("EB"));
			QCOMPARE(pipes.at(1)->properties().m_pipe.fluid, QStringLiteral("EB"));
		}

			// A symbol which has a tag takes the unit, nothing numbered; a
			// valve its line too, in one step
		void applyTheUnit()
		{
			QList<Conductor *> pipes;
			const QList<Element *> r = row({m_tank, m_tagged_valve, m_tank}, &pipes);
			PidNextPipe::Setting setting;
			setting.unit = QStringLiteral("U02");
			setting.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, setting);
			const int steps = m_folio->undoStack().count();

			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(0, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Applied);
			QCOMPARE(unitOf(r.at(0)), QStringLiteral("U02"));
			QVERIFY(r.at(0)->elementInformations().value(PidTag::orderKey()).toString().isEmpty());
			QVERIFY(pipes.at(0)->properties().m_pipe.fluid.isEmpty());
			QCOMPARE(m_folio->undoStack().count(), steps + 1);

			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(196, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Applied);
			QCOMPARE(unitOf(r.at(1)), QStringLiteral("U02"));
			QCOMPARE(pipes.at(0)->properties().m_pipe.fluid, QStringLiteral("EU"));
			QCOMPARE(pipes.at(1)->properties().m_pipe.fluid, QStringLiteral("EU"));
			QCOMPARE(m_folio->undoStack().count(), steps + 2);
			m_folio->undoStack().undo();
			QVERIFY(unitOf(r.at(1)).isEmpty());
			QVERIFY(pipes.at(1)->properties().m_pipe.fluid.isEmpty());
		}

			// A wire, an electrical symbol: nothing given, no step
		void applyRefused()
		{
			QList<Conductor *> wires;
			row({m_relay, m_relay}, &wires);
			const ConductorProperties before = wires.at(0)->properties();
			PidNextPipe::Setting setting;
			setting.fluid = QStringLiteral("EU");
			setting.unit = QStringLiteral("U01");
			PidNextPipe::set(&m_project, setting);
			const int steps = m_folio->undoStack().count();
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(100, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Refused);
			QCOMPARE(DiagramEventMatchApply::applyAt(m_folio, QPointF(0, m_next_y), &m_window),
					 DiagramEventMatchApply::Outcome::Refused);
			QVERIFY(wires.at(0)->properties() == before);
			QCOMPARE(m_folio->undoStack().count(), steps);
		}

			// The tool Match stops after a click which takes; the tool Apply
			// stays, and Alt+click in it takes
		void theTools()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 80);

			QPointer<DiagramEventMatchApply> match =
				new DiagramEventMatchApply(m_folio, DiagramEventMatchApply::Mode::Match);
			m_folio->setEventInterface(match);
				//Nothing here: the tool waits
			click(QPointF(-5000, -5000));
			QVERIFY(match);
			click(QPointF(100, m_next_y));
			QVERIFY(!match);
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
			QVERIFY(m_folio->selectedItems().isEmpty());

			PidNextPipe::Setting setting;
			setting.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, setting);
			QPointer<DiagramEventMatchApply> apply =
				new DiagramEventMatchApply(m_folio, DiagramEventMatchApply::Mode::Apply);
			m_folio->setEventInterface(apply);
			click(QPointF(100, m_next_y));
			QCOMPARE(pipes.at(0)->properties().m_pipe.fluid, QStringLiteral("EU"));
			QVERIFY(apply);
				//Alt+click: the pipe given to the setting, nothing changed
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 80);
			click(QPointF(100, m_next_y), Qt::LeftButton, Qt::AltModifier);
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(80));
			QVERIFY(apply);
			click(QPointF(100, m_next_y), Qt::RightButton);
			QVERIFY(!apply);
		}

			// Alt+click in the tool Pipe takes the data of the pipe; no pipe
			// starts there, the tool stays
		void altClickInThePipeTool()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 50);
			const int conductors = m_folio->conductors().size();
			QPointer<DiagramEventAddPipe> tool = new DiagramEventAddPipe(m_folio);
			m_folio->setEventInterface(tool);
			click(QPointF(100, m_next_y), Qt::LeftButton, Qt::AltModifier);
			QVERIFY(tool);
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(50));
			QCOMPARE(m_folio->conductors().size(), conductors);
		}

			// Both tools are on the toolbar "P&ID" by default
		void theToolbarHoldsThem()
		{
			const QStringList ids = DiagramToolbarSettings::defaultIds(QStringLiteral("pid"));
			QVERIFY(ids.contains(QStringLiteral("diagrameditor.add_pipe_match")));
			QVERIFY(ids.contains(QStringLiteral("diagrameditor.add_pipe_apply")));
		}
};

QET_APP_TEST_MAIN(tst_pidmatchapply)
#include "tst_pidmatchapply.moc"

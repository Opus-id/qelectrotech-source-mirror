// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "diagramcontent.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "factory/elementpicturefactory.h"
#include "pidcodification.h"
#include "piddataoptions.h"
#include "pidtag.h"
#include "pidvalvetag.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "qetresult.h"
#include "ui/elementtagwidget.h"
#include "undocommand/changeelementinformationcommand.h"
#include "undocommand/deleteqgraphicsitemcommand.h"

#include <QComboBox>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTemporaryDir>
#include <QUndoStack>

// The tag of a valve (step 10-f). The project has a model for each kind of
// valve: manual, controlled (its actuator is driven), safety; an empty one
// is that of the valves. A valve writes the code of its item ({component})
// and the DN of its pipes ({dn}); a tag whose model has no order names a
// kind of item, which several valves hold: never a duplicate. A controlled
// valve joined by a signal line to one bubble takes the first letter of the
// bubble and V, and its unit, train and order, and follows them; letters
// typed stop that, a valve whose line goes keeps its tag, opening a file
// never changes one.
class tst_pidvalvetag : public QObject
{
	Q_OBJECT

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
		// valve: N1, N2 (pipe), S1 (signal), option "command"; safety: a
		// safety valve; bubble: an instrument, S1 (signal); pump: N1, N2
	ElementsLocation m_valve, m_safety, m_bubble, m_pump;
	qreal m_next_y = 0;

		// A symbol whose text shows the label; @p attributes on <definition>,
		// @p more in <description>
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &attributes,
								  const QString &more)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %1 "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%2}\"/><names><name lang=\"en\">S</name></names>%3"
			"<description>"
			"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<dynamic_text x=\"0\" y=\"25\" z=\"100\" text_width=\"-1\" Halignment=\"AlignHCenter\" "
			"Valignment=\"AlignTop\" frame=\"false\" rotation=\"0\" keep_visual_rotation=\"true\" "
			"text_from=\"ElementInfo\" uuid=\"{%4}\" font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\">"
			"<text></text><info_name>label</info_name></dynamic_text>"
			"%5</description></definition>")
			.arg(attributes, uuid,
				 attributes.contains(QStringLiteral("pid_class=\"valve\"")) ? options() : QString(),
				 QUuid::createUuid().toString(QUuid::WithoutBraces), more));
		return doc.documentElement();
	}

	static QString options()
	{
		return QStringLiteral(
			"<options><option name=\"command\" default=\"manual\">"
			"<names><name lang=\"en\">Actuator</name></names>"
			"<value name=\"none\"><names><name lang=\"en\">None</name></names></value>"
			"<value name=\"manual\"><names><name lang=\"en\">Manual</name></names></value>"
			"<value name=\"motor\"><names><name lang=\"en\">Motor</name></names></value>"
			"<value name=\"float\"><names><name lang=\"en\">Float</name></names></value>"
			"</option></options>");
	}

	static QString pipeNozzles()
	{
		return QStringLiteral(
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\" medium=\"pipe\"/>");
	}

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project->embeddedElementCollection()->addElementDefinition(QStringLiteral("import/valvetag"),
																	 file, definition);
		return ElementsLocation(QStringLiteral("embed://import/valvetag/") + file, m_project);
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

	static Terminal *terminal(Element *element, const char *name)
	{
		for (Terminal *t : element->terminals())
			if (t->name() == QLatin1String(name)) return t;
		return nullptr;
	}

	Conductor *draw(Terminal *from, Terminal *to, int dn = 0)
	{
		auto *line = new Conductor(from, to);
		m_folio->addItem(line);
		if (dn) {
			ConductorProperties data = line->properties();
			data.m_pipe.nominal = PipeDiameter::nominal(dn);
			line->setProperties(data);
		}
		return line;
	}

	static void setPipeDn(Conductor *pipe, int dn)
	{
		ConductorProperties data = pipe->properties();
		data.m_pipe.nominal = PipeDiameter::nominal(dn);
		pipe->setProperties(data);
	}

		// A valve between two pumps, on a row of its own, its pipes of @p in
		// and @p out DN (0: no pipe on that side)
	Element *valveOnALine(int in = 80, int out = 80, const ElementsLocation &symbol = {})
	{
		m_next_y += 200;
		Element *valve = place(symbol.isNull() ? m_valve : symbol, QPointF(200, m_next_y));
		if (in) draw(terminal(place(m_pump, QPointF(0, m_next_y)), "N2"), terminal(valve, "N1"), in);
		if (out) draw(terminal(valve, "N2"), terminal(place(m_pump, QPointF(400, m_next_y)), "N1"), out);
		return valve;
	}

	Element *bubble(const QString &letters, const QString &unit, const QString &train, const QString &order)
	{
		Element *bubble = place(m_bubble, QPointF(200, m_next_y - 100));
		DiagramContext information = bubble->elementInformations();
		information.addValue(PidTag::lettersKey(), letters);
		information.addValue(PidTag::unitKey(), unit);
		information.addValue(PidTag::trainKey(), train);
		information.addValue(PidTag::orderKey(), order);
		bubble->setElementInformations(information);
		return bubble;
	}

	static void setInfo(Element *element, const QString &key, const QString &value)
	{
		DiagramContext information = element->elementInformations();
		information.addValue(key, value);
		element->setElementInformations(information);
	}

	static QString info(const Element *element, const QString &key)
	{
		return element->elementInformations().value(key).toString();
	}

	static QString label(const Element *element)
	{
		return info(element, QETInformation::ELMT_LABEL);
	}

	static void setCommand(Element *valve, const QString &command)
	{
		valve->setOptionChoices({{QStringLiteral("command"), command}});
	}

		// The models of C01: a manual valve by its item code and DN, the
		// others by letters and loop
	static PidCodification c01Models()
	{
		PidCodification codification;
		codification.tag_models.insert(PidTag::valveFamily(), QStringLiteral("{id} {unit}{train}.{order:2}"));
		codification.tag_models.insert(PidTag::manualValveKey(), QStringLiteral("{component}-{dn}"));
		codification.tag_models.insert(PidTag::instrumentFamily(), QStringLiteral("{id} {unit}{train}.{order:2}"));
		return codification;
	}

		// The text of @p element showing @p info_name, or nullptr
	static DynamicElementTextItem *textShowing(Element *element, const QString &info_name)
	{
		for (DynamicElementTextItem *text : element->dynamicTextItems()) {
			if (text->textFrom() == DynamicElementTextItem::ElementInfo && text->infoName() == info_name) {
				return text;
			}
		}
		return nullptr;
	}

		// A valve with an actuator and a fail position, whose arrow (a line
		// from -30 to -20 on its stem) the project may hide (step 10-f-2);
		// @p drawn_actuator: a motor drawn too, a circle of 20 right above
		// the arrow (from -50 to -30)
	ElementsLocation failValve(bool drawn_actuator = false, bool hanging = false)
	{
			// @p hanging: the fail position offered with a motor only (10-g-ter)
		const QString fail_if = hanging ? QStringLiteral(" show_if=\"command=motor\"") : QString();
		const QString actuator = drawn_actuator
				? QStringLiteral("<ellipse x=\"-10\" y=\"-50\" width=\"20\" height=\"20\" style=\"line-style:normal;"
								 "line-weight:normal;filling:none;color:black\" antialias=\"false\" "
								 "show_if=\"command=motor\"/>")
				: QString();
		QDomDocument doc;
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" pid_family=\"valve\" "
			"pid_class=\"control_valve\" prefix=\"V\" width=\"40\" height=\"60\" hotspot_x=\"20\" hotspot_y=\"40\">"
			"<uuid uuid=\"{a1000000-0000-0000-0000-00000000000%2}\"/><names><name lang=\"en\">F</name></names>"
			"<options><option name=\"command\" default=\"manual\"><names><name lang=\"en\">Actuator</name></names>"
			"<value name=\"manual\"><names><name lang=\"en\">Manual</name></names></value>"
			"<value name=\"motor\"><names><name lang=\"en\">Motor</name></names></value></option>"
			"<option name=\"fail_position\" default=\"none\"%4><names><name lang=\"en\">Fail</name></names>"
			"<value name=\"none\"><names><name lang=\"en\">None</name></names></value>"
			"<value name=\"open\"><names><name lang=\"en\">Open</name></names></value>"
			"<value name=\"closed\"><names><name lang=\"en\">Closed</name></names></value>"
			"<value name=\"locked\"><names><name lang=\"en\">Locked</name></names></value></option></options>"
			"<description>"
			"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<line x1=\"0\" y1=\"-30\" x2=\"0\" y2=\"-20\" length1=\"1.5\" length2=\"1.5\" end1=\"none\" "
			"end2=\"none\" style=\"line-style:normal;line-weight:normal;filling:none;color:black\" "
			"antialias=\"false\" show_if=\"fail_position=open,closed,locked;command=motor;__fail_mark=arrow,both\"/>"
			"%3%1</description></definition>")
						   .arg(pipeNozzles(), drawn_actuator ? QStringLiteral("9") : hanging ? QStringLiteral("a")
																					   : QStringLiteral("6"),
							actuator, fail_if));
		return add(drawn_actuator ? QStringLiteral("fail_motor.elmt")
								  : hanging ? QStringLiteral("fail_hanging.elmt") : QStringLiteral("fail.elmt"),
				   doc.documentElement());
	}

		// A controlled valve joined to the bubble PICSA 4712.02
	struct Loop { Element *valve = nullptr; Element *bubble = nullptr; Conductor *line = nullptr; };
	Loop loop()
	{
		Loop made;
		made.valve = valveOnALine();
		setCommand(made.valve, QStringLiteral("motor"));
		made.bubble = bubble(QStringLiteral("PICSA"), QStringLiteral("47"), QStringLiteral("1"), QStringLiteral("2"));
		made.line = draw(terminal(made.valve, "S1"), terminal(made.bubble, "S1"));
		return made;
	}

	private slots:
		void init()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(QStringLiteral("import"), QStringLiteral("valvetag"),
															  NamesList());
			QDomDocument dv, ds, db, dp;
			m_valve = add(QStringLiteral("valve.elmt"),
						  definition(dv, QStringLiteral("a1000000-0000-0000-0000-000000000001"),
									 QStringLiteral("pid_family=\"valve\" pid_class=\"valve\" prefix=\"V\""),
									 pipeNozzles() + QStringLiteral(
										 "<terminal name=\"S1\" x=\"0\" y=\"-10\" orientation=\"n\" "
										 "type=\"Generic\" medium=\"signal\"/>")));
			m_safety = add(QStringLiteral("safety.elmt"),
						   definition(ds, QStringLiteral("a1000000-0000-0000-0000-000000000002"),
									  QStringLiteral("pid_family=\"valve\" pid_class=\"safety_valve\" prefix=\"SV\""),
									  pipeNozzles()));
			m_bubble = add(QStringLiteral("bubble.elmt"),
						   definition(db, QStringLiteral("a1000000-0000-0000-0000-000000000003"),
									  QStringLiteral("pid_family=\"instrument\""),
									  QStringLiteral("<terminal name=\"S1\" x=\"0\" y=\"10\" orientation=\"s\" "
													 "type=\"Generic\" medium=\"signal\"/>")));
			m_pump = add(QStringLiteral("pump.elmt"),
						 definition(dp, QStringLiteral("a1000000-0000-0000-0000-000000000004"),
									QStringLiteral("pid_family=\"equipment\" prefix=\"P\""), pipeNozzles()));
			QVERIFY(m_valve.exist() && m_safety.exist() && m_bubble.exist() && m_pump.exist());
			m_folio = m_project->addNewDiagram();
			m_project->setPidCodification(c01Models());
			m_next_y = 0;
		}

		void cleanup()
		{
			delete m_project;
			m_project = nullptr;
		}

			// What is controlled: a driven actuator, never a hand, a float,
			// a counterweight or none
		void whatIsControlled()
		{
			QVERIFY(PidTag::isControlled(QStringLiteral("motor")));
			QVERIFY(PidTag::isControlled(QStringLiteral("diaphragm")));
			QVERIFY(PidTag::isControlled(QStringLiteral("solenoid")));
			QVERIFY(!PidTag::isControlled(QStringLiteral("manual")));
				// step 10-g: by hand under a valve box; the actuator "general"
				// of C01 is a driven one
			QVERIFY(!PidTag::isControlled(QStringLiteral("key_box")));
			QVERIFY(PidTag::isControlled(QStringLiteral("general")));
			QVERIFY(!PidTag::isControlled(QStringLiteral("none")));
			QVERIFY(!PidTag::isControlled(QStringLiteral("float")));
			QVERIFY(!PidTag::isControlled(QStringLiteral("counterweight")));
			QVERIFY(!PidTag::isControlled(QString()));
			QCOMPARE(PidTag::modelKey(QStringLiteral("valve"), QStringLiteral("valve"), QStringLiteral("motor")),
					 PidTag::controlledValveKey());
			QCOMPARE(PidTag::modelKey(QStringLiteral("valve"), QStringLiteral("safety_valve"), QStringLiteral("motor")),
					 PidTag::safetyValveKey());
			QCOMPARE(PidTag::modelKey(QStringLiteral("valve"), QStringLiteral("valve"), QStringLiteral("manual")),
					 PidTag::manualValveKey());
			QCOMPARE(PidTag::modelKey(QStringLiteral("equipment"), QString(), QStringLiteral("motor")),
					 QStringLiteral("equipment"));
		}

			// Each kind of valve its model; an empty one is that of the valves
		void eachKindItsModel()
		{
			PidCodification codification = c01Models();
			codification.tag_models.insert(PidTag::safetyValveKey(), QStringLiteral("{id} {unit}-{order:3}"));
			m_project->setPidCodification(codification);

			Element *manual = valveOnALine();
			setInfo(manual, PidTag::componentKey(), QStringLiteral("66KL21"));
			QCOMPARE(manual->pidTagModel(), QStringLiteral("{component}-{dn}"));
			QCOMPARE(label(manual), QStringLiteral("66KL21-80"));

				// Driven: the model of the valves, as no controlled one is set
			Element *controlled = valveOnALine();
			setCommand(controlled, QStringLiteral("motor"));
			setInfo(controlled, PidTag::unitKey(), QStringLiteral("47"));
			setInfo(controlled, PidTag::trainKey(), QStringLiteral("1"));
			setInfo(controlled, PidTag::orderKey(), QStringLiteral("5"));
			QCOMPARE(controlled->pidTagModel(), QStringLiteral("{id} {unit}{train}.{order:2}"));
			QCOMPARE(label(controlled), QStringLiteral("V 471.05"));

			Element *safety = valveOnALine(25, 50, m_safety);
			setInfo(safety, PidTag::unitKey(), QStringLiteral("10"));
			setInfo(safety, PidTag::orderKey(), QStringLiteral("1"));
			QCOMPARE(label(safety), QStringLiteral("SV 10-001"));

				// The actuator chosen again: the model of a manual valve
			setCommand(controlled, QStringLiteral("float"));
			QCOMPARE(label(controlled), QStringLiteral("-80"));
		}

			// The fields of a valve in a model, and its preview
		void theFieldsOfAValve()
		{
			QHash<QString, QString> more{{QStringLiteral("component"), QStringLiteral("73KH12")},
										 {QStringLiteral("dn"), QStringLiteral("25")}};
			QCOMPARE(PidTag::label(QStringLiteral("{component}-{dn}"), QString(), QString(), QString(), QString(), more),
					 QStringLiteral("73KH12-25"));
				// No order in the model: written without one
			QCOMPARE(PidTag::label(QStringLiteral("{component}-{dn}"), QStringLiteral("47"), QStringLiteral("V"),
								   QString(), QString(), more),
					 QStringLiteral("73KH12-25"));
			QVERIFY(PidTag::showsValveFields(QStringLiteral("{component}-{dn}")));
			QVERIFY(!PidTag::showsValveFields(QStringLiteral("{id} {unit}")));
			QVERIFY(PidTag::showsOrder(QStringLiteral("{id} {order:2}")));
			QVERIFY(!PidTag::showsOrder(QStringLiteral("{component}-{dn}")));
				// Taken names: no datum of the codification may have them
			QVERIFY(!PidCodification::isDataName(QStringLiteral("component")));
			QVERIFY(!PidCodification::isDataName(QStringLiteral("loop_letters")));
		}

			// {dn}: the DN of the pipes of the valve, and it follows them
		void theDnFollowsThePipes()
		{
			Element *valve = valveOnALine(80, 80);
			setInfo(valve, PidTag::componentKey(), QStringLiteral("66KL21"));
			QCOMPARE(PidValveTag::dnOf(valve), QStringLiteral("80"));
			QCOMPARE(label(valve), QStringLiteral("66KL21-80"));

			for (Conductor *pipe : terminal(valve, "N1")->conductors()) setPipeDn(pipe, 100);
			for (Conductor *pipe : terminal(valve, "N2")->conductors()) setPipeDn(pipe, 100);
			QCOMPARE(label(valve), QStringLiteral("66KL21-100"));

				// Two sizes: both, in the order of the nozzles
			Element *safety = valveOnALine(25, 50, m_safety);
			QCOMPARE(PidValveTag::dnOf(safety), QStringLiteral("25/50"));
				// A side without a pipe
			Element *alone = valveOnALine(80, 0);
			QCOMPARE(PidValveTag::dnOf(alone), QStringLiteral("80/?"));
		}

			// A tag whose model has no order is never a duplicate; one with an
			// order still is
		void anItemCodeIsNoDuplicate()
		{
			Element *a = valveOnALine();
			Element *b = valveOnALine();
			setInfo(a, PidTag::componentKey(), QStringLiteral("73KH12"));
			setInfo(b, PidTag::componentKey(), QStringLiteral("73KH12"));
			QCOMPARE(label(a), label(b));
			int checked = 0;
			for (const PidTag::Tagged &tag : PidTag::tagged(m_project)) {
				if (tag.built == a || tag.built == b) {
					QVERIFY(!tag.numbered);
					QVERIFY(PidTag::sameTagKey(tag).isEmpty());
					++checked;
				}
			}
			QCOMPARE(checked, 2);
				// Even with an order the model does not show
			setInfo(a, PidTag::orderKey(), QStringLiteral("1"));
			setInfo(b, PidTag::orderKey(), QStringLiteral("1"));
			for (const PidTag::Tagged &tag : PidTag::tagged(m_project)) {
				if (tag.built == a || tag.built == b) QVERIFY(PidTag::sameTagKey(tag).isEmpty());
			}
			ElementTagWidget tab(a);
			QVERIFY(tab.duplicateShown()->text().isEmpty());

				// Two controlled valves of one tag are
			Element *c = valveOnALine();
			Element *d = valveOnALine();
			for (Element *e : {c, d}) {
				setCommand(e, QStringLiteral("motor"));
				setInfo(e, PidTag::unitKey(), QStringLiteral("47"));
				setInfo(e, PidTag::orderKey(), QStringLiteral("3"));
			}
			QCOMPARE(label(c), label(d));
			int numbered = 0;
			for (const PidTag::Tagged &tag : PidTag::tagged(m_project)) {
				if (tag.built == c || tag.built == d) {
					QVERIFY(!PidTag::sameTagKey(tag).isEmpty());
					++numbered;
				}
			}
			QCOMPARE(numbered, 2);
		}

			// C01: PICSA 4712.02 and its valve PV 4712.02
		void aControlledValveFollowsItsBubble()
		{
			const Loop made = loop();
			QVERIFY(made.valve && made.bubble && made.line);
			QCOMPARE(PidValveTag::bubbleOf(made.valve), made.bubble);
			QVERIFY(PidValveTag::follows(made.valve));
			QCOMPARE(info(made.valve, PidTag::loopLettersKey()), QStringLiteral("PV"));
			QCOMPARE(info(made.valve, PidTag::orderKey()), QStringLiteral("2"));
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.02"));

				// The bubble changes: the valve with it
			setInfo(made.bubble, PidTag::orderKey(), QStringLiteral("3"));
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.03"));
			setInfo(made.bubble, PidTag::lettersKey(), QStringLiteral("TIC"));
			QCOMPARE(label(made.valve), QStringLiteral("TV 471.03"));

				// Undone as the bubble is: with an undo step of the bubble
			const DiagramContext before = made.bubble->elementInformations();
			DiagramContext after = before;
			after.addValue(PidTag::unitKey(), QStringLiteral("50"));
			m_folio->undoStack().push(new ChangeElementInformationCommand(made.bubble, before, after));
			QCOMPARE(label(made.valve), QStringLiteral("TV 501.03"));
			m_folio->undoStack().undo();
			QCOMPARE(label(made.valve), QStringLiteral("TV 471.03"));

				// Its own field typed is the bubble's again
			setInfo(made.valve, PidTag::orderKey(), QStringLiteral("9"));
			QCOMPARE(info(made.valve, PidTag::orderKey()), QStringLiteral("3"));
		}

			// Letters typed: its tag is its own
		void lettersTypedStopFollowing()
		{
			const Loop made = loop();
			setInfo(made.valve, PidTag::lettersKey(), QStringLiteral("HV"));
			QVERIFY(!PidValveTag::follows(made.valve));
			QCOMPARE(label(made.valve), QStringLiteral("HV 471.02"));
			setInfo(made.bubble, PidTag::orderKey(), QStringLiteral("7"));
			QCOMPARE(label(made.valve), QStringLiteral("HV 471.02"));
			setInfo(made.valve, PidTag::orderKey(), QStringLiteral("4"));
			QCOMPARE(label(made.valve), QStringLiteral("HV 471.04"));
				// Emptied: it follows again
			setInfo(made.valve, PidTag::lettersKey(), QString());
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.07"));
		}

			// What follows no bubble: a manual valve, a valve between two
			// bubbles, a safety valve
		void whatFollowsNone()
		{
			Loop manual = loop();
			setCommand(manual.valve, QStringLiteral("manual"));
			QVERIFY(!PidValveTag::bubbleOf(manual.valve));

			Loop two = loop();
			Element *other = bubble(QStringLiteral("ZT"), QStringLiteral("47"), QStringLiteral("1"), QStringLiteral("8"));
			draw(terminal(two.valve, "S1"), terminal(other, "S1"));
			QVERIFY(!PidValveTag::bubbleOf(two.valve));

			Element *safety = valveOnALine(25, 50, m_safety);
			QVERIFY(!PidValveTag::isControlledValve(safety));
			QVERIFY(!PidValveTag::bubbleOf(safety));
		}

			// Its signal line gone, a valve keeps the tag it had; joined
			// again, it follows again
		void aValveLeftKeepsItsTag()
		{
			const Loop made = loop();
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.02"));
			m_folio->clearSelection();
			made.line->setSelected(true);
			DiagramContent content(m_folio);
			m_folio->clearSelection();
			m_folio->undoStack().push(new DeleteQGraphicsItemCommand(m_folio, content));
			QVERIFY(!PidValveTag::bubbleOf(made.valve));
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.02"));
			setInfo(made.bubble, PidTag::orderKey(), QStringLiteral("6"));
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.02"));
			m_folio->undoStack().undo();
			QCOMPARE(PidValveTag::bubbleOf(made.valve), made.bubble);
			QCOMPARE(label(made.valve), QStringLiteral("PV 471.06"));
		}

			// Opening a file never changes a tag, even one which does not
			// agree with its bubble any more; both saved as they are
		void openingAFileChangesNoValve()
		{
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("valves.qet"));
			QUuid valve_uuid;
			{
				const Loop made = loop();
				valve_uuid = made.valve->uuid();
				m_project->setFilePath(path);
				QVERIFY(m_project->write().isOk());
			}
			QFile file(path);
			QVERIFY(file.open(QIODevice::ReadOnly));
			QString content = QString::fromUtf8(file.readAll());
			file.close();
			QVERIFY(content.contains(QStringLiteral(">PV<")));
			content.replace(QStringLiteral(">PV<"), QStringLiteral(">XV<"));
			QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
			file.write(content.toUtf8());
			file.close();

			QETProject back(path);
			QCOMPARE(back.diagrams().size(), 1);
			back.diagrams().first()->ensureLoaded();
			Element *valve = nullptr;
			for (QGraphicsItem *item : back.diagrams().first()->items()) {
				if (auto *element = qgraphicsitem_cast<Element *>(item)) {
					if (element->uuid() == valve_uuid) valve = element;
				}
			}
			QVERIFY(valve);
			QCOMPARE(info(valve, PidTag::loopLettersKey()), QStringLiteral("XV"));
			QCOMPARE(label(valve), QStringLiteral("PV 471.02"));
		}

			// The tab of the tag: the item code of a valve, the letters of a
			// controlled one, the bubble it follows
		void theTabOfTheTag()
		{
			const Loop made = loop();
			ElementTagWidget tab(made.valve);
			QVERIFY(tab.isValve());
			QVERIFY(tab.asksLetters());
			QVERIFY(!tab.isInstrument());
			QVERIFY(!tab.componentField()->isHidden());
			QVERIFY(!tab.lettersField()->isHidden());
			QVERIFY(tab.analysisField()->isHidden());
			QVERIFY(!tab.loopShown()->isHidden());
			QVERIFY(tab.loopShown()->text().contains(QStringLiteral("PICSA 471.02")));
			QVERIFY(!tab.orderField()->isEnabled());
			QVERIFY(!tab.unitField()->isEnabled());
			QVERIFY(!tab.nextButton()->isEnabled());
			QCOMPARE(tab.lettersField()->lineEdit()->placeholderText(), QStringLiteral("PV"));
			QVERIFY(ElementTagWidget::shownKeys(made.valve).contains(PidTag::componentKey()));
			QVERIFY(ElementTagWidget::shownKeys(made.valve).contains(PidTag::lettersKey()));

				// The item code typed, applied with undo
			tab.componentField()->setText(QStringLiteral("66KL21"));
			QUndoCommand *undo = tab.associatedUndo();
			QVERIFY(undo);
			m_folio->undoStack().push(undo);
			QCOMPARE(info(made.valve, PidTag::componentKey()), QStringLiteral("66KL21"));

				// A manual valve: no letters, no bubble
			setCommand(made.valve, QStringLiteral("manual"));
			tab.updateUi();
			QVERIFY(!tab.asksLetters());
			QVERIFY(tab.lettersField()->isHidden());
			QVERIFY(tab.loopShown()->isHidden());
			QVERIFY(tab.orderField()->isEnabled());

			ElementTagWidget bubble_tab(made.bubble);
			QVERIFY(bubble_tab.componentField()->isHidden());
			QVERIFY(!bubble_tab.analysisField()->isHidden());
		}

			// The models of the kinds of valves go through the CSV of the
			// presentation and through a saved project
		void theModelsAreKept()
		{
			PidCodification codification = c01Models();
			codification.tag_models.insert(PidTag::controlledValveKey(), QStringLiteral("{id} {unit}{train}.{order:2}"));
			const QString csv = codification.presentationToCsv();
			QVERIFY(csv.contains(QStringLiteral("tag_model;manual_valve;{component}-{dn}")));
			const PidCodification back = PidCodification::fromCsv(csv);
			QCOMPARE(back.tag_models.value(PidTag::manualValveKey()), QStringLiteral("{component}-{dn}"));
			QCOMPARE(back.tag_models.value(PidTag::controlledValveKey()), QStringLiteral("{id} {unit}{train}.{order:2}"));
			QVERIFY(PidTag::hasModel(back.tag_models, PidTag::valveFamily()));
			QMap<QString, QString> only_manual{{PidTag::manualValveKey(), QStringLiteral("{component}")}};
			QVERIFY(PidTag::hasModel(only_manual, PidTag::valveFamily()));
			QVERIFY(!PidTag::hasModel(only_manual, QStringLiteral("equipment")));
		}

			// A safety valve writes its set pressure and the DN of its nozzles
			// under its tag, in one text placed when the pressure is first
			// typed; the DN follows the pipes, the words the project (step
			// 10-f-2)
		void theSafetyValveWritesItsPressureAndDn()
		{
			Element *safety = valveOnALine(25, 50, m_safety);
			QCOMPARE(PidValveTag::safetyText(safety), QString());

			ElementTagWidget tab(safety);
			QVERIFY(tab.isSafetyValve());
			QVERIFY(!tab.setPressureField()->isHidden());
			QVERIFY(ElementTagWidget::shownKeys(safety).contains(QETInformation::PID_SET_PRESSURE));
			tab.setPressureField()->setText(QStringLiteral("6 barg"));
			QUndoCommand *undo = tab.associatedUndo();
			QVERIFY(undo);
			m_folio->undoStack().push(undo);
			QCOMPARE(info(safety, QETInformation::PID_SET_PRESSURE), QStringLiteral("6 barg"));
			QCOMPARE(PidValveTag::safetyText(safety), QStringLiteral("P = 6 barg\nDN = 25/50"));
			DynamicElementTextItem *text = textShowing(safety, QETInformation::PID_SAFETY_TEXT);
			QVERIFY(text);
			QCOMPARE(text->toPlainText(), QStringLiteral("P = 6 barg\nDN = 25/50"));
				// Placed under the drawing and the tag
			QVERIFY(text->pos().y() > 0);
				// right under the tag, centred on it (step 10-f-3)
			DynamicElementTextItem *tag = textShowing(safety, QETInformation::ELMT_LABEL);
			QVERIFY(tag);
			const QRectF tag_place = tag->mapRectToItem(safety, tag->boundingRect());
			const QRectF block = text->mapRectToItem(safety, text->boundingRect());
			QVERIFY(qAbs(block.top() - tag_place.bottom()) < 0.5);
			QVERIFY(qAbs(block.center().x() - tag_place.center().x()) < 0.5);

				// The DN follows the pipe
			for (Conductor *pipe : terminal(safety, "N1")->conductors()) setPipeDn(pipe, 40);
			QCOMPARE(text->toPlainText(), QStringLiteral("P = 6 barg\nDN = 40/50"));
				// The words of the project
			PidCodification codification = m_project->pidCodification();
			codification.written_texts.insert(PidCodification::setPressureWord(), QStringLiteral("Ptarage ="));
			codification.written_texts.insert(PidCodification::safetySizeWord(), QStringLiteral("Ø"));
			m_project->setPidCodification(codification);
			QCOMPARE(text->toPlainText(), QStringLiteral("Ptarage = 6 barg\nØ 40/50"));

				// Undone: no pressure, no text
			m_folio->undoStack().undo();
			QVERIFY(!textShowing(safety, QETInformation::PID_SAFETY_TEXT));
			QCOMPARE(PidValveTag::safetyText(safety), QString());

				// Another valve writes none, and is not asked
			Element *valve = valveOnALine();
			setInfo(valve, QETInformation::PID_SET_PRESSURE, QStringLiteral("6 barg"));
			QCOMPARE(PidValveTag::safetyText(valve), QString());
			ElementTagWidget valve_tab(valve);
			QVERIFY(valve_tab.setPressureField()->isHidden());
				// Taken names: no datum of the codification may have them
			QVERIFY(!PidCodification::isDataName(QStringLiteral("set_pressure")));
			QVERIFY(!PidCodification::isDataName(QStringLiteral("safety_text")));
			QVERIFY(!PidCodification::isDataName(QStringLiteral("fail_text")));
		}

			// Step 10-f-3: an angle safety valve (its pipes from below and from
			// the right) has its tag left of it, kept by its right side; the
			// set pressure and DN go right under the tag, on that side, even
			// while the tag is empty, and stay under it when it is typed
		void theAngleSafetyValveWritesUnderItsTag()
		{
			m_project->setPidCodification(PidCodification());
			QDomDocument doc;
			doc.setContent(QStringLiteral(
				"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" pid_family=\"valve\" "
				"pid_class=\"safety_valve\" width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
				"<uuid uuid=\"{a1000000-0000-0000-0000-000000000007}\"/><names><name lang=\"en\">A</name></names>"
				"<description>"
				"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
				"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
				"<dynamic_text x=\"-17\" y=\"-12.5\" z=\"100\" text_width=\"-1\" Halignment=\"AlignRight\" "
				"Valignment=\"AlignVCenter\" frame=\"false\" rotation=\"0\" keep_visual_rotation=\"true\" "
				"text_from=\"ElementInfo\" uuid=\"{a1000000-0000-0000-0000-000000000008}\" "
				"font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\">"
				"<text></text><info_name>label</info_name></dynamic_text>"
				"<terminal name=\"N1\" x=\"0\" y=\"10\" orientation=\"s\" type=\"Generic\" medium=\"pipe\"/>"
				"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\" medium=\"pipe\"/>"
				"</description></definition>"));
			Element *safety = place(add(QStringLiteral("angle.elmt"), doc.documentElement()),
									QPointF(200, m_next_y += 200));
			QVERIFY(safety);
			DynamicElementTextItem *tag = textShowing(safety, QETInformation::ELMT_LABEL);
			QVERIFY(tag);
			QVERIFY(tag->toPlainText().isEmpty());
			const QRectF tag_place = tag->mapRectToItem(safety, tag->boundingRect());

			ElementTagWidget tab(safety);
			QVERIFY(tab.isSafetyValve());
			tab.setPressureField()->setText(QStringLiteral("6 barg"));
			QUndoCommand *undo = tab.associatedUndo();
			QVERIFY(undo);
			m_folio->undoStack().push(undo);
			DynamicElementTextItem *text = textShowing(safety, QETInformation::PID_SAFETY_TEXT);
			QVERIFY(text);
			QVERIFY(text->alignment() & Qt::AlignRight);
			QRectF block = text->mapRectToItem(safety, text->boundingRect());
			QVERIFY(qAbs(block.top() - tag_place.bottom()) < 0.5);
			QVERIFY(qAbs(block.right() - tag_place.right()) < 0.5);

				// The tag typed grows to the left: the block stays under it
			setInfo(safety, QETInformation::ELMT_LABEL, QStringLiteral("SV 104.01"));
			QCOMPARE(tag->toPlainText(), QStringLiteral("SV 104.01"));
			const QRectF filled = tag->mapRectToItem(safety, tag->boundingRect());
			QVERIFY(filled.width() > tag_place.width());
			QVERIFY(qAbs(filled.right() - tag_place.right()) < 0.5);
			QVERIFY(qAbs(filled.bottom() - tag_place.bottom()) < 0.5);
			block = text->mapRectToItem(safety, text->boundingRect());
			QVERIFY(qAbs(block.right() - filled.right()) < 0.5);
		}

			// The fail position of a controlled valve: an arrow by default, a
			// text right of the stem, both or none, a setting of the project
			// which every valve follows at once (step 10-f-2)
		void theFailPositionFollowsTheProject()
		{
			Element *valve = place(failValve(), QPointF(200, m_next_y += 200));
			QVERIFY(valve);
			QCOMPARE(PidValveTag::failText(valve), QString());
				// No fail position yet: no arrow, the top of the drawing is
			// that of the circle
			QVERIFY(valve->drawingRect().top() > -10);

				// Its option chosen: the text is placed at once, empty while
				// the project draws the arrow alone
			QUndoCommand *undo = PidDataOptions::optionsCommand(
						valve, {{QStringLiteral("command"), QStringLiteral("motor")},
								{PidCodification::failPositionOption(), QStringLiteral("closed")}});
			QVERIFY(undo);
			m_folio->undoStack().push(undo);
			DynamicElementTextItem *text = textShowing(valve, QETInformation::PID_FAIL_TEXT);
			QVERIFY(text);
			QCOMPARE(text->toPlainText(), QString());
				// Right of the stem
			QVERIFY(text->pos().x() + text->document()->documentMargin() > 0);
				// taller than the arrow (from -30 to -20), the foot of its
				// letters no lower than it: clear of the body (step 10-f-3)
			QVERIFY(text->boundingRect().height() > 10);
			QVERIFY2(text->pos().y() + text->boundingRect().height() - text->document()->documentMargin() <= -20 + 1,
					 qPrintable(QStringLiteral("y %1 h %2 m %3").arg(text->pos().y()).arg(text->boundingRect().height())
									.arg(text->document()->documentMargin())));
				// and its arrow drawn: the top of the drawing is that of the arrow
			QVERIFY(valve->drawingRect().top() < -25);

				// The text alone: written, the arrow hidden
			PidCodification codification = m_project->pidCodification();
			codification.fail_mark = PidCodification::FailMark::Text;
			m_project->setPidCodification(codification);
			QCOMPARE(PidValveTag::failText(valve), QStringLiteral("F.C."));
			QCOMPARE(text->toPlainText(), QStringLiteral("F.C."));
			QVERIFY(valve->drawingRect().top() > -10);
				// Both
			codification.fail_mark = PidCodification::FailMark::Both;
			codification.written_texts.insert(PidCodification::failTextWord(QStringLiteral("closed")),
											  QStringLiteral("NF"));
			m_project->setPidCodification(codification);
			QCOMPARE(text->toPlainText(), QStringLiteral("NF"));
			QVERIFY(valve->drawingRect().top() < -25);
				// None
			codification.fail_mark = PidCodification::FailMark::None;
			m_project->setPidCodification(codification);
			QCOMPARE(text->toPlainText(), QString());
			QVERIFY(valve->drawingRect().top() > -10);

				// Another position, then a manual valve: nothing written
			codification.fail_mark = PidCodification::FailMark::Text;
			m_project->setPidCodification(codification);
			valve->setOptionChoices({{QStringLiteral("command"), QStringLiteral("motor")},
									 {PidCodification::failPositionOption(), QStringLiteral("open")}});
			QCOMPARE(text->toPlainText(), QStringLiteral("F.O."));
			valve->setOptionChoices({{QStringLiteral("command"), QStringLiteral("manual")},
									 {PidCodification::failPositionOption(), QStringLiteral("open")}});
			QCOMPARE(text->toPlainText(), QString());

				// Undone: the text goes with the option
			m_folio->undoStack().undo();
			QVERIFY(!textShowing(valve, QETInformation::PID_FAIL_TEXT));

				// A condition on the reserved choice is left aside when the
				// choice is not given: a QElectroTech which knows nothing of it
				// draws the arrow
			const QString show_if = QStringLiteral("fail_position=closed;__fail_mark=arrow,both");
			QVERIFY(ElementOptions::isShown(show_if, {{QStringLiteral("fail_position"), QStringLiteral("closed")}}));
			QVERIFY(!ElementOptions::isShown(show_if, {{QStringLiteral("fail_position"), QStringLiteral("closed")},
													   {ElementPictureFactory::failMarkChoice(), QStringLiteral("text")}}));
		}

			// 10-g-ter (decision of 05/12/2026): the fail position offered with
			// a motor only, the valve made manual: its text goes with the
			// option in the same step, put back where it was by the undo;
			// "none" chosen keeps it, empty
		void theFailTextGoesWithItsHiddenOption()
		{
			Element *valve = place(failValve(false, true), QPointF(200, m_next_y += 200));
			QVERIFY(valve);
			const ElementOptions::Choices closed{{QStringLiteral("command"), QStringLiteral("motor")},
												 {PidCodification::failPositionOption(), QStringLiteral("closed")}};
			m_folio->undoStack().push(PidDataOptions::optionsCommand(valve, closed));
			DynamicElementTextItem *text = textShowing(valve, QETInformation::PID_FAIL_TEXT);
			QVERIFY(text);
			const QPointF moved = text->pos() + QPointF(5, -5);
			text->setPos(moved);

				// "none": the option still offered, the text stays
			QUndoCommand *none = PidDataOptions::optionsCommand(
						valve, {{QStringLiteral("command"), QStringLiteral("motor")}});
			QVERIFY(none);
			m_folio->undoStack().push(none);
			QCOMPARE(textShowing(valve, QETInformation::PID_FAIL_TEXT), text);
			m_folio->undoStack().undo();

				// manual: the option hidden, its choice and its text gone
			const int step = m_folio->undoStack().index();
			QUndoCommand *manual = PidDataOptions::optionsCommand(
						valve, {{QStringLiteral("command"), QStringLiteral("manual")},
								{PidCodification::failPositionOption(), QStringLiteral("closed")}});
			QVERIFY(manual);
			m_folio->undoStack().push(manual);
			QCOMPARE(m_folio->undoStack().index(), step + 1);
			QVERIFY(!valve->optionChoices().contains(PidCodification::failPositionOption()));
			QVERIFY(!textShowing(valve, QETInformation::PID_FAIL_TEXT));
				// undone: back where it was moved
			m_folio->undoStack().undo();
			QCOMPARE(valve->optionChoices(), closed);
			QCOMPARE(textShowing(valve, QETInformation::PID_FAIL_TEXT), text);
			QCOMPARE(text->pos(), moved);
			m_folio->undoStack().redo();
			QVERIFY(!textShowing(valve, QETInformation::PID_FAIL_TEXT));
				// a motor and a position again: a new text, at its usual place
			m_folio->undoStack().push(PidDataOptions::optionsCommand(valve, closed));
			DynamicElementTextItem *again = textShowing(valve, QETInformation::PID_FAIL_TEXT);
			QVERIFY(again);
			QCOMPARE(again->pos(), moved - QPointF(5, -5));
		}

			// A short stem (step 10-f-3, valves of 11_valves_short_stem): the
			// fail text, taller than the arrow, reaches up beside the actuator,
			// and goes right of it rather than bite into it
		void theFailTextKeepsClearOfTheActuator()
		{
			PidCodification codification = m_project->pidCodification();
			codification.fail_mark = PidCodification::FailMark::Text;
			m_project->setPidCodification(codification);
			Element *valve = place(failValve(true), QPointF(200, m_next_y += 200));
			QVERIFY(valve);
			QUndoCommand *undo = PidDataOptions::optionsCommand(
						valve, {{QStringLiteral("command"), QStringLiteral("motor")},
								{PidCodification::failPositionOption(), QStringLiteral("closed")}});
			QVERIFY(undo);
			m_folio->undoStack().push(undo);
			DynamicElementTextItem *text = textShowing(valve, QETInformation::PID_FAIL_TEXT);
			QVERIFY(text);
			QCOMPARE(text->toPlainText(), QStringLiteral("F.C."));
			const qreal margin = text->document()->documentMargin();
				// Still clear of the body: the foot of its letters no lower
				// than the arrow
			QVERIFY(text->pos().y() + text->boundingRect().height() - margin <= -20 + 1);
				// Its letters as high as the circle (bottom at -30): left of
				// them right of the circle (right at 10)
			QVERIFY(text->pos().y() + margin < -30);
			QVERIFY2(text->pos().x() + margin >= 10,
					 qPrintable(QStringLiteral("x %1 m %2").arg(text->pos().x()).arg(margin)));
		}

			// The words of the valves and the fail mark go through the CSV of
			// the presentation and through a saved project; none set, none
			// written
		void theValveTextsAreKept()
		{
			PidCodification codification;
			QVERIFY(!codification.hasTextSettings());
			QCOMPARE(codification.writtenText(PidCodification::setPressureWord()), QStringLiteral("P ="));
			QCOMPARE(codification.writtenText(PidCodification::failTextWord(QStringLiteral("locked"))),
					 QStringLiteral("F.L."));
			QVERIFY(!codification.presentationToCsv().contains(QStringLiteral("fail_position_mark")));
			codification.fail_mark = PidCodification::FailMark::Both;
			codification.written_texts.insert(PidCodification::failTextWord(QStringLiteral("open")), QStringLiteral("NO"));
			QVERIFY(codification.hasTextSettings());
			const QString csv = codification.presentationToCsv();
			QVERIFY(csv.contains(QStringLiteral("text_option;fail_position_mark;both")));
			QVERIFY(csv.contains(QStringLiteral("text_option;fail_open_text;NO")));
			const PidCodification back = PidCodification::fromCsv(csv);
			QVERIFY(back.fail_mark == PidCodification::FailMark::Both);
				// and the separator of a reducer (step 10-f-3), "×" by default
			QCOMPARE(back.writtenText(PidCodification::reducerSeparatorWord()), QStringLiteral("×"));
			codification.written_texts.insert(PidCodification::reducerSeparatorWord(), QStringLiteral("/"));
			QVERIFY(codification.presentationToCsv().contains(QStringLiteral("text_option;reducer_separator_text;/")));
			QCOMPARE(PidCodification::fromCsv(codification.presentationToCsv())
						 .writtenText(PidCodification::reducerSeparatorWord()), QStringLiteral("/"));
			QCOMPARE(back.writtenText(PidCodification::failTextWord(QStringLiteral("open"))), QStringLiteral("NO"));
			QCOMPARE(back.writtenText(PidCodification::failTextWord(QStringLiteral("closed"))), QStringLiteral("F.C."));

			QDomDocument document;
			QDomElement holder = document.createElement(QStringLiteral("project"));
			holder.appendChild(codification.toXml(document));
			PidCodification read;
			read.fromXml(holder);
			QVERIFY(read == codification);
				// A word not known is left out
			int skipped = 0;
			const PidCodification wrong = PidCodification::fromCsv(
						QStringLiteral("text_option;fail_position_mark;sometimes\n"), &skipped);
			QVERIFY(wrong.fail_mark == PidCodification::FailMark::Arrow);
			QCOMPARE(skipped, 1);
		}

			// An electrical symbol has none of it
		void anElectricalSymbolIsLeftAlone()
		{
			QDomDocument de;
			const ElementsLocation electrical = add(QStringLiteral("e.elmt"),
				definition(de, QStringLiteral("a1000000-0000-0000-0000-000000000005"), QString(),
						   QStringLiteral("<terminal name=\"1\" x=\"0\" y=\"10\" orientation=\"s\" type=\"Generic\"/>")));
			Element *e = place(electrical, QPointF(0, -400));
			QVERIFY(e);
			setInfo(e, QETInformation::ELMT_LABEL, QStringLiteral("K1"));
			QCOMPARE(e->pidTagModel(), QString());
			QCOMPARE(label(e), QStringLiteral("K1"));
			QVERIFY(!PidValveTag::isControlledValve(e));
			QVERIFY(!PidValveTag::bubbleOf(e));
		}
};

QET_APP_TEST_MAIN(tst_pidvalvetag)
#include "tst_pidvalvetag.moc"

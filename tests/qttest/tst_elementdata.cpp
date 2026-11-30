// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "piddataoptions.h"
#include "pidtag.h"
#include "pidtooltip.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "ui/customelementinfopartwidget.h"
#include "ui/elementdatawidget.h"
#include "ui/elementinfopartwidget.h"
#include "ui/elementinfowidget.h"
#include "ui/elementoptionswidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/elementtagwidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDomDocument>
#include <QLabel>
#include <QLineEdit>

// The data a project asks of its P&ID symbols (step 9a and 9b): declared by
// class of symbol in its codification, typed in the Data section of the P&ID
// tab, kept as information of the placed element ("pid_" then the name), as a
// custom property of QElectroTech is. The Informations tab does not show them
// for a P&ID symbol, and does not lose them; an electrical element is as before.
class tst_elementdata : public QObject
{
	Q_OBJECT

		// A symbol of 40 x 40 with two terminals; @p attributes go in
		// <definition> (pid_family, pid_class...)
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &name,
								  const QString &attributes)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %1 "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%2}\"/><names><name lang=\"en\">%3</name></names>"
			"<description>"
			"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<terminal uuid=\"{%4}\" name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"/>"
			"<terminal uuid=\"{%5}\" name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"/>"
			"</description></definition>")
			.arg(attributes, uuid, name,
				 QUuid::createUuid().toString(QUuid::WithoutBraces),
				 QUuid::createUuid().toString(QUuid::WithoutBraces)));
		return doc.documentElement();
	}

		// A pump with a motor (electric or thermal, a circle) and a speed
		// (fixed, variable: an arrow across it, two speeds: nothing drawn),
		// as the symbols of step 9a-ter
	static QDomElement drivenDefinition(QDomDocument &doc)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"pid_family=\"equipment\" pid_class=\"pump\" "
			"width=\"80\" height=\"80\" hotspot_x=\"40\" hotspot_y=\"40\">"
			"<uuid uuid=\"{55555555-5555-5555-5555-555555555555}\"/><names><name lang=\"en\">Driven pump</name></names>"
			"<options>"
			"<option name=\"motor\" default=\"electric\"><names><name lang=\"en\">Motor</name></names>"
			"<value name=\"electric\"><names><name lang=\"en\">Electric</name></names></value>"
			"<value name=\"thermal\"><names><name lang=\"en\">Thermal</name></names></value></option>"
			"<option name=\"speed\" default=\"fixed\"><names><name lang=\"en\">Speed</name></names>"
			"<value name=\"fixed\"><names><name lang=\"en\">Fixed</name></names></value>"
			"<value name=\"variable\"><names><name lang=\"en\">Variable</name></names></value>"
			"<value name=\"two_speeds\"><names><name lang=\"en\">Two speeds</name></names></value></option>"
			"</options>"
			"<description>"
			"<ellipse x=\"-30\" y=\"10\" width=\"20\" height=\"20\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<ellipse x=\"-10\" y=\"-30\" width=\"20\" height=\"20\" show_if=\"motor=electric,thermal\" "
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<line x1=\"-12\" y1=\"-8\" x2=\"12\" y2=\"-32\" show_if=\"speed=variable\" "
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<terminal uuid=\"{%1}\" name=\"N1\" x=\"-40\" y=\"20\" orientation=\"w\" type=\"Generic\"/>"
			"<terminal uuid=\"{%2}\" name=\"N2\" x=\"0\" y=\"20\" orientation=\"e\" type=\"Generic\"/>"
			"</description></definition>")
			.arg(QUuid::createUuid().toString(QUuid::WithoutBraces),
				 QUuid::createUuid().toString(QUuid::WithoutBraces)));
		return doc.documentElement();
	}

		// A pump whose motor stands on its axis, or left of a gearbox which
		// does (step 9a-quater): the signal terminal S1 at the top of what
		// stands on the axis, x = 0, as the symbols of step 9a-ter
	static QDomElement gearedDefinition(QDomDocument &doc)
	{
		const QString style = QStringLiteral(
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\" antialias=\"false\"");
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"pid_family=\"equipment\" pid_class=\"pump\" "
			"width=\"80\" height=\"80\" hotspot_x=\"40\" hotspot_y=\"40\">"
			"<uuid uuid=\"{66666666-6666-6666-6666-666666666666}\"/><names><name lang=\"en\">Geared pump</name></names>"
			"<options>"
			"<option name=\"motor\" default=\"electric\"><names><name lang=\"en\">Motor</name></names>"
			"<value name=\"electric\"><names><name lang=\"en\">Electric</name></names></value></option>"
			"<option name=\"speed\" default=\"fixed\"><names><name lang=\"en\">Speed</name></names>"
			"<value name=\"fixed\"><names><name lang=\"en\">Fixed</name></names></value>"
			"<value name=\"two_speeds\"><names><name lang=\"en\">Two speeds</name></names></value></option>"
			"<option name=\"gear\" default=\"none\"><names><name lang=\"en\">Gearbox</name></names>"
			"<value name=\"none\"><names><name lang=\"en\">None</name></names></value>"
			"<value name=\"fixed\"><names><name lang=\"en\">Gearbox</name></names></value></option>"
			"</options>"
			"<description>"
			"<ellipse x=\"-10\" y=\"10\" width=\"20\" height=\"20\" %1/>"
			"<ellipse x=\"-10\" y=\"-30\" width=\"20\" height=\"20\" show_if=\"motor=electric;gear=none\" %1/>"
			"<ellipse x=\"-30\" y=\"-30\" width=\"20\" height=\"20\" show_if=\"motor=electric;gear=fixed\" %1/>"
			"<rect x=\"-10\" y=\"-30\" width=\"20\" height=\"20\" show_if=\"gear=fixed\" %1/>"
			"<terminal uuid=\"{%2}\" name=\"N1\" x=\"-10\" y=\"20\" orientation=\"w\" type=\"Generic\"/>"
			"<terminal uuid=\"{%3}\" name=\"N2\" x=\"10\" y=\"20\" orientation=\"e\" type=\"Generic\"/>"
			"<terminal uuid=\"{%4}\" name=\"S1\" x=\"0\" y=\"-30\" orientation=\"n\" type=\"Generic\" medium=\"signal\"/>"
			"</description></definition>")
			.arg(style, QUuid::createUuid().toString(QUuid::WithoutBraces),
				 QUuid::createUuid().toString(QUuid::WithoutBraces),
				 QUuid::createUuid().toString(QUuid::WithoutBraces)));
		return doc.documentElement();
	}

		// The text of @p element showing @p info_name, null when none does
	static DynamicElementTextItem *textOf(Element *element, const QString &info_name)
	{
		for (DynamicElementTextItem *text : element->dynamicTextItems()) {
			if (text->infoName() == info_name) {
				return text;
			}
		}
		return nullptr;
	}

	static ElementsLocation add(QETProject &project, const QString &file, const QDomElement &definition)
	{
		project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/test"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/test/") + file, &project);
	}

	static Element *place(Diagram *folio, const ElementsLocation &location)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (element) folio->addItem(element);
		return element;
	}

	static void give(Element *element, const QString &key, const QString &value)
	{
		DiagramContext information = element->elementInformations();
		information.addValue(key, value);
		element->setElementInformations(information);
	}

	static QString held(Element *element, const QString &key)
	{
		return element->elementInformations().value(key).toString();
	}

		// What a company would import: the data of its pumps and blowers
	static QString dataLines()
	{
		return QStringLiteral(
			"kind;code;name;family\n"
			"data;pump blower;power;Rated power;kW;number\n"
			"data;pump blower;starter;Starter;;list;direct|soft starter|drive\n"
			"data;pump blower;insulated;Insulated;;yes_no\n"
			"data;pump;checked;Checked;;yes_no\n"
			"data;pump;note;;;text;;PumpNote\n");
	}

		// A starter which follows the options of the pump, and a datum which
		// a pump at variable speed has only (step 9a-bis)
	static QString conditionLines()
	{
		return QStringLiteral(
			"kind;code;name;family\n"
			"data;pump;starter;Starter;;list;\"direct[motor=electric;speed=fixed]|soft starter[speed=fixed]|"
			"two speeds[speed=two_speeds]|drive[speed=variable]\"\n"
			"data;pump;bypass[speed=variable];Bypass;;yes_no\n");
	}

		// The label and the description of a value of the starter (step
		// 9a-quinquies), a ";" in the description, without quotes
	static QString labelLines()
	{
		return QStringLiteral(
			"data_value;starter;drive;Variable frequency drive;Soft start; speed set while running.\n");
	}

	static QStringList customKeys(QWidget *tab)
	{
		QStringList keys;
		for (CustomElementInfoPartWidget *row : tab->findChildren<CustomElementInfoPartWidget *>()) {
			keys << row->key();
		}
		keys.sort();
		return keys;
	}

		// A project with a pump and a valve (P&ID symbols with a class), a
		// fitting without class and an electrical symbol
	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
	ElementsLocation m_pump, m_valve, m_fitting, m_electrical, m_driven, m_geared;

	static QComboBox *starterList(const ElementDataWidget &section)
	{
		return qobject_cast<QComboBox *>(section.fieldOf(QStringLiteral("pid_starter")));
	}

	static QStringList listed(QComboBox *list)
	{
		QStringList values;
		for (int i = 0 ; list && i < list->count() ; ++i) {
			values << list->itemData(i).toString();
		}
		return values;
	}

	static ElementOptions::Choices speed(const QString &value)
	{
		return {{QStringLiteral("speed"), value}};
	}

	private slots:
		void init()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("test"), NamesList());
			QDomDocument d1, d2, d3, d4, d5, d6;
			m_driven = add(*m_project, "driven.elmt", drivenDefinition(d5));
			QVERIFY(m_driven.exist());
			m_geared = add(*m_project, "geared.elmt", gearedDefinition(d6));
			QVERIFY(m_geared.exist());
			m_pump = add(*m_project, "pump.elmt", definition(d1, "11111111-1111-1111-1111-111111111111", "Pump",
							QStringLiteral("pid_family=\"equipment\" pid_class=\"pump\" prefix=\"PC\"")));
			m_valve = add(*m_project, "valve.elmt", definition(d2, "22222222-2222-2222-2222-222222222222", "Valve",
							QStringLiteral("pid_family=\"valve\" pid_class=\"valve\"")));
			m_fitting = add(*m_project, "tee.elmt", definition(d3, "33333333-3333-3333-3333-333333333333", "Tee",
							QStringLiteral("pid_family=\"pipe\"")));
			m_electrical = add(*m_project, "coil.elmt", definition(d4, "44444444-4444-4444-4444-444444444444", "Coil",
							QString()));
			QVERIFY(m_pump.exist() && m_valve.exist() && m_fitting.exist() && m_electrical.exist());
			m_folio = m_project->addNewDiagram();
		}

		void cleanup()
		{
			delete m_project;
			m_project = nullptr;
		}

			// A file declares the data, by class; what cannot be one is left out
		void aFileDeclaresTheData()
		{
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(dataLines() + QStringLiteral(
				"donnée;pump;pid_Flow;Débit;m3/h;nombre\n"          // French words, the prefix, a capital
				"data;pump;train;Train;;text\n"                     // a field of the tag
				"data;pump;power;Again;kW;number\n"                 // said twice
				"data;pump;speed;Speed;rpm;quantity\n"              // no such kind
				"data;;head;Head;m;number\n"                        // no class
				"data;pump;duty;Duty;;list\n"                       // a list without values
				"data;pump;model;Model;;text;a|b\n"                 // values without a list
				"data;pump;2nd;Second;;text\n"), &skipped);         // a name which cannot be one
			QCOMPARE(skipped, 7);
			QCOMPARE(read.data_fields.size(), 6);
			QVERIFY(read.hasCodes());
			QVERIFY(!read.hasCodeLists());

			const PidCodification::DataField power = read.data_fields.at(0);
			QCOMPARE(power.name, QStringLiteral("power"));
			QCOMPARE(power.key(), QStringLiteral("pid_power"));
			QCOMPARE(power.classes, QStringList({QStringLiteral("pump"), QStringLiteral("blower")}));
			QCOMPARE(power.title(), QStringLiteral("Rated power"));
			QCOMPARE(power.unit, QStringLiteral("kW"));
			QCOMPARE(power.kind, PidCodification::DataKind::Number);

			const PidCodification::DataField starter = read.data_fields.at(1);
			QCOMPARE(starter.kind, PidCodification::DataKind::List);
			QCOMPARE(starter.values, QStringList({QStringLiteral("direct"), QStringLiteral("soft starter"),
												 QStringLiteral("drive")}));
			QCOMPARE(read.data_fields.at(2).kind, PidCodification::DataKind::YesNo);
				// no label: the name; the name of DEXPI is kept
			QCOMPARE(read.data_fields.at(4).title(), QStringLiteral("note"));
			QCOMPARE(read.data_fields.at(4).dexpi, QStringLiteral("PumpNote"));
			QCOMPARE(read.data_fields.at(5).key(), QStringLiteral("pid_flow"));
			QCOMPARE(read.data_fields.at(5).kind, PidCodification::DataKind::Number);

				// by class, in the order of the file
			QCOMPARE(read.dataFieldsOf(QStringLiteral("pump")).size(), 6);
			QCOMPARE(read.dataFieldsOf(QStringLiteral("blower")).size(), 3);
			QVERIFY(read.dataFieldsOf(QStringLiteral("valve")).isEmpty());
			QVERIFY(read.dataFieldsOf(QString()).isEmpty());
		}

			// The project keeps them, and gives them back as a file of codes;
			// a project without any writes nothing
		void theProjectKeepsTheData()
		{
			const PidCodification read = PidCodification::fromCsv(dataLines());
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			QCOMPARE(holder.firstChildElement().elementsByTagName(QStringLiteral("data_field")).size(), 5);
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);

			QCOMPARE(PidCodification::fromCsv(read.codesToCsv()), read);
			QVERIFY(read.codesToCsv().contains(QStringLiteral("data;pump blower;power;Rated power;kW;number\n")));
			QVERIFY(!read.presentationToCsv().contains(QStringLiteral("power")));

			PidCodification plain;
			plain.fluids << PidCodification::Entry{QStringLiteral("W01"), QStringLiteral("Raw water"), QString()};
			QDomDocument other;
			QVERIFY(plain.toXml(other).elementsByTagName(QStringLiteral("data_field")).isEmpty());
			QVERIFY(!plain.codesToCsv().contains(QStringLiteral("data")));

				// a file of fluids takes no data away; one of data replaces them
			const PidCodification kept = plain.completedWith(read);
			QCOMPARE(kept.data_fields, read.data_fields);
			QCOMPARE(kept.fluids.size(), 1);
			const PidCodification one = PidCodification::fromCsv(QStringLiteral("data;pump;head;Head;m;number\n"));
			const PidCodification replaced = one.completedWith(kept);
			QCOMPARE(replaced.data_fields.size(), 1);
			QCOMPARE(replaced.fluids.size(), 1);
		}

			// A value of a list, or a whole datum, may want an option of the
			// symbol (step 9a-bis): its condition between brackets, with the
			// words of show_if; kept by the project and by its file of codes
		void aValueMayWantAnOption()
		{
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(conditionLines() + QStringLiteral(
				"data;pump;bad1;Bad;;list;\"a[speed]|b\"\n"             // no "="
				"data;pump;bad2;Bad;;list;\"a[speed=fixed|b\"\n"        // not closed
				"data;pump;bad3[speed=];Bad;;yes_no\n"                  // no value
				"data;pump;bad4;Bad;;list;\"a[sp eed=fixed]|b\"\n"),    // not a name
				&skipped);
			QCOMPARE(skipped, 4);
			QCOMPARE(read.data_fields.size(), 2);

			const PidCodification::DataField starter = read.data_fields.at(0);
			QCOMPARE(starter.values, QStringList({QStringLiteral("direct"), QStringLiteral("soft starter"),
												 QStringLiteral("two speeds"), QStringLiteral("drive")}));
			QCOMPARE(starter.value_conditions.value(QStringLiteral("direct")),
					 QStringLiteral("motor=electric;speed=fixed"));
			QVERIFY(starter.condition.isEmpty());
			const PidCodification::DataField bypass = read.data_fields.at(1);
			QCOMPARE(bypass.name, QStringLiteral("bypass"));
			QCOMPARE(bypass.condition, QStringLiteral("speed=variable"));
			QCOMPARE(ElementOptions::optionNames(starter.value_conditions.value(QStringLiteral("direct"))),
					 QStringList({QStringLiteral("motor"), QStringLiteral("speed")}));

				// the values the options allow, in order
			const ElementOptions::Choices fixed{{QStringLiteral("motor"), QStringLiteral("electric")},
												{QStringLiteral("speed"), QStringLiteral("fixed")}};
			QCOMPARE(starter.allowedValues(fixed),
					 QStringList({QStringLiteral("direct"), QStringLiteral("soft starter")}));
			const ElementOptions::Choices variable{{QStringLiteral("motor"), QStringLiteral("electric")},
												   {QStringLiteral("speed"), QStringLiteral("variable")}};
			QCOMPARE(starter.allowedValues(variable), QStringList({QStringLiteral("drive")}));
			const ElementOptions::Choices thermal{{QStringLiteral("motor"), QStringLiteral("thermal")},
												  {QStringLiteral("speed"), QStringLiteral("fixed")}};
			QCOMPARE(starter.allowedValues(thermal), QStringList({QStringLiteral("soft starter")}));
				// a symbol without these options: every value
			QCOMPARE(starter.allowedValues({}), starter.values);
			QVERIFY(starter.allows(QStringLiteral("not in the list"), variable));
			QVERIFY(bypass.isShownWith(variable));
			QVERIFY(!bypass.isShownWith(fixed));
			QVERIFY(bypass.isShownWith({}));

				// kept by the project, and by its file of codes
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			const QDomElement written = holder.firstChildElement().lastChildElement(QStringLiteral("data_field"));
			QCOMPARE(written.attribute(QStringLiteral("name")), QStringLiteral("bypass"));
			QCOMPARE(written.attribute(QStringLiteral("show_if")), QStringLiteral("speed=variable"));
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);
			QCOMPARE(PidCodification::fromCsv(read.codesToCsv()), read);
			QVERIFY(read.codesToCsv().contains(QStringLiteral(
				"data;pump;starter;Starter;;list;\"direct[motor=electric;speed=fixed]|soft starter[speed=fixed]|"
				"two speeds[speed=two_speeds]|drive[speed=variable]\"\n")));
			QVERIFY(read.codesToCsv().contains(QStringLiteral("data;pump;bypass[speed=variable];Bypass;;yes_no\n")));
		}

			// The section has the lines of the class of the symbol, and only
			// a P&ID symbol which has some has the section
		void theSectionHasTheDataOfTheClass()
		{
			Element *pump = place(m_folio, m_pump);
			Element *valve = place(m_folio, m_valve);
			Element *coil = place(m_folio, m_electrical);
			QVERIFY(pump && valve && coil);
			QVERIFY(!ElementDataWidget::isWanted(pump));   // the project declares nothing yet

			m_project->setPidCodification(PidCodification::fromCsv(dataLines()));
			QVERIFY(ElementDataWidget::isWanted(pump));
			QVERIFY(!ElementDataWidget::isWanted(valve));
			QVERIFY(!ElementDataWidget::isWanted(coil));
			QVERIFY(!ElementDataWidget::isWanted(nullptr));

			ElementDataWidget section(pump);
			QVERIFY(qobject_cast<QLineEdit *>(section.fieldOf(QStringLiteral("pid_power"))));
			QVERIFY(qobject_cast<QComboBox *>(section.fieldOf(QStringLiteral("pid_starter"))));
			QVERIFY(qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_insulated"))));
			QVERIFY(qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_checked"))));
			QVERIFY(qobject_cast<QLineEdit *>(section.fieldOf(QStringLiteral("pid_note"))));
			QVERIFY(!section.fieldOf(PidTag::unitKey()));
				// named in clear, with the unit
			QStringList labels;
			for (QLabel *label : section.findChildren<QLabel *>()) labels << label->text();
			QVERIFY(labels.contains(QStringLiteral("Rated power:")));
			QVERIFY(labels.contains(QStringLiteral("kW")));
			QVERIFY(labels.contains(QStringLiteral("note:")));
				// nothing, then the values of the list
			QCOMPARE(qobject_cast<QComboBox *>(section.fieldOf(QStringLiteral("pid_starter")))->count(), 4);

				// in the P&ID tab of the properties
			ElementPropertiesWidget panel(pump);
			QVERIFY(panel.findChild<ElementDataWidget *>());
			ElementPropertiesWidget other(valve);
			QVERIFY(!other.findChild<ElementDataWidget *>());
		}

			// A line gives the element an information, with undo; emptied, it
			// takes it away
		void aLineIsAnInformationOfTheElement()
		{
			PidCodification codification = PidCodification::fromCsv(dataLines());
			codification.decimal = PidCodification::Decimal::Comma;
			m_project->setPidCodification(codification);
			Element *pump = place(m_folio, m_pump);
			ElementDataWidget section(pump);
			QVERIFY(!section.associatedUndo());

			auto *power = qobject_cast<QLineEdit *>(section.fieldOf(QStringLiteral("pid_power")));
			auto *starter = qobject_cast<QComboBox *>(section.fieldOf(QStringLiteral("pid_starter")));
			auto *insulated = qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_insulated")));
			QVERIFY(power && starter && insulated);
			power->setText(QStringLiteral("7,5"));
			starter->setCurrentIndex(starter->findData(QStringLiteral("drive")));
			insulated->setChecked(true);
			section.apply();
				// a file has a point, whatever the project writes
			QCOMPARE(held(pump, QStringLiteral("pid_power")), QStringLiteral("7.5"));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));
			QCOMPARE(held(pump, QStringLiteral("pid_insulated")), QStringLiteral("true"));
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_checked")));
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_note")));
			QCOMPARE(power->text(), QStringLiteral("7,5"));
			QVERIFY(!section.associatedUndo());

			m_folio->undoStack().undo();
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_power")));
			QCOMPARE(power->text(), QString());   // the section follows
			QVERIFY(!insulated->isChecked());
			m_folio->undoStack().redo();
			QCOMPARE(power->text(), QStringLiteral("7,5"));
			QCOMPARE(starter->currentData().toString(), QStringLiteral("drive"));

				// emptied, unticked, nothing picked: the information goes
			power->clear();
			starter->setCurrentIndex(0);
			insulated->setChecked(false);
			section.apply();
			for (const QString &key : {QStringLiteral("pid_power"), QStringLiteral("pid_starter"),
									   QStringLiteral("pid_insulated")}) {
				QVERIFY2(!pump->elementInformations().contains(key), qPrintable(key));
			}
		}

			// Live, a line is applied when it is left
		void liveALineIsAppliedWhenLeft()
		{
			m_project->setPidCodification(PidCodification::fromCsv(dataLines()));
			Element *pump = place(m_folio, m_pump);
			ElementDataWidget section(pump);
			section.setLiveEdit(true);
			auto *checked = qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_checked")));
			QVERIFY(checked);
			checked->click();
			QCOMPARE(held(pump, QStringLiteral("pid_checked")), QStringLiteral("true"));
			auto *note = qobject_cast<QLineEdit *>(section.fieldOf(QStringLiteral("pid_note")));
			note->setText(QStringLiteral("to be confirmed"));
			emit note->editingFinished();
			QCOMPARE(held(pump, QStringLiteral("pid_note")), QStringLiteral("to be confirmed"));
		}

			// A line which was not touched changes nothing, whatever it holds
		void anUntouchedLineChangesNothing()
		{
			m_project->setPidCodification(PidCodification::fromCsv(dataLines()));
			Element *pump = place(m_folio, m_pump);
			give(pump, QStringLiteral("pid_insulated"), QStringLiteral("false"));
			give(pump, QStringLiteral("pid_note"), QStringLiteral("two\nlines"));
			give(pump, QStringLiteral("pid_power"), QStringLiteral("about 7"));
			give(pump, QStringLiteral("pid_starter"), QStringLiteral("star-delta"));
			const DiagramContext before = pump->elementInformations();

			ElementDataWidget section(pump);
			QCOMPARE(section.edited(), before);
			QVERIFY(!section.associatedUndo());
				// a value the list has no more is shown, and kept
			auto *starter = qobject_cast<QComboBox *>(section.fieldOf(QStringLiteral("pid_starter")));
			QCOMPARE(starter->currentData().toString(), QStringLiteral("star-delta"));
			QCOMPARE(starter->count(), 5);

				// another line edited: these stay as they are
			qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_checked")))->setChecked(true);
			section.apply();
			QCOMPARE(held(pump, QStringLiteral("pid_checked")), QStringLiteral("true"));
			QCOMPARE(held(pump, QStringLiteral("pid_insulated")), QStringLiteral("false"));
			QCOMPARE(held(pump, QStringLiteral("pid_note")), QStringLiteral("two\nlines"));
			QCOMPARE(held(pump, QStringLiteral("pid_power")), QStringLiteral("about 7"));
		}

			// What is filled and the project does not declare for this class
			// is shown under its key, never hidden; emptied, its line goes
		void aValueNotDeclaredIsShown()
		{
			Element *valve = place(m_folio, m_valve);
			Element *tee = place(m_folio, m_fitting);
			give(valve, QStringLiteral("pid_power"), QStringLiteral("0.37"));
				// a field of the tag has its line in the Tag section...
			give(valve, PidTag::unitKey(), QStringLiteral("U01"));
			QVERIFY(ElementTagWidget::shownKeys(valve).contains(PidTag::unitKey()));
			const QList<PidCodification::DataField> fields = ElementDataWidget::fieldsOf(valve);
			QCOMPARE(fields.size(), 1);
			QCOMPARE(fields.first().key(), QStringLiteral("pid_power"));
				// ...unless the symbol has no tag: then here
				// (the unit is the plant of QElectroTech, in the Informations
				// tab: a field of the tag which begins with "pid_")
			give(tee, PidTag::trainKey(), QStringLiteral("1"));
			QVERIFY(ElementTagWidget::shownKeys(tee).isEmpty());
			QCOMPARE(ElementDataWidget::fieldsOf(tee).size(), 1);

			ElementDataWidget section(valve);
			auto *power = qobject_cast<QLineEdit *>(section.fieldOf(QStringLiteral("pid_power")));
			QVERIFY(power);
			QCOMPARE(power->text(), QStringLiteral("0.37"));
			QStringList labels;
			for (QLabel *label : section.findChildren<QLabel *>()) labels << label->text();
			QVERIFY(labels.contains(QStringLiteral("pid_power:")));

			section.setLiveEdit(true);
			power->clear();
			emit power->editingFinished();
			QVERIFY(!valve->elementInformations().contains(QStringLiteral("pid_power")));
			QVERIFY(!section.fieldOf(QStringLiteral("pid_power")));
			QCOMPARE(held(valve, PidTag::unitKey()), QStringLiteral("U01"));
				// undone, the line is back
			m_folio->undoStack().undo();
			QVERIFY(section.fieldOf(QStringLiteral("pid_power")));
		}

			// The standby is the one datum QElectroTech knows: the project
			// says which classes have it, its values are fixed, never typed
		void theValuesOfTheStandbyAreFixed()
		{
			int skipped = -1;
				// whatever the file says of its kind and of its values
			const PidCodification read = PidCodification::fromCsv(QStringLiteral(
				"data;pump;standby;Standby;;yes_no\n"
				"data;blower;duty;Duty;;list;a|b\n"), &skipped);
			QCOMPARE(skipped, 0);
			const PidCodification::DataField standby = read.data_fields.first();
			QCOMPARE(standby.key(), PidCodification::standbyKey());
			QCOMPARE(standby.kind, PidCodification::DataKind::List);
			QCOMPARE(standby.values, QStringList({QStringLiteral("installed"), QStringLiteral("spare")}));
			QCOMPARE(standby.values, PidCodification::standbyValues());
			QCOMPARE(PidCodification::fromCsv(read.codesToCsv()), read);
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);
				// named in clear; another list shows its values as they are
			QCOMPARE(PidCodification::dataValueName(standby, QStringLiteral("installed")),
					 QStringLiteral("Installed standby"));
			QCOMPARE(PidCodification::dataValueName(standby, QStringLiteral("spare")),
					 QStringLiteral("Spare in its crate"));
			QCOMPARE(PidCodification::dataValueName(read.data_fields.at(1), QStringLiteral("a")),
					 QStringLiteral("a"));
		}

			// What may not be said together is one datum with a list: a
			// standby is installed, or kept in its crate, or the symbol is none
		void aStandbyIsOneListOfThreeStates()
		{
			m_project->setPidCodification(PidCodification::fromCsv(dataLines() + QStringLiteral(
				"data;pump;standby;Standby\n")));
			Element *pump = place(m_folio, m_pump);
			ElementDataWidget section(pump);
			section.setLiveEdit(true);
			auto *standby = qobject_cast<QComboBox *>(section.fieldOf(PidCodification::standbyKey()));
			QVERIFY(standby);
			QCOMPARE(standby->count(), 3);   // none, installed, spare
			QCOMPARE(standby->currentIndex(), 0);
			QCOMPARE(standby->itemText(1), QStringLiteral("Installed standby"));
			QCOMPARE(standby->itemText(2), QStringLiteral("Spare in its crate"));
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_standby")));

			standby->setCurrentIndex(standby->findData(PidCodification::standbySpare()));
			emit standby->activated(standby->currentIndex());
			QCOMPARE(held(pump, QStringLiteral("pid_standby")), QStringLiteral("spare"));
			standby->setCurrentIndex(standby->findData(PidCodification::standbyInstalled()));
			emit standby->activated(standby->currentIndex());
			QCOMPARE(held(pump, QStringLiteral("pid_standby")), QStringLiteral("installed"));
				// no standby: nothing is written
			standby->setCurrentIndex(0);
			emit standby->activated(0);
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_standby")));
		}

			// A symbol which becomes a spare kept in its crate says so on the
			// folio: a text placed under it, which the user moves, empty when
			// it is a spare no more; an installed standby writes nothing
		void aSpareWritesItsTextOnTheFolio()
		{
			PidCodification codification = PidCodification::fromCsv(dataLines() + QStringLiteral(
				"data;pump;standby;Standby\n"));
			m_project->setPidCodification(codification);
			Element *pump = place(m_folio, m_pump);
			QVERIFY(!pump->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			QCOMPARE(pump->pidStandbyText(), QString());
			const int before = pump->dynamicTextItems().size();

			ElementDataWidget section(pump);
			section.setLiveEdit(true);
			auto *standby = qobject_cast<QComboBox *>(section.fieldOf(PidCodification::standbyKey()));
			QVERIFY(standby);
			const auto pick = [standby](const QString &value) {
				standby->setCurrentIndex(value.isEmpty() ? 0 : standby->findData(value));
				emit standby->activated(standby->currentIndex());
			};

			pick(PidCodification::standbyInstalled());
			QVERIFY(!pump->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			QCOMPARE(pump->dynamicTextItems().size(), before);

			pick(PidCodification::standbySpare());
			QVERIFY(pump->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			DynamicElementTextItem *text = pump->dynamicTextItems().last();
			QCOMPARE(text->infoName(), QETInformation::PID_STANDBY_TEXT);
			QCOMPARE(text->toPlainText(), QStringLiteral("Spare in its crate"));
				// under the symbol, centred
			const QRectF placed = text->mapRectToItem(pump, text->boundingRect());
			QVERIFY2(placed.top() >= pump->boundingRect().bottom() - 1.0,
					 qPrintable(QStringLiteral("%1 / %2").arg(placed.top()).arg(pump->boundingRect().bottom())));
			QVERIFY2(qAbs(placed.center().x() - pump->boundingRect().center().x()) < 2.0,
					 qPrintable(QString::number(placed.center().x())));

				// moved, then a spare no more: it shows nothing, and stays
			text->setPos(text->pos().x(), 60);
			pick(QString());
			QCOMPARE(text->toPlainText(), QString());
			QCOMPARE(pump->pidStandbyText(), QString());
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
				// a spare again: the same text, where it was put, no second one
			pick(PidCodification::standbySpare());
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			QCOMPARE(text->toPlainText(), QStringLiteral("Spare in its crate"));
			QCOMPARE(text->pos().y(), 60.0);

				// the text is a setting of the presentation of the project
			codification.spare_text = QStringLiteral("IN CRATE");
			m_project->setPidCodification(codification);
			QCOMPARE(text->toPlainText(), QStringLiteral("IN CRATE"));
		}

			// The value and its text are one change: undone and redone together
		void theTextOfASpareIsUndoneWithIt()
		{
			m_project->setPidCodification(PidCodification::fromCsv(QStringLiteral("data;pump;standby;Standby\n")));
			Element *pump = place(m_folio, m_pump);
			const int before = pump->dynamicTextItems().size();
			ElementDataWidget section(pump);
			auto *standby = qobject_cast<QComboBox *>(section.fieldOf(PidCodification::standbyKey()));
			QVERIFY(standby);
			standby->setCurrentIndex(standby->findData(PidCodification::standbySpare()));
			section.apply();
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			QCOMPARE(held(pump, PidCodification::standbyKey()), QStringLiteral("spare"));

			m_folio->undoStack().undo();
			QCOMPARE(pump->dynamicTextItems().size(), before);
			QVERIFY(!pump->elementInformations().contains(PidCodification::standbyKey()));
			QVERIFY(!pump->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			m_folio->undoStack().redo();
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			QCOMPARE(pump->dynamicTextItems().last()->toPlainText(), QStringLiteral("Spare in its crate"));

				// saved as any text of the element: the name of what it shows
			QDomDocument doc;
			const QDomElement saved = pump->dynamicTextItems().last()->toXml(doc);
			QCOMPARE(saved.firstChildElement(QStringLiteral("info_name")).text(),
					 QETInformation::PID_STANDBY_TEXT);
		}

			// The text of a spare is a setting of the presentation, kept by
			// the project and by a file; none: the name of the value
		void theTextOfASpareIsASetting()
		{
			QCOMPARE(PidCodification().spareText(), QStringLiteral("Spare in its crate"));
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(QStringLiteral(
				"text_option;spare_text;IN CRATE\n"
				"text_option;spare_text;\n"), &skipped);
			QCOMPARE(skipped, 1);
			QCOMPARE(read.spareText(), QStringLiteral("IN CRATE"));
			QVERIFY(read.hasTextSettings());
			QVERIFY(read.presentationToCsv().contains(QStringLiteral("text_option;spare_text;IN CRATE\n")));
			QVERIFY(!read.codesToCsv().contains(QStringLiteral("spare_text")));
			QCOMPARE(PidCodification::fromCsv(read.presentationToCsv()).spare_text, QStringLiteral("IN CRATE"));
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);
				// a project without one writes nothing of it
			PidCodification plain;
			plain.fluids << PidCodification::Entry{QStringLiteral("W01"), QStringLiteral("Raw water"), QString()};
			QDomDocument other;
			QVERIFY(!plain.toXml(other).hasAttribute(QStringLiteral("spare_text")));
				// a datum cannot take the name of this text
			QVERIFY(!PidCodification::isDataName(QStringLiteral("standby_text")));
		}

			// The Informations tab shows no "pid_" row for a P&ID symbol, and
			// keeps what it does not show when it writes the others back
		void theInformationsTabNeitherShowsNorLosesThem()
		{
			m_project->setPidCodification(PidCodification::fromCsv(dataLines()));
			Element *pump = place(m_folio, m_pump);
			give(pump, QStringLiteral("pid_power"), QStringLiteral("7.5"));
			give(pump, QStringLiteral("pid_other"), QStringLiteral("x"));
			give(pump, PidTag::unitKey(), QStringLiteral("U01"));
			give(pump, QStringLiteral("supplier_ref"), QStringLiteral("AB-12"));
			QVERIFY(ElementDataWidget::hides(pump, QStringLiteral("pid_power")));
			QVERIFY(!ElementDataWidget::hides(pump, QStringLiteral("supplier_ref")));

			ElementInfoWidget tab(pump);
			QCOMPARE(customKeys(&tab), QStringList(QStringLiteral("supplier_ref")));
				// what the tab would write back still has them
			const DiagramContext written = tab.currentInfo();
			QCOMPARE(written.value(QStringLiteral("pid_power")).toString(), QStringLiteral("7.5"));
			QCOMPARE(written.value(QStringLiteral("pid_other")).toString(), QStringLiteral("x"));
			QCOMPARE(written.value(PidTag::unitKey()).toString(), QStringLiteral("U01"));

				// another field typed there: the hidden ones stay
			for (ElementInfoPartWidget *field : tab.findChildren<ElementInfoPartWidget *>()) {
				if (field->key() == QStringLiteral("comment")) field->setText(QStringLiteral("typed"));
			}
			tab.apply();
			QCOMPARE(held(pump, QStringLiteral("comment")), QStringLiteral("typed"));
			QCOMPARE(held(pump, QStringLiteral("pid_power")), QStringLiteral("7.5"));
			QCOMPARE(held(pump, QStringLiteral("pid_other")), QStringLiteral("x"));
			QCOMPARE(held(pump, PidTag::unitKey()), QStringLiteral("U01"));
			QCOMPARE(held(pump, QStringLiteral("supplier_ref")), QStringLiteral("AB-12"));
				// none is hidden everywhere: the section has the two
			QVERIFY(ElementDataWidget(pump).fieldOf(QStringLiteral("pid_power")));
			QVERIFY(ElementDataWidget(pump).fieldOf(QStringLiteral("pid_other")));
		}

			// An electrical element has no P&ID tab: its custom properties
			// are all shown in the Informations tab, as before
			// The list offers the values the options allow; a datum they
			// do not have has no line (step 9a-bis)
		void aListOffersWhatTheOptionsAllow()
		{
			m_project->setPidCodification(PidCodification::fromCsv(conditionLines()));
			Element *pump = place(m_folio, m_driven);
			QVERIFY(pump);
			ElementDataWidget section(pump);
			QCOMPARE(listed(starterList(section)),
					 QStringList({QString(), QStringLiteral("direct"), QStringLiteral("soft starter")}));
			QVERIFY(!section.fieldOf(QStringLiteral("pid_bypass")));

				// the section follows the options
			pump->setOptionChoices(speed(QStringLiteral("variable")));
			QCOMPARE(listed(starterList(section)), QStringList({QString(), QStringLiteral("drive")}));
			QVERIFY(qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_bypass"))));

				// a symbol without these options: every value
			Element *plain = place(m_folio, m_pump);
			ElementDataWidget other(plain);
			QCOMPARE(listed(starterList(other)).size(), 5);
			QVERIFY(other.fieldOf(QStringLiteral("pid_bypass")));
		}

			// An option changed changes the data with it, in one undo step
		void anOptionChangedChangesTheDataWithIt()
		{
			m_project->setPidCodification(PidCodification::fromCsv(conditionLines()));
			Element *pump = place(m_folio, m_driven);
			give(pump, QStringLiteral("pid_starter"), QStringLiteral("direct"));
			QUndoStack &stack = m_folio->undoStack();

				// variable speed: the one value left
			stack.push(PidDataOptions::optionsCommand(pump, speed(QStringLiteral("variable"))));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));
			stack.undo();
			QCOMPARE(pump->optionChoices(), ElementOptions::Choices());
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("direct"));
			stack.redo();
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));

				// back to fixed: two values left, it goes
			stack.push(PidDataOptions::optionsCommand(pump, ElementOptions::Choices()));
			QVERIFY(held(pump, QStringLiteral("pid_starter")).isEmpty());
				// a thermal engine at fixed speed: one value left, an empty
				// list takes it
			stack.push(PidDataOptions::optionsCommand(pump, {{QStringLiteral("motor"), QStringLiteral("thermal")}}));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("soft starter"));

				// several symbols at once, as the Type and options section
				// does them; a datum the options do not have keeps its value
			Element *second = place(m_folio, m_driven);
			give(second, QStringLiteral("pid_bypass"), QStringLiteral("true"));
			second->setOptionChoices(speed(QStringLiteral("variable")));
			stack.push(ElementOptionsWidget::choose({pump, second}, QStringLiteral("speed"),
													QStringLiteral("two_speeds")));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("two speeds"));
			QCOMPARE(held(second, QStringLiteral("pid_starter")), QStringLiteral("two speeds"));
			QCOMPARE(held(second, QStringLiteral("pid_bypass")), QStringLiteral("true"));
			stack.undo();
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("soft starter"));
			QVERIFY(held(second, QStringLiteral("pid_starter")).isEmpty());

				// the options and the data, two changes of one step
			pump->setOptionChoices(ElementOptions::Choices());
			give(pump, QStringLiteral("pid_starter"), QStringLiteral("direct"));
			QUndoCommand *undo = PidDataOptions::optionsCommand(pump, speed(QStringLiteral("variable")));
			QVERIFY(undo);
			QCOMPARE(undo->childCount(), 2);
			delete undo;
		}

			// A symbol placed takes the one value its options leave
		void aPlacedSymbolTakesTheOneValue()
		{
			const PidCodification codification = PidCodification::fromCsv(conditionLines());
			int state = 0;
			Element *pump = ElementFactory::Instance()->createElement(m_driven, nullptr, &state);
			QVERIFY(pump);
			PidDataOptions::takeData(pump, codification);
			QVERIFY(held(pump, QStringLiteral("pid_starter")).isEmpty());   // fixed: two values
			pump->setOptionChoices(speed(QStringLiteral("variable")));
			PidDataOptions::takeData(pump, codification);
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));
			delete pump;
		}

			// A value the options do not allow, or a datum they do not have
			// which is filled, come from elsewhere: reported, never changed
			// unasked; the "Correct" submenu proposes
		void aWrongDatumIsReported()
		{
			m_project->setPidCodification(PidCodification::fromCsv(conditionLines()));
			Element *pump = place(m_folio, m_driven);
			QVERIFY(PidDataOptions::faults(pump).isEmpty());
			QVERIFY(PidDataOptions::veilRect(pump).isEmpty());
			give(pump, QStringLiteral("pid_starter"), QStringLiteral("drive"));   // as a script would
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));

			const QList<PidDataOptions::Fault> faults = PidDataOptions::faults(pump);
			QCOMPARE(faults.size(), 1);
			QCOMPARE(faults.first().kind, PidDataOptions::Fault::Value);
			QCOMPARE(faults.first().options, QStringList({QStringLiteral("speed")}));
			QCOMPARE(PidDataOptions::warnings(pump),
					 QStringList({QStringLiteral("Starter \"drive\" does not go with the options of the symbol (Speed: Fixed).")}));
				// the veil: over the motor (the arrow is not drawn), not
				// over the whole drawing
			const QRectF veil = PidDataOptions::veilRect(pump);
			QVERIFY(!veil.isEmpty());
			QVERIFY(veil.top() < -25 && veil.bottom() < 0);
			QVERIFY(veil.width() < 30);

				// the list keeps it, and shows it, its name in orange
			ElementDataWidget section(pump);
			QCOMPARE(listed(starterList(section)),
					 QStringList({QString(), QStringLiteral("direct"), QStringLiteral("soft starter"),
								  QStringLiteral("drive")}));
			QCOMPARE(starterList(section)->currentData().toString(), QStringLiteral("drive"));

				// a value the options allow, or the option which allows it
			QList<PidDataOptions::Proposal> proposals = PidDataOptions::proposals(pump);
			QStringList texts;
			for (const PidDataOptions::Proposal &proposal : proposals) texts << proposal.text;
			QCOMPARE(texts, QStringList({QStringLiteral("Set Starter to direct"),
										 QStringLiteral("Set Starter to soft starter"),
										 QStringLiteral("Set Speed to Variable")}));
			m_folio->undoStack().push(PidDataOptions::apply(proposals.last()));
			QCOMPARE(pump->optionChoices(), speed(QStringLiteral("variable")));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));
			QVERIFY(PidDataOptions::faults(pump).isEmpty());
			m_folio->undoStack().undo();
			m_folio->undoStack().push(PidDataOptions::apply(proposals.first()));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("direct"));
			QVERIFY(PidDataOptions::faults(pump).isEmpty());

				// a datum the options do not have, filled: shown, reported
			give(pump, QStringLiteral("pid_bypass"), QStringLiteral("true"));
			QCOMPARE(PidDataOptions::faults(pump).size(), 1);
			QCOMPARE(PidDataOptions::faults(pump).first().kind, PidDataOptions::Fault::Datum);
			ElementDataWidget again(pump);
			QVERIFY(again.fieldOf(QStringLiteral("pid_bypass")));
			proposals = PidDataOptions::proposals(pump);
			texts.clear();
			for (const PidDataOptions::Proposal &proposal : proposals) texts << proposal.text;
			QCOMPARE(texts, QStringList({QStringLiteral("Set Speed to Variable"), QStringLiteral("Empty Bypass")}));
			m_folio->undoStack().push(PidDataOptions::apply(proposals.last()));
			QVERIFY(held(pump, QStringLiteral("pid_bypass")).isEmpty());
			QVERIFY(PidDataOptions::faults(pump).isEmpty());

				// nothing for an electrical symbol
			Element *coil = place(m_folio, m_electrical);
			QVERIFY(PidDataOptions::faults(coil).isEmpty());
			QVERIFY(PidDataOptions::proposals(coil).isEmpty());
		}

			// A value of a list has a label and a description (step
			// 9a-quinquies): a line of its own, which may come before its
			// datum; the value stays the code, kept by the project and by
			// its file of codes
		void aValueHasALabelAndADescription()
		{
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(labelLines() + conditionLines() + QStringLiteral(
				"data_value;starter;direct;Direct on line\n"
				"valeur_donnée;starter;soft starter;;\"Electronic; no jolt.\";;;\n"  // French word, a description alone, quoted, padded
				"data_value;starter;drive;Again\n"                 // said twice
				"data_value;starter;star;Star\n"                   // no such value
				"data_value;power;x;X\n"                           // no such datum
				"data_value;bypass;true;Yes\n"                     // not a list
				"data_value;starter;two speeds\n"),                // neither label nor description
				&skipped);
			QCOMPARE(skipped, 5);
			QCOMPARE(read.data_fields.size(), 2);
			const PidCodification::DataField starter = read.data_fields.at(0);
			QCOMPARE(starter.values, QStringList({QStringLiteral("direct"), QStringLiteral("soft starter"),
												 QStringLiteral("two speeds"), QStringLiteral("drive")}));
			QCOMPARE(PidCodification::dataValueName(starter, QStringLiteral("drive")),
					 QStringLiteral("Variable frequency drive"));
			QCOMPARE(PidCodification::dataValueDescription(starter, QStringLiteral("drive")),
					 QStringLiteral("Soft start; speed set while running."));
			QCOMPARE(PidCodification::dataValueName(starter, QStringLiteral("direct")),
					 QStringLiteral("Direct on line"));
			QVERIFY(PidCodification::dataValueDescription(starter, QStringLiteral("direct")).isEmpty());
			QCOMPARE(PidCodification::dataValueName(starter, QStringLiteral("soft starter")),
					 QStringLiteral("soft starter"));
			QCOMPARE(PidCodification::dataValueDescription(starter, QStringLiteral("soft starter")),
					 QStringLiteral("Electronic; no jolt."));
			QCOMPARE(PidCodification::dataValueName(starter, QStringLiteral("two speeds")),
					 QStringLiteral("two speeds"));

				// kept by the project, and by its file of codes, after the data
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			const QDomElement written = holder.firstChildElement().firstChildElement(QStringLiteral("data_field"));
			QCOMPARE(written.attribute(QStringLiteral("name")), QStringLiteral("starter"));
			QCOMPARE(written.elementsByTagName(QStringLiteral("value")).size(), 3);
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);
			const QString codes = read.codesToCsv();
			QCOMPARE(PidCodification::fromCsv(codes), read);
			QVERIFY(codes.contains(QStringLiteral(
				"data_value;starter;drive;Variable frequency drive;\"Soft start; speed set while running.\"\n")));
			QVERIFY(codes.contains(QStringLiteral("data_value;starter;soft starter;;\"Electronic; no jolt.\"\n")));
			QVERIFY(codes.indexOf(QStringLiteral("data_value")) > codes.indexOf(QStringLiteral("data;pump;bypass")));
			QVERIFY(!read.presentationToCsv().contains(QStringLiteral("data_value")));
				// a project without any writes none
			QVERIFY(!PidCodification::fromCsv(conditionLines()).codesToCsv().contains(QStringLiteral("data_value")));

				// the standby: the label of the project before the name of
				// QElectroTech
			const PidCodification standby = PidCodification::fromCsv(QStringLiteral(
				"data;pump;standby;Standby\n"
				"data_value;standby;spare;In the store\n"));
			const PidCodification::DataField field = standby.data_fields.first();
			QCOMPARE(PidCodification::dataValueName(field, PidCodification::standbySpare()),
					 QStringLiteral("In the store"));
			QCOMPARE(PidCodification::dataValueName(field, PidCodification::standbyInstalled()),
					 QStringLiteral("Installed standby"));
		}

			// The list of the section shows the labels, each value with its
			// description; the element keeps the code; the warnings and
			// "Correct" name a value by its label
		void theListShowsTheLabels()
		{
			m_project->setPidCodification(PidCodification::fromCsv(
				conditionLines() + labelLines() + QStringLiteral(
					"data_value;starter;direct;Direct on line;"
					"The motor takes the whole voltage at once; simple, but a strong starting current.\n")));
			Element *pump = place(m_folio, m_driven);
			QVERIFY(pump);
			pump->setOptionChoices(speed(QStringLiteral("variable")));
			ElementDataWidget section(pump);
			QComboBox *list = starterList(section);
			QVERIFY(list);
			QCOMPARE(listed(list), QStringList({QString(), QStringLiteral("drive")}));
			QCOMPARE(list->itemText(1), QStringLiteral("Variable frequency drive"));
			QCOMPARE(list->itemData(1, Qt::ToolTipRole).toString(),
					 QStringLiteral("Soft start; speed set while running."));
			const QString key = QStringLiteral(
				"The information pid_starter of the element, which a text of its symbol may show");
			QCOMPARE(list->toolTip(), PidToolTip::wrapped(key));

				// the list closed: what the value chosen means, then the key
			give(pump, QStringLiteral("pid_starter"), QStringLiteral("drive"));
			QCOMPARE(list->currentText(), QStringLiteral("Variable frequency drive"));
			QCOMPARE(list->toolTip(), PidToolTip::wrapped(
				QStringLiteral("\"Variable frequency drive\": Soft start; speed set while running.\n") + key));
			QCOMPARE(held(pump, QStringLiteral("pid_starter")), QStringLiteral("drive"));

				// a value the options do not allow: kept, by its label
			pump->setOptionChoices(ElementOptions::Choices());
				// the lines are made again: Bypass goes
			list = starterList(section);
			QVERIFY(list);
			QCOMPARE(listed(list), QStringList({QString(), QStringLiteral("direct"), QStringLiteral("soft starter"),
												QStringLiteral("drive")}));
			QCOMPARE(list->currentText(), QStringLiteral("Variable frequency drive"));
				// a long description is cut on several lines (rich text)
			QCOMPARE(list->itemData(list->findData(QStringLiteral("direct")), Qt::ToolTipRole).toString(),
					 PidToolTip::wrapped(QStringLiteral("The motor takes the whole voltage at once; simple, "
														"but a strong starting current.")));
			QVERIFY(list->itemData(list->findData(QStringLiteral("direct")), Qt::ToolTipRole).toString()
					.contains(QStringLiteral("<br>")));
			QCOMPARE(PidDataOptions::warnings(pump), QStringList({QStringLiteral(
				"Starter \"Variable frequency drive\" does not go with the options of the symbol (Speed: Fixed).")}));
			QStringList texts;
			for (const PidDataOptions::Proposal &proposal : PidDataOptions::proposals(pump)) texts << proposal.text;
			QCOMPARE(texts, QStringList({QStringLiteral("Set Starter to Direct on line"),
										 QStringLiteral("Set Starter to soft starter"),
										 QStringLiteral("Set Speed to Variable")}));
		}

			// A datum may say what it is (step 9a-quinquies): the last field of
			// its line, a ";" in it without quotes; the tool tip of its line
			// says it, then its key
		void aDatumSaysWhatItIs()
		{
			const QString bypass_text = QStringLiteral("Contactor feeding the motor without the drive; a standby.");
			const PidCodification read = PidCodification::fromCsv(QStringLiteral(
				"data;pump;bypass[speed=variable];Bypass;;yes_no;;;") + bypass_text + QStringLiteral("\n"
				"data;pump;note;Note;;text;;NoteDexpi;\"Free; quoted\";;\n"
				"data;pump;power;Power;kW;number\n"));
			QCOMPARE(read.data_fields.size(), 3);
			QCOMPARE(read.data_fields.at(0).description, bypass_text);
			QCOMPARE(read.data_fields.at(1).description, QStringLiteral("Free; quoted"));
			QCOMPARE(read.data_fields.at(1).dexpi, QStringLiteral("NoteDexpi"));
			QVERIFY(read.data_fields.at(2).description.isEmpty());

				// kept by the project, and by its file of codes
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			QCOMPARE(holder.firstChildElement().firstChildElement(QStringLiteral("data_field"))
					 .attribute(QStringLiteral("description")), bypass_text);
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);
			QCOMPARE(PidCodification::fromCsv(read.codesToCsv()), read);
			QVERIFY(read.codesToCsv().contains(QStringLiteral("data;pump;bypass[speed=variable];Bypass;;yes_no;;;\"")
											   + bypass_text + QStringLiteral("\"\n")));
			QVERIFY(read.codesToCsv().contains(QStringLiteral("data;pump;power;Power;kW;number\n")));

				// the tool tip of its line
			m_project->setPidCodification(read);
			Element *pump = place(m_folio, m_driven);
			QVERIFY(pump);
			pump->setOptionChoices(speed(QStringLiteral("variable")));
			ElementDataWidget section(pump);
			QWidget *box = section.fieldOf(QStringLiteral("pid_bypass"));
			QVERIFY(box);
			QCOMPARE(box->toolTip(), PidToolTip::wrapped(bypass_text + QStringLiteral(
				"\nThe information pid_bypass of the element, which a text of its symbol may show")));
			QCOMPARE(ElementDataWidget::toolTipOf(read.data_fields.at(2)), QStringLiteral(
				"The information pid_power of the element, which a text of its symbol may show"));
		}

			// A value of an option says what choosing it does to the data
			// (step 9a-quinquies), in its tool tip, after what it means
		void aChoiceSaysWhatItDoes()
		{
			m_project->setPidCodification(PidCodification::fromCsv(conditionLines() + labelLines()));
			Element *pump = place(m_folio, m_driven);
			QVERIFY(pump);
			QCOMPARE(PidDataOptions::choiceEffect(pump, QStringLiteral("speed"), QStringLiteral("variable")),
					 QStringLiteral("This choice: sets Starter to \"Variable frequency drive\"; adds Bypass."));
				// the value it has, one it does not offer, an option it has not
			QVERIFY(PidDataOptions::choiceEffect(pump, QStringLiteral("speed"), QStringLiteral("fixed")).isEmpty());
			QVERIFY(PidDataOptions::choiceEffect(pump, QStringLiteral("speed"), QStringLiteral("fast")).isEmpty());
			QVERIFY(PidDataOptions::choiceEffect(pump, QStringLiteral("gear"), QStringLiteral("fixed")).isEmpty());

			pump->setOptionChoices(speed(QStringLiteral("variable")));
			give(pump, QStringLiteral("pid_starter"), QStringLiteral("drive"));
			const QString back_to_fixed = QStringLiteral("This choice: empties Starter; hides Bypass.");
			QCOMPARE(PidDataOptions::choiceEffect(pump, QStringLiteral("speed"), QStringLiteral("fixed")),
					 back_to_fixed);
				// a choice which changes none of the data: nothing
			QVERIFY(PidDataOptions::choiceEffect(pump, QStringLiteral("motor"), QStringLiteral("thermal")).isEmpty());

				// the tool tip: what the value means, then what it does; for
				// several symbols, what it means only
			ElementOptions::Value fixed;
			fixed.name = QStringLiteral("fixed");
			fixed.descriptions.addName(QStringLiteral("en"), QStringLiteral("Always the same speed."));
			QCOMPARE(ElementOptionsWidget::valueToolTip(fixed, QStringLiteral("speed"), pump),
					 QStringLiteral("Always the same speed.\n") + back_to_fixed);
			QCOMPARE(ElementOptionsWidget::valueToolTip(fixed, QStringLiteral("speed")),
					 QStringLiteral("Always the same speed."));

				// the list of the option in the Type and options section
			ElementOptionsWidget tab(pump);
			QComboBox *speeds = tab.comboFor(QStringLiteral("speed"));
			QVERIFY(speeds);
			QCOMPARE(speeds->itemData(speeds->findData(QStringLiteral("fixed")), Qt::ToolTipRole).toString(),
					 back_to_fixed);
			QVERIFY(speeds->toolTip().isEmpty());   // the value it has: nothing to say

				// nothing for a symbol of a project without data, nor for an
				// electrical one
			Element *coil = place(m_folio, m_electrical);
			QVERIFY(PidDataOptions::choiceEffect(coil, QStringLiteral("speed"), QStringLiteral("fixed")).isEmpty());
			QVERIFY(PidDataOptions::choiceEffect(nullptr, QStringLiteral("speed"), QStringLiteral("fixed")).isEmpty());
		}

			// A motor which comes to have two speeds says so on the folio
			// (step 9a-quater): a text right of its drive, level with the
			// middle of its motor, in the same undo step as the option;
			// empty when it has one speed again, and there again, where it
			// was put, with two
		void aMotorWithTwoSpeedsWritesItAboveIt()
		{
			Element *pump = place(m_folio, m_geared);
			QVERIFY(pump);
			QVERIFY(!pump->showsInformationText(QETInformation::PID_SPEED_TEXT));
			QCOMPARE(pump->pidSpeedText(), QString());
			const int before = pump->dynamicTextItems().size();
			QUndoStack &stack = m_folio->undoStack();

			stack.push(PidDataOptions::optionsCommand(pump, speed(PidCodification::twoSpeeds())));
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			DynamicElementTextItem *text = textOf(pump, QETInformation::PID_SPEED_TEXT);
			QVERIFY(text);
			QCOMPARE(text->toPlainText(), QStringLiteral("2S"));
			QCOMPARE(pump->pidSpeedText(), QStringLiteral("2S"));
				// right of the motor (x = 10), level with its middle (y = -20)
			QRectF placed = text->mapRectToItem(pump, text->boundingRect());
			QVERIFY2(qAbs(placed.center().y() + 20.0) < 1.0 && placed.left() > 5.0 && placed.left() < 12.0,
					 qPrintable(QStringLiteral("%1 %2").arg(placed.left()).arg(placed.center().y())));

				// one step with the option
			stack.undo();
			QCOMPARE(pump->dynamicTextItems().size(), before);
			QVERIFY(!pump->showsInformationText(QETInformation::PID_SPEED_TEXT));
			stack.redo();
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			text = textOf(pump, QETInformation::PID_SPEED_TEXT);
			QVERIFY(text);
			QCOMPARE(text->toPlainText(), QStringLiteral("2S"));

				// moved, then one speed: it shows nothing, and stays
			text->setPos(text->pos().x(), -60);
			stack.push(PidDataOptions::optionsCommand(pump, ElementOptions::Choices()));
			QCOMPARE(text->toPlainText(), QString());
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
				// two speeds again: the same text, where it was put
			stack.push(PidDataOptions::optionsCommand(pump, speed(PidCodification::twoSpeeds())));
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			QCOMPARE(text->toPlainText(), QStringLiteral("2S"));
			QCOMPARE(text->pos().y(), -60.0);

				// with a gearbox, the motor left of it: right of the gearbox
				// (x = 10), level with its middle
			Element *geared = place(m_folio, m_geared);
			stack.push(PidDataOptions::optionsCommand(geared, {{QStringLiteral("gear"), QStringLiteral("fixed")},
															   {QStringLiteral("speed"), PidCodification::twoSpeeds()}}));
			DynamicElementTextItem *other = textOf(geared, QETInformation::PID_SPEED_TEXT);
			QVERIFY(other);
			placed = other->mapRectToItem(geared, other->boundingRect());
			QVERIFY2(qAbs(placed.center().y() + 20.0) < 1.0 && placed.left() > 5.0 && placed.left() < 12.0,
					 qPrintable(QStringLiteral("%1 %2").arg(placed.left()).arg(placed.center().y())));

				// the text is a setting of the presentation of the project
			PidCodification codification;
			codification.two_speeds_text = QStringLiteral("2V");
			m_project->setPidCodification(codification);
			QCOMPARE(text->toPlainText(), QStringLiteral("2V"));
			QCOMPARE(other->toPlainText(), QStringLiteral("2V"));

				// saved as any text of the element: the name of what it shows
			QDomDocument doc;
			QCOMPARE(text->toXml(doc).firstChildElement(QStringLiteral("info_name")).text(),
					 QETInformation::PID_SPEED_TEXT);
		}

			// A symbol placed with two speeds (options of the project, a copy
			// like another) shows them at once, once; nothing for the others
		void aPlacedMotorWithTwoSpeedsShowsThem()
		{
			Element *pump = place(m_folio, m_geared);
			PidDataOptions::takeSpeedText(pump);
			QVERIFY(!pump->showsInformationText(QETInformation::PID_SPEED_TEXT));
			const int before = pump->dynamicTextItems().size();
			pump->setOptionChoices(speed(PidCodification::twoSpeeds()));
			PidDataOptions::takeSpeedText(pump);
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);
			QVERIFY(pump->showsInformationText(QETInformation::PID_SPEED_TEXT));
			PidDataOptions::takeSpeedText(pump);
			QCOMPARE(pump->dynamicTextItems().size(), before + 1);

				// an electrical symbol, a P&ID one without the option
			Element *coil = place(m_folio, m_electrical);
			coil->setOptionChoices(speed(PidCodification::twoSpeeds()));
			QCOMPARE(coil->pidSpeedText(), QString());
			const int coil_texts = coil->dynamicTextItems().size();
			PidDataOptions::takeSpeedText(coil);
			QCOMPARE(coil->dynamicTextItems().size(), coil_texts);
			Element *plain = place(m_folio, m_pump);
			QCOMPARE(plain->pidSpeedText(), QString());
		}

			// The text of two speeds is a setting of the presentation, kept by
			// the project and by a file; none: a short default
		void theTextOfTwoSpeedsIsASetting()
		{
			QCOMPARE(PidCodification().twoSpeedsText(), QStringLiteral("2S"));
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(QStringLiteral(
				"text_option;two_speeds_text;2V\n"
				"text_option;two_speeds_text;\n"), &skipped);
			QCOMPARE(skipped, 1);
			QCOMPARE(read.twoSpeedsText(), QStringLiteral("2V"));
			QVERIFY(read.hasTextSettings());
			QVERIFY(read.presentationToCsv().contains(QStringLiteral("text_option;two_speeds_text;2V\n")));
			QVERIFY(!read.codesToCsv().contains(QStringLiteral("two_speeds_text")));
			QCOMPARE(PidCodification::fromCsv(read.presentationToCsv()).two_speeds_text, QStringLiteral("2V"));
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(read.toXml(doc));
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, read);
			QDomDocument other;
			PidCodification plain;
			plain.fluids << PidCodification::Entry{QStringLiteral("W01"), QStringLiteral("Raw water"), QString()};
			QVERIFY(!plain.toXml(other).hasAttribute(QStringLiteral("two_speeds_text")));
				// a datum cannot take the name of this text
			QVERIFY(!PidCodification::isDataName(QStringLiteral("speed_text")));
		}

		void anElectricalElementIsAsBefore()
		{
			m_project->setPidCodification(PidCodification::fromCsv(dataLines()));
			Element *coil = place(m_folio, m_electrical);
			give(coil, QStringLiteral("pid_power"), QStringLiteral("7.5"));
			give(coil, QStringLiteral("supplier_ref"), QStringLiteral("AB-12"));
			QVERIFY(!ElementDataWidget::hides(coil, QStringLiteral("pid_power")));
			QVERIFY(ElementDataWidget::fieldsOf(coil).isEmpty());

			ElementInfoWidget tab(coil);
			QCOMPARE(customKeys(&tab), QStringList({QStringLiteral("pid_power"), QStringLiteral("supplier_ref")}));
			QCOMPARE(tab.currentInfo().value(QStringLiteral("pid_power")).toString(), QStringLiteral("7.5"));
		}
};

QET_APP_TEST_MAIN(tst_elementdata)
#include "tst_elementdata.moc"

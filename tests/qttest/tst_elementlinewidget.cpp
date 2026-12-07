// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "ui/elementlinewidget.h"
#include "ui/elementnozzleswidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/pipepropertieswidget.h"

#include <QComboBox>
#include <QDomDocument>
#include <QLabel>
#include <QLineEdit>
#include <QTabWidget>
#include <QUndoStack>

// Step 10-h, E2: the section Line of the P&ID tab of an inline symbol. Its
// six fields show the line the symbol stands on; whatever is typed goes on
// the pipes either side of it, and on along their line as from the page of
// a pipe, in one undo step; the symbol keeps nothing. Read only, what the
// symbol breaks: the two DN of a reducer, the spec either side of a spec
// break. No section for a symbol without pipe, a tee, equipment, a wire.
class tst_elementlinewidget : public QObject
{
	Q_OBJECT

		// N1 (west) and N2 (east), 10 from the point of insertion, of the
		// medium @p medium ("" for an electrical symbol); a third nozzle N3
		// (south) with @p three; @p extra, attributes of the definition
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &medium,
								  const QString &extra = QString(), bool three = false)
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
			"%4</description></definition>")
			.arg(uuid, attr, extra,
				 three ? QStringLiteral("<terminal name=\"N3\" x=\"0\" y=\"10\" orientation=\"s\" "
										"type=\"Generic\"%1/>").arg(attr)
					   : QString()));
		return doc.documentElement();
	}

	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_tank, m_valve, m_reducer, m_spec_break, m_tee, m_electrical;
	qreal m_next_y = 0;

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/line"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/line/") + file, &m_project);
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

	static Terminal *nozzle(const Element *element, const QString &name)
	{
		for (Terminal *t : element->terminals()) {
			if (t->baseName() == name) return t;
		}
		return nullptr;
	}

		// A pipe from N2 of @p a to N1 of @p b, with the line number @p line
		// and the DN @p dn
	Conductor *pipe(const Element *a, const Element *b, const QString &line = QStringLiteral("L1"),
					int dn = 80)
	{
		auto *conductor = new Conductor(nozzle(a, QStringLiteral("N2")), nozzle(b, QStringLiteral("N1")));
		m_folio->addItem(conductor);
		ConductorProperties p = conductor->properties();
		p.m_pipe.line_number = line;
		p.m_pipe.nominal = PipeDiameter::nominal(dn);
		conductor->setProperties(p);
		return conductor;
	}

		// A row of its own: the symbols @p locations from left to right,
		// 200 apart
	QList<Element *> row(const QList<ElementsLocation> &locations)
	{
		m_next_y += 200;
		QList<Element *> elements;
		qreal x = 0;
		for (const ElementsLocation &location : locations) {
			elements << place(location, QPointF(x, m_next_y));
			x += 200;
		}
		return elements;
	}

	static QLineEdit *field(const ElementLineWidget *section, const QString &name)
	{
		return section->findChild<QLineEdit *>(name);
	}

	static QComboBox *list(const ElementLineWidget *section, const QString &name)
	{
		return section->findChild<QComboBox *>(name);
	}

		// What the file says of @p element
	static QString xmlOf(const Element *element)
	{
		QDomDocument doc;
		QHash<Terminal *, int> ids;
		doc.appendChild(element->toXml(doc, ids));
		return doc.toString();
	}

		// @p text typed in @p edit, then the field left
	static void type(QLineEdit *edit, const QString &text)
	{
		edit->setText(text);
		edit->setModified(true);
		emit edit->editingFinished();
	}

	private slots:
		void initTestCase()
		{
			m_folio = m_project.addNewDiagram();
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("line"), NamesList());
			QDomDocument a, b, c, d, e, f;
			m_tank = add(QStringLiteral("tank.elmt"),
						 definition(a, "e2111111-1111-1111-1111-111111111111", "pipe",
									"pid_family=\"equipment\" "));
			m_valve = add(QStringLiteral("valve.elmt"),
						  definition(b, "e2222222-2222-2222-2222-222222222222", "pipe",
									 "pid_inline=\"true\" "));
				// its large side is N2: shown first
			m_reducer = add(QStringLiteral("reducer.elmt"),
							definition(c, "e2333333-3333-3333-3333-333333333333", "pipe",
									   "pid_family=\"pipe\" pid_role=\"reducer\" pid_large=\"N2\" "));
			m_spec_break = add(QStringLiteral("specbreak.elmt"),
							   definition(d, "e2444444-4444-4444-4444-444444444444", "pipe",
										  "pid_inline=\"true\" pid_family=\"pipe\" "
										  "pid_role=\"spec_break\" "));
			m_tee = add(QStringLiteral("tee.elmt"),
						definition(e, "e2555555-5555-5555-5555-555555555555", "pipe",
								   "pid_family=\"pipe\" pid_run=\"N1 N2 N3\" ", true));
			m_electrical = add(QStringLiteral("electrical.elmt"),
							   definition(f, "e2666666-6666-6666-6666-666666666666", ""));
		}

			// The section, after the tag, in the P&ID tab: the values of the
			// line, the same either side
		void aValveShowsTheLineItStandsOn()
		{
			const QList<Element *> e = row({m_tank, m_valve, m_tank});
			Conductor *a = pipe(e[0], e[1]);
			Conductor *b = pipe(e[1], e[2]);
			QVERIFY(a && b);
			QCOMPARE(ElementLineWidget::linePipes(e[1]), (QList<Conductor *>{a, b}));
			QVERIFY(ElementLineWidget::isWanted(e[1]));

			ElementPropertiesWidget properties(e[1]);
			auto *tabs = properties.findChild<QTabWidget *>();
			auto *section = properties.findChild<ElementLineWidget *>();
			QVERIFY(tabs && section);
			QCOMPARE(tabs->tabText(0), ElementPropertiesWidget::pidTabTitle());
			QVERIFY(tabs->widget(0)->isAncestorOf(section));
			QStringList titles;
			for (const QLabel *title : tabs->widget(0)->findChildren<QLabel *>(
					 QStringLiteral("pid_section_title"))) {
				titles << title->text();
			}
			QVERIFY2(titles.contains(section->title()), qPrintable(titles.join(QStringLiteral(", "))));

				// the six fields of the line, nothing else of a pipe
			QCOMPARE(field(section, QStringLiteral("line_number"))->text(), QStringLiteral("L1"));
			QCOMPARE(field(section, QStringLiteral("diameter"))->text(), QStringLiteral("DN 80"));
			QVERIFY(list(section, QStringLiteral("fluid")) && list(section, QStringLiteral("piping_class"))
					&& list(section, QStringLiteral("material"))
					&& field(section, QStringLiteral("nominal_pressure")));
			QVERIFY(!section->findChild<QComboBox *>(QStringLiteral("line_kind")));
			QVERIFY(!section->findChild<QComboBox *>(QStringLiteral("status")));
			QVERIFY(!section->findChild<QWidget *>(QStringLiteral("show_designation")));
			QVERIFY(!section->findChild<QWidget *>(QStringLiteral("color")));
			for (const char *name : {"line_number", "nominal_pressure", "diameter"}) {
				QVERIFY2(field(section, QLatin1String(name))->isEnabled(), name);
			}
			QVERIFY(list(section, QStringLiteral("material"))->isEnabled());
		}

			// A fluid typed goes on the whole line, through the valves, in one
			// step; undone, the line has none again. The symbol keeps nothing.
		void aFluidTypedGoesOnTheWholeLine()
		{
			const QList<Element *> e = row({m_tank, m_valve, m_valve, m_tank});
			Conductor *a = pipe(e[0], e[1]);
			Conductor *b = pipe(e[1], e[2]);
			Conductor *c = pipe(e[2], e[3]);
			const QString before = xmlOf(e[1]);

			ElementLineWidget section(e[1]);
			QUndoStack &stack = m_folio->undoStack();
			const int steps = stack.count();
			type(list(&section, QStringLiteral("fluid"))->lineEdit(), QStringLiteral("W02"));
			QCOMPARE(stack.count(), steps + 1);
			for (const Conductor *p : {a, b, c}) {
				QCOMPARE(p->properties().m_pipe.fluid, QStringLiteral("W02"));
			}
			QCOMPARE(xmlOf(e[1]), before);

			stack.undo();
			for (const Conductor *p : {a, b, c}) {
				QVERIFY(p->properties().m_pipe.fluid.isEmpty());
			}
			stack.redo();
			QCOMPARE(c->properties().m_pipe.fluid, QStringLiteral("W02"));
		}

			// A DN typed goes on through the valves (resizeLine()), in one
			// step, and the field shows it
		void aSizeTypedGoesThroughTheValve()
		{
			const QList<Element *> e = row({m_tank, m_valve, m_valve, m_tank});
			Conductor *a = pipe(e[0], e[1]);
			Conductor *b = pipe(e[1], e[2]);
			Conductor *c = pipe(e[2], e[3]);
			ElementLineWidget section(e[1]);
			QUndoStack &stack = m_folio->undoStack();
			const int steps = stack.count();
			type(field(&section, QStringLiteral("diameter")), QStringLiteral("DN 100"));
			QCOMPARE(stack.count(), steps + 1);
			for (const Conductor *p : {a, b, c}) {
				QCOMPARE(p->properties().m_pipe.nominal, PipeDiameter::nominal(100));
			}
			QCOMPARE(field(&section, QStringLiteral("diameter"))->text(), QStringLiteral("DN 100"));
			stack.undo();
			QCOMPARE(c->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(field(&section, QStringLiteral("diameter"))->text(), QStringLiteral("DN 80"));
		}

			// Two values either side: the field shows none, and leaving it
			// untouched changes nothing
		void twoValuesShowNone()
		{
			const QList<Element *> e = row({m_tank, m_valve, m_tank});
			Conductor *a = pipe(e[0], e[1], QStringLiteral("L1"));
			Conductor *b = pipe(e[1], e[2], QStringLiteral("L2"));
			ElementLineWidget section(e[1]);
			QLineEdit *line = field(&section, QStringLiteral("line_number"));
			QVERIFY(line->text().isEmpty());
			QVERIFY(!line->placeholderText().isEmpty());
			QUndoStack &stack = m_folio->undoStack();
			const int steps = stack.count();
			emit line->editingFinished();
			QCOMPARE(stack.count(), steps);
			QCOMPARE(a->properties().m_pipe.line_number, QStringLiteral("L1"));
			QCOMPARE(b->properties().m_pipe.line_number, QStringLiteral("L2"));
				// typed: both sides
			type(line, QStringLiteral("L3"));
			QCOMPARE(a->properties().m_pipe.line_number, QStringLiteral("L3"));
			QCOMPARE(b->properties().m_pipe.line_number, QStringLiteral("L3"));
		}

			// Two valves placed against each other, without pipe: the
			// section of one reaches the pipe beyond the other
		void aValveAgainstAnotherReachesThePipeBeyond()
		{
			m_next_y += 200;
			Element *tank = place(m_tank, QPointF(0, m_next_y));
			Element *v1 = place(m_valve, QPointF(200, m_next_y));
			Element *v2 = place(m_valve, QPointF(220, m_next_y));
			Element *tank2 = place(m_tank, QPointF(400, m_next_y));
			QVERIFY(nozzle(v1, QStringLiteral("N2"))->contactNozzle() == nozzle(v2, QStringLiteral("N1")));
			Conductor *a = pipe(tank, v1);
			Conductor *c = pipe(v2, tank2);
			QCOMPARE(ElementLineWidget::linePipes(v1), (QList<Conductor *>{a, c}));
			ElementLineWidget section(v1);
			type(list(&section, QStringLiteral("fluid"))->lineEdit(), QStringLiteral("W03"));
			QCOMPARE(a->properties().m_pipe.fluid, QStringLiteral("W03"));
			QCOMPARE(c->properties().m_pipe.fluid, QStringLiteral("W03"));
		}

			// A reducer: its two DN, large side first, read only; the rest of
			// the line may be typed
		void theSizesOfAReducerAreReadOnly()
		{
			const QList<Element *> e = row({m_tank, m_reducer, m_tank});
			NozzleDiameters sizes;
			sizes.insert(QStringLiteral("N1"), PipeDiameter::nominal(80));
			sizes.insert(QStringLiteral("N2"), PipeDiameter::nominal(100));
			e[1]->setNozzleDiameters(sizes);
			Conductor *a = pipe(e[0], e[1], QStringLiteral("L1"), 80);
			Conductor *b = pipe(e[1], e[2], QStringLiteral("L1"), 100);
			QCOMPARE(ElementLineWidget::sides(e[1]).first()->baseName(), QStringLiteral("N2"));
			ElementLineWidget section(e[1]);
			QComboBox *diameter = list(&section, QStringLiteral("diameter_list"));
			QVERIFY(diameter);
			QVERIFY(!diameter->isEnabled());
			QCOMPARE(diameter->lineEdit()->text(), QStringLiteral("DN 100 / DN 80"));
			QVERIFY(field(&section, QStringLiteral("line_number"))->isEnabled());
			QVERIFY(list(&section, QStringLiteral("material"))->isEnabled());
				// the material goes on through the reducer, the sizes stay
			type(list(&section, QStringLiteral("material"))->lineEdit(), QStringLiteral("PE"));
			QCOMPARE(a->properties().m_pipe.material, QStringLiteral("PE"));
			QCOMPARE(b->properties().m_pipe.material, QStringLiteral("PE"));
			QCOMPARE(a->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(b->properties().m_pipe.nominal, PipeDiameter::nominal(100));
			QCOMPARE(diameter->lineEdit()->text(), QStringLiteral("DN 100 / DN 80"));
			QVERIFY(!diameter->isEnabled());

				// written as its section Nozzles writes them: DN 65, not the
				// "DN 60/65" of a pipe without material of a project which
				// says them equal
			const PidCodification before = m_project.pidCodification();
			PidCodification codes = before;
			QVERIFY(codes.addEqualNominals(60, 65));
			m_project.setPidCodification(codes);
			sizes.insert(QStringLiteral("N2"), PipeDiameter::nominal(65));
			e[1]->setNozzleDiameters(sizes);
			section.updateUi();
			QCOMPARE(diameter->lineEdit()->text(), QStringLiteral("DN 65 / DN 80"));
			m_project.setPidCodification(before);

				// its section Nozzles names its sides, not N1 and N2, which
				// are in the tool tip
			ElementNozzlesWidget nozzles(e[1]);
			QStringList names, tips;
			for (const QLabel *label : nozzles.findChildren<QLabel *>(QStringLiteral("nozzle_name"))) {
				names << label->text();
				tips << label->toolTip();
			}
			QCOMPARE(names, (QStringList{QStringLiteral("Small side:"), QStringLiteral("Large side:")}));
			QVERIFY2(tips.first().contains(QLatin1String("N1")) && tips.last().contains(QLatin1String("N2")),
					 qPrintable(tips.join(QStringLiteral(" | "))));
				// a valve keeps the names of its nozzles
			const QList<Element *> v = row({m_tank, m_valve, m_tank});
			ElementNozzlesWidget valve_nozzles(v[1]);
			names.clear();
			for (const QLabel *label : valve_nozzles.findChildren<QLabel *>(QStringLiteral("nozzle_name"))) {
				names << label->text();
			}
			QCOMPARE(names, (QStringList{QStringLiteral("N1:"), QStringLiteral("N2:")}));
		}

			// A spec break: the piping class, material and nominal pressure of
			// either side, read only; its size goes on through it
		void theSpecOfASpecBreakIsReadOnly()
		{
			const QList<Element *> e = row({m_tank, m_spec_break, m_tank});
			Conductor *a = pipe(e[0], e[1]);
			Conductor *b = pipe(e[1], e[2]);
			ConductorProperties p = a->properties();
			p.m_pipe.material = QStringLiteral("CS");
			p.m_pipe.piping_class = QStringLiteral("C1");
			p.m_pipe.nominal_pressure = QStringLiteral("PN 10");
			a->setProperties(p);
			p = b->properties();
			p.m_pipe.material = QStringLiteral("SS");
			p.m_pipe.piping_class = QStringLiteral("C2");
			b->setProperties(p);
			ElementLineWidget section(e[1]);
			QCOMPARE(list(&section, QStringLiteral("material"))->lineEdit()->text(), QStringLiteral("CS / SS"));
			QCOMPARE(list(&section, QStringLiteral("piping_class"))->lineEdit()->text(), QStringLiteral("C1 / C2"));
			QCOMPARE(field(&section, QStringLiteral("nominal_pressure"))->text(), QStringLiteral("PN 10 / –"));
			QVERIFY(!list(&section, QStringLiteral("material"))->isEnabled());
			QVERIFY(!list(&section, QStringLiteral("piping_class"))->isEnabled());
			QVERIFY(!field(&section, QStringLiteral("nominal_pressure"))->isEnabled());
			QVERIFY(list(&section, QStringLiteral("diameter_list"))->isEnabled());
			type(field(&section, QStringLiteral("diameter")), QStringLiteral("DN 100"));
			QCOMPARE(a->properties().m_pipe.nominal, PipeDiameter::nominal(100));
			QCOMPARE(b->properties().m_pipe.nominal, PipeDiameter::nominal(100));
				// the spec either side stays
			QCOMPARE(a->properties().m_pipe.material, QStringLiteral("CS"));
			QCOMPARE(b->properties().m_pipe.material, QStringLiteral("SS"));

				// the same section on a valve: editable again
			const QList<Element *> v = row({m_tank, m_valve, m_tank});
			pipe(v[0], v[1]);
			section.setElement(v[1]);
			QVERIFY(list(&section, QStringLiteral("material"))->isEnabled());
			QVERIFY(field(&section, QStringLiteral("nominal_pressure"))->isEnabled());
			QVERIFY(field(&section, QStringLiteral("nominal_pressure"))->text().isEmpty());
		}

			// No section for a symbol without pipe, a tee, equipment, an
			// electrical symbol between wires
		void noSectionElsewhere()
		{
			const QList<Element *> e = row({m_valve, m_tee, m_tank, m_tank});
			pipe(e[1], e[2]);
			pipe(e[2], e[3]);
			QVERIFY(!ElementLineWidget::isWanted(e[0]));
			QVERIFY(ElementLineWidget::sides(e[0]).size() == 2);
			QVERIFY(!ElementLineWidget::isWanted(e[1]));
			QVERIFY(!ElementLineWidget::isWanted(e[2]));
			for (Element *element : {e[0], e[1], e[2]}) {
				ElementPropertiesWidget properties(element);
				QVERIFY(!properties.findChild<ElementLineWidget *>());
			}

			const QList<Element *> w = row({m_electrical, m_electrical, m_electrical});
			pipe(w[0], w[1]);
			pipe(w[1], w[2]);
			QCOMPARE(w[1]->terminals().first()->conductors().first()->medium(), TerminalData::Electrical);
			QVERIFY(ElementLineWidget::sides(w[1]).isEmpty());
			QVERIFY(!ElementLineWidget::isWanted(w[1]));
			ElementPropertiesWidget properties(w[1]);
			QVERIFY(!properties.findChild<ElementLineWidget *>());
		}
};

QET_APP_TEST_MAIN(tst_elementlinewidget)
#include "tst_elementlinewidget.moc"

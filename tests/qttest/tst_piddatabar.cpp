// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "diagramtoolbarsettings.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidnextpipe.h"
#include "pidtag.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "ui/piddatabar.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDomDocument>
#include <QLabel>
#include <QLineEdit>
#include <QSignalSpy>
#include <QUndoStack>
#include <QWidget>

// Step 9b-2a: the "P&ID data" toolbar. Seven lists, Fluid, Piping class,
// Material, PN, DN, Kind of line and Unit, show and set what the next pipe
// drawn and the next symbol placed take in the project shown, one setting
// per project open, for the session only. The codes of the codification of
// the project, an empty entry first; closed, a list shows the code alone. A
// piping class of the project gives its material and its PN; the DN offered
// are those of the material, in the range of the class.
class tst_piddatabar : public QObject
{
	Q_OBJECT

	QWidget m_window;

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
		PidCodification::Entry pe;
		pe.code = QStringLiteral("PE");
		pe.name = QStringLiteral("Polyethylene");
		pe.outside_diameter = true;
		pe.addSize(900, 80);
		pe.addSize(1100, 100);
		codes.materials << steel << pe;
		PidCodification::PipingClass a10;
		a10.code = QStringLiteral("A10");
		a10.name = QStringLiteral("Steel PN 10");
		a10.material = QStringLiteral("ST");
		a10.nominal_pressure = QStringLiteral("10");
		a10.dn_min = 25;
		a10.dn_max = 50;
		codes.piping_classes << a10;
		codes.functional_units << PidCodification::Entry{QStringLiteral("U01"), QStringLiteral("Lifting"), QString()}
							   << PidCodification::Entry{QStringLiteral("U02"), QStringLiteral("Filters"), QString()};
		return codes;
	}

		// The codes of the items of @p list, the empty one first
	static QStringList codesOf(const QComboBox *list)
	{
		QStringList codes;
		for (int i = 0 ; i < list->count() ; ++i) codes << list->itemData(i).toString();
		return codes;
	}

		// What a click on the item of code @p code does
	static void pick(QComboBox *list, const QString &code)
	{
		const int index = list->findData(code);
		QVERIFY2(index >= 0, qPrintable(code));
		list->setCurrentIndex(index);
		emit list->activated(index);
	}

		// A folio of symbols and pipes, for the toolbar on a selection
	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_tank, m_valve, m_reducer, m_spec_break, m_relay;
	qreal m_next_y = 0;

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
					QStringLiteral("import/bar"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/bar/") + file, &m_project);
	}

		// The symbols @p locations on a row of their own, 200 apart, each
		// joined to the next by a pipe (a wire for electrical ones), in
		// @p pipes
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

		// Give @p pipe the fluid @p fluid, the material @p material and the
		// DN @p dn
	static void giveData(Conductor *pipe, const QString &fluid, const QString &material, int dn)
	{
		ConductorProperties properties = pipe->properties();
		properties.m_pipe.fluid = fluid;
		properties.m_pipe.material = material;
		properties.m_pipe.nominal = PipeDiameter::nominal(dn);
		pipe->setProperties(properties);
	}

		// Only @p items selected on the folio, what the toolbar then shows
	void selectOnly(const QList<QGraphicsItem *> &items)
	{
		m_folio->clearSelection();
		for (QGraphicsItem *item : items) item->setSelected(true);
		QCoreApplication::processEvents();
	}

	private slots:
		void initTestCase()
		{
			m_folio = m_project.addNewDiagram();
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("bar"), NamesList());
			QDomDocument a, b, c, d, e;
			m_tank = add(QStringLiteral("tank.elmt"),
						 definition(a, "eb111111-1111-1111-1111-111111111111", "pipe",
									"pid_family=\"equipment\" prefix=\"TK\" "));
			m_valve = add(QStringLiteral("valve.elmt"),
						  definition(b, "eb222222-2222-2222-2222-222222222222", "pipe",
									 "pid_inline=\"true\" "));
			m_reducer = add(QStringLiteral("reducer.elmt"),
							definition(c, "eb333333-3333-3333-3333-333333333333", "pipe",
									   "pid_family=\"pipe\" pid_role=\"reducer\" pid_large=\"N2\" "));
			m_spec_break = add(QStringLiteral("spec_break.elmt"),
							   definition(d, "eb444444-4444-4444-4444-444444444444", "pipe",
										  "pid_inline=\"true\" pid_family=\"pipe\" pid_role=\"spec_break\" "));
			m_relay = add(QStringLiteral("relay.elmt"),
						  definition(e, "eb555555-5555-5555-5555-555555555555", ""));
			PidCodification codes = codification();
			codes.tag_models.insert(QStringLiteral("equipment"), QStringLiteral("{unit}-{id}{order:2}"));
			m_project.setPidCodification(codes);
		}

		void cleanup()
		{
			m_folio->clearSelection();
			PidNextPipe::set(&m_project, PidNextPipe::Setting());
		}

			// With pipes selected, the lists show what they share, none
			// where they differ; nothing selected, the next pipe again
		void aSelectionShown()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_valve, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 50);
			giveData(pipes.at(1), QStringLiteral("EB"), QStringLiteral("ST"), 50);
			PidNextPipe::Setting next;
			next.fluid = QStringLiteral("EU");
			PidNextPipe::set(&m_project, next);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EU"));

			selectOnly({pipes.at(0), pipes.at(1)});
			QVERIFY(bar.editsSelection());
			QCOMPARE(bar.title()->text(), QStringLiteral("Selection: 2 pipe(s)"));
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EB"));
			QCOMPARE(bar.list(PidDataBar::Material)->currentData().toString(), QStringLiteral("ST"));
			QCOMPARE(bar.list(PidDataBar::Nominal)->currentData().toString(), QStringLiteral("500"));
				//No symbol which has a tag: the unit means nothing
			QVERIFY(!bar.list(PidDataBar::Unit)->isEnabled());
			QVERIFY(bar.list(PidDataBar::Fluid)->isEnabled());

				//Changed elsewhere: shown again, a field which differs empty
			giveData(pipes.at(1), QStringLiteral("EU"), QStringLiteral("ST"), 50);
			QCoreApplication::processEvents();
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentIndex(), -1);
			QVERIFY(static_cast<PidCodeList *>(bar.list(PidDataBar::Fluid))->shownText().isEmpty());
			QCOMPARE(bar.list(PidDataBar::Material)->currentData().toString(), QStringLiteral("ST"));

				//Nothing selected: the setting of the next pipe, untouched
			selectOnly({});
			QVERIFY(!bar.editsSelection());
			QCOMPARE(bar.title()->text(), QStringLiteral("Next pipe"));
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EU"));
			QVERIFY(bar.list(PidDataBar::Unit)->isEnabled());
		}

			// A choice changes the selection and its line, in one step, as
			// the panel does; the setting of the next pipe stays; the empty
			// entry changes nothing
		void aChoiceChangesTheSelection()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_valve, m_tank}, &pipes);
			giveData(pipes.at(0), QStringLiteral("EB"), QStringLiteral("ST"), 50);
			giveData(pipes.at(1), QStringLiteral("EB"), QStringLiteral("ST"), 50);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);
			selectOnly({pipes.at(0)});
			QSignalSpy changed(&PidNextPipe::instance(), &PidNextPipe::changed);
			const int steps = m_folio->undoStack().count();

			pick(bar.list(PidDataBar::Fluid), QStringLiteral("EU"));
			QCOMPARE(pipes.at(0)->properties().m_pipe.fluid, QStringLiteral("EU"));
				//On through the valve, as the panel does
			QCOMPARE(pipes.at(1)->properties().m_pipe.fluid, QStringLiteral("EU"));
			QCOMPARE(m_folio->undoStack().count(), steps + 1);
			QCOMPARE(changed.count(), 0);
			QVERIFY(PidNextPipe::of(&m_project).isEmpty());
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EU"));

				//The DN, the size of the line
			pick(bar.list(PidDataBar::Nominal), QStringLiteral("800"));
			QCOMPARE(pipes.at(0)->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(pipes.at(1)->properties().m_pipe.nominal, PipeDiameter::nominal(80));
			QCOMPARE(m_folio->undoStack().count(), steps + 2);

				//The kind of line, as its number
			pick(bar.list(PidDataBar::LineKind), QStringLiteral("secondary"));
			QCOMPARE(PipeProperties::lineKindToString(pipes.at(0)->properties().m_pipe.line_kind),
					 QStringLiteral("secondary"));

				//The empty entry: nothing, no step
			pick(bar.list(PidDataBar::Fluid), QString());
			QCOMPARE(pipes.at(0)->properties().m_pipe.fluid, QStringLiteral("EU"));
			QCOMPARE(m_folio->undoStack().count(), steps + 3);

				//Undone: the selection shown as it was
			m_folio->undoStack().undo();
			m_folio->undoStack().undo();
			m_folio->undoStack().undo();
			QCoreApplication::processEvents();
			QCOMPARE(pipes.at(1)->properties().m_pipe.fluid, QStringLiteral("EB"));
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EB"));
		}

			// A class of the project chosen gives the selection its material
			// and its PN, as the panel does, which are then greyed (step
			// 9f-c); without class, the PN typed, the material
		void theSpecOfASelection()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);
			selectOnly({pipes.at(0)});
			pick(bar.list(PidDataBar::PipingClass), QStringLiteral("A10"));
			const PipeProperties &p = pipes.at(0)->properties().m_pipe;
			QCOMPARE(p.piping_class, QStringLiteral("A10"));
			QCOMPARE(p.material, QStringLiteral("ST"));
			QCOMPARE(p.nominal_pressure, QStringLiteral("10"));
			QCOMPARE(bar.list(PidDataBar::NominalPressure)->currentText(), QStringLiteral("10"));
			QComboBox *pn = bar.list(PidDataBar::NominalPressure);
			QVERIFY(!pn->isEnabled());
			QVERIFY(!bar.list(PidDataBar::Material)->isEnabled());
			QVERIFY2(bar.list(PidDataBar::Material)->toolTip().contains(QStringLiteral("A10")),
					 qPrintable(bar.list(PidDataBar::Material)->toolTip()));
			QVERIFY(bar.list(PidDataBar::PipingClass)->isEnabled());
				//Nothing changes them
			pn->lineEdit()->setText(QStringLiteral("16"));
			emit pn->lineEdit()->editingFinished();
			QCOMPARE(pipes.at(0)->properties().m_pipe.nominal_pressure, QStringLiteral("10"));

				//No class (taken away in the panel): editable
			ConductorProperties without = pipes.at(0)->properties();
			without.m_pipe.piping_class.clear();
			pipes.at(0)->setProperties(without);
			QCoreApplication::processEvents();
			QVERIFY(pn->isEnabled());
			pn->lineEdit()->setText(QStringLiteral("16"));
			emit pn->lineEdit()->editingFinished();
			QCOMPARE(pipes.at(0)->properties().m_pipe.nominal_pressure, QStringLiteral("16"));

			pick(bar.list(PidDataBar::Material), QStringLiteral("PE"));
			QCOMPARE(pipes.at(0)->properties().m_pipe.material, QStringLiteral("PE"));
			QVERIFY(PidNextPipe::of(&m_project).isEmpty());
		}

			// Step 9f-c (questionnaire of 08/12/2026): a material given to a
			// selection where some pipes have a class which gives one: they
			// keep it, the others change, it is said; the list stays usable
		void aMixedSelectionKeepsTheClass()
		{
			QList<Conductor *> pipes;
			row({m_tank, m_tank}, &pipes);
			row({m_tank, m_tank}, &pipes);
			ConductorProperties classed = pipes.at(0)->properties();
			classed.m_pipe.piping_class = QStringLiteral("A10");
			classed.m_pipe.material = QStringLiteral("ST");
			classed.m_pipe.nominal_pressure = QStringLiteral("10");
			pipes.at(0)->setProperties(classed);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);
			QSignalSpy said(&bar, &PidDataBar::said);
			selectOnly({pipes.at(0), pipes.at(1)});
			QVERIFY(bar.list(PidDataBar::Material)->isEnabled());
			pick(bar.list(PidDataBar::Material), QStringLiteral("PE"));
			QCOMPARE(pipes.at(0)->properties().m_pipe.material, QStringLiteral("ST"));
			QCOMPARE(pipes.at(1)->properties().m_pipe.material, QStringLiteral("PE"));
			QVERIFY(pipes.at(0)->classNotes().isEmpty());
			QCOMPARE(said.count(), 1);
			QVERIFY2(said.first().at(0).toString().contains(
						 QStringLiteral("1 pipe line(s) keep the material of their piping class.")),
					 qPrintable(said.first().at(0).toString()));
		}

			// An inline symbol selected counts for its line; a symbol which
			// has a tag for its unit, nothing numbered
		void symbolsSelected()
		{
			QList<Conductor *> pipes;
			const QList<Element *> r = row({m_tank, m_valve, m_tank}, &pipes);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);

			selectOnly({r.at(1)});
			QCOMPARE(bar.title()->text(), QStringLiteral("Selection: 1 symbol(s)"));
			QCOMPARE(bar.editedPipes().size(), 2);
			QVERIFY(!bar.list(PidDataBar::Unit)->isEnabled());
			pick(bar.list(PidDataBar::Material), QStringLiteral("ST"));
			QCOMPARE(pipes.at(0)->properties().m_pipe.material, QStringLiteral("ST"));
			QCOMPARE(pipes.at(1)->properties().m_pipe.material, QStringLiteral("ST"));

				//The tank: its unit, no line
			selectOnly({r.at(0)});
			QCOMPARE(bar.editedSymbols().size(), 1);
			QVERIFY(bar.list(PidDataBar::Unit)->isEnabled());
			QVERIFY(!bar.list(PidDataBar::Fluid)->isEnabled());
			pick(bar.list(PidDataBar::Unit), QStringLiteral("U02"));
			QCOMPARE(r.at(0)->elementInformations().value(PidTag::unitKey()).toString(), QStringLiteral("U02"));
			QVERIFY(r.at(0)->elementInformations().value(PidTag::orderKey()).toString().isEmpty());
			QVERIFY(PidNextPipe::of(&m_project).unit.isEmpty());
			QCOMPARE(bar.list(PidDataBar::Unit)->currentData().toString(), QStringLiteral("U02"));

				//Two tanks, two units: none shown
			selectOnly({r.at(0), r.at(2)});
			QCOMPARE(bar.list(PidDataBar::Unit)->currentIndex(), -1);
			QCOMPARE(bar.title()->text(), QStringLiteral("Selection: 2 symbol(s)"));
				//With the pipes
			selectOnly({r.at(0), pipes.at(0)});
			QCOMPARE(bar.title()->text(), QStringLiteral("Selection: 1 pipe(s), 1 symbol(s)"));
		}

			// What a reducer or a spec break breaks by nature is greyed
		void reducerAndSpecBreak()
		{
			const QList<Element *> reduced = row({m_tank, m_reducer, m_tank});
			const QList<Element *> broken = row({m_tank, m_spec_break, m_tank});
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);

			selectOnly({reduced.at(1)});
			QVERIFY(!bar.list(PidDataBar::Nominal)->isEnabled());
			QVERIFY(bar.list(PidDataBar::Material)->isEnabled());
			QVERIFY(bar.list(PidDataBar::Fluid)->isEnabled());

			selectOnly({broken.at(1)});
			QVERIFY(bar.list(PidDataBar::Nominal)->isEnabled());
			QVERIFY(!bar.list(PidDataBar::PipingClass)->isEnabled());
			QVERIFY(!bar.list(PidDataBar::Material)->isEnabled());
			QVERIFY(!bar.list(PidDataBar::NominalPressure)->isEnabled());
			QVERIFY(bar.list(PidDataBar::Fluid)->isEnabled());
		}

			// A wire or an electrical symbol: nothing to change, every list
			// greyed, nothing changed
		void nothingToChange()
		{
			QList<Conductor *> wires;
			const QList<Element *> r = row({m_relay, m_relay}, &wires);
			const ConductorProperties before = wires.at(0)->properties();
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			bar.setDiagram(m_folio);
			selectOnly({r.at(0), wires.at(0)});
			QVERIFY(bar.editsSelection());
			QCOMPARE(bar.title()->text(), QStringLiteral("Selection: nothing to change here"));
			for (PidDataBar::Field field : {PidDataBar::Fluid, PidDataBar::PipingClass, PidDataBar::Material,
											PidDataBar::NominalPressure, PidDataBar::Nominal,
											PidDataBar::LineKind, PidDataBar::Unit}) {
				QVERIFY(!bar.list(field)->isEnabled());
			}
			QVERIFY(bar.editedPipes().isEmpty() && bar.editedSymbols().isEmpty());
			QVERIFY(wires.at(0)->properties() == before);
		}

		void listsFromTheCodification()
		{
			QETProject project;
			project.setPidCodification(codification());
			PidDataBar bar(&m_window);
			bar.setProject(&project);

			QCOMPARE(codesOf(bar.list(PidDataBar::Fluid)),
					 (QStringList{QString(), QStringLiteral("EB"), QStringLiteral("EU")}));
			QCOMPARE(bar.list(PidDataBar::Fluid)->itemText(1), QStringLiteral("EB – Raw water"));
			QCOMPARE(codesOf(bar.list(PidDataBar::PipingClass)), (QStringList{QString(), QStringLiteral("A10")}));
			QCOMPARE(codesOf(bar.list(PidDataBar::Material)),
					 (QStringList{QString(), QStringLiteral("ST"), QStringLiteral("PE")}));
			QCOMPARE(codesOf(bar.list(PidDataBar::Unit)),
					 (QStringList{QString(), QStringLiteral("U01"), QStringLiteral("U02")}));
			QVERIFY(codesOf(bar.list(PidDataBar::LineKind)).contains(QStringLiteral("main")));
				//Nothing chosen: the empty entry, which shows nothing
			auto *fluids = static_cast<PidCodeList *>(bar.list(PidDataBar::Fluid));
			QCOMPARE(fluids->currentIndex(), 0);
			QVERIFY(fluids->shownText().isEmpty());
			QVERIFY(PidNextPipe::of(&project).isEmpty());

				//Closed, the code alone; open, the code and the name
			pick(fluids, QStringLiteral("EB"));
			QCOMPARE(fluids->shownText(), QStringLiteral("EB"));
			QCOMPARE(fluids->currentText(), QStringLiteral("EB – Raw water"));
			QVERIFY(fluids->toolTip().contains(QStringLiteral("EB – Raw water")));
			QVERIFY(bar.list(PidDataBar::Fluid)->isEnabled());
			QCOMPARE(bar.title()->text(), QStringLiteral("Next pipe"));
		}

		void aChoiceSetsTheNextPipe()
		{
			QETProject project;
			project.setPidCodification(codification());
			PidDataBar bar(&m_window);
			bar.setProject(&project);
			QSignalSpy changed(&PidNextPipe::instance(), &PidNextPipe::changed);

			pick(bar.list(PidDataBar::Fluid), QStringLiteral("EU"));
			pick(bar.list(PidDataBar::Unit), QStringLiteral("U02"));
			pick(bar.list(PidDataBar::LineKind), QStringLiteral("main"));
			const PidNextPipe::Setting setting = PidNextPipe::of(&project);
			QCOMPARE(setting.fluid, QStringLiteral("EU"));
			QCOMPARE(setting.unit, QStringLiteral("U02"));
			QCOMPARE(setting.line_kind, QStringLiteral("main"));
			QCOMPARE(changed.count(), 3);

				//The empty entry gives nothing again
			pick(bar.list(PidDataBar::Fluid), QString());
			QVERIFY(PidNextPipe::of(&project).fluid.isEmpty());
		}

			// A class of the project gives its material and its PN; the DN
			// offered are those of the material in the range of the class
		void aClassGivesItsMaterialAndPn()
		{
			QETProject project;
			project.setPidCodification(codification());
			PidDataBar bar(&m_window);
			bar.setProject(&project);

				//Steel: its three DN
			pick(bar.list(PidDataBar::Material), QStringLiteral("ST"));
			QCOMPARE(codesOf(bar.list(PidDataBar::Nominal)),
					 (QStringList{QString(), QStringLiteral("250"), QStringLiteral("500"), QStringLiteral("800")}));
			pick(bar.list(PidDataBar::Nominal), QStringLiteral("800"));
			QCOMPARE(PidNextPipe::of(&project).nominal, PipeDiameter::nominal(80));
			QCOMPARE(static_cast<PidCodeList *>(bar.list(PidDataBar::Nominal))->shownText(),
					 bar.list(PidDataBar::Nominal)->currentText());

			pick(bar.list(PidDataBar::Material), QString());
			pick(bar.list(PidDataBar::PipingClass), QStringLiteral("A10"));
			PidNextPipe::Setting setting = PidNextPipe::of(&project);
			QCOMPARE(setting.piping_class, QStringLiteral("A10"));
			QCOMPARE(setting.material, QStringLiteral("ST"));
			QCOMPARE(setting.nominal_pressure, QStringLiteral("10"));
			QCOMPARE(bar.list(PidDataBar::Material)->currentData().toString(), QStringLiteral("ST"));
			QCOMPARE(bar.list(PidDataBar::NominalPressure)->currentText(), QStringLiteral("10"));
				//Greyed while the class gives them (step 9f-c)
			QVERIFY(!bar.list(PidDataBar::Material)->isEnabled());
			QVERIFY(!bar.list(PidDataBar::NominalPressure)->isEnabled());
				//DN 25 to 50; the DN 80 chosen before taken away (step 9f-c)
			QCOMPARE(codesOf(bar.list(PidDataBar::Nominal)),
					 (QStringList{QString(), QStringLiteral("250"), QStringLiteral("500")}));
			QCOMPARE(bar.list(PidDataBar::Nominal)->currentIndex(), 0);
			QVERIFY(!setting.nominal.isSet());

				//Polyethylene: its DN
			pick(bar.list(PidDataBar::PipingClass), QString());
			pick(bar.list(PidDataBar::Material), QStringLiteral("PE"));
			QCOMPARE(codesOf(bar.list(PidDataBar::Nominal)),
					 (QStringList{QString(), QStringLiteral("800"), QStringLiteral("1000")}));
				//The class taken away leaves the material and the PN
			setting = PidNextPipe::of(&project);
			QVERIFY(setting.piping_class.isEmpty());
			QCOMPARE(setting.nominal_pressure, QStringLiteral("10"));
		}

			// The PN is typed, or chosen among those of the classes
		void thePnIsTyped()
		{
			QETProject project;
			project.setPidCodification(codification());
			PidDataBar bar(&m_window);
			bar.setProject(&project);
			QComboBox *pn = bar.list(PidDataBar::NominalPressure);
			QVERIFY(pn->isEditable());
			QCOMPARE(codesOf(pn), QStringList{QStringLiteral("10")});
			pn->lineEdit()->setText(QStringLiteral(" 16 "));
			emit pn->lineEdit()->editingFinished();
			QCOMPARE(PidNextPipe::of(&project).nominal_pressure, QStringLiteral("16"));
			QCOMPARE(pn->currentText(), QStringLiteral("16"));
			pn->lineEdit()->clear();
			emit pn->lineEdit()->editingFinished();
			QVERIFY(PidNextPipe::of(&project).nominal_pressure.isEmpty());
		}

			// One setting per project, shown with its project, forgotten
			// when it is closed; nothing in the project
		void eachProjectItsOwn()
		{
			QETProject one, two;
			one.setPidCodification(codification());
			two.setPidCodification(codification());
			PidDataBar bar(&m_window);
			bar.setProject(&one);
			const bool modified = one.projectWasModified();
			const int commands = one.undoStack()->count();
			pick(bar.list(PidDataBar::Fluid), QStringLiteral("EB"));
			bar.setProject(&two);
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentIndex(), 0);
			QVERIFY(PidNextPipe::of(&two).isEmpty());
			bar.setProject(&one);
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EB"));
			QCOMPARE(one.projectWasModified(), modified);
			QCOMPARE(one.undoStack()->count(), commands);

			auto *closed = new QETProject();
			PidNextPipe::Setting setting;
			setting.unit = QStringLiteral("U01");
			PidNextPipe::set(closed, setting);
			QCOMPARE(PidNextPipe::of(closed).unit, QStringLiteral("U01"));
			const QETProject *address = closed;
			delete closed;
			QVERIFY(PidNextPipe::of(address).isEmpty());
		}

			// No project: nothing to set
		void withoutProjectDisabled()
		{
			PidDataBar bar(&m_window);
			QVERIFY(!bar.list(PidDataBar::Fluid)->isEnabled());
			QVERIFY(!bar.title()->isEnabled());
			QETProject project;
			bar.setProject(&project);
			QVERIFY(bar.list(PidDataBar::Unit)->isEnabled());
			bar.setProject(nullptr);
			QVERIFY(!bar.list(PidDataBar::Unit)->isEnabled());
		}

			// A code the codification no longer has stays, said so
		void aCodeNotInTheProject()
		{
			QETProject project;
			project.setPidCodification(codification());
			PidNextPipe::Setting setting;
			setting.fluid = QStringLiteral("XX");
			PidNextPipe::set(&project, setting);
			PidDataBar bar(&m_window);
			bar.setProject(&project);
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("XX"));
			QVERIFY(bar.list(PidDataBar::Fluid)->currentText().contains(QStringLiteral("not in the project")));
		}

			// Its widgets are those of the toolbar "P&ID data", which holds
			// them all by default, in their order
		void theToolbarHoldsTheWidgets()
		{
			QStringList ids = DiagramToolbarSettings::defaultIds(QStringLiteral("pid_data"));
			ids.removeAll(DiagramToolbarSettings::separatorId());
			QCOMPARE(ids, PidDataBar::widgetIds());
			PidDataBar bar(&m_window);
			for (const QString &id : PidDataBar::widgetIds()) {
				QVERIFY2(DiagramToolbarSettings::widgetIds().contains(id), qPrintable(id));
				QVERIFY(DiagramToolbarSettings::widgetTitle(id) != id);
				QVERIFY(bar.widget(id));
			}
			QVERIFY(DiagramToolbarSettings::builtInNames().contains(QStringLiteral("pid_data")));
		}
};

QET_APP_TEST_MAIN(tst_piddatabar)
#include "tst_piddatabar.moc"

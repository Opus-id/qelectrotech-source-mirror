// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "qetgraphicsitem/conductor.h"
#include "diagramevent/diagrameventaddpipe.h"
#include "diagramevent/diagrameventmatchapply.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidinterfaceprofile.h"
#include "pidlinedesignation.h"
#include "pidnextpipe.h"
#include "pidscale.h"
#include "pidsection.h"
#include "qetgraphicsitem/ViewItem/projectdbmodel.h"
#include "qetgraphicsitem/ViewItem/qetgraphicstableitem.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "ui/diagrampropertieseditordockwidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/piddatabar.h"
#include "ui/pidpipepreview.h"
#include "ui/pidnextpipewidget.h"

#include <QComboBox>
#include <QDialog>
#include <QFormLayout>
#include <QImage>
#include <QLabel>
#include <QCoreApplication>
#include <QDomDocument>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QTimer>
#include <QUndoStack>
#include <QWidget>

#include <qpa/qwindowsysteminterface.h>

// Step 9b-2e: the panel "Next pipe" of the selection properties. Out of the
// Electric profile, the panel shows the next pipe as the folio would draw it
// and the seven lists (six of the next pipe, the functional unit of the next
// symbol) while nothing is selected on the folio, and while the tool Pipe,
// Match or Apply runs on it (a tool empties the selection as it starts); the
// lists follow the rules of the "P&ID data" toolbar, written once
// (PidNextPipeLists), and both show the same setting. The toolbar is hidden
// by default.
class tst_pidnextpipewidget : public QObject
{
	Q_OBJECT

	QWidget m_window;
	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_tank;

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
		codes.functional_units << PidCodification::Entry{QStringLiteral("U01"), QStringLiteral("Lifting"), QString()};
		return codes;
	}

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

		// The editor the panel @p dock shows, none when it is empty
	static PropertiesEditorWidget *shown(const DiagramPropertiesEditorDockWidget &dock)
	{
		QCoreApplication::processEvents();
		return dock.editors().isEmpty() ? nullptr : dock.editors().first();
	}

	static PidNextPipeWidget *nextPipe(const DiagramPropertiesEditorDockWidget &dock)
	{
		return qobject_cast<PidNextPipeWidget *>(shown(dock));
	}

		// A symbol of a pipe placed on the folio
	Element *tank()
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(m_tank, nullptr, &state);
		if (!element || state) return nullptr;
		m_folio->addItem(element);
		return element;
	}

	private slots:
		void initTestCase()
		{
			m_folio = m_project.addNewDiagram();
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("panel"), NamesList());
			QDomDocument doc;
			doc.setContent(QStringLiteral(
				"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
				"pid_family=\"equipment\" width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
				"<uuid uuid=\"{eb611111-1111-1111-1111-111111111111}\"/><names><name lang=\"en\">T</name></names>"
				"<description>"
				"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
				"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
				"filling:none;color:black\" antialias=\"false\"/>"
				"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\" medium=\"pipe\"/>"
				"</description></definition>"));
			m_project.embeddedElementCollection()->addElementDefinition(
						QStringLiteral("import/panel"), QStringLiteral("tank.elmt"), doc.documentElement());
			m_tank = ElementsLocation(QStringLiteral("embed://import/panel/tank.elmt"), &m_project);
			m_project.setPidCodification(codification());
		}

		void init()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
		}

		void cleanup()
		{
			m_folio->clearEventInterface();
			m_folio->clearSelection();
			PidNextPipe::set(&m_project, PidNextPipe::Setting());
			m_project.setPidCodification(codification());
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
		}

			// Nothing selected: the next pipe, out of the Electric profile
			// only; the Electric profile leaves the panel empty, as always
		void atRest()
		{
			DiagramPropertiesEditorDockWidget dock;
			dock.setDiagram(m_folio);
			QVERIFY(nextPipe(dock));
			QCOMPARE(nextPipe(dock)->project(), &m_project);
			QCOMPARE(nextPipe(dock)->title(), QStringLiteral("Next pipe"));

			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(!shown(dock));
			QVERIFY(!PidNextPipeWidget::isWanted(m_folio));
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::All);
			QVERIFY(nextPipe(dock));

				//A selection: its own editor, as always; none, the next pipe
			Element *element = tank();
			QVERIFY(element);
			element->setSelected(true);
			QVERIFY(qobject_cast<ElementPropertiesWidget *>(shown(dock)));
			m_folio->clearSelection();
			QVERIFY(nextPipe(dock));
			m_folio->removeItem(element);
			delete element;
		}

			// A choice in the panel sets the next pipe; the toolbar shows it,
			// and a choice on the toolbar shows in the panel
		void theToolbarAgrees()
		{
			PidNextPipeWidget panel(&m_project);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			QCOMPARE(codesOf(panel.list(PidNextPipeLists::Fluid)),
					 (QStringList{QString(), QStringLiteral("EB"), QStringLiteral("EU")}));
				//The code and the name, closed as open
			QCOMPARE(panel.list(PidNextPipeLists::Fluid)->itemText(1), QStringLiteral("EB – Raw water"));

			pick(panel.list(PidNextPipeLists::Fluid), QStringLiteral("EB"));
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
			QCOMPARE(bar.list(PidDataBar::Fluid)->currentData().toString(), QStringLiteral("EB"));

			pick(bar.list(PidDataBar::Fluid), QStringLiteral("EU"));
			QCOMPARE(panel.list(PidNextPipeLists::Fluid)->currentData().toString(), QStringLiteral("EU"));

				//Set elsewhere (a Match): shown
			PidNextPipe::Setting setting = PidNextPipe::of(&m_project);
			setting.unit = QStringLiteral("U01");
			PidNextPipe::set(&m_project, setting);
			QCOMPARE(panel.list(PidNextPipeLists::Unit)->currentData().toString(), QStringLiteral("U01"));

				//The empty entry gives nothing
			pick(panel.list(PidNextPipeLists::Fluid), QString());
			QVERIFY(PidNextPipe::of(&m_project).fluid.isEmpty());
		}

			// A class of the project gives its material and its PN; the DN
			// offered are those of the material, in the range of the class
		void theRulesOfTheLists()
		{
			PidNextPipeWidget panel(&m_project);
			pick(panel.list(PidNextPipeLists::Material), QStringLiteral("PE"));
			QCOMPARE(codesOf(panel.list(PidNextPipeLists::Nominal)),
					 (QStringList{QString(), QStringLiteral("800"), QStringLiteral("1000")}));

			pick(panel.list(PidNextPipeLists::PipingClass), QStringLiteral("A10"));
			const PidNextPipe::Setting setting = PidNextPipe::of(&m_project);
			QCOMPARE(setting.piping_class, QStringLiteral("A10"));
			QCOMPARE(setting.material, QStringLiteral("ST"));
			QCOMPARE(setting.nominal_pressure, QStringLiteral("10"));
			QCOMPARE(panel.list(PidNextPipeLists::NominalPressure)->currentText(), QStringLiteral("10"));
			QCOMPARE(codesOf(panel.list(PidNextPipeLists::Nominal)),
					 (QStringList{QString(), QStringLiteral("250"), QStringLiteral("500")}));
			pick(panel.list(PidNextPipeLists::Nominal), QStringLiteral("500"));
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(50));

				//A PN typed, without a class which gives one (step 9f-c)
			pick(panel.list(PidNextPipeLists::PipingClass), QString());
			QLineEdit *pn = panel.list(PidNextPipeLists::NominalPressure)->lineEdit();
			pn->setText(QStringLiteral("16"));
			emit pn->editingFinished();
			QCOMPARE(PidNextPipe::of(&m_project).nominal_pressure, QStringLiteral("16"));
			QVERIFY(panel.list(PidNextPipeLists::Fluid)->toolTip().contains(QStringLiteral("next pipe")));
		}

			// Step 9f-c (questionnaire of 08/12/2026): a DN chosen before a
			// class whose range leaves it out, or a material which has it
			// not, is taken away, said in the status bar; the next pipe then
			// goes against nothing. A DN still offered stays.
		void aDnOutOfTheClassIsTakenAway()
		{
			PidNextPipeWidget panel(&m_project);
			QComboBox *sizes = panel.list(PidNextPipeLists::Nominal);
			QSignalSpy noted(&PidNextPipe::instance(), &PidNextPipe::noted);
			pick(panel.list(PidNextPipeLists::Material), QStringLiteral("ST"));
			pick(sizes, QStringLiteral("800"));
			QCOMPARE(noted.count(), 0);
			pick(panel.list(PidNextPipeLists::PipingClass), QStringLiteral("A10"));
			const PidNextPipe::Setting setting = PidNextPipe::of(&m_project);
			QVERIFY(!setting.nominal.isSet());
			QCOMPARE(codesOf(sizes), (QStringList{QString(), QStringLiteral("250"), QStringLiteral("500")}));
			QCOMPARE(sizes->currentIndex(), 0);
			QVERIFY(m_project.pidCodification().classNotes(setting.pipe(m_project.pidCodification())).isEmpty());
			QCOMPARE(noted.count(), 1);
			QCOMPARE(noted.first().at(0).value<QETProject *>(), &m_project);
			QCOMPARE(noted.first().at(1).toString(),
					 QStringLiteral("DN 80 taken away from the next pipe: out of the range of the class A10 "
									"(DN 25 to 50)."));

				// a DN of the range stays when the class goes
			pick(sizes, QStringLiteral("500"));
			pick(panel.list(PidNextPipeLists::PipingClass), QString());
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(50));
			QCOMPARE(noted.count(), 1);

				// a material which has it not: PE has no DN 25
			pick(sizes, QStringLiteral("250"));
			pick(panel.list(PidNextPipeLists::Material), QStringLiteral("PE"));
			QVERIFY(!PidNextPipe::of(&m_project).nominal.isSet());
			QCOMPARE(sizes->currentIndex(), 0);
			QCOMPARE(noted.count(), 2);
			QCOMPARE(noted.last().at(1).toString(),
					 QStringLiteral("DN 25 taken away from the next pipe: not a size of the material PE."));
		}

			// Step 9f-c: the material and the PN a class of the project gives
			// the next pipe are greyed, in the panel and on the toolbar, and
			// show those of the class, even once the class is changed in the
			// codification; editable again without class
		void theClassGreysTheMaterialAndThePn()
		{
			PidNextPipeWidget panel(&m_project);
			PidDataBar bar(&m_window);
			bar.setProject(&m_project);
			QComboBox *material = panel.list(PidNextPipeLists::Material);
			QComboBox *pn = panel.list(PidNextPipeLists::NominalPressure);
			QVERIFY(material->isEnabled() && pn->isEnabled());
			pick(panel.list(PidNextPipeLists::PipingClass), QStringLiteral("A10"));
			for (QComboBox *list : {material, pn, bar.list(PidDataBar::Material),
									bar.list(PidDataBar::NominalPressure)}) {
				QVERIFY(!list->isEnabled());
				QVERIFY2(list->toolTip().contains(QStringLiteral("A10")), qPrintable(list->toolTip()));
			}
			QCOMPARE(material->currentData().toString(), QStringLiteral("ST"));
			QCOMPARE(pn->currentText(), QStringLiteral("10"));
				// the other lists stay
			QVERIFY(panel.list(PidNextPipeLists::Nominal)->isEnabled());
			QVERIFY(bar.list(PidDataBar::Fluid)->isEnabled());

				// the class changed in the codification: its new material
			PidCodification codes = codification();
			codes.piping_classes[0].material = QStringLiteral("PE");
			m_project.setPidCodification(codes);
			QCOMPARE(material->currentData().toString(), QStringLiteral("PE"));
			QCOMPARE(bar.list(PidDataBar::Material)->currentData().toString(), QStringLiteral("PE"));
			QCOMPARE(PidNextPipe::of(&m_project).pipe(codes).material, QStringLiteral("PE"));

				// no class: editable, the material and the PN kept
			pick(panel.list(PidNextPipeLists::PipingClass), QString());
			QVERIFY(material->isEnabled() && pn->isEnabled());
			QVERIFY(bar.list(PidDataBar::Material)->isEnabled());
			QCOMPARE(material->currentData().toString(), QStringLiteral("PE"));
			QCOMPARE(pn->currentText(), QStringLiteral("10"));
		}

			// While the tool Pipe or Apply runs, the next pipe, whatever is
			// selected. A tool empties the selection as it starts, as every
			// tool of upstream does: nothing comes back when it ends
		void theToolWins()
		{
			DiagramPropertiesEditorDockWidget dock;
			dock.setDiagram(m_folio);
			Element *element = tank();
			QVERIFY(element);
			element->setSelected(true);
			QVERIFY(qobject_cast<ElementPropertiesWidget *>(shown(dock)));

			QPointer<DiagramEventAddPipe> pipe_tool = new DiagramEventAddPipe(m_folio);
			m_folio->setEventInterface(pipe_tool);
			QVERIFY(PidNextPipeWidget::lineToolRuns(m_folio));
			QVERIFY(nextPipe(dock));
			QVERIFY(!element->isSelected());
				//What gets selected while the tool runs does not take the
				//panel; it has it once the tool ends
			element->setSelected(true);
			QVERIFY(nextPipe(dock));
			m_folio->clearEventInterface();
			QVERIFY(qobject_cast<ElementPropertiesWidget *>(shown(dock)));

			QPointer<DiagramEventMatchApply> apply =
				new DiagramEventMatchApply(m_folio, DiagramEventMatchApply::Mode::Apply);
			m_folio->setEventInterface(apply);
			QVERIFY(nextPipe(dock));
			QVERIFY(!element->isSelected());
				//Another tool in its place, then none: the panel at rest
			m_folio->setEventInterface(new DiagramEventAddPipe(m_folio));
			QVERIFY(nextPipe(dock));
			m_folio->clearEventInterface();
			QVERIFY(!PidNextPipeWidget::lineToolRuns(m_folio));
			QVERIFY(nextPipe(dock));

				//The Electric profile: the selection, the tool running
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			m_folio->setEventInterface(new DiagramEventAddPipe(m_folio));
			element->setSelected(true);
			QVERIFY(qobject_cast<ElementPropertiesWidget *>(shown(dock)));
			m_folio->clearEventInterface();
			m_folio->clearSelection();
			m_folio->removeItem(element);
			delete element;
		}

			// Nothing goes on the undo stack, nothing in the project
		void nothingToUndo()
		{
			const int index = m_project.undoStack()->index();
			const bool modified = m_project.projectWasModified();
			PidNextPipeWidget panel(&m_project);
			pick(panel.list(PidNextPipeLists::Fluid), QStringLiteral("EB"));
			QCOMPARE(m_project.undoStack()->index(), index);
			QCOMPARE(m_project.projectWasModified(), modified);
		}

			// The "P&ID data" toolbar is no longer shown by the P&ID profile
		void theToolbarIsHidden()
		{
			QCOMPARE(PidInterfaceProfile::pidToolbars(), QStringList{QStringLiteral("pid")});
		}

			// A material named by its outside diameter: each DN of the list
			// is written as the pipe drawn writes its size, by the outside
			// diameter the material gives it; the setting keeps the DN
		void anOutsideDiameterIsWritten()
		{
			PidNextPipeWidget panel(&m_project);
			QComboBox *sizes = panel.list(PidNextPipeLists::Nominal);
			pick(panel.list(PidNextPipeLists::Material), QStringLiteral("PE"));
			QCOMPARE(codesOf(sizes), (QStringList{QString(), QStringLiteral("800"), QStringLiteral("1000")}));
			QCOMPARE(sizes->itemText(1), QStringLiteral("Ø 90"));
			QCOMPARE(sizes->itemText(2), QStringLiteral("Ø 110"));
			pick(sizes, QStringLiteral("800"));
			QCOMPARE(PidNextPipe::of(&m_project).nominal, PipeDiameter::nominal(80));
			QCOMPARE(sizes->currentText(), QStringLiteral("Ø 90"));
				//What the toolbar shows closed too
			QCOMPARE(sizes->currentData(PidNextPipeLists::shortRole()).toString(), QStringLiteral("Ø 90"));

				//A material named by its DN: the DN
			pick(panel.list(PidNextPipeLists::Material), QStringLiteral("ST"));
			QCOMPARE(sizes->itemText(sizes->findData(QStringLiteral("250"))), QStringLiteral("DN 25"));
		}

			// The functional unit is that of the next symbol placed, not of
			// a pipe: last, under a title of its own
		void theUnitHasItsTitle()
		{
			PidNextPipeWidget panel(&m_project);
			QStringList titles;
			for (const QLabel *title : panel.findChildren<QLabel *>(PidSection::titleName())) {
				titles << title->text();
			}
			QCOMPARE(titles, (QStringList{QStringLiteral("Next pipe"), QStringLiteral("Next symbol")}));

			auto *form = qobject_cast<QFormLayout *>(panel.layout());
			QVERIFY(form);
			auto rowOf = [form](QWidget *widget) {
				int row = -1;
				QFormLayout::ItemRole role;
				form->getWidgetPosition(widget, &row, &role);
				return row;
			};
			const int unit_row = rowOf(panel.list(PidNextPipeLists::Unit));
			QCOMPARE(unit_row, form->rowCount() - 1);
			QLayoutItem *above = form->itemAt(unit_row - 1, QFormLayout::SpanningRole);
			QVERIFY(above && above->widget());
			const QLabel *title = above->widget()->findChild<QLabel *>(PidSection::titleName());
			QVERIFY(title);
			QCOMPARE(title->text(), QStringLiteral("Next symbol"));
			QVERIFY(above->widget()->toolTip().contains(QStringLiteral("functional unit")));
			for (PidNextPipeLists::Field field : PidNextPipeLists::fields()) {
				if (field != PidNextPipeLists::Unit) {
					QVERIFY(rowOf(panel.list(field)) < unit_row - 1);
				}
			}
			QVERIFY(rowOf(panel.preview()) < rowOf(panel.list(PidNextPipeLists::Fluid)));

				//The words and the order of the page of a pipe, not those of
				//the toolbar: the diameter before the nominal pressure
			const QList<QPair<PidNextPipeLists::Field, QString>> rows {
				{PidNextPipeLists::Fluid, QStringLiteral("Fluid:")},
				{PidNextPipeLists::PipingClass, QStringLiteral("Piping class:")},
				{PidNextPipeLists::Material, QStringLiteral("Material:")},
				{PidNextPipeLists::Nominal, QStringLiteral("Diameter:")},
				{PidNextPipeLists::NominalPressure, QStringLiteral("Nominal pressure:")},
				{PidNextPipeLists::LineKind, QStringLiteral("Kind of line:")},
				{PidNextPipeLists::Unit, QStringLiteral("Functional unit:")}};
			int last_row = -1;
			for (const auto &row : rows) {
				QComboBox *list = panel.list(row.first);
				QVERIFY(rowOf(list) > last_row);
				last_row = rowOf(list);
				const auto *label = qobject_cast<QLabel *>(form->labelForField(list));
				QVERIFY(label);
				QCOMPARE(label->text(), row.second);
			}
		}

			// At the head of the panel, the next pipe as the folio would draw
			// it: the colour of its fluid, the width and the dashes of its
			// kind of line, and the designation the model of the project
			// writes, without a line number; the line alone without a model
		void thePreview()
		{
			PidCodification codes = codification();
			codes.fluids[0].family = QStringLiteral("W");
			codes.fluid_family_colors.insert(QStringLiteral("W"), QColor(Qt::blue));
			m_project.setPidCodification(codes);
			const qreal px_per_mm = PidScale::pxPerMm(&m_project);
			PidNextPipeWidget panel(&m_project);
			PidPipePreview *preview = panel.preview();
			QVERIFY(preview);

				//Nothing set, no model: a main line in black, nothing written
			const PidCodification::LineKindEntry main_line = codes.lineKind(PipeProperties::Main);
			QVERIFY(!preview->look().color.isValid());
			QCOMPARE(preview->look().width, main_line.width * px_per_mm);
			QCOMPARE(preview->look().dashes, PidCodification::dashPattern(main_line.pattern));
			QVERIFY(preview->look().text.isEmpty());
			QCOMPARE(preview->look().text_lines, 0);
			const int bare_height = preview->sizeHint().height();

				//A fluid: its colour. A kind of line: its width, its dashes
			pick(panel.list(PidNextPipeLists::Fluid), QStringLiteral("EB"));
			QCOMPARE(preview->look().color, QColor(Qt::blue));
			pick(panel.list(PidNextPipeLists::LineKind), PipeProperties::Auxiliary);
			const PidCodification::LineKindEntry auxiliary = codes.lineKind(PipeProperties::Auxiliary);
			QVERIFY(auxiliary != main_line);
			QCOMPARE(preview->look().width, auxiliary.width * px_per_mm);
			QCOMPARE(preview->look().dashes, PidCodification::dashPattern(auxiliary.pattern));
			QCOMPARE(preview->sizeHint().height(), bare_height);

				//A model for the designations: what a pipe of the setting
				//writes, in the colour the project gives the designations
			codes.tag_models.insert(PidLineDesignation::modelKey(),
									QStringLiteral("{fluid} {line_number} {size} {piping_class}"));
			codes.colored_designations = true;
			m_project.setPidCodification(codes);
			QCOMPARE(preview->look().text, QStringLiteral("EB DN ?"));
			QCOMPARE(preview->look().text_lines, 1);
			QCOMPARE(preview->look().ink, QColor(Qt::blue));
			const int written_height = preview->sizeHint().height();
			QVERIFY(written_height > bare_height);

			pick(panel.list(PidNextPipeLists::PipingClass), QStringLiteral("A10"));
			pick(panel.list(PidNextPipeLists::Nominal), QStringLiteral("500"));
			QCOMPARE(preview->look().text, QStringLiteral("EB DN 50 A10"));
				//A material named by its outside diameter: the one of its DN
			PidNextPipe::Setting setting = PidNextPipe::of(&m_project);
			setting.piping_class.clear();
			setting.nominal_pressure.clear();
			setting.material = QStringLiteral("PE");
			setting.nominal = PipeDiameter::nominal(100);
			setting.line_kind.clear();
			PidNextPipe::set(&m_project, setting);
			QCOMPARE(preview->look().text, QStringLiteral("EB Ø 110"));
			QCOMPARE(preview->sizeHint().height(), written_height);

				//Drawn: the line in the colour of the fluid, left of the text
			preview->resize(240, preview->sizeHint().height());
			const QImage drawn = preview->grab().toImage();
			bool line_found = false;
			for (int y = 0 ; y < drawn.height() ; ++y) {
				if (drawn.pixelColor(14, y) == QColor(Qt::blue)) line_found = true;
			}
			QVERIFY(line_found);

				//A model of two lines keeps the height of two lines
			codes.tag_models.insert(PidLineDesignation::modelKey(), QStringLiteral("{fluid}\\n{size}"));
			m_project.setPidCodification(codes);
			QCOMPARE(preview->look().text, QStringLiteral("EB\nØ 110"));
			QCOMPARE(preview->look().text_lines, 2);
			QVERIFY(preview->sizeHint().height() > written_height);
		}

			// In the window: the folio shown, out of the Electric profile
		void inTheWindow()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			QVERIFY(editor);
			auto *dock = editor->findChild<DiagramPropertiesEditorDockWidget *>(
						QStringLiteral("diagram_properties_editor_dock_widget"));
			QVERIFY(dock);
			QVERIFY(QetAppTest::diagram());
			QVERIFY(nextPipe(*dock));
			QCOMPARE(nextPipe(*dock)->project(), QetAppTest::diagram()->project());
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(!shown(*dock));
		}

			// QET left for another program, then come back to, while a dialog
			// opened from the panel is up: no project is active meanwhile, and
			// the panel, the parent of the dialog, is not taken away
		void theWindowLeftWithADialogOpen_data()
		{
			QTest::addColumn<int>("profile");
				//The window the system gives the focus to on the way back
			QTest::addColumn<bool>("to_dialog");
			QTest::newRow("Electric, dialog") << int(PidInterfaceProfile::Electric) << true;
			QTest::newRow("Electric, editor") << int(PidInterfaceProfile::Electric) << false;
			QTest::newRow("Pid, dialog") << int(PidInterfaceProfile::Pid) << true;
			QTest::newRow("Pid, editor") << int(PidInterfaceProfile::Pid) << false;
			QTest::newRow("All, dialog") << int(PidInterfaceProfile::All) << true;
		}
		void theWindowLeftWithADialogOpen()
		{
			QFETCH(int, profile);
			QFETCH(bool, to_dialog);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Profile(profile));
			QETDiagramEditor *editor = QetAppTest::editor();
			QVERIFY(editor);
			auto *dock = editor->findChild<DiagramPropertiesEditorDockWidget *>(
						QStringLiteral("diagram_properties_editor_dock_widget"));
			QVERIFY(dock);
			Diagram *folio = QetAppTest::diagram();
			QVERIFY(folio);
			editor->show();
			editor->activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(editor));

			auto *model = new ProjectDBModel(folio->project(), folio->project());
			model->setIdentifier(QStringLiteral("summary"));
			model->setQuery(QStringLiteral("SELECT title FROM project_summary_view"));
			auto *table = new QetGraphicsTableItem();
			table->setModel(model);
			folio->addItem(table);
			folio->clearSelection();
			table->setSelected(true);
			QPointer<PropertiesEditorWidget> panel = shown(*dock);
			QVERIFY(panel);
				//An editor the panel has replaced is still there until then
			QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
			auto *request = panel->findChild<QPushButton *>(QStringLiteral("m_edit_query_pb"));
			QVERIFY(request);

			bool opened = false, panel_kept = false, dialog_kept = false;
			QTimer::singleShot(0, this, [&]() {
				QPointer<QDialog> dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
					//Not qWaitForWindowActive(): a dialog also counts as active
					//while its parent has the focus
				opened = dialog && QTest::qWaitFor([&]() { return QApplication::activeWindow() == dialog; });
				if (!opened) {
					if (dialog) dialog->reject();
					return;
				}
				QWindow *back = to_dialog ? dialog->windowHandle() : editor->windowHandle();
				for (QWindow *window : {static_cast<QWindow *>(nullptr), back}) {
					QWindowSystemInterface::handleFocusWindowChanged<QWindowSystemInterface::SynchronousDelivery>(
								window, Qt::ActiveWindowFocusReason);
					QCoreApplication::processEvents();
				}
				panel_kept = panel;
				dialog_kept = dialog;
				if (dialog) dialog->reject();
			});
			request->click();
			QVERIFY(opened);
			QVERIFY(panel_kept);
			QVERIFY(dialog_kept);
				//Back on the folio: still the panel of the table
			QCOMPARE(shown(*dock), panel.data());

			folio->removeItem(table);
			delete table;
		}
};

QET_APP_TEST_MAIN(tst_pidnextpipewidget)
#include "tst_pidnextpipewidget.moc"

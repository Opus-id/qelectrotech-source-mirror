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
#include "pidnextpipe.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "ui/diagrampropertieseditordockwidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/piddatabar.h"
#include "ui/pidnextpipewidget.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDomDocument>
#include <QLineEdit>
#include <QPointer>
#include <QUndoStack>
#include <QWidget>

// Step 9b-2e: the panel "Next pipe" of the selection properties. Out of the
// Electric profile, the panel shows the seven lists of the next pipe while
// nothing is selected on the folio, and while the tool Pipe, Match or Apply
// runs on it, the selection left as it is; the lists follow the rules of
// the "P&ID data" toolbar, written once (PidNextPipeLists), and both show
// the same setting. The toolbar is hidden by default.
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

				//A PN typed
			QLineEdit *pn = panel.list(PidNextPipeLists::NominalPressure)->lineEdit();
			pn->setText(QStringLiteral("16"));
			emit pn->editingFinished();
			QCOMPARE(PidNextPipe::of(&m_project).nominal_pressure, QStringLiteral("16"));
			QVERIFY(panel.list(PidNextPipeLists::Fluid)->toolTip().contains(QStringLiteral("next pipe")));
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
};

QET_APP_TEST_MAIN(tst_pidnextpipewidget)
#include "tst_pidnextpipewidget.moc"

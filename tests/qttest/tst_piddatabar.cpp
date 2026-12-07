// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagramtoolbarsettings.h"
#include "pidcodification.h"
#include "pidnextpipe.h"
#include "qetproject.h"
#include "ui/piddatabar.h"

#include <QComboBox>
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

	private slots:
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
				//DN 25 to 50; the DN 80 chosen before is kept, said apart
			const QStringList dn = codesOf(bar.list(PidDataBar::Nominal));
			QVERIFY(dn.contains(QStringLiteral("250")) && dn.contains(QStringLiteral("500")));
			QCOMPARE(bar.list(PidDataBar::Nominal)->currentData().toString(), QStringLiteral("800"));
			QCOMPARE(setting.nominal, PipeDiameter::nominal(80));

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

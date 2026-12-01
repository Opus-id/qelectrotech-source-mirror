/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "qetapptest.h"

#include "diagram.h"
#include "pidcodification.h"
#include "qetproject.h"
#include "qetresult.h"
#include "ui/configpage/pidconfigpage.h"

#include <QComboBox>
#include <QDomDocument>
#include <QFile>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>

/**
	The piping classes of a project (step 9f-a): a list of its codification,
	each a code, a name, a material, a nominal pressure and a range of DN,
	any field but the code left empty. Written in the project only when
	there is one, read from and written to a CSV file of codes, kept in a
	.qet, a .qetz and a .qetdb; edited in a tab of the page of the project,
	after the materials, where a class whose material the project has not,
	whose range is upside down or whose bounds are no sizes of its material
	is kept, in orange.
*/
class tst_pipingclass : public QObject
{
	Q_OBJECT

	static PidCodification::PipingClass pipingClass(const QString &code, const QString &name,
													const QString &material = QString(),
													const QString &pn = QString(),
													int dn_min = 0, int dn_max = 0)
	{
		PidCodification::PipingClass piping_class;
		piping_class.code = code;
		piping_class.name = name;
		piping_class.material = material;
		piping_class.nominal_pressure = pn;
		piping_class.dn_min = dn_min;
		piping_class.dn_max = dn_max;
		return piping_class;
	}

		// Two materials by their DN, steel M01 (DN 10 to 50) and stainless
		// steel M02 (DN 15 to 150), and cast iron M03 (DN 60, 80, 100)
		// whose DN 60 is the DN 65 of the others
	static PidCodification materials()
	{
		PidCodification codification;
		PidCodification::Entry steel{QStringLiteral("M01"), QStringLiteral("Steel"), QString()};
		for (int dn : {10, 15, 20, 25, 32, 40, 50}) steel.addSize(0, dn);
		PidCodification::Entry stainless{QStringLiteral("M02"), QStringLiteral("Stainless"), QString()};
		for (int dn : {15, 25, 50, 65, 80, 100, 150}) stainless.addSize(0, dn);
		PidCodification::Entry iron{QStringLiteral("M03"), QStringLiteral("Cast iron"), QString()};
		for (int dn : {60, 80, 100}) iron.addSize(0, dn);
		codification.materials << steel << stainless << iron;
		codification.addEqualNominals(60, 65);
		return codification;
	}

	static PidCodification withClasses()
	{
		PidCodification codification = materials();
		codification.addPipingClass(pipingClass(QStringLiteral("A10"), QStringLiteral("Steel PN 10"),
												QStringLiteral("M01"), QStringLiteral("10"), 10, 50));
		codification.addPipingClass(pipingClass(QStringLiteral("B10"), QStringLiteral("Stainless PN 10"),
												QStringLiteral("M02"), QStringLiteral("10"), 15, 150));
		codification.addPipingClass(pipingClass(QStringLiteral("X00"), QStringLiteral("Nothing else")));
		return codification;
	}

	static QComboBox *materialBox(QTableWidget *table, int row)
	{
		return qobject_cast<QComboBox *>(table->cellWidget(row, 2));
	}

	static bool orange(QTableWidget *table, int row)
	{
		return table->item(row, 0)->background() != QBrush();
	}

	private slots:
			// ---- the data and the files ----

		void theCodificationKeepsTheClasses()
		{
			const PidCodification codification = withClasses();
			QCOMPARE(codification.piping_classes.size(), 3);
			QVERIFY(codification.hasCodes());
			QVERIFY(codification.pipingClass(QStringLiteral("B10")));
			QCOMPARE(codification.pipingClass(QStringLiteral("B10"))->dn_max, 150);
			QVERIFY(!codification.pipingClass(QStringLiteral("C20")));

				// a code said twice, none, a bound below 0: left out; the
				// fields are trimmed
			PidCodification added;
			QVERIFY(!added.addPipingClass(pipingClass(QString(), QStringLiteral("No code"))));
			QVERIFY(!added.addPipingClass(pipingClass(QStringLiteral("N"), QString(), QString(), QString(), -1)));
			QVERIFY(added.addPipingClass(pipingClass(QStringLiteral(" A10 "), QStringLiteral(" Steel "))));
			QVERIFY(!added.addPipingClass(pipingClass(QStringLiteral("A10"), QStringLiteral("Again"))));
			QCOMPARE(added.piping_classes.first().code, QStringLiteral("A10"));
			QCOMPARE(added.piping_classes.first().name, QStringLiteral("Steel"));

				// XML: what is empty is not written
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(codification.toXml(doc));
			QDomElement x00;
			for (QDomElement e = holder.firstChildElement().firstChildElement(QStringLiteral("piping_class"));
				 !e.isNull() ; e = e.nextSiblingElement(QStringLiteral("piping_class"))) {
				if (e.attribute(QStringLiteral("code")) == QLatin1String("X00")) x00 = e;
			}
			QVERIFY(!x00.isNull());
			QCOMPARE(x00.attributes().size(), 2);
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, codification);

				// the codes of a file, the presentation none of them
			const QString codes = codification.codesToCsv();
			QVERIFY(codes.contains(QStringLiteral("piping_class;A10;Steel PN 10;M01;10;10;50\n")));
			QVERIFY(codes.contains(QStringLiteral("piping_class;X00;Nothing else\n")));
			QVERIFY(!codification.presentationToCsv().contains(QStringLiteral("piping_class")));
			QCOMPARE(PidCodification::fromCsv(codes).piping_classes, codification.piping_classes);
		}

		void aFileGivesTheClasses()
		{
				// English and French words, the last fields left out, a
				// material the file has not kept; no code, a code said twice, a
				// DN which cannot be read: lines left out
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(QStringLiteral(
				"kind;code;name;family\n"
				"material;M01;Steel\n"
				"piping_class;A10;Steel PN 10;M01;10;10;50\n"
				"classe;F16;Fonte PN 16;M03;16;;\n"
				"classe_tuyauterie;E16;PEHD PN 16;M04;16\n"
				"classe;X00;Classe sans rien d'autre\n"
				"piping_class;;No code\n"
				"piping_class;A10;Again\n"
				"piping_class;B10;Bad;M02;10;fifteen;150\n"), &skipped);
			QCOMPARE(skipped, 3);
			QCOMPARE(read.piping_classes.size(), 4);
			QCOMPARE(read.piping_classes.at(0), pipingClass(QStringLiteral("A10"), QStringLiteral("Steel PN 10"),
															 QStringLiteral("M01"), QStringLiteral("10"), 10, 50));
			QCOMPARE(read.piping_classes.at(1), pipingClass(QStringLiteral("F16"), QStringLiteral("Fonte PN 16"),
															 QStringLiteral("M03"), QStringLiteral("16")));
			QCOMPARE(read.piping_classes.at(2).material, QStringLiteral("M04"));
			QCOMPARE(read.piping_classes.at(3), pipingClass(QStringLiteral("X00"),
															 QStringLiteral("Classe sans rien d'autre")));
				// a file of classes alone has codes
			QVERIFY(!PidCodification::fromCsv(QStringLiteral("classe;X00;Rien\n")).isEmpty());
		}

		void aFileWithoutClassesKeepsThoseOfTheProject()
		{
			const PidCodification project = withClasses();
			PidCodification fluids_only;
			fluids_only.fluids << PidCodification::Entry{QStringLiteral("W"), QStringLiteral("Water"), QString()};
			QCOMPARE(fluids_only.completedWith(project).piping_classes, project.piping_classes);
				// one which has some says them all
			PidCodification other;
			other.addPipingClass(pipingClass(QStringLiteral("P10"), QStringLiteral("PVC PN 10")));
			QCOMPARE(other.completedWith(project).piping_classes, other.piping_classes);
		}

		void theClassesAreSortedByCode()
		{
			PidCodification codification;
			codification.addPipingClass(pipingClass(QStringLiteral("A10"), QString()));
			codification.addPipingClass(pipingClass(QStringLiteral("A2"), QString()));
			codification.addPipingClass(pipingClass(QStringLiteral("B1"), QString()));
			codification.sortCodes();
			QCOMPARE(codification.piping_classes.at(0).code, QStringLiteral("A2"));
			QCOMPARE(codification.piping_classes.at(1).code, QStringLiteral("A10"));
			QCOMPARE(codification.piping_classes.at(2).code, QStringLiteral("B1"));
		}

		void aProjectWithoutClassesSavesAsBefore()
		{
			QDomDocument doc;
			QVERIFY(PidCodification().toXml(doc).isNull());
			const PidCodification codification = materials();
			QVERIFY(codification.toXml(doc).firstChildElement(QStringLiteral("piping_class")).isNull());
			QVERIFY(!codification.codesToCsv().contains(QStringLiteral("piping_class")));
		}

		void theClassesAreSavedWithTheProject_data()
		{
			QTest::addColumn<QString>("suffix");
			QTest::newRow(".qet") << QStringLiteral(".qet");
			QTest::newRow(".qetz") << QStringLiteral(".qetz");
			QTest::newRow(".qetdb") << QStringLiteral(".qetdb");
		}

		void theClassesAreSavedWithTheProject()
		{
			QFETCH(QString, suffix);
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("classes") + suffix);
			PidCodification codification = withClasses();
				// a class whose material the project has not is kept
			codification.addPipingClass(pipingClass(QStringLiteral("E16"), QStringLiteral("PE PN 16"),
													QStringLiteral("M04"), QStringLiteral("16")));
			{
				QETProject project;
				project.addNewDiagram();
				project.setPidCodification(codification);
				project.setFilePath(path);
				QVERIFY(project.write().isOk());
			}
			QETProject back(path);
			QCOMPARE(back.pidCodification().piping_classes, codification.piping_classes);
		}

			// ---- what is wrong with a class ----

		void aClassSaysWhatIsWrong()
		{
			using Fault = PidCodification::ClassFault;
			const PidCodification codification = materials();
			QVERIFY(codification.faultsOf(pipingClass(QStringLiteral("A10"), QString(), QStringLiteral("M01"),
													  QString(), 10, 50)).isEmpty());
				// a class with a code alone, or without material: nothing to say
			QVERIFY(codification.faultsOf(pipingClass(QStringLiteral("X00"), QString())).isEmpty());
			QVERIFY(codification.faultsOf(pipingClass(QStringLiteral("X"), QString(), QString(),
													  QString(), 7, 3000)).size() == 0);
			QCOMPARE(codification.faultsOf(pipingClass(QStringLiteral("E16"), QString(), QStringLiteral("M04"),
													   QString(), 20, 200)),
					 QList<Fault>{Fault::UnknownMaterial});
			QCOMPARE(codification.faultsOf(pipingClass(QStringLiteral("A"), QString(), QStringLiteral("M01"),
													   QString(), 50, 10)),
					 QList<Fault>{Fault::MinAboveMax});
			QCOMPARE(codification.faultsOf(pipingClass(QStringLiteral("A"), QString(), QStringLiteral("M01"),
													   QString(), 12, 65)),
					 (QList<Fault>{Fault::MinNotASize, Fault::MaxNotASize}));
				// DN said equal are the same: DN 65 of a line of cast iron
			QVERIFY(codification.faultsOf(pipingClass(QStringLiteral("F"), QString(), QStringLiteral("M03"),
													  QString(), 65, 100)).isEmpty());
				// a material without sizes: no bound is checked
			PidCodification bare = materials();
			bare.materials << PidCodification::Entry{QStringLiteral("M09"), QStringLiteral("Bare"), QString()};
			QVERIFY(bare.faultsOf(pipingClass(QStringLiteral("Z"), QString(), QStringLiteral("M09"),
											  QString(), 7, 9)).isEmpty());
		}

			// ---- the page of the project ----

		void thePageHasATabAfterTheMaterials()
		{
			QETProject project;
			PidConfigPage page(&project);
			auto *tabs = page.findChild<QTabWidget *>(QStringLiteral("code_lists"));
			QVERIFY(tabs);
			QCOMPARE(tabs->indexOf(page.pipingClassTable()), 2);
			QCOMPARE(tabs->tabText(2), QStringLiteral("Piping classes"));
				// the buttons under the codes act on the tab shown
			tabs->setCurrentWidget(page.pipingClassTable());
			page.findChild<QPushButton *>(QStringLiteral("add_entry"))->click();
			QCOMPARE(page.pipingClassTable()->rowCount(), 1);
			QCOMPARE(page.codeTable(PidCodification::List::Fluids)->rowCount(), 0);
			page.pipingClassTable()->selectRow(0);
			page.findChild<QPushButton *>(QStringLiteral("remove_entry"))->click();
			QCOMPARE(page.pipingClassTable()->rowCount(), 0);
				// the tabs after it still add to their own list
			tabs->setCurrentIndex(3);
			page.findChild<QPushButton *>(QStringLiteral("add_entry"))->click();
			QCOMPARE(page.codeTable(PidCodification::List::Units)->rowCount(), 1);
		}

		void thePageShowsAndEditsTheClasses()
		{
			QETProject project;
			project.setPidCodification(withClasses());
			PidConfigPage page(&project);
			QTableWidget *table = page.pipingClassTable();
			QVERIFY(table);
			QCOMPARE(table->rowCount(), 3);
			QCOMPARE(table->item(0, 0)->text(), QStringLiteral("A10"));
			QCOMPARE(materialBox(table, 0)->currentData().toString(), QStringLiteral("M01"));
			QCOMPARE(materialBox(table, 2)->currentData().toString(), QString());
			QCOMPARE(table->item(1, 5)->text(), QStringLiteral("150"));
			QCOMPARE(table->item(2, 4)->text(), QString());
			for (int row = 0 ; row < 3 ; ++row) QVERIFY(!orange(table, row));

				// a line added: its code, its material from the list, its bounds
			page.addPipingClass();
			QCOMPARE(table->rowCount(), 4);
			QVERIFY(!orange(table, 3));
			table->item(3, 0)->setText(QStringLiteral("F16"));
			table->item(3, 1)->setText(QStringLiteral("Cast iron PN 16"));
			QComboBox *material = materialBox(table, 3);
			QVERIFY(material);
			const int iron = material->findData(QStringLiteral("M03"));
			QVERIFY(iron > 0);
			material->setCurrentIndex(iron);
			emit material->activated(iron);
			table->item(3, 3)->setText(QStringLiteral("16"));
			table->item(3, 4)->setText(QStringLiteral("DN 60"));
			QVERIFY(!orange(table, 3));

				// a bound upside down, no size, a code said twice, a bound not read
			table->item(3, 5)->setText(QStringLiteral("50"));
			QVERIFY(orange(table, 3));
			QVERIFY(table->item(3, 0)->toolTip().contains(QStringLiteral("kept")));
			table->item(3, 5)->setText(QString());
			QVERIFY(!orange(table, 3));
			page.addPipingClass(pipingClass(QStringLiteral("A10"), QStringLiteral("Twice")));
			QVERIFY(orange(table, 4));
			QVERIFY(table->item(4, 0)->toolTip().contains(QStringLiteral("left out")));
			table->item(4, 0)->setText(QStringLiteral("C20"));
			QVERIFY(!orange(table, 4));
			table->item(4, 4)->setText(QStringLiteral("twenty"));
			QVERIFY(orange(table, 4));
			table->clearSelection();
			table->selectRow(4);
			page.removeSelectedPipingClasses();
			QCOMPARE(table->rowCount(), 4);

			page.applyProjectConf();
			const QList<PidCodification::PipingClass> classes = project.pidCodification().piping_classes;
			QCOMPARE(classes.size(), 4);
				// in the order of their codes
			QCOMPARE(classes.at(2), pipingClass(QStringLiteral("F16"), QStringLiteral("Cast iron PN 16"),
												 QStringLiteral("M03"), QStringLiteral("16"), 60, 0));
			QCOMPARE(classes.at(3).code, QStringLiteral("X00"));
				// one undo step
			project.undoStack()->undo();
			QCOMPARE(project.pidCodification().piping_classes.size(), 3);
		}

		void aMaterialRemovedLeavesItsClassesInOrange()
		{
			QETProject project;
			project.setPidCodification(withClasses());
			PidConfigPage page(&project);
			QTableWidget *classes = page.pipingClassTable();
			QTableWidget *materials = page.codeTable(PidCodification::List::Materials);
			auto *tabs = page.findChild<QTabWidget *>(QStringLiteral("code_lists"));
			tabs->setCurrentIndex(1);
			int steel = -1;
			for (int row = 0 ; row < materials->rowCount() ; ++row) {
				if (materials->item(row, 0)->text() == QLatin1String("M01")) steel = row;
			}
			QVERIFY(steel >= 0);
			materials->clearSelection();
			materials->selectRow(steel);
			page.removeSelectedEntries();
			QCOMPARE(materials->rowCount(), 2);
				// the class keeps its material, said not in the project
			QVERIFY(orange(classes, 0));
			QCOMPARE(materialBox(classes, 0)->currentData().toString(), QStringLiteral("M01"));
			QVERIFY(materialBox(classes, 0)->currentText().contains(QStringLiteral("M01")));
			QVERIFY(!orange(classes, 1));
			page.applyProjectConf();
			QCOMPARE(project.pidCodification().pipingClass(QStringLiteral("A10"))->material,
					 QStringLiteral("M01"));
		}

		void thePageImportsTheClasses()
		{
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("classes.csv"));
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("\xEF\xBB\xBFkind;code;name;family\n"
					   "material;M01;Acier\n"
					   "classe;A10;Acier galvanisé PN 10;M01;10;10;50\n"
					   "classe;X00;Classe sans rien d'autre\n");
			file.close();

			QETProject project;
			PidConfigPage page(&project);
			QVERIFY(page.importCsv(path));
			QCOMPARE(page.pipingClassTable()->rowCount(), 2);
			QVERIFY(page.codeMessage().contains(QStringLiteral("2 piping class")));
			page.applyProjectConf();
			QCOMPARE(project.pidCodification().pipingClass(QStringLiteral("A10"))->name,
					 QStringLiteral("Acier galvanisé PN 10"));
				// and exports them
			const QString out = dir.filePath(QStringLiteral("out.csv"));
			QVERIFY(page.exportCsv(out));
			QFile written(out);
			QVERIFY(written.open(QIODevice::ReadOnly));
			QVERIFY(QString::fromUtf8(written.readAll())
					.contains(QStringLiteral("piping_class;A10;Acier galvanisé PN 10;M01;10;10;50")));
		}
};

QET_APP_TEST_MAIN(tst_pipingclass)
#include "tst_pipingclass.moc"

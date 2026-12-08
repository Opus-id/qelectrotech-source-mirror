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
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidsizecorrections.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "qetresult.h"
#include "ui/configpage/pidconfigpage.h"
#include "ui/pipepropertieswidget.h"

#include <QComboBox>
#include <QDomDocument>
#include <QFile>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QUndoCommand>
#include <QUndoStack>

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

		// ---- a line drawn (step 9f-b) ----

		// A symbol whose pipe nozzles are N1 (west) and N2 (east), of the
		// attributes @p extra: a tank, a valve, a spec break
	static ElementsLocation addSymbol(QETProject &project, const QString &file,
									  const QString &uuid, const QString &extra = QString())
	{
		project.embeddedElementCollection()->createDir(
					QStringLiteral("import"), QStringLiteral("classes"), NamesList());
		QDomDocument doc;
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %2"
			"width=\"60\" height=\"40\" hotspot_x=\"30\" hotspot_y=\"20\">"
			"<uuid uuid=\"%1\"/>"
			"<names><name lang=\"en\">S</name></names>"
			"<description>"
			"<line x1=\"-20\" y1=\"0\" x2=\"20\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" antialias=\"false\" "
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\"/>"
			"<terminal uuid=\"{7d000000-0000-0000-0000-000000000001}\" name=\"N1\" x=\"-20\" y=\"0\" "
			"orientation=\"w\" type=\"Generic\" medium=\"pipe\" pid_connection=\"plain_end\"/>"
			"<terminal uuid=\"{7d000000-0000-0000-0000-000000000002}\" name=\"N2\" x=\"20\" y=\"0\" "
			"orientation=\"e\" type=\"Generic\" medium=\"pipe\" pid_connection=\"plain_end\"/>"
			"</description></definition>").arg(uuid, extra));
		project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/classes"), file, doc.documentElement());
		return ElementsLocation(QStringLiteral("embed://import/classes/") + file, &project);
	}

	static Element *place(Diagram *folio, const ElementsLocation &location, qreal x)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		folio->addItem(element);
		element->setPos(x, 200);
		return element;
	}

	static Terminal *terminal(const Element *element, const QString &name)
	{
		for (Terminal *t : element->terminals()) {
			if (t->baseName() == name) return t;
		}
		return nullptr;
	}

	static Conductor *connect(Diagram *folio, const Element *a, const Element *b)
	{
		auto *pipe = new Conductor(terminal(a, QStringLiteral("N2")), terminal(b, QStringLiteral("N1")));
		folio->addItem(pipe);
		return pipe;
	}

	static void give(Conductor *pipe, const QString &material, int dn, const QString &piping_class,
					 const QString &pn = QString())
	{
		ConductorProperties properties = pipe->properties();
		properties.m_pipe.material = material;
		properties.m_pipe.nominal = dn ? PipeDiameter::nominal(dn) : PipeDiameter();
		properties.m_pipe.outside = PipeDiameter();
		properties.m_pipe.piping_class = piping_class;
		properties.m_pipe.nominal_pressure = pn;
		pipe->setProperties(properties);
	}

	static PipeProperties data(const Conductor *pipe) { return pipe->properties().m_pipe; }

		// The classes of withClasses(), and C25 in stainless steel PN 16 from
		// DN 25 to 80
	static PidCodification lineCodification()
	{
		PidCodification codification = withClasses();
		codification.addPipingClass(pipingClass(QStringLiteral("C25"), QStringLiteral("Stainless PN 16"),
												QStringLiteral("M02"), QStringLiteral("16"), 25, 80));
		return codification;
	}

		// A line: tank, p1, valve, p2, spec break, p3, tank; p1 and p2 in
		// stainless steel DN 25 PN 16 without class, p3 in stainless steel
		// DN 25 PN 10 of the class "P3" the project has not (the same DN:
		// no diamond on the spec break)
	struct Line {
		QETProject project;
		Diagram *folio = nullptr;
		Conductor *p1 = nullptr, *p2 = nullptr, *p3 = nullptr;
		bool make()
		{
			project.setPidCodification(lineCodification());
			folio = project.addNewDiagram();
			const ElementsLocation tank = addSymbol(project, QStringLiteral("tank.elmt"),
													QStringLiteral("{7d111111-1111-1111-1111-111111111111}"));
			Element *left = place(folio, tank, 0);
			Element *valve = place(folio, addSymbol(project, QStringLiteral("valve.elmt"),
													QStringLiteral("{7d333333-3333-3333-3333-333333333333}"),
													QStringLiteral("pid_inline=\"true\" ")), 200);
			Element *spec_break = place(folio, addSymbol(
						project, QStringLiteral("specbreak.elmt"),
						QStringLiteral("{7d777777-7777-7777-7777-777777777777}"),
						QStringLiteral("pid_inline=\"true\" pid_family=\"pipe\" pid_role=\"spec_break\" ")), 400);
			Element *right = place(folio, tank, 600);
			if (!left || !valve || !spec_break || !right || !spec_break->isSpecBreak()) return false;
			p1 = connect(folio, left, valve);
			p2 = connect(folio, valve, spec_break);
			p3 = connect(folio, spec_break, right);
			give(p1, QStringLiteral("M02"), 25, QString(), QStringLiteral("16"));
			give(p2, QStringLiteral("M02"), 25, QString(), QStringLiteral("16"));
			give(p3, QStringLiteral("M02"), 25, QStringLiteral("P3"), QStringLiteral("10"));
			return true;
		}
	};

		// The class picked in the list of the panel, as a user does
	static void pick(QComboBox *list, const QString &code)
	{
		const int index = list->findData(code);
		QVERIFY2(index >= 0, qPrintable(code));
		list->setCurrentIndex(index);
		emit list->activated(index);
	}

	static void type(QLineEdit *edit, const QString &text)
	{
		edit->setText(text);
		edit->setModified(true);
		emit edit->editingFinished();
	}

	static QStringList texts(const QList<PidSizeCorrections::Proposal> &found)
	{
		QStringList list;
		for (const PidSizeCorrections::Proposal &proposal : found) {
			list << proposal.text;
		}
		return list;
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

			// ---- a class given to a line (step 9f-b) ----

			// The range of a class, the sizes it keeps, what a pipe goes
			// against: its material, its PN (texts, trimmed), its DN out of
			// the range, a field left empty; nothing for a class the project
			// has not, nor for no class
		void aPipeIsComparedWithItsClass()
		{
			const PidCodification codes = lineCodification();
			const PidCodification::PipingClass &c25 = *codes.pipingClass(QStringLiteral("C25"));
			QVERIFY(codes.inRange(c25, 25) && codes.inRange(c25, 65) && codes.inRange(c25, 80));
			QVERIFY(!codes.inRange(c25, 15) && !codes.inRange(c25, 100));
			QVERIFY(codes.inRange(*codes.pipingClass(QStringLiteral("X00")), 1000));
				// DN 60 and 65 said equal: a bound DN 65 takes DN 60
			QVERIFY(codes.inRange(pipingClass(QStringLiteral("I"), QString(), QString(), QString(), 65, 100), 60));
			QCOMPARE(PidCodification::rangeText(c25), QStringLiteral("DN 25 to 80"));
			QCOMPARE(PidCodification::rangeText(pipingClass(QStringLiteral("I"), QString(), QString(), QString(), 65)),
					 QStringLiteral("DN 65 or more"));
			QCOMPARE(PidCodification::rangeText(pipingClass(QStringLiteral("I"), QString(), QString(), QString(), 0, 50)),
					 QStringLiteral("up to DN 50"));
			QVERIFY(PidCodification::rangeText(*codes.pipingClass(QStringLiteral("X00"))).isEmpty());

			QList<PipeDiameter> stainless;
			codes.pipeSizes(QStringLiteral("M02"), &stainless);
			QCOMPARE(codes.classSizes(stainless, QStringLiteral("C25"), QStringLiteral("M02")),
					 (QList<PipeDiameter>{PipeDiameter::nominal(25), PipeDiameter::nominal(50),
										  PipeDiameter::nominal(65), PipeDiameter::nominal(80)}));
				// no range, a class the project has not, none in the range: all
			QCOMPARE(codes.classSizes(stainless, QStringLiteral("X00"), QStringLiteral("M02")), stainless);
			QCOMPARE(codes.classSizes(stainless, QStringLiteral("Z9"), QStringLiteral("M02")), stainless);
			QList<PipeDiameter> steel;
			codes.pipeSizes(QStringLiteral("M01"), &steel);
			QCOMPARE(codes.classSizes(steel, QStringLiteral("C25"), QStringLiteral("M01")).size(), 4);
			QCOMPARE(codes.classSizes({PipeDiameter::nominal(150)}, QStringLiteral("C25"), QStringLiteral("M02")),
					 QList<PipeDiameter>{PipeDiameter::nominal(150)});

			PipeProperties p;
			p.piping_class = QStringLiteral("A10");
			p.material = QStringLiteral("M01");
			p.nominal_pressure = QStringLiteral("10");
			p.nominal = PipeDiameter::nominal(25);
			QVERIFY(codes.classNotes(p).isEmpty());
			QVERIFY(!codes.differsFromClass(p));
			p.nominal_pressure = QStringLiteral(" 10 ");
			QVERIFY(codes.classNotes(p).isEmpty());

			p.material = QStringLiteral("M02");
			QCOMPARE(codes.classNotes(p),
					 QStringList{QStringLiteral("The material M02 is not that of the class A10 – Steel PN 10 (M01).")});
			QVERIFY(codes.differsFromClass(p));
			p.material.clear();
			QCOMPARE(codes.classNotes(p),
					 QStringList{QStringLiteral("No material: the class A10 – Steel PN 10 says M01.")});
			p.material = QStringLiteral("M01");
			p.nominal_pressure = QStringLiteral("16");
			QCOMPARE(codes.classNotes(p),
					 QStringList{QStringLiteral("PN 16 is not that of the class A10 – Steel PN 10 (PN 10).")});
			p.nominal_pressure.clear();
			QCOMPARE(codes.classNotes(p),
					 QStringList{QStringLiteral("No nominal pressure: the class A10 – Steel PN 10 says PN 10.")});
			p.nominal_pressure = QStringLiteral("10");
			p.nominal = PipeDiameter::nominal(80);
			QCOMPARE(codes.classNotes(p).size(), 1);
			QVERIFY2(codes.classNotes(p).first().contains(QStringLiteral("is not a size of the class A10")),
					 qPrintable(codes.classNotes(p).first()));
			QVERIFY(codes.classNotes(p).first().contains(QStringLiteral("(DN 10 to 50)")));
				// a size alone is not put right by the class
			QVERIFY(!codes.differsFromClass(p));
				// no size: nothing said of it
			p.nominal = PipeDiameter();
			QVERIFY(codes.classNotes(p).isEmpty());

				// a class the project has not, none, a class which says nothing
			for (const QString &code : {QStringLiteral("Z9"), QString(), QStringLiteral("X00")}) {
				p.piping_class = code;
				p.material = QStringLiteral("M03");
				p.nominal = PipeDiameter::nominal(100);
				QVERIFY2(codes.classNotes(p).isEmpty(), qPrintable(code));
				QVERIFY(!codes.differsFromClass(p));
			}

				// what a class gives: its code, its PN, its material; what it
				// leaves empty, nothing
			PipeProperties q;
			q.material = QStringLiteral("M02");
			q.nominal = PipeDiameter::nominal(25);
			q.nominal_pressure = QStringLiteral("16");
			codes.giveClass(q, *codes.pipingClass(QStringLiteral("A10")));
			QCOMPARE(q.piping_class, QStringLiteral("A10"));
			QCOMPARE(q.material, QStringLiteral("M01"));
			QCOMPARE(q.nominal_pressure, QStringLiteral("10"));
			QCOMPARE(q.nominal, PipeDiameter::nominal(25));
			codes.giveClass(q, *codes.pipingClass(QStringLiteral("X00")));
			QCOMPARE(q.piping_class, QStringLiteral("X00"));
			QCOMPARE(q.material, QStringLiteral("M01"));
			QCOMPARE(q.nominal_pressure, QStringLiteral("10"));
		}

			// The class chosen in the panel, before the material: the whole
			// spec of the line takes its code, its material and its PN, up to
			// the spec break, in one step; the DN stays
		void aClassGivesTheLineItsMaterialAndItsPressure()
		{
			Line l;
			QVERIFY(l.make());
			PipePropertiesWidget page({l.p1});
			auto *list = page.findChild<QComboBox *>(QStringLiteral("piping_class"));
			auto *material = page.findChild<QComboBox *>(QStringLiteral("material"));
			QVERIFY(list && material);
			auto *form = qobject_cast<QFormLayout *>(page.layout());
			int class_row = -1, material_row = -1;
			QFormLayout::ItemRole role;
			form->getWidgetPosition(list, &class_row, &role);
			form->getWidgetPosition(material, &material_row, &role);
			QVERIFY(class_row >= 0 && class_row < material_row);
				// "(None)", then the classes of the project
			QCOMPARE(list->count(), 5);
			QCOMPARE(list->itemText(list->findData(QStringLiteral("A10"))), QStringLiteral("A10 – Steel PN 10"));
			QVERIFY(!list->toolTip().isEmpty());

			QUndoStack &stack = l.folio->undoStack();
			const int steps = stack.count();
			pick(list, QStringLiteral("A10"));
			QCOMPARE(stack.count(), steps + 1);
			for (Conductor *pipe : {l.p1, l.p2}) {
				QCOMPARE(data(pipe).piping_class, QStringLiteral("A10"));
				QCOMPARE(data(pipe).material, QStringLiteral("M01"));
				QCOMPARE(data(pipe).nominal_pressure, QStringLiteral("10"));
				QCOMPARE(data(pipe).nominal, PipeDiameter::nominal(25));
				QVERIFY(pipe->classNotes().isEmpty());
			}
				// beyond the spec break: nothing
			QCOMPARE(data(l.p3).piping_class, QStringLiteral("P3"));
			QCOMPARE(data(l.p3).material, QStringLiteral("M02"));
			QCOMPARE(data(l.p3).nominal_pressure, QStringLiteral("10"));
			QCOMPARE(list->lineEdit()->text(), QStringLiteral("A10 – Steel PN 10"));
			QCOMPARE(material->lineEdit()->text(), QStringLiteral("M01 – Steel"));
			QVERIFY2(page.diameterMessage().contains(QStringLiteral("1 other pipe line(s)")),
					 qPrintable(page.diameterMessage()));

				// one step undoes it all
			stack.undo();
			for (Conductor *pipe : {l.p1, l.p2}) {
				QVERIFY(data(pipe).piping_class.isEmpty());
				QCOMPARE(data(pipe).material, QStringLiteral("M02"));
				QCOMPARE(data(pipe).nominal_pressure, QStringLiteral("16"));
			}

				// a class which says nothing else: the class alone
			pick(list, QStringLiteral("X00"));
			QCOMPARE(data(l.p2).piping_class, QStringLiteral("X00"));
			QCOMPARE(data(l.p2).material, QStringLiteral("M02"));
			QCOMPARE(data(l.p2).nominal_pressure, QStringLiteral("16"));

				// free text, a class the project has not: the class alone, said
				// in the list
			type(list->lineEdit(), QStringLiteral("Z9"));
			QCOMPARE(data(l.p2).piping_class, QStringLiteral("Z9"));
			QCOMPARE(data(l.p2).material, QStringLiteral("M02"));
			QVERIFY(l.p1->classNotes().isEmpty());
			QCOMPARE(list->lineEdit()->text(), QStringLiteral("Z9 (not in the project)"));
			QCOMPARE(list->count(), 6);
				// "(None)": no class, the material and the PN stay
			pick(list, QString());
			QVERIFY(data(l.p1).piping_class.isEmpty());
			QCOMPARE(data(l.p1).material, QStringLiteral("M02"));
			QCOMPARE(list->count(), 5);

				// from the other side of the spec break, that side only, the
				// class the project has not said so
			PipePropertiesWidget other_side({l.p3});
			auto *other_list = other_side.findChild<QComboBox *>(QStringLiteral("piping_class"));
			QCOMPARE(other_list->lineEdit()->text(), QStringLiteral("P3 (not in the project)"));
			pick(other_list, QStringLiteral("A10"));
			QCOMPARE(data(l.p3).material, QStringLiteral("M01"));
			QCOMPARE(data(l.p3).nominal, PipeDiameter::nominal(25));
			QVERIFY(data(l.p2).piping_class.isEmpty());
		}

			// A class changed in the settings changes no pipe: the pipes say
			// it in orange, and the class chosen again in the list puts them
			// right; Correct offers it too, in one step
		void theClassIsGivenAgain()
		{
			Line l;
			QVERIFY(l.make());
			PipePropertiesWidget page({l.p1});
			auto *list = page.findChild<QComboBox *>(QStringLiteral("piping_class"));
			pick(list, QStringLiteral("A10"));
			QCOMPARE(data(l.p1).nominal_pressure, QStringLiteral("10"));

			PidCodification codification = l.project.pidCodification();
			codification.piping_classes[0].nominal_pressure = QStringLiteral("16");
			l.project.setPidCodification(codification);
			QCOMPARE(data(l.p1).nominal_pressure, QStringLiteral("10"));
			QCOMPARE(l.p1->classNotes(),
					 QStringList{QStringLiteral("PN 10 is not that of the class A10 – Steel PN 10 (PN 16).")});
			QVERIFY(page.diameterMessage().contains(QStringLiteral("PN 10 is not that of the class")));
				// the same class picked again
			pick(list, QStringLiteral("A10"));
			for (Conductor *pipe : {l.p1, l.p2}) {
				QCOMPARE(data(pipe).nominal_pressure, QStringLiteral("16"));
				QVERIFY(pipe->classNotes().isEmpty());
			}
			QVERIFY(!page.diameterMessage().contains(QStringLiteral("is not that of the class")));

				// a material from elsewhere (pasted): Correct > Apply the class
				// again; the panel no longer changes it (step 9f-c)
			give(l.p1, QStringLiteral("M02"), 25, QStringLiteral("A10"), QStringLiteral("16"));
			give(l.p2, QStringLiteral("M02"), 25, QStringLiteral("A10"), QStringLiteral("16"));
			QCOMPARE(data(l.p2).material, QStringLiteral("M02"));
			QCOMPARE(l.p2->classNotes().size(), 1);
			const QList<PidSizeCorrections::Proposal> found =
					PidSizeCorrections::proposals(l.p2, QPointF(300, 200));
			QCOMPARE(texts(found), QStringList{QStringLiteral("Apply the class A10 again")});
			QUndoStack &stack = l.folio->undoStack();
			const int steps = stack.count();
			QString said;
			QUndoCommand *undo = PidSizeCorrections::apply(found.first(), nullptr, &said,
														   [](const QString &, const QStringList &) { return 0; });
			QVERIFY(undo);
			QCOMPARE(undo->text(), QStringLiteral("Apply the class A10 again"));
			stack.push(undo);
			QCOMPARE(stack.count(), steps + 1);
			for (Conductor *pipe : {l.p1, l.p2}) {
				QCOMPARE(data(pipe).material, QStringLiteral("M01"));
				QVERIFY(pipe->classNotes().isEmpty());
			}
				// what it did, not what was wrong before
			QVERIFY2(!said.contains(QStringLiteral("is not that of the class")), qPrintable(said));
			QVERIFY(PidSizeCorrections::proposals(l.p2, QPointF(300, 200)).isEmpty());
			stack.undo();
			QCOMPARE(data(l.p1).material, QStringLiteral("M02"));
		}

			// ---- the material and the PN greyed by the class (step 9f-c) ----

			// A pipe whose class of the project gives its material and its PN
			// shows them greyed, the tool tip naming the class; one which goes
			// against its class (pasted, its class changed in the settings)
			// shows its own value, greyed, in orange. Editable without class,
			// with a class the project has not, or one which says nothing.
		void theClassGreysTheMaterialAndThePressure()
		{
			Line l;
			QVERIFY(l.make());
			PipePropertiesWidget page({l.p1});
			auto *list = page.findChild<QComboBox *>(QStringLiteral("piping_class"));
			auto *material = page.findChild<QComboBox *>(QStringLiteral("material"));
			auto *pressure = page.findChild<QLineEdit *>(QStringLiteral("nominal_pressure"));
			QVERIFY(list && material && pressure);
			const QString own_tip = material->toolTip();
			auto orange = [](const QLineEdit *edit) {
				return edit->palette().color(QPalette::Disabled, QPalette::Text) == QColor(0xc0, 0x50, 0x00);
			};
			QVERIFY(material->isEnabled() && pressure->isEnabled());

			pick(list, QStringLiteral("A10"));
			QVERIFY(!material->isEnabled());
			QVERIFY(!pressure->isEnabled());
			QCOMPARE(material->lineEdit()->text(), QStringLiteral("M01 – Steel"));
			QCOMPARE(pressure->text(), QStringLiteral("10"));
			QVERIFY2(material->toolTip().contains(QStringLiteral("A10")), qPrintable(material->toolTip()));
			QVERIFY(pressure->toolTip().contains(QStringLiteral("A10")));
			QVERIFY(!orange(material->lineEdit()) && !orange(pressure));
				// the other fields stay
			QVERIFY(list->isEnabled());
			QVERIFY(page.findChild<QComboBox *>(QStringLiteral("diameter_list"))->isEnabled());

				// against its class: its own value, in orange
			give(l.p1, QStringLiteral("M02"), 25, QStringLiteral("A10"), QStringLiteral("10"));
			page.updateUi();
			QCOMPARE(material->lineEdit()->text(), QStringLiteral("M02 – Stainless"));
			QVERIFY(!material->isEnabled());
			QVERIFY(orange(material->lineEdit()));
			QVERIFY(!orange(pressure));
			QVERIFY2(material->toolTip().contains(QStringLiteral("again")), qPrintable(material->toolTip()));

				// a class which says nothing, none, a class the project has
				// not: editable, as before
			pick(list, QStringLiteral("X00"));
			QVERIFY(material->isEnabled() && pressure->isEnabled());
			QVERIFY(!orange(material->lineEdit()));
			QCOMPARE(material->toolTip(), own_tip);
			pick(list, QString());
			QVERIFY(material->isEnabled() && pressure->isEnabled());
			type(list->lineEdit(), QStringLiteral("Z9"));
			QVERIFY(material->isEnabled() && pressure->isEnabled());
			type(material->lineEdit(), QStringLiteral("M01"));
			QCOMPARE(data(l.p1).material, QStringLiteral("M01"));
		}

			// Questionnaire of 08/12/2026: a material or a PN given to several
			// pipes at once, those whose class gives it keep it, the others
			// change, it is said; no contradiction made. One step.
		void aMixedSelectionKeepsTheClass()
		{
			Line l;
			QVERIFY(l.make());
			give(l.p3, QStringLiteral("M02"), 25, QStringLiteral("B10"), QStringLiteral("10"));
			PipePropertiesWidget page({l.p1, l.p3});
			auto *material = page.findChild<QComboBox *>(QStringLiteral("material"));
			auto *pressure = page.findChild<QLineEdit *>(QStringLiteral("nominal_pressure"));
			QVERIFY(material->isEnabled() && pressure->isEnabled());
			QUndoStack &stack = l.folio->undoStack();
			const int steps = stack.count();

			type(material->lineEdit(), QStringLiteral("M01"));
			QCOMPARE(data(l.p1).material, QStringLiteral("M01"));
			QCOMPARE(data(l.p2).material, QStringLiteral("M01"));
			QCOMPARE(data(l.p3).material, QStringLiteral("M02"));
			QVERIFY(l.p3->classNotes().isEmpty());
			QCOMPARE(stack.count(), steps + 1);
			QVERIFY2(page.diameterMessage().contains(
						 QStringLiteral("1 pipe line(s) keep the material of their piping class.")),
					 qPrintable(page.diameterMessage()));

			type(pressure, QStringLiteral("25"));
			QCOMPARE(data(l.p1).nominal_pressure, QStringLiteral("25"));
			QCOMPARE(data(l.p2).nominal_pressure, QStringLiteral("25"));
			QCOMPARE(data(l.p3).nominal_pressure, QStringLiteral("10"));
			QVERIFY(l.p3->classNotes().isEmpty());
			QVERIFY2(page.diameterMessage().contains(
						 QStringLiteral("1 pipe line(s) keep the nominal pressure of their piping class.")),
					 qPrintable(page.diameterMessage()));

				// all of them with such a class: greyed
			PipePropertiesWidget classed({l.p3});
			QVERIFY(!classed.findChild<QComboBox *>(QStringLiteral("material"))->isEnabled());
				// given from elsewhere (the toolbar, Apply): nothing changes
			auto *undo = new QUndoCommand();
			QVERIFY(!classed.giveMaterialIn(QStringLiteral("M01"), undo));
			QVERIFY(!classed.givePressureIn(QStringLiteral("40"), undo));
			delete undo;
			QCOMPARE(data(l.p3).material, QStringLiteral("M02"));
			QCOMPARE(data(l.p3).nominal_pressure, QStringLiteral("10"));
			QVERIFY(classed.lastNote().contains(QStringLiteral("keep the nominal pressure")));
		}

			// The section Line of a spec break: what it breaks by nature goes
			// before the class, as before; once it is no longer one, the class
		void aSpecBreakGoesFirst()
		{
			Line l;
			QVERIFY(l.make());
			give(l.p1, QStringLiteral("M01"), 25, QStringLiteral("A10"), QStringLiteral("10"));
			PipePropertiesWidget page({l.p1}, PipePropertiesWidget::Fields::Line);
			auto *material = page.findChild<QComboBox *>(QStringLiteral("material"));
			QVERIFY(!material->isEnabled());
			page.setFixed(PipePropertiesWidget::LineField::Material, []() { return QStringLiteral("M01 | M02"); },
						  QStringLiteral("Either side"));
			QCOMPARE(material->lineEdit()->text(), QStringLiteral("M01 | M02"));
			QCOMPARE(material->toolTip(), QStringLiteral("Either side"));
			page.setFixed(PipePropertiesWidget::LineField::Material, nullptr);
			QVERIFY(!material->isEnabled());
			QVERIFY(material->toolTip().contains(QStringLiteral("A10")));
			QCOMPARE(material->lineEdit()->text(), QStringLiteral("M01 – Steel"));
		}

			// The sizes offered are those of the range of the class; a size
			// typed out of it takes the nearest one of the range, said; a pipe
			// out of the range is marked, Correct offers the sizes of the range
			// which frame it
		void theSizesAreThoseOfTheRangeOfTheClass()
		{
			Line l;
			QVERIFY(l.make());
			give(l.p1, QStringLiteral("M02"), 25, QStringLiteral("C25"), QStringLiteral("16"));
			give(l.p2, QStringLiteral("M02"), 25, QStringLiteral("C25"), QStringLiteral("16"));
			PipePropertiesWidget page({l.p1});
			auto *sizes = page.findChild<QComboBox *>(QStringLiteral("diameter_list"));
			QVERIFY(sizes);
				// "nothing", then DN 25 to 80
			QCOMPARE(sizes->count(), 5);
			QVERIFY(sizes->itemText(1).contains(QStringLiteral("25")));
			QVERIFY(sizes->itemText(4).contains(QStringLiteral("80")));
			type(page.findChild<QLineEdit *>(QStringLiteral("diameter")), QStringLiteral("150"));
			QCOMPARE(data(l.p1).nominal, PipeDiameter::nominal(80));
			QVERIFY2(page.diameterMessage().contains(QStringLiteral("the nearest size of the class C25 (DN 25 to 80)")),
					 qPrintable(page.diameterMessage()));
				// a class the project has not: the sizes of the material
			PipePropertiesWidget other_side({l.p3});
			QCOMPARE(other_side.findChild<QComboBox *>(QStringLiteral("diameter_list"))->count(), 8);

				// DN 150 given another way, on both sides of the valve (no
				// diamond on it): marked, DN 80 offered
			auto both = [&l](int dn) {
				give(l.p1, QStringLiteral("M02"), dn, QStringLiteral("C25"), QStringLiteral("16"));
				give(l.p2, QStringLiteral("M02"), dn, QStringLiteral("C25"), QStringLiteral("16"));
			};
			both(150);
			QCOMPARE(l.p1->classNotes().size(), 1);
			QVERIFY(l.p1->offSeriesNote().isEmpty());
			QCOMPARE(texts(PidSizeCorrections::proposals(l.p1, QPointF(100, 200))),
					 QStringList{QStringLiteral("Change the line to DN 80")});
			QUndoCommand *undo = PidSizeCorrections::apply(PidSizeCorrections::proposals(l.p1, QPointF(100, 200)).first(),
														   nullptr, nullptr,
														   [](const QString &, const QStringList &) { return 0; });
			QVERIFY(undo);
			l.folio->undoStack().push(undo);
			QCOMPARE(data(l.p1).nominal, PipeDiameter::nominal(80));
			QCOMPARE(data(l.p2).nominal, PipeDiameter::nominal(80));
			QVERIFY(l.p1->classNotes().isEmpty());
				// DN 40, out of the series: the sizes of the range around it
			both(40);
			QCOMPARE(texts(PidSizeCorrections::proposals(l.p1, QPointF(100, 200))),
					 (QStringList{QStringLiteral("Change the line to DN 25"),
								  QStringLiteral("Change the line to DN 50")}));
				// DN 15: in the series, not in the range of the class
			both(15);
			QCOMPARE(texts(PidSizeCorrections::proposals(l.p1, QPointF(100, 200))),
					 QStringList{QStringLiteral("Change the line to DN 25")});
		}

			// A project without classes types the class as before: free text,
			// nothing said, nothing marked (C01, "75HB13")
		void aProjectWithoutClassesTypesTheClass()
		{
			Line l;
			QVERIFY(l.make());
			l.project.setPidCodification(materials());
			PipePropertiesWidget page({l.p1});
			auto *list = page.findChild<QComboBox *>(QStringLiteral("piping_class"));
			type(list->lineEdit(), QStringLiteral("75HB13"));
			QCOMPARE(data(l.p1).piping_class, QStringLiteral("75HB13"));
			QCOMPARE(data(l.p2).piping_class, QStringLiteral("75HB13"));
			QCOMPARE(data(l.p1).material, QStringLiteral("M02"));
			QCOMPARE(list->count(), 1);
			QCOMPARE(list->lineEdit()->text(), QStringLiteral("75HB13"));
			QVERIFY(l.p1->classNotes().isEmpty());
			QVERIFY(PidSizeCorrections::proposals(l.p1, QPointF(100, 200)).isEmpty());
				// the sizes of the material, all of them
			QCOMPARE(page.findChild<QComboBox *>(QStringLiteral("diameter_list"))->count(), 8);
		}
};

QET_APP_TEST_MAIN(tst_pipingclass)
#include "tst_pipingclass.moc"

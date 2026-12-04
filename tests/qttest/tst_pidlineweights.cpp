// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "properties/terminaldata.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "qetunits.h"
#include "ui/configpage/pidconfigpage.h"
#include "utils/editinginputguard.h"

#include <QApplication>
#include <QComboBox>
#include <QDomDocument>
#include <QDoubleSpinBox>
#include <QGroupBox>
#include <QImage>
#include <QInputMethodEvent>
#include <QLayout>
#include <QLineEdit>
#include <QTableWidget>
#include <QTest>
#include <QPainter>

#include <memory>

// Step 10-e-2 (E7): the project sets what the Normal and the Strong line
// weights of its P&ID symbols are, and the width of its signal lines, in mm
// of paper at any module M. Not set, everything is drawn as before; a symbol
// of no family is never touched. Kept by the file of the project and by the
// file of the presentation ("line_weight;normal;0.25", "epaisseur_trait").
class tst_pidlineweights : public QObject
{
	Q_OBJECT

		// The drawing is rendered 10 times larger: a line 1 unit wide is
		// 10 pixels high
	static constexpr int zoom = 10;

		// A horizontal line of @p weight ("normal", "hight") across the
		// symbol, of the family @p family ("" for none), two terminals of
		// the medium @p medium ("" for none)
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &family,
								  const QString &weight, const QString &medium)
	{
		const QString family_attr = family.isEmpty()
				? QString() : QStringLiteral(" pid_family=\"%1\"").arg(family);
		const QString medium_attr = medium.isEmpty()
				? QString() : QStringLiteral(" medium=\"%1\"").arg(medium);
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\"%2>"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:%3;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"%4/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"%4/>"
			"</description></definition>").arg(uuid, family_attr, weight, medium_attr));
		return doc.documentElement();
	}

		// The symbols of the tests, in the embedded collection of @p project
	struct Symbols
	{
		ElementsLocation valve, equipment, electrical, signal;
	};
	static Symbols addSymbols(QETProject &project)
	{
		project.embeddedElementCollection()->createDir(
					QStringLiteral("import"), QStringLiteral("weights"), NamesList());
		struct Made { QString name, family, weight, medium; ElementsLocation Symbols::*at; };
		const QList<Made> made{
			{QStringLiteral("valve"), QStringLiteral("valve"), QStringLiteral("normal"),
			 QStringLiteral("pipe"), &Symbols::valve},
			{QStringLiteral("equipment"), QStringLiteral("equipment"), QStringLiteral("hight"),
			 QStringLiteral("pipe"), &Symbols::equipment},
			{QStringLiteral("electrical"), QString(), QStringLiteral("normal"), QString(),
			 &Symbols::electrical},
			{QStringLiteral("signal"), QStringLiteral("instrument"), QStringLiteral("normal"),
			 QStringLiteral("signal"), &Symbols::signal}};
		Symbols symbols;
		for (int i = 0 ; i < made.size() ; ++i) {
			QDomDocument doc;
			project.embeddedElementCollection()->addElementDefinition(
						QStringLiteral("import/weights"), made.at(i).name + QStringLiteral(".elmt"),
						definition(doc, QStringLiteral("f%1222222-2222-2222-2222-222222222222").arg(i + 1),
								   made.at(i).family, made.at(i).weight, made.at(i).medium));
			symbols.*(made.at(i).at) = ElementsLocation(QStringLiteral("embed://import/weights/")
														+ made.at(i).name + QStringLiteral(".elmt"),
														&project);
		}
		return symbols;
	}

	static Element *place(Diagram *folio, const ElementsLocation &location, const QPointF &pos)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		folio->addItem(element);
		element->setPos(pos);
		return element;
	}

		// How many pixels high the line across @p element is drawn, at the
		// zoom of the tests
	static int thickness(Element *element)
	{
		QImage image(40 * zoom, 40 * zoom, QImage::Format_ARGB32);
		image.fill(Qt::white);
		QPainter painter(&image);
		painter.scale(zoom, zoom);
		painter.translate(20, 20);
		element->paint(&painter, nullptr, nullptr);
		painter.end();
		int dark = 0;
		for (int y = 0 ; y < image.height() ; ++y) {
			if (qGray(image.pixel(image.width() / 2, y)) < 128) ++dark;
		}
		return dark;
	}

		// The line of @p element is @p units wide, within a pixel
	static bool isWide(Element *element, qreal units)
	{
		const int dark = thickness(element);
		if (qAbs(dark - units * zoom) <= 1.0) return true;
		qWarning() << "drawn" << dark << "pixels high, expected" << units * zoom;
		return false;
	}

	static void setWeights(QETProject &project, qreal normal, qreal strong, qreal signal)
	{
		PidCodification codes = project.pidCodification();
		QVERIFY(codes.setLineWeight(PidCodification::normalWeight(), normal));
		QVERIFY(codes.setLineWeight(PidCodification::strongWeight(), strong));
		QVERIFY(codes.setLineWeight(PidCodification::signalWeight(), signal));
		project.setPidCodification(codes);
	}

	QETProject m_project;
	Diagram *m_folio = nullptr;
	Symbols m_symbols;
	qreal m_next_y = 0;

	void setModule(QETProject &project, QETProject::Scale scale, qreal module)
	{
		project.setScale(scale);
		project.setModuleMm(module);
	}

	private slots:
		void initTestCase()
		{
			m_symbols = addSymbols(m_project);
			QVERIFY(m_symbols.valve.exist() && m_symbols.equipment.exist()
					&& m_symbols.electrical.exist() && m_symbols.signal.exist());
			m_folio = m_project.addNewDiagram();
		}

		void cleanup()
		{
			setWeights(m_project, 0, 0, 0);
			setModule(m_project, QETProject::Scale::Px, QetUnits::defaultModuleMm);
		}

			// Kept by the file of the project and that of the presentation, a
			// comma and the French word read; a kind not known and a width
			// out of 0.1 to 2 mm left out; nothing written when none is set
		void theWeightsAreKeptByTheFiles()
		{
			PidCodification none;
			QVERIFY(none.line_weights.isEmpty());
			QVERIFY(!none.hasTextSettings());
			QVERIFY(!none.presentationToCsv().contains(QStringLiteral("line_weight")));
			{
				QDomDocument doc;
				QVERIFY(none.toXml(doc).isNull());
			}

			PidCodification c;
			QVERIFY(c.setLineWeight(PidCodification::normalWeight(), 0.25));
			QVERIFY(c.setLineWeight(PidCodification::strongWeight(), 0.5));
			QVERIFY(!c.setLineWeight(QStringLiteral("thin"), 0.25));
			QVERIFY(!c.setLineWeight(PidCodification::signalWeight(), 0.05));
			QVERIFY(!c.setLineWeight(PidCodification::signalWeight(), 2.5));
			QVERIFY(c.hasTextSettings());
			QCOMPARE(c.lineWeight(PidCodification::signalWeight()), 0.0);

			QDomDocument doc;
			QDomElement root = doc.createElement(QStringLiteral("project"));
			doc.appendChild(root);
			root.appendChild(c.toXml(doc));
			const QString xml = doc.toString();
			QVERIFY(xml.contains(QStringLiteral("<line_weight kind=\"normal\" width=\"0.25\"/>")));
			QVERIFY(xml.contains(QStringLiteral("<line_weight kind=\"strong\" width=\"0.5\"/>")));
			QVERIFY(!xml.contains(QStringLiteral("kind=\"signal\"")));
			PidCodification read;
			read.fromXml(root);
			QCOMPARE(read.line_weights, c.line_weights);
			QVERIFY(read == c);

			const QString csv = c.presentationToCsv();
			QVERIFY(csv.contains(QStringLiteral("line_weight;normal;0.25\n")));
			QVERIFY(csv.contains(QStringLiteral("line_weight;strong;0.5\n")));
			QCOMPARE(PidCodification::fromCsv(csv).line_weights, c.line_weights);

			int skipped = 0;
			const PidCodification french = PidCodification::fromCsv(
						QStringLiteral("epaisseur_trait;Signal;0,35\n"
									   "épaisseur_trait;normal;0,3\n"
									   "line_weight;thin;0.2\n"
									   "line_weight;strong;0.05\n"
									   "line_weight;strong;2.5\n"), &skipped);
			QCOMPARE(skipped, 3);
			QCOMPARE(french.lineWeight(PidCodification::signalWeight()), 0.35);
			QCOMPARE(french.lineWeight(PidCodification::normalWeight()), 0.3);
			QCOMPARE(french.lineWeight(PidCodification::strongWeight()), 0.0);

				// a file of codes takes the weights of the presentation
			PidCodification codes;
			PidCodification::Entry water;
			water.code = QStringLiteral("W01");
			water.name = QStringLiteral("Water");
			codes.fluids << water;
			QCOMPARE(codes.completedWith(c).line_weights, c.line_weights);
		}

			// The weights of the project, on paper at any module: a P&ID
			// symbol takes them, a symbol of no family keeps its line
		void aSymbolTakesTheWeightsOfItsProject()
		{
			m_next_y += 100;
			Element *valve = place(m_folio, m_symbols.valve, QPointF(0, m_next_y));
			Element *equipment = place(m_folio, m_symbols.equipment, QPointF(100, m_next_y));
			Element *electrical = place(m_folio, m_symbols.electrical, QPointF(200, m_next_y));
			QVERIFY(valve && equipment && electrical);

				// as always: 1 and 2 units
			setModule(m_project, QETProject::Scale::Mm, 2.0);
			QVERIFY(isWide(valve, 1.0));
			QVERIFY(isWide(equipment, 2.0));
			QVERIFY(isWide(electrical, 1.0));

				// 0.25 and 0.5 mm: 1.25 and 2.5 units at M = 2.0
			setWeights(m_project, 0.25, 0.5, 0);
			QVERIFY(isWide(valve, 1.25));
			QVERIFY(isWide(equipment, 2.5));
			QVERIFY(isWide(electrical, 1.0));

				// another module: the same on paper, other units
			setModule(m_project, QETProject::Scale::Mm, 1.8);
			QVERIFY(isWide(valve, 0.25 * 10 / 1.8));
			QVERIFY(isWide(equipment, 0.5 * 10 / 1.8));
			QVERIFY(isWide(electrical, 1.0));

				// a project in pixels: 4 units by mm
			setModule(m_project, QETProject::Scale::Px, 2.0);
			QVERIFY(isWide(valve, 1.0));
			QVERIFY(isWide(equipment, 2.0));

				// one weight only: the other as always
			setModule(m_project, QETProject::Scale::Mm, 2.0);
			setWeights(m_project, 0, 0.7, 0);
			QVERIFY(isWide(valve, 1.0));
			QVERIFY(isWide(equipment, 3.5));

				// a folio drawn in black too
			m_folio->setDrawColoredConductors(false);
			setWeights(m_project, 0.4, 0.7, 0);
			QVERIFY(isWide(valve, 2.0));
			m_folio->setDrawColoredConductors(true);

				// none any more: as before
			setWeights(m_project, 0, 0, 0);
			QVERIFY(isWide(valve, 1.0));
			QVERIFY(isWide(equipment, 2.0));
		}

			// Two projects open, the same symbols, other weights: each one
			// draws its own (the drawings are cached by their weights)
		void twoProjectsKeepTheirWeights()
		{
			auto other = std::make_unique<QETProject>();
			const Symbols symbols = addSymbols(*other);
			Diagram *folio = other->addNewDiagram();
			setModule(m_project, QETProject::Scale::Mm, 2.0);
			setModule(*other, QETProject::Scale::Mm, 2.0);
			setWeights(*other, 0.5, 1.0, 0);
			m_next_y += 100;
			Element *here = place(m_folio, m_symbols.valve, QPointF(0, m_next_y));
			Element *there = place(folio, symbols.valve, QPointF(0, 0));
			QVERIFY(here && there);
			QVERIFY(isWide(here, 1.0));
			QVERIFY(isWide(there, 2.5));
			setWeights(m_project, 0.3, 0, 0);
			QVERIFY(isWide(here, 1.5));
			QVERIFY(isWide(there, 2.5));
		}

			// A signal line takes the width the project sets, at once, its
			// shape too; a wire keeps its own
		void aSignalLineTakesItsWidth()
		{
			m_next_y += 100;
			Element *a = place(m_folio, m_symbols.signal, QPointF(0, m_next_y));
			Element *b = place(m_folio, m_symbols.signal, QPointF(300, m_next_y));
			Element *c = place(m_folio, m_symbols.electrical, QPointF(0, m_next_y + 50));
			Element *d = place(m_folio, m_symbols.electrical, QPointF(300, m_next_y + 50));
			QVERIFY(a && b && c && d);
			auto *signal = new Conductor(a->terminals().at(1), b->terminals().at(0));
			m_folio->addItem(signal);
			auto *wire = new Conductor(c->terminals().at(1), d->terminals().at(0));
			m_folio->addItem(wire);
			QCOMPARE(signal->medium(), TerminalData::Signal);
			const qreal wire_width = wire->lineWidth();

			setModule(m_project, QETProject::Scale::Mm, 2.0);
			QCOMPARE(signal->lineWidth(), 1.25);
				// a wide one, wider than the least area a click takes
			setWeights(m_project, 0, 0, 2.0);
			QCOMPARE(signal->lineWidth(), 10.0);
			QVERIFY(signal->shape().boundingRect().height() >= 12.0);
			setModule(m_project, QETProject::Scale::Mm, 2.5);
			QCOMPARE(signal->lineWidth(), 8.0);
			QCOMPARE(wire->lineWidth(), wire_width);
			setWeights(m_project, 0, 0, 0);
			QCOMPARE(signal->lineWidth(), 1.0);
		}

			// The page: Normal and Strong in the tab of the symbols, the
			// signal lines in theirs; the least value says "not set"; a width
			// under 0.1 mm becomes 0.1
		void thePageShowsAndTakesTheWeights()
		{
			setWeights(m_project, 0.25, 0, 0);
			PidConfigPage page(&m_project);
			auto *normal = page.findChild<QDoubleSpinBox *>(QStringLiteral("line_weight_normal"));
			auto *strong = page.findChild<QDoubleSpinBox *>(QStringLiteral("line_weight_strong"));
			auto *signal = page.findChild<QDoubleSpinBox *>(QStringLiteral("line_weight_signal"));
			QVERIFY(normal && strong && signal);
				// "P&ID" written in the title, not "PID" with a shortcut on
				// the I; the box first in the tab of the symbols
			auto *box = qobject_cast<QGroupBox *>(normal->parentWidget());
			QVERIFY(box);
			QCOMPARE(box->title(), QStringLiteral("Line weights of the P&&ID symbols"));
			QCOMPARE(box->parentWidget()->layout()->indexOf(box), 0);
				// every table of the page has the guard of its typing under
				// Wayland (see theGuardGivesTheTypingToTheOpenCell)
			const auto tables = page.findChildren<QTableWidget *>();
			QVERIFY(!tables.isEmpty());
			for (const QTableWidget *table : tables) {
				QVERIFY2(table->findChild<EditingInputGuard *>(QString(), Qt::FindDirectChildrenOnly),
						 qPrintable(table->objectName()));
			}
				// a cell of a code is opened by any key typed on it, as before
				// (the user's choice of 04/12)
			const auto *sizes = page.findChild<QTableWidget *>(QStringLiteral("sizes"));
			QVERIFY(sizes);
			QVERIFY(sizes->editTriggers().testFlag(QAbstractItemView::AnyKeyPressed));
			QCOMPARE(normal->value(), 0.25);
			QCOMPARE(strong->value(), strong->minimum());
			QVERIFY(!strong->specialValueText().isEmpty());
			QCOMPARE(normal->maximum(), 2.0);

			strong->setValue(0.5);
			signal->setValue(0.05);
			QCOMPARE(signal->value(), 0.1);
			normal->setValue(0);
			page.applyProjectConf();
			const PidCodification &codes = m_project.pidCodification();
			QCOMPARE(codes.lineWeight(PidCodification::normalWeight()), 0.0);
			QCOMPARE(codes.lineWeight(PidCodification::strongWeight()), 0.5);
			QCOMPARE(codes.lineWeight(PidCodification::signalWeight()), 0.1);
			QVERIFY(!codes.line_weights.contains(PidCodification::normalWeight()));
		}

			// A table that has widgets in its cells (the tables of the page
			// have combo boxes): while a cell is open, what is typed and comes
			// to the table goes to the open cell. Without the guard the table
			// gives the cell the focus again, and under Wayland each focus
			// sends the typing back to the table, until QET crashes (04/12).
			// Offscreen nothing comes back: the test sees that the text
			// reaches the cell, which the table alone never does.
		void theGuardGivesTheTypingToTheOpenCell()
		{
			QTableWidget table(1, 2);
			table.setItem(0, 0, new QTableWidgetItem());
			table.setCellWidget(0, 1, new QComboBox);
			EditingInputGuard::install(&table);
			table.show();
			table.activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(&table));
			table.setCurrentCell(0, 0);
			table.editItem(table.item(0, 0));
			auto *editor = qobject_cast<QLineEdit *>(QApplication::focusWidget());
			QVERIFY(editor);
			QCOMPARE(table.indexWidget(table.currentIndex()), editor);

			QInputMethodEvent typed;
			typed.setCommitString(QStringLiteral("DN50"));
			QCoreApplication::sendEvent(&table, &typed);
			QCOMPARE(editor->text(), QStringLiteral("DN50"));
			QCOMPARE(QApplication::focusWidget(), editor);
			QCOMPARE(table.indexWidget(table.currentIndex()), editor);
		}
};

QET_APP_TEST_MAIN(tst_pidlineweights)
#include "tst_pidlineweights.moc"

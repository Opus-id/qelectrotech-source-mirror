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

#include "ElementsCollection/xmlelementcollection.h"
#include "NameList/nameslist.h"
#include "diagram.h"
#include "editor/elementscene.h"
#include "editor/esevent/eseventsetorigin.h"
#include "editor/ui/qetelementeditor.h"
#include "factory/elementfactory.h"
#include "properties/elementstretch.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/conductortextitem.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "QetGraphicsItemModeler/qetgraphicshandleritem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/elementsizehandles.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "qetresult.h"
#include "ui/elementoptionswidget.h"
#include "undocommand/stretchelementcommand.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QTemporaryDir>
#include <QToolButton>
#include <QToolTip>
#include <QtMath>

#include <algorithm>
#include <cmath>

/**
	A symbol given another width and height (ElementStretch): the <stretch>
	block read and written, then the place of every point of the drawing at
	several sizes. The symbols are made for the test: a closed tank, and a
	vessel with dished heads and a manhole. Then the size of a placed symbol
	changed with undo (StretchElementCommand), from the properties
	(ElementOptionsWidget) and with handles on the folio (ElementSizeHandles).
*/
class tst_elementstretch : public QObject
{
	Q_OBJECT

	static QString line(qreal x1, qreal y1, qreal x2, qreal y2, const QString &own = QString())
	{
		return QStringLiteral("<line x1=\"%1\" y1=\"%2\" x2=\"%3\" y2=\"%4\" end1=\"none\" end2=\"none\" "
							  "length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
							  "filling:none;color:black\" antialias=\"true\" %5/>")
				.arg(x1).arg(y1).arg(x2).arg(y2).arg(own);
	}

	static QString terminal(int n, int x, int y, const QString &side, const QString &own = QString())
	{
		return QStringLiteral("<terminal uuid=\"{00000000-0000-4000-8000-0000000000%1}\" name=\"N%2\" x=\"%3\" "
							  "y=\"%4\" orientation=\"%5\" type=\"Generic\" medium=\"pipe\" %6/>")
				.arg(n, 2, 10, QLatin1Char('0')).arg(n).arg(x).arg(y).arg(side, own);
	}

	static QString definition(const QString &frame, const QString &blocks, const QString &parts)
	{
		return QStringLiteral("<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %1>"
							  "<uuid uuid=\"{5a000000-0000-4000-8000-000000000001}\"/>"
							  "<names><name lang=\"en\">Tank</name></names>%2"
							  "<description>%3</description></definition>").arg(frame, blocks, parts);
	}

	static QString tankStretch()
	{
		return QStringLiteral("<stretch><x from=\"-80\" to=\"80\"/><y from=\"-80\" to=\"70\"/></stretch>");
	}

		// A closed tank, 160 x 150, its tag in the middle of its width
	static QString tank(const QString &stretch = tankStretch(), const QString &more = QString(),
						const QString &n7 = QString())
	{
		return definition(
			QStringLiteral("width=\"180\" height=\"170\" hotspot_x=\"90\" hotspot_y=\"90\""), stretch,
			QStringLiteral("<polygon x1=\"-80\" y1=\"-80\" x2=\"80\" y2=\"-80\" x3=\"80\" y3=\"70\" x4=\"-80\" "
						   "y4=\"70\" closed=\"true\" style=\"line-style:normal;line-weight:normal;filling:none;"
						   "color:black\" antialias=\"true\"/>")
			+ terminal(1, -80, -60, QStringLiteral("w")) + terminal(2, -80, 60, QStringLiteral("w"))
			+ terminal(3, 80, -60, QStringLiteral("e")) + terminal(4, 80, 0, QStringLiteral("e"))
			+ terminal(5, 80, 60, QStringLiteral("e")) + terminal(6, -70, -80, QStringLiteral("n"))
			+ terminal(7, 20, -80, QStringLiteral("n"), n7) + terminal(8, 70, -80, QStringLiteral("n"))
			+ QStringLiteral("<dynamic_text x=\"-4\" y=\"37.5\" z=\"100\" text_width=\"-1\" Halignment=\"AlignHCenter\" "
							 "Valignment=\"AlignTop\" rotation=\"0\" text_from=\"ElementInfo\" "
							 "uuid=\"{00000000-0000-4000-8000-000000000099}\" "
							 "font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\"><text></text>"
							 "<info_name>label</info_name></dynamic_text>") + more);
	}

		// A vessel with dished heads, 120 wide, its shell 170 high: a manhole
		// on its left (two flanges, its neck), nozzles drawn up to the heads
	static QString vessel()
	{
		const QString arc = QStringLiteral(
			"<arc x=\"-127.5\" y=\"%1\" width=\"255\" height=\"255\" start=\"%2\" angle=\"56.14\" "
			"style=\"line-style:normal;line-weight:normal;filling:none;color:black\" antialias=\"true\"/>");
		return definition(
			QStringLiteral("width=\"200\" height=\"240\" hotspot_x=\"100\" hotspot_y=\"120\""),
			QStringLiteral("<stretch><x from=\"-60\" to=\"60\"/><y from=\"-85\" to=\"85\"/></stretch>"),
			line(-60, -85, -60, 85) + line(60, -85, 60, 85)
			+ arc.arg(-100).arg(61.93) + arc.arg(-155).arg(241.93)
			+ line(-50, -110, -50, -89.79) + line(40, -110, 40, -93.56) + line(-70, 50, -60, 50)
			+ line(-60, -35, -84, -35) + line(-60, -5, -84, -5) + line(-84, -40, -84, 0) + line(-90, -40, -90, 0)
			+ terminal(1, -50, -110, QStringLiteral("n")) + terminal(3, -70, 50, QStringLiteral("w"))
			+ terminal(7, 40, -110, QStringLiteral("n")) + terminal(8, -90, -20, QStringLiteral("w")));
	}

		// A ramp 120 long which has one chevron every 20, and a name to tell
		// another pattern of the same step; a nozzle at its left end
	static QString ramp(const QString &more = QString())
	{
		QString drawing = line(-60, 0, 60, 0);
		for (int x = -50 ; x <= 50 ; x += 20)
			drawing += line(x - 5, -10, x, 0, QStringLiteral("repeat=\"x:20\""))
					+ line(x, 0, x + 5, -10, QStringLiteral("repeat=\"x:20\""));
		return definition(QStringLiteral("width=\"140\" height=\"30\" hotspot_x=\"70\" hotspot_y=\"20\""),
						  QStringLiteral("<stretch><x from=\"-60\" to=\"60\" min=\"40\"/></stretch>"),
						  drawing + more + terminal(1, -60, 0, QStringLiteral("w")));
	}

		// A lamella pack 160 x 40 which leans by one for two: its bottom line
		// from -80 to 80, a plate every 10
	static QString pack()
	{
		QString plates;
		for (int x = -70 ; x <= 70 ; x += 10)
			plates += line(x - 20, -40, x, 0, QStringLiteral("repeat=\"x:10\""));
		return definition(
			QStringLiteral("width=\"200\" height=\"60\" hotspot_x=\"110\" hotspot_y=\"50\""),
			QStringLiteral("<stretch slant=\"0.5\"><x from=\"-80\" to=\"80\" min=\"40\"/><y from=\"-40\" to=\"0\"/></stretch>"),
			QStringLiteral("<polygon x1=\"-100\" y1=\"-40\" x2=\"60\" y2=\"-40\" x3=\"80\" y3=\"0\" x4=\"-80\" "
						   "y4=\"0\" closed=\"true\" style=\"line-style:normal;line-weight:normal;filling:none;"
						   "color:black\" antialias=\"true\"/>") + plates);
	}

		// The lines of a pattern, in the order they are drawn
	static QStringList repeated(const QDomDocument &doc, const QString &pattern)
	{
		QStringList found;
		for (const QDomElement &l : parts(doc, QStringLiteral("line")))
			if (l.attribute(QStringLiteral("repeat")) == pattern) found << ends(l);
		return found;
	}

	static QDomDocument document(const QString &xml)
	{
		QDomDocument doc;
		doc.setContent(xml);
		return doc;
	}

	static QDomDocument stretched(const QString &xml, qreal width, qreal height)
	{
		return ElementStretch::stretched(document(xml).documentElement(), QSizeF(width, height));
	}

	static QList<QDomElement> parts(const QDomDocument &doc, const QString &tag)
	{
		return QET::findInDomElement(doc.documentElement(), QStringLiteral("description"), tag);
	}

	static qreal real(const QDomElement &e, const char *name)
	{
		return e.attribute(QLatin1String(name)).toDouble();
	}

	static QPointF place(const QDomDocument &doc, const QString &name)
	{
		for (const QDomElement &t : parts(doc, QStringLiteral("terminal")))
			if (t.attribute(QStringLiteral("name")) == name) return {real(t, "x"), real(t, "y")};
		return {9999, 9999};
	}

	static QString ends(const QDomElement &l)
	{
		return QStringLiteral("%1,%2 %3,%4").arg(l.attribute(QStringLiteral("x1")), l.attribute(QStringLiteral("y1")),
												 l.attribute(QStringLiteral("x2")), l.attribute(QStringLiteral("y2")));
	}

		// The point of an arc at an angle, as it is drawn
	static QPointF onArc(const QDomElement &arc, qreal angle)
	{
		const qreal rx = real(arc, "width") / 2, ry = real(arc, "height") / 2;
		return {real(arc, "x") + rx + rx * std::cos(qDegreesToRadians(angle)),
				real(arc, "y") + ry - ry * std::sin(qDegreesToRadians(angle))};
	}

		// Two tanks of a project joined by two pipes, one shaped by hand
	struct Plant
	{
		QETProject project;
		Diagram *folio = nullptr;
		Element *first = nullptr, *second = nullptr;
		Conductor *side = nullptr, *top = nullptr;
		ElementsLocation tank_location;

		explicit Plant(const QString &symbol = tank(), int rotation = 0, bool mirror = false)
		{
			NamesList names;
			names.addName(QStringLiteral("en"), QStringLiteral("Tanks"));
			auto *collection = project.embeddedElementCollection();
			collection->importCategory();
			collection->createDir(QStringLiteral("import"), QStringLiteral("tanks"), names);
			collection->addElementDefinition(QStringLiteral("import/tanks"), QStringLiteral("tank"),
											 document(symbol).documentElement());
			tank_location = ElementsLocation(QStringLiteral("import/tanks/tank.elmt"), &project);
			folio = project.addNewDiagram();
			first = add({300, 400}, rotation);
			if (mirror) first->setHorizontalMirror(true);
			second = add({900, 400}, 0);
		}

		Element *add(const QPointF &at, int angle)
		{
			int state = 0;
			Element *element = ElementFactory::Instance()->createElement(tank_location, nullptr, &state);
			folio->addItem(element);
			element->setPos(at);
			element->setRotation(angle);
			return element;
		}

		static Terminal *named(const Element *element, const char *name)
		{
			for (Terminal *t : element->terminals())
				if (t->name() == QLatin1String(name)) return t;
			return nullptr;
		}

		void join()
		{
			side = new Conductor(named(first, "N4"), named(second, "N1"));
			top = new Conductor(named(first, "N8"), named(second, "N2"));
			folio->addItem(side);
			folio->addItem(top);
		}

			// As the panel does; false when it is refused or changes nothing
		bool resize(Element *element, qreal width, qreal height, QString *refusal = nullptr)
		{
			QUndoCommand *undo = StretchElementCommand::toSize(element, QSizeF(width, height), refusal);
			if (undo) folio->undoStack().push(undo);
			return undo;
		}

		QString xml() const { return folio->toXml().toString(1); }
	};

		// Every terminal of a placed symbol where its definition has it, every
		// pipe from terminal to terminal
	static void isSound(const Element *element, const QDomDocument &expected)
	{
		for (Terminal *t : element->terminals()) {
			QCOMPARE(element->mapFromScene(t->dockConductor()).toPoint(), place(expected, t->name()).toPoint());
			for (Conductor *pipe : t->conductors()) {
				const QList<QPointF> points = pipe->scenePoints();
				QVERIFY(QLineF(points.first(), pipe->terminal1->dockConductor()).length() < 0.1);
				QVERIFY(QLineF(points.last(), pipe->terminal2->dockConductor()).length() < 0.1);
			}
		}
		const QDomElement root = expected.documentElement();
		QCOMPARE(element->size(), QSize(root.attribute(QStringLiteral("width")).toInt(),
										root.attribute(QStringLiteral("height")).toInt()));
		QCOMPARE(element->hotspot(), QPoint(root.attribute(QStringLiteral("hotspot_x")).toInt(),
											root.attribute(QStringLiteral("hotspot_y")).toInt()));
	}

		// The drawing of the tank moved up by @p by, its insertion point with it
	static void movedUp(QDomDocument &doc, int by)
	{
		QDomElement root = doc.documentElement();
		const auto move = [by](QDomElement part, const QStringList &names) {
			for (const QString &name : names)
				if (part.hasAttribute(name))
					part.setAttribute(name, QString::number(part.attribute(name).toDouble() - by));
		};
		for (QDomElement part = root.firstChildElement(QStringLiteral("description")).firstChildElement() ;
			 !part.isNull() ; part = part.nextSiblingElement())
			move(part, {QStringLiteral("y"), QStringLiteral("y1"), QStringLiteral("y2"),
						QStringLiteral("y3"), QStringLiteral("y4")});
		move(root.firstChildElement(QStringLiteral("stretch")).firstChildElement(QStringLiteral("y")),
			 {QStringLiteral("from"), QStringLiteral("to")});
		root.setAttribute(QStringLiteral("hotspot_y"), root.attribute(QStringLiteral("hotspot_y")).toInt() + by);
	}

		// Around a point: a text is where its middle is
	static QPointF middle(const DynamicElementTextItem *text)
	{
		return text->mapToParent(text->boundingRect().center());
	}

		// The left button on the folio, as a view sends it
	static void mouse(Diagram *folio, QEvent::Type type, const QPointF &at)
	{
		static QPointF last;
		QGraphicsSceneMouseEvent event(type);
		event.setScenePos(at);
		event.setLastScenePos(type == QEvent::GraphicsSceneMousePress ? at : last);
		if (type == QEvent::GraphicsSceneMousePress) event.setButtonDownScenePos(Qt::LeftButton, at);
		event.setScreenPos(at.toPoint());
		event.setButton(type == QEvent::GraphicsSceneMouseMove ? Qt::NoButton : Qt::LeftButton);
		event.setButtons(type == QEvent::GraphicsSceneMouseRelease ? Qt::NoButton : Qt::LeftButton);
		last = at;
		QApplication::sendEvent(folio, &event);
	}

		// A key given first to the item which asked for it, as the view does;
		// true if it took it
	static bool key(Diagram *folio, int key)
	{
		QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier);
		event.ignore();
		folio->sendEvent(folio->keyboardItem(), &event);
		return event.isAccepted();
	}

	private slots:
		void theLinesAreReadAndWritten()
		{
			ElementStretch stretch;
			stretch.fromXml(document(definition(QString(), QStringLiteral(
				"<stretch><x from=\"-60\" to=\"60\" min=\"40\"/><y from=\"-85.5\" to=\"85\"/></stretch>"),
				QString())).documentElement());
			QVERIFY(!stretch.isEmpty());
			QCOMPARE(stretch.size(), QSizeF(120, 170.5));
			QCOMPARE(stretch.horizontal.min, 40.0);
			QCOMPARE(stretch.vertical.min, 20.0);

			QDomDocument out;
			QDomElement root = out.createElement(QStringLiteral("definition"));
			out.appendChild(root);
			root.appendChild(stretch.toXml(out));
			ElementStretch again;
			again.fromXml(root);
			QVERIFY(again == stretch);
			QVERIFY(!root.firstChildElement(QStringLiteral("stretch")).firstChildElement(QStringLiteral("y"))
						 .hasAttribute(QStringLiteral("min")));
		}

		void whatCannotBeReadIsLeftOut()
		{
			for (const char *block : {"", "<stretch/>", "<stretch><x from=\"10\" to=\"-10\"/><y to=\"5\"/></stretch>",
									  "<stretch><x from=\"a\" to=\"10\"/><y from=\"nan\" to=\"5\"/></stretch>"}) {
				ElementStretch stretch;
				stretch.fromXml(document(definition(QString(), QLatin1String(block), QString())).documentElement());
				QVERIFY2(stretch.isEmpty(), block);
			}
		}

			// The editor keeps the block, and writes none for another symbol
			// (a vessel: a dynamic text needs the window of the editor)
		void theEditorKeepsTheLines()
		{
			QDomDocument doc = document(vessel());
			ElementScene scene(nullptr);
			scene.fromXml(doc, QPointF(), true);
			ElementStretch kept;
			kept.fromXml(scene.toXml().documentElement());
			QCOMPARE(kept.size(), QSizeF(120, 170));

			QDomElement root = doc.documentElement();
			root.removeChild(root.firstChildElement(QStringLiteral("stretch")));
			ElementScene other(nullptr);
			other.fromXml(doc, QPointF(), true);
			QVERIFY(other.toXml().documentElement().firstChildElement(QStringLiteral("stretch")).isNull());
		}

			// "Set the insertion point" of the editor: the lines go with the
			// drawing, and come back with it
		void theLinesFollowTheInsertionPoint()
		{
			ElementScene scene(nullptr);
			scene.fromXml(document(vessel()), QPointF(), true);
			const auto lines = [&scene]() {
				ElementStretch stretch;
				stretch.fromXml(scene.toXml().documentElement());
				return QList<qreal>{stretch.horizontal.from, stretch.horizontal.to,
									stretch.vertical.from, stretch.vertical.to};
			};
			QVERIFY(ESEventSetOrigin::moveOriginTo(&scene, QPointF(10, 100)));
			QCOMPARE(lines(), (QList<qreal>{-70, 50, -185, -15}));
			scene.undoStack().undo();
			QCOMPARE(lines(), (QList<qreal>{-60, 60, -85, 85}));
			scene.undoStack().redo();
			QCOMPARE(lines(), (QList<qreal>{-70, 50, -185, -15}));
		}

		void aSymbolWithoutLinesKeepsItsSize()
		{
			QCOMPARE(stretched(tank(QString()), 300, 300).toString(), document(tank(QString())).toString());
				//Nor is anything rewritten at its own size
			QCOMPARE(stretched(tank(), 160, 150).toString(), document(tank()).toString());
		}

		void theSizesAllowed_data()
		{
			QTest::addColumn<QSizeF>("wanted");
			QTest::addColumn<QSizeF>("allowed");
			QTest::newRow("its own") << QSizeF(160, 150) << QSizeF(160, 150);
			QTest::newRow("two steps of width, one of height") << QSizeF(180, 160) << QSizeF(180, 160);
			QTest::newRow("rounded") << QSizeF(187, 158) << QSizeF(180, 160);
			QTest::newRow("not under the minimum") << QSizeF(1, -50) << QSizeF(20, 20);
		}

		void theSizesAllowed()
		{
			QFETCH(QSizeF, wanted);
			QFETCH(QSizeF, allowed);
			ElementStretch stretch;
			stretch.fromXml(document(tank()).documentElement());
			QCOMPARE(stretch.allowed(wanted), allowed);
		}

		void aTankAtSeveralSizes_data()
		{
			QTest::addColumn<int>("width");
			QTest::addColumn<int>("height");
			for (const int width : {100, 120, 160, 180, 320, 600})
				for (const int height : {50, 80, 150, 160, 290, 500})
					QTest::addRow("%d x %d", width, height) << width << height;
		}

			// The axis and the bottom stay, every nozzle is on the grid, on the
			// outline, a step from the corners, in the order it was
		void aTankAtSeveralSizes()
		{
			QFETCH(int, width);
			QFETCH(int, height);
			const QDomDocument doc = stretched(tank(), width, height);
			const qreal left = -width / 2, right = width / 2, top = 70 - height;
			const QDomElement body = parts(doc, QStringLiteral("polygon")).first();
			QCOMPARE(real(body, "x1"), left);
			QCOMPARE(real(body, "y1"), top);
			QCOMPARE(real(body, "x3"), right);
			QCOMPARE(real(body, "y3"), 70.0);

			for (const QDomElement &t : parts(doc, QStringLiteral("terminal"))) {
				const qreal x = real(t, "x"), y = real(t, "y");
				QCOMPARE(std::fmod(x, 10), 0.0);
				QCOMPARE(std::fmod(y, 10), 0.0);
				const QString side = t.attribute(QStringLiteral("orientation"));
				if (side == QLatin1String("n")) {
					QCOMPARE(y, top);
					QVERIFY(x >= left + 10 && x <= right - 10);
				} else {
					QCOMPARE(x, side == QLatin1String("w") ? left : right);
					QVERIFY(y >= top + 10 && y <= 60);
				}
			}
			QVERIFY(place(doc, QStringLiteral("N6")).x() < place(doc, QStringLiteral("N7")).x());
			QVERIFY(place(doc, QStringLiteral("N7")).x() < place(doc, QStringLiteral("N8")).x());
			QVERIFY(place(doc, QStringLiteral("N3")).y() < place(doc, QStringLiteral("N4")).y());
			QVERIFY(place(doc, QStringLiteral("N4")).y() < place(doc, QStringLiteral("N5")).y());

				//The frame keeps its margins
			const QDomElement root = doc.documentElement();
			QCOMPARE(root.attribute(QStringLiteral("width")).toInt(), width + 20);
			QCOMPARE(root.attribute(QStringLiteral("height")).toInt(), height + 20);
			QCOMPARE(root.attribute(QStringLiteral("hotspot_x")).toInt(), width / 2 + 10);
			QCOMPARE(root.attribute(QStringLiteral("hotspot_y")).toInt(), height - 60);
			ElementStretch now;
			now.fromXml(root);
			QCOMPARE(now.size(), QSizeF(width, height));
		}

			// Worked out by hand: 80 x 70, half the width
		void aNozzleKeepsItsRelativePlace()
		{
			const QDomDocument doc = stretched(tank(), 80, 70);
			QCOMPARE(place(doc, QStringLiteral("N1")), QPointF(-40, 10));
			QCOMPARE(place(doc, QStringLiteral("N2")), QPointF(-40, 60));
			QCOMPARE(place(doc, QStringLiteral("N4")), QPointF(40, 40));
			QCOMPARE(place(doc, QStringLiteral("N6")), QPointF(-30, 0));
			QCOMPARE(place(doc, QStringLiteral("N7")), QPointF(10, 0));
			QCOMPARE(place(doc, QStringLiteral("N8")), QPointF(30, 0));
		}

		void aDirectionLeftOutDoesNotStretch()
		{
			const QDomDocument doc = stretched(
				tank(QStringLiteral("<stretch><y from=\"-80\" to=\"70\"/></stretch>")), 400, 200);
			const QDomElement body = parts(doc, QStringLiteral("polygon")).first();
			QCOMPARE(real(body, "x1"), -80.0);
			QCOMPARE(real(body, "y1"), -130.0);
			QCOMPARE(place(doc, QStringLiteral("N8")), QPointF(70, -130));
		}

			// The heads keep their height (15) and end on the shell
		void theHeadsKeepTheirHeight_data()
		{
			QTest::addColumn<int>("width");
			QTest::addColumn<int>("height");
			QTest::newRow("wider") << 300 << 170;
			QTest::newRow("narrower") << 80 << 170;
			QTest::newRow("higher") << 120 << 400;
			QTest::newRow("both") << 240 << 100;
		}

		void theHeadsKeepTheirHeight()
		{
			QFETCH(int, width);
			QFETCH(int, height);
			const QDomDocument doc = stretched(vessel(), width, height);
			const qreal top = 85 - height;
			const QList<QDomElement> arcs = parts(doc, QStringLiteral("arc"));
			QCOMPARE(arcs.size(), 2);
			const auto near = [](const QPointF &a, const QPointF &b) { return QLineF(a, b).length() < 0.1; };

			QCOMPARE(arcs.at(0).attribute(QStringLiteral("start")), QStringLiteral("61.93"));
			QCOMPARE(arcs.at(0).attribute(QStringLiteral("angle")), QStringLiteral("56.14"));
			QVERIFY(near(onArc(arcs.at(0), 61.93), QPointF(width / 2, top)));
			QVERIFY(near(onArc(arcs.at(0), 61.93 + 56.14), QPointF(-width / 2, top)));
			QVERIFY(near(onArc(arcs.at(0), 90), QPointF(0, top - 15)));
			QVERIFY(near(onArc(arcs.at(1), 241.93), QPointF(-width / 2, 85)));
			QVERIFY(near(onArc(arcs.at(1), 270), QPointF(0, 100)));

				//The nozzles of the head: straight, from the terminal to the head
			const QList<QDomElement> lines = parts(doc, QStringLiteral("line"));
			for (const auto &nozzle : {qMakePair(4, QStringLiteral("N1")), qMakePair(5, QStringLiteral("N7"))}) {
				const QDomElement drawn = lines.at(nozzle.first - 2);
				const QPointF at = place(doc, nozzle.second);
				QCOMPARE(QPointF(real(drawn, "x1"), real(drawn, "y1")), at);
				QCOMPARE(real(drawn, "x2"), at.x());
				const qreal rx = real(arcs.at(0), "width") / 2;
				const qreal angle = qRadiansToDegrees(std::acos(at.x() / rx));
				QVERIFY2(near(onArc(arcs.at(0), angle), QPointF(at.x(), real(drawn, "y2"))),
						 qPrintable(nozzle.second));
			}
		}

			// A manhole does not grow with its vessel: it moves with its nozzle
		void aManholeKeepsItsSize()
		{
			const QDomDocument doc = stretched(vessel(), 200, 400);
			const QPointF at = place(doc, QStringLiteral("N8"));
			QCOMPARE(at, QPointF(-130, -160));
			const QList<QDomElement> lines = parts(doc, QStringLiteral("line"));
			QCOMPARE(ends(lines.at(5)), QStringLiteral("-100,-175 -124,-175"));
			QCOMPARE(ends(lines.at(6)), QStringLiteral("-100,-145 -124,-145"));
			QCOMPARE(ends(lines.at(7)), QStringLiteral("-124,-180 -124,-140"));
			QCOMPARE(ends(lines.at(8)), QStringLiteral("-130,-180 -130,-140"));
				//Nor does the stub of N3, which goes to the grid with it
			QCOMPARE(place(doc, QStringLiteral("N3")), QPointF(-110, 0));
			QCOMPARE(ends(lines.at(4)), QStringLiteral("-110,0 -100,0"));
		}

			// The tag stays on the axis, and its font as it was
		void aPatternIsRepeated_data()
		{
			QTest::addColumn<int>("width");
			QTest::addColumn<int>("count");
			QTest::addRow("the least") << 40 << 2;
			QTest::addRow("shorter") << 80 << 4;
			QTest::addRow("its own") << 120 << 6;
			QTest::addRow("longer") << 140 << 7;
			QTest::addRow("much longer") << 600 << 30;
		}

			// As many chevrons as the length has steps, each one as it was
			// drawn, as far from both ends
		void aPatternIsRepeated()
		{
			QFETCH(int, width);
			QFETCH(int, count);
			const QDomDocument doc = stretched(ramp(), width, 0);
			QCOMPARE(ends(parts(doc, QStringLiteral("line")).first()),
					 QStringLiteral("%1,0 %2,0").arg(-width / 2).arg(width / 2));
			QCOMPARE(place(doc, QStringLiteral("N1")), QPointF(-width / 2, 0));
			QStringList expected;
			for (int i = 0 ; i < count ; ++i) {
				const int x = -width / 2 + 10 + 20 * i;
				expected << QStringLiteral("%1,-10 %2,0").arg(x - 5).arg(x) << QStringLiteral("%1,0 %2,-10").arg(x).arg(x + 5);
			}
			QCOMPARE(repeated(doc, QStringLiteral("x:20")), expected);
			QCOMPARE(doc.documentElement().attribute(QStringLiteral("width")).toInt(), width + 20);
		}

			// A step the length is no multiple of: what is left is shared; two
			// patterns of the same step; a direction which does not change
		void whatIsLeftIsShared()
		{
			const QString other = line(-30, 5, -30, 8, QStringLiteral("repeat=\"x:30:b\""))
					+ line(0, 5, 0, 8, QStringLiteral("repeat=\"x:30:b\"")) + line(30, 5, 30, 8, QStringLiteral("repeat=\"x:30:b\""))
					+ line(0, 12, 0, 15, QStringLiteral("repeat=\"x:20:c\"")) + line(0, 20, 5, 20, QStringLiteral("repeat=\"y:10\""));
			const QDomDocument doc = stretched(ramp(other), 160, 0);
			QCOMPARE(repeated(doc, QStringLiteral("x:20")).size(), 16);
			QCOMPARE(repeated(doc, QStringLiteral("x:30:b")),
					 (QStringList{QStringLiteral("-45,5 -45,8"), QStringLiteral("-15,5 -15,8"),
								  QStringLiteral("15,5 15,8"), QStringLiteral("45,5 45,8")}));
			QCOMPARE(repeated(doc, QStringLiteral("x:20:c")),
					 (QStringList{QStringLiteral("-20,12 -20,15"), QStringLiteral("0,12 0,15"), QStringLiteral("20,12 20,15")}));
			QCOMPARE(repeated(doc, QStringLiteral("y:10")).size(), 1);
				//Never none left
			QCOMPARE(repeated(stretched(ramp(other), 40, 0), QStringLiteral("x:20:c")).size(), 1);
		}

		void aPatternDown()
		{
			const QString rungs = definition(
				QStringLiteral("width=\"40\" height=\"60\" hotspot_x=\"20\" hotspot_y=\"50\""),
				QStringLiteral("<stretch><y from=\"-40\" to=\"0\"/></stretch>"),
				line(-10, -40, -10, 0) + line(-10, -30, 10, -30, QStringLiteral("repeat=\"y:20\""))
				+ line(-10, -10, 10, -10, QStringLiteral("repeat=\"y:20\"")));
			const QDomDocument doc = stretched(rungs, 0, 60);
			QCOMPARE(repeated(doc, QStringLiteral("y:20")),
					 (QStringList{QStringLiteral("-10,-50 10,-50"), QStringLiteral("-10,-30 10,-30"), QStringLiteral("-10,-10 10,-10")}));
		}

		void aBodyWhichLeans_data()
		{
			QTest::addColumn<int>("width");
			QTest::addColumn<int>("height");
			for (const int width : {40, 160, 180, 400})
				for (const int height : {20, 40, 50, 120})
					QTest::addRow("%d x %d", width, height) << width << height;
		}

			// Its bottom line in place, its sides and its plates as steep as
			// they were, a plate every 10
		void aBodyWhichLeans()
		{
			QFETCH(int, width);
			QFETCH(int, height);
			const QDomDocument doc = stretched(pack(), width, height);
			const qreal left = -width / 2, right = width / 2, aside = height / 2.0;
			const QDomElement body = parts(doc, QStringLiteral("polygon")).first();
			QCOMPARE((QList<qreal>{real(body, "x1"), real(body, "x2"), real(body, "x3"), real(body, "x4")}),
					 (QList<qreal>{left - aside, right - aside, right, left}));
			QCOMPARE(real(body, "y1"), qreal(-height));
			QCOMPARE(real(body, "y3"), 0.0);
			const QList<QDomElement> plates = parts(doc, QStringLiteral("line"));
			QCOMPARE(plates.size(), width / 10 - 1);
			for (int i = 0 ; i < plates.size() ; ++i) {
				QCOMPARE(real(plates.at(i), "x2"), left + 10 * (i + 1));
				QCOMPARE(real(plates.at(i), "x1"), left + 10 * (i + 1) - aside);
				QCOMPARE(real(plates.at(i), "y1"), qreal(-height));
			}

				//The frame holds the whole of it, on the grid
			const QDomElement root = doc.documentElement();
			const int hotspot = root.attribute(QStringLiteral("hotspot_x")).toInt();
			QCOMPARE(hotspot % 10, 0);
			QCOMPARE(root.attribute(QStringLiteral("width")).toInt() % 10, 0);
			QVERIFY(-hotspot <= left - aside - 5);
			QVERIFY(root.attribute(QStringLiteral("width")).toInt() - hotspot >= right + 5);
			ElementStretch now;
			now.fromXml(root);
			QCOMPARE(now.slant, 0.5);
			QCOMPARE(now.size(), QSizeF(width, height));
			ElementStretch own;
			own.fromXml(document(pack()).documentElement());
			QCOMPARE(own.mapped(QPointF(-100, -40), now), QPointF(left - aside, -height));
			QCOMPARE(own.mapped(QPointF(80, 0), now), QPointF(right, 0));
		}

			// Placed: made longer, shorter, back, each worked out from the
			// symbol itself; its pipe follows
		void aPlacedRampIsGivenALength()
		{
			Plant plant(ramp());
			auto *pipe = new Conductor(Plant::named(plant.first, "N1"), Plant::named(plant.second, "N1"));
			plant.folio->addItem(pipe);
			const auto chevrons = [&plant]() {
				QDomDocument doc;
				doc.appendChild(doc.importNode(plant.first->location().xml(), true));
				return repeated(doc, QStringLiteral("x:20")).size() / 2;
			};
			const QString before = plant.xml();
			QVERIFY(plant.resize(plant.first, 300, 0));
			QCOMPARE(chevrons(), 15);
			isSound(plant.first, stretched(ramp(), 300, 0));
			if (QTest::currentTestFailed()) return;
			QVERIFY(plant.resize(plant.first, 40, 0));
			QCOMPARE(chevrons(), 2);
			QVERIFY(plant.resize(plant.first, 120, 0));
			QCOMPARE(chevrons(), 6);
			for (int i = 0 ; i < 3 ; ++i) plant.folio->undoStack().undo();
			QCOMPARE(plant.xml(), before);
		}

			// The handles are on the sides of a body which leans; the side
			// opposite to the one dragged stays, to half a grid step
		void theHandlesOfABodyWhichLeans()
		{
			Plant plant(pack());
			ElementSizeHandles *handles = ElementSizeHandles::start(plant.first);
			QVERIFY(handles);
			const auto at = [&plant, handles](Qt::Edges edges) {
				return plant.first->mapFromScene(handles->handle(edges)->scenePos());
			};
			const Qt::Edges top_left = Qt::TopEdge | Qt::LeftEdge;
			QCOMPARE(at(top_left), QPointF(-100, -40));
			QCOMPARE(at(Qt::BottomEdge | Qt::RightEdge), QPointF(80, 0));
			QCOMPARE(at(Qt::LeftEdge), QPointF(-90, -20));

			const QPointF kept = handles->handle(top_left)->scenePos();
			const QPointF from = handles->handle(Qt::BottomEdge)->scenePos();
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, from);
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, from + QPointF(0, 40));
			mouse(plant.folio, QEvent::GraphicsSceneMouseRelease, from + QPointF(0, 40));
			QCOMPARE(plant.first->elementData().m_stretch.size(), QSizeF(160, 80));
			QCOMPARE(handles->handle(top_left)->scenePos(), kept);
			QCOMPARE(std::fmod(plant.first->x(), 10), 0.0);
		}

			// The element editor knows nothing of them, and keeps them
		void theEditorKeepsThePatterns()
		{
			ElementScene scene(nullptr);
			scene.fromXml(document(pack()), QPointF(), true);
			const QDomDocument saved = scene.toXml();
			QCOMPARE(repeated(saved, QStringLiteral("x:10")).size(), 15);
			ElementStretch kept;
			kept.fromXml(saved.documentElement());
			QCOMPARE(kept.slant, 0.5);
		}

		void aTextIsMovedNotStretched()
		{
			const QDomElement before = parts(document(tank()), QStringLiteral("dynamic_text")).first();
			const QDomElement after = parts(stretched(tank(), 400, 300), QStringLiteral("dynamic_text")).first();
			QCOMPARE(real(after, "x"), -4.0);
			QVERIFY(real(after, "y") < real(before, "y") && real(after, "y") > -100);
			QCOMPARE(after.attribute(QStringLiteral("font")), before.attribute(QStringLiteral("font")));
			QCOMPARE(after.attribute(QStringLiteral("text_width")), before.attribute(QStringLiteral("text_width")));
			QCOMPARE(after.attribute(QStringLiteral("uuid")), before.attribute(QStringLiteral("uuid")));
		}

			// A circle follows the body; the strokes of a letter do not stretch
		void aCircleAndALetter()
		{
			const QString own = QStringLiteral("readable=\"40,-5\"");
			const QString more = QStringLiteral("<circle x=\"-50\" y=\"-20\" diameter=\"30\" style=\"\"/>")
					+ line(35, 0, 40, -10, own) + line(40, -10, 45, 0, own);
			const QDomDocument doc = stretched(tank(tankStretch(), more), 320, 150);
			QVERIFY(parts(doc, QStringLiteral("circle")).isEmpty());
			const QDomElement ellipse = parts(doc, QStringLiteral("ellipse")).first();
			QCOMPARE(QRectF(real(ellipse, "x"), real(ellipse, "y"), real(ellipse, "width"), real(ellipse, "height")),
					 QRectF(-100, -20, 60, 30));
			const QList<QDomElement> letter = parts(doc, QStringLiteral("line"));
			QCOMPARE(ends(letter.at(0)), QStringLiteral("75,0 80,-10"));
			QCOMPARE(ends(letter.at(1)), QStringLiteral("80,-10 85,0"));
			QCOMPARE(letter.at(0).attribute(QStringLiteral("readable")), QStringLiteral("80,-5"));
		}

			// Two nozzles on the same place: named, unless an option hides one
		void nozzlesWhichMeetAreNamed()
		{
			const QDomDocument before = document(tank());
			QVERIFY(ElementStretch::meetingTerminals(before.documentElement(),
													 stretched(tank(), 60, 150).documentElement()).isEmpty());
			const QStringList met = ElementStretch::meetingTerminals(
				before.documentElement(), stretched(tank(), 40, 150).documentElement());
			QCOMPARE(met, QStringList({QStringLiteral("N7"), QStringLiteral("N8")}));

			const QString hidden = tank(tankStretch(), QString(), QStringLiteral("show_if=\"nozzles=yes\""));
			const ElementOptions::Choices no {{QStringLiteral("nozzles"), QStringLiteral("no")}};
			const ElementOptions::Choices yes {{QStringLiteral("nozzles"), QStringLiteral("yes")}};
			const QDomDocument small = stretched(hidden, 40, 150);
			QVERIFY(ElementStretch::meetingTerminals(document(hidden).documentElement(), small.documentElement(), no).isEmpty());
			QCOMPARE(ElementStretch::meetingTerminals(document(hidden).documentElement(), small.documentElement(), yes).size(), 2);
		}

		void theSameSizeIsTheSameSymbol()
		{
			const auto uuid = [](const QDomDocument &doc) {
				return doc.documentElement().firstChildElement(QStringLiteral("uuid")).attribute(QStringLiteral("uuid"));
			};
			QCOMPARE(uuid(stretched(tank(), 200, 200)), uuid(stretched(tank(), 203, 198)));
			QVERIFY(uuid(stretched(tank(), 200, 200)) != uuid(stretched(tank(), 200, 210)));
			QVERIFY(uuid(stretched(tank(), 200, 200)) != uuid(document(tank())));
			const QList<QDomElement> before = parts(document(tank()), QStringLiteral("terminal"));
			const QList<QDomElement> after = parts(stretched(tank(), 200, 200), QStringLiteral("terminal"));
			QCOMPARE(after.size(), before.size());
			for (int i = 0 ; i < before.size() ; ++i)
				QCOMPARE(after.at(i).attribute(QStringLiteral("uuid")), before.at(i).attribute(QStringLiteral("uuid")));
		}

		void aPlacedTankKeepsItsPipes_data()
		{
			QTest::addColumn<int>("rotation");
			QTest::newRow("upright") << 0;
			QTest::newRow("lying") << 90;
		}

			// What the copy of a symbol at another size relies on: a placed
			// tank whose definition is stretched takes its pipes with it
		void aPlacedTankKeepsItsPipes()
		{
			QFETCH(int, rotation);
			QETProject project;
			auto *collection = project.embeddedElementCollection();
			QVERIFY(collection->addElementDefinition(QStringLiteral("import"), QStringLiteral("tank"),
													 document(tank()).documentElement()));
			const ElementsLocation location(QStringLiteral("embed://import/tank.elmt"), &project);
			Diagram *folio = project.addNewDiagram();
			const auto add = [&](const QPointF &at, int angle) {
				int state = 0;
				Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
				folio->addItem(element);
				element->setPos(at);
				element->setRotation(angle);
				return element;
			};
			const auto named = [](const Element *element, const QString &name) -> Terminal * {
				for (Terminal *t : element->terminals())
					if (t->name() == name) return t;
				return nullptr;
			};
			Element *first = add({300, 400}, rotation), *second = add({900, 400}, 0);
			auto *side = new Conductor(named(first, QStringLiteral("N4")), named(second, QStringLiteral("N1")));
			auto *top = new Conductor(named(first, QStringLiteral("N8")), named(second, QStringLiteral("N2")));
			folio->addItem(side);
			folio->addItem(top);
			QCOMPARE(side->properties().m_medium, TerminalData::Pipe);

			const QDomElement before = location.xml().cloneNode(true).toElement();
			const QDomDocument larger = ElementStretch::stretched(before, QSizeF(240, 250));
			ElementsLocation written = location;
			QVERIFY(written.setXml(larger));
			QVERIFY(first->followMovedTerminals(before));
			QVERIFY(second->followMovedTerminals(before));

			for (Element *element : {first, second})
				for (Terminal *t : element->terminals())
					QCOMPARE(element->mapFromScene(t->dockConductor()).toPoint(),
							 place(larger, t->name()).toPoint());
			for (Conductor *pipe : {side, top}) {
				const QPainterPath path = pipe->path();
				const QPointF from = pipe->mapToScene(path.elementAt(0));
				const QPointF to = pipe->mapToScene(path.elementAt(path.elementCount() - 1));
				const QPointF a = pipe->terminal1->dockConductor(), b = pipe->terminal2->dockConductor();
				QVERIFY((QLineF(from, a).length() < 0.1 && QLineF(to, b).length() < 0.1)
						|| (QLineF(from, b).length() < 0.1 && QLineF(to, a).length() < 0.1));
			}
		}

			// What a copy says of its symbol, and the heads told with the size
		void theBlockOfACopyAndTheHeads()
		{
			ElementStretch stretch;
			stretch.fromXml(document(definition(QString(), QStringLiteral(
				"<stretch origin=\"import/tanks/tank.elmt\"><x from=\"-60\" to=\"60\"/>"
				"<y from=\"-85\" to=\"85\" beyond=\"30\"/></stretch>"), QString())).documentElement());
			QCOMPARE(stretch.origin, QStringLiteral("import/tanks/tank.elmt"));
			QCOMPARE(stretch.size(), QSizeF(120, 170));
			QCOMPARE(stretch.shownSize(), QSizeF(120, 200));
			QCOMPARE(stretch.sizeFor(QSizeF(140, 250)), QSizeF(140, 220));

			QDomDocument out;
			QDomElement root = out.createElement(QStringLiteral("definition"));
			out.appendChild(root);
			root.appendChild(stretch.toXml(out));
			ElementStretch again;
			again.fromXml(root);
			QVERIFY(again == stretch);
			again.origin.clear();
			QVERIFY(again != stretch);
		}

		void aTankIsGivenASize_data()
		{
			QTest::addColumn<int>("rotation");
			QTest::addColumn<bool>("mirror");
			QTest::newRow("upright") << 0 << false;
			QTest::newRow("lying") << 90 << false;
			QTest::newRow("mirrored") << 0 << true;
			QTest::newRow("lying and mirrored") << 270 << true;
		}

			// The symbol, its pipes and its copy in the project; undone, the
			// folio is as it was, a pipe shaped by hand and texts moved by
			// hand as well; done again, as it was done
		void aTankIsGivenASize()
		{
			QFETCH(int, rotation);
			QFETCH(bool, mirror);
			Plant plant(tank(), rotation, mirror);
			plant.join();
			QVERIFY(plant.side->segmentsList().size() > 2);
			bool shaped = false;
			for (int i = 1 ; i + 1 < plant.side->segmentsList().size() && !shaped ; ++i) {
				const QList<QPointF> before = plant.side->scenePoints();
				plant.side->moveSegment(i, 30, 30);
				shaped = plant.side->scenePoints() != before;
			}
			QVERIFY(shaped);
			ConductorTextItem *designation = plant.top->textItem();
			designation->setPos(designation->pos() + QPointF(7, -9));
			designation->forceMovedByUser(true);
			DynamicElementTextItem *tag = plant.first->dynamicTextItems().first();
			tag->setPos(tag->pos() + QPointF(15, -40));

			const QPointF at = plant.first->pos(), tag_at = tag->pos(), designation_at = designation->pos();
			const QList<QPointF> route = plant.side->scenePoints(), other = plant.top->scenePoints();
			const QString before = plant.xml();
			QVERIFY(plant.resize(plant.first, 240, 250));
			const QDomDocument larger = stretched(tank(), 240, 250);
			isSound(plant.first, larger);
			if (QTest::currentTestFailed()) return;
			QCOMPARE(plant.first->pos(), at);
			QCOMPARE(plant.first->location().collectionPath(false), QStringLiteral("import/tanks/240x250/tank.elmt"));
			QCOMPARE(plant.first->location().uuid(), ElementStretch::uuidAt(plant.tank_location.uuid(), QSizeF(240, 250)));
			QCOMPARE(plant.first->elementData().m_stretch.origin, QStringLiteral("import/tanks/tank.elmt"));
			QCOMPARE(plant.second->location(), plant.tank_location);
			const QString after = plant.xml();
			QVERIFY(after != before);

			plant.folio->undoStack().undo();
			isSound(plant.first, document(tank()));
			if (QTest::currentTestFailed()) return;
			QCOMPARE(tag->pos(), tag_at);
			QCOMPARE(designation->pos(), designation_at);
			QCOMPARE(plant.side->scenePoints(), route);
			QCOMPARE(plant.top->scenePoints(), other);
			QCOMPARE(plant.xml(), before);
			plant.folio->undoStack().redo();
			QCOMPARE(plant.xml(), after);
		}

			// Always worked out from the symbol: the way to a size does not
			// count, and the size of the symbol is the symbol
		void aSizeDoesNotDependOnTheOneBefore()
		{
			Plant plant;
			for (const QSizeF &size : {QSizeF(80, 50), QSizeF(300, 400), QSizeF(100, 90)}) {
				QVERIFY(plant.resize(plant.first, size.width(), size.height()));
				isSound(plant.first, stretched(tank(), size.width(), size.height()));
				if (QTest::currentTestFailed()) return;
			}
				//The same size, by another way: the same copy
			const int count = plant.project.embeddedElementCollection()->elementsLocation().size();
			QVERIFY(plant.resize(plant.second, 100, 90));
			QCOMPARE(plant.second->location(), plant.first->location());
			QCOMPARE(plant.project.embeddedElementCollection()->elementsLocation().size(), count);
			QVERIFY(plant.resize(plant.first, 160, 150));
			QCOMPARE(plant.first->location(), plant.tank_location);
			isSound(plant.first, document(tank()));
		}

			// An untouched text goes where the symbol has it; one of another
			// size, as the project may ask, keeps its place in the body
		void theTextsFollow()
		{
			Plant plant;
			DynamicElementTextItem *tag = plant.first->dynamicTextItems().first();
			DynamicElementTextItem *large = plant.second->dynamicTextItems().first();
			QFont font = large->font();
			font.setPointSizeF(14);
			large->setFont(font);
			const QPointF from = middle(large);
			QVERIFY(plant.resize(plant.first, 160, 300));
			QVERIFY(plant.resize(plant.second, 160, 300));
			const QDomElement text = parts(stretched(tank(), 160, 300), QStringLiteral("dynamic_text")).first();
			QCOMPARE(tag->pos(), QPointF(real(text, "x"), real(text, "y")));
				//From 70 down to the bottom: twice as far
			QVERIFY(qAbs(middle(large).x() - from.x()) < 0.01);
			QVERIFY(qAbs(middle(large).y() - (70 - 2 * (70 - from.y()))) < 0.01);
			QCOMPARE(large->font().pointSizeF(), 14.0);
		}

			// Refused with the reason, nothing changed, nothing to undo
		void nozzlesWhichWouldMeetAreRefused()
		{
			Plant plant;
			const QString before = plant.xml();
			const int steps = plant.folio->undoStack().count();
			QString refusal;
			QVERIFY(!plant.resize(plant.first, 40, 150, &refusal));
			QVERIFY2(refusal.contains(QStringLiteral("nozzles N7 and N8")), qPrintable(refusal));
			QCOMPARE(plant.xml(), before);
			QCOMPARE(plant.folio->undoStack().count(), steps);
				//The size it has is no change, and no refusal
			QVERIFY(!plant.resize(plant.first, 163, 148, &refusal));
			QVERIFY(refusal.isEmpty());
			plant.project.setReadOnly(true);
			QVERIFY(!plant.resize(plant.first, 240, 250));
		}

			// An outline without terminals stretches too, and only so: not
			// drawn bigger as a whole on top of it
			// A retention basin, its nozzles hidden, may be as low as wanted;
			// they come back once there is room for them
		void nozzlesHiddenDoNotLimitTheSize()
		{
			QString basin = tank(tankStretch() + QStringLiteral(
				"<options><option name=\"nozzles\" default=\"yes\"><names><name lang=\"en\">Nozzles</name></names>"
				"<value name=\"yes\"/><value name=\"no\"/></option></options>"));
			basin.replace(QStringLiteral("medium=\"pipe\" "), QStringLiteral("medium=\"pipe\" show_if=\"nozzles=yes\" "));
			Plant plant(basin);
			const QString option = QStringLiteral("nozzles"), yes = QStringLiteral("yes"), no = QStringLiteral("no");
			QString refusal;
			QVERIFY(!plant.resize(plant.first, 160, 20, &refusal));
			QVERIFY(!refusal.isEmpty());

			QUndoCommand *undo = ElementOptionsWidget::choose({plant.first}, option, no, &refusal);
			QVERIFY(undo);
			plant.folio->undoStack().push(undo);
			QVERIFY(plant.resize(plant.first, 160, 20));
			QVERIFY(!ElementOptionsWidget::choose({plant.first}, option, yes, &refusal));
			QVERIFY2(refusal.contains(QStringLiteral("same place")), qPrintable(refusal));
			QVERIFY(plant.resize(plant.first, 160, 80));
			undo = ElementOptionsWidget::choose({plant.first}, option, yes, &refusal);
			QVERIFY2(undo, qPrintable(refusal));
			plant.folio->undoStack().push(undo);

				//With a pipe they are not hidden
			plant.join();
			QVERIFY(!ElementOptionsWidget::choose({plant.first}, option, no, &refusal));
			QVERIFY2(refusal.contains(QStringLiteral("nozzle N")), qPrintable(refusal));
		}

		void aSymbolWithoutTerminals()
		{
			const QString outline = definition(
				QStringLiteral("width=\"100\" height=\"60\" hotspot_x=\"50\" hotspot_y=\"50\""),
				QStringLiteral("<stretch><x from=\"-40\" to=\"40\"/><y from=\"-40\" to=\"0\"/></stretch>"),
				QStringLiteral("<rect x=\"-40\" y=\"-40\" width=\"80\" height=\"40\" rx=\"0\" ry=\"0\" "
							   "style=\"line-style:normal;line-weight:normal;filling:none;color:black\" antialias=\"true\"/>"));
			Plant plant(outline);
			QVERIFY(!plant.first->canBeScaled());
			QVERIFY(plant.resize(plant.first, 200, 120));
			QCOMPARE(plant.first->size(), QSize(220, 140));
			QVERIFY(plant.first->boundingRect().contains(QRectF(-100, -120, 200, 120)));
			plant.folio->undoStack().undo();
			QCOMPARE(plant.first->size(), QSize(100, 60));
		}

			// Saved and opened again: the size, the pipes, and a size more
		void theSizeIsKeptByTheFile()
		{
			QTemporaryDir dir;
			for (const QString &suffix : {QStringLiteral(".qet"), QStringLiteral(".qetz"), QStringLiteral(".qetdb")}) {
				Plant plant;
				plant.join();
				QVERIFY(plant.resize(plant.first, 240, 250));
				const QUuid uuid = plant.first->uuid();
				const QList<QPointF> route = plant.side->scenePoints();
				const QString path = dir.filePath(QStringLiteral("plant") + suffix);
				plant.project.setFilePath(path);
				QVERIFY(plant.project.write().isOk());

				QETProject opened(path);
				QCOMPARE(opened.state(), QETProject::Ok);
				Diagram *folio = opened.folios().last();
				folio->ensureLoaded();
				Element *found = nullptr;
				for (Element *element : folio->elements())
					if (element->uuid() == uuid) found = element;
				QVERIFY2(found, qPrintable(suffix));
				isSound(found, stretched(tank(), 240, 250));
				if (QTest::currentTestFailed()) return;
				QCOMPARE(Plant::named(found, "N4")->conductors().size(), 1);
				QCOMPARE(Plant::named(found, "N4")->conductors().first()->scenePoints(), route);
				QUndoCommand *undo = StretchElementCommand::toSize(found, QSizeF(160, 150));
				QVERIFY(undo);
				folio->undoStack().push(undo);
				QCOMPARE(found->location().collectionPath(false), QStringLiteral("import/tanks/tank.elmt"));
			}
		}

			// The project cleaned under the undo stack: the symbols come back
		void aCleanedProjectTakesTheSymbolsBack()
		{
			Plant plant;
			QVERIFY(plant.resize(plant.first, 240, 250));
			QVERIFY(plant.resize(plant.second, 240, 250));
			auto *collection = plant.project.embeddedElementCollection();
			QVERIFY(collection->removeElement(plant.tank_location.collectionPath(false)));
				//Without the symbol it was made from, a copy keeps its size
			QString refusal;
			QVERIFY(StretchElementCommand::origin(plant.first).isNull());
			QVERIFY(!plant.resize(plant.first, 300, 300, &refusal));
			QCOMPARE(refusal, StretchElementCommand::noOriginText());

			plant.folio->undoStack().undo();
			QVERIFY(plant.tank_location.exist());
			isSound(plant.second, document(tank()));
			if (QTest::currentTestFailed()) return;
			plant.folio->undoStack().undo();
			collection->cleanUnusedElement();
			collection->cleanUnusedDirectory();
			plant.folio->undoStack().redo();
			isSound(plant.first, stretched(tank(), 240, 250));
		}

			// The symbol a used copy was made from is not cleaned away, on a
			// folio built or not; it is with the last copy
		void theSymbolOfACopyIsNotUnused()
		{
			QTemporaryDir dir;
			const QString path = dir.filePath(QStringLiteral("tanks.qet"));
			{
				Plant plant;
				QVERIFY(plant.resize(plant.first, 240, 250));
				QVERIFY(plant.resize(plant.second, 240, 250));
				QCOMPARE(plant.project.unusedElements(), QList<ElementsLocation>());
				plant.project.embeddedElementCollection()->cleanUnusedElement();
				QVERIFY(plant.tank_location.exist());
				QVERIFY(plant.resize(plant.first, 300, 300));
				plant.folio->undoStack().undo();
					//The copy nobody uses, not the symbol
				QCOMPARE(plant.project.unusedElements().size(), 1);
				QCOMPARE(plant.project.unusedElements().first().collectionPath(false),
						 QStringLiteral("import/tanks/300x300/tank.elmt"));
				plant.project.embeddedElementCollection()->cleanUnusedElement();
				plant.project.setFilePath(path);
				QVERIFY(plant.project.write().isOk());
				plant.folio->removeItem(plant.first);
				plant.folio->removeItem(plant.second);
				QCOMPARE(plant.project.unusedElements().size(), 2);
				delete plant.first;
				delete plant.second;
			}
			QETProject again(path);
			QCOMPARE(again.unusedElements(), QList<ElementsLocation>());
		}

			// The symbol changed in the library: its copies are made again at
			// their size; its insertion point moved, the tanks stay in place
		void aCopyFollowsItsSymbol_data()
		{
			QTest::addColumn<int>("down");
			QTest::newRow("drawing") << 0;
			QTest::newRow("insertion point") << 70;
		}
		void aCopyFollowsItsSymbol()
		{
			QFETCH(int, down);
			Plant plant;
			plant.join();
			QVERIFY(plant.resize(plant.first, 240, 250));
			const QList<QPointF> pipe = plant.side->scenePoints();
			const ElementsLocation copy = plant.first->location();

				//One more line across the tank, and the whole drawing moved up
			QDomDocument changed = document(tank(tankStretch(), line(-80, 0, 80, 0)));
			if (down) movedUp(changed, down);
			QDir library(QETApp::customElementsDir());
			QVERIFY(library.mkpath(QStringLiteral("tanks")));
			QFile file(library.filePath(QStringLiteral("tanks/tank.elmt")));
			QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
			file.write(changed.toByteArray());
			file.close();

			const auto outdated = plant.project.outdatedElements();
			QCOMPARE(outdated.size(), 1);
			const auto copies = plant.project.updateElement(outdated.first(), true);
			QVERIFY(file.remove());
			QCOMPARE(copies.size(), 1);
			QCOMPARE(copies.first().location, copy);

			const QDomDocument expected = ElementStretch::stretched(changed.documentElement(), QSizeF(240, 250));
			QCOMPARE(copy.xml().elementsByTagName(QStringLiteral("line")).size(), 1);
			QCOMPARE(copy.uuid(), ElementStretch::uuidAt(plant.tank_location.uuid(), QSizeF(240, 250)));
			for (Element *element : {plant.first, plant.second}) {
				auto result = element->reloadPicture(true);
				if (down) {
					QCOMPARE(result, Element::ReloadPictureResult::GeometryChanged);
					QVERIFY(element->followMovedOrigin());
					result = element->reloadPicture(true);
				}
				QCOMPARE(result, Element::ReloadPictureResult::Reloaded);
			}
			isSound(plant.first, expected);
			if (QTest::currentTestFailed()) return;
			isSound(plant.second, changed);
			if (QTest::currentTestFailed()) return;
			QCOMPARE(plant.first->pos(), QPointF(300, 400 + down));
			QCOMPARE(plant.side->scenePoints(), pipe);

				//Still a copy of it: back to its size, then to another
			QVERIFY(plant.resize(plant.first, 160, 150));
			QCOMPARE(plant.first->location(), plant.tank_location);
			QVERIFY(plant.resize(plant.first, 300, 300));
			isSound(plant.first, ElementStretch::stretched(changed.documentElement(), QSizeF(300, 300)));
			if (QTest::currentTestFailed()) return;

				//And the pipes find their nozzles in the file
			QTemporaryDir dir;
			const QString path = dir.filePath(QStringLiteral("tanks.qet"));
			plant.project.setFilePath(path);
			QVERIFY(plant.project.write().isOk());
			QETProject again(path);
			QCOMPARE(again.diagrams().first()->conductors().size(), 2);
		}

			// The symbol of the project saved in the editor: the same, and the
			// placed tanks are drawn again
		void aCopyFollowsTheEditor()
		{
			Plant plant;
			QVERIFY(plant.resize(plant.first, 240, 250));
			const QDomElement before = plant.tank_location.xml().cloneNode(true).toElement();
			QDomDocument changed = document(tank());
			changed.documentElement().setAttribute(QStringLiteral("width"), 200);
			changed.documentElement().setAttribute(QStringLiteral("hotspot_x"), 100);
			QVERIFY(plant.tank_location.setXml(changed));
			QETElementEditor::redrawPlacedElements(plant.tank_location, before);
			isSound(plant.second, changed);
			if (QTest::currentTestFailed()) return;
			isSound(plant.first, ElementStretch::stretched(changed.documentElement(), QSizeF(240, 250)));
			if (QTest::currentTestFailed()) return;

				//A symbol which does not stretch any more: the copy stays
			const QString kept = plant.project.resizedCopies(plant.tank_location).first().xml()
					.attribute(QStringLiteral("width"));
			QVERIFY(plant.tank_location.setXml(document(tank(QString()))));
			QCOMPARE(plant.project.updateResizedCopies(plant.tank_location).size(), 0);
			QCOMPARE(plant.first->location().xml().attribute(QStringLiteral("width")), kept);
			QVERIFY(StretchElementCommand::origin(plant.first).isNull());
		}

			// Taken from the library when it is there as it was
		void theSymbolIsFoundInTheLibrary()
		{
			Plant plant;
			QVERIFY(plant.resize(plant.first, 240, 250));
			QVERIFY(plant.resize(plant.second, 240, 250));
			QVERIFY(plant.project.embeddedElementCollection()->removeElement(
						plant.tank_location.collectionPath(false)));

			QDir library(QETApp::customElementsDir());
			QVERIFY(library.mkpath(QStringLiteral("tanks")));
			QFile file(library.filePath(QStringLiteral("tanks/tank.elmt")));
			const auto write = [&file](const QString &xml) {
				return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(xml.toUtf8()) > 0
						&& (file.close(), true);
			};
				//Another symbol since: not this one
			QVERIFY(write(tank().replace(QStringLiteral("5a000000"), QStringLiteral("5b000000"))));
			QVERIFY(StretchElementCommand::origin(plant.first).isNull());
			QVERIFY(write(tank()));
			QVERIFY(plant.resize(plant.first, 300, 300));
			isSound(plant.first, stretched(tank(), 300, 300));
			if (QTest::currentTestFailed()) return;
			QVERIFY(plant.resize(plant.first, 160, 150));
			QCOMPARE(plant.first->location(), plant.tank_location);
			QVERIFY(file.remove());
		}

			// Another symbol where the copy would go: a folder beside it
		void theFolderOfACopyIsTaken()
		{
			Plant plant;
			auto *collection = plant.project.embeddedElementCollection();
			NamesList names;
			names.addName(QStringLiteral("en"), QStringLiteral("240x250"));
			collection->createDir(QStringLiteral("import/tanks"), QStringLiteral("240x250"), names);
			collection->addElementDefinition(QStringLiteral("import/tanks/240x250"), QStringLiteral("tank"),
											 document(vessel()).documentElement());
			QVERIFY(plant.resize(plant.first, 240, 250));
			QCOMPARE(plant.first->location().collectionPath(false), QStringLiteral("import/tanks/240x250-2/tank.elmt"));
			isSound(plant.first, stretched(tank(), 240, 250));
		}

			// The boxes of the properties: mm of paper, rounded, one undo step
			// for several clicks, the same boxes afterwards
		void theBoxesOfTheProperties()
		{
			Plant plant(tank(QStringLiteral("<stretch><x from=\"-80\" to=\"80\"/>"
											"<y from=\"-80\" to=\"70\" beyond=\"30\"/></stretch>")));
			plant.project.setScale(QETProject::Scale::Mm);
			plant.project.setModuleMm(2);
			QVERIFY(ElementOptionsWidget::hasOptions(plant.first));
			ElementOptionsWidget tab(plant.first);
			QDoubleSpinBox *width = tab.widthBox(), *height = tab.heightBox();
			QVERIFY(width && height && width->isEnabled() && height->isEnabled());
			QCOMPARE(width->value(), 32.0);
			QCOMPARE(height->value(), 36.0);
			QCOMPARE(width->singleStep(), 4.0);
			QCOMPARE(height->singleStep(), 2.0);
			QCOMPARE(width->text(), QStringLiteral("32 mm"));
			QVERIFY(width->toolTip().contains(QStringLiteral("4 mm")));
			const int steps = plant.folio->undoStack().index();

				//Typed, between two sizes
			width->setValue(49);
			emit width->editingFinished();
			QCOMPARE(plant.first->elementData().m_stretch.size(), QSizeF(240, 150));
			QCOMPARE(tab.widthBox(), width);
			QCOMPARE(width->value(), 48.0);
			QCOMPARE(tab.typeList()->count(), 1);
			QCOMPARE(tab.types().first(), plant.first->location());
				//The bottom stays, the heads are counted
			height->setValue(50);
			emit height->editingFinished();
			QCOMPARE(plant.first->elementData().m_stretch.size(), QSizeF(240, 220));
			QCOMPARE(plant.folio->undoStack().index(), steps + 2);

				//Three clicks on the arrow: one step, once they stop
			for (int i = 0 ; i < 3 ; ++i) height->stepUp();
			QCOMPARE(plant.folio->undoStack().index(), steps + 2);
			QTRY_COMPARE(plant.folio->undoStack().index(), steps + 3);
			QCOMPARE(plant.first->elementData().m_stretch.size(), QSizeF(240, 250));

			plant.folio->undoStack().undo();
			QCOMPARE(height->value(), 50.0);
			plant.folio->undoStack().undo();
			plant.folio->undoStack().undo();
			QCOMPARE(width->value(), 32.0);
			QCOMPARE(height->value(), 36.0);

				//Refused: the box shows the size kept, a bubble says why
			width->setValue(8);
			emit width->editingFinished();
			QCOMPARE(plant.folio->undoStack().index(), steps);
			QCOMPARE(width->value(), 32.0);
			QTRY_VERIFY(QToolTip::text().contains(QStringLiteral("N7")));

				//A size still waiting goes to the symbol it was typed for
			width->setValue(40);
			tab.setElement(plant.second);
			QCOMPARE(plant.first->elementData().m_stretch.size(), QSizeF(200, 150));
			QCOMPARE(tab.widthBox()->value(), 32.0);

			plant.project.setReadOnly(true);
			tab.updateUi();
			QVERIFY(!tab.widthBox()->isEnabled());
		}

			// "Change type": the lines are those of the new symbol
		void anotherTypeHasItsOwnLines()
		{
			const auto pid = [](QString symbol) {
				return symbol.replace(QStringLiteral("link_type=\"simple\""),
									  QStringLiteral("link_type=\"simple\" pid_family=\"equipment\""));
			};
			Plant plant(pid(tank()));
			plant.project.embeddedElementCollection()->addElementDefinition(
				QStringLiteral("import/tanks"), QStringLiteral("fixed"), document(pid(tank(QString()))).documentElement());
			const ElementsLocation fixed(QStringLiteral("import/tanks/fixed.elmt"), &plant.project);
			QVERIFY(plant.first->changeLocation(fixed));
			QVERIFY(plant.first->elementData().m_stretch.isEmpty());
			QVERIFY(!plant.resize(plant.first, 240, 250));
			QVERIFY(plant.first->changeLocation(plant.tank_location));
			QVERIFY(plant.resize(plant.first, 240, 250));
		}

		void noBoxForAnotherSymbol()
		{
			Plant plant(tank(QString()));
			ElementOptionsWidget tab(plant.first);
			QVERIFY(!tab.widthBox() && !tab.heightBox());
			Plant high(tank(QStringLiteral("<stretch><y from=\"-80\" to=\"70\"/></stretch>")));
			ElementOptionsWidget other(high.first);
			QVERIFY(!other.widthBox() && other.heightBox());
			QVERIFY(!tab.sizeButton() && other.sizeButton());
		}

		void theOppositeSideStays_data()
		{
			QTest::addColumn<int>("edges");
			QTest::addColumn<int>("rotation");
			QTest::addColumn<bool>("mirror");
			const QList<std::pair<const char *, Qt::Edges>> handles {
				{"top left", Qt::TopEdge | Qt::LeftEdge}, {"top", Qt::TopEdge}, {"top right", Qt::TopEdge | Qt::RightEdge},
				{"right", Qt::RightEdge}, {"bottom right", Qt::BottomEdge | Qt::RightEdge}, {"bottom", Qt::BottomEdge},
				{"bottom left", Qt::BottomEdge | Qt::LeftEdge}, {"left", Qt::LeftEdge}};
			for (const auto &handle : handles) {
				QTest::addRow("%s", handle.first) << int(handle.second.toInt()) << 0 << false;
				QTest::addRow("%s, lying", handle.first) << int(handle.second.toInt()) << 90 << false;
				QTest::addRow("%s, mirrored", handle.first) << int(handle.second.toInt()) << 0 << true;
				QTest::addRow("%s, lying and mirrored", handle.first) << int(handle.second.toInt()) << 270 << true;
			}
		}

			// A handle dragged away from the tank: a frame first, then the size
			// on release; the side opposite to the handle does not move
		void theOppositeSideStays()
		{
			QFETCH(int, edges);
			QFETCH(int, rotation);
			QFETCH(bool, mirror);
			const Qt::Edges dragged = Qt::Edges::fromInt(edges);
			const int across = dragged & Qt::LeftEdge ? -1 : dragged & Qt::RightEdge ? 1 : 0;
			const int down = dragged & Qt::TopEdge ? -1 : dragged & Qt::BottomEdge ? 1 : 0;
			Plant plant(tank(), rotation, mirror);
			plant.join();
			Element *tank_ = plant.first;
			ElementSizeHandles *handles = ElementSizeHandles::start(tank_);
			QVERIFY(handles && tank_->isSelected());
			QCOMPARE(ElementSizeHandles::on(plant.folio), handles);

				//Where a side of the body is on the folio
			const auto corner = [tank_](int x, int y) {
				const ElementStretch now = tank_->elementData().m_stretch;
				const QRectF body(QPointF(now.horizontal.from, now.vertical.from),
								  QPointF(now.horizontal.to, now.vertical.to));
				return tank_->mapToScene(body.center() + QPointF(x * body.width() / 2, y * body.height() / 2));
			};
			const auto same = [](const QPointF &a, const QPointF &b) { return QLineF(a, b).length() < 0.01; };
			QetGraphicsHandlerItem *handle = handles->handle(dragged);
			QVERIFY(handle && same(handle->scenePos(), corner(across, down)));
			const QPointF kept = corner(-across, -down);
			const QList<QPointF> route = plant.side->scenePoints();
			const QString before = plant.xml();
			const int steps = plant.folio->undoStack().count();

				//45 away across, 33 away down: two steps of width, three of height
			const QPointF from = handle->scenePos();
			const QPointF to = from + tank_->mapToScene(across * 45, down * 33) - tank_->mapToScene(0, 0);
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, from);
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, to);
			QCOMPARE(plant.xml(), before);
			QVERIFY(!handles->sizeText().isEmpty());
			QVERIFY(handles->boundingRect().contains(kept));
			mouse(plant.folio, QEvent::GraphicsSceneMouseRelease, to);
			QVERIFY(handles->sizeText().isEmpty());

			const QSizeF size(160 + 40 * qAbs(across), 150 + 30 * qAbs(down));
			QCOMPARE(tank_->elementData().m_stretch.size(), size);
			QVERIFY(same(corner(-across, -down), kept));
			QVERIFY(same(handle->scenePos(), corner(across, down)));
			QCOMPARE(std::fmod(tank_->x(), 10), 0.0);
			QCOMPARE(std::fmod(tank_->y(), 10), 0.0);
			isSound(tank_, stretched(tank(), size.width(), size.height()));
			if (QTest::currentTestFailed()) return;
				//N4, on the side which stays: its pipe is not drawn again
			if (dragged == Qt::LeftEdge) QCOMPARE(plant.side->scenePoints(), route);
			QCOMPARE(plant.folio->undoStack().count(), steps + 1);
			const QString after = plant.xml();

				//One step, which the handles follow
			plant.folio->undoStack().undo();
			QCOMPARE(plant.xml(), before);
			QCOMPARE(ElementSizeHandles::on(plant.folio), handles);
			QVERIFY(same(handle->scenePos(), from));
			plant.folio->undoStack().redo();
			QCOMPARE(plant.xml(), after);
			QVERIFY(same(handle->scenePos(), corner(across, down)));
		}

			// Escape gives up the drag, then ends; Enter ends
		void theKeysOfTheHandles()
		{
			Plant plant;
			const QString before = plant.xml();
			const int steps = plant.folio->undoStack().count();
			QPointer<ElementSizeHandles> handles = ElementSizeHandles::start(plant.first);
			QVERIFY(handles);
			const QPointF from = handles->handle(Qt::RightEdge)->scenePos();
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, from);
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, from + QPointF(60, 0));
			QVERIFY(key(plant.folio, Qt::Key_Escape));
			QCOMPARE(ElementSizeHandles::on(plant.folio), handles.data());
			QVERIFY(handles->sizeText().isEmpty());
			QCOMPARE(handles->handle(Qt::RightEdge)->scenePos(), from);
				//The button is still down
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, from + QPointF(80, 0));
			QVERIFY(handles->sizeText().isEmpty());
			mouse(plant.folio, QEvent::GraphicsSceneMouseRelease, from + QPointF(80, 0));
			QCOMPARE(plant.xml(), before);

				//Another key is for the view
			QVERIFY(!key(plant.folio, Qt::Key_A));
			QVERIFY(key(plant.folio, Qt::Key_Escape));
			QVERIFY(!ElementSizeHandles::on(plant.folio) && !plant.folio->keyboardItem());
			QTRY_VERIFY(!handles);
			QVERIFY(plant.first->isSelected());
			QVERIFY(ElementSizeHandles::start(plant.first));
			QVERIFY(key(plant.folio, Qt::Key_Return));
			QVERIFY(!ElementSizeHandles::on(plant.folio));
				//A click on a handle changes nothing
			handles = ElementSizeHandles::start(plant.first);
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, from);
			mouse(plant.folio, QEvent::GraphicsSceneMouseRelease, from);
			QCOMPARE(plant.xml(), before);
			QCOMPARE(plant.folio->undoStack().count(), steps);
		}

			// Shown when asked, not by the selection; gone with it
		void theHandlesGoWithTheSelection()
		{
			Plant plant;
			const auto shown = [&plant]() {
				const QList<QGraphicsItem *> items = plant.folio->items();
				return std::any_of(items.cbegin(), items.cend(), [](const QGraphicsItem *item) {
					return item->type() == QetGraphicsHandlerItem::Type && item->isVisible()
							&& dynamic_cast<ElementSizeHandles *>(item->parentItem());
				});
			};
			plant.first->setSelected(true);
			QVERIFY(!shown());
			QCOMPARE(ElementSizeHandles::resizable(plant.folio->selectedItems()), plant.first);
			ElementSizeHandles *handles = ElementSizeHandles::start(plant.first);
			QVERIFY(handles && shown());
			QCOMPARE(ElementSizeHandles::start(plant.first), handles);

				//Another symbol selected too, then another alone
			plant.second->setSelected(true);
			QVERIFY(!shown() && !ElementSizeHandles::on(plant.folio));
			QVERIFY(!ElementSizeHandles::resizable(plant.folio->selectedItems()));
			QVERIFY(ElementSizeHandles::start(plant.second));
			QVERIFY(!plant.first->isSelected());
			QCOMPARE(ElementSizeHandles::start(plant.first)->element(), plant.first);
			QCOMPARE(ElementSizeHandles::on(plant.folio)->element(), plant.first);
				//A click beside
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, {600, 100});
			mouse(plant.folio, QEvent::GraphicsSceneMouseRelease, {600, 100});
			QVERIFY(!shown() && !ElementSizeHandles::on(plant.folio));

				//Moved, the handles follow; taken away, they go
			handles = ElementSizeHandles::start(plant.first);
			const QPointF from = handles->handle(Qt::TopEdge)->scenePos();
			plant.first->setPos(plant.first->pos() + QPointF(50, 20));
			QCOMPARE(handles->handle(Qt::TopEdge)->scenePos(), from + QPointF(50, 20));
			plant.folio->removeItem(plant.first);
			QVERIFY(!shown() && !ElementSizeHandles::on(plant.folio));
			delete plant.first;

			QVERIFY(ElementSizeHandles::start(plant.second));
			plant.project.setReadOnly(true);
			QVERIFY(!ElementSizeHandles::resizable({plant.second}));
		}

			// Nozzles which would meet: the frame comes, the size does not,
			// and a bubble says why
		void aSizeRefusedOnTheFolio()
		{
			Plant plant;
			ElementSizeHandles *handles = ElementSizeHandles::start(plant.first);
			const QString before = plant.xml();
			const int steps = plant.folio->undoStack().count();
			const QPointF from = handles->handle(Qt::RightEdge)->scenePos();
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, from);
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, from - QPointF(120, 0));
			mouse(plant.folio, QEvent::GraphicsSceneMouseRelease, from - QPointF(120, 0));
			QCOMPARE(plant.xml(), before);
			QCOMPARE(plant.folio->undoStack().count(), steps);
			QVERIFY(QToolTip::text().contains(QStringLiteral("N7")));
			QCOMPARE(handles->handle(Qt::RightEdge)->scenePos(), from);

				//Without the symbol it was made from: said before any handle
			handles->finish();
			QVERIFY(plant.resize(plant.first, 240, 250) && plant.resize(plant.second, 240, 250));
			QVERIFY(plant.project.embeddedElementCollection()->removeElement(
						plant.tank_location.collectionPath(false)));
			QString refusal;
			QVERIFY(!ElementSizeHandles::start(plant.first, &refusal));
			QCOMPARE(refusal, StretchElementCommand::noOriginText());
		}

			// The size to come as the boxes say it, the heads counted
		void theSizeIsToldWhileDragging()
		{
			Plant plant(tank(QStringLiteral("<stretch><x from=\"-80\" to=\"80\"/>"
											"<y from=\"-80\" to=\"70\" beyond=\"30\"/></stretch>")));
			plant.project.setScale(QETProject::Scale::Mm);
			plant.project.setModuleMm(2);
			ElementSizeHandles *handles = ElementSizeHandles::start(plant.first);
			const Qt::Edges right = Qt::TopEdge | Qt::RightEdge;
			const QPointF from = handles->handle(right)->scenePos();
			mouse(plant.folio, QEvent::GraphicsSceneMousePress, from);
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, from + QPointF(38, -22));
			QCOMPARE(handles->sizeText(), QStringLiteral("40 × 40 mm"));
				//Not under the minimum, on the other side neither
			mouse(plant.folio, QEvent::GraphicsSceneMouseMove, from + QPointF(-900, 900));
			QCOMPARE(handles->sizeText(), QStringLiteral("4 × 10 mm"));
			key(plant.folio, Qt::Key_Escape);

				//One direction: its two handles, its size alone
			Plant high(tank(QStringLiteral("<stretch><y from=\"-80\" to=\"70\"/></stretch>")));
			high.project.setScale(QETProject::Scale::Mm);
			high.project.setModuleMm(2);
			handles = ElementSizeHandles::start(high.first);
			for (const Qt::Edges edges : {Qt::Edges(Qt::LeftEdge), Qt::Edges(Qt::RightEdge), right})
				QVERIFY(!handles->handle(edges)->isVisible());
			QVERIFY(handles->handle(Qt::BottomEdge)->isVisible());
			const QPointF top = handles->handle(Qt::TopEdge)->scenePos();
			mouse(high.folio, QEvent::GraphicsSceneMousePress, top);
			mouse(high.folio, QEvent::GraphicsSceneMouseMove, top + QPointF(70, -20));
			QCOMPARE(handles->sizeText(), QStringLiteral("34 mm"));
		}

			// The button beside the boxes: in the dock, not in a dialog
		void theButtonOfTheProperties()
		{
			Plant plant;
			ElementOptionsWidget tab(plant.first);
			QVERIFY(tab.sizeButton() && tab.sizeButton()->isHidden());
			tab.setLiveEdit(true);
			QVERIFY(!tab.sizeButton()->isHidden() && tab.sizeButton()->isEnabled());
			tab.sizeButton()->click();
			QVERIFY(ElementSizeHandles::on(plant.folio));
				//A size typed meanwhile: the handles follow
			tab.widthBox()->setValue(tab.widthBox()->value() + 2 * tab.widthBox()->singleStep());
			emit tab.widthBox()->editingFinished();
			QCOMPARE(plant.first->elementData().m_stretch.size(), QSizeF(200, 150));
			QCOMPARE(ElementSizeHandles::on(plant.folio)->handle(Qt::RightEdge)->scenePos().x(), 400.0);
		}
};

QET_APP_TEST_MAIN(tst_elementstretch)
#include "tst_elementstretch.moc"

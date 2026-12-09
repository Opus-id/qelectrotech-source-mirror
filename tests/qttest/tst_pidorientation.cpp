// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "diagramevent/diagrameventaddelement.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidorientation.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "undocommand/mirrorselectioncommand.h"
#include "undocommand/rotateselectioncommand.h"

#include <QDomDocument>
#include <QKeyEvent>
#include <QUndoStack>

// Step 9b-2f: a P&ID symbol has a top, up when it lies, on the left when
// it stands. Space alternates between them while it is placed, and so does
// "Rotate" for a symbol already placed ("Rotate the group" turns as ever);
// M and F are its own mirrors, its flow and its top, placed or not. An
// electrical symbol is left as it ever was.
class tst_pidorientation : public QObject
{
	Q_OBJECT

		// A symbol 40 x 40: N1 (west) and N2 (east) at 10 from its middle,
		// of @p medium ("" for electrical, no medium attribute); @p extra
		// on <definition>; no terminal at all when @p bare
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &medium,
								  const QString &extra, bool bare = false)
	{
		const QString attribute = medium.isEmpty()
				? QString() : QStringLiteral(" medium=\"%1\"").arg(medium);
		const QString terminals = bare ? QString() : QStringLiteral(
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"%1/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"%1/>").arg(attribute);
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %2"
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<rect x=\"-10\" y=\"-10\" width=\"20\" height=\"20\" antialias=\"false\" "
			"style=\"line-style:normal;line-weight:normal;filling:white;color:black\"/>"
			"%3</description></definition>").arg(uuid, extra, terminals));
		return doc.documentElement();
	}

	Diagram *m_folio = nullptr;
	ElementsLocation m_valve, m_electrical, m_conveyor;

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		QETProject *project = m_folio->project();
		project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/pidorientation"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/pidorientation/") + file, project);
	}

	Element *place(const ElementsLocation &location, const QPointF &pos, qreal rotation = 0)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		m_folio->addItem(element);
		element->setPos(pos);
		element->setRotation(rotation);
		return element;
	}

	static void trigger(const char *name)
	{
		QAction *a = QetAppTest::action(QString::fromLatin1(name));
		QVERIFY2(a, name);
		QVERIFY2(a->isEnabled(), name);
		a->trigger();
	}

	void select(const QList<Element *> &elements)
	{
		m_folio->clearSelection();
		for (Element *element : elements) element->setSelected(true);
		QCoreApplication::processEvents();
	}

	static void press(DiagramEventAddElement &event, Qt::Key key)
	{
		QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier);
		event.keyPressEvent(&e);
	}

	private slots:
		void initTestCase()
		{
			QVERIFY(QetAppTest::editor());
			m_folio = QetAppTest::diagram();
			QVERIFY(m_folio);
			m_folio->project()->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("pidorientation"), NamesList());
			QDomDocument a, b, c;
			m_valve = add("valve.elmt", definition(a, "c1111111-1111-1111-1111-111111111111", "pipe",
												   "pid_inline=\"true\" pid_family=\"valve\" "));
			m_electrical = add("electrical.elmt", definition(b, "c2222222-2222-2222-2222-222222222222",
															 QString(), QString()));
			m_conveyor = add("conveyor.elmt", definition(c, "c3333333-3333-3333-3333-333333333333",
														 QString(), "pid_family=\"equipment\" ", true));
			QVERIFY(m_valve.exist() && m_electrical.exist() && m_conveyor.exist());
		}

		void cleanup()
		{
			m_folio->clearSelection();
			m_folio->undoStack().clear();
			for (Element *element : m_folio->elements()) {
				m_folio->removeItem(element);
				delete element;
			}
		}

			// A nozzle, a P&ID family without any terminal: P&ID; lying, a
			// quarter anticlockwise, standing, clockwise
		void whatIsPidAndHowItTurns()
		{
			Element *valve = place(m_valve, QPointF(100, 100));
			Element *wire = place(m_electrical, QPointF(200, 100));
			Element *conveyor = place(m_conveyor, QPointF(300, 100));
			QVERIFY(valve && wire && conveyor);
			QVERIFY(PidOrientation::isPid(valve));
			QVERIFY(!PidOrientation::isPid(wire));
			QVERIFY(PidOrientation::isPid(conveyor));
			QVERIFY(!PidOrientation::isPid(nullptr));
			for (const int angle : {0, 180, -180, 360}) {
				valve->setRotation(angle);
				QVERIFY(!PidOrientation::isStanding(valve));
				QCOMPARE(PidOrientation::uprightTurn(valve), -90);
			}
			for (const int angle : {90, 270, -90, 450}) {
				valve->setRotation(angle);
				QVERIFY(PidOrientation::isStanding(valve));
				QCOMPARE(PidOrientation::uprightTurn(valve), 90);
			}
		}

			// Placed: Space from lying to standing, its top on the left, and
			// back; its top on the right (from 90) lies with its top down
		void spaceWhilePlacing()
		{
			DiagramEventAddElement event(m_valve, m_folio, QPointF(100, 300));
			Element *pending = event.pendingElement();
			QVERIFY(pending);
			QCOMPARE(pending->orientation(), 0);
			press(event, Qt::Key_Space);
			QCOMPARE(pending->orientation(), 3);
				// never a negative rotation: saved as orientation="-1"
			QVERIFY(pending->rotation() >= 0);
				// N1, west lying, at the bottom: its flow from bottom to top
			QCOMPARE(pending->terminals().first()->orientation(), Qet::South);
			press(event, Qt::Key_Space);
			QCOMPARE(pending->orientation(), 0);
			QVERIFY(!pending->isMirrored());
			pending->setRotation(90);
			press(event, Qt::Key_Space);
			QCOMPARE(pending->orientation(), 2);
			press(event, Qt::Key_Space);
			QCOMPARE(pending->orientation(), 1);
		}

			// Placed and standing, M reverses its flow, F puts its top on the
			// right: its own mirrors, not those of the folio
		void mAndFWhilePlacingStanding()
		{
			DiagramEventAddElement event(m_valve, m_folio, QPointF(100, 500));
			Element *pending = event.pendingElement();
			press(event, Qt::Key_Space);
			press(event, Qt::Key_M);
			QVERIFY(pending->hasHorizontalMirror());
			QVERIFY(!pending->hasVerticalMirror());
			QCOMPARE(pending->terminals().first()->orientation(), Qet::North);
			press(event, Qt::Key_F);
			QVERIFY(pending->hasVerticalMirror());
			QCOMPARE(pending->orientation(), 3);
				// Space keeps both: lying, its flow reversed, its top down
			press(event, Qt::Key_Space);
			QCOMPARE(pending->orientation(), 0);
			QVERIFY(pending->hasHorizontalMirror() && pending->hasVerticalMirror());
		}

			// An electrical symbol: Space a quarter clockwise, as ever; M and
			// F left to the editor
		void electricalWhilePlacingAsEver()
		{
			DiagramEventAddElement event(m_electrical, m_folio, QPointF(100, 700));
			Element *pending = event.pendingElement();
			QVERIFY(pending);
			press(event, Qt::Key_Space);
			QCOMPARE(pending->rotation(), 90.0);
			press(event, Qt::Key_Space);
			QCOMPARE(pending->rotation(), 180.0);
			QKeyEvent m(QEvent::KeyPress, Qt::Key_M, Qt::NoModifier);
			QVERIFY(!event.handlesShortcutOverride(&m));
		}

			// "Rotate" on a selection: each P&ID symbol lies or stands in
			// place, each electrical one a quarter clockwise; one undo
		void rotateASelection()
		{
			Element *valve = place(m_valve, QPointF(100, 900));
			Element *wire = place(m_electrical, QPointF(300, 900));
			Element *conveyor = place(m_conveyor, QPointF(500, 900));
			select({valve, wire, conveyor});
			trigger("rotate_selection");
			QCOMPARE(valve->orientation(), 3);
			QVERIFY(valve->rotation() >= 0);
			QCOMPARE(conveyor->orientation(), 3);
			QCOMPARE(wire->orientation(), 1);
			QCOMPARE(valve->pos(), QPointF(100, 900));
			trigger("rotate_selection");
			QCOMPARE(valve->orientation(), 0);
			QCOMPARE(wire->orientation(), 2);
			m_folio->undoStack().undo();
			QTRY_COMPARE(valve->orientation(), 3);
			QTRY_COMPARE(wire->orientation(), 1);
			m_folio->undoStack().undo();
			QTRY_COMPARE(valve->orientation(), 0);
			QVERIFY(valve->rotation() >= 0);
		}

			// "Rotate the group": a quarter clockwise for all, as ever; the
			// command itself, without the option, too
		void rotateTheGroupAsEver()
		{
			Element *valve = place(m_valve, QPointF(100, 1100));
			Element *wire = place(m_electrical, QPointF(300, 1100));
			select({valve, wire});
			trigger("rotate_group_selection");
			QCOMPARE(valve->orientation(), 1);
			QCOMPARE(wire->orientation(), 1);

			select({valve});
			auto *command = new RotateSelectionCommand(m_folio, 90);
			QVERIFY(command->isValid());
			m_folio->undoStack().push(command);
			QCOMPARE(valve->orientation(), 2);
				// asked, but as a group: as ever
			auto *group = new RotateSelectionCommand(m_folio, 90, nullptr, true, true);
			m_folio->undoStack().push(group);
			QCOMPARE(valve->orientation(), 3);
		}

			// The mirrors of the editor on a standing P&ID symbol: its own,
			// as while it is placed; on an electrical one, those of the
			// folio, as ever; the command without the option, as ever
		void mirrorsOfAPlacedSymbol()
		{
			Element *valve = place(m_valve, QPointF(100, 1300), 270);
			Element *wire = place(m_electrical, QPointF(300, 1300), 90);
			select({valve, wire});
			trigger("mirror_horizontal");
			QVERIFY(valve->hasHorizontalMirror());
			QVERIFY(!valve->hasVerticalMirror());
			QVERIFY(wire->hasVerticalMirror());
			QVERIFY(!wire->hasHorizontalMirror());
			QCOMPARE(valve->pos(), QPointF(100, 1300));
			trigger("mirror_vertical");
			QVERIFY(valve->hasVerticalMirror());
			QVERIFY(wire->hasHorizontalMirror());
			m_folio->undoStack().undo();
			m_folio->undoStack().undo();
			QVERIFY(!valve->isMirrored());
			QVERIFY(!wire->isMirrored());

			auto *command = new MirrorSelectionCommand(QList<Element *>{valve}, Qt::Horizontal);
			m_folio->undoStack().push(command);
			QVERIFY(valve->hasVerticalMirror());
			QVERIFY(!valve->hasHorizontalMirror());
		}
};

QET_APP_TEST_MAIN(tst_pidorientation)
#include "tst_pidorientation.moc"

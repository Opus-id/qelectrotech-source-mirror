// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "leaderline.h"
#include "pidcodification.h"
#include "pidinsulation.h"
#include "pidlinedesignation.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/conductortextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "undocommand/resetconductortextscommand.h"

#include <QDomDocument>
#include <QFile>
#include <QGraphicsSceneMouseEvent>
#include <QTemporaryDir>
#include <QUndoStack>

// The text of a conductor moved away from it by hand (step 7b-quater): a
// thin leader line ties it to its conductor, from the distance the project
// gives (none by default, so that a diagram looks and saves as before), ended
// as the project says; and a command puts the texts back in their place,
// leaving the path as it is. For wires and pipes alike.
class tst_textleader : public QObject
{
	Q_OBJECT

		// Two terminals N1 and N2 of the medium @p medium ("" for none)
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &medium)
	{
		const QString attr = medium.isEmpty()
				? QString()
				: QStringLiteral(" medium=\"%1\"").arg(medium);
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%1}\"/><names><name lang=\"en\">S</name></names>"
			"<description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"%2/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"%2/>"
			"</description></definition>").arg(uuid, attr));
		return doc.documentElement();
	}

	QETProject m_project;
	Diagram *m_folio = nullptr;
	ElementsLocation m_electrical, m_pipe;
	qreal m_next_y = 0;

	Element *place(const ElementsLocation &location, const QPointF &pos)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		m_folio->addItem(element);
		element->setPos(pos);
		return element;
	}

		// A horizontal wire with the text "X12", shown
	Conductor *wire()
	{
		m_next_y += 200;
		Element *a = place(m_electrical, QPointF(0, m_next_y));
		Element *b = place(m_electrical, QPointF(300, m_next_y));
		if (!a || !b) return nullptr;
		auto *conductor = new Conductor(a->terminals().at(1), b->terminals().at(0));
		m_folio->addItem(conductor);
		ConductorProperties p = conductor->properties();
		p.text = QStringLiteral("X12");
		p.m_formula.clear();
		p.m_show_text = true;
		conductor->setProperties(p);
		return conductor;
	}

		// A pipe from N2 of a symbol at @p from to N1 of a symbol at @p to,
		// with a line number and a size, so that its designation says them
	Conductor *pipeBetween(const QPointF &from, const QPointF &to)
	{
		Element *a = place(m_pipe, from);
		Element *b = place(m_pipe, to);
		if (!a || !b) return nullptr;
		auto *conductor = new Conductor(a->terminals().at(1), b->terminals().at(0));
		m_folio->addItem(conductor);
		ConductorProperties p = conductor->properties();
		p.m_pipe.line_number = QStringLiteral("L1");
		p.m_pipe.fluid = QStringLiteral("W01");
		p.m_pipe.nominal = PipeDiameter::nominal(80);
		p.m_show_text = true;
		conductor->setProperties(p);
		return conductor;
	}

		// The text of @p conductor moved by hand @p down under its line
	static void moveText(Conductor *conductor, qreal down)
	{
		ConductorTextItem *text = conductor->textItem();
		const QPointF start = conductor->mapFromScene(conductor->terminal1->dockConductor());
		text->setPos(start + QPointF(100, down));
		text->forceMovedByUser(true);
	}

	private slots:
		void initTestCase()
		{
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("leader"), NamesList());
			QDomDocument a;
			m_project.embeddedElementCollection()->addElementDefinition(
						QStringLiteral("import/leader"), QStringLiteral("electrical.elmt"),
						definition(a, "e1111111-1111-1111-1111-111111111111", ""));
			m_electrical = ElementsLocation(QStringLiteral("embed://import/leader/electrical.elmt"), &m_project);
			QVERIFY(m_electrical.exist());
			QDomDocument b;
			m_project.embeddedElementCollection()->addElementDefinition(
						QStringLiteral("import/leader"), QStringLiteral("pipe.elmt"),
						definition(b, "e2222222-2222-2222-2222-222222222222", "pipe"));
			m_pipe = ElementsLocation(QStringLiteral("embed://import/leader/pipe.elmt"), &m_project);
			QVERIFY(m_pipe.exist());
				// the designation of a pipe: its line number
			PidCodification codes = m_project.pidCodification();
			codes.tag_models[PidLineDesignation::modelKey()] = QStringLiteral("{line_number}");
			m_project.setPidCodification(codes);
			m_folio = m_project.addNewDiagram();
		}

		void cleanup()
		{
			m_project.setTextLeaders(0, LeaderLine::End::None);
		}

			// When the text is further from the line than the distance: from
			// the edge of the text nearest to the anchor (where the text stands
			// unmoved) to the anchor; a dot or an arrow at its end
		void thePathTiesTheTextToTheLine()
		{
			const QList<QPointF> line{QPointF(0, 0), QPointF(200, 0)};
			const QPointF middle(100, 0);
			const QRectF text(80, 40, 40, 10);
			QVERIFY(LeaderLine::path(text, line, middle, 0, LeaderLine::End::None, 4).isEmpty());
			QVERIFY(LeaderLine::path(text, line, middle, 50, LeaderLine::End::None, 4).isEmpty());

			const QPainterPath plain = LeaderLine::path(text, line, middle, 20, LeaderLine::End::None, 4);
			QCOMPARE(plain.elementCount(), 2);
			QCOMPARE(QPointF(plain.elementAt(0)), QPointF(100, 40));
			QCOMPARE(QPointF(plain.elementAt(1)), QPointF(100, 0));

				// a plain end may stop short of the line
			const QPainterPath spaced = LeaderLine::path(text, line, middle, 20, LeaderLine::End::None, 4, 3);
			QCOMPARE(spaced.elementCount(), 2);
			QCOMPARE(QPointF(spaced.elementAt(1)), QPointF(100, 3));

			const QPainterPath dot = LeaderLine::path(text, line, middle, 20, LeaderLine::End::Dot, 4, 3);
			QVERIFY(dot.elementCount() > 2);
			QCOMPARE(dot.boundingRect().top(), -2.0);
			const QPainterPath arrow = LeaderLine::path(text, line, middle, 20, LeaderLine::End::Arrow, 4);
			QVERIFY(arrow.elementCount() > 2);
			QVERIFY(arrow.boundingRect().top() >= 0);
				// an arrow stops short of the line too
			const QPainterPath spaced_arrow = LeaderLine::path(text, line, middle, 20,
															   LeaderLine::End::Arrow, 4, 3);
			QCOMPARE(spaced_arrow.boundingRect().top(), 3.0);

				// a text far away beside an end of the line: still to the
				// middle, not to the end
			const QPainterPath beside = LeaderLine::path(QRectF(-60, 40, 40, 10), line, middle, 20,
														 LeaderLine::End::None, 4);
			QCOMPARE(QPointF(beside.elementAt(0)), QPointF(-20, 40));
			QCOMPARE(QPointF(beside.elementAt(1)), middle);
				// a text slid along the line, near it: none
			QVERIFY(LeaderLine::path(QRectF(150, 5, 40, 10), line, middle, 20,
									 LeaderLine::End::None, 4).isEmpty());
				// a text across the line: none
			QVERIFY(LeaderLine::path(QRectF(80, -5, 40, 10), line, middle, 1, LeaderLine::End::None, 4).isEmpty());
			QVERIFY(LeaderLine::fromString(LeaderLine::toString(LeaderLine::End::Dot)) == LeaderLine::End::Dot);
			QVERIFY(LeaderLine::fromString(QStringLiteral("unknown")) == LeaderLine::End::None);
		}

			// D2, 10-d-2: the tip of the leader line of a pipe or a signal
			// line, at the point nearest to the text, keeps 2 mm (8 units)
			// clear of a crossing, a bend and the ends, and out of a symbol
		void theTipKeepsClearOfWhatIsOnTheLine()
		{
			const qreal margin = 8;
			const QPointF none(-1, -1);
			const QList<QPointF> line{QPointF(0, 0), QPointF(200, 0)};
			const QRectF text(90, -40, 20, 10);
				// nothing on the line: straight under the text
			QVERIFY(QLineF(LeaderLine::anchor(text, line, {}, {}, margin, none), QPointF(100, 0)).length()
					< 0.01);
				// a line crossing it there: beside the crossing
			const QPointF beside = LeaderLine::anchor(text, line, {QPointF(100, 0)}, {}, margin, none);
			QCOMPARE(beside.y(), 0.0);
			QVERIFY(qAbs(beside.x() - 100) >= margin - 0.01);
			QVERIFY(qAbs(beside.x() - 100) <= margin + 0.01);
				// a symbol on it there: out of the symbol
			const QPointF out = LeaderLine::anchor(text, line, {}, {QRectF(60, -10, 80, 20)}, margin, none);
			QVERIFY(qAbs(out.x() - 60) < 0.01 || qAbs(out.x() - 140) < 0.01);
				// a text by a bend: never on the bend
			const QList<QPointF> bend{QPointF(0, 0), QPointF(100, 0), QPointF(100, 100)};
			const QPointF by_bend = LeaderLine::anchor(QRectF(110, -30, 20, 10), bend, {}, {}, margin, none);
			QVERIFY(QLineF(by_bend, QPointF(100, 0)).length() >= margin - 0.01);
				// a text beyond an end: never on the end
			const QPointF by_end = LeaderLine::anchor(QRectF(220, -30, 20, 10), line, {}, {}, margin, none);
			QVERIFY(QLineF(by_end, QPointF(200 - margin, 0)).length() < 0.01);
				// no room left: where it was
			QCOMPARE(LeaderLine::anchor(text, {QPointF(0, 0), QPointF(10, 0)}, {}, {}, margin, none), none);
		}

			// On the folio: the leader line of a pipe moved over another pipe
			// crossing it ends beside the crossing, not on it
		void theLeaderOfAPipeEndsBesideACrossing()
		{
			m_project.setTextLeaders(5, LeaderLine::End::None);
			m_next_y += 400;
			const qreal y = m_next_y;
			Conductor *pipe = pipeBetween(QPointF(0, y), QPointF(300, y));
			QVERIFY(pipe);
			Element *up = place(m_pipe, QPointF(150, y - 100));
			Element *down = place(m_pipe, QPointF(150, y + 100));
			QVERIFY(up && down);
			up->setRotation(90);
			down->setRotation(90);
			Terminal *from = nullptr, *to = nullptr;
			for (Terminal *t : up->terminals()) if (t->orientation() == Qet::South) from = t;
			for (Terminal *t : down->terminals()) if (t->orientation() == Qet::North) to = t;
			QVERIFY(from && to);
			auto *crossing = new Conductor(from, to);
			m_folio->addItem(crossing);

			ConductorTextItem *text = pipe->textItem();
			QVERIFY(!text->toPlainText().isEmpty());
			const qreal width = text->boundingRect().width();
			text->setPos(pipe->mapFromScene(QPointF(150 - width / 2, y + 60)));
			text->forceMovedByUser(true);
			pipe->updateLeader();
			const QPainterPath leader = pipe->leaderPath();
			QVERIFY(!leader.isEmpty());
			const QPointF tip = pipe->mapToScene(leader.elementAt(leader.elementCount() - 1));
			QVERIFY2(QLineF(tip, QPointF(150, y)).length() >= 7.9,
					 qPrintable(QStringLiteral("tip at %1, %2").arg(tip.x()).arg(tip.y())));
			QVERIFY(qAbs(tip.x() - 150) <= 8.1);
		}

			// D2, 10-d-2: the designation of a short insulated pipe, written
			// by QET, stands clear of the stubs of its insulation
		void theDesignationStandsClearOfTheStubs()
		{
			m_next_y += 400;
			const qreal y = m_next_y;
				// 40 long: its two stubs of 8 mm, 20 each, cover it
			Conductor *pipe = pipeBetween(QPointF(0, y), QPointF(60, y));
			QVERIFY(pipe);
				// a subsidiary line, 0.5 mm: the line alone pushed its text
				// less far than the band of its stubs reaches
			ConductorProperties p = pipe->properties();
			p.m_pipe.line_kind = PipeProperties::Secondary;
			p.m_pipe.insulation_kind = PipeProperties::Insulation;
			pipe->setProperties(p);
			QPainterPath hatches, dashes;
			pipe->insulationPaths(&hatches, &dashes);
			QVERIFY(!hatches.isEmpty());
			pipe->calculateTextItemPosition();
			ConductorTextItem *text = pipe->textItem();
			QVERIFY(!text->collidesWithPath(text->mapFromItem(pipe, hatches)));
			const QRectF shape = text->mapRectToScene(text->shape().boundingRect());
			QVERIFY2(shape.bottom() <= y - PidInsulation::half_width,
					 qPrintable(QStringLiteral("bottom %1").arg(shape.bottom() - y)));
		}

			// Dragged away with the mouse, the text has its leader line as
			// soon as it is let go, the first time too
		void theFirstMoveDrawsIt()
		{
			m_project.setTextLeaders(5, LeaderLine::End::None);
			Conductor *conductor = wire();
			QVERIFY(conductor);
			ConductorTextItem *text = conductor->textItem();
			QVERIFY(!text->wasMovedByUser());
			QVERIFY(text->flags() & QGraphicsItem::ItemIsMovable);

			QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
			press.setButton(Qt::LeftButton);
			press.setButtons(Qt::LeftButton);
			press.setScenePos(text->sceneBoundingRect().center());
			press.setPos(text->boundingRect().center());
			m_folio->sendEvent(text, &press);
				//the drag, as mouseMoveEvent() places it
			text->setPos(text->pos() + QPointF(0, 80));
			QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
			release.setButton(Qt::LeftButton);
			release.setScenePos(text->sceneBoundingRect().center());
			release.setPos(text->boundingRect().center());
			m_folio->sendEvent(text, &release);

			QVERIFY(text->wasMovedByUser());
			QVERIFY(!conductor->leaderPath().isEmpty());
		}

			// Step 7l: a Ctrl+click on the text of a line adds it to the
			// selection, or takes it out, without moving it
		void aCtrlClickSelectsTheText()
		{
			Conductor *conductor = wire();
			QVERIFY(conductor);
			ConductorTextItem *text = conductor->textItem();
			QVERIFY(text->flags() & QGraphicsItem::ItemIsSelectable);
			Element *other = place(m_electrical, QPointF(0, m_next_y + 100));
			QVERIFY(other);
			m_folio->clearSelection();
			other->setSelected(true);
			const QPointF was = text->pos();
			const int steps = m_folio->undoStack().index();

			auto ctrlClick = [this, text]() {
				const QPointF at = text->sceneBoundingRect().center();
				QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
				press.setButton(Qt::LeftButton);
				press.setButtons(Qt::LeftButton);
				press.setModifiers(Qt::ControlModifier);
				press.setScenePos(at);
				press.setButtonDownScenePos(Qt::LeftButton, at);
				press.setPos(text->mapFromScene(at));
				m_folio->sendEvent(text, &press);
				QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
				release.setButton(Qt::LeftButton);
				release.setModifiers(Qt::ControlModifier);
				release.setScenePos(at);
				release.setButtonDownScenePos(Qt::LeftButton, at);
				release.setPos(text->mapFromScene(at));
				m_folio->sendEvent(text, &release);
			};
			ctrlClick();
			QVERIFY(text->isSelected());
			QVERIFY(other->isSelected());
			QCOMPARE(text->pos(), was);
			QCOMPARE(m_folio->undoStack().index(), steps);

			ctrlClick();
			QVERIFY(!text->isSelected());
			QVERIFY(other->isSelected());
			m_folio->clearSelection();
		}

			// None by default; drawn from the distance of the project, for a
			// text moved by hand only; it follows the setting and the text
		void aMovedTextIsTiedToItsWire()
		{
			Conductor *conductor = wire();
			QVERIFY(conductor);
			moveText(conductor, 60);
			QVERIFY(conductor->leaderPath().isEmpty());

			m_project.setTextLeaders(5, LeaderLine::End::None);
			QVERIFY(!conductor->leaderPath().isEmpty());
				// to the middle of the wire, where its text stands unmoved; a
				// plain end stops 0.5 mm short of the edge of the wire
			const QPainterPath leader = conductor->leaderPath();
			const QPointF end = leader.elementAt(leader.elementCount() - 1);
			const QPointF middle = conductor->mapFromScene((conductor->terminal1->dockConductor()
															+ conductor->terminal2->dockConductor()) / 2);
			const qreal clearance = conductor->properties().lineWidth() / 2 + 2;
			QVERIFY(qAbs(QLineF(end, middle).length() - clearance) < 0.01);
				// a dot ends on it
			m_project.setTextLeaders(5, LeaderLine::End::Dot);
			QVERIFY(conductor->leaderPath().contains(middle));
			m_project.setTextLeaders(5, LeaderLine::End::None);

				// near the wire again: none; further than 5 mm: one
			moveText(conductor, 10);
			QVERIFY(conductor->leaderPath().isEmpty());
			moveText(conductor, 60);
			QVERIFY(!conductor->leaderPath().isEmpty());
				// a text placed by its wire never has one
			conductor->textItem()->forceMovedByUser(false);
			QVERIFY(conductor->leaderPath().isEmpty());
		}

			// Written only when on; read back
		void theSettingIsSavedOnlyWhenOn()
		{
			auto has = [this]() {
				return !m_project.toXml().documentElement()
						.firstChildElement(QStringLiteral("text_leaders")).isNull();
			};
			QVERIFY(!has());
			m_project.setTextLeaders(5, LeaderLine::End::Dot);
			QVERIFY(has());

			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("leaders.qet"));
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write(m_project.toXml().toByteArray());
			file.close();
			QETProject read(path);
			QCOMPARE(read.textLeaderDistance(), 5.0);
			QVERIFY(read.textLeaderEnd() == LeaderLine::End::Dot);

			m_project.setTextLeaders(0, LeaderLine::End::Dot);
			QVERIFY(!has());
		}

			// The texts moved go back in their place, the path is kept; one
			// undo step puts them back where they were
		void theTextsGoBackInTheirPlace()
		{
			Conductor *moved = wire();
			Conductor *placed = wire();
			QVERIFY(moved && placed);
			const QPointF origin = moved->textItem()->pos();
			moveText(moved, 60);
			const QPointF away = moved->textItem()->pos();
			QVERIFY(away != origin);
			QVERIFY(ResetConductorTextsCommand::canReset({moved, placed}));
			QVERIFY(!ResetConductorTextsCommand::canReset({placed}));
				// a text right-clicked is selected alone: its line is taken,
				// once
			QCOMPARE(ResetConductorTextsCommand::conductorsOf({moved->textItem(), placed, moved}),
					 (QList<Conductor *>{moved, placed}));

			m_project.setTextLeaders(5, LeaderLine::End::None);
			QUndoStack stack;
			auto *command = new ResetConductorTextsCommand({moved, placed});
			QVERIFY(command->isValid());
			stack.push(command);
			QVERIFY(!moved->textItem()->wasMovedByUser());
			QCOMPARE(moved->textItem()->pos(), origin);
			QVERIFY(moved->leaderPath().isEmpty());

			stack.undo();
			QVERIFY(moved->textItem()->wasMovedByUser());
			QCOMPARE(moved->textItem()->pos(), away);
			QVERIFY(!moved->leaderPath().isEmpty());
		}
};

QET_APP_TEST_MAIN(tst_textleader)
#include "tst_textleader.moc"

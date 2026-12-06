// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "dataBase/conductorlayout.h"
#include "diagram.h"
#include "diagramevent/diagrameventadddesignation.h"
#include "factory/elementfactory.h"
#include "leaderline.h"
#include "pidcodification.h"
#include "pidlinedesignation.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/conductortextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"

#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QPointer>
#include <QUndoStack>

// Step 10-h, E1: the tool "Designation". A click on a pipe writes its
// designation where the click is, above a horizontal pipe and on the left
// of a vertical one, and it stays there; a second click takes it away. One
// undo step per click; the other pipes of the line are never touched;
// nothing on a signal line, a wire, nor in a project without a model.
class tst_piddesignationtool : public QObject
{
	Q_OBJECT

		// Two terminals N1 (west) and N2 (east) of the medium @p medium
		// ("" for none), 10 from the point of insertion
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
	ElementsLocation m_electrical, m_pipe, m_signal;
	qreal m_next_y = 0;

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/designation"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/designation/") + file, &m_project);
	}

	Element *place(const ElementsLocation &location, const QPointF &pos, qreal rotation = 0)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		m_folio->addItem(element);
		element->setRotation(rotation);
		element->setPos(pos);
		return element;
	}

		// A line of @p location from N2 of a symbol at @p from to N1 of a
		// symbol at @p to, both turned by @p rotation; a pipe takes a line
		// number and a size, its designation not shown, as a pipe drawn new
	Conductor *lineBetween(const ElementsLocation &location, const QPointF &from, const QPointF &to,
						   qreal rotation = 0)
	{
		Element *a = place(location, from, rotation);
		Element *b = place(location, to, rotation);
		if (!a || !b) return nullptr;
		auto *conductor = new Conductor(a->terminals().at(1), b->terminals().at(0));
		m_folio->addItem(conductor);
		ConductorProperties p = conductor->properties();
		if (conductor->medium() == TerminalData::Pipe) {
			p.m_pipe.line_number = QStringLiteral("L1");
			p.m_pipe.nominal = PipeDiameter::nominal(80);
		} else {
			p.text = QStringLiteral("X12");
			p.m_formula.clear();
		}
		p.m_show_text = false;
		conductor->setProperties(p);
		return conductor;
	}

		// A horizontal pipe from (10, y) to (390, y), on a row of its own
	Conductor *horizontalPipe(qreal length = 380)
	{
		m_next_y += 200;
		return lineBetween(m_pipe, QPointF(0, m_next_y), QPointF(length + 20, m_next_y));
	}

	static QRectF textRect(const Conductor *pipe)
	{
		return pipe->textItem()->sceneBoundingRect();
	}

	static bool shows(const Conductor *pipe)
	{
		return pipe->properties().m_show_text && pipe->textItem()->isVisible();
	}

	void setModel(const QString &model)
	{
		PidCodification codes = m_project.pidCodification();
		codes.tag_models[PidLineDesignation::modelKey()] = model;
		m_project.setPidCodification(codes);
	}

	void mouse(QEvent::Type type, const QPointF &at, Qt::MouseButton button, Qt::MouseButtons buttons)
	{
		QGraphicsSceneMouseEvent event(type);
		event.setScenePos(at);
		event.setButton(button);
		event.setButtons(buttons);
		QCoreApplication::sendEvent(m_folio, &event);
	}

	void click(const QPointF &at, Qt::MouseButton button = Qt::LeftButton)
	{
		mouse(QEvent::GraphicsSceneMousePress, at, button, button);
		mouse(QEvent::GraphicsSceneMouseRelease, at, button, Qt::NoButton);
	}

	private slots:
		void initTestCase()
		{
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("designation"), NamesList());
			QDomDocument a, b, c;
			m_electrical = add(QStringLiteral("electrical.elmt"),
							   definition(a, "f1111111-1111-1111-1111-111111111111", ""));
			m_pipe = add(QStringLiteral("pipe.elmt"),
						 definition(b, "f2222222-2222-2222-2222-222222222222", "pipe"));
			m_signal = add(QStringLiteral("signal.elmt"),
						   definition(c, "f3333333-3333-3333-3333-333333333333", "signal"));
			QVERIFY(m_electrical.exist() && m_pipe.exist() && m_signal.exist());
			setModel(QStringLiteral("{line_number} {size}"));
			m_folio = m_project.addNewDiagram();
		}

		void cleanup()
		{
			m_folio->clearEventInterface();
			m_project.setTextLeaders(0, LeaderLine::End::None);
			setModel(QStringLiteral("{line_number} {size}"));
		}

			// Above a horizontal pipe, centred on the point clicked, and it
			// stays there, file included
		void aClickWritesItWhereClicked()
		{
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			const qreal y = m_next_y;
			const int steps = m_folio->undoStack().index();
			QString message;
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(300, y + 2), &message),
					 DiagramEventAddDesignation::Outcome::Shown);
			QVERIFY(message.isEmpty());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			QVERIFY(shows(pipe));
			QCOMPARE(pipe->textItem()->toPlainText(), QStringLiteral("L1 DN 80"));
			const QRectF text = textRect(pipe);
			QVERIFY2(qAbs(text.center().x() - 300) < 1.0, qPrintable(QString::number(text.center().x())));
			QVERIFY(text.bottom() <= y);
			QVERIFY(text.bottom() > y - 10);
			QCOMPARE(pipe->textItem()->rotation(), 0.0);
				// placed by hand: kept where it is, and so written
			QVERIFY(pipe->textItem()->wasMovedByUser());
			const ConductorLayout layout = pipe->ownLayout();
			QVERIFY(layout.text_pos.has_value());
			QVERIFY(layout.text_rotation.has_value());
		}

			// On the left of a vertical pipe, read from the bottom
		void onTheLeftOfAVerticalPipe()
		{
			m_next_y += 200;
			const qreal y = m_next_y;
			Conductor *pipe = lineBetween(m_pipe, QPointF(0, y), QPointF(0, y + 400), 90);
			QVERIFY(pipe);
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(2, y + 300)),
					 DiagramEventAddDesignation::Outcome::Shown);
			QCOMPARE(pipe->textItem()->rotation(), 270.0);
			const QRectF text = textRect(pipe);
			QVERIFY2(qAbs(text.center().y() - (y + 300)) < 1.0, qPrintable(QString::number(text.center().y())));
			QVERIFY(text.right() <= 0);
			m_next_y += 400;
		}

			// Never past the end of its segment; in the middle of a segment
			// shorter than it
		void keptInsideItsSegment()
		{
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(12, m_next_y)),
					 DiagramEventAddDesignation::Outcome::Shown);
			QVERIFY(textRect(pipe).left() >= 10 - 0.5);

			Conductor *short_pipe = horizontalPipe(30);
			QVERIFY(short_pipe);
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(36, m_next_y)),
					 DiagramEventAddDesignation::Outcome::Shown);
			QVERIFY(textRect(short_pipe).width() > 30);
			QVERIFY(qAbs(textRect(short_pipe).center().x() - 25) < 1.0);
		}

			// A second click on the pipe, or on the designation, takes it
			// away; shown again, it goes where the new click is
		void aSecondClickTakesItAway()
		{
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			const qreal y = m_next_y;
			DiagramEventAddDesignation::clickAt(m_folio, QPointF(100, y));
			QVERIFY(shows(pipe));
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(250, y + 1)),
					 DiagramEventAddDesignation::Outcome::TakenAway);
			QVERIFY(!pipe->properties().m_show_text);
			QVERIFY(!pipe->textItem()->isVisible());
			QVERIFY(!pipe->textItem()->wasMovedByUser());
			QVERIFY(!pipe->ownLayout().text_pos.has_value());

			DiagramEventAddDesignation::clickAt(m_folio, QPointF(250, y));
			QVERIFY(qAbs(textRect(pipe).center().x() - 250) < 1.0);
				// on the designation itself, off the line
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, textRect(pipe).center()),
					 DiagramEventAddDesignation::Outcome::TakenAway);
			QVERIFY(!pipe->properties().m_show_text);
		}

			// The other pipes of the line keep theirs: a line may show it on
			// several pipes
		void theOtherPipesAreNotTouched()
		{
			m_next_y += 200;
			const qreal y = m_next_y;
			Element *a = place(m_pipe, QPointF(0, y));
			Element *valve = place(m_pipe, QPointF(200, y));
			Element *b = place(m_pipe, QPointF(400, y));
			QVERIFY(a && valve && b);
			auto *left = new Conductor(a->terminals().at(1), valve->terminals().at(0));
			auto *right = new Conductor(valve->terminals().at(1), b->terminals().at(0));
			m_folio->addItem(left);
			m_folio->addItem(right);
			for (Conductor *pipe : {left, right}) {
				ConductorProperties p = pipe->properties();
				p.m_pipe.line_number = QStringLiteral("L2");
				p.m_show_text = pipe == right;
				pipe->setProperties(p);
			}
			const QPointF right_text = right->textItem()->pos();
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(100, y)),
					 DiagramEventAddDesignation::Outcome::Shown);
			QVERIFY(shows(left));
			QVERIFY(shows(right));
			QCOMPARE(right->textItem()->pos(), right_text);
			QVERIFY(!right->textItem()->wasMovedByUser());
				// and taken away from one only
			DiagramEventAddDesignation::clickAt(m_folio, QPointF(300, y));
			QVERIFY(shows(left));
			QVERIFY(!right->properties().m_show_text);
		}

			// One undo step per click: undone, the designation is as it was,
			// where it was
		void undoAndRedo()
		{
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			const qreal y = m_next_y;
			QUndoStack &stack = m_folio->undoStack();
			DiagramEventAddDesignation::clickAt(m_folio, QPointF(320, y));
			const QPointF placed = pipe->textItem()->pos();
			stack.undo();
			QVERIFY(!pipe->properties().m_show_text);
			QVERIFY(!pipe->textItem()->isVisible());
			QVERIFY(!pipe->textItem()->wasMovedByUser());
			QVERIFY(!pipe->textItem()->wasRotatedByUser());
			stack.redo();
			QVERIFY(shows(pipe));
			QCOMPARE(pipe->textItem()->pos(), placed);
			QVERIFY(pipe->textItem()->wasMovedByUser());

			DiagramEventAddDesignation::clickAt(m_folio, QPointF(100, y));
			QVERIFY(!pipe->properties().m_show_text);
			stack.undo();
			QVERIFY(shows(pipe));
			QCOMPARE(pipe->textItem()->pos(), placed);
			QVERIFY(pipe->textItem()->wasMovedByUser());
			stack.redo();
			QVERIFY(!pipe->properties().m_show_text);
		}

			// Against its line: no leader line, whatever the project says
		void noLeaderLine()
		{
			m_project.setTextLeaders(1.0, LeaderLine::End::Dot);
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			DiagramEventAddDesignation::clickAt(m_folio, QPointF(200, m_next_y));
			QVERIFY(shows(pipe));
			QVERIFY(pipe->leaderPath().isEmpty());
		}

			// A pipe without data: written as the model gives it
		void aPipeWithoutData()
		{
			setModel(QStringLiteral("{line_number} {size}"));
			m_next_y += 200;
			Element *a = place(m_pipe, QPointF(0, m_next_y));
			Element *b = place(m_pipe, QPointF(300, m_next_y));
			auto *pipe = new Conductor(a->terminals().at(1), b->terminals().at(0));
			m_folio->addItem(pipe);
			ConductorProperties p = pipe->properties();
			p.m_show_text = false;
			pipe->setProperties(p);
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(150, m_next_y)),
					 DiagramEventAddDesignation::Outcome::Shown);
			QCOMPARE(pipe->textItem()->toPlainText(), QStringLiteral("DN ?"));
			QVERIFY(shows(pipe));
		}

			// Nothing without a model, on a signal line nor on a wire: the
			// status bar says why
		void refusals()
		{
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			const int steps = m_folio->undoStack().index();
			QString message;
			setModel(QString());
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(200, m_next_y), &message),
					 DiagramEventAddDesignation::Outcome::Refused);
			QVERIFY(!message.isEmpty());
			QVERIFY(!pipe->properties().m_show_text);
			setModel(QStringLiteral("{line_number}"));

			m_next_y += 200;
			Conductor *signal = lineBetween(m_signal, QPointF(0, m_next_y), QPointF(400, m_next_y));
			QVERIFY(signal);
			QCOMPARE(int(signal->medium()), int(TerminalData::Signal));
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(200, m_next_y), &message),
					 DiagramEventAddDesignation::Outcome::Refused);
			QVERIFY(!message.isEmpty());
			QVERIFY(!signal->properties().m_show_text);

			m_next_y += 200;
			Conductor *wire = lineBetween(m_electrical, QPointF(0, m_next_y), QPointF(400, m_next_y));
			QVERIFY(wire);
			QCOMPARE(int(wire->medium()), int(TerminalData::Electrical));
			const ConductorProperties before = wire->properties();
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(200, m_next_y), &message),
					 DiagramEventAddDesignation::Outcome::Refused);
			QVERIFY(wire->properties() == before);
			QVERIFY(!wire->textItem()->wasMovedByUser());

				// nowhere near a line: nothing
			QCOMPARE(DiagramEventAddDesignation::clickAt(m_folio, QPointF(-500, -500), &message),
					 DiagramEventAddDesignation::Outcome::Nothing);
			QCOMPARE(m_folio->undoStack().index(), steps);
		}

			// The tool: a click selects nothing and writes the designation,
			// it stays on; a right click leaves it
		void theTool()
		{
			Conductor *pipe = horizontalPipe();
			QVERIFY(pipe);
			QPointer<DiagramEventAddDesignation> tool = new DiagramEventAddDesignation(m_folio);
			m_folio->setEventInterface(tool);
			click(QPointF(200, m_next_y));
			QVERIFY(shows(pipe));
			QVERIFY(m_folio->selectedItems().isEmpty());
			QVERIFY(tool);
			click(QPointF(200, m_next_y));
			QVERIFY(!pipe->properties().m_show_text);
			click(QPointF(200, m_next_y), Qt::RightButton);
			QVERIFY(!tool);
		}
};

QET_APP_TEST_MAIN(tst_piddesignationtool)
#include "tst_piddesignationtool.moc"

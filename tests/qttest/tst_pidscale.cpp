// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "factory/elementfactory.h"
#include "leaderline.h"
#include "pidcodification.h"
#include "pidlinedesignation.h"
#include "pidscale.h"
#include "pipeconnection.h"
#include "properties/terminaldata.h"
#include "qetapp.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/conductortextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"
#include "qetunits.h"
#include "ui/configpage/pidconfigpage.h"
#include "utils/textsizebox.h"

#include <QDomDocument>
#include <QDoubleSpinBox>

#include <cmath>

// Step 10-e-1: the P&ID follows the module M of its project. What it gives
// in mm of paper (the width of a kind of line, of a signal line, the leader
// line) is as wide on paper at any module, and drawn again when the module
// changes; a project in pixels keeps the 4 units by mm it always had. The
// sizes of its texts take tenths of a point (8.8 pt: 7 pt on paper at
// M = 2.0) and the field of upstream; its marks of connection are one grid
// step high.
class tst_pidscale : public QObject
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
	ElementsLocation m_electrical, m_pipe, m_signal;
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

		// A horizontal conductor between two symbols of @p location
	Conductor *line(const ElementsLocation &location)
	{
		m_next_y += 200;
		Element *a = place(location, QPointF(0, m_next_y));
		Element *b = place(location, QPointF(300, m_next_y));
		if (!a || !b) return nullptr;
		auto *conductor = new Conductor(a->terminals().at(1), b->terminals().at(0));
		m_folio->addItem(conductor);
		return conductor;
	}

	void setModule(QETProject::Scale scale, qreal module)
	{
		m_project.setScale(scale);
		m_project.setModuleMm(module);
	}

	private slots:
		void initTestCase()
		{
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("scale"), NamesList());
			const QStringList media{QString(), QStringLiteral("pipe"), QStringLiteral("signal")};
			const QStringList names{QStringLiteral("electrical"), QStringLiteral("pipe"), QStringLiteral("signal")};
			ElementsLocation *locations[3] = {&m_electrical, &m_pipe, &m_signal};
			for (int i = 0 ; i < 3 ; ++i) {
				QDomDocument doc;
				m_project.embeddedElementCollection()->addElementDefinition(
							QStringLiteral("import/scale"), names.at(i) + QStringLiteral(".elmt"),
							definition(doc, QStringLiteral("e%1111111-1111-1111-1111-111111111111").arg(i + 1),
									   media.at(i)));
				*locations[i] = ElementsLocation(QStringLiteral("embed://import/scale/") + names.at(i)
												 + QStringLiteral(".elmt"), &m_project);
				QVERIFY(locations[i]->exist());
			}
			PidCodification codes = m_project.pidCodification();
			codes.tag_models[PidLineDesignation::modelKey()] = QStringLiteral("{line_number}");
			m_project.setPidCodification(codes);
			m_folio = m_project.addNewDiagram();
		}

		void cleanup()
		{
			setModule(QETProject::Scale::Px, QetUnits::defaultModuleMm);
		}

			// 4 units by mm without a project, in pixels whatever the module,
			// and at the default module; 10 / M in a project drawn to scale
		void theUnitsOfAMillimetreFollowTheModule()
		{
			QCOMPARE(PidScale::pxPerMm(nullptr), 4.0);
			QCOMPARE(PidScale::pxPerMm(&m_project), 4.0);
			setModule(QETProject::Scale::Px, 2.0);
			QCOMPARE(PidScale::pxPerMm(&m_project), 4.0);
			setModule(QETProject::Scale::Mm, 2.5);
			QCOMPARE(PidScale::pxPerMm(&m_project), 4.0);
			setModule(QETProject::Scale::Mm, 2.0);
			QCOMPARE(PidScale::pxPerMm(&m_project), 5.0);
			QCOMPARE(PidScale::mmToPx(0.7, &m_project), 3.5);
			QCOMPARE(PidScale::pxToMm(30, &m_project), 6.0);
		}

			// A main line of 1 mm, a signal line of 0.25 mm: as many units as
			// the module says, on paper the same; a wire keeps its width
		void theWidthsAreOnPaper()
		{
			Conductor *pipe = line(m_pipe);
			Conductor *signal = line(m_signal);
			Conductor *wire = line(m_electrical);
			QVERIFY(pipe && signal && wire);
			QCOMPARE(pipe->medium(), TerminalData::Pipe);
			QCOMPARE(signal->medium(), TerminalData::Signal);
			const qreal wire_width = wire->lineWidth();

			QCOMPARE(pipe->lineWidth(), 4.0);
			QCOMPARE(signal->lineWidth(), 1.0);
			setModule(QETProject::Scale::Mm, 2.0);
			QCOMPARE(pipe->lineWidth(), 5.0);
			QCOMPARE(signal->lineWidth(), 1.25);
			QCOMPARE(wire->lineWidth(), wire_width);
				// the width of a kind of line set by the project
			PidCodification codes = m_project.pidCodification();
			PidCodification::LineKindEntry main = codes.lineKind(PipeProperties::Main);
			main.width = 0.7;
			QVERIFY(codes.setLineKind(main));
			m_project.setPidCodification(codes);
			QCOMPARE(pipe->lineWidth(), 3.5);
			setModule(QETProject::Scale::Mm, 2.5);
			QCOMPARE(pipe->lineWidth(), 2.8);
			main.width = 1.0;
			QVERIFY(codes.setLineKind(main));
			m_project.setPidCodification(codes);
		}

			// Changing the module draws the pipes again: their shape follows
			// their width at once
		void aChangeOfModuleDrawsAgain()
		{
				// a wide line, wider than the least area a click takes
			PidCodification codes = m_project.pidCodification();
			PidCodification::LineKindEntry main = codes.lineKind(PipeProperties::Main);
			main.width = 4.0;
			QVERIFY(codes.setLineKind(main));
			m_project.setPidCodification(codes);
			Conductor *pipe = line(m_pipe);
			QVERIFY(pipe);
			const qreal before = pipe->shape().boundingRect().height();
			setModule(QETProject::Scale::Mm, 2.0);
			const qreal after = pipe->shape().boundingRect().height();
			QCOMPARE(after - before, 4.0);
			QVERIFY(m_folio->items(pipe->sceneBoundingRect()).contains(pipe));
			main.width = 1.0;
			QVERIFY(codes.setLineKind(main));
			m_project.setPidCodification(codes);
		}

			// The leader line is measured on paper: drawn from the distance
			// of the project in mm, whatever the module
		void theLeaderLineIsOnPaper()
		{
			m_project.setTextLeaders(5, LeaderLine::End::None);
			Conductor *pipe = line(m_pipe);
			QVERIFY(pipe);
			ConductorProperties p = pipe->properties();
			p.m_pipe.line_number = QStringLiteral("L1");
			p.m_show_text = true;
			pipe->setProperties(p);
			ConductorTextItem *text = pipe->textItem();
			const QPointF start = pipe->mapFromScene(pipe->terminal1->dockConductor());
				// 22 units under the line: 5.5 mm at M = 2.5, more than 5;
				// 4.4 mm at M = 2.0, less
			const qreal height = text->boundingRect().height();
			text->setPos(start + QPointF(100, 22));
			text->forceMovedByUser(true);
			pipe->updateLeader();
			QVERIFY(!pipe->leaderPath().isEmpty());
			setModule(QETProject::Scale::Mm, 2.0);
			QVERIFY2(pipe->leaderPath().isEmpty(), qPrintable(QString::number(height)));
			setModule(QETProject::Scale::Mm, 2.5);
			QVERIFY(!pipe->leaderPath().isEmpty());
			m_project.setTextLeaders(0, LeaderLine::End::None);
		}

			// A size of text with a tenth of a point: kept by the file of the
			// project and by the file of the presentation, a comma read too;
			// a whole size written as before
		void aSizeOfTextTakesTenths()
		{
			PidCodification c;
			c.text_sizes.insert(QStringLiteral("valve"), 10.0);
			c.text_sizes.insert(QStringLiteral("instrument"), 8.8);
			QDomDocument doc;
			QDomElement root = doc.createElement(QStringLiteral("project"));
			doc.appendChild(root);
			root.appendChild(c.toXml(doc));
			const QString xml = doc.toString();
			QVERIFY(xml.contains(QStringLiteral("points=\"8.8\"")));
			QVERIFY(xml.contains(QStringLiteral("points=\"10\"")));
			PidCodification read;
			read.fromXml(root);
			QCOMPARE(read.text_sizes, c.text_sizes);

			const QString csv = c.presentationToCsv();
			QVERIFY(csv.contains(QStringLiteral("text_size;instrument;8.8")));
			QCOMPARE(PidCodification::fromCsv(csv).text_sizes, c.text_sizes);
			QCOMPARE(PidCodification::fromCsv(QStringLiteral("text_size;instrument;8,75\n"))
					 .text_sizes.value(QStringLiteral("instrument")), 8.8);
		}

			// The designation of a pipe takes it, a tenth of a point included
		void theDesignationTakesTenths()
		{
			Conductor *pipe = line(m_pipe);
			QVERIFY(pipe);
			ConductorProperties p = pipe->properties();
			p.m_pipe.line_number = QStringLiteral("L2");
			p.m_show_text = true;
			pipe->setProperties(p);
			PidCodification codes = m_project.pidCodification();
			codes.text_sizes.insert(PidLineDesignation::modelKey(), 8.8);
			m_project.setPidCodification(codes);
			QCOMPARE(pipe->textItem()->font().pointSizeF(), 8.8);
			codes.text_sizes.remove(PidLineDesignation::modelKey());
			m_project.setPidCodification(codes);
		}

			// The field of upstream: whole points in a project in pixels, a
			// capital height in mm in one drawn to scale; a size shown and
			// not touched keeps its points; another module chosen in the page
			// of the project shows the same points in other mm
		void thePageShowsTheFieldOfUpstream()
		{
			PidCodification codes = m_project.pidCodification();
			codes.text_sizes.insert(QStringLiteral("valve"), 8.8);
			m_project.setPidCodification(codes);
			const QFont font = QETApp::dynamicTextsItemFont();
			{
				PidConfigPage page(&m_project);
				auto *size = page.findChild<QDoubleSpinBox *>(QStringLiteral("text_size_valve"));
				QVERIFY(size);
				QCOMPARE(size->decimals(), 0);
				QCOMPARE(size->suffix(), QStringLiteral(" pt"));
				QCOMPARE(size->value(), 9.0);
			}
			setModule(QETProject::Scale::Mm, 2.0);
			PidConfigPage page(&m_project);
			auto *size = page.findChild<QDoubleSpinBox *>(QStringLiteral("text_size_valve"));
			QVERIFY(size);
			QCOMPARE(size->decimals(), 2);
			QVERIFY(size->suffix().contains(QStringLiteral("mm")));
			QCOMPARE(size->value(), TextSizeBox::shown(5.0, 8.8, font));
				// shown and not touched: kept as it was
			page.applyProjectConf();
			QCOMPARE(m_project.pidCodification().text_sizes.value(QStringLiteral("valve")), 8.8);
				// the module of the page of the project: the same points
			page.setPaperPxPerMm(4.0);
			QCOMPARE(size->value(), TextSizeBox::shown(4.0, 8.8, font));
			page.setPaperPxPerMm(5.0);
				// a height typed: its points, to a tenth
			size->setValue(2.0);
			page.applyProjectConf();
			const qreal points = m_project.pidCodification().text_sizes.value(QStringLiteral("valve"));
			QCOMPARE(points, qRound(QetUnits::textMmToPoints(2.0, font, 5.0) * 10.0) / 10.0);
			codes.text_sizes.remove(QStringLiteral("valve"));
			m_project.setPidCodification(codes);
		}

			// The mark of a connection is one grid step high (as the body of
			// a valve), every mark within it, and a pipe keeps out of a
			// nozzle, on the grid, the room of the largest part it brings
		void theMarksAreOneGridStepHigh()
		{
			QCOMPARE(2 * PipeConnection::markHalfHeight, 10.0);
			QCOMPARE(std::fmod(PipeConnection::pipeExit, 10.0), 0.0);
			for (PipeConnection::Type type : PipeConnection::all()) {
				for (qreal at : {0.0, PipeConnection::inlineMarkDistance}) {
					QPainterPath strokes, fills;
					PipeConnection::markShapes(type, at, &strokes, &fills);
					PipeConnection::pipePartShapes(type, at, &strokes);
					const QRectF all = strokes.boundingRect().united(fills.boundingRect());
					QVERIFY(all.top() >= -PipeConnection::markHalfHeight);
					QVERIFY(all.bottom() <= PipeConnection::markHalfHeight);
					QVERIFY(PipeConnection::pipePartStart(type, at) + PipeConnection::pipePartMargin
							<= PipeConnection::pipeExit);
				}
			}
				// the texts of a nozzle beyond the largest mark
			QVERIFY(TerminalData::nozzleLabelGap > PipeConnection::markHalfHeight);
		}
};

QET_APP_TEST_MAIN(tst_pidscale)
#include "tst_pidscale.moc"

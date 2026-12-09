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

#include "createdxf.h"
#include "diagram.h"
#include "dxfexport.h"
#include "editor/elementscene.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "exportproperties.h"
#include "factory/elementfactory.h"
#include "factory/elementpicturefactory.h"
#include "qetgraphicsitem/element.h"
#include "qetmessagebox.h"
#include "qetproject.h"

#include <QDomDocument>
#include <QImage>
#include <QPainter>
#include <QTemporaryDir>

/**
	The parts of a symbol kept readable (attribute readable="x,y" of a
	line, a polygon, an arc...: the strokes of a letter drawn with lines).
	An element that mirrors or turns its symbol never mirrors them, and
	draws them level when the symbol lies or is upside down, read from
	bottom to top when it stands, about their pivot, which goes where the
	element puts it, whatever the project does with the texts of turned
	symbols. Checked on
	the drawing of a placed element, on the primitives, on the DXF export
	and on what the element editor keeps; a symbol without the attribute
	is drawn as it always was.
*/
class tst_readableparts : public QObject
{
	Q_OBJECT

	static constexpr int zoom = 4;
		/// The pivot of the letter, in the symbol
	static QPointF pivot() { return QPointF(10, 0); }

		// A line that follows the symbol (y = -20), and a letter L about
		// (10, 0): its stem at x = 6, from y = -6 to 6, and its foot at
		// y = 6, from x = 6 to 14. The stem and the foot are kept readable
		// when @p readable.
	static QString symbol(const QString &uuid, bool readable)
	{
		const QString style = QStringLiteral(
			"line-style:normal;line-weight:normal;filling:none;color:black");
		auto line = [&style](int x1, int y1, int x2, int y2, const QString &mark) {
			return QStringLiteral(
				"<line x1=\"%1\" y1=\"%2\" x2=\"%3\" y2=\"%4\" end1=\"none\" end2=\"none\" "
				"length1=\"1.5\" length2=\"1.5\" style=\"%5\" antialias=\"false\"%6/>")
				.arg(x1).arg(y1).arg(x2).arg(y2).arg(style, mark);
		};
		const QString mark = readable ? QStringLiteral(" readable=\"10,0\"") : QString();
		return QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"60\" height=\"60\" hotspot_x=\"30\" hotspot_y=\"30\">"
			"<uuid uuid=\"{%1}\"/>"
			"<names><name lang=\"en\">Motor</name></names>"
			"<description>%2%3%4%5</description></definition>")
			.arg(uuid,
				 line(10, -20, 20, -20, QString()),
				 line(6, -6, 6, 6, mark),
				 line(6, 6, 14, 6, mark),
					 // what cannot be read marks nothing
				 line(-20, 20, -10, 20, readable ? QStringLiteral(" readable=\"here\"") : QString()));
	}

	static ElementsLocation add(QETProject &project, const QString &file, const QString &uuid,
								bool readable)
	{
		project.embeddedElementCollection()->createDir(
					QStringLiteral("import"), QStringLiteral("letters"), NamesList());
		QDomDocument doc;
		doc.setContent(symbol(uuid, readable));
		project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/letters"), file, doc.documentElement());
		return ElementsLocation(QStringLiteral("embed://import/letters/") + file, &project);
	}

	static ElementsLocation addMarked(QETProject &project)
	{
		return add(project, QStringLiteral("marked.elmt"),
				   QStringLiteral("7b111111-1111-1111-1111-111111111111"), true);
	}

	static ElementsLocation addPlain(QETProject &project)
	{
		return add(project, QStringLiteral("plain.elmt"),
				   QStringLiteral("7b222222-2222-2222-2222-222222222222"), false);
	}

	static Element *place(Diagram *folio, const ElementsLocation &location)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		folio->addItem(element);
		element->setPos(200, 200);
		return element;
	}

		// The folio around @p element, as the element draws itself there
	static QImage render(Element *element)
	{
		QImage image(120 * zoom, 120 * zoom, QImage::Format_ARGB32);
		image.fill(Qt::white);
		QPainter painter(&image);
		painter.scale(zoom, zoom);
		painter.translate(60 - element->pos().x(), 60 - element->pos().y());
		painter.setTransform(element->sceneTransform(), true);
		element->paint(&painter, nullptr, nullptr);
		painter.end();
		return image;
	}

		// Whether the drawing has ink at @p at, a point of the folio
	static bool inked(const QImage &image, Element *element, const QPointF &at)
	{
		const QPointF px = (at - element->pos() + QPointF(60, 60)) * zoom;
		for (int dx = -1 ; dx <= 1 ; ++dx)
			for (int dy = -1 ; dy <= 1 ; ++dy)
				if (qGray(image.pixel(int(px.x()) + dx, int(px.y()) + dy)) < 128)
					return true;
		return false;
	}

		/// @p at, a point about the pivot, turned @p angle degrees clockwise
	static QPointF turned(const QPointF &at, int angle)
	{
		return QTransform().rotate(angle).map(at);
	}

		// The letter L is drawn unmirrored about @p centre, a point of the
		// folio, turned @p angle degrees (0: level; 270: read from bottom
		// to top): its stem and its foot, and nothing where any mirror or
		// other turn would put them
	static bool reads(const QImage &image, Element *element, const QPointF &centre, int angle = 0)
	{
		auto at = [&](qreal x, qreal y) {
			return inked(image, element, centre + turned(QPointF(x, y), angle));
		};
		return at(-4, -3) && at(-4, 3) && at(2, 6)
				&& !at(4, -3) && !at(4, 3) && !at(2, -6) && !at(0, 0);
	}

		/// The ends of the LINE entities of the DXF export of @p diagram,
		/// and the number of its INSERT entities
	static QList<QLineF> dxfLines(Diagram *diagram, bool blocks, int *inserts = nullptr)
	{
		QTemporaryDir dir;
		const QString path = dir.filePath(QStringLiteral("folio.dxf"));
		ExportProperties properties;
		properties.dxf_blocks = blocks;
		properties.dxf_attributes = false;
		DxfExport::write(diagram, 1000, 1000, path, properties);
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly))
			return {};
		QStringList v = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
		for (QString &s : v) s = s.trimmed();
		QList<QLineF> lines;
		if (inserts) *inserts = 0;
			//The entities only: a block holds lines of its own
		int i = int(v.lastIndexOf(QStringLiteral("ENTITIES")));
		for (i = qMax(i, 0) ; i + 1 < v.size() ; ++i) {
			if (v.at(i) != QLatin1String("0"))
				continue;
			if (v.at(i + 1) == QLatin1String("INSERT") && inserts)
				++*inserts;
			if (v.at(i + 1) != QLatin1String("LINE"))
				continue;
			qreal x1 = 0, y1 = 0, x2 = 0, y2 = 0;
			for (int j = i + 2 ; j + 1 < v.size() && v.at(j) != QLatin1String("0") ; j += 2) {
				if (v.at(j) == QLatin1String("10")) x1 = v.at(j + 1).toDouble();
				if (v.at(j) == QLatin1String("20")) y1 = v.at(j + 1).toDouble();
				if (v.at(j) == QLatin1String("11")) x2 = v.at(j + 1).toDouble();
				if (v.at(j) == QLatin1String("21")) y2 = v.at(j + 1).toDouble();
			}
			lines << QLineF(x1, y1, x2, y2);
		}
		return lines;
	}

		/// A point of the folio, in the DXF
	static QPointF dxf(const QPointF &at)
	{
		return QPointF(at.x() * Createdxf::xScale,
					   Createdxf::sheetHeight - at.y() * Createdxf::yScale);
	}

		/// @p lines has the line from @p a to @p b, points of the folio
	static bool hasLine(const QList<QLineF> &lines, const QPointF &a, const QPointF &b)
	{
		const QPointF p = dxf(a), q = dxf(b);
		for (const QLineF &line : lines) {
			if ((QLineF(line.p1(), p).length() < 0.01 && QLineF(line.p2(), q).length() < 0.01)
				|| (QLineF(line.p1(), q).length() < 0.01 && QLineF(line.p2(), p).length() < 0.01))
				return true;
		}
		return false;
	}

	private slots:
		void initTestCase()
		{
			QET::QetMessageBox::setNonInteractive(true);
		}

			// ---- what is read ----
		void thePivotIsRead()
		{
			QDomDocument doc;
			doc.setContent(QStringLiteral(
				"<d><line readable=\"10,-2.5\"/><polygon readable=\" 3 , 4 \"/>"
				"<arc readable=\"0,0\"/><ellipse readable=\"1,1\"/><rect readable=\"1,1\"/>"
				"<circle readable=\"1,1\"/>"
				"<line/><line readable=\"\"/><line readable=\"5\"/><line readable=\"a,b\"/>"
				"<line readable=\"1,2,3\"/><text readable=\"1,1\"/><terminal readable=\"1,1\"/></d>"));
			QList<bool> read;
			QList<QPointF> pivots;
			for (QDomElement part = doc.documentElement().firstChildElement() ; !part.isNull() ;
				 part = part.nextSiblingElement()) {
				QPointF at;
				read << ElementPictureFactory::readablePivot(part, at);
				pivots << at;
			}
			QCOMPARE(read, (QList<bool>{true, true, true, true, true, true,
										false, false, false, false, false, false, false}));
			QCOMPARE(pivots.at(0), QPointF(10, -2.5));
			QCOMPARE(pivots.at(1), QPointF(3, 4));
		}

		void thePartsKeptReadableAreApart()
		{
			QETProject project;
			const ElementsLocation marked = addMarked(project);
			const ElementsLocation plain = addPlain(project);
			QVERIFY(marked.exist() && plain.exist());
			auto *factory = ElementPictureFactory::instance();
			QVERIFY(factory->hasReadableParts(marked));
			QVERIFY(!factory->hasReadableParts(plain));

			const ElementPictureFactory::primitives with = factory->getPrimitives(marked);
				// the line that follows, and the one whose mark cannot be read
			QCOMPARE(with.m_lines.size(), 2);
				// the two strokes of the letter: one pivot, one group
			QCOMPARE(with.m_readable.size(), 1);
			QCOMPARE(with.m_readable.first().m_pivot, pivot());
			QCOMPARE(with.m_readable.first().m_lines,
					 (QList<QLineF>{QLineF(6, -6, 6, 6), QLineF(6, 6, 14, 6)}));

			const ElementPictureFactory::primitives without = factory->getPrimitives(plain);
			QCOMPARE(without.m_lines.size(), 4);
			QVERIFY(without.m_readable.isEmpty());
		}

			// ---- a placed element ----
		void theLetterAlwaysReads_data()
		{
			QTest::addColumn<bool>("upright_texts");
			QTest::addColumn<bool>("mirror_h");
			QTest::addColumn<bool>("mirror_v");
			QTest::addColumn<int>("angle");
			for (bool upright : {false, true})
				for (bool h : {false, true})
					for (bool v : {false, true})
						for (int angle : {0, 90, 180, 270})
							QTest::addRow("%s%s%s %d", upright ? "upright texts, " : "",
										  h ? "H" : "-", v ? "V" : "-", angle)
									<< upright << h << v << angle;
		}

		void theLetterAlwaysReads()
		{
			QFETCH(bool, upright_texts);
			QFETCH(bool, mirror_h);
			QFETCH(bool, mirror_v);
			QFETCH(int, angle);

			QETProject project;
			project.setUprightSymbolTexts(upright_texts);
			Diagram *folio = project.addNewDiagram();
			Element *element = place(folio, addMarked(project));
			QVERIFY(element);
			element->setHorizontalMirror(mirror_h);
			element->setVerticalMirror(mirror_v);
			element->setRotation(angle);

				// the pivot goes where the element puts it, the letter
				// around it never mirrored: level when the symbol lies or
				// is upside down, read from bottom to top when it stands
			const int shown = Element::readablePartsAngle(angle / 90);
			QCOMPARE(shown, angle == 90 || angle == 270 ? 270 : 0);
			const QImage image = render(element);
			const QPointF centre = element->mapToScene(pivot());
			QVERIFY(reads(image, element, centre, shown));
			QVERIFY(!reads(image, element, centre, shown == 0 ? 270 : 0));
				// the other parts follow the symbol
			QVERIFY(inked(image, element, element->mapToScene(QPointF(15, -20))));
			QVERIFY(inked(image, element, element->mapToScene(QPointF(-15, 20))));
				// drawn as it is when the element leaves the letter so:
				// neither mirrored nor turned, or turned to read from
				// bottom to top; both mirrors with half a turn are no
				// mirror and no turn, with a quarter turn the other one
			QCOMPARE(element->symbolPartsTransform().isIdentity(),
					 (!mirror_h && !mirror_v && (angle == 0 || angle == 270))
					 || (mirror_h && mirror_v && (angle == 180 || angle == 90)));
		}

			// back as it was: the plain drawing again
		void theLetterReadsOnceBack()
		{
			QETProject project;
			project.setUprightSymbolTexts(false);
			Diagram *folio = project.addNewDiagram();
			Element *element = place(folio, addMarked(project));
			QVERIFY(element);
			element->setRotation(90);
			QVERIFY(reads(render(element), element, element->mapToScene(pivot()), 270));
			element->setRotation(270);
			QVERIFY(reads(render(element), element, element->mapToScene(pivot()), 270));
			element->setRotation(0);
			QVERIFY(element->symbolPartsTransform().isIdentity());
			QVERIFY(reads(render(element), element, element->mapToScene(pivot())));
			element->setHorizontalMirror(true);
			QVERIFY(reads(render(element), element, element->mapToScene(pivot())));
			element->setHorizontalMirror(false);
			QVERIFY(reads(render(element), element, element->mapToScene(pivot())));
		}

			// two elements of the same symbol, each turned its way
		void eachElementItsDrawing()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			const ElementsLocation location = addMarked(project);
			Element *a = place(folio, location);
			Element *b = place(folio, location);
			QVERIFY(a && b);
			a->setRotation(90);
			b->setRotation(270);
			b->setVerticalMirror(true);
			QVERIFY(reads(render(a), a, a->mapToScene(pivot()), 270));
			QVERIFY(reads(render(b), b, b->mapToScene(pivot()), 270));
			a->setRotation(180);
			QVERIFY(reads(render(a), a, a->mapToScene(pivot())));
			QVERIFY(reads(render(b), b, b->mapToScene(pivot()), 270));
		}

			// without the attribute: the letter turns and mirrors with its
			// symbol, as it always did
		void aSymbolWithoutTheMarkIsDrawnAsBefore()
		{
			QETProject project;
			project.setUprightSymbolTexts(false);
			Diagram *folio = project.addNewDiagram();
			Element *element = place(folio, addPlain(project));
			QVERIFY(element);
			QVERIFY(reads(render(element), element, element->mapToScene(pivot())));

			element->setRotation(90);
			QVERIFY(element->symbolPartsTransform().isIdentity());
			QImage image = render(element);
			QVERIFY(!reads(image, element, element->mapToScene(pivot())));
				// read from top to bottom, as the quarter turn leaves it
			QVERIFY(!reads(image, element, element->mapToScene(pivot()), 270));
			QVERIFY(reads(image, element, element->mapToScene(pivot()), 90));
				// the stem and the foot where the turn puts them
			QVERIFY(inked(image, element, element->mapToScene(QPointF(6, -3))));
			QVERIFY(inked(image, element, element->mapToScene(QPointF(12, 6))));

			element->setRotation(0);
			element->setHorizontalMirror(true);
			QVERIFY(element->symbolPartsTransform().isIdentity());
			image = render(element);
			QVERIFY(!reads(image, element, element->mapToScene(pivot())));
			QVERIFY(inked(image, element, element->mapToScene(QPointF(6, -3))));
			QVERIFY(inked(image, element, element->mapToScene(QPointF(12, 6))));
		}

			// ---- the DXF export ----
		void theDxfWritesTheLetterAsDrawn()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			Element *element = place(folio, addMarked(project));
			QVERIFY(element);
			element->setHorizontalMirror(true);
			element->setRotation(90);

			QList<QLineF> lines = dxfLines(folio, false);
			QPointF centre = element->mapToScene(pivot());
				// the symbol stands: the stem and the foot about the pivot,
				// unmirrored, read from bottom to top
			QVERIFY(hasLine(lines, centre + turned(QPointF(-4, -6), 270),
							centre + turned(QPointF(-4, 6), 270)));
			QVERIFY(hasLine(lines, centre + turned(QPointF(-4, 6), 270),
							centre + turned(QPointF(4, 6), 270)));
				// the line that follows the symbol
			QVERIFY(hasLine(lines, element->mapToScene(QPointF(10, -20)),
							element->mapToScene(QPointF(20, -20))));
				// and not the foot where the mirror and the turn would put it
				// (they put the stem where it reads: it is its own mirror)
			QVERIFY(!hasLine(lines, element->mapToScene(QPointF(6, 6)),
							 element->mapToScene(QPointF(14, 6))));

				// upside down and mirrored: level, as in the symbol
			element->setRotation(180);
			lines = dxfLines(folio, false);
			centre = element->mapToScene(pivot());
			QVERIFY(hasLine(lines, centre + QPointF(-4, -6), centre + QPointF(-4, 6)));
			QVERIFY(hasLine(lines, centre + QPointF(-4, 6), centre + QPointF(4, 6)));
		}

			// a symbol whose letter is kept readable is no INSERT of a block
			// once turned: the block would turn the letter
		void aTurnedLetterIsNoBlock()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			project.setUprightSymbolTexts(false);
			Element *marked = place(folio, addMarked(project));
			Element *plain = place(folio, addPlain(project));
			QVERIFY(marked && plain);
			plain->setPos(400, 200);

			int inserts = 0;
			dxfLines(folio, true, &inserts);
			QCOMPARE(inserts, 2);

			marked->setRotation(90);
			plain->setRotation(90);
			const QList<QLineF> lines = dxfLines(folio, true, &inserts);
				// the symbol without the mark is still one
			QCOMPARE(inserts, 1);
			const QPointF centre = marked->mapToScene(pivot());
			QVERIFY(hasLine(lines, centre + turned(QPointF(-4, -6), 270),
							centre + turned(QPointF(-4, 6), 270)));
			QVERIFY(hasLine(lines, centre + turned(QPointF(-4, 6), 270),
							centre + turned(QPointF(4, 6), 270)));

				// turned the other way, the letter reads from bottom to top
				// as the turn leaves it: a block again
			marked->setRotation(270);
			dxfLines(folio, true, &inserts);
			QCOMPARE(inserts, 2);
		}

			// ---- the element editor ----
		void theEditorKeepsTheMark()
		{
			QDomDocument doc;
			doc.setContent(symbol(QStringLiteral("7b111111-1111-1111-1111-111111111111"), true));
			ElementScene scene(nullptr);
			scene.fromXml(doc, QPointF(), true);
			const QString saved = scene.toXml().toString();
			QCOMPARE(saved.count(QStringLiteral("readable=\"10,0\"")), 2);
				// kept as read, even what the drawing does not understand
			QCOMPARE(saved.count(QStringLiteral("readable=\"here\"")), 1);

			QDomDocument plain;
			plain.setContent(symbol(QStringLiteral("7b222222-2222-2222-2222-222222222222"), false));
			ElementScene other(nullptr);
			other.fromXml(plain, QPointF(), true);
			QVERIFY(!other.toXml().toString().contains(QStringLiteral("readable")));
		}
};

QET_APP_TEST_MAIN(tst_readableparts)
#include "tst_readableparts.moc"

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
#include "diagram.h"
#include "diagramevent/diagrameventaddelement.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidtag.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetproject.h"
#include "qetresult.h"
#include "ui/configpage/pidconfigpage.h"
#include "ui/pidselectiontagwidget.h"
#include "undocommand/changeelementlocationcommand.h"

#include <QDomDocument>
#include <QFile>
#include <QGraphicsSceneMouseEvent>
#include <QLabel>
#include <QScopeGuard>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QUndoStack>

/**
	The identifier of the tags of a P&ID symbol given by its project (step
	9e): a list of the codification, by the name of the file of the symbol
	("pump_centrifugal" -> "PC"), read from a CSV file of codes. A symbol it
	has not takes the identifier of its symbol file, else of its folder, as
	before; an electrical symbol is never given one. A symbol takes it when
	placed or when its type changes; those placed before take it again by
	"Apply the identifiers" on a selection, one undo step. Checked on the
	data, the files (project and CSV), the placing tool, "Change the type",
	the tag of a selection and the page of the project.
*/
class tst_pididentifiers : public QObject
{
	Q_OBJECT

		// A symbol of the family @p family (none: an electrical symbol) whose
		// file gives the identifier @p prefix (none: no attribute), with a
		// text showing its label
	static QString definition(const QString &family, const QString &prefix)
	{
		QString attributes;
		if (!family.isEmpty()) attributes += QStringLiteral(" pid_family=\"%1\"").arg(family);
		if (!prefix.isEmpty()) attributes += QStringLiteral(" prefix=\"%1\"").arg(prefix);
		return QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\"%1>"
			"<uuid uuid=\"{%2}\"/>"
			"<names><name lang=\"en\">Symbol</name></names>"
			"<description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-weight:normal\" antialias=\"false\"/>"
			"<dynamic_text x=\"0\" y=\"25\" z=\"100\" text_width=\"-1\" Halignment=\"AlignHCenter\" "
			"Valignment=\"AlignTop\" frame=\"false\" rotation=\"0\" keep_visual_rotation=\"true\" "
			"text_from=\"ElementInfo\" uuid=\"{%3}\" font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\">"
			"<text></text><info_name>label</info_name></dynamic_text>"
			"</description></definition>")
			.arg(attributes, QUuid::createUuid().toString(QUuid::WithoutBraces),
				 QUuid::createUuid().toString(QUuid::WithoutBraces));
	}

	static ElementsLocation add(QETProject &project, const QString &file,
								const QString &family, const QString &prefix = QString())
	{
		project.embeddedElementCollection()->createDir(
					QStringLiteral("import"), QStringLiteral("test"), NamesList());
		QDomDocument doc;
		doc.setContent(definition(family, prefix));
		project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/test"), file, doc.documentElement());
		return ElementsLocation(QStringLiteral("embed://import/test/") + file, &project);
	}

	static Element *place(Diagram *folio, const ElementsLocation &location)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (state) {
			delete element;
			return nullptr;
		}
		folio->addItem(element);
		return element;
	}

		// Drop a copy of the symbol of @p tool at @p at, as a click does;
		// the copy dropped, nullptr when none
	static Element *drop(DiagramEventAddElement &tool, Diagram *folio, const QPointF &at)
	{
		const QList<Element *> before = folio->elements();
		for (QEvent::Type type : {QEvent::GraphicsSceneMouseMove, QEvent::GraphicsSceneMousePress,
					  QEvent::GraphicsSceneMouseRelease}) {
			QGraphicsSceneMouseEvent event(type);
			event.setButton(Qt::LeftButton);
			event.setButtons(type == QEvent::GraphicsSceneMousePress ? Qt::LeftButton : Qt::NoButton);
			event.setScenePos(at);
			if (type == QEvent::GraphicsSceneMouseMove) tool.mouseMoveEvent(&event);
			else if (type == QEvent::GraphicsSceneMousePress) tool.mousePressEvent(&event);
			else tool.mouseReleaseEvent(&event);
		}
		for (Element *element : folio->elements()) {
			if (!before.contains(element) && element != tool.pendingElement()) {
				return element;
			}
		}
		return nullptr;
	}

	static QString shownLabel(Element *element)
	{
		for (DynamicElementTextItem *text : element->dynamicTextItems()) {
			if (text->infoName() == QLatin1String("label")) return text->toPlainText();
		}
		return QStringLiteral("<no text>");
	}

		// Give @p element a tag, its label made by the model of its project
	static void tag(Element *element, const QString &order)
	{
		DiagramContext information = element->elementInformations();
		information.addValue(PidTag::unitKey(), QStringLiteral("U01"));
		information.addValue(PidTag::trainKey(), QStringLiteral("1"));
		information.addValue(PidTag::orderKey(), order);
		element->setElementInformations(element->withPidLabel(information));
	}

		// The model "{unit} {id} {train}{order:2}" for the equipment, and
		// the identifiers @p identifiers
	static PidCodification withIdentifiers(const QMap<QString, QString> &identifiers)
	{
		PidCodification codification;
		codification.tag_models.insert(QStringLiteral("equipment"),
									   QStringLiteral("{unit} {id} {train}{order:2}"));
		codification.symbol_identifiers = identifiers;
		return codification;
	}

	private slots:
			// ---- the data and the files ----

		void theCodificationKeepsTheIdentifiers()
		{
			PidCodification codification;
			codification.symbol_identifiers.insert(QStringLiteral("pump_centrifugal"), QStringLiteral("PC"));
			codification.symbol_identifiers.insert(QStringLiteral("valve_ball"), QStringLiteral("VBO"));
			QVERIFY(codification.hasCodes());
			QVERIFY(!codification.isEmpty());
			QDomDocument doc;
			QDomElement holder = doc.createElement(QStringLiteral("project"));
			holder.appendChild(codification.toXml(doc));
			PidCodification back;
			back.fromXml(holder);
			QCOMPARE(back, codification);
			QCOMPARE(back.symbolIdentifier(QStringLiteral("pump_centrifugal.elmt")), QStringLiteral("PC"));
			QCOMPARE(back.symbolIdentifier(QStringLiteral("pump_screw.elmt")), QString());

				// a line of a file: the name of the file, ".elmt" or not; in
				// French too; a symbol said twice, or without a name or an
				// identifier, is left out
			int skipped = -1;
			const PidCodification read = PidCodification::fromCsv(QStringLiteral(
				"kind;code;name;family\n"
				"identifier;pump_centrifugal;PC\n"
				"identifiant;valve_ball.elmt;VBO\n"
				"identifier;pump_centrifugal;XX\n"
				"identifier;;P\n"
				"identifier;pump_screw;\n"), &skipped);
			QCOMPARE(skipped, 3);
			QCOMPARE(read.symbol_identifiers, codification.symbol_identifiers);

				// codes of the project, not of the presentation
			const QString codes = read.codesToCsv();
			QVERIFY(codes.contains(QStringLiteral("identifier;pump_centrifugal;PC\n")));
			QVERIFY(!read.presentationToCsv().contains(QStringLiteral("pump_centrifugal")));
			QCOMPARE(PidCodification::fromCsv(codes).symbol_identifiers, codification.symbol_identifiers);

				// a file of codes without identifiers keeps those of the
				// project; one with some says them all
			PidCodification fluids_only;
			fluids_only.fluids << PidCodification::Entry{QStringLiteral("W"), QStringLiteral("Water"), QString()};
			QCOMPARE(fluids_only.completedWith(codification).symbol_identifiers,
					 codification.symbol_identifiers);
			PidCodification other;
			other.symbol_identifiers.insert(QStringLiteral("pump_screw"), QStringLiteral("PK"));
			QCOMPARE(other.completedWith(codification).symbol_identifiers, other.symbol_identifiers);
		}

		void aProjectWithoutIdentifiersSavesAsBefore()
		{
			QDomDocument doc;
			QVERIFY(PidCodification().toXml(doc).isNull());
			PidCodification codification;
			codification.tag_models.insert(QStringLiteral("equipment"), QStringLiteral("{id}"));
			QVERIFY(codification.toXml(doc).firstChildElement(QStringLiteral("symbol_identifier")).isNull());
		}

		void theIdentifiersAreSavedWithTheProject_data()
		{
			QTest::addColumn<QString>("suffix");
			QTest::newRow(".qet") << QStringLiteral(".qet");
			QTest::newRow(".qetz") << QStringLiteral(".qetz");
			QTest::newRow(".qetdb") << QStringLiteral(".qetdb");
		}

		void theIdentifiersAreSavedWithTheProject()
		{
			QFETCH(QString, suffix);
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("identifiers") + suffix);
			const PidCodification codification = withIdentifiers({{QStringLiteral("pump"), QStringLiteral("PX")}});
			QUuid uuid;
			{
				QETProject project;
				Diagram *folio = project.addNewDiagram();
				const ElementsLocation pump = add(project, QStringLiteral("pump.elmt"),
												  QStringLiteral("equipment"), QStringLiteral("AA"));
				project.setPidCodification(codification);
				Element *element = place(folio, pump);
				QVERIFY(element);
				element->takeIdentifier(project.pidCodification());
				tag(element, QStringLiteral("5"));
				QCOMPARE(shownLabel(element), QStringLiteral("U01 PX 105"));
				uuid = element->uuid();
				project.setFilePath(path);
				QVERIFY(project.write().isOk());
			}
			QETProject back(path);
			QCOMPARE(back.pidCodification().symbol_identifiers, codification.symbol_identifiers);
			QCOMPARE(back.diagrams().size(), 1);
			back.diagrams().first()->ensureLoaded();
			Element *element = nullptr;
			for (Element *placed : back.diagrams().first()->elements()) {
				if (placed->uuid() == uuid) element = placed;
			}
			QVERIFY(element);
			QCOMPARE(element->getPrefix(), QStringLiteral("PX"));
			QCOMPARE(shownLabel(element), QStringLiteral("U01 PX 105"));
		}

			// ---- placed, changed, applied again ----

		void aSymbolPlacedTakesTheIdentifierOfTheProject()
		{
			QETProject project;
				// known by the application: the tool places the symbol by the
				// path of the project
			QETApp::registerProject(&project);
			const auto registered = qScopeGuard([&project]() { QETApp::unregisterProject(&project); });
			Diagram *folio = project.addNewDiagram();
			const ElementsLocation listed = add(project, QStringLiteral("pump_centrifugal.elmt"),
												QStringLiteral("equipment"), QStringLiteral("AA"));
			const ElementsLocation not_listed = add(project, QStringLiteral("pump_screw.elmt"),
													QStringLiteral("equipment"), QStringLiteral("BB"));
			const ElementsLocation electrical = add(project, QStringLiteral("relay.elmt"), QString(),
													QStringLiteral("KA"));
			project.setPidCodification(withIdentifiers({{QStringLiteral("pump_centrifugal"), QStringLiteral("PC")},
														{QStringLiteral("relay"), QStringLiteral("XX")}}));

			auto placed = [folio](ElementsLocation location, const QPointF &at) {
				DiagramEventAddElement tool(location, folio);
				return tool.pendingElement() ? drop(tool, folio, at) : nullptr;
			};
				// listed: the identifier of the project, not that of its file
			Element *pump = placed(listed, QPointF(100, 100));
			QVERIFY(pump);
			QCOMPARE(pump->getPrefix(), QStringLiteral("PC"));
				// not listed: that of its file, as before
			Element *screw = placed(not_listed, QPointF(300, 100));
			QVERIFY(screw);
			QCOMPARE(screw->getPrefix(), QStringLiteral("BB"));
				// an electrical symbol: as before, whatever the list says
			Element *relay = placed(electrical, QPointF(500, 100));
			QVERIFY(relay);
			QCOMPARE(relay->getPrefix(), QStringLiteral("KA"));
			QCOMPARE(relay->identifierIn(project.pidCodification()), QStringLiteral("KA"));

				// the list changed afterwards: the symbols placed keep theirs
			project.setPidCodification(withIdentifiers({}));
			QCOMPARE(pump->getPrefix(), QStringLiteral("PC"));
		}

		void changingTheTypeTakesTheIdentifierOfTheProject()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			const ElementsLocation a = add(project, QStringLiteral("a.elmt"), QStringLiteral("equipment"),
										   QStringLiteral("AA"));
			const ElementsLocation b = add(project, QStringLiteral("b.elmt"), QStringLiteral("equipment"),
										   QStringLiteral("BB"));
			const ElementsLocation n = add(project, QStringLiteral("n.elmt"), QStringLiteral("equipment"));
			project.setPidCodification(withIdentifiers({{QStringLiteral("b"), QStringLiteral("QQ")}}));
			Element *element = place(folio, a);
			QVERIFY(element);
			element->takeIdentifier(project.pidCodification());
			tag(element, QStringLiteral("3"));
			QCOMPARE(shownLabel(element), QStringLiteral("U01 AA 103"));

			folio->undoStack().push(new ChangeElementLocationCommand(element, b));
			QCOMPARE(element->getPrefix(), QStringLiteral("QQ"));
			QCOMPARE(shownLabel(element), QStringLiteral("U01 QQ 103"));
				// neither listed nor given by its file: none, never the old one
			folio->undoStack().push(new ChangeElementLocationCommand(element, n));
			QCOMPARE(element->getPrefix(), QString());
			folio->undoStack().undo();
			folio->undoStack().undo();
			QCOMPARE(element->getPrefix(), QStringLiteral("AA"));
			QCOMPARE(shownLabel(element), QStringLiteral("U01 AA 103"));
		}

		void applyingTheIdentifiersIsOneUndoStep()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			const ElementsLocation a = add(project, QStringLiteral("a.elmt"), QStringLiteral("equipment"),
										   QStringLiteral("AA"));
			const ElementsLocation b = add(project, QStringLiteral("b.elmt"), QStringLiteral("equipment"),
										   QStringLiteral("BB"));
			const ElementsLocation e = add(project, QStringLiteral("e.elmt"), QString(), QStringLiteral("KA"));
			project.setPidCodification(withIdentifiers({}));
			Element *first = place(folio, a);
			Element *second = place(folio, b);
			Element *relay = place(folio, e);
			QVERIFY(first && second && relay);
			tag(first, QStringLiteral("1"));
			tag(second, QStringLiteral("2"));
			QCOMPARE(shownLabel(first), QStringLiteral("U01 AA 101"));

				// a list imported after: nothing changes by itself
			project.setPidCodification(withIdentifiers({{QStringLiteral("a"), QStringLiteral("PX")},
														{QStringLiteral("e"), QStringLiteral("XX")}}));
			QCOMPARE(first->getPrefix(), QStringLiteral("AA"));
			QCOMPARE(shownLabel(first), QStringLiteral("U01 AA 101"));

			int changed = -1;
			QUndoCommand *undo = PidTag::identifierUndo(&project, {first, second, relay}, &changed);
			QVERIFY(undo);
			QCOMPARE(changed, 1);
			folio->undoStack().push(undo);
			QCOMPARE(first->getPrefix(), QStringLiteral("PX"));
			QCOMPARE(shownLabel(first), QStringLiteral("U01 PX 101"));
			QCOMPARE(second->getPrefix(), QStringLiteral("BB"));
			QCOMPARE(relay->getPrefix(), QStringLiteral("KA"));

			folio->undoStack().undo();
			QCOMPARE(first->getPrefix(), QStringLiteral("AA"));
			QCOMPARE(shownLabel(first), QStringLiteral("U01 AA 101"));
			folio->undoStack().redo();
			QCOMPARE(shownLabel(first), QStringLiteral("U01 PX 101"));

				// applied again: nothing to change
			QCOMPARE(PidTag::identifierUndo(&project, {first, second, relay}, &changed), nullptr);
			QCOMPARE(changed, 0);
		}

		void theSelectionAppliesTheIdentifiers()
		{
			QETProject project;
			Diagram *folio = project.addNewDiagram();
			const ElementsLocation a = add(project, QStringLiteral("a.elmt"), QStringLiteral("equipment"),
										   QStringLiteral("AA"));
			project.setPidCodification(withIdentifiers({}));
			Element *first = place(folio, a);
			Element *second = place(folio, a);
			QVERIFY(first && second);
			second->setPos(200, 0);
			tag(first, QStringLiteral("1"));
			tag(second, QStringLiteral("2"));
			project.setPidCodification(withIdentifiers({{QStringLiteral("a"), QStringLiteral("PX")}}));

			PidSelectionTagWidget widget({first, second});
			QCOMPARE(widget.applyIdentifiers(), 2);
			QCOMPARE(shownLabel(first), QStringLiteral("U01 PX 101"));
			QCOMPARE(shownLabel(second), QStringLiteral("U01 PX 102"));
			auto *result = widget.findChild<QLabel *>(QStringLiteral("result"));
			QVERIFY(result && !result->text().isEmpty());
				// one step undoes both
			folio->undoStack().undo();
			QCOMPARE(shownLabel(first), QStringLiteral("U01 AA 101"));
			QCOMPARE(shownLabel(second), QStringLiteral("U01 AA 102"));
			folio->undoStack().redo();
			QCOMPARE(widget.applyIdentifiers(), 0);
		}

			// ---- the page of the project ----

		void thePageShowsAndEditsTheIdentifiers()
		{
			QETProject project;
			project.setPidCodification(withIdentifiers({{QStringLiteral("pump_centrifugal"), QStringLiteral("PC")},
														{QStringLiteral("valve_ball"), QStringLiteral("VBO")}}));
			PidConfigPage page(&project);
			QTableWidget *table = page.identifierTable();
			QVERIFY(table);
			QCOMPARE(table->rowCount(), 2);

				// a line added; a symbol said twice is left out, in orange
			page.addIdentifier(QStringLiteral("pump_screw.elmt"), QStringLiteral("PK"));
			page.addIdentifier(QStringLiteral("pump_centrifugal"), QStringLiteral("XX"));
			QCOMPARE(table->rowCount(), 4);
			QVERIFY(table->item(3, 0)->background() != QBrush());
			QVERIFY(table->item(2, 0)->background() == QBrush());
			table->clearSelection();
			table->selectRow(3);
			page.removeSelectedIdentifiers();
			table->clearSelection();
			table->selectRow(1);
			page.removeSelectedIdentifiers();
			QCOMPARE(table->rowCount(), 2);

			page.applyProjectConf();
			QMap<QString, QString> expected;
			expected.insert(QStringLiteral("pump_centrifugal"), QStringLiteral("PC"));
			expected.insert(QStringLiteral("pump_screw"), QStringLiteral("PK"));
			QCOMPARE(project.pidCodification().symbol_identifiers, expected);
		}

		void thePageImportsTheIdentifiers()
		{
			QTemporaryDir dir;
			QVERIFY(dir.isValid());
			const QString path = dir.filePath(QStringLiteral("identifiers.csv"));
			QFile file(path);
			QVERIFY(file.open(QIODevice::WriteOnly));
			file.write("kind;code;name;family\nidentifier;pump_centrifugal;PC\nidentifier;valve_ball;VBO\n");
			file.close();

			QETProject project;
			PidConfigPage page(&project);
			QVERIFY(page.importCsv(path));
			QCOMPARE(page.identifierTable()->rowCount(), 2);
			QVERIFY(page.codeMessage().contains(QStringLiteral("2")));
				// the symbols placed keep theirs: the page says how to give it them
			QVERIFY(page.codeMessage().contains(QStringLiteral("Apply the identifiers")));
			page.applyProjectConf();
			QCOMPARE(project.pidCodification().symbol_identifiers.value(QStringLiteral("valve_ball")),
					 QStringLiteral("VBO"));
		}
};

QET_APP_TEST_MAIN(tst_pididentifiers)
#include "tst_pididentifiers.moc"

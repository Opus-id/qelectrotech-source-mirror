// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/xmlelementcollection.h"
#include "diagram.h"
#include "diagramevent/diagrameventaddelement.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidinterfaceprofile.h"
#include "pidnextpipe.h"
#include "pidsection.h"
#include "pidtag.h"
#include "qetapp.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "ui/diagrampropertieseditordockwidget.h"
#include "ui/elementcommentwidget.h"
#include "ui/elementdatawidget.h"
#include "ui/elementnozzleswidget.h"
#include "ui/elementoptionswidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/elementtagwidget.h"
#include "ui/pidnextpipewidget.h"
#include "ui/pidplacingwidget.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDomDocument>
#include <QGraphicsSceneMouseEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPointer>
#include <QPushButton>
#include <QSignalSpy>
#include <QUndoStack>

// Step 9b-2e: the panel "Symbol to place" of the selection properties. While
// a symbol follows the mouse, out of the Electric profile, the panel shows
// its sections Type and options, Tag and Nozzles; what they set is written on
// the symbol which follows the mouse, with no undo, and taken by every copy
// dropped until the tool ends. What the tag section shows is carried, the
// order left out; the functional unit is the one of the next symbol of the
// project, but in a "Create similar", which copies what its model shows.
class tst_pidplacingpanel : public QObject
{
	Q_OBJECT

	QETProject m_project;
	Diagram *m_folio = nullptr;
		// The steps of the undo stack before a test
	int m_steps = 0;
	ElementsLocation m_pump, m_bubble, m_valve, m_relay;

		// A symbol of 40 x 40 with two terminals, of pipes when @p pid;
		// @p attributes go in <definition>, @p options before its drawing
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &name,
								  const QString &attributes, bool pid = true,
								  const QString &options = QString())
	{
		const QString medium = pid ? QStringLiteral(" medium=\"pipe\"") : QString();
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %1 "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%2}\"/><names><name lang=\"en\">%3</name></names>%4"
			"<description>"
			"<line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\" end1=\"none\" end2=\"none\" "
			"length1=\"1.5\" length2=\"1.5\" style=\"line-style:normal;line-weight:normal;"
			"filling:none;color:black\" antialias=\"false\"/>"
			"<terminal name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"%5/>"
			"<terminal name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"%5/>"
			"</description></definition>").arg(attributes, uuid, name, options, medium));
		return doc.documentElement();
	}

	ElementsLocation add(const QString &file, const QDomElement &definition)
	{
		m_project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/placing"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/placing/") + file, &m_project);
	}

		// The tool placing the symbol at @p location, running on the folio
	DiagramEventAddElement *start(const ElementsLocation &location)
	{
		ElementsLocation placed = location;
		auto *tool = new DiagramEventAddElement(placed, m_folio, QPointF(100, 100));
		m_folio->setEventInterface(tool);
		return tool->pendingElement() ? tool : nullptr;
	}

		// A click of @p tool at @p at: the symbol it places
	Element *drop(DiagramEventAddElement *tool, const QPointF &at)
	{
		const QList<Element *> before = m_folio->elements();
		for (QEvent::Type type : {QEvent::GraphicsSceneMouseMove, QEvent::GraphicsSceneMousePress,
								  QEvent::GraphicsSceneMouseRelease}) {
			QGraphicsSceneMouseEvent event(type);
			event.setButton(Qt::LeftButton);
			event.setButtons(type == QEvent::GraphicsSceneMousePress ? Qt::LeftButton : Qt::NoButton);
			event.setScenePos(at);
			if (type == QEvent::GraphicsSceneMouseMove) tool->mouseMoveEvent(&event);
			else if (type == QEvent::GraphicsSceneMousePress) tool->mousePressEvent(&event);
			else tool->mouseReleaseEvent(&event);
		}
		for (Element *element : m_folio->elements()) {
			if (!before.contains(element) && element != tool->pendingElement()) return element;
		}
		return nullptr;
	}

		// A symbol placed without the tool
	Element *place(const ElementsLocation &location)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (!element || state) return nullptr;
		m_folio->addItem(element);
		return element;
	}

	static QString info(const Element *element, const QString &key)
	{
		return element->elementInformations().value(key).toString();
	}

		// What a click on the item of code @p code of @p list does
	static void pick(QComboBox *list, const QString &code)
	{
		const int index = list->findData(code);
		QVERIFY2(index >= 0, qPrintable(code));
		list->setCurrentIndex(index);
		emit list->activated(index);
	}

		// @p text typed in @p field, then left
	static void type(QLineEdit *field, const QString &text)
	{
		field->setText(text);
		field->setModified(true);
		emit field->textEdited(text);
		emit field->editingFinished();
	}

		// The editor the panel @p dock shows, none when it is empty
	static PropertiesEditorWidget *shown(const DiagramPropertiesEditorDockWidget &dock)
	{
		QCoreApplication::processEvents();
		return dock.editors().isEmpty() ? nullptr : dock.editors().first();
	}

	private slots:
		void initTestCase()
		{
				// known by the application: the tool places a symbol by the
				// path of its project
			QETApp::registerProject(&m_project);
			m_folio = m_project.addNewDiagram();
			m_project.embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("placing"), NamesList());
			QDomDocument a, b, c, d;
			m_pump = add(QStringLiteral("pump.elmt"),
						 definition(a, QStringLiteral("eb711111-1111-1111-1111-111111111111"), QStringLiteral("Pump"),
									QStringLiteral("pid_family=\"equipment\" prefix=\"P\""), true,
									QStringLiteral("<options><option name=\"motor\" default=\"fixed\">"
												   "<value name=\"fixed\"/><value name=\"variable\"/>"
												   "</option></options>")));
			m_bubble = add(QStringLiteral("bubble.elmt"),
						   definition(b, QStringLiteral("eb722222-2222-2222-2222-222222222222"),
									  QStringLiteral("Bubble"),
									  QStringLiteral("pid_family=\"%1\"").arg(PidTag::instrumentFamily())));
			m_valve = add(QStringLiteral("valve.elmt"),
						  definition(c, QStringLiteral("eb733333-3333-3333-3333-333333333333"),
									 QStringLiteral("Valve"),
									 QStringLiteral("pid_family=\"%1\" prefix=\"V\"").arg(PidTag::valveFamily())));
			m_relay = add(QStringLiteral("relay.elmt"),
						  definition(d, QStringLiteral("eb744444-4444-4444-4444-444444444444"),
									 QStringLiteral("Relay"), QString(), false));

			PidCodification codes = m_project.pidCodification();
			for (const QString &family : {QStringLiteral("equipment"), PidTag::instrumentFamily(),
										  PidTag::valveFamily()}) {
				codes.tag_models.insert(family, QStringLiteral("{unit}-{id}{order:2}"));
			}
			codes.functional_units << PidCodification::Entry{QStringLiteral("U01"), QStringLiteral("Lifting"), QString()}
								   << PidCodification::Entry{QStringLiteral("U02"), QStringLiteral("Filters"), QString()};
			m_project.setPidCodification(codes);
		}

		void cleanupTestCase()
		{
			QETApp::unregisterProject(&m_project);
		}

		void init()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			m_steps = m_folio->undoStack().index();
		}

		void cleanup()
		{
			m_folio->clearEventInterface();
			m_folio->clearSelection();
				//What the tool placed leaves the folio as an undo takes it
				//away, the project database told (the stack is the one of
				//the project: the folio itself stays); then what place() put
				//there, which no undo step holds
			while (m_folio->undoStack().index() > m_steps) {
				m_folio->undoStack().undo();
			}
			const QList<Element *> left = m_folio->elements();
			for (Element *element : left) {
				m_folio->removeItem(element);
				delete element;
			}
			PidNextPipe::set(&m_project, PidNextPipe::Setting());
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
		}

			// While a P&ID symbol is placed, the panel shows its sections Type
			// and options, Tag and Nozzles, whatever gets selected; neither its
			// data nor its comment. The tool ended, the panel at rest. An
			// electrical symbol, the Electric profile: nothing changes
		void thePanelShowsTheSymbolToPlace()
		{
			DiagramPropertiesEditorDockWidget dock;
			dock.setDiagram(m_folio);
			QVERIFY(qobject_cast<PidNextPipeWidget *>(shown(dock)));
			Element *other = place(m_pump);
			QVERIFY(other);

			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			auto *panel = qobject_cast<PidPlacingWidget *>(shown(dock));
			QVERIFY(panel);
			QCOMPARE(panel->element(), tool->pendingElement());
			QCOMPARE(PidPlacingWidget::wanted(m_folio), tool->pendingElement());
			QCOMPARE(panel->title(), QStringLiteral("Symbol to place"));
			QCOMPARE(panel->sections().size(), 3);
			QVERIFY(panel->section<ElementOptionsWidget>());
			QVERIFY(panel->section<ElementTagWidget>());
			QVERIFY(panel->section<ElementNozzlesWidget>());
			QVERIFY(!panel->findChild<ElementDataWidget *>());
			QVERIFY(!panel->findChild<ElementCommentWidget *>());
			const QList<QLabel *> titles = panel->findChildren<QLabel *>(PidSection::titleName());
			QCOMPARE(titles.size(), 4);
			QCOMPARE(titles.first()->text(), QStringLiteral("Symbol to place: Pump"));

				//What gets selected while the tool runs does not take the
				//panel, kept as it is; it has it once the tool ends
			other->setSelected(true);
			QCOMPARE(shown(dock), panel);
			m_folio->clearEventInterface();
			QVERIFY(!PidPlacingWidget::wanted(m_folio));
			QVERIFY(qobject_cast<ElementPropertiesWidget *>(shown(dock)));
			m_folio->clearSelection();
			QVERIFY(qobject_cast<PidNextPipeWidget *>(shown(dock)));

				//An electrical symbol has none of the sections
			QVERIFY(start(m_relay));
			QVERIFY(!PidPlacingWidget::wanted(m_folio));
			QVERIFY(qobject_cast<PidNextPipeWidget *>(shown(dock)));
			m_folio->clearEventInterface();

				//The Electric profile: as always
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(start(m_pump));
			QVERIFY(!PidPlacingWidget::wanted(m_folio));
			QVERIFY(!shown(dock));
		}

			// An option chosen while placing: on the symbol which follows the
			// mouse, nothing to undo, nothing in the project; every copy takes
			// it, and one undo takes a copy away. The type is not changed here
		void anOptionSetWhilePlacing()
		{
			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			Element *pending = tool->pendingElement();
			PidPlacingWidget panel(pending);
			const int steps = m_folio->undoStack().index();
			const bool modified = m_project.projectWasModified();

			QComboBox *motor = panel.section<ElementOptionsWidget>()->comboFor(QStringLiteral("motor"));
			QVERIFY(motor);
			motor->setCurrentIndex(motor->findData(QStringLiteral("variable")));
			QCOMPARE(pending->optionChoices().value(QStringLiteral("motor")), QStringLiteral("variable"));
			QCOMPARE(m_folio->undoStack().index(), steps);
			QCOMPARE(m_project.projectWasModified(), modified);
			QCOMPARE(DiagramEventAddElement::placing(pending), tool);
				//The other types of its folder are offered (anotherTypePicked())
			auto *types = panel.findChild<QComboBox *>(QStringLiteral("type_list"));
			QVERIFY(types);
			QVERIFY(types->isEnabled());
			QVERIFY(types->findText(QStringLiteral("Valve")) >= 0);
			QVERIFY(types->findText(QStringLiteral("Relay")) < 0);

			Element *first = drop(tool, QPointF(200, 100));
			QVERIFY(first);
			QVERIFY(!DiagramEventAddElement::placing(first));
			QCOMPARE(first->optionChoices().value(QStringLiteral("motor")), QStringLiteral("variable"));
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			Element *second = drop(tool, QPointF(300, 100));
			QVERIFY(second);
			QCOMPARE(second->optionChoices().value(QStringLiteral("motor")), QStringLiteral("variable"));
			m_folio->undoStack().undo();
			QVERIFY(!m_folio->elements().contains(second));
			QVERIFY(m_folio->elements().contains(first));

				//Back to the default of the symbol: the copies too
			motor->setCurrentIndex(motor->findData(QStringLiteral("fixed")));
			Element *third = drop(tool, QPointF(400, 100));
			QVERIFY(third);
			QVERIFY(!third->optionChoices().contains(QStringLiteral("motor")));
		}

			// What the tag section shows is carried to every copy, its order
			// never: greyed, a copy is numbered once placed. What is written
			// beside a bubble gets its text on the copy, not on the symbol
			// which follows the mouse
		void theTagIsCarried()
		{
			DiagramEventAddElement *tool = start(m_bubble);
			QVERIFY(tool);
			Element *pending = tool->pendingElement();
			PidPlacingWidget panel(pending);
			auto *tag = panel.section<ElementTagWidget>();
			QVERIFY(tag);
			QVERIFY(!tag->orderField()->isEnabled());
			QVERIFY(!tag->nextButton()->isEnabled());
			QVERIFY(tag->orderField()->toolTip().contains(QStringLiteral("Number")));
			const int steps = m_folio->undoStack().index();

			pick(tag->unitField(), QStringLiteral("U01"));
			type(tag->lettersField()->lineEdit(), QStringLiteral("PT"));
			type(tag->trainField(), QStringLiteral("2"));
			type(tag->analysisField()->lineEdit(), QStringLiteral("pH"));
			type(tag->limitsHighField(), QStringLiteral("AH"));
			QCOMPARE(info(pending, PidTag::lettersKey()), QStringLiteral("PT"));
			QCOMPARE(info(pending, PidTag::trainKey()), QStringLiteral("2"));
			QCOMPARE(info(pending, QETInformation::PID_ANALYSIS), QStringLiteral("pH"));
				//The unit left gives the symbol being placed no order
			QVERIFY(info(pending, PidTag::orderKey()).isEmpty());
			QVERIFY(tag->orderField()->text().isEmpty());
			QVERIFY(!pending->showsInformationText(QETInformation::PID_ANALYSIS));
			QCOMPARE(m_folio->undoStack().index(), steps);

			Element *placed = drop(tool, QPointF(200, 100));
			QVERIFY(placed);
			QCOMPARE(info(placed, PidTag::unitKey()), QStringLiteral("U01"));
			QCOMPARE(info(placed, PidTag::lettersKey()), QStringLiteral("PT"));
			QCOMPARE(info(placed, PidTag::trainKey()), QStringLiteral("2"));
			QCOMPARE(info(placed, QETInformation::PID_ANALYSIS), QStringLiteral("pH"));
			QCOMPARE(info(placed, QETInformation::PID_LIMITS_HIGH), QStringLiteral("AH"));
			QVERIFY(info(placed, PidTag::orderKey()).isEmpty());
			QVERIFY(placed->showsInformationText(QETInformation::PID_ANALYSIS));
			QVERIFY(placed->showsInformationText(QETInformation::PID_LIMITS_HIGH));
			QVERIFY(!placed->showsInformationText(QETInformation::PID_LIMITS_LOW));
			QCOMPARE(m_folio->undoStack().index(), steps + 1);
			m_folio->undoStack().undo();
			QVERIFY(!m_folio->elements().contains(placed));
		}

			// The sizes of the nozzles set while placing: every copy has them
		void theNozzlesAreCarried()
		{
			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			Element *pending = tool->pendingElement();
			PidPlacingWidget panel(pending);
			auto *nozzles = panel.section<ElementNozzlesWidget>();
			QVERIFY(nozzles);
			QLineEdit *field = nozzles->fieldFor(QStringLiteral("N1"));
			QVERIFY(field);
			const int steps = m_folio->undoStack().index();
			type(field, QStringLiteral("50"));
			QVERIFY(!pending->nozzleDiameters().isEmpty());
			QCOMPARE(m_folio->undoStack().index(), steps);

			Element *placed = drop(tool, QPointF(200, 100));
			QVERIFY(placed);
			QCOMPARE(placed->nozzleDiameters(), pending->nozzleDiameters());
		}

			// The symbol which follows the mouse shows the functional unit of
			// the next symbol of the project and follows it; a unit chosen in
			// the panel is that setting; a copy has it, not numbered
		void theUnitIsTheOneOfTheNextSymbol()
		{
			PidNextPipe::Setting next;
			next.unit = QStringLiteral("U01");
			next.fluid = QStringLiteral("EB");
			PidNextPipe::set(&m_project, next);
			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			Element *pending = tool->pendingElement();
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U01"));
			PidPlacingWidget panel(pending);
			auto *tag = panel.section<ElementTagWidget>();
			QCOMPARE(tag->unitField()->currentData().toString(), QStringLiteral("U01"));

				//A train typed leaves the setting alone
			type(tag->trainField(), QStringLiteral("1"));
			QCOMPARE(PidNextPipe::of(&m_project).unit, QStringLiteral("U01"));

			pick(tag->unitField(), QStringLiteral("U02"));
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U02"));
			QCOMPARE(PidNextPipe::of(&m_project).unit, QStringLiteral("U02"));
				//The rest of the setting stays
			QCOMPARE(PidNextPipe::of(&m_project).fluid, QStringLiteral("EB"));
			Element *placed = drop(tool, QPointF(200, 100));
			QVERIFY(placed);
			QCOMPARE(info(placed, PidTag::unitKey()), QStringLiteral("U02"));
			QCOMPARE(info(placed, PidTag::trainKey()), QStringLiteral("1"));
			QVERIFY(info(placed, PidTag::orderKey()).isEmpty());

				//Set elsewhere (the "P&ID data" toolbar, a Match): followed
			next = PidNextPipe::of(&m_project);
			next.unit = QStringLiteral("U01");
			PidNextPipe::set(&m_project, next);
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U01"));
			QCOMPARE(tag->unitField()->currentData().toString(), QStringLiteral("U01"));
			next.unit.clear();
			PidNextPipe::set(&m_project, next);
			QVERIFY(info(pending, PidTag::unitKey()).isEmpty());
			Element *without = drop(tool, QPointF(300, 100));
			QVERIFY(without);
			QVERIFY(info(without, PidTag::unitKey()).isEmpty());
			QCOMPARE(info(without, PidTag::trainKey()), QStringLiteral("1"));
		}

			// What was set lasts as long as the tool: the same symbol picked
			// again starts from the defaults of the project
		void theSeriesEndsWithTheTool()
		{
			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			{
				PidPlacingWidget panel(tool->pendingElement());
				QComboBox *motor = panel.section<ElementOptionsWidget>()->comboFor(QStringLiteral("motor"));
				motor->setCurrentIndex(motor->findData(QStringLiteral("variable")));
				type(panel.section<ElementTagWidget>()->trainField(), QStringLiteral("3"));
			}
			QVERIFY(drop(tool, QPointF(200, 100)));
			m_folio->clearEventInterface();

			tool = start(m_pump);
			QVERIFY(tool);
			QVERIFY(!tool->pendingElement()->optionChoices().contains(QStringLiteral("motor")));
			Element *placed = drop(tool, QPointF(300, 100));
			QVERIFY(placed);
			QVERIFY(!placed->optionChoices().contains(QStringLiteral("motor")));
			QVERIFY(info(placed, PidTag::trainKey()).isEmpty());
		}

			// A "Create similar": the panel shows what the tag section of the
			// model shows, its order left out; every copy takes it and is
			// numbered. A unit chosen in the panel is that of the series only
		void aCreateSimilar()
		{
			Element *model = place(m_valve);
			QVERIFY(model);
			DiagramContext information = model->elementInformations();
			information.addValue(PidTag::unitKey(), QStringLiteral("U01"));
			information.addValue(PidTag::orderKey(), QStringLiteral("1"));
			information.addValue(PidTag::componentKey(), QStringLiteral("K21"));
			model->setElementInformations(information);
			PidNextPipe::Setting next;
			next.unit = QStringLiteral("U02");
			PidNextPipe::set(&m_project, next);

			DiagramEventAddElement *tool = start(m_valve);
			QVERIFY(tool);
			Element *pending = tool->pendingElement();
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U02"));
			tool->setLike(model);
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U01"));
			QCOMPARE(info(pending, PidTag::componentKey()), QStringLiteral("K21"));
			QVERIFY(info(pending, PidTag::orderKey()).isEmpty());
			PidPlacingWidget panel(pending);
			auto *tag = panel.section<ElementTagWidget>();
			QCOMPARE(tag->componentField()->text(), QStringLiteral("K21"));

			Element *copy = drop(tool, QPointF(200, 100));
			QVERIFY(copy);
			QCOMPARE(info(copy, PidTag::unitKey()), QStringLiteral("U01"));
			QCOMPARE(info(copy, PidTag::componentKey()), QStringLiteral("K21"));
			QCOMPARE(info(copy, PidTag::orderKey()).toInt(), 2);

				//The unit of the series, not the one of the next symbol
			pick(tag->unitField(), QStringLiteral("U02"));
			type(tag->componentField(), QStringLiteral("K22"));
			next.unit = QStringLiteral("U01");
			PidNextPipe::set(&m_project, next);
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U02"));
			Element *other = drop(tool, QPointF(300, 100));
			QVERIFY(other);
			QCOMPARE(info(other, PidTag::unitKey()), QStringLiteral("U02"));
			QCOMPARE(info(other, PidTag::componentKey()), QStringLiteral("K22"));
			QCOMPARE(info(other, PidTag::orderKey()).toInt(), 1);
			QCOMPARE(PidNextPipe::of(&m_project).unit, QStringLiteral("U01"));
				//The model keeps what it has
			QCOMPARE(info(model, PidTag::componentKey()), QStringLiteral("K21"));
		}

			// Another type picked in the list of the panel while placing: the
			// symbol which follows the mouse is made anew, where it stood,
			// turned and mirrored the same, with what was set; nothing to
			// undo, nothing in the project; the panel shows it, the tool says
			// it (the last symbol placed), every copy is of the new type
		void anotherTypePicked()
		{
			PidNextPipe::Setting next;
			next.unit = QStringLiteral("U01");
			PidNextPipe::set(&m_project, next);
			DiagramPropertiesEditorDockWidget dock;
			dock.setDiagram(m_folio);
			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			QPointer<Element> pump = tool->pendingElement();
			QCOMPARE(pump->getPrefix(), QStringLiteral("P"));
			auto *panel = qobject_cast<PidPlacingWidget *>(shown(dock));
			QVERIFY(panel);
			QComboBox *motor = panel->section<ElementOptionsWidget>()->comboFor(QStringLiteral("motor"));
			motor->setCurrentIndex(motor->findData(QStringLiteral("variable")));
			type(panel->section<ElementTagWidget>()->trainField(), QStringLiteral("2"));
			type(panel->section<ElementNozzlesWidget>()->fieldFor(QStringLiteral("N1")), QStringLiteral("50"));
			const NozzleDiameters sizes = pump->nozzleDiameters();
			QVERIFY(!sizes.isEmpty());
			QKeyEvent space(QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier);
			tool->keyPressEvent(&space);
			pump->setHorizontalMirror(true);
			const qreal rotation = pump->rotation();
			QVERIFY(!qFuzzyIsNull(rotation));
			const QPointF pos = pump->pos();
			const int steps = m_folio->undoStack().index();
			const bool modified = m_project.projectWasModified();
			QSignalSpy told(tool, &DiagramEventAddElement::typeChanged);

			auto *types = panel->findChild<QComboBox *>(QStringLiteral("type_list"));
			QVERIFY(types && types->isEnabled());
			const int valve = types->findText(QStringLiteral("Valve"));
			QVERIFY(valve >= 0);
			emit types->activated(valve);
				//Once the list is left
			QCOMPARE(tool->pendingElement(), pump.data());
			QCOMPARE(types->currentText(), QStringLiteral("Pump"));
			QCoreApplication::processEvents();
			Element *pending = tool->pendingElement();
			QVERIFY(pending && pending != pump.data());
			QVERIFY(!pump || !pump->diagram());
			QCOMPARE(pending->name(), QStringLiteral("Valve"));
			QCOMPARE(pending->diagram(), m_folio);
			QCOMPARE(DiagramEventAddElement::placing(pending), tool);
			QCOMPARE(told.size(), 1);
			QCOMPARE(told.first().first().value<ElementsLocation>().fileName(), QStringLiteral("valve.elmt"));
			QCOMPARE(pending->pos(), pos);
			QCOMPARE(pending->rotation(), rotation);
			QVERIFY(pending->hasHorizontalMirror());
			QVERIFY(!pending->hasVerticalMirror());
			QCOMPARE(pending->nozzleDiameters(), sizes);
			QCOMPARE(info(pending, PidTag::trainKey()), QStringLiteral("2"));
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U01"));
				//The identifier of the new type, as "Change type"
			QCOMPARE(pending->getPrefix(), QStringLiteral("V"));
			QCOMPARE(m_folio->undoStack().index(), steps);
			QCOMPARE(m_project.projectWasModified(), modified);

				//The panel made again for it
			panel = qobject_cast<PidPlacingWidget *>(shown(dock));
			QVERIFY(panel);
			QCOMPARE(panel->element(), pending);
			QCOMPARE(panel->findChildren<QLabel *>(PidSection::titleName()).first()->text(),
					 QStringLiteral("Symbol to place: Valve"));
			QCOMPARE(panel->findChild<QComboBox *>(QStringLiteral("type_list"))->currentText(),
					 QStringLiteral("Valve"));
			QCOMPARE(panel->section<ElementTagWidget>()->trainField()->text(), QStringLiteral("2"));

				//It still follows the unit of the next symbol
			next.unit = QStringLiteral("U02");
			PidNextPipe::set(&m_project, next);
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U02"));

			Element *placed = drop(tool, QPointF(200, 100));
			QVERIFY(placed);
			QCOMPARE(placed->name(), QStringLiteral("Valve"));
			QCOMPARE(placed->rotation(), rotation);
			QVERIFY(placed->hasHorizontalMirror());
			QCOMPARE(placed->nozzleDiameters(), sizes);
			QCOMPARE(info(placed, PidTag::trainKey()), QStringLiteral("2"));
			QCOMPARE(info(placed, PidTag::unitKey()), QStringLiteral("U02"));
			QVERIFY(info(placed, PidTag::orderKey()).isEmpty());
			QCOMPARE(m_folio->undoStack().index(), steps + 1);

				//An option the valve does not offer waited for the pump
			QVERIFY(tool->changeType(m_pump));
			QCOMPARE(tool->pendingElement()->name(), QStringLiteral("Pump"));
			QCOMPARE(tool->pendingElement()->optionChoices().value(QStringLiteral("motor")),
					 QStringLiteral("variable"));
			QCOMPARE(told.size(), 2);
			Element *back = drop(tool, QPointF(300, 100));
			QVERIFY(back);
			QCOMPARE(back->name(), QStringLiteral("Pump"));
			QCOMPARE(back->optionChoices().value(QStringLiteral("motor")), QStringLiteral("variable"));
			QCOMPARE(back->getPrefix(), QStringLiteral("P"));
		}

			// Only another type of the symbol being placed: never the same,
			// never an electrical symbol in place of a P&ID one. A type picked
			// with nothing set takes the defaults of a symbol placed new, and
			// keeps no field of the other
		void onlyAnotherType()
		{
			DiagramEventAddElement *tool = start(m_bubble);
			QVERIFY(tool);
			Element *pending = tool->pendingElement();
			QSignalSpy told(tool, &DiagramEventAddElement::typeChanged);
			QVERIFY(!tool->changeType(m_relay));
			QVERIFY(!tool->changeType(m_bubble));
			QVERIFY(!tool->changeType(ElementsLocation()));
			QCOMPARE(tool->pendingElement(), pending);
			QCOMPARE(told.size(), 0);

				//Letters typed for the bubble are not given a pump, which
				//shows none; they waited for the bubble
			{
				PidPlacingWidget panel(pending);
				type(panel.section<ElementTagWidget>()->lettersField()->lineEdit(), QStringLiteral("PT"));
			}
			QVERIFY(tool->changeType(m_pump));
			pending = tool->pendingElement();
			QVERIFY(info(pending, PidTag::lettersKey()).isEmpty());
			QVERIFY(!pending->optionChoices().contains(QStringLiteral("motor")));
			Element *placed = drop(tool, QPointF(200, 100));
			QVERIFY(placed);
			QCOMPARE(placed->name(), QStringLiteral("Pump"));
			QVERIFY(info(placed, PidTag::lettersKey()).isEmpty());
			QVERIFY(tool->changeType(m_bubble));
			QCOMPARE(info(tool->pendingElement(), PidTag::lettersKey()), QStringLiteral("PT"));
		}

			// A "Create similar" whose type is changed: the copies are of the
			// new type, with the unit of the model, and numbered
		void anotherTypeOfACreateSimilar()
		{
			Element *model = place(m_pump);
			QVERIFY(model);
			DiagramContext information = model->elementInformations();
			information.addValue(PidTag::unitKey(), QStringLiteral("U01"));
			information.addValue(PidTag::orderKey(), QStringLiteral("1"));
			model->setElementInformations(information);
			model->setOptionChoices({{QStringLiteral("motor"), QStringLiteral("variable")}});

			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			tool->setLike(model);
			QVERIFY(tool->changeType(m_valve));
			Element *pending = tool->pendingElement();
			QCOMPARE(info(pending, PidTag::unitKey()), QStringLiteral("U01"));
			QVERIFY(info(pending, PidTag::orderKey()).isEmpty());
			Element *copy = drop(tool, QPointF(200, 100));
			QVERIFY(copy);
			QCOMPARE(copy->name(), QStringLiteral("Valve"));
			QCOMPARE(info(copy, PidTag::unitKey()), QStringLiteral("U01"));
			QVERIFY(!info(copy, PidTag::orderKey()).isEmpty());
				//The model keeps its type
			QCOMPARE(model->name(), QStringLiteral("Pump"));
		}

			// Enter goes to the next line, in this panel and in the one of the
			// next pipe (PidEnterKey)
		void enterGoesFromLineToLine()
		{
			DiagramEventAddElement *tool = start(m_pump);
			QVERIFY(tool);
			PidPlacingWidget panel(tool->pendingElement());
			auto *tag = panel.section<ElementTagWidget>();
			QVERIFY(tag);
			PidNextPipeWidget next(&m_project);
			struct Case { QWidget *panel; QWidget *from; QWidget *to; };
			const QList<Case> cases{
				{&panel, tag->unitField(), tag->trainField()},
				{&next, next.list(PidNextPipeLists::Fluid), next.list(PidNextPipeLists::PipingClass)}};
			for (const Case &c : cases) {
				c.panel->show();
				c.panel->activateWindow();
				QVERIFY(QTest::qWaitForWindowActive(c.panel));
				c.from->setFocus();
				QTest::keyClick(c.from, Qt::Key_Return);
				QTRY_COMPARE(QApplication::focusWidget(), c.to);
				QTest::keyClick(c.to, Qt::Key_Return, Qt::ShiftModifier);
				QTRY_COMPARE(QApplication::focusWidget(), c.from);
			}
		}
};

QET_APP_TEST_MAIN(tst_pidplacingpanel)
#include "tst_pidplacingpanel.moc"

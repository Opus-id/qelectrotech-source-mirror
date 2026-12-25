// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "factory/propertieseditorfactory.h"
#include "pidcodification.h"
#include "pidtag.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "titleblockproperties.h"
#include "ui/elementinfopartwidget.h"
#include "ui/elementinfowidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/multielementinfowidget.h"
#include "ui/pidselectiontagwidget.h"
#include "ui/pidselectionwidget.h"

#include <QComboBox>
#include <QDomDocument>
#include <QLabel>
#include <QLineEdit>
#include <QUndoStack>

#include <memory>

// The tag of several P&ID symbols at once (9e-0-bis): the functional unit and
// the train of a selection, and "Number", which gives the symbols without an
// order the next ones, folio by folio, then from left to right and from top
// to bottom, or every symbol again. Each is one undo step of its own.
class tst_pidselectiontag : public QObject
{
	Q_OBJECT

		// A symbol of 40 x 40 with a text showing its label; @p attributes go
		// in <definition> (pid_family, prefix...)
	static QDomElement definition(QDomDocument &doc, const QString &uuid, const QString &name,
								  const QString &attributes)
	{
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %1 "
			"width=\"40\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"{%2}\"/><names><name lang=\"en\">%3</name></names>"
			"<description>"
			"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<dynamic_text x=\"0\" y=\"25\" z=\"100\" text_width=\"-1\" "
			"Halignment=\"AlignHCenter\" Valignment=\"AlignTop\" frame=\"false\" "
			"rotation=\"0\" keep_visual_rotation=\"true\" text_from=\"ElementInfo\" "
			"uuid=\"{%4}\" font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\">"
			"<text></text><info_name>label</info_name></dynamic_text>"
			"</description></definition>")
			.arg(attributes, uuid, name, QUuid::createUuid().toString(QUuid::WithoutBraces)));
		return doc.documentElement();
	}

	static ElementsLocation add(QETProject &project, const QString &file, const QDomElement &definition)
	{
		project.embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/test"), file, definition);
		return ElementsLocation(QStringLiteral("embed://import/test/") + file, &project);
	}

	Element *place(const ElementsLocation &location, qreal x, qreal y = 0)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (element) {
			m_folio->addItem(element);
			element->setPos(x, y);
		}
		return element;
	}

	static QString label(const Element *element)
	{
		return element->elementInformations().value(QStringLiteral("label")).toString();
	}

	static QString order(const Element *element)
	{
		return element->elementInformations().value(PidTag::orderKey()).toString();
	}

	static QString unitOf(const Element *element)
	{
		return element->elementInformations().value(PidTag::unitKey()).toString();
	}

		// Give @p element a tag, its label made by the model of its project
	static Element *tag(Element *element, const QString &unit, const QString &train,
						const QString &order, const QString &letters = QString())
	{
		DiagramContext information = element->elementInformations();
		if (!unit.isEmpty()) information.addValue(PidTag::unitKey(), unit);
		if (!train.isEmpty()) information.addValue(PidTag::trainKey(), train);
		if (!order.isEmpty()) information.addValue(PidTag::orderKey(), order);
		if (!letters.isEmpty()) information.addValue(PidTag::lettersKey(), letters);
		element->setElementInformations(element->withPidLabel(information));
		return element;
	}

	static PidCodification codification()
	{
		PidCodification codification;
		const QString model = QStringLiteral("{unit} {id} {train}{order:2}");
		codification.tag_models.insert(QStringLiteral("equipment"), model);
		codification.tag_models.insert(QStringLiteral("instrument"), model);
		codification.functional_units << PidCodification::Entry{QStringLiteral("U01"), QStringLiteral("Lifting"), QString()}
									  << PidCodification::Entry{QStringLiteral("U02"), QStringLiteral("Filters"), QString()};
		return codification;
	}

	QUndoStack &stack() { return m_folio->undoStack(); }

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
		// a: an equipment, identifier AA; i: an instrument bubble; e: an
		// electrical symbol
	ElementsLocation m_a, m_i, m_e;

	private slots:
		void init()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("test"), NamesList());
			QDomDocument da, di, de;
			m_a = add(*m_project, "a.elmt", definition(da, "11111111-1111-1111-1111-111111111111", "A",
							QStringLiteral("pid_family=\"equipment\" prefix=\"AA\"")));
			m_i = add(*m_project, "i.elmt", definition(di, "66666666-6666-6666-6666-666666666666", "I",
							QStringLiteral("pid_family=\"instrument\"")));
			m_e = add(*m_project, "e.elmt", definition(de, "44444444-4444-4444-4444-444444444444", "E", QString()));
			QVERIFY(m_a.exist() && m_i.exist() && m_e.exist());
			m_folio = m_project->addNewDiagram();
			m_project->setPidCodification(codification());
		}

		void cleanup()
		{
			delete m_project;
			m_project = nullptr;
		}

			// The properties of several symbols at once, opened from the
			// device navigator: the label made by a model is not typed there,
			// as with one symbol; that of electrical symbols is
		void theLabelsOfSeveralSymbolsStayThoseOfTheModel()
		{
			Element *first = tag(place(m_a, 0), QStringLiteral("U01"), QStringLiteral("1"), QStringLiteral("1"));
			Element *second = tag(place(m_a, 100), QStringLiteral("U01"), QStringLiteral("1"), QStringLiteral("2"));
			Element *wired = place(m_e, 200), *other = place(m_e, 300);
			const QString was = label(first), next = label(second);
			QVERIFY(!was.isEmpty() && !next.isEmpty() && was != next);
			auto part = [](QWidget &panel, const QString &key) -> ElementInfoPartWidget * {
				auto *information = panel.findChild<ElementInfoWidget *>();
				if (!information) return nullptr;
				for (auto *row : information->findChildren<ElementInfoPartWidget *>())
					if (row->key() == key) return row;
				return nullptr;
			};
				// Greyed: its line edit is (ElementInfoPartWidget::setEnabled())
			auto typable = [](ElementInfoPartWidget *row) {
				const auto *edit = row ? row->findChild<QLineEdit *>() : nullptr;
				return edit && edit->isEnabled();
			};
			auto type = [](ElementInfoPartWidget *row, const QString &text) {
				row->setText(text);
				emit row->textEdited(text);
			};

			ElementPropertiesWidget panel(QList<Element *>{first, second});
			auto *label_row = part(panel, QStringLiteral("label"));
			auto *comment_row = part(panel, QStringLiteral("comment"));
			QVERIFY(label_row && comment_row);
			QVERIFY(!typable(label_row));
			QVERIFY(!label_row->toolTip().isEmpty());
			QVERIFY(typable(comment_row));
			type(label_row, QStringLiteral("X"));
			type(comment_row, QStringLiteral("to check"));
			panel.apply();
			QCOMPARE(label(first), was);
			QCOMPARE(label(second), next);
			for (Element *element : {first, second})
				QCOMPARE(element->elementInformations().value(QStringLiteral("comment")).toString(),
						 QStringLiteral("to check"));

			ElementPropertiesWidget mixed(QList<Element *>{wired, first});
			QVERIFY(!typable(part(mixed, QStringLiteral("label"))));

			ElementPropertiesWidget electrical(QList<Element *>{wired, other});
			label_row = part(electrical, QStringLiteral("label"));
			QVERIFY(typable(label_row));
			QVERIFY(label_row->toolTip().isEmpty());
			type(label_row, QStringLiteral("K1"));
			electrical.apply();
			QCOMPARE(label(wired), QStringLiteral("K1"));
			QCOMPARE(label(other), QStringLiteral("K1"));
		}

			// "On dessine d'abord, on repère ensuite": a unit for the
			// selection, then "Number", from left to right; two undo steps
		void aUnitThenNumbersAreTwoSteps()
		{
			Element *right = place(m_a, 200);
			Element *left = place(m_a, 0);
			Element *middle = place(m_a, 100);
			PidSelectionTagWidget panel({right, left, middle});
			QVERIFY(!panel.unitIsMixed());
			QCOMPARE(panel.unitText(), QString());

			const int before = stack().index();
			panel.setUnitText(QStringLiteral("U02"));
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
				// Giving a unit numbers nothing, and no tag is written
				// without an order (step 10-d-1)
			QCOMPARE(unitOf(left), QStringLiteral("U02"));
			QCOMPARE(label(left), QString());
			QCOMPARE(order(left), QString());

			QCOMPARE(panel.number(), 3);
			QCOMPARE(stack().index(), before + 2);
			QCOMPARE(label(left), QStringLiteral("U02 AA 001"));
			QCOMPARE(label(middle), QStringLiteral("U02 AA 002"));
			QCOMPARE(label(right), QStringLiteral("U02 AA 003"));
			QCOMPARE(left->elementInformations().value(PidTag::trainKey()).toString(), QStringLiteral("0"));

			stack().undo();
			QCOMPARE(unitOf(middle), QStringLiteral("U02"));
			QCOMPARE(label(middle), QString());
			stack().undo();
			QVERIFY(!middle->elementInformations().contains(PidTag::unitKey()));
			stack().redo();
			stack().redo();
			QCOMPARE(label(right), QStringLiteral("U02 AA 003"));
		}

			// 10-g-bis: trains in letters: a 0 written before is none, as no
			// train; the field takes one letter; "Number" gives no 0
		void trainsInLetters()
		{
			PidCodification letters = codification();
			letters.train_letters = true;
			m_project->setPidCodification(letters);
			Element *zero = tag(place(m_a, 0), "U01", "0", "");
			Element *none = tag(place(m_a, 100), "U01", "", "");
			PidSelectionTagWidget panel({zero, none});
			QCOMPARE(panel.trainText(), QString());
			auto *train = panel.findChild<QLineEdit *>(QStringLiteral("train"));
			QVERIFY(train);
			QCOMPARE(train->maxLength(), 1);
			QCOMPARE(panel.number(), 2);
			QCOMPARE(label(zero), QStringLiteral("U01 AA 01"));
			QCOMPARE(label(none), QStringLiteral("U01 AA 02"));
			QVERIFY(none->elementInformations().value(PidTag::trainKey()).toString().isEmpty());
		}

			// By default only the symbols without an order get one, after the
			// highest of the project; the numbered ones keep theirs
		void onlyTheUnnumberedByDefault()
		{
			tag(place(m_a, 500), "U01", "1", "5");                 // not selected
			Element *kept = tag(place(m_a, 0), "U01", "1", "2");
			Element *b = tag(place(m_a, 200), "U01", "1", "");
			Element *c = tag(place(m_a, 100), "U01", "1", "");
			Element *other_unit = tag(place(m_a, 300), "U02", "1", "");
			PidSelectionTagWidget panel({kept, b, c, other_unit});
			QCOMPARE(panel.number(), 3);
			QCOMPARE(label(kept), QStringLiteral("U01 AA 102"));
			QCOMPARE(label(c), QStringLiteral("U01 AA 106"));
			QCOMPARE(label(b), QStringLiteral("U01 AA 107"));
			QCOMPARE(label(other_unit), QStringLiteral("U02 AA 101"));
				// A second click: nothing left to number, no undo step
			const int before = stack().index();
			QCOMPARE(panel.number(), 0);
			QCOMPARE(stack().index(), before);
			QVERIFY(!panel.findChild<QLabel *>(QStringLiteral("result"))->text().isEmpty());
		}

			// "Number again": the whole selection in order, the orders it
			// had freed, after those of the symbols left out
		void numberAgainFreesTheOrders()
		{
			tag(place(m_a, 500), "U01", "1", "1");                 // not selected
			Element *a = tag(place(m_a, 200), "U01", "1", "7");
			Element *b = tag(place(m_a, 0), "U01", "1", "3");
			Element *c = tag(place(m_a, 100), "U01", "1", "9");
			PidSelectionTagWidget panel({a, b, c});
			panel.setNumberAgain(true);
			QCOMPARE(panel.number(), 3);
			QCOMPARE(order(b), QStringLiteral("2"));
			QCOMPARE(order(c), QStringLiteral("3"));
			QCOMPARE(order(a), QStringLiteral("4"));
			stack().undo();
			QCOMPARE(order(a), QStringLiteral("7"));
			QCOMPARE(order(c), QStringLiteral("9"));
		}

			// Instruments: numbered one after the other by loop (in series,
			// whatever their letters); numbered again, a loop stays a loop
		void instrumentsInARowAndLoopsKept()
		{
			Element *pt = tag(place(m_i, 0), "U01", "1", "", "PT");
			Element *pic = tag(place(m_i, 100), "U01", "1", "", "PIC");
			PidSelectionTagWidget panel({pt, pic});
			QCOMPARE(panel.number(), 2);
			QCOMPARE(label(pt), QStringLiteral("U01 PT 101"));
			QCOMPARE(label(pic), QStringLiteral("U01 PIC 102"));

			Element *lt = tag(place(m_i, 300), "U01", "1", "5", "LT");
			Element *lic = tag(place(m_i, 200), "U01", "1", "5", "LIC");
			tag(pic, "U01", "1", "8", "PIC");
			PidSelectionTagWidget again({pt, pic, lt, lic});
			again.setNumberAgain(true);
			again.number();
			QCOMPARE(order(pt), QStringLiteral("1"));
			QCOMPARE(order(pic), QStringLiteral("2"));
			QCOMPARE(order(lic), QStringLiteral("3"));
			QCOMPARE(order(lt), QStringLiteral("3"));
		}

			// A selection with electrical symbols: the P&ID part edits the
			// P&ID symbols only and says how many
		void aMixedSelectionTagsTheSymbolsOfAModel()
		{
			Element *a = place(m_a, 0);
			Element *b = place(m_a, 100);
			Element *e = place(m_e, 200);
			PidSelectionTagWidget panel({a, b, e});
			QCOMPARE(PidSelectionTagWidget::taggedElements({a, b, e}).size(), 2);
			QVERIFY(panel.findChild<QLabel *>(QStringLiteral("header"))->text().contains(QStringLiteral("2")));
			panel.setUnitText(QStringLiteral("U01"));
			panel.apply();
			QCOMPARE(a->elementInformations().value(PidTag::unitKey()).toString(), QStringLiteral("U01"));
			QVERIFY(!e->elementInformations().contains(PidTag::unitKey()));
			QCOMPARE(panel.number(), 2);
			QVERIFY(!e->elementInformations().contains(PidTag::orderKey()));
		}

			// The selection panel has this section for P&ID symbols of a
			// model; electrical symbols keep the panel of upstream
		void theFactoryGivesThisSection()
		{
			Element *a = place(m_a, 0);
			Element *b = place(m_a, 100);
			Element *e = place(m_e, 200);
			Element *f = place(m_e, 300);
			std::unique_ptr<PropertiesEditorWidget> pid(PropertiesEditorFactory::propertiesEditor({a, b}, nullptr));
			auto *panel = qobject_cast<PidSelectionWidget *>(pid.get());
			QVERIFY(panel);
			QVERIFY(!panel->tagWidget()->isHidden());
				// The same editor, given the new selection
			QCOMPARE(PropertiesEditorFactory::propertiesEditor({a, e}, pid.get()), pid.get());
			std::unique_ptr<PropertiesEditorWidget> wires(PropertiesEditorFactory::propertiesEditor({e, f}, nullptr));
			QVERIFY(qobject_cast<MultiElementInfoWidget *>(wires.get()));

				// No model of tag: the panel without this section
			m_project->setPidCodification(PidCodification());
			std::unique_ptr<PropertiesEditorWidget> none(PropertiesEditorFactory::propertiesEditor({a, b}, nullptr));
			panel = qobject_cast<PidSelectionWidget *>(none.get());
			QVERIFY(panel);
			QVERIFY(panel->tagWidget()->isHidden());
		}

			// The units offered: the plant of the folio first, then those of
			// the codification; units which differ say so
		void theUnitsOffered()
		{
			TitleBlockProperties block = m_folio->border_and_titleblock.exportTitleBlock();
			block.plant = QStringLiteral("U05");
			m_folio->border_and_titleblock.importTitleBlock(block);
			Element *a = tag(place(m_a, 0), "U01", "", "");
			Element *b = tag(place(m_a, 100), "U02", "", "");
			PidSelectionTagWidget panel({a, b});
			QCOMPARE(panel.offeredUnits().mid(0, 3),
					 QStringList({QStringLiteral("U05"), QStringLiteral("U01"), QStringLiteral("U02")}));
			QVERIFY(panel.unitIsMixed());
			QCOMPARE(panel.unitText(), QString());
				// Left alone: nothing changes
			QVERIFY(!panel.associatedUndo());
		}

			// The item code when every symbol is a valve, the set pressure
			// when every one is a safety valve (5l-1e)
		void theFieldsOfTheValves()
		{
			QDomDocument dv, ds;
			const ElementsLocation valve = add(*m_project, "v.elmt", definition(dv, "77777777-7777-7777-7777-777777777777", "V",
							QStringLiteral("pid_family=\"valve\" pid_class=\"valve\" prefix=\"V\"")));
			const ElementsLocation safety = add(*m_project, "s.elmt", definition(ds, "88888888-8888-8888-8888-888888888888", "S",
							QStringLiteral("pid_family=\"valve\" pid_class=\"safety_valve\" prefix=\"SV\"")));
				// A model for the valves worked by hand only: the code goes to
				// the safety valves of the selection too, their label unmade
			PidCodification with_valves = codification();
			with_valves.tag_models.insert(PidTag::manualValveKey(), QStringLiteral("{component}"));
			m_project->setPidCodification(with_valves);
			Element *v = place(valve, 0), *w = place(valve, 100);
			Element *s = place(safety, 200), *t = place(safety, 300);
			Element *a = place(m_a, 400);
			auto field = [](PidSelectionTagWidget &panel, const QString &name) {
				return panel.findChild<QLineEdit *>(name);
			};
			const QString code = QStringLiteral("component"), pressure = QStringLiteral("set_pressure");
			auto info = [](const Element *element, const QString &key) {
				return element->elementInformations().value(key).toString();
			};

			PidSelectionTagWidget panel({v, w, a});
			QVERIFY(field(panel, code)->isHidden());
			QVERIFY(field(panel, pressure)->isHidden());

			tag(v, "", "", "")->setElementInformations([v]() {
				DiagramContext information = v->elementInformations();
				information.addValue(PidTag::componentKey(), QStringLiteral("11AA22"));
				return information;
			}());
			panel.setElements({v, w, s});
			QVERIFY(!field(panel, code)->isHidden());
			QVERIFY(field(panel, pressure)->isHidden());
			QCOMPARE(field(panel, code)->text(), QString());
			QVERIFY(!field(panel, code)->placeholderText().isEmpty());
			QVERIFY(!panel.associatedUndo());
			const int before = stack().index();
			field(panel, code)->setText(QStringLiteral("33BB44"));
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			for (const Element *element : {v, w, s}) {
				QCOMPARE(info(element, PidTag::componentKey()), QStringLiteral("33BB44"));
			}
			QCOMPARE(label(w), QStringLiteral("33BB44"));
			QCOMPARE(label(s), QString());
				// Emptied where they share it: it goes
			field(panel, code)->clear();
			panel.apply();
			QVERIFY(!s->elementInformations().contains(PidTag::componentKey()));
			stack().undo();
			stack().undo();
			QCOMPARE(info(v, PidTag::componentKey()), QStringLiteral("11AA22"));
			QVERIFY(!w->elementInformations().contains(PidTag::componentKey()));

				// The set pressure, with its text under each in the same step
				// even without a model for them, which the unit needs
			QVERIFY(PidSelectionTagWidget::isWanted({s, t}));
			QVERIFY(!PidSelectionTagWidget::isWanted({s, place(m_e, 500)}));
			panel.setElements({s, t});
			QVERIFY(!field(panel, pressure)->isHidden());
			QVERIFY(field(panel, pressure)->isEnabled());
			QVERIFY(!field(panel, QStringLiteral("train"))->isEnabled());
			const int then = stack().index();
			field(panel, pressure)->setText(QStringLiteral("6 barg"));
			panel.apply();
			QCOMPARE(stack().index(), then + 1);
			for (const Element *element : {s, t}) {
				QCOMPARE(info(element, QETInformation::PID_SET_PRESSURE), QStringLiteral("6 barg"));
				QVERIFY(element->showsInformationText(QETInformation::PID_SAFETY_TEXT));
			}
			stack().undo();
			QVERIFY(!t->elementInformations().contains(QETInformation::PID_SET_PRESSURE));
			QVERIFY(!t->showsInformationText(QETInformation::PID_SAFETY_TEXT));
		}

			// In the window of a selection, the unit and the information
			// are applied as one undo step
		void theWindowAppliesAllInOneStep()
		{
			Element *a = place(m_a, 0);
			Element *b = place(m_a, 100);
			PidSelectionWidget panel({a, b});
			panel.setLiveEdit(false);
			panel.informationWidget()->setFieldText(QETInformation::ELMT_MANUFACTURER, QStringLiteral("ACME"));
			panel.tagWidget()->setUnitText(QStringLiteral("U02"));
			const int before = stack().index();
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(a->elementInformations().value(QETInformation::ELMT_MANUFACTURER).toString(), QStringLiteral("ACME"));
			QCOMPARE(unitOf(b), QStringLiteral("U02"));
			stack().undo();
			QVERIFY(!a->elementInformations().contains(QETInformation::ELMT_MANUFACTURER));
			QVERIFY(!b->elementInformations().contains(PidTag::unitKey()));

				// "Number" gives what is typed in the information first, and
				// the information read again does not undo it
			panel.updateUi();
			panel.informationWidget()->setFieldText(QETInformation::ELMT_MANUFACTURER, QStringLiteral("ACME"));
			QCOMPARE(panel.tagWidget()->number(), 2);
			panel.apply();
			QCOMPARE(a->elementInformations().value(QETInformation::ELMT_MANUFACTURER).toString(), QStringLiteral("ACME"));
			QCOMPARE(order(a), QStringLiteral("1"));
			QCOMPARE(order(b), QStringLiteral("2"));
		}

			// In the selection panel (live), the unit is applied when it is
			// left, and the Plant row of the information and the unit follow
			// each other
		void livePanelAndPlantRowFollowEachOther()
		{
			Element *a = place(m_a, 0);
			Element *b = place(m_a, 100);
			PidSelectionWidget panel({a, b});
			panel.setLiveEdit(true);
			auto *unit = panel.findChild<QComboBox *>(QStringLiteral("unit"));
			QVERIFY(unit);
			panel.tagWidget()->setUnitText(QStringLiteral("U01"));
			const int before = stack().index();
			emit unit->lineEdit()->editingFinished();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(unitOf(a), QStringLiteral("U01"));
				// Left again without a change: nothing more
			emit unit->lineEdit()->editingFinished();
			QCOMPARE(stack().index(), before + 1);

			panel.informationWidget()->setFieldText(QETInformation::ELMT_PLANT, QStringLiteral("U07"));
			QCOMPARE(unitOf(b), QStringLiteral("U07"));
			QCoreApplication::processEvents();
			QCOMPARE(panel.tagWidget()->unitText(), QStringLiteral("U07"));
		}
};

QET_APP_TEST_MAIN(tst_pidselectiontag)
#include "tst_pidselectiontag.moc"

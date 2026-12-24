// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "factory/propertieseditorfactory.h"
#include "pidcodification.h"
#include "pidsection.h"
#include "pidstatus.h"
#include "pidtag.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "ui/elementoptionswidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/multielementinfowidget.h"
#include "ui/pidselectionoptionswidget.h"
#include "ui/pidselectiontagwidget.h"
#include "ui/pidselectionwidget.h"

#include <QComboBox>
#include <QDomDocument>
#include <QLabel>
#include <QTabWidget>
#include <QUndoStack>
#include <QWheelEvent>

#include <memory>

// The properties of several P&ID symbols at once (5l-1e): the P&ID tab before
// the information, and its section "Type and options": the type, the options
// and the status of works of a selection, given to every symbol in one undo
// step, a list left alone changing nothing.
class tst_pidselection : public QObject
{
	Q_OBJECT

		// <options> with one option per @p list entry, "name:default,value..."
	static QString options(const QStringList &list)
	{
		QString text = QStringLiteral("<options>");
		for (const QString &entry : list) {
			const QString name = entry.section(QLatin1Char(':'), 0, 0);
			const QStringList values = entry.section(QLatin1Char(':'), 1).split(QLatin1Char(','));
			text += QStringLiteral("<option name=\"%1\" default=\"%2\"><names><name lang=\"en\">%1</name></names>")
					.arg(name, values.first());
			for (const QString &value : values) {
				text += QStringLiteral("<value name=\"%1\"><names><name lang=\"en\">%1</name></names></value>").arg(value);
			}
			text += QStringLiteral("</option>");
		}
		return text + QStringLiteral("</options>");
	}

		// A symbol of @p width x 40 with two terminals; @p attributes go in
		// <definition>, @p content before <description>
	ElementsLocation add(const QString &name, const QString &attributes, const QString &content, int width = 40)
	{
		QDomDocument doc;
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" %1 "
			"width=\"%2\" height=\"40\" hotspot_x=\"20\" hotspot_y=\"20\">"
			"<uuid uuid=\"%3\"/><names><name lang=\"en\">%4</name></names>%5"
			"<description>"
			"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>"
			"<terminal uuid=\"%6\" name=\"N1\" x=\"-10\" y=\"0\" orientation=\"w\" type=\"Generic\"/>"
			"<terminal uuid=\"%7\" name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"/>"
			"</description></definition>")
			.arg(attributes, QString::number(width), QUuid::createUuid().toString(), name, content,
				 QUuid::createUuid().toString(), QUuid::createUuid().toString()));
		const QString file = name + QStringLiteral(".elmt");
		m_project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/test"), file, doc.documentElement());
		return ElementsLocation(QStringLiteral("embed://import/test/") + file, m_project);
	}

	Element *place(const ElementsLocation &location, qreal x)
	{
		int state = 0;
		Element *element = ElementFactory::Instance()->createElement(location, nullptr, &state);
		if (element) {
			m_folio->addItem(element);
			element->setPos(x, 0);
		}
		return element;
	}

		// The lines of @p list, "-" for a separator
	static QStringList lines(const QComboBox *list)
	{
		QStringList texts;
		for (int i = 0 ; i < list->count() ; ++i) {
			texts << (list->itemData(i, Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator")
					  ? QStringLiteral("-") : list->itemText(i));
		}
		return texts;
	}

		// Pick the line @p text, as the user does
	static void pick(QComboBox *list, const QString &text)
	{
		const int index = list->findText(text);
		QVERIFY(index >= 0);
		list->setCurrentIndex(index);
		emit list->activated(index);
	}

	static QString option(const Element *element, const QString &name)
	{
		return element->resolvedOptions().value(name);
	}

	static QString status(const Element *element)
	{
		return element->optionChoices().value(PidStatus::option());
	}

	QUndoStack &stack() { return m_folio->undoStack(); }

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
		// Gate, globe and ball: valves which replace each other, the gate with
		// one value of "command" the others have not, the ball without "seal";
		// tank: another size; report: an off-page connector; wired: electrical
	ElementsLocation m_gate, m_globe, m_ball, m_tank, m_report, m_wired;

	private slots:
		void init()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("test"), NamesList());
			const QString simple = QStringLiteral("link_type=\"simple\" ");
			const QString valve = simple + QStringLiteral("pid_family=\"valve\"");
			m_gate = add("Gate", valve, options({"command:manual,motor,piston,float", "seal:soft,metal"}));
			m_globe = add("Globe", valve, options({"command:manual,motor,piston", "seal:soft,metal"}));
			m_ball = add("Ball", valve, options({"command:manual,motor,piston"}));
			m_tank = add("Tank", simple + QStringLiteral("pid_family=\"equipment\""), QString(), 80);
			m_report = add("Report", QStringLiteral("link_type=\"next_report\" pid_family=\"off_page\""), QString());
			m_wired = add("Wired", simple, QString());
			for (const ElementsLocation &location : {m_gate, m_globe, m_ball, m_tank, m_report, m_wired}) {
				QVERIFY(location.exist());
			}
			m_folio = m_project->addNewDiagram();
		}

		void cleanup()
		{
			delete m_project;
			m_project = nullptr;
		}

			// The value they share is shown, in the order of the symbol; one
			// picked goes to them all in one step; undone, the list follows
		void aSharedValueThenOnePicked()
		{
			Element *a = place(m_gate, 0), *b = place(m_gate, 100);
			PidSelectionOptionsWidget section({a, b});
			QComboBox *seal = section.comboFor(QStringLiteral("seal"));
			QVERIFY(seal);
			QCOMPARE(lines(seal), QStringList({"soft", "metal"}));
			QCOMPARE(seal->currentText(), QStringLiteral("soft"));

			const int before = stack().index();
			pick(seal, QStringLiteral("metal"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(option(a, "seal"), QStringLiteral("metal"));
			QCOMPARE(option(b, "seal"), QStringLiteral("metal"));
			QCoreApplication::processEvents();
				// The same list, not a new one: it keeps the keyboard
			QCOMPARE(section.comboFor(QStringLiteral("seal")), seal);

			stack().undo();
			QCOMPARE(option(a, "seal"), QStringLiteral("soft"));
			QCoreApplication::processEvents();
			QCOMPARE(seal->currentText(), QStringLiteral("soft"));
		}

			// Values which differ: "(several values)", those they have, a line,
			// the others; left alone, nothing changes
		void valuesWhichDiffer()
		{
			Element *a = place(m_globe, 0), *b = place(m_globe, 100), *c = place(m_globe, 200);
			stack().push(ElementOptionsWidget::choose({b}, QStringLiteral("command"), QStringLiteral("piston")));
			PidSelectionOptionsWidget section({a, b, c});
			QComboBox *command = section.comboFor(QStringLiteral("command"));
			QVERIFY(command);
			QCOMPARE(command->currentIndex(), -1);
			QVERIFY(!command->placeholderText().isEmpty());
			QCOMPARE(lines(command), QStringList({"manual", "piston", "-", "motor"}));

			const int before = stack().index();
			section.apply();
			section.updateUi();
			QCOMPARE(stack().index(), before);
			QCOMPARE(option(a, "command"), QStringLiteral("manual"));
			QCOMPARE(option(b, "command"), QStringLiteral("piston"));

			pick(command, QStringLiteral("piston"));
			QCOMPARE(stack().index(), before + 1);
			for (Element *element : {a, b, c}) {
				QCOMPARE(option(element, "command"), QStringLiteral("piston"));
			}
			QCoreApplication::processEvents();
			QCOMPARE(command->currentText(), QStringLiteral("piston"));
			QCOMPARE(lines(command), QStringList({"manual", "motor", "piston"}));
		}

			// Symbols of several types: only the options they all have, with
			// the values they all allow
		void onlyWhatTheyAllHave()
		{
			Element *gate = place(m_gate, 0), *ball = place(m_ball, 100);
			PidSelectionOptionsWidget section({gate, ball});
			QVERIFY(!section.comboFor(QStringLiteral("seal")));
			QCOMPARE(lines(section.comboFor(QStringLiteral("command"))), QStringList({"manual", "motor", "piston"}));
				// A value the other has not: said to differ, not offered
			stack().push(ElementOptionsWidget::choose({gate}, QStringLiteral("command"), QStringLiteral("float")));
			QCoreApplication::processEvents();
			QComboBox *command = section.comboFor(QStringLiteral("command"));
			QCOMPARE(command->currentIndex(), -1);
			QCOMPARE(lines(command), QStringList({"manual", "-", "motor", "piston"}));

				// A tank has no option: none is left
			section.setElements({gate, place(m_tank, 200)});
			QVERIFY(!section.comboFor(QStringLiteral("command")));
			QVERIFY(section.typeList());
			QVERIFY(!section.typeList()->isEnabled());
			QVERIFY(section.statusList());
		}

			// The status of works goes to the symbols which have one; an
			// electrical symbol of the selection has neither it nor a type
		void theStatusOfWorks()
		{
			Element *gate = place(m_gate, 0), *tank = place(m_tank, 100), *wired = place(m_wired, 200);
			PidSelectionOptionsWidget section({gate, tank, wired});
			QVERIFY(!section.typeList());
			QComboBox *list = section.statusList();
			QVERIFY(list);
			QCOMPARE(list->currentData().toString(), QString());

			const int before = stack().index();
			list->setCurrentIndex(list->findData(QStringLiteral("demolished")));
			emit list->activated(list->currentIndex());
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(status(gate), QStringLiteral("demolished"));
			QCOMPARE(status(tank), QStringLiteral("demolished"));
			QVERIFY(wired->optionChoices().isEmpty());

			stack().push(PidStatus::change({tank}, QStringLiteral("existing")));
			QCoreApplication::processEvents();
			QCOMPARE(list->currentIndex(), -1);
			QCOMPARE(list->count(), 4);
			QCOMPARE(lines(list).at(2), QStringLiteral("-"));
			QCOMPARE(list->itemData(3).toString(), QString());
		}

			// Two types: both offered first, then the others of the folder;
			// one picked goes to them all, in one step
		void theType()
		{
			Element *gate = place(m_gate, 0), *globe = place(m_globe, 100);
			PidSelectionOptionsWidget section({gate, globe});
			QComboBox *type = section.typeList();
			QVERIFY(type && type->isEnabled());
			QCOMPARE(type->currentIndex(), -1);
			QCOMPARE(lines(type), QStringList({"Gate", "Globe", "-", "Ball"}));

			const int before = stack().index();
			pick(type, QStringLiteral("Globe"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(gate->location(), m_globe);
			QCOMPARE(globe->location(), m_globe);
			QCoreApplication::processEvents();
			QCOMPARE(section.typeList()->currentText(), QStringLiteral("Globe"));
			QCOMPARE(lines(section.typeList()), QStringList({"Ball", "Gate", "Globe"}));

			pick(section.typeList(), QStringLiteral("Ball"));
			QCOMPARE(gate->location(), m_ball);
			QCOMPARE(globe->location(), m_ball);
			QCoreApplication::processEvents();
			QVERIFY(!section.comboFor(QStringLiteral("seal")));

			stack().undo();
			stack().undo();
			QCOMPARE(gate->location(), m_gate);
			QCOMPARE(globe->location(), m_globe);
			QCoreApplication::processEvents();
			QCOMPARE(section.typeList()->currentIndex(), -1);
			QVERIFY(section.comboFor(QStringLiteral("seal")));
		}

			// The wheel, to scroll the panel, must not swap the symbols
		void theWheelDoesNotChangeTheType()
		{
			Element *a = place(m_gate, 0), *b = place(m_gate, 100);
			PidSelectionOptionsWidget section({a, b});
			const int before = stack().index();
			QWheelEvent wheel(QPointF(5, 5), QPointF(5, 5), QPoint(), QPoint(0, -120),
							  Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
			QCoreApplication::sendEvent(section.typeList(), &wheel);
			QCOMPARE(stack().index(), before);
			QCOMPARE(a->location(), m_gate);
		}

			// Two tabs, P&ID shown first; its sections in the order of the tab
			// of one symbol, that of the tag with a model of tag only
		void theTwoTabs()
		{
			Element *a = place(m_gate, 0), *b = place(m_gate, 100);
			PidSelectionWidget panel({a, b});
			auto *tabs = panel.findChild<QTabWidget *>();
			QVERIFY(tabs);
			QCOMPARE(tabs->count(), 2);
			QCOMPARE(tabs->currentIndex(), 0);
			QCOMPARE(tabs->tabText(0), ElementPropertiesWidget::pidTabTitle());
			QCOMPARE(tabs->widget(1), static_cast<QWidget *>(panel.informationWidget()));
			QVERIFY(!panel.optionsWidget()->isHidden());
			QVERIFY(panel.tagWidget()->isHidden());

			PidCodification codification;
			codification.tag_models.insert(QStringLiteral("valve"), QStringLiteral("{unit} {id} {order:2}"));
			m_project->setPidCodification(codification);
			panel.setElements({a, b});
			QVERIFY(!panel.tagWidget()->isHidden());

			auto titles = [](QWidget *tab) {
				QStringList list;
				for (QLabel *label : tab->findChildren<QLabel *>(PidSection::titleName())) {
					list << label->text();
				}
				return list;
			};
			ElementPropertiesWidget one(a);
			const QStringList single = titles(one.findChild<QWidget *>(QStringLiteral("pid_tab")));
			const QStringList several = titles(panel.findChild<QWidget *>(QStringLiteral("pid_tab")));
			QCOMPARE(several.size(), 2);
			QCOMPARE(single.mid(0, 2), several);
		}

			// Off-page connectors take no information but have a status: the
			// P&ID tab alone; electrical symbols keep the panel of upstream
		void whichPanel()
		{
			Element *r = place(m_report, 0), *s = place(m_report, 100);
			Element *e = place(m_wired, 200), *f = place(m_wired, 300);
			std::unique_ptr<PropertiesEditorWidget> reports(PropertiesEditorFactory::propertiesEditor({r, s}, nullptr));
			auto *panel = qobject_cast<PidSelectionWidget *>(reports.get());
			QVERIFY(panel);
			auto *tabs = panel->findChild<QTabWidget *>();
			QVERIFY(!tabs->isTabVisible(1));
			QVERIFY(panel->optionsWidget()->statusList());

				// The same editor for another selection of P&ID symbols
			Element *gate = place(m_gate, 400);
			QCOMPARE(PropertiesEditorFactory::propertiesEditor({gate, e}, panel), static_cast<PropertiesEditorWidget *>(panel));
			QVERIFY(tabs->isTabVisible(1));

			std::unique_ptr<PropertiesEditorWidget> wires(PropertiesEditorFactory::propertiesEditor({e, f}, nullptr));
			QVERIFY(qobject_cast<MultiElementInfoWidget *>(wires.get()));
		}

			// In the window of a selection, what is typed in the information
			// waits for OK: an option picked meanwhile gives it first, and
			// neither undoes the other
		void aPickKeepsWhatIsTyped()
		{
			Element *a = place(m_gate, 0), *b = place(m_gate, 100);
			PidSelectionWidget panel({a, b});
			panel.setLiveEdit(false);
			panel.informationWidget()->setFieldText(QETInformation::ELMT_MANUFACTURER, QStringLiteral("ACME"));
			const int before = stack().index();
			pick(panel.optionsWidget()->comboFor(QStringLiteral("command")), QStringLiteral("motor"));
			QCOMPARE(stack().index(), before + 2);
			QCoreApplication::processEvents();
			panel.apply();
			QCOMPARE(stack().index(), before + 2);
			for (Element *element : {a, b}) {
				QCOMPARE(option(element, "command"), QStringLiteral("motor"));
				QCOMPARE(element->elementInformations().value(QETInformation::ELMT_MANUFACTURER).toString(),
						 QStringLiteral("ACME"));
			}
		}
};

QET_APP_TEST_MAIN(tst_pidselection)
#include "tst_pidselection.moc"

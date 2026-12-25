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
#include "PropertiesEditor/propertieseditordialog.h"
#include "ui/elementdatawidget.h"
#include "ui/elementoptionswidget.h"
#include "ui/elementpropertieswidget.h"
#include "ui/multielementinfowidget.h"
#include "ui/pidselectioncommentwidget.h"
#include "ui/pidselectiondatawidget.h"
#include "ui/pidselectionoptionswidget.h"
#include "ui/pidselectiontagwidget.h"
#include "ui/pidselectionwidget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDomDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QUndoStack>
#include <QWheelEvent>

#include <memory>

// The properties of several P&ID symbols at once (5l-1e): the P&ID tab before
// the information, and its sections "Type and options" (the type, the options
// and the status of works of a selection), "Data" and "Comment" or "Slope",
// each value given to every symbol in one undo step, a field left alone
// changing nothing. The section "Tag": tst_pidselectiontag.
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
		// <definition>, @p content before <description>, @p text at its end
	ElementsLocation add(const QString &name, const QString &attributes, const QString &content, int width = 40,
						 const QString &text = QString())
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
			"<terminal uuid=\"%7\" name=\"N2\" x=\"10\" y=\"0\" orientation=\"e\" type=\"Generic\"/>%8"
			"</description></definition>")
			.arg(attributes, QString::number(width), QUuid::createUuid().toString(), name, content,
				 QUuid::createUuid().toString(), QUuid::createUuid().toString(), text));
		const QString file = name + QStringLiteral(".elmt");
		m_project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/test"), file, doc.documentElement());
		return ElementsLocation(QStringLiteral("embed://import/test/") + file, m_project);
	}

		// The text @p composite of a symbol
	static QString compositeText(const QString &composite)
	{
		return QStringLiteral(
			"<dynamic_text x=\"0\" y=\"0\" z=\"100\" text_width=\"-1\" Halignment=\"AlignLeft\" "
			"Valignment=\"AlignTop\" frame=\"false\" rotation=\"0\" text_from=\"CompositeText\" "
			"uuid=\"%1\" font=\"Liberation Sans,9,-1,5,50,0,0,0,0,0,Regular\"><text></text>"
			"<composite_text>%2</composite_text></dynamic_text>").arg(QUuid::createUuid().toString(), composite);
	}

		// @p text typed in the comment @p field, then left
	static void typeComment(QWidget *field, const QString &text)
	{
		qobject_cast<QPlainTextEdit *>(field)->setPlainText(text);
		QFocusEvent left(QEvent::FocusOut);
		QCoreApplication::sendEvent(field, &left);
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

	static QString datum(const Element *element, const QString &key)
	{
		return element->elementInformations().value(key).toString();
	}

		// Give @p element the information @p key, none when empty, no undo
	static void give(Element *element, const QString &key, const QString &value)
	{
		DiagramContext information = element->elementInformations();
		if (value.isEmpty()) information.remove(key);
		else information.addValue(key, value);
		element->setElementInformations(information);
	}

		// The data of the pumps and the blowers; "curve" of the pumps only,
		// "bypass" and the starter "drive" with a variable speed only
	void declareData()
	{
		const QStringList both{QStringLiteral("pump"), QStringLiteral("blower")};
		PidCodification codification;
		auto declare = [&codification](const QString &name, const QStringList &classes, PidCodification::DataKind kind,
									   const QStringList &values = QStringList(),
									   const QString &condition = QString()) {
			PidCodification::DataField field;
			field.name = name;
			field.classes = classes;
			field.kind = kind;
			field.values = values;
			field.condition = condition;
			if (values.contains(QStringLiteral("drive"))) {
				field.value_conditions.insert(QStringLiteral("drive"), QStringLiteral("speed=variable"));
			}
			QVERIFY(codification.addDataField(field));
		};
		declare(QStringLiteral("power"), both, PidCodification::DataKind::Number);
		declare(QStringLiteral("starter"), both, PidCodification::DataKind::List, {"direct", "soft", "drive"});
		declare(QStringLiteral("flooded"), both, PidCodification::DataKind::YesNo);
		declare(QStringLiteral("bypass"), both, PidCodification::DataKind::YesNo, {}, QStringLiteral("speed=variable"));
		declare(QStringLiteral("curve"), {QStringLiteral("pump")}, PidCodification::DataKind::Text);
		declare(QStringLiteral("standby"), both, PidCodification::DataKind::List, PidCodification::standbyValues());
		m_project->setPidCodification(codification);
	}

	QUndoStack &stack() { return m_folio->undoStack(); }

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
		// Gate, globe and ball: valves which replace each other, the gate with
		// one value of "command" the others have not, the ball without "seal";
		// tank: another size; report: an off-page connector; wired: electrical;
		// pump and blower: equipments of two classes, with a speed; arrow
		// shows its comment, limit the tag on the other side too, slope its
		// slope; of another size, not to be types of the valves
	ElementsLocation m_gate, m_globe, m_ball, m_tank, m_report, m_wired, m_pump, m_blower, m_arrow, m_limit, m_slope;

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
			const QString machine = simple + QStringLiteral("pid_family=\"equipment\" pid_class=\"%1\"");
			m_pump = add("Pump", machine.arg(QStringLiteral("pump")), options({"speed:fixed,variable"}), 60);
			m_blower = add("Blower", machine.arg(QStringLiteral("blower")), options({"speed:fixed,variable"}), 60);
			const QString pipe = simple + QStringLiteral("pid_family=\"pipe\"");
			m_arrow = add("Arrow", pipe, QString(), 100, compositeText(QStringLiteral("%{comment}")));
			m_limit = add("Limit", pipe, QString(), 100, compositeText(QStringLiteral("%{comment} to %{notes}")));
			m_slope = add("Slope", pipe + QStringLiteral(" pid_inline=\"true\" pid_role=\"slope\""), QString(), 100);
			for (const ElementsLocation &location : {m_gate, m_globe, m_ball, m_tank, m_report, m_wired, m_pump, m_blower,
													 m_arrow, m_limit, m_slope}) {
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
			// of one symbol, that of the tag with a model of tag only, that of
			// the data with data
		void theTwoTabs()
		{
			Element *a = place(m_pump, 0), *b = place(m_pump, 100);
			PidSelectionWidget panel({a, b});
			auto *tabs = panel.findChild<QTabWidget *>();
			QVERIFY(tabs);
			QCOMPARE(tabs->count(), 2);
			QCOMPARE(tabs->currentIndex(), 0);
			QCOMPARE(tabs->tabText(0), ElementPropertiesWidget::pidTabTitle());
			QCOMPARE(tabs->widget(1), static_cast<QWidget *>(panel.informationWidget()));
			QVERIFY(!panel.optionsWidget()->isHidden());
			QVERIFY(panel.tagWidget()->isHidden());

			QVERIFY(panel.dataWidget()->isHidden());

			declareData();
			PidCodification codification = m_project->pidCodification();
			codification.tag_models.insert(QStringLiteral("equipment"), QStringLiteral("{unit} {id} {order:2}"));
			m_project->setPidCodification(codification);
			panel.setElements({a, b});
			QVERIFY(!panel.tagWidget()->isHidden());
			QVERIFY(!panel.dataWidget()->isHidden());

				// The titles of the sections shown
			auto titles = [](QWidget *tab) {
				QStringList list;
				for (QLabel *label : tab->findChildren<QLabel *>(PidSection::titleName())) {
					if (!label->parentWidget()->isHidden()) list << label->text();
				}
				return list;
			};
			ElementPropertiesWidget one(a);
			const QStringList single = titles(one.findChild<QWidget *>(QStringLiteral("pid_tab")));
			const QStringList several = titles(panel.findChild<QWidget *>(QStringLiteral("pid_tab")));
			QCOMPARE(several.size(), 3);
			QStringList same;
			for (const QString &title : single) {
				if (several.contains(title)) same << title;
			}
			QCOMPARE(same, several);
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

			// The data: a line for each datum every symbol has; one filled in
			// a symbol whose class does not have it is a line of this symbol
		void theDataTheyAllHave()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100), *gate = place(m_gate, 200);
			auto names = [](const QList<Element *> &elements) {
				QStringList list;
				for (const PidCodification::DataField &field : PidSelectionDataWidget::sharedFields(elements)) {
					list << field.name;
				}
				return list;
			};
			QCOMPARE(names({pump}), QStringList({"power", "starter", "flooded", "curve", "standby"}));
			QCOMPARE(names({pump, blower}), QStringList({"power", "starter", "flooded", "standby"}));
			QCOMPARE(names({pump, gate}), QStringList());
			QCOMPARE(names({}), QStringList());

			give(blower, "pid_curve", "C1");
			QVERIFY(names({pump, blower}).contains(QStringLiteral("curve")));
				// As the project declares it, whichever comes first
			for (const QList<Element *> &both : {QList<Element *>{pump, blower}, QList<Element *>{blower, pump}}) {
				for (const PidCodification::DataField &field : PidSelectionDataWidget::sharedFields(both)) {
					QVERIFY(!field.classes.isEmpty());
				}
			}

				// The section follows: shown with lines only, a datum of some
				// options once they all have them
			PidSelectionWidget panel({pump, blower});
			QVERIFY(!panel.dataWidget()->isHidden());
			QVERIFY(!panel.dataWidget()->fieldOf(QStringLiteral("pid_bypass")));
			stack().push(ElementOptionsWidget::choose({pump}, QStringLiteral("speed"), QStringLiteral("variable")));
			QCoreApplication::processEvents();
			QVERIFY(!panel.dataWidget()->fieldOf(QStringLiteral("pid_bypass")));
			stack().push(ElementOptionsWidget::choose({blower}, QStringLiteral("speed"), QStringLiteral("variable")));
			QCoreApplication::processEvents();
			QVERIFY(panel.dataWidget()->fieldOf(QStringLiteral("pid_bypass")));
			panel.setElements({pump, gate});
			QVERIFY(panel.dataWidget()->isHidden());
			panel.setElements({pump, blower});
			QVERIFY(!panel.dataWidget()->isHidden());
			m_project->setPidCodification(PidCodification());
			give(blower, "pid_curve", "");
			QCoreApplication::processEvents();
			QVERIFY(panel.dataWidget()->isHidden());
		}

			// A number which differs: said in grey, left alone unchanged; typed
			// with a comma, it goes to them all in one step; emptied where they
			// share it, it goes
		void aNumberOfSeveralSymbols()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			give(pump, "pid_power", "4");
			give(blower, "pid_power", "11");
			PidSelectionDataWidget section({pump, blower});
			auto *power = qobject_cast<QLineEdit *>(section.fieldOf(QStringLiteral("pid_power")));
			QVERIFY(power);
			QCOMPARE(power->text(), QString());
			QVERIFY(!power->placeholderText().isEmpty());
			const int before = stack().index();
			section.apply();
			QCOMPARE(stack().index(), before);

			power->setText(QStringLiteral("7,5"));
			section.apply();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(pump, "pid_power"), QStringLiteral("7.5"));
			QCOMPARE(datum(blower, "pid_power"), QStringLiteral("7.5"));
			QCoreApplication::processEvents();
				// The same field, not a new one: it keeps the keyboard
			QCOMPARE(section.fieldOf(QStringLiteral("pid_power")), static_cast<QWidget *>(power));
			QVERIFY(!power->text().isEmpty());
			QVERIFY(power->placeholderText().isEmpty());

			power->clear();
			section.apply();
				// Never joined to the step before
			QCOMPARE(stack().index(), before + 2);
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_power")));
			stack().undo();
			stack().undo();
			QCOMPARE(datum(pump, "pid_power"), QStringLiteral("4"));
			QCOMPARE(datum(blower, "pid_power"), QStringLiteral("11"));
			QCoreApplication::processEvents();
			QCOMPARE(power->text(), QString());
			QVERIFY(!power->placeholderText().isEmpty());
		}

			// A list: the values the options of every symbol allow, those they
			// have first when they differ; a shared value the options do not
			// allow is kept
		void aListOfSeveralSymbols()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			stack().push(ElementOptionsWidget::choose({pump}, QStringLiteral("speed"), QStringLiteral("variable")));
			give(pump, "pid_starter", "soft");
			PidSelectionDataWidget section({pump, blower});
			section.setLiveEdit(true);
			auto *starter = qobject_cast<QComboBox *>(section.fieldOf(QStringLiteral("pid_starter")));
			QVERIFY(starter);
			QCOMPARE(starter->currentIndex(), -1);
			QVERIFY(!starter->placeholderText().isEmpty());
				// "drive" needs a variable speed, which the blower has not
			QCOMPARE(lines(starter), QStringList({"", "soft", "-", "direct"}));

			const int before = stack().index();
			pick(starter, QStringLiteral("direct"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(pump, "pid_starter"), QStringLiteral("direct"));
			QCOMPARE(datum(blower, "pid_starter"), QStringLiteral("direct"));
			QCoreApplication::processEvents();
			QCOMPARE(starter->currentText(), QStringLiteral("direct"));
			QCOMPARE(lines(starter), QStringList({"", "direct", "soft"}));

			pick(starter, QString());
			QVERIFY(!blower->elementInformations().contains(QStringLiteral("pid_starter")));

			give(pump, "pid_starter", "drive");
			give(blower, "pid_starter", "drive");
			QCoreApplication::processEvents();
			QCOMPARE(starter->currentText(), QStringLiteral("drive"));
			const int kept = stack().index();
			section.apply();
			QCOMPARE(stack().index(), kept);
		}

			// A check box which differs is half ticked; one click ticks it for
			// them all, another clears it
		void aCheckBoxOfSeveralSymbols()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			give(pump, "pid_flooded", "true");
			PidSelectionDataWidget section({pump, blower});
			section.setLiveEdit(true);
			auto *flooded = qobject_cast<QCheckBox *>(section.fieldOf(QStringLiteral("pid_flooded")));
			QVERIFY(flooded);
			QCOMPARE(flooded->checkState(), Qt::PartiallyChecked);
			const int before = stack().index();
			section.apply();
			QCOMPARE(stack().index(), before);

			flooded->click();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(pump, "pid_flooded"), QStringLiteral("true"));
			QCOMPARE(datum(blower, "pid_flooded"), QStringLiteral("true"));
			QCoreApplication::processEvents();
			QCOMPARE(flooded->checkState(), Qt::Checked);
			flooded->click();
			QCOMPARE(stack().index(), before + 2);
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_flooded")));
			QVERIFY(!blower->elementInformations().contains(QStringLiteral("pid_flooded")));
		}

			// Symbols which become spares kept in their crate get the text
			// saying so, in the same step, those which were one already not
		void sparesGetTheirText()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			give(blower, "pid_standby", PidCodification::standbySpare());
			PidSelectionDataWidget section({pump, blower});
			section.setLiveEdit(true);
			auto *standby = qobject_cast<QComboBox *>(section.fieldOf(PidCodification::standbyKey()));
			QVERIFY(standby);
			const int before = stack().index();
			standby->setCurrentIndex(standby->findData(PidCodification::standbySpare()));
			emit standby->activated(standby->currentIndex());
			QCOMPARE(stack().index(), before + 1);
			QVERIFY(pump->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			QVERIFY(!blower->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			stack().undo();
			QVERIFY(!pump->showsInformationText(QETInformation::PID_STANDBY_TEXT));
			QCOMPARE(datum(pump, "pid_standby"), QString());
		}

			// In the window, what is typed in the data and in the information
			// is one step; an option picked gives it first
		void theDataInTheWindow()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			PidSelectionWidget panel({pump, blower});
			panel.setLiveEdit(false);
			auto type = [&panel](const QString &power, const QString &manufacturer) {
				qobject_cast<QLineEdit *>(panel.dataWidget()->fieldOf(QStringLiteral("pid_power")))->setText(power);
				panel.informationWidget()->setFieldText(QETInformation::ELMT_MANUFACTURER, manufacturer);
			};
			const int before = stack().index();
			type(QStringLiteral("3"), QStringLiteral("ACME"));
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(blower, "pid_power"), QStringLiteral("3"));
			QCOMPARE(datum(blower, QETInformation::ELMT_MANUFACTURER), QStringLiteral("ACME"));
			stack().undo();
			QCOMPARE(datum(pump, "pid_power"), QString());
			QCOMPARE(datum(pump, QETInformation::ELMT_MANUFACTURER), QString());

			QCoreApplication::processEvents();
			type(QStringLiteral("5"), QStringLiteral("ACME"));
			pick(panel.optionsWidget()->comboFor(QStringLiteral("speed")), QStringLiteral("variable"));
			QCoreApplication::processEvents();
			panel.apply();
			QCOMPARE(stack().index(), before + 2);
			QCOMPARE(datum(pump, "pid_power"), QStringLiteral("5"));
			QCOMPARE(option(pump, "speed"), QStringLiteral("variable"));
			QCOMPARE(datum(pump, QETInformation::ELMT_MANUFACTURER), QStringLiteral("ACME"));
		}

			// The comment, the tag on the other side and the slope: a field for
			// each every symbol shows; the section follows, under its title
		void theCommentTheyAllShow()
		{
			Element *arrow = place(m_arrow, 0), *limit = place(m_limit, 100), *other = place(m_limit, 200);
			Element *slope = place(m_slope, 300), *steep = place(m_slope, 400), *gate = place(m_gate, 500);
			const QString comment = QETInformation::ELMT_COMMENT, notes = QETInformation::ELMT_NOTES;
			auto keys = &PidSelectionCommentWidget::sharedKeys;
			QCOMPARE(keys({}), QStringList());
			QCOMPARE(keys({arrow, limit}), QStringList(comment));
			QCOMPARE(keys({limit, other}), QStringList({comment, notes}));
			QCOMPARE(keys({slope, steep}), QStringList(QETInformation::PID_SLOPE));
			QCOMPARE(keys({slope, arrow}), QStringList());
			QCOMPARE(keys({arrow, gate}), QStringList());

			PidSelectionWidget panel({arrow, limit});
			PidSelectionCommentWidget *section = panel.commentWidget();
			auto shown = [&panel](const QString &title) {
				for (QLabel *label : panel.findChildren<QLabel *>(PidSection::titleName())) {
					if (label->text() == title) return !label->parentWidget()->isHidden();
				}
				return false;
			};
			QVERIFY(!section->isHidden());
			QVERIFY(shown(QStringLiteral("Comment")));
			QVERIFY(section->fieldOf(comment) && !section->fieldOf(comment)->isHidden());
			QVERIFY(!section->fieldOf(notes));
			QVERIFY(section->findChild<QLineEdit *>(QStringLiteral("notes"))->isHidden());
			QVERIFY(section->findChild<QLineEdit *>(QStringLiteral("slope"))->isHidden());
			panel.setElements({limit, other});
			QVERIFY(section->fieldOf(notes) && !section->fieldOf(notes)->isHidden());
			panel.setElements({slope, steep});
			QVERIFY(shown(QStringLiteral("Slope")));
			QVERIFY(!shown(QStringLiteral("Comment")));
			panel.setElements({arrow, gate});
			QVERIFY(section->isHidden());
			QVERIFY(!shown(QStringLiteral("Comment")));
		}

			// Comments which differ: said in grey, left alone unchanged; typed
			// on two lines, it goes to them all in one step
		void aCommentOfSeveralSymbols()
		{
			Element *a = place(m_limit, 0), *b = place(m_limit, 100);
			const QString key = QETInformation::ELMT_COMMENT;
			give(a, key, "Raw water");
			give(b, key, "Sludge");
			give(b, QETInformation::ELMT_NOTES, "B01");
			PidSelectionCommentWidget section({a, b});
			section.setLiveEdit(true);
			auto *field = qobject_cast<QPlainTextEdit *>(section.fieldOf(key));
			QVERIFY(field);
			QCOMPARE(field->toPlainText(), QString());
			QVERIFY(!field->placeholderText().isEmpty());
			const int before = stack().index();
			typeComment(field, QString());
			QCOMPARE(stack().index(), before);

			const QString text = QStringLiteral("Raw water\nfrom well F1");
			typeComment(field, text);
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(a, key), text);
			QCOMPARE(datum(b, key), text);
				// The tag on the other side, which differs, is not touched
			QVERIFY(!a->elementInformations().contains(QETInformation::ELMT_NOTES));
			QCOMPARE(datum(b, QETInformation::ELMT_NOTES), QStringLiteral("B01"));
			QCoreApplication::processEvents();
			QCOMPARE(field->toPlainText(), text);
			QVERIFY(field->placeholderText().isEmpty());

			auto *notes = qobject_cast<QLineEdit *>(section.fieldOf(QETInformation::ELMT_NOTES));
			QVERIFY(notes && !notes->placeholderText().isEmpty());
			notes->setText(QStringLiteral("B02"));
			emit notes->editingFinished();
			QCOMPARE(stack().index(), before + 2);
			QCOMPARE(datum(a, QETInformation::ELMT_NOTES), QStringLiteral("B02"));

			stack().undo();
			stack().undo();
			QCOMPARE(datum(a, key), QStringLiteral("Raw water"));
			QCOMPARE(datum(b, key), QStringLiteral("Sludge"));
			QCOMPARE(datum(b, QETInformation::ELMT_NOTES), QStringLiteral("B01"));
			QCoreApplication::processEvents();
			QCOMPARE(field->toPlainText(), QString());
		}

			// The slope typed is written above each triangle, in the same step,
			// where it is not yet
		void theSlopeOfSeveralSymbols()
		{
			Element *a = place(m_slope, 0), *b = place(m_slope, 100);
			const QString key = QETInformation::PID_SLOPE;
			PidSelectionCommentWidget one({a});
			one.setLiveEdit(true);
			auto type = [&key](PidSelectionCommentWidget &section, const QString &text) {
				auto *field = qobject_cast<QLineEdit *>(section.fieldOf(key));
				field->setText(text);
				emit field->editingFinished();
			};
			type(one, QStringLiteral("5 mm/m"));
			QVERIFY(a->showsInformationText(key));
			const auto texts = a->dynamicTextItems().size();

			PidSelectionCommentWidget section({a, b});
			section.setLiveEdit(true);
			const int before = stack().index();
			type(section, QStringLiteral("8 mm/m"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(a, key), QStringLiteral("8 mm/m"));
			QCOMPARE(datum(b, key), QStringLiteral("8 mm/m"));
			QVERIFY(b->showsInformationText(key));
				// Its line is here, not among the data too
			QVERIFY(!PidSelectionDataWidget::isWanted({a, b}));
			QCOMPARE(a->dynamicTextItems().size(), texts);
			stack().undo();
			QCOMPARE(datum(a, key), QStringLiteral("5 mm/m"));
			QVERIFY(datum(b, key).isEmpty());
			QVERIFY(!b->showsInformationText(key));
		}

			// In the window, the comment waits for Apply, and is one step with
			// the information, whose tab has the comment too
		void theCommentInTheWindow()
		{
			Element *a = place(m_arrow, 0), *b = place(m_arrow, 100);
			PidSelectionWidget panel({a, b});
			panel.setLiveEdit(false);
			const int before = stack().index();
			typeComment(panel.commentWidget()->fieldOf(QETInformation::ELMT_COMMENT), QStringLiteral("Raw water"));
			panel.informationWidget()->setFieldText(QETInformation::ELMT_MANUFACTURER, QStringLiteral("ACME"));
			QCOMPARE(stack().index(), before);
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			for (Element *element : {a, b}) {
				QCOMPARE(datum(element, QETInformation::ELMT_COMMENT), QStringLiteral("Raw water"));
				QCOMPARE(datum(element, QETInformation::ELMT_MANUFACTURER), QStringLiteral("ACME"));
			}
				// The information read again: its tab does not undo the comment
			QCoreApplication::processEvents();
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(a, QETInformation::ELMT_COMMENT), QStringLiteral("Raw water"));
		}

			// Enter gives what is typed and goes to the next line, its text
			// selected, Shift+Enter to the one before; a check box is gone
			// through unticked, and the last line keeps the keyboard
		void enterGoesFromLineToLine()
		{
			declareData();
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			PidSelectionWidget panel({pump, blower});
			panel.setLiveEdit(true);
			panel.show();
			panel.activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(&panel));
			auto field = [&panel](const char *key) {
				return panel.dataWidget()->fieldOf(QLatin1String(key));
			};
			QWidget *power = field("pid_power"), *starter = field("pid_starter");
			QWidget *flooded = field("pid_flooded"), *standby = field("pid_standby");
			QVERIFY(power && starter && flooded && standby);
			const int before = stack().index();

			power->setFocus();
			QTest::keyClicks(power, QStringLiteral("7,5"));
			QTest::keyClick(power, Qt::Key_Return);
			QTRY_COMPARE(QApplication::focusWidget(), starter);
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(blower, "pid_power"), QStringLiteral("7.5"));

			QTest::keyClick(starter, Qt::Key_Enter, Qt::KeypadModifier);
			QTRY_COMPARE(QApplication::focusWidget(), flooded);
			QTest::keyClick(flooded, Qt::Key_Return);
			QTRY_COMPARE(QApplication::focusWidget(), standby);
			QTest::keyClick(standby, Qt::Key_Return);
			QTest::qWait(50);
			QCOMPARE(QApplication::focusWidget(), standby);

			for (QWidget *line : {flooded, starter, power}) {
				QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return, Qt::ShiftModifier);
				QTRY_COMPARE(QApplication::focusWidget(), line);
			}
			auto *edit = qobject_cast<QLineEdit *>(power);
			QVERIFY(!edit->text().isEmpty());
			QCOMPARE(edit->selectedText(), edit->text());
			QCOMPARE(stack().index(), before + 1);
			QVERIFY(!pump->elementInformations().contains(QStringLiteral("pid_flooded")));
		}

			// In the window, Enter goes on too: it neither numbers the symbols
			// nor applies nor closes; Apply does
		void enterInTheWindow()
		{
			declareData();
			PidCodification codification = m_project->pidCodification();
			codification.tag_models.insert(QStringLiteral("equipment"), QStringLiteral("{unit} {id} {order:2}"));
			m_project->setPidCodification(codification);
			Element *pump = place(m_pump, 0), *blower = place(m_blower, 100);
			auto *panel = new PidSelectionWidget({pump, blower});
			panel->setLiveEdit(false);
			PropertiesEditorDialog dialog(panel);
			dialog.show();
			dialog.activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(&dialog));
			auto *unit = panel->findChild<QComboBox *>(QStringLiteral("unit"));
			auto *train = panel->findChild<QLineEdit *>(QStringLiteral("train"));
			auto *again = panel->findChild<QCheckBox *>(QStringLiteral("again"));
			QWidget *power = panel->dataWidget()->fieldOf(QStringLiteral("pid_power"));
			QVERIFY(unit && train && again && power);
			const int before = stack().index();

			unit->setFocus();
			for (QWidget *line : QList<QWidget *>{train, again, power}) {
				QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
				QTRY_COMPARE(QApplication::focusWidget(), line);
			}
			QVERIFY(!again->isChecked());
			QTest::keyClicks(power, QStringLiteral("3"));
			QTest::keyClick(power, Qt::Key_Return);
			QTRY_COMPARE(QApplication::focusWidget(), panel->dataWidget()->fieldOf(QStringLiteral("pid_starter")));
			QVERIFY(dialog.isVisible());
			QCOMPARE(stack().index(), before);

			dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Apply)->click();
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(datum(blower, "pid_power"), QStringLiteral("3"));
		}

			// The tab of one symbol has the same key
		void enterInTheTabOfOneSymbol()
		{
			declareData();
			Element *pump = place(m_pump, 0);
			ElementPropertiesWidget panel(pump);
			panel.setLiveEdit(true);
			panel.show();
			panel.activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(&panel));
			auto *data = panel.findChild<ElementDataWidget *>();
			QVERIFY(data);
			auto *power = data->findChild<QLineEdit *>();
			auto *starter = data->findChild<QComboBox *>();
			QVERIFY(power && starter);
			power->setFocus();
			QTest::keyClicks(power, QStringLiteral("4"));
			QTest::keyClick(power, Qt::Key_Return);
			QTRY_COMPARE(QApplication::focusWidget(), static_cast<QWidget *>(starter));
			QCOMPARE(datum(pump, "pid_power"), QStringLiteral("4"));
		}
};

QET_APP_TEST_MAIN(tst_pidselection)
#include "tst_pidselection.moc"

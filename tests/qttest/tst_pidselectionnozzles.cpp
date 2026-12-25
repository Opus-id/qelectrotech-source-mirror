// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "diagram.h"
#include "ElementsCollection/xmlelementcollection.h"
#include "factory/elementfactory.h"
#include "pidcodification.h"
#include "pidsection.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "ui/elementnozzleswidget.h"
#include "ui/multielementinfowidget.h"
#include "ui/pidselectionnozzleswidget.h"
#include "ui/pidselectionwidget.h"

#include <QComboBox>
#include <QDomDocument>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QUndoStack>

// The section "Nozzles" of several P&ID symbols at once (5l-1e): a line per
// nozzle they all have, with the rules and the links of the section of one
// symbol; one undo step for a gesture, a field left alone changing nothing.
class tst_pidselectionnozzles : public QObject
{
	Q_OBJECT

		// A symbol whose nozzles are @p nozzles, "name:connection:dn", the
		// connection and the DN of the symbol being optional
	ElementsLocation add(const QString &name, const QString &attributes, const QStringList &nozzles)
	{
		QString terminals;
		int y = -20;
		for (const QString &nozzle : nozzles)
		{
			const QStringList parts = nozzle.split(QLatin1Char(':'));
			QString more = QStringLiteral("pid_connection=\"%1\"").arg(parts.value(1, QStringLiteral("flange")));
			if (parts.size() > 2) {
				more += QStringLiteral(" pid_dn=\"%1\"").arg(parts.at(2));
			}
			const bool west = terminals.isEmpty();
			terminals += QStringLiteral("<terminal uuid=\"%1\" name=\"%2\" x=\"%3\" y=\"%4\" orientation=\"%5\" "
										"type=\"Generic\" medium=\"pipe\" %6/>")
						 .arg(QUuid::createUuid().toString(), parts.first(), west ? "-20" : "20",
							  QString::number(west ? 0 : y += 20), west ? "w" : "e", more);
		}
		QDomDocument doc;
		doc.setContent(QStringLiteral(
			"<definition version=\"0.100.0\" type=\"element\" link_type=\"simple\" %1 "
			"width=\"60\" height=\"80\" hotspot_x=\"30\" hotspot_y=\"40\">"
			"<uuid uuid=\"%2\"/><names><name lang=\"en\">%3</name></names><description>"
			"<ellipse x=\"-5\" y=\"-5\" width=\"10\" height=\"10\" style=\"line-style:normal;"
			"line-weight:normal;filling:none;color:black\" antialias=\"false\"/>%4"
			"</description></definition>")
			.arg(attributes, QUuid::createUuid().toString(), name, terminals));
		const QString file = name + QStringLiteral(".elmt");
		m_project->embeddedElementCollection()->addElementDefinition(
					QStringLiteral("import/test"), file, doc.documentElement());
		return ElementsLocation(QStringLiteral("embed://import/test/") + file, m_project);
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

	static Terminal *nozzle(const Element *element, const char *name)
	{
		for (Terminal *terminal : element->terminals()) {
			if (terminal->baseName() == QLatin1String(name)) return terminal;
		}
		return nullptr;
	}

	static PipeConnection::Type connection(const Element *element, const char *name)
	{
		return nozzle(element, name)->connection();
	}

		// The size of its own the element gives its nozzle
	static PipeDiameter size(const Element *element, const char *name)
	{
		return element->nozzleDiameters().value(QLatin1String(name));
	}

	static void giveDn(Element *element, const QMap<QString, int> &sizes)
	{
		NozzleDiameters diameters;
		for (auto it = sizes.cbegin() ; it != sizes.cend() ; ++it) {
			diameters.insert(it.key(), PipeDiameter::nominal(it.value()));
		}
		element->setNozzleDiameters(diameters);
	}

	Conductor *pipe(Element *a, const char *from, Element *b, const char *to)
	{
		auto *conductor = new Conductor(nozzle(a, from), nozzle(b, to));
		m_folio->addItem(conductor);
		return conductor;
	}

	static PipeDiameter dn(const Conductor *pipe) { return pipe->properties().m_pipe.nominal; }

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

	static void pick(QComboBox *list, const QString &text)
	{
		const int index = list->findText(text);
		QVERIFY2(index >= 0, qPrintable(text));
		list->setCurrentIndex(index);
		emit list->activated(index);
	}

		// Typed, then left
	static void type(QComboBox *list, const QString &text)
	{
		list->lineEdit()->setText(text);
		emit list->lineEdit()->textEdited(text);
		emit list->lineEdit()->editingFinished();
	}

	static void leave(QComboBox *list) { emit list->lineEdit()->editingFinished(); }

	static QString flange() { return PipeConnection::name(PipeConnection::Flange); }
	static QString weld() { return PipeConnection::name(PipeConnection::ButtWeld); }
	static QString thread() { return PipeConnection::name(PipeConnection::Thread); }

	QUndoStack &stack() { return m_folio->undoStack(); }

	QETProject *m_project = nullptr;
	Diagram *m_folio = nullptr;
		// A line runs through the valve and the three way one; pump and tank
		// have sizes of their own, the tank one nozzle more; vessel: N1 has a
		// size of its symbol; drain has N2 alone; wired has no nozzle
	ElementsLocation m_valve, m_three_way, m_pump, m_tank, m_vessel, m_drain, m_reducer, m_wired;

	private slots:
		void init()
		{
			m_project = new QETProject();
			m_project->embeddedElementCollection()->createDir(
						QStringLiteral("import"), QStringLiteral("test"), NamesList());
			const QString valve = QStringLiteral("pid_family=\"valve\" pid_inline=\"true\"");
			const QString equipment = QStringLiteral("pid_family=\"equipment\"");
			m_valve = add("Valve", valve, {"N1", "N2"});
			m_three_way = add("ThreeWay", valve, {"N1", "N2", "N3"});
			m_pump = add("Pump", equipment, {"N1", "N2"});
			m_tank = add("Tank", equipment, {"N1", "N2", "N3"});
			m_vessel = add("Vessel", equipment, {"N1:flange:80", "N2"});
			m_drain = add("Drain", equipment, {"N2"});
			m_reducer = add("Reducer", QStringLiteral("pid_family=\"pipe\" pid_role=\"reducer\""), {"N1", "N2"});
			m_wired = add("Wired", QString(), {});
			for (const ElementsLocation &location : {m_valve, m_three_way, m_pump, m_tank, m_vessel, m_drain,
													 m_reducer, m_wired}) {
				QVERIFY(location.exist());
			}
			m_folio = m_project->addNewDiagram();
		}

		void cleanup()
		{
			delete m_project;
			m_project = nullptr;
		}

			// Only the nozzles every symbol has, in the order of their names;
			// the section, last of the tab, goes when there is none
		void theNozzlesTheyAllHave()
		{
			Element *valve = place(m_valve, 0), *tank = place(m_tank, 100), *drain = place(m_drain, 200);
			Element *wired = place(m_wired, 300);
			auto names = &PidSelectionNozzlesWidget::sharedNames;
			QCOMPARE(names({}), QStringList());
			QCOMPARE(names({valve, tank}), QStringList({"N1", "N2"}));
			QCOMPARE(names({tank, place(m_tank, 400)}), QStringList({"N1", "N2", "N3"}));
			QCOMPARE(names({valve, drain}), QStringList("N2"));
			QCOMPARE(names({valve, wired}), QStringList());
			const ElementsLocation many = add("Many", QStringLiteral("pid_family=\"equipment\""), {"N10", "N9", "N2"});
			QCOMPARE(names({place(many, 500), place(many, 600)}), QStringList({"N2", "N9", "N10"}));

			PidSelectionWidget panel({valve, tank});
			PidSelectionNozzlesWidget *section = panel.nozzlesWidget();
			auto shown = [&panel]() {
				QStringList titles;
				for (QLabel *label : panel.findChildren<QLabel *>(PidSection::titleName())) {
					if (!label->parentWidget()->isHidden()) titles << label->text();
				}
				return titles;
			};
			QVERIFY(!section->isHidden());
			QCOMPARE(shown().last(), QStringLiteral("Nozzles"));
			QVERIFY(section->connectionFor("N1") && section->sizeFor("N2") && section->markFor("N2"));
			QVERIFY(!section->connectionFor("N3"));
			panel.setElements({valve, drain});
			QVERIFY(section->sizeFor("N2") && !section->sizeFor("N1"));
				// The drain has no link, having one nozzle
			QVERIFY(!section->linkFor(NozzleLink::Connection));
			panel.setElements({valve, wired});
			QVERIFY(section->isHidden());
			QVERIFY(!shown().contains(QStringLiteral("Nozzles")));
		}

			// Linked in both, the first nozzle gives its connection to the
			// others, those not shown included, in one step
		void theFirstNozzleGivesItsConnection()
		{
			Element *a = place(m_valve, 0), *b = place(m_three_way, 100);
			PidSelectionNozzlesWidget section({a, b});
			section.setLiveEdit(true);
			QComboBox *first = section.connectionFor("N1"), *second = section.connectionFor("N2");
			QToolButton *link = section.linkFor(NozzleLink::Connection);
			QVERIFY(first && second && link);
			QVERIFY(link->isChecked());
			QVERIFY(first->isEnabled());
			QVERIFY(!second->isEnabled());
			QCOMPARE(first->currentText(), flange());

			const int before = stack().index();
			pick(first, weld());
			QCOMPARE(stack().index(), before + 1);
			for (const char *name : {"N1", "N2", "N3"}) {
				QCOMPARE(connection(b, name), PipeConnection::ButtWeld);
			}
			QCOMPARE(connection(a, "N2"), PipeConnection::ButtWeld);
			QCOMPARE(second->currentText(), weld());
			QCoreApplication::processEvents();
				// The same lists, not new ones: they keep the keyboard
			QCOMPARE(section.connectionFor("N1"), first);

			pick(section.markFor("N1"), QStringLiteral("Never"));
			QCOMPARE(b->nozzleMarks().size(), 3);
			QCOMPARE(a->nozzleMarks().value("N2"), PipeConnection::MarkChoice::Never);
			QCOMPARE(stack().index(), before + 2);
			pick(section.markFor("N1"), QStringLiteral("Project"));
			QVERIFY(b->nozzleMarks().isEmpty());

			stack().setIndex(before);
			QCoreApplication::processEvents();
			QCOMPARE(connection(b, "N3"), PipeConnection::Flange);
			QCOMPARE(first->currentText(), flange());
		}

			// Not linked in one of them: the link is undone, each line gives
			// its own nozzle; values which differ first, a line, the others
		void eachNozzleItsOwn()
		{
			Element *a = place(m_valve, 0), *b = place(m_valve, 100);
			b->setNozzleConnections({{"N2", PipeConnection::Thread}});
			PidSelectionNozzlesWidget section({a, b});
			section.setLiveEdit(true);
			QToolButton *link = section.linkFor(NozzleLink::Connection);
			QVERIFY(!link->isChecked());
			QVERIFY(section.linkFor(NozzleLink::Mark)->isChecked());
			QComboBox *second = section.connectionFor("N2");
			QVERIFY(second->isEnabled());
			QCOMPARE(second->currentIndex(), -1);
			QVERIFY(!second->placeholderText().isEmpty());
			const QStringList texts = lines(second);
			QCOMPARE(texts.mid(0, 3), QStringList({flange(), thread(), "-"}));
			QCOMPARE(texts.size(), PipeConnection::all().size() + 1);

			const int before = stack().index();
			section.apply();
			QCOMPARE(stack().index(), before);
			pick(section.connectionFor("N1"), weld());
			QCOMPARE(connection(a, "N1"), PipeConnection::ButtWeld);
			QCOMPARE(connection(a, "N2"), PipeConnection::Flange);
			QCOMPARE(connection(b, "N2"), PipeConnection::Thread);
			QVERIFY(!a->unlinkedNozzles());

				// Linked by a click: each symbol its own first nozzle
			b->setNozzleConnections({{"N2", PipeConnection::Thread}});
			QCoreApplication::processEvents();
			link = section.linkFor(NozzleLink::Connection);
			const int steps = stack().index();
			link->click();
			QCOMPARE(stack().index(), steps + 1);
			QCOMPARE(connection(a, "N2"), PipeConnection::ButtWeld);
			QCOMPARE(connection(b, "N2"), PipeConnection::Flange);
			QVERIFY(link->isChecked());
			QVERIFY(!second->isEnabled());

				// Undone by a click: kept, though the nozzles are alike
			link->click();
			QCOMPARE(stack().index(), steps + 2);
			QVERIFY(a->unlinkedNozzles().testFlag(NozzleLink::Connection));
			QVERIFY(b->unlinkedNozzles().testFlag(NozzleLink::Connection));
			QVERIFY(second->isEnabled());
			QCoreApplication::processEvents();
			QVERIFY(!section.linkFor(NozzleLink::Connection)->isChecked());
			stack().undo();
			QVERIFY(!a->unlinkedNozzles());
		}

			// A size goes to the nozzles, and to their pipes without a size,
			// counted together; one refused changes nothing, and says why
		void theSizeOfSeveralNozzles()
		{
			Element *a = place(m_pump, 0), *b = place(m_pump, 0, 400);
			Element *far_a = place(m_drain, 400), *far_b = place(m_drain, 400, 400);
			giveDn(a, {{"N1", 50}});
			giveDn(b, {{"N1", 80}});
			Conductor *first = pipe(a, "N2", far_a, "N2"), *second = pipe(b, "N2", far_b, "N2");
			QVERIFY(!dn(first).isSet() && !dn(second).isSet());
			PidSelectionNozzlesWidget section({a, b});
			section.setLiveEdit(true);
			QVERIFY(!section.linkFor(NozzleLink::Size)->isChecked());

				// They differ: said in grey, left alone unchanged
			QComboBox *inlet = section.sizeFor("N1");
			QVERIFY(inlet->isEnabled());
			QCOMPARE(inlet->lineEdit()->text(), QString());
			QVERIFY(!inlet->lineEdit()->placeholderText().isEmpty());
			QCOMPARE(lines(inlet).mid(0, 4), QStringList({"DN 50", "DN 80", "-", "(None)"}));
			const int before = stack().index();
			leave(inlet);
			type(inlet, QString());
			QCOMPARE(stack().index(), before);

			type(section.sizeFor("N2"), QStringLiteral("100"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(size(a, "N2"), PipeDiameter::nominal(100));
			QCOMPARE(size(b, "N2"), PipeDiameter::nominal(100));
			QCOMPARE(size(a, "N1"), PipeDiameter::nominal(50));
			QCOMPARE(dn(first), PipeDiameter::nominal(100));
			QCOMPARE(dn(second), PipeDiameter::nominal(100));
			QCOMPARE(section.message().count(QLatin1Char('\n')), 0);
			QVERIFY2(section.message().contains(QLatin1Char('2')), qPrintable(section.message()));
			QCOMPARE(section.sizeFor("N2")->lineEdit()->text(), QStringLiteral("DN 100"));

			type(section.sizeFor("N2"), QStringLiteral("G 2\""));
			QCOMPARE(stack().index(), before + 1);
			QVERIFY(!section.message().isEmpty());
			QCOMPARE(section.sizeFor("N2")->lineEdit()->text(), QStringLiteral("DN 100"));

				// "(None)", picked where they differ: none has a size, and the
				// word is not left in the field
			inlet->setCurrentIndex(3);
			emit inlet->activated(3);
			QCOMPARE(stack().index(), before + 2);
			QVERIFY(!size(a, "N1").isSet() && !size(b, "N1").isSet());
			QVERIFY(inlet->lineEdit()->text().isEmpty());
			QCoreApplication::processEvents();
			QVERIFY(section.message().isEmpty());

			stack().setIndex(before);
			QVERIFY(!dn(first).isSet() && !dn(second).isSet());
			QCOMPARE(size(b, "N1"), PipeDiameter::nominal(80));
		}

			// A pipe given the size it lacks later: the size of the nozzles,
			// typed again, goes to it, as with one symbol; entered and left,
			// nothing
		void theSameSizeTypedAgain()
		{
			Element *a = place(m_drain, 0), *b = place(m_drain, 0, 400), *far = place(m_valve, 400);
			Conductor *line = pipe(a, "N2", far, "N2");
			giveDn(a, {{"N2", 65}});
			giveDn(b, {{"N2", 65}});
			PidSelectionNozzlesWidget section({a, b});
			section.setLiveEdit(true);
			const int before = stack().index();
			leave(section.sizeFor("N2"));
			QCOMPARE(stack().index(), before);
			QVERIFY(!dn(line).isSet());
			type(section.sizeFor("N2"), QStringLiteral("DN 65"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(dn(line), PipeDiameter::nominal(65));
		}

			// The first nozzle gives its size to the others of its symbol; the
			// size its symbol gives a nozzle is not kept by the element
		void theFirstNozzleGivesItsSize()
		{
			Element *a = place(m_pump, 0), *b = place(m_tank, 100);
			PidSelectionNozzlesWidget section({a, b});
			section.setLiveEdit(true);
			QToolButton *link = section.linkFor(NozzleLink::Size);
			QVERIFY(link && link->isChecked());
			QVERIFY(!section.sizeFor("N2")->isEnabled());
			const int before = stack().index();
			type(section.sizeFor("N1"), QStringLiteral("80"));
			QCOMPARE(stack().index(), before + 1);
			QCOMPARE(size(a, "N2"), PipeDiameter::nominal(80));
			QCOMPARE(size(b, "N3"), PipeDiameter::nominal(80));
			type(section.sizeFor("N1"), QString());
			QVERIFY(a->nozzleDiameters().isEmpty());
			QVERIFY(b->nozzleDiameters().isEmpty());

			Element *vessel = place(m_vessel, 200), *other = place(m_vessel, 300);
			section.setElements({vessel, other});
			QVERIFY(!section.linkFor(NozzleLink::Size)->isChecked());
			QCOMPARE(section.sizeFor("N1")->lineEdit()->placeholderText(), QStringLiteral("DN 80"));
			section.linkFor(NozzleLink::Size)->click();
			QCOMPARE(size(vessel, "N2"), PipeDiameter::nominal(80));
			QVERIFY(!vessel->nozzleDiameters().contains("N1"));
		}

			// The size of a nozzle which follows its pipe, of a side of a
			// reducer: greyed, the rest stays free
		void theSizesGreyed()
		{
			Element *valve = place(m_valve, 0), *pump = place(m_pump, 100);
			Element *reducer = place(m_reducer, 200), *other = place(m_reducer, 300);
			giveDn(pump, {{"N1", 50}, {"N2", 50}});
			giveDn(reducer, {{"N1", 100}, {"N2", 80}});
			PidSelectionNozzlesWidget section({valve, pump});
			section.setLiveEdit(true);
			QVERIFY(!section.linkFor(NozzleLink::Size));
			for (const char *name : {"N1", "N2"}) {
				QVERIFY(!section.sizeFor(name)->isEnabled());
				QVERIFY(!section.sizeFor(name)->toolTip().isEmpty());
			}
			QVERIFY(section.connectionFor("N1")->isEnabled());
			section.setElements({reducer, other});
			QVERIFY(!section.sizeFor("N1")->isEnabled());
			QVERIFY(!section.sizeFor("N1")->toolTip().isEmpty());
			pick(section.connectionFor("N1"), weld());
			QCOMPARE(connection(other, "N2"), PipeConnection::ButtWeld);
			QCOMPARE(size(reducer, "N1"), PipeDiameter::nominal(100));
			QVERIFY(other->nozzleDiameters().isEmpty());
		}

			// Another connection takes the sizes it is named by, and says it
		void theConnectionConvertsTheSizes()
		{
			Element *a = place(m_drain, 0), *b = place(m_drain, 100);
			giveDn(a, {{"N2", 50}});
			giveDn(b, {{"N2", 50}});
			PidSelectionNozzlesWidget section({a, b});
			section.setLiveEdit(true);
			ElementNozzlesWidget one(place(m_drain, 200));
			const int before = stack().index();
			pick(section.connectionFor("N2"), thread());
			QCOMPARE(stack().index(), before + 1);
			QVERIFY(!section.message().isEmpty());
			QCOMPARE(section.message().count(QLatin1Char('\n')), 0);
				// As the section of one symbol does
			Element *alone = place(m_drain, 300);
			giveDn(alone, {{"N2", 50}});
			one.setElement(alone);
			one.setLiveEdit(true);
			pick(one.connectionFor("N2"), thread());
			QCOMPARE(a->nozzleDiameters(), alone->nozzleDiameters());
			QCOMPARE(b->nozzleDiameters(), alone->nozzleDiameters());
			QCOMPARE(section.message(), one.message());
				// The list offers what a thread takes only
			for (const QString &text : lines(section.sizeFor("N2"))) {
				QVERIFY2(!text.startsWith(QLatin1String("DN")), qPrintable(text));
			}
		}

			// In the window, everything waits for Apply, shown as it would
			// be, and is one step with the information
		void theNozzlesInTheWindow()
		{
			Element *a = place(m_pump, 0), *b = place(m_pump, 100);
			PidSelectionWidget panel({a, b});
			panel.setLiveEdit(false);
			PidSelectionNozzlesWidget *section = panel.nozzlesWidget();
			const int before = stack().index();
			pick(section->connectionFor("N1"), weld());
			type(section->sizeFor("N1"), QStringLiteral("80"));
			QCOMPARE(section->connectionFor("N2")->currentText(), weld());
			QCOMPARE(section->sizeFor("N2")->lineEdit()->text(), QStringLiteral("DN 80"));
			section->linkFor(NozzleLink::Mark)->click();
			pick(section->markFor("N2"), QStringLiteral("Always"));
			panel.informationWidget()->setFieldText(QETInformation::ELMT_MANUFACTURER, QStringLiteral("ACME"));
			QCOMPARE(stack().index(), before);
			QVERIFY(a->nozzleDiameters().isEmpty());

			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			for (Element *element : {a, b}) {
				QCOMPARE(connection(element, "N2"), PipeConnection::ButtWeld);
				QCOMPARE(size(element, "N2"), PipeDiameter::nominal(80));
				QCOMPARE(element->nozzleMarks(), NozzleMarks({{"N2", PipeConnection::MarkChoice::Always}}));
				QVERIFY(element->unlinkedNozzles() == NozzleLinks(NozzleLink::Mark));
				QCOMPARE(element->elementInformations().value(QETInformation::ELMT_MANUFACTURER).toString(),
						 QStringLiteral("ACME"));
			}
			panel.apply();
			QCOMPARE(stack().index(), before + 1);
			stack().undo();
			QVERIFY(a->nozzleDiameters().isEmpty() && a->nozzleMarks().isEmpty());
		}

			// No wider than the section of one symbol, whatever they say in
			// grey: it would narrow the drawing
		void theSectionIsNotWider()
		{
			Element *a = place(m_pump, 0), *b = place(m_pump, 100);
			b->setNozzleConnections({{"N1", PipeConnection::Thread}});
			b->setNozzleMarks({{"N1", PipeConnection::MarkChoice::Never}});
			PidSelectionNozzlesWidget section({a, b});
			ElementNozzlesWidget one(a);
			QVERIFY2(section.minimumSizeHint().width() <= one.minimumSizeHint().width(),
					 qPrintable(QStringLiteral("%1 > %2").arg(section.minimumSizeHint().width())
								.arg(one.minimumSizeHint().width())));
		}
};

QET_APP_TEST_MAIN(tst_pidselectionnozzles)
#include "tst_pidselectionnozzles.moc"

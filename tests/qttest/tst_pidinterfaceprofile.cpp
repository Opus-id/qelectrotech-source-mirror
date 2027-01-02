// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "pidinterfaceprofile.h"
#include "projectcheck.h"
#include "projectcheck/checksettings.h"
#include "qetdiagrameditor.h"
#include "ui/configpage/configpages.h"
#include "ui/configpage/projectconfigpages.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "shortcutbarsettings.h"
#include "shortcutmanager.h"
#include "shownkinds.h"
#include "diagram.h"
#include "ui/configpage/generalconfigurationpage.h"
#include "utils/configprofile.h"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QTabWidget>
#include <QMenu>
#include <QMenuBar>
#include <QScopeGuard>
#include <QSettings>
#include <QSignalSpy>
#include <QToolBar>
#include <QWidgetAction>

// The interface profile (step 9b-1 of the P&ID fork): Electric, the default,
// is QElectroTech as it was; P&ID hides the commands of the electrical
// diagrams, never removes them, and speaks of pipes and lines; All shows
// everything and speaks of lines and conductors. One list of the commands
// hidden, one setting in Configure QElectroTech > General.
class tst_pidinterfaceprofile : public QObject
{
	Q_OBJECT

		// Whether the command @p name of the list is shown in @p editor:
		// found as PidInterfaceProfile::hiddenCommands() says, false with a
		// message when it is not found
	static bool shownIn(QETDiagramEditor *editor, const QString &name, bool *found)
	{
		*found = true;
		if (QAction *action = ShortcutManager::instance().action(name, editor))
			return action->isVisible();
		if (auto *bar = editor->findChild<QToolBar *>(name, Qt::FindDirectChildrenOnly))
			return bar->toggleViewAction()->isVisible();
		if (auto *menu = editor->findChild<QMenu *>(name))
			return menu->menuAction()->isVisible();
		if (auto *action = editor->findChild<QAction *>(name))
			return action->isVisible();
			//The widgets of the toolbars: a QWidgetAction of the window
			//whose text is the title of the widget
		if (name.startsWith(QLatin1String("widget:"))) {
			for (auto *action : editor->findChildren<QWidgetAction *>()) {
				if (action->defaultWidget()
					&& action->defaultWidget()->metaObject()->className()
						== QByteArrayLiteral("ConductorColorToolButton")) {
					return action->isVisible();
				}
			}
		}
		*found = false;
		return false;
	}

	static QAction *menuOfBar(QETDiagramEditor *editor, const QString &title)
	{
		for (QAction *entry : editor->menuBar()->actions()) {
			if (entry->menu() && entry->text().remove(QLatin1Char('&')) == title)
				return entry;
		}
		return nullptr;
	}

	static QAction *byData(QMenu *menu, int data)
	{
		for (QAction *action : menu->actions()) {
			if (action->data().toInt() == data) return action;
		}
		return nullptr;
	}

	private slots:
		void cleanup()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
		}

			// No key for the default; a word for the others, read back. The
			// key is one of the "other settings" a configuration file carries
		void theProfileIsKeptInTheSettings()
		{
			QSettings settings;
			QVERIFY(!settings.contains(PidInterfaceProfile::settingsKey()));
			QCOMPARE(PidInterfaceProfile::current(), PidInterfaceProfile::Electric);

			QSignalSpy changed(&PidInterfaceProfile::instance(), &PidInterfaceProfile::changed);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QCOMPARE(settings.value(PidInterfaceProfile::settingsKey()).toString(), QStringLiteral("pid"));
			QCOMPARE(changed.count(), 1);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QCOMPARE(changed.count(), 1);

			PidInterfaceProfile::reload();
			QCOMPARE(PidInterfaceProfile::current(), PidInterfaceProfile::Pid);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::All);
			QCOMPARE(settings.value(PidInterfaceProfile::settingsKey()).toString(), QStringLiteral("all"));
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(!settings.contains(PidInterfaceProfile::settingsKey()));
			QCOMPARE(changed.count(), 3);

			QCOMPARE(ConfigProfile::partOf(PidInterfaceProfile::settingsKey()), ConfigProfile::Part::Other);
		}

			// Every command of the list is found in the window, hidden in the
			// P&ID profile, shown again in the others
		void thePidProfileHidesTheElectricalCommands()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			QVERIFY(editor);
				//Out of the main window: the panel of the collections and the
				//numbering
			const QStringList elsewhere{QStringLiteral("import_edz"), QStringLiteral("autonum_conductor")};

			for (const PidInterfaceProfile::Profile profile :
				 {PidInterfaceProfile::Pid, PidInterfaceProfile::All, PidInterfaceProfile::Electric}) {
				PidInterfaceProfile::setCurrent(profile);
				const bool hidden = profile == PidInterfaceProfile::Pid;
				for (const QString &name : PidInterfaceProfile::hiddenCommands()) {
					QCOMPARE(PidInterfaceProfile::shows(name), !hidden);
					if (elsewhere.contains(name)) continue;
					bool found = false;
					const bool shown = shownIn(editor, name, &found);
					QVERIFY2(found, qPrintable(name));
					QVERIFY2(shown == !hidden, qPrintable(name));
				}
			}
		}

			// Each command and each check is in one family only; every check
			// named is one QElectroTech knows
		void everyCommandIsInOneFamily()
		{
			QStringList commands = PidInterfaceProfile::hiddenCommands();
			QVERIFY(!commands.isEmpty());
			QCOMPARE(commands.removeDuplicates(), 0);

			QStringList checks;
			for (PidInterfaceProfile::Family family : PidInterfaceProfile::families())
				checks << PidInterfaceProfile::checksOf(family);
			QCOMPARE(checks.removeDuplicates(), 0);
			QStringList known;
			for (ProjectCheck::Kind kind : ProjectCheck::kinds())
				known << ProjectCheck::id(kind);
			for (CheckSettings::Option option : CheckSettings::options())
				known << CheckSettings::key(option);
			for (const QString &check : std::as_const(checks)) {
				bool found = false;
				for (const QString &id : std::as_const(known))
					if (id == check || id.endsWith(check)) found = true;
				QVERIFY2(found, qPrintable(check));
			}
		}

			// The checks of the electrical families are hidden in the P&ID
			// profile only; the others always show
		void theChecksOfTheElectricalFamiliesAreHidden()
		{
			const QString potential = ProjectCheck::id(ProjectCheck::Kind::PotentialTypes);
			const QString duplicates = ProjectCheck::id(ProjectCheck::Kind::DuplicateLabels);
			const QString by_designation = CheckSettings::key(CheckSettings::Option::DuplicatesByDesignation);
			const QString case_sensitive = CheckSettings::key(CheckSettings::Option::DuplicatesCaseSensitive);
			for (const PidInterfaceProfile::Profile profile :
				 {PidInterfaceProfile::Pid, PidInterfaceProfile::All, PidInterfaceProfile::Electric}) {
				PidInterfaceProfile::setCurrent(profile);
				const bool hidden = profile == PidInterfaceProfile::Pid;
				QCOMPARE(PidInterfaceProfile::showsCheck(potential), !hidden);
				QCOMPARE(PidInterfaceProfile::showsCheck(by_designation), !hidden);
				QVERIFY(PidInterfaceProfile::showsCheck(duplicates));
				QVERIFY(PidInterfaceProfile::showsCheck(case_sensitive));
			}
		}

			// A setting of a hidden family which is not at its default shows,
			// to be read and undone; the words follow the profile
		void aSettingWhichActsStaysShown()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(!PidInterfaceProfile::showsSetting(PidInterfaceProfile::Wires, true));
			QVERIFY(PidInterfaceProfile::showsSetting(PidInterfaceProfile::Wires, false));
			QCOMPARE(PidInterfaceProfile::vocabulary(), PidInterfaceProfile::PidWords);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::All);
			QVERIFY(PidInterfaceProfile::showsSetting(PidInterfaceProfile::Wires, true));
			QCOMPARE(PidInterfaceProfile::vocabulary(), PidInterfaceProfile::BothWords);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QCOMPARE(PidInterfaceProfile::vocabulary(), PidInterfaceProfile::ElectricWords);
		}

			// The General page of the project properties: in the P&ID profile,
			// following device types is hidden while off, shown once on; the
			// electrical checks are hidden; nothing hidden in the others
		void theProjectPageHidesTheElectricalSettings()
		{
			QETProject project;
			for (const PidInterfaceProfile::Profile profile :
				 {PidInterfaceProfile::Pid, PidInterfaceProfile::Electric}) {
				PidInterfaceProfile::setCurrent(profile);
				const bool hidden = profile == PidInterfaceProfile::Pid;
				project.setFollowDeviceTypes(false);
				{
					ProjectMainConfigPage page(&project);
					auto *follow = page.findChild<QCheckBox *>(QStringLiteral("followDeviceTypes"));
					auto *potential = page.findChild<QCheckBox *>(QStringLiteral("checkRule")
							+ ProjectCheck::id(ProjectCheck::Kind::PotentialTypes));
					auto *duplicates = page.findChild<QCheckBox *>(QStringLiteral("checkRule")
							+ ProjectCheck::id(ProjectCheck::Kind::DuplicateLabels));
					QVERIFY(follow && potential && duplicates);
					QCOMPARE(follow->isHidden(), hidden);
					QCOMPARE(potential->isHidden(), hidden);
					QVERIFY(!duplicates->isHidden());
				}
				project.setFollowDeviceTypes(true);
				ProjectMainConfigPage page(&project);
				auto *follow = page.findChild<QCheckBox *>(QStringLiteral("followDeviceTypes"));
				QVERIFY(follow);
				QVERIFY(!follow->isHidden());
			}
		}

			// The settings of the terminals and of the contacts are hidden too;
			// the one of the routes, good for pipes, stays, in P&ID words
		void theSettingsOfTheRoutesStay()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QETProject project;
			{
				ProjectMainConfigPage page(&project);
				auto *routes = page.findChild<QCheckBox *>(QStringLiteral("keepWireRoutes"));
				auto *contacts = page.findChild<QCheckBox *>(QStringLiteral("contactsFollowId"));
			auto *turns = page.findChild<QCheckBox *>(QStringLiteral("wiresTurnAtTerminals"));
			auto *sides = page.findChild<QCheckBox *>(QStringLiteral("terminalSides"));
			auto *joined = page.findChild<QCheckBox *>(QStringLiteral("joinedTerminalsOneCircuit"));
			QVERIFY(routes && contacts && turns && sides && joined);
			QVERIFY(joined->isHidden());
			QVERIFY(!turns->isHidden());
			QVERIFY(!turns->text().contains(QStringLiteral("wire")));
			QVERIFY(sides->isHidden());
				QVERIFY(!routes->isHidden());
				QVERIFY(!routes->text().contains(QStringLiteral("wire")));
				QVERIFY(contacts->isHidden());
			}
			project.setContactsFollowId(true);
			ProjectMainConfigPage page(&project);
			QVERIFY(!page.findChild<QCheckBox *>(QStringLiteral("contactsFollowId"))->isHidden());
		}

			// The New sheet page: the conductor, cross-reference and potential
			// type tabs are hidden in the P&ID profile, and keep their index
		void theNewSheetPageHidesTheWireTabs()
		{
			QETProject project;
			for (const PidInterfaceProfile::Profile profile :
				 {PidInterfaceProfile::Pid, PidInterfaceProfile::Electric}) {
				PidInterfaceProfile::setCurrent(profile);
				const bool hidden = profile == PidInterfaceProfile::Pid;
				NewDiagramPage page(&project);
				QTabWidget *tabs = nullptr;
				for (auto *widget : page.findChildren<QTabWidget *>())
					if (widget->count() >= 6) tabs = widget;
				QVERIFY(tabs);
				QCOMPARE(tabs->count(), 6);
				QVERIFY(tabs->isTabVisible(0));
				QCOMPARE(tabs->isTabVisible(1), !hidden);
				QVERIFY(tabs->isTabVisible(2));
				QCOMPARE(tabs->isTabVisible(3), !hidden);
				QVERIFY(tabs->isTabVisible(4));
				QCOMPARE(tabs->isTabVisible(5), !hidden);
			}
		}

			// A new project of the P&ID profile: the thinner line gives way
			// with a gap, a leader with an arrow from 5 mm, no time tracking;
			// of the Electric profile, as before
		void aNewProjectTakesTheProcessDefaults()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			{
				QETProject project;
				QVERIFY(project.wireHops() == WireHops::Mode::Thinner);
				QVERIFY(project.wireHopsShape() == WireHops::Shape::Gap);
				QCOMPARE(project.textLeaderDistance(), qreal(5));
				QVERIFY(project.textLeaderEnd() == LeaderLine::End::Arrow);
				QVERIFY(!project.projectPropertiesHandler().usageTracker().isEnabled());
			}
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QETProject project;
			QVERIFY(project.wireHops() == WireHops::Mode::None);
			QVERIFY(project.wireHopsShape() == WireHops::Shape::Arc);
			QCOMPARE(project.textLeaderDistance(), qreal(0));
			QVERIFY(project.textLeaderEnd() == LeaderLine::End::None);
			QVERIFY(project.projectPropertiesHandler().usageTracker().isEnabled());
		}

			// A hidden command is out of the command search and its key does
			// nothing: Qt disables an action it hides
		void aHiddenCommandIsDisabled()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			QAction *numbering = ShortcutManager::instance().action(
						QStringLiteral("diagrameditor.terminal_numbering"), editor);
			QVERIFY(numbering);
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(!numbering->isVisible());
			QVERIFY(!numbering->isEnabled());
		}

			// The Numbering menu, which holds only terminals and cables, is
			// hidden with them; the Lists menu keeps its summary
		void aMenuLeftEmptyIsHidden()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			QAction *numbering = menuOfBar(editor, QStringLiteral("Numbering"));
			QAction *lists = menuOfBar(editor, QStringLiteral("Lists"));
			QVERIFY(numbering && lists);
			QVERIFY(numbering->isVisible());

			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(!numbering->isVisible());
			QVERIFY(lists->isVisible());

			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(numbering->isVisible());
		}

			// The Connections toolbar shown by the user is hidden, and shown
			// again with the profile
		void aToolbarShownComesBack()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			auto *bar = editor->findChild<QToolBar *>(QStringLiteral("connections"));
			QVERIFY(bar);
			bar->show();
			QVERIFY(bar->isVisible());
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(!bar->isVisible());
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(bar->isVisible());
			bar->hide();
		}

			// The P&ID toolbar (step 9b-2a), born hidden, is shown the first
			// time the P&ID profile is on, then left as the user leaves it; it
			// is in the menu of the toolbars in every profile; what says it was
			// shown stays on this computer, as the state of the window
		void thePidToolbarIsShownOnce()
		{
			const QString key = PidInterfaceProfile::pidToolbarsShownKey();
			QSettings().remove(key);
			QETDiagramEditor *editor = QetAppTest::editor();
			auto *bar = editor->findChild<QToolBar *>(QStringLiteral("pid"), Qt::FindDirectChildrenOnly);
			QVERIFY(bar);
			auto restore = qScopeGuard([bar, key] { bar->hide(); QSettings().remove(key); });
			bar->hide();
			QVERIFY(!PidInterfaceProfile::showPidToolbarsOnce());
			QVERIFY(!QSettings().contains(key));

			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(bar->isVisible());
			QVERIFY(bar->toggleViewAction()->isVisible());
			QVERIFY(QSettings().value(key).toBool());
			QVERIFY(ConfigProfile::isLocalKey(key));

				//Hidden by the user: the profile does not show it again
			bar->hide();
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QVERIFY(bar->toggleViewAction()->isVisible());
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(!bar->isVisible());
		}

			// The labels which stand for the wires: those of QElectroTech,
			// pipes and lines, lines and conductors
		void theLabelsFollowTheProfile()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			QMenu *filter = nullptr, *shown = nullptr;
			for (QMenu *menu : editor->findChildren<QMenu *>()) {
				if (menu->title() == QStringLiteral("Selection filter")) filter = menu;
				if (menu->title() == QStringLiteral("Show")) shown = menu;
			}
			QVERIFY(filter && shown);
			QAction *conductors = byData(filter, int(Diagram::SelectionFilter::Conductors));
			QAction *texts = byData(shown, int(ShownKinds::WireNumbers));
			QAction *select = ShortcutManager::instance().action(
						QStringLiteral("diagrameditor.select_all_conductors"), editor);
			QAction *cut = ShortcutManager::instance().action(
						QStringLiteral("diagrameditor.auto_break_conductor"), editor);
			QVERIFY(conductors && texts && select && cut);

			QCOMPARE(conductors->text(), QStringLiteral("Conductors"));
			QCOMPARE(texts->text(), QStringLiteral("Conductor texts"));
			QCOMPARE(select->text(), QStringLiteral("Select all conductors"));
			QCOMPARE(ShortcutBarSettings::title(ShortcutBarSettings::Conductor),
					 QStringLiteral("Selected conductors"));

			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QCOMPARE(conductors->text(), QStringLiteral("Pipes and lines"));
			QCOMPARE(texts->text(), QStringLiteral("Texts of pipes and lines"));
			QCOMPARE(select->text(), QStringLiteral("Select all pipes and lines"));
			QCOMPARE(select->statusTip(),
					 QStringLiteral("Selects all pipes and lines on the sheet, deselects the rest"));
			QCOMPARE(cut->text(), QStringLiteral("Automatic cut of the signal lines"));
			QCOMPARE(ShortcutBarSettings::title(ShortcutBarSettings::Conductor),
					 QStringLiteral("Selected pipes and lines"));

			PidInterfaceProfile::setCurrent(PidInterfaceProfile::All);
			QCOMPARE(conductors->text(), QStringLiteral("Lines and conductors"));
			QCOMPARE(select->text(), QStringLiteral("Select all lines and conductors"));

				//Back to the words of QElectroTech, tips too
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Electric);
			QCOMPARE(conductors->text(), QStringLiteral("Conductors"));
			QCOMPARE(select->text(), QStringLiteral("Select all conductors"));
			QCOMPARE(select->statusTip(),
					 QStringLiteral("Selects all conductors on the sheet, deselects the rest"));
			QCOMPARE(cut->text(), QStringLiteral("Automatic disconnection of conductor(s)"));
		}

			// A new project of the P&ID profile turns the texts of its turned
			// symbols with them; a new one of the others keeps them
			// horizontal, as before
		void aNewProjectOfThePidProfileTurnsItsTexts()
		{
			{
				QETProject project;
				QVERIFY(project.uprightSymbolTexts());
			}
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			{
				QETProject project;
				QVERIFY(!project.uprightSymbolTexts());
			}
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::All);
			{
				QETProject project;
				QVERIFY(project.uprightSymbolTexts());
			}
		}

			// An electrical information, empty, is hidden in the P&ID profile;
			// filled, it shows; the others always show
		void theElectricalInformationHidesWhileEmpty()
		{
			const QString voltage = QETInformation::ELMT_VOLTAGE_RATING;
			const QString designation = QETInformation::ELMT_DESIGNATION;
			QVERIFY(PidInterfaceProfile::showsInfo(voltage, QString()));
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			QVERIFY(!PidInterfaceProfile::showsInfo(voltage, QString()));
			QVERIFY(!PidInterfaceProfile::showsInfo(QETInformation::ELMT_DEVICE_TYPE, QStringLiteral("  ")));
			QVERIFY(PidInterfaceProfile::showsInfo(voltage, QStringLiteral("400 V")));
			QVERIFY(PidInterfaceProfile::showsInfo(designation, QString()));
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::All);
			QVERIFY(PidInterfaceProfile::showsInfo(voltage, QString()));
		}

			// The list of Configure QElectroTech > General, above the tabs,
			// shows the profile chosen
		void theGeneralPageOffersTheProfile()
		{
			PidInterfaceProfile::setCurrent(PidInterfaceProfile::Pid);
			GeneralConfigurationPage page;
			auto *box = page.findChild<QComboBox *>(QStringLiteral("m_interface_profile_cb"));
			QVERIFY(box);
			QCOMPARE(box->count(), 3);
			QCOMPARE(box->currentData().toInt(), int(PidInterfaceProfile::Pid));
				//The settings of the terminal strips go with their family
			for (const QString &name : {QStringLiteral("m_terminals_placed_with_sides_cb"),
										QStringLiteral("m_terminals_join_strip_cb")}) {
				auto *setting = page.findChild<QCheckBox *>(name);
				QVERIFY2(setting, qPrintable(name));
				QVERIFY2(setting->isHidden(), qPrintable(name));
			}
		}
};

QET_APP_TEST_MAIN(tst_pidinterfaceprofile)
#include "tst_pidinterfaceprofile.moc"

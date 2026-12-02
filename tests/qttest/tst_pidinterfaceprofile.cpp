// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "pidinterfaceprofile.h"
#include "qetdiagrameditor.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "shortcutbarsettings.h"
#include "shortcutmanager.h"
#include "shownkinds.h"
#include "diagram.h"
#include "ui/configpage/generalconfigurationpage.h"
#include "utils/configprofile.h"

#include <QAction>
#include <QComboBox>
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
		}
};

QET_APP_TEST_MAIN(tst_pidinterfaceprofile)
#include "tst_pidinterfaceprofile.moc"

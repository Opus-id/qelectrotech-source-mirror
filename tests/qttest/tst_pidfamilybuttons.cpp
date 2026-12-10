// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "ElementsCollection/elementscollectionwidget.h"
#include "diagramevent/diagrameventaddelement.h"
#include "diagramtoolbarsettings.h"
#include "pidfamilies.h"
#include "qetproject.h"
#include "ui/pidfamilybuttons.h"

#include <QCheckBox>
#include <QFile>
#include <QMenu>
#include <QScrollArea>
#include <QSignalSpy>
#include <QToolBar>
#include <QToolButton>
#include <QUuid>

#include <memory>

// Step 9b-2c of the P&ID fork: the family buttons of the "P&ID" toolbar, a
// button for each subfolder of the root chosen which holds a symbol; a click
// places the symbol the family placed last (any placement counts), else its
// first one; the arrow lists the symbols of the folder, its subfolders as
// submenus. The root and the last symbols are kept on the computer, never in
// a project; the folders are read from the model of the collection panel.
// Step 9b-2c-bis: a family may be hidden, by the right-click of its button or
// the window "Families shown…"; the list is kept on the computer too.
class tst_pidfamilybuttons : public QObject
{
	Q_OBJECT

	static QString alpha() { return QStringLiteral("custom://pid/10_alpha"); }
	static QString beta() { return QStringLiteral("custom://pid/20_beta"); }
	static QString one() { return alpha() + QStringLiteral("/a_one.elmt"); }
	static QString two() { return alpha() + QStringLiteral("/a_two.elmt"); }
	static QString deep() { return beta() + QStringLiteral("/sub/b_deep.elmt"); }
	static QString top() { return beta() + QStringLiteral("/b_top.elmt"); }

	static PidFamilyButtons *buttons()
	{
		QETDiagramEditor *e = QetAppTest::editor();
		return e ? e->findChild<PidFamilyButtons *>() : nullptr;
	}

	static QToolButton *button(const QString &family)
	{
		PidFamilyButtons *b = buttons();
		return b ? b->button(family) : nullptr;
	}

	public:
			/// The collection of the test, in the custom collection of the
			/// temporary data folder, written before the editor reads it
		static void writeCollection()
		{
			const QString base = QETApp::customElementsDir() + QStringLiteral("pid/");
			auto folder = [&base](const QString &path, const QString &name) {
				QDir().mkpath(base + path);
				QFile file(base + path + QStringLiteral("/qet_directory"));
				if (!file.open(QIODevice::WriteOnly)) return;
				file.write(QStringLiteral("<qet-directory><names><name lang=\"en\">%1</name>"
							  "</names></qet-directory>").arg(name).toUtf8());
			};
			auto symbol = [&base](const QString &path, const QString &name) {
				QFile file(base + path);
				if (!file.open(QIODevice::WriteOnly)) return;
				file.write(QStringLiteral(
					"<definition type=\"element\" link_type=\"simple\" width=\"20\" height=\"20\" "
					"hotspot_x=\"10\" hotspot_y=\"10\" version=\"0.100\">"
					"<uuid uuid=\"%1\"/><names><name lang=\"en\">%2</name></names>"
					"<description><line x1=\"-10\" y1=\"0\" x2=\"10\" y2=\"0\"/></description>"
					"</definition>").arg(QUuid::createUuid().toString(), name).toUtf8());
			};
			folder(QStringLiteral(""), QStringLiteral("P&ID"));
			folder(QStringLiteral("10_alpha"), QStringLiteral("Alpha"));
			symbol(QStringLiteral("10_alpha/a_one.elmt"), QStringLiteral("One"));
			symbol(QStringLiteral("10_alpha/a_two.elmt"), QStringLiteral("Two"));
			folder(QStringLiteral("20_beta"), QStringLiteral("Beta"));
			folder(QStringLiteral("20_beta/sub"), QStringLiteral("Sub"));
			symbol(QStringLiteral("20_beta/sub/b_deep.elmt"), QStringLiteral("Deep"));
			symbol(QStringLiteral("20_beta/b_top.elmt"), QStringLiteral("Top"));
			folder(QStringLiteral("30_empty"), QStringLiteral("Empty"));
			folder(QStringLiteral("30_empty/nothing"), QStringLiteral("Nothing"));
			symbol(QStringLiteral("loose.elmt"), QStringLiteral("Loose"));
		}

	private slots:
		void initTestCase()
		{
			QETDiagramEditor *e = QetAppTest::editor();
			QVERIFY(e);
			auto *panel = e->findChild<ElementsCollectionWidget *>();
			QVERIFY(panel);
			QTRY_VERIFY_WITH_TIMEOUT(panel->collectionModel() != nullptr, 120000);
			QVERIFY(buttons());
		}

		void init()
		{
			PidFamilies::instance().setHidden(QStringList());
			PidFamilies::instance().setRoot(QString());
			QSettings().remove(QStringLiteral("pidfamilies/last"));
		}

			/// The family of a symbol: the subfolder of the root it lies in,
			/// at any depth; none out of the root or right in it
		void familyOf()
		{
			const QString root = QStringLiteral("custom://pid");
			QCOMPARE(PidFamilies::familyOf(one(), root), alpha());
			QCOMPARE(PidFamilies::familyOf(deep(), root), beta());
			QCOMPARE(PidFamilies::familyOf(QStringLiteral("custom://pid/loose.elmt"), root), QString());
			QCOMPARE(PidFamilies::familyOf(QStringLiteral("custom://pidx/10_a/a.elmt"), root), QString());
			QCOMPARE(PidFamilies::familyOf(QStringLiteral("common://10_electric/a/b.elmt"), root), QString());
			QCOMPARE(PidFamilies::familyOf(one(), QString()), QString());
				//The root of a collection
			QCOMPARE(PidFamilies::familyOf(one(), QStringLiteral("custom://")), QStringLiteral("custom://pid"));
		}

			/// No root by default: one button, which says how to choose it
		void noRootOneButtonSays()
		{
			PidFamilyButtons *b = buttons();
			QVERIFY(b->families().isEmpty());
			QVERIFY(!b->emptyButton()->isHidden());
			QVERIFY(b->emptyButton()->toolTip().contains(QStringLiteral("Right-click")));
			QSignalSpy said(b, &PidFamilyButtons::said);
			b->emptyButton()->click();
			QCOMPARE(said.count(), 1);
			QVERIFY(said.first().first().toString().contains(QStringLiteral("this folder")));
		}

			/// A button for each subfolder which holds a symbol, by name; an
			/// empty folder has none, a symbol right in the root neither
		void aButtonPerFolderWithASymbol()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			PidFamilyButtons *b = buttons();
			QCOMPARE(b->families(), (QStringList{alpha(), beta()}));
			QVERIFY(b->emptyButton()->isHidden());
			QVERIFY(!b->button(QStringLiteral("custom://pid/30_empty")));
			QCOMPARE(button(alpha())->popupMode(), QToolButton::MenuButtonPopup);
			QCOMPARE(button(alpha())->toolButtonStyle(), Qt::ToolButtonIconOnly);
			QVERIFY(!button(alpha())->icon().isNull());
			QCOMPARE(button(alpha())->toolTip(), QStringLiteral("Alpha: One"));
		}

			/// Nothing placed yet: the first symbol, in the order of the
			/// collection panel (subfolders first)
		void theFirstSymbolFirst()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			QCOMPARE(buttons()->current(alpha()), one());
			QCOMPARE(buttons()->current(beta()), deep());
			QCOMPARE(button(beta())->toolTip(), QStringLiteral("Beta: Deep"));
		}

			/// A click places what the family placed last; its icon and tool
			/// tip follow
		void aClickPlacesTheLastPlaced()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			PidFamilyButtons *b = buttons();
			QSignalSpy placed(b, &PidFamilyButtons::placeRequested);
			button(alpha())->click();
			QCOMPARE(placed.count(), 1);
			QCOMPARE(placed.last().first().value<ElementsLocation>().collectionPath(), one());

			QSignalSpy changed(&PidFamilies::instance(), &PidFamilies::lastPlacedChanged);
			PidFamilies::instance().remember(two());
			QCOMPARE(changed.count(), 1);
			QCOMPARE(changed.first().first().toString(), alpha());
			QCOMPARE(b->current(alpha()), two());
			QCOMPARE(button(alpha())->toolTip(), QStringLiteral("Alpha: Two"));
			button(alpha())->click();
			QCOMPARE(placed.last().first().value<ElementsLocation>().collectionPath(), two());
				//The other family is left as it was
			QCOMPARE(b->current(beta()), deep());
				//Out of the families: nothing kept
			PidFamilies::instance().remember(QStringLiteral("custom://pid/loose.elmt"));
			PidFamilies::instance().remember(QStringLiteral("common://10_electric/a/b.elmt"));
			QCOMPARE(changed.count(), 1);
		}

			/// Any placement counts: one from the collection, as a drop or the
			/// quick search places it, through the view of the editor
		void anyPlacementCounts()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			DiagramView *view = QetAppTest::view();
			QVERIFY(view);
			QVERIFY(view->startElementPlacement(ElementsLocation(top()), QPointF(0, 0)));
			QVERIFY(qobject_cast<DiagramEventAddElement *>(view->diagram()->eventInterface()));
			view->diagram()->clearEventInterface();
			QCOMPARE(PidFamilies::lastPlaced(beta()), top());
			QCOMPARE(buttons()->current(beta()), top());

				//And a button places through the view, as the collection does
			button(alpha())->click();
			QVERIFY(qobject_cast<DiagramEventAddElement *>(view->diagram()->eventInterface()));
			view->diagram()->clearEventInterface();
			QCOMPARE(PidFamilies::lastPlaced(alpha()), one());
		}

			/// The last symbol kept on the computer, gone from the collection:
			/// the first one again
		void aSymbolGoneGivesTheFirst()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			QSettings().setValue(QStringLiteral("pidfamilies/last"),
					     QVariantMap{{alpha(), alpha() + QStringLiteral("/gone.elmt")}});
			QCOMPARE(PidFamilies::lastPlaced(alpha()), alpha() + QStringLiteral("/gone.elmt"));
			QCOMPARE(buttons()->current(alpha()), one());
		}

			/// The arrow lists the folder as the panel shows it: its subfolders
			/// as submenus, then its symbols; a choice places it
		void theMenuListsTheFolder()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			PidFamilyButtons *b = buttons();
			QMenu *menu = b->filledMenu(beta());
			QVERIFY(menu);
			const QList<QAction *> actions = menu->actions();
			QCOMPARE(actions.size(), 2);
			QVERIFY(actions.at(0)->menu());
			QCOMPARE(actions.at(0)->text(), QStringLiteral("Sub"));
			QCOMPARE(actions.at(0)->menu()->actions().size(), 1);
			QCOMPARE(actions.at(0)->menu()->actions().first()->text(), QStringLiteral("Deep"));
			QCOMPARE(actions.at(1)->text(), QStringLiteral("Top"));
			QSignalSpy placed(b, &PidFamilyButtons::placeRequested);
			actions.at(1)->trigger();
			QCOMPARE(placed.count(), 1);
			QCOMPARE(placed.first().first().value<ElementsLocation>().collectionPath(), top());
				//Filled again each time: no double
			QCOMPARE(b->filledMenu(beta())->actions().size(), 2);
		}

			/// Step 9b-2c-bis: a hidden family has no button; the list is a
			/// setting of the computer, shown again once emptied
		void aHiddenFamilyHasNoButton()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			PidFamilyButtons *b = buttons();
			QSignalSpy changed(&PidFamilies::instance(), &PidFamilies::hiddenChanged);
			PidFamilies::instance().hide(alpha());
			QCOMPARE(changed.count(), 1);
			QVERIFY(PidFamilies::isHidden(alpha()));
			QCOMPARE(QSettings().value(QStringLiteral("pidfamilies/hidden")).toStringList(),
				 QStringList{alpha()});
			QCOMPARE(b->families(), QStringList{beta()});
			QVERIFY(!b->button(alpha()));
			QVERIFY(b->emptyButton()->isHidden());
				//Hidden twice: nothing changes
			PidFamilies::instance().hide(alpha());
			QCOMPARE(changed.count(), 1);
				//Still a family of the root: the window lists it
			QCOMPARE(PidFamilyButtons::familiesIn(
					 QetAppTest::editor()->findChild<ElementsCollectionWidget *>()->collectionModel(),
					 QStringLiteral("custom://pid")).size(), 2);
				//Its last symbol is still kept
			PidFamilies::instance().remember(two());
			QCOMPARE(PidFamilies::lastPlaced(alpha()), two());

			PidFamilies::instance().setHidden(QStringList());
			QCOMPARE(b->families(), (QStringList{alpha(), beta()}));
			QCOMPARE(b->current(alpha()), two());
			QVERIFY(!QSettings().contains(QStringLiteral("pidfamilies/hidden")));
		}

			/// The right-click of a button: hide it, or the window; that of
			/// the button without a family: the window only, once a family
			/// exists
		void theRightClickMenu()
		{
			PidFamilyButtons *b = buttons();
			QVERIFY(!b->contextMenu(QString()));
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			QCOMPARE(button(alpha())->contextMenuPolicy(), Qt::CustomContextMenu);

			std::unique_ptr<QMenu> menu(b->contextMenu(alpha()));
			QVERIFY(menu);
			const QList<QAction *> actions = menu->actions();
			QCOMPARE(actions.size(), 2);
			QCOMPARE(actions.at(0)->text(), QStringLiteral("Hide \"Alpha\""));
			QCOMPARE(actions.at(1)->text(), QStringLiteral("Families shown…"));
			actions.at(0)->trigger();
			QCOMPARE(b->families(), QStringList{beta()});

			PidFamilies::instance().hide(beta());
			QVERIFY(b->families().isEmpty());
			QVERIFY(!b->emptyButton()->isHidden());
			QVERIFY(b->emptyButton()->statusTip().contains(QStringLiteral("Every family button is hidden")));
			std::unique_ptr<QMenu> empty_menu(b->contextMenu(QString()));
			QVERIFY(empty_menu);
			QCOMPARE(empty_menu->actions().size(), 1);
			QCOMPARE(empty_menu->actions().first()->text(), QStringLiteral("Families shown…"));
		}

			/// The window: a check box per family, checked when shown;
			/// nothing changes before OK, nothing with Cancel; a family
			/// hidden out of the list stays hidden
		void theWindowChangesOnOk()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			const QString gone = QStringLiteral("custom://pid/99_gone");
			PidFamilies::instance().setHidden({beta(), gone});
			auto *model = QetAppTest::editor()->findChild<ElementsCollectionWidget *>()->collectionModel();

			PidShownFamiliesDialog dialog(PidFamilyButtons::familiesIn(model, PidFamilies::root()));
			QVERIFY(dialog.checkBox(alpha()));
			QCOMPARE(dialog.checkBox(alpha())->text(), QStringLiteral("Alpha"));
			QVERIFY(dialog.checkBox(alpha())->isChecked());
			QVERIFY(!dialog.checkBox(beta())->isChecked());
			QVERIFY(!dialog.checkBox(gone));
			QVERIFY(!dialog.checkBox(QStringLiteral("custom://pid/30_empty")));
				//Every box seen at once, the text not cut (essai du 10/12)
			auto *scroll = dialog.findChild<QScrollArea *>();
			QVERIFY(scroll);
			QVERIFY(scroll->minimumHeight() >= scroll->widget()->sizeHint().height());
			QVERIFY(dialog.minimumWidth() >= dialog.fontMetrics().averageCharWidth() * 50);
			dialog.checkBox(alpha())->setChecked(false);
			dialog.checkBox(beta())->setChecked(true);
			QCOMPARE(dialog.uncheckedFamilies(), QStringList{alpha()});
			QCOMPARE(buttons()->families(), QStringList{alpha()});
			dialog.accept();
			QCOMPARE(buttons()->families(), QStringList{beta()});
			QStringList hidden = PidFamilies::hidden();
			hidden.sort();
			QCOMPARE(hidden, (QStringList{alpha(), gone}));

			PidShownFamiliesDialog cancelled(PidFamilyButtons::familiesIn(model, PidFamilies::root()));
			cancelled.checkBox(beta())->setChecked(false);
			cancelled.reject();
			QCOMPARE(buttons()->families(), QStringList{beta()});
		}

			/// The window opens from the right-click of a button and from
			/// that of the folder chosen in the collection panel
		void theWindowOpens()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			QETDiagramEditor *editor = QetAppTest::editor();
			auto close_window = [editor]() {
				auto *dialog = editor->findChild<PidShownFamiliesDialog *>();
				if (!dialog)
					return false;
				const bool both = dialog->checkBox(alpha()) && dialog->checkBox(beta());
				delete dialog;
				return both;
			};

			std::unique_ptr<QMenu> menu(buttons()->contextMenu(alpha()));
			menu->actions().at(1)->trigger();
			QVERIFY(close_window());

			auto *panel = editor->findChild<ElementsCollectionWidget *>();
			QAction *shown = nullptr;
			for (QAction *action : panel->findChildren<QAction *>())
				if (action->text() == QStringLiteral("P&&ID toolbar: families shown…"))
					shown = action;
			QVERIFY(shown);
			shown->trigger();
			QVERIFY(close_window());
		}

			/// Another root: the buttons built again; none, and the button
			/// says it; an unknown folder is said
		void anotherRoot()
		{
			PidFamilyButtons *b = buttons();
			PidFamilies::instance().setRoot(beta());
			QCOMPARE(b->families(), QStringList{beta() + QStringLiteral("/sub")});
			QCOMPARE(b->current(beta() + QStringLiteral("/sub")), deep());

			PidFamilies::instance().setRoot(QStringLiteral("custom://nowhere"));
			QVERIFY(b->families().isEmpty());
			QVERIFY(!b->emptyButton()->isHidden());
				//The status tip: the tool tip is cut on several lines
			QVERIFY(b->emptyButton()->statusTip().contains(QStringLiteral("is not in the collections")));

			PidFamilies::instance().setRoot(QStringLiteral("custom://pid/30_empty"));
			QVERIFY(b->families().isEmpty());
			QVERIFY(b->emptyButton()->statusTip().contains(QStringLiteral("no subfolder holding a symbol")));

			PidFamilies::instance().setRoot(QString());
			QCOMPARE(QSettings().contains(QStringLiteral("pidfamilies/root")), false);
		}

			/// The collections read again: the buttons follow (a folder added)
		void aReadingAgainRebuilds()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			const QString base = QETApp::customElementsDir() + QStringLiteral("pid/");
			QDir().mkpath(base + QStringLiteral("40_gamma"));
			QFile::copy(base + QStringLiteral("10_alpha/a_one.elmt"), base + QStringLiteral("40_gamma/g.elmt"));
			auto *panel = QetAppTest::editor()->findChild<ElementsCollectionWidget *>();
			QSignalSpy loaded(panel, &ElementsCollectionWidget::collectionLoaded);
			panel->reload();
			QTRY_COMPARE_WITH_TIMEOUT(loaded.count(), 1, 120000);
			QCOMPARE(buttons()->families().size(), 3);
			QCOMPARE(buttons()->families().last(), QStringLiteral("custom://pid/40_gamma"));
		}

			/// On the "P&ID" toolbar by default, one of its widgets, with its
			/// icon size
		void onThePidToolbar()
		{
			QVERIFY(DiagramToolbarSettings::widgetIds().contains(QStringLiteral("widget:pid_families")));
			QVERIFY(DiagramToolbarSettings::widgetTitle(QStringLiteral("widget:pid_families"))
				!= QStringLiteral("widget:pid_families"));
			auto *toolbar = qobject_cast<QToolBar *>(buttons()->parentWidget());
			QVERIFY(toolbar);
			QCOMPARE(toolbar->objectName(), QStringLiteral("pid"));
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			QCOMPARE(button(alpha())->iconSize(), toolbar->iconSize());
			toolbar->setIconSize(QSize(40, 40));
			QCOMPARE(button(alpha())->iconSize(), QSize(40, 40));
		}

			/// Nothing of it in a project: the root and the last symbols are
			/// settings of the computer
		void nothingInTheProject()
		{
			PidFamilies::instance().setRoot(QStringLiteral("custom://pid"));
			PidFamilies::instance().remember(two());
			PidFamilies::instance().hide(beta());
			QCOMPARE(QSettings().value(QStringLiteral("pidfamilies/root")).toString(), QStringLiteral("custom://pid"));
			QCOMPARE(QSettings().value(QStringLiteral("pidfamilies/last")).toMap().value(alpha()).toString(), two());
			QETProject *project = QetAppTest::diagram()->project();
			const QString xml = project->toXml().toString();
			QVERIFY(!xml.contains(QStringLiteral("pidfamil")));
		}
};

QET_APP_TEST_MAIN_PREPARED(tst_pidfamilybuttons, tst_pidfamilybuttons::writeCollection)

#include "tst_pidfamilybuttons.moc"

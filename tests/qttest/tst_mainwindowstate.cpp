/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech. If not, see <http://www.gnu.org/licenses/>.
*/
#include "utils/mainwindowstate.h"

#include <QDockWidget>
#include <QMainWindow>
#include <QTest>

/**
	Under Wayland a maximized main window is first mapped at a small size
	and grown a moment later. Its docks, restored into the small window,
	must get back their saved width once the window has grown.
*/
class tst_mainwindowstate : public QObject
{
	Q_OBJECT

		//A main window with a central widget at least 500 wide and one left dock
	static QMainWindow *newWindow()
	{
		auto window = new QMainWindow;
		auto central = new QWidget;
		central->setMinimumWidth(500);
		window->setCentralWidget(central);
		auto dock = new QDockWidget(QStringLiteral("Projects"));
		dock->setObjectName(QStringLiteral("projects"));
		dock->setWidget(new QWidget);
		window->addDockWidget(Qt::LeftDockWidgetArea, dock);
		return window;
	}

	static QDockWidget *dockOf(QMainWindow *window)
	{
		return window->findChild<QDockWidget *>(QStringLiteral("projects"));
	}

		//The state of a large window whose dock is 400 wide
	static QByteArray savedState()
	{
		QScopedPointer<QMainWindow> window(newWindow());
		window->resize(1600, 1000);
		window->show();
		if (!QTest::qWaitForWindowExposed(window.data()))
			return {};
		window->resizeDocks({dockOf(window.data())}, {400}, Qt::Horizontal);
		QCoreApplication::processEvents();
		return window->saveState();
	}

		//A shown small window, flagged maximized as the window system
		//does before growing it
	static QMainWindow *smallMaximizedWindow()
	{
		QMainWindow *window = newWindow();
		window->resize(746, 480);
		window->show();
		if (!QTest::qWaitForWindowExposed(window))
			return window;
		window->overrideWindowState(Qt::WindowMaximized);
		return window;
	}

	private slots:
		void theDockGetsItsWidthBackWhenTheWindowGrows()
		{
			const QByteArray state = savedState();
			QVERIFY(!state.isEmpty());

			QScopedPointer<QMainWindow> window(smallMaximizedWindow());
			QVERIFY(window->isMaximized());
			QVERIFY(MainWindowState::restore(window.data(), state));
			QVERIFY(dockOf(window.data())->width() < 400);

			window->resize(1600, 1000);
			QTRY_COMPARE(dockOf(window.data())->width(), 400);
		}

			//Once the window has kept its size for 5 s, the layout belongs to
			//the user
		void aLateGrowthIsLeftAlone()
		{
			const QByteArray state = savedState();
			QScopedPointer<QMainWindow> window(smallMaximizedWindow());
			QVERIFY(MainWindowState::restore(window.data(), state));
			const int squeezed = dockOf(window.data())->width();
			QTest::qWait(5300);
			window->resize(1600, 1000);
			QTest::qWait(50);
			QCOMPARE(dockOf(window.data())->width(), squeezed);
		}

			//What happens without MainWindowState
		void aPlainRestoreLeavesTheDockSqueezed()
		{
			const QByteArray state = savedState();
			QScopedPointer<QMainWindow> window(smallMaximizedWindow());
			QVERIFY(window->restoreState(state));
			window->resize(1600, 1000);
			QTest::qWait(50);
			QVERIFY(dockOf(window.data())->width() < 400);
		}

			//A window that is not maximized has its final size: the dock the
			//user resizes stays as the user leaves it
		void aWindowNotMaximizedIsLeftAlone()
		{
			const QByteArray state = savedState();
			QScopedPointer<QMainWindow> window(newWindow());
			window->resize(1200, 800);
			window->show();
			QVERIFY(QTest::qWaitForWindowExposed(window.data()));
			QVERIFY(MainWindowState::restore(window.data(), state));
			QCOMPARE(dockOf(window.data())->width(), 400);

			window->resizeDocks({dockOf(window.data())}, {250}, Qt::Horizontal);
			window->resize(1600, 1000);
			QTest::qWait(50);
			QCOMPARE(dockOf(window.data())->width(), 250);
		}

		void aStateThatCannotBeReadIsRefused()
		{
			QScopedPointer<QMainWindow> window(smallMaximizedWindow());
			QVERIFY(!MainWindowState::restore(window.data(), QByteArray("not a state")));
		}
};

QTEST_MAIN(tst_mainwindowstate)
#include "tst_mainwindowstate.moc"

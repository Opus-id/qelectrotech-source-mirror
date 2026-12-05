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
#include "qetapptest.h"

#include <QDockWidget>
#include <QMdiArea>
#include <QScrollBar>

/**
	A resize of the view (a dock widened or narrowed beside it) keeps the
	top left corner of the drawing where it is: anchored under the mouse,
	the view moved the drawing, by half the change with the pointer out of
	the view, more after a scroll or a zoom.
*/
class tst_diagramviewresize : public QObject
{
	Q_OBJECT

		//The point of the folio at the top left corner of @p view
	static QPointF topLeft(const DiagramView &view)
	{
		return view.mapToScene(QPoint(0, 0));
	}

	private slots:
		void theTopLeftCornerStaysWhenADockIsWidened()
		{
			QETDiagramEditor *editor = QetAppTest::editor();
			DiagramView *view = QetAppTest::view();
			QVERIFY(editor && view);
			editor->showNormal();
			editor->resize(1600, 1000);
			QVERIFY(QTest::qWaitForWindowExposed(editor));
				//Folios in tabs: the view takes the room the docks leave
			QMdiArea *area = editor->findChild<QMdiArea *>();
			QVERIFY(area);
			area->setViewMode(QMdiArea::TabbedView);
			QCoreApplication::processEvents();
				//A dock beside the folio
			QDockWidget *dock = nullptr;
			for (QDockWidget *any : editor->findChildren<QDockWidget *>()) {
				if (any->isVisible() && !any->isFloating()
					&& (editor->dockWidgetArea(any) == Qt::LeftDockWidgetArea
						|| editor->dockWidgetArea(any) == Qt::RightDockWidgetArea)) {
					dock = any;
					break;
				}
			}
			QVERIFY(dock);
				//Zoomed in, scrolled to the middle of the folio
			view->setTransform(QTransform::fromScale(4, 4));
			QCoreApplication::processEvents();
			QScrollBar *across = view->horizontalScrollBar();
			QScrollBar *down = view->verticalScrollBar();
			QVERIFY(across->maximum() > 0 && down->maximum() > 0);
			across->setValue(across->maximum() / 2);
			down->setValue(down->maximum() / 2);
			QCoreApplication::processEvents();
			const QPointF before = topLeft(*view);
			const int width = view->width();

				//The dock widened, as by a long label shown in it
			editor->resizeDocks({dock}, {dock->width() + 150}, Qt::Horizontal);
			QTRY_VERIFY2(view->width() < width,
						 qPrintable(QStringLiteral("view %1 wide, dock %2 (%3)").arg(view->width())
									.arg(dock->width()).arg(dock->objectName())));
			QVERIFY2(QLineF(topLeft(*view), before).length() < 1,
					 qPrintable(QStringLiteral("(%1, %2) became (%3, %4)")
								.arg(before.x()).arg(before.y())
								.arg(topLeft(*view).x()).arg(topLeft(*view).y())));

				//Narrowed again
			const int narrow = view->width();
			editor->resizeDocks({dock}, {dock->width() - 150}, Qt::Horizontal);
			QTRY_VERIFY(view->width() > narrow);
			QVERIFY(QLineF(topLeft(*view), before).length() < 1);
		}
};

QET_APP_TEST_MAIN(tst_diagramviewresize)
#include "tst_diagramviewresize.moc"

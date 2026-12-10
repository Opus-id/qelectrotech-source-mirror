// SPDX-License-Identifier: GPL-2.0-or-later
#include "qetapptest.h"

#include "configdialog.h"
#include "ui/configpage/configpage.h"

#include <QComboBox>
#include <QIcon>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

// The wheel over a field of a settings page which is not being edited
// scrolls the page, rather than changing the value under the mouse while
// the page scrolls past it -- the rule of the selection properties dock.
// A click in the field gives it the focus: the wheel then changes it.
// For every page of both windows, "Configure QElectroTech" and the
// properties of a project (ConfigDialog::eventFilter()).

namespace {

	/// A page of a settings window, taller than any screen when @p tall
	class Page : public ConfigPage
	{
		public:
			explicit Page(bool tall) : ConfigPage(nullptr)
			{
				auto *layout = new QVBoxLayout(this);
				spin = new QSpinBox(this);
				spin->setRange(0, 100);
				spin->setValue(50);
				layout->addWidget(spin);
				table = new QTableWidget(40, 1, this);
				table->setMinimumHeight(120);
				table->setMaximumHeight(120);
				list = new QComboBox(table);
				list->addItems({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});
				list->setCurrentIndex(1);
				table->setCellWidget(0, 0, list);
				layout->addWidget(table);
				if (tall) {
					layout->addSpacing(3000);
				}
				layout->addStretch();
			}
			void applyConf() override {}
			QString title() const override { return QStringLiteral("Page"); }
			QIcon icon() const override { return QIcon(); }

			QSpinBox *spin = nullptr;
			QTableWidget *table = nullptr;
			QComboBox *list = nullptr;
	};

	/// The scroll bar of the page @p page, given to it by the window
	QScrollBar *barOf(Page *page)
	{
		for (QWidget *w = page->parentWidget(); w; w = w->parentWidget()) {
			if (auto *area = qobject_cast<QScrollArea *>(w)) {
				return area->verticalScrollBar();
			}
		}
		return nullptr;
	}

	/// The wheel turned one notch down over @p field
	void wheelDown(QWidget *field)
	{
		const QPointF at(field->rect().center());
		QWheelEvent event(at, field->mapToGlobal(at), QPoint(), QPoint(0, -120),
						  Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
		QApplication::sendEvent(field, &event);
	}
}

class tst_configdialogwheel : public QObject
{
	Q_OBJECT

	private slots:
			// The wheel over a field no longer gives it the focus
		void theWheelGivesNoFocus()
		{
			ConfigDialog dialog;
			auto *page = new Page(true);
			dialog.addPage(page);
			dialog.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dialog));
			QCOMPARE(page->spin->focusPolicy(), Qt::StrongFocus);
			QCOMPARE(page->list->focusPolicy(), Qt::StrongFocus);
		}

			// Over a field not being edited, the wheel scrolls the page
		void overAFieldThePageScrolls()
		{
			ConfigDialog dialog;
			dialog.resize(600, 400);
			auto *page = new Page(true);
			dialog.addPage(page);
			dialog.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dialog));
			QScrollBar *bar = barOf(page);
			QVERIFY(bar);
			QVERIFY(bar->maximum() > 0);
			QCOMPARE(bar->value(), 0);
			QVERIFY(!page->spin->hasFocus());

			wheelDown(page->spin);
			QCOMPARE(page->spin->value(), 50);
			QVERIFY(bar->value() > 0);
		}

			// A click in the field: the wheel changes its value
		void aFieldBeingEditedTakesTheWheel()
		{
			ConfigDialog dialog;
			dialog.resize(600, 400);
			auto *page = new Page(true);
			dialog.addPage(page);
			dialog.show();
			dialog.activateWindow();
			QVERIFY(QTest::qWaitForWindowActive(&dialog));
			page->spin->setFocus(Qt::MouseFocusReason);
			QTRY_VERIFY(page->spin->hasFocus());
			QScrollBar *bar = barOf(page);
			QVERIFY(bar);

			wheelDown(page->spin);
			QCOMPARE(page->spin->value(), 49);
			QCOMPARE(bar->value(), 0);
		}

			// A list in a table which scrolls: the table scrolls, not the
			// list, nor the page
		void inATableTheTableScrolls()
		{
			ConfigDialog dialog;
			dialog.resize(600, 400);
			auto *page = new Page(true);
			dialog.addPage(page);
			dialog.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dialog));
			QScrollBar *table_bar = page->table->verticalScrollBar();
			QVERIFY(table_bar->maximum() > 0);

			wheelDown(page->list);
			QCOMPARE(page->list->currentIndex(), 1);
			QVERIFY(table_bar->value() > 0);
			QCOMPARE(barOf(page)->value(), 0);
		}

			// A page which does not scroll: the wheel changes nothing
		void onAShortPageNothingChanges()
		{
			ConfigDialog dialog;
			dialog.resize(600, 900);
			auto *page = new Page(false);
			page->table->setRowCount(1);
			dialog.addPage(page);
			dialog.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dialog));
			QScrollBar *bar = barOf(page);
			QVERIFY(bar);
			QCOMPARE(bar->maximum(), 0);

			wheelDown(page->spin);
			wheelDown(page->list);
			QCOMPARE(page->spin->value(), 50);
			QCOMPARE(page->list->currentIndex(), 1);
		}

			// A field of another window is not concerned
		void anotherWindowIsNotConcerned()
		{
			ConfigDialog dialog;
			dialog.addPage(new Page(true));
			dialog.show();
			QVERIFY(QTest::qWaitForWindowExposed(&dialog));
			QSpinBox other;
			other.setRange(0, 100);
			other.setValue(50);
			other.show();
			QVERIFY(QTest::qWaitForWindowExposed(&other));
			QCOMPARE(other.focusPolicy(), Qt::WheelFocus);
			wheelDown(&other);
			QCOMPARE(other.value(), 49);
		}
};

QET_APP_TEST_MAIN(tst_configdialogwheel)
#include "tst_configdialogwheel.moc"

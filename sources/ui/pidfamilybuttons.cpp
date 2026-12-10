/*
	Copyright 2006-2026 The QElectroTech Team
	This file is part of QElectroTech.

	QElectroTech is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 2 of the License, or
	(at your option) any later version.

	QElectroTech is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.

	You should have received a copy of the GNU General Public License
	along with QElectroTech.  If not, see <http://www.gnu.org/licenses/>.
*/
#include "pidfamilybuttons.h"

#include "../ElementsCollection/elementcollectionitem.h"
#include "../ElementsCollection/elementscollectionmodel.h"
#include "../ElementsCollection/elementscollectionwidget.h"
#include "../pidfamilies.h"
#include "../pidtooltip.h"
#include "../qetpalette.h"

#include <QBoxLayout>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QToolBar>
#include <QToolButton>

namespace {
		/// A macro is placed otherwise: the buttons list symbols only
	bool isSymbol(ElementCollectionItem *item)
	{
		return item && item->isElement()
			&& !item->collectionPath().endsWith(QLatin1String(".qetmak"));
	}

		/// The first symbol of @p folder in @p m, at any depth, in the order
		/// of the collection panel (its subfolders before its symbols, each
		/// by name); empty for none
	QString firstSymbolIn(ElementsCollectionModel *m, const QModelIndex &folder)
	{
		if (!m || !folder.isValid())
			return QString();
		for (int row = 0 ; row < m->rowCount(folder) ; ++row)
		{
			const QModelIndex child = m->index(row, 0, folder);
			auto *item = static_cast<ElementCollectionItem *>(m->itemFromIndex(child));
			if (!item)
				continue;
			if (item->isDir()) {
				const QString found = firstSymbolIn(m, child);
				if (!found.isEmpty())
					return found;
			} else if (isSymbol(item)) {
				return item->collectionPath();
			}
		}
		return QString();
	}
}

PidFamilyButtons::PidFamilyButtons(ElementsCollectionWidget *source, QWidget *parent) :
	QWidget(parent),
	m_source(source)
{
	m_layout = new QBoxLayout(QBoxLayout::LeftToRight, this);
	m_layout->setContentsMargins(0, 0, 0, 0);
	m_layout->setSpacing(0);

	m_empty = new QToolButton(this);
	m_empty->setText(tr("Families"));
	m_empty->setAutoRaise(true);
	m_empty->setToolButtonStyle(Qt::ToolButtonTextOnly);
	m_empty->setFocusPolicy(Qt::NoFocus);
	m_empty->setContextMenuPolicy(Qt::CustomContextMenu);
	m_layout->addWidget(m_empty);
	connect(m_empty, &QToolButton::clicked, this, [this]() {
		emit said(m_empty->statusTip());
	});
	connect(m_empty, &QToolButton::customContextMenuRequested, this, [this](const QPoint &pos) {
		popContextMenu(m_empty, QString(), pos);
	});

	if (m_source) {
		connect(m_source, &ElementsCollectionWidget::collectionLoaded,
			this, &PidFamilyButtons::rebuild);
	}
	PidFamilies &families = PidFamilies::instance();
	connect(&families, &PidFamilies::rootChanged, this, &PidFamilyButtons::rebuild);
	connect(&families, &PidFamilies::lastPlacedChanged, this, &PidFamilyButtons::updateButton);
	connect(&families, &PidFamilies::hiddenChanged, this, &PidFamilyButtons::rebuild);

	rebuild();
}

QList<PidFamilyButtons::Family> PidFamilyButtons::familiesIn(ElementsCollectionModel *model,
							     const QString &root)
{
	QList<Family> found;
	if (!model || root.isEmpty())
		return found;
	const QModelIndex folder = model->indexFromLocation(ElementsLocation(root));
	if (!folder.isValid())
		return found;
	for (int row = 0 ; row < model->rowCount(folder) ; ++row)
	{
		const QModelIndex child = model->index(row, 0, folder);
		auto *item = static_cast<ElementCollectionItem *>(model->itemFromIndex(child));
			//An empty folder has no button (decision of 08/12/2026)
		if (!item || !item->isDir() || firstSymbolIn(model, child).isEmpty())
			continue;
		found << Family(item->collectionPath(), item->localName());
	}
	return found;
}

QStringList PidFamilyButtons::families() const
{
	return m_families;
}

QToolButton *PidFamilyButtons::button(const QString &family) const
{
	return m_buttons.value(family);
}

ElementsCollectionModel *PidFamilyButtons::model() const
{
	return m_source ? m_source->collectionModel() : nullptr;
}

QModelIndex PidFamilyButtons::indexOf(const QString &path) const
{
	ElementsCollectionModel *m = model();
	if (!m || path.isEmpty())
		return QModelIndex();
	return m->indexFromLocation(ElementsLocation(path));
}

/**
	@brief PidFamilyButtons::firstSymbol
	@return the first symbol of @p folder, at any depth, in the order of the
	collection panel (its subfolders before its symbols, each by name);
	empty for none
*/
QString PidFamilyButtons::firstSymbol(const QModelIndex &folder) const
{
	return firstSymbolIn(model(), folder);
}

QString PidFamilyButtons::current(const QString &family) const
{
	const QString last = PidFamilies::lastPlaced(family);
	if (!last.isEmpty()
	    && PidFamilies::familyOf(last, PidFamilies::root()) == family
	    && indexOf(last).isValid()) {
		return last;
	}
	return firstSymbol(indexOf(family));
}

QIcon PidFamilyButtons::iconOf(const QModelIndex &index) const
{
	QIcon icon = qvariant_cast<QIcon>(index.data(Qt::DecorationRole));
		//The previews are drawn black: lightened on a dark palette, as the
		//buttons of the "Connections" toolbar
	if (icon.isNull() || !QET::Palette::isDark(palette()))
		return icon;
	QIcon adapted;
	QList<QSize> sizes = icon.availableSizes();
	if (sizes.isEmpty())
		sizes << QSize(32, 32);
	for (const QSize &size : sizes)
		adapted.addPixmap(QET::Palette::forPalette(icon.pixmap(size), palette()));
	return adapted.isNull() ? icon : adapted;
}

QString PidFamilyButtons::nameOf(const QModelIndex &index) const
{
	ElementsCollectionModel *m = model();
	auto *item = m ? static_cast<ElementCollectionItem *>(m->itemFromIndex(index)) : nullptr;
	return item ? item->localName() : QString();
}

/**
	@brief PidFamilyButtons::rebuild
	One button for each subfolder of the root which holds a symbol, but
	those hidden; the button without a family when there is none.
*/
void PidFamilyButtons::rebuild()
{
	for (QToolButton *button : std::as_const(m_buttons))
		button->deleteLater();
	m_buttons.clear();
	m_families.clear();
	m_hidden_count = 0;

	const QStringList hidden = PidFamilies::hidden();
	const QList<Family> all = familiesIn(model(), PidFamilies::root());
	for (const Family &f : all)
	{
		const QString family = f.first;
		if (hidden.contains(family)) {
			++m_hidden_count;
			continue;
		}
		auto *button = new QToolButton(this);
		button->setAutoRaise(true);
		button->setFocusPolicy(Qt::NoFocus);
		button->setPopupMode(QToolButton::MenuButtonPopup);
		button->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(button, &QToolButton::customContextMenuRequested, this,
			[this, button, family](const QPoint &pos) {
			popContextMenu(button, family, pos);
		});
		if (m_toolbar)
			button->setIconSize(m_toolbar->iconSize());
		auto *menu = new QMenu(button);
			//Filled when shown: the icons of a folder are drawn only for
			//whom opens it
		connect(menu, &QMenu::aboutToShow, this, [this, menu, family]() {
			fillMenu(menu, indexOf(family));
		});
		button->setMenu(menu);
		connect(button, &QToolButton::clicked, this, [this, family]() {
			const QString path = current(family);
			if (!path.isEmpty())
				emit placeRequested(ElementsLocation(path));
		});
		m_layout->addWidget(button);
		m_families << family;
		m_buttons.insert(family, button);
		updateButton(family);
	}
	m_empty->setVisible(m_families.isEmpty());
	updateEmpty();
}

/**
	@brief PidFamilyButtons::contextMenu
	The right-click of the button of @p family: hide it, or open the window
	"Families shown…" (decision of 10/12/2026); that of the button without
	a family (@p family empty) opens the window only, once a family exists
	@return the menu, owned by the caller; nullptr when it would be empty
*/
QMenu *PidFamilyButtons::contextMenu(const QString &family)
{
	if (familiesIn(model(), PidFamilies::root()).isEmpty())
		return nullptr;
	auto *menu = new QMenu(this);
	if (!family.isEmpty() && m_buttons.contains(family))
	{
		const QString name = nameOf(indexOf(family));
		QAction *hide = menu->addAction(tr("Hide \"%1\"", "family button").arg(name));
		hide->setStatusTip(tr("This button leaves the \"P&ID\" toolbar; \"Families shown…\" "
				      "brings it back"));
		connect(hide, &QAction::triggered, this, [family]() {
			PidFamilies::instance().hide(family);
		});
	}
	QAction *shown = menu->addAction(tr("Families shown…"));
	shown->setStatusTip(tr("Choose which folders of the family buttons have their button"));
	connect(shown, &QAction::triggered, this, [this]() {
			//The main window, the toolbar floating too
		QWidget *top = this;
		while (top->parentWidget())
			top = top->parentWidget();
		PidShownFamiliesDialog::openFor(model(), top);
	});
	return menu;
}

void PidFamilyButtons::popContextMenu(QToolButton *button, const QString &family, const QPoint &pos)
{
	QMenu *menu = contextMenu(family);
	if (!menu)
		return;
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->popup(button->mapToGlobal(pos));
}

/**
	@brief PidFamilyButtons::updateButton
	Show on the button of @p family the symbol a click places
*/
void PidFamilyButtons::updateButton(const QString &family)
{
	QToolButton *button = m_buttons.value(family);
	if (!button)
		return;
	const QModelIndex symbol = indexOf(current(family));
	const QString folder = nameOf(indexOf(family));
	const QString name = nameOf(symbol);
	button->setIcon(iconOf(symbol));
	button->setText(folder);
	button->setToolTip(PidToolTip::wrapped(tr("%1: %2", "family button: folder, symbol").arg(folder, name)));
	button->setStatusTip(tr("%1: a click places \"%2\", the arrow beside it lists the symbols of the folder.")
			     .arg(folder, name));
}

/**
	@brief PidFamilyButtons::updateEmpty
	What the button without a family says: how to choose the root, or why
	it gives none
*/
void PidFamilyButtons::updateEmpty()
{
	const QString root = PidFamilies::root();
	QString tip;
	if (root.isEmpty()) {
		tip = tr("No folder is chosen for the family buttons. Right-click a folder of the "
			 "collection panel, then choose \"P&ID toolbar buttons: this folder\": each of "
			 "its subfolders gets a button.");
	} else if (!model()) {
		tip = tr("The collections are being read: the family buttons come next.");
	} else if (!indexOf(root).isValid()) {
		tip = tr("The folder of the family buttons, %1, is not in the collections. Right-click "
			 "another folder of the collection panel to choose it.").arg(root);
	} else if (m_hidden_count > 0) {
		tip = tr("Every family button is hidden. Right-click this button, then choose "
			 "\"Families shown…\" to show them again.");
	} else {
		tip = tr("The folder of the family buttons, %1, has no subfolder holding a symbol.").arg(root);
	}
	m_empty->setToolTip(PidToolTip::wrapped(tip));
	m_empty->setStatusTip(tip);
}

/**
	@brief PidFamilyButtons::fillMenu
	@p menu filled with what @p folder holds, as the collection panel shows
	it: its subfolders which hold a symbol as submenus, then its symbols
*/
void PidFamilyButtons::fillMenu(QMenu *menu, const QModelIndex &folder)
{
	menu->clear();
	ElementsCollectionModel *m = model();
	if (!m || !folder.isValid())
		return;
	for (int row = 0 ; row < m->rowCount(folder) ; ++row)
	{
		const QModelIndex child = m->index(row, 0, folder);
		auto *item = static_cast<ElementCollectionItem *>(m->itemFromIndex(child));
		if (!item)
			continue;
		if (item->isDir()) {
			if (firstSymbol(child).isEmpty())
				continue;
			QMenu *submenu = menu->addMenu(iconOf(child), item->localName());
			fillMenu(submenu, child);
		} else if (isSymbol(item)) {
			const QString path = item->collectionPath();
			QAction *action = menu->addAction(iconOf(child), item->localName());
			action->setData(path);
			connect(action, &QAction::triggered, this, [this, path]() {
				emit placeRequested(ElementsLocation(path));
			});
		}
	}
}

QMenu *PidFamilyButtons::filledMenu(const QString &family)
{
	QToolButton *b = m_buttons.value(family);
	if (!b || !b->menu())
		return nullptr;
	fillMenu(b->menu(), indexOf(family));
	return b->menu();
}

/**
	@brief PidFamilyButtons::event
	On a toolbar, the buttons take its icon size and run along it
*/
bool PidFamilyButtons::event(QEvent *event)
{
	const bool done = QWidget::event(event);
	if (event->type() == QEvent::ParentChange)
		followToolBar();
	else if (event->type() == QEvent::PaletteChange)
		for (const QString &family : std::as_const(m_families))
			updateButton(family);
	return done;
}

void PidFamilyButtons::followToolBar()
{
	QToolBar *toolbar = nullptr;
	for (QWidget *w = parentWidget() ; w && !toolbar ; w = w->parentWidget())
		toolbar = qobject_cast<QToolBar *>(w);
	if (toolbar == m_toolbar)
		return;
	if (m_toolbar)
		disconnect(m_toolbar, nullptr, this, nullptr);
	m_toolbar = toolbar;
	if (!m_toolbar)
		return;

	auto icon_size = [this](const QSize &size) {
		for (QToolButton *button : std::as_const(m_buttons))
			button->setIconSize(size);
	};
	auto orientation = [this](Qt::Orientation o) {
		m_layout->setDirection(o == Qt::Vertical ? QBoxLayout::TopToBottom
							 : QBoxLayout::LeftToRight);
	};
	connect(m_toolbar, &QToolBar::iconSizeChanged, this, icon_size);
	connect(m_toolbar, &QToolBar::orientationChanged, this, orientation);
	icon_size(m_toolbar->iconSize());
	orientation(m_toolbar->orientation());
}

PidShownFamiliesDialog::PidShownFamiliesDialog(const QList<PidFamilyButtons::Family> &families,
					       QWidget *parent) :
	QDialog(parent),
	m_families(families)
{
	setWindowTitle(tr("Families shown"));
	auto *layout = new QVBoxLayout(this);

	auto *label = new QLabel(families.isEmpty()
		? tr("The folder of the family buttons has no subfolder holding a symbol.")
		: tr("Each folder checked has its button on the \"P&ID\" toolbar. A folder added "
		     "to the collection later is shown."), this);
	label->setWordWrap(true);
	layout->addWidget(label);

	auto *boxes = new QWidget(this);
	auto *boxes_layout = new QVBoxLayout(boxes);
	const QStringList hidden = PidFamilies::hidden();
	for (const PidFamilyButtons::Family &family : families)
	{
		auto *box = new QCheckBox(family.second, boxes);
		box->setChecked(!hidden.contains(family.first));
		boxes_layout->addWidget(box);
		m_boxes.insert(family.first, box);
	}
	boxes_layout->addStretch();
	auto *scroll = new QScrollArea(this);
	scroll->setWidget(boxes);
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		//Every box seen at once, up to about twenty; the text on a few
		//lines, not cut
	const int line = fontMetrics().height();
	scroll->setMinimumHeight(qMin(boxes->sizeHint().height(), line * 30));
	layout->addWidget(scroll);
	setMinimumWidth(fontMetrics().averageCharWidth() * 55);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
	connect(buttons, &QDialogButtonBox::accepted, this, &PidShownFamiliesDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &PidShownFamiliesDialog::reject);
	layout->addWidget(buttons);
}

PidShownFamiliesDialog *PidShownFamiliesDialog::openFor(ElementsCollectionModel *model,
							QWidget *parent)
{
	auto *dialog = new PidShownFamiliesDialog(
		PidFamilyButtons::familiesIn(model, PidFamilies::root()), parent);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->open();
	return dialog;
}

QCheckBox *PidShownFamiliesDialog::checkBox(const QString &family) const
{
	return m_boxes.value(family);
}

QStringList PidShownFamiliesDialog::uncheckedFamilies() const
{
	QStringList unchecked;
	for (const PidFamilyButtons::Family &family : m_families)
		if (!m_boxes.value(family.first)->isChecked())
			unchecked << family.first;
	return unchecked;
}

/**
	@brief PidShownFamiliesDialog::accept
	The families of the list hidden as left unchecked; one hidden out of
	the list stays so
*/
void PidShownFamiliesDialog::accept()
{
	QStringList hidden;
	for (const QString &family : PidFamilies::hidden())
		if (!m_boxes.contains(family))
			hidden << family;
	hidden << uncheckedFamilies();
	PidFamilies::instance().setHidden(hidden);
	QDialog::accept();
}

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
#ifndef PIDFAMILYBUTTONS_H
#define PIDFAMILYBUTTONS_H

#include "../ElementsCollection/elementslocation.h"

#include <QHash>
#include <QModelIndex>
#include <QPointer>
#include <QWidget>

class ElementsCollectionModel;
class ElementsCollectionWidget;
class QBoxLayout;
class QMenu;
class QToolBar;
class QToolButton;

/**
	@brief The PidFamilyButtons class
	The family buttons of the "P&ID" toolbar (step 9b-2c of the P&ID fork),
	one toolbar widget ("widget:pid_families"): a button for each subfolder
	of the root chosen (PidFamilies::root()) which holds a symbol, at any
	depth, in the order of the collection panel (by name: the numbered
	folders). Only its icon shows, that of the symbol a click places: the
	one the family placed last, else its first symbol; its tool tip names
	the folder and the symbol. The arrow beside it lists the symbols of the
	folder, its subfolders as submenus (decisions of the user, 06 and
	08/12/2026).
	The folders are read from the model of the collection panel, never from
	a second model of the collections: the buttons are built again each
	time the panel has read the collections, and none before. With no root,
	or none found, one button says how to choose it.
*/
class PidFamilyButtons : public QWidget
{
		Q_OBJECT

	public:
		explicit PidFamilyButtons(ElementsCollectionWidget *source,
					  QWidget *parent = nullptr);

			/// The collection paths of the families shown, in their order
		QStringList families() const;
			/// The button of @p family; nullptr for none
		QToolButton *button(const QString &family) const;
			/// The button shown in place of the families when there is none
		QToolButton *emptyButton() const { return m_empty; }
			/// The symbol a click on the button of @p family places
		QString current(const QString &family) const;
			/// The list of the button of @p family filled, as its arrow
			/// shows it
		QMenu *filledMenu(const QString &family);

	public slots:
			/// The buttons built again from the collection panel
		void rebuild();

	signals:
			/// A symbol chosen: placed as one from the collection
		void placeRequested(const ElementsLocation &location);
			/// What the button without a family says when clicked
		void said(const QString &message);

	protected:
		bool event(QEvent *event) override;

	private:
		ElementsCollectionModel *model() const;
		QModelIndex indexOf(const QString &path) const;
		QString firstSymbol(const QModelIndex &folder) const;
		void fillMenu(QMenu *menu, const QModelIndex &folder);
		QIcon iconOf(const QModelIndex &index) const;
		QString nameOf(const QModelIndex &index) const;
		void updateButton(const QString &family);
		void updateEmpty();
		void followToolBar();

		QPointer<ElementsCollectionWidget> m_source;
		QBoxLayout *m_layout = nullptr;
		QToolButton *m_empty = nullptr;
		QStringList m_families;
		QHash<QString, QToolButton *> m_buttons;
		QPointer<QToolBar> m_toolbar;
};

#endif // PIDFAMILYBUTTONS_H

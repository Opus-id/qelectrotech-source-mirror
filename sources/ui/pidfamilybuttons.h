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

#include <QDialog>
#include <QHash>
#include <QModelIndex>
#include <QPair>
#include <QPointer>
#include <QWidget>

class ElementsCollectionModel;
class ElementsCollectionWidget;
class QBoxLayout;
class QCheckBox;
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
	Step 9b-2c-bis: a family may be hidden (PidFamilies::hidden()); the
	right-click of a button hides it or opens the window "Families
	shown…", which the right-click of the button without a family opens
	too when every family is hidden (decisions of 10/12/2026).
*/
class PidFamilyButtons : public QWidget
{
		Q_OBJECT

	public:
			/// A family: its collection path and the name of its folder
		using Family = QPair<QString, QString>;

		explicit PidFamilyButtons(ElementsCollectionWidget *source,
					  QWidget *parent = nullptr);

			/// The families of @p root in @p model, the subfolders which
			/// hold a symbol, in the order of the collection panel, hidden
			/// ones included
		static QList<Family> familiesIn(ElementsCollectionModel *model,
						const QString &root);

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
			/// The menu of a right-click on the button of @p family, on the
			/// button without a family for an empty one; the caller owns it
		QMenu *contextMenu(const QString &family);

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
		void popContextMenu(QToolButton *button, const QString &family, const QPoint &pos);

		QPointer<ElementsCollectionWidget> m_source;
		QBoxLayout *m_layout = nullptr;
		QToolButton *m_empty = nullptr;
		QStringList m_families;
		int m_hidden_count = 0;
		QHash<QString, QToolButton *> m_buttons;
		QPointer<QToolBar> m_toolbar;
};

/**
	@brief The PidShownFamiliesDialog class
	The window "Families shown…" of the family buttons (step 9b-2c-bis of
	the P&ID fork): a check box for each family of the root, checked when
	its button shows. Nothing changes before OK (decision of 10/12/2026);
	a family hidden out of the list, as a folder missing for a while,
	stays hidden.
*/
class PidShownFamiliesDialog : public QDialog
{
		Q_OBJECT

	public:
		PidShownFamiliesDialog(const QList<PidFamilyButtons::Family> &families,
				       QWidget *parent = nullptr);

			/// The window opened, not modal to the application, for the
			/// families of the root in @p model; it deletes itself once
			/// closed
		static PidShownFamiliesDialog *openFor(ElementsCollectionModel *model,
						       QWidget *parent);

			/// The check box of @p family; nullptr for none
		QCheckBox *checkBox(const QString &family) const;
			/// The families of the list left unchecked
		QStringList uncheckedFamilies() const;

	public slots:
		void accept() override;

	private:
		QList<PidFamilyButtons::Family> m_families;
		QHash<QString, QCheckBox *> m_boxes;
};

#endif // PIDFAMILYBUTTONS_H

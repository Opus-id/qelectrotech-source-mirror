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
#ifndef PIDFAMILIES_H
#define PIDFAMILIES_H

#include <QObject>
#include <QString>
#include <QStringList>

/**
	@brief The PidFamilies class
	What the family buttons of the "P&ID" toolbar keep (step 9b-2c of the
	P&ID fork): the root, a folder of a collection on disk whose subfolders
	are the families, one button each; and, for each family, the symbol
	placed last out of it, which its button places. Any placement counts:
	the button, the collection panel, a drop, the quick search. Both are
	kept on this computer (QSettings), as the symbols of the "Connections"
	toolbar (ConnectionSymbols), never in a project (decisions of the
	user, 06 and 08/12/2026). Paths are collection paths
	("custom://pid/10_valves/gate_valve.elmt").
	Step 9b-2c-bis: the families whose button is hidden, also kept on this
	computer (decision of 10/12/2026); a folder added later is shown.
*/
class PidFamilies : public QObject
{
		Q_OBJECT

	public:
			/// The one object which says when the setting changes
		static PidFamilies &instance();

			/// The collection path of the root ("custom://pid"); empty when
			/// none is chosen, which is the default
		static QString root();
			/// Choose @p path as the root; an empty one chooses none
		void setRoot(const QString &path);

			/// The family of the symbol @p element_path under @p root: the
			/// subfolder of the root it lies in, at any depth below it
			/// ("custom://pid/10_valves"); empty for a symbol out of the
			/// root, right in it, or without a root
		static QString familyOf(const QString &element_path, const QString &root);

			/// The symbol the family @p family placed last; empty if none
		static QString lastPlaced(const QString &family);
			/// Remember @p element_path as the symbol placed last by its
			/// family under the root; nothing for one of no family
		void remember(const QString &element_path);

			/// The families whose button is hidden, by collection path;
			/// none by default
		static QStringList hidden();
			/// Whether the button of @p family is hidden
		static bool isHidden(const QString &family);
			/// Hide the buttons of @p families, and only them
		void setHidden(const QStringList &families);
			/// Hide the button of @p family too
		void hide(const QString &family);

	signals:
		void rootChanged();
		void lastPlacedChanged(const QString &family);
		void hiddenChanged();

	private:
		PidFamilies() = default;
};

#endif // PIDFAMILIES_H

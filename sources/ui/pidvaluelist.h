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
#ifndef PIDVALUELIST_H
#define PIDVALUELIST_H

#include <QIcon>
#include <QList>
#include <QSet>
#include <QString>
#include <QVariant>

class QComboBox;

/**
	A list which edits one value of several P&ID items at once (step 5l-1e).
	It shows the value they share, among all in their order; when they
	differ, that they do, and offers the values they have first, a line,
	then the others.
*/
namespace PidValueList {

		/// A line of the list
	struct Entry
	{
		QString text;
		QVariant data;
		QIcon icon;
		QString tool_tip;
	};

		/// What a field says in grey when the items differ
	QString severalValues();

		/// Make @p list, in which one may type too, offer @p entries as
		/// fill() does, without any signal: its line on the one they share,
		/// on none when they differ. Its placeholder, its tool tip and
		/// whether it is enabled are left to the caller, who shows the text
		/// after.
	void offer(QComboBox *list, const QList<Entry> &entries, const QSet<int> &present, bool mixed);

		/// Fill @p list, without any signal, with @p entries, of which the
		/// items have those of index @p present; @p mixed: they differ, though
		/// one of their values only may be offered. @p tool_tip is that of the
		/// list closed, by default that of the value it shows.
	void fill(QComboBox *list, const QList<Entry> &entries, const QSet<int> &present, bool mixed,
			  const QString &tool_tip = QString());

} // namespace PidValueList

#endif // PIDVALUELIST_H

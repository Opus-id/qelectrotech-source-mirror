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
#include "pidvaluelist.h"

#include "elementoptionswidget.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QSignalBlocker>

QString PidValueList::severalValues()
{
	return QCoreApplication::translate("PidValueList", "(several values)");
}

void PidValueList::offer(QComboBox *list, const QList<Entry> &entries, const QSet<int> &present, bool mixed)
{
	const QSignalBlocker blocker(list);
	list->clear();
	const auto add = [list](const Entry &entry) {
		list->addItem(entry.icon, entry.text, entry.data);
		if (!entry.tool_tip.isEmpty()) {
			list->setItemData(list->count() - 1, entry.tool_tip, Qt::ToolTipRole);
		}
	};

	int current = -1;
	if (mixed)
	{
		for (int i = 0 ; i < entries.size() ; ++i) {
			if (present.contains(i)) add(entries.at(i));
		}
		if (!present.isEmpty() && present.size() < entries.size()) {
			list->insertSeparator(list->count());
		}
		for (int i = 0 ; i < entries.size() ; ++i) {
			if (!present.contains(i)) add(entries.at(i));
		}
	}
	else
	{
		for (int i = 0 ; i < entries.size() ; ++i) {
			add(entries.at(i));
			if (present.contains(i)) current = i;
		}
	}
	list->setCurrentIndex(current);
}

void PidValueList::fill(QComboBox *list, const QList<Entry> &entries, const QSet<int> &present, bool mixed,
						const QString &tool_tip)
{
	offer(list, entries, present, mixed);
	list->setPlaceholderText(mixed ? severalValues() : QString());
	const int current = list->currentIndex();

		//The list closed: what the value it shows means
	list->setToolTip(!tool_tip.isEmpty() ? tool_tip
					 : current >= 0 ? entries.at(current).tool_tip : QString());
		//Nothing to pick: one value only, the one they all have
	list->setEnabled(list->count() > (mixed ? 0 : 1));
	ElementOptionsWidget::fitPopup(list);
}

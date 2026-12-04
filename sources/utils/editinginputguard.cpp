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
#include "editinginputguard.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>

/**
	@brief EditingInputGuard::install
	See the declaration
*/
void EditingInputGuard::install(QAbstractItemView *view)
{
	if (view) {
		view->installEventFilter(new EditingInputGuard(view));
	}
}

EditingInputGuard::EditingInputGuard(QAbstractItemView *view) :
	QObject(view),
	m_view(view)
{}

/**
	@brief EditingInputGuard::eventFilter
	See the class
*/
bool EditingInputGuard::eventFilter(QObject *watched, QEvent *event)
{
	if (watched != m_view || event->type() != QEvent::InputMethod) {
		return QObject::eventFilter(watched, event);
	}
		//indexWidget() gives the editor open on a cell, as the widget set
		//in it: none on the current cell, the view opens one as usual
	QWidget *editor = m_view->indexWidget(m_view->currentIndex());
	if (!editor) {
		return QObject::eventFilter(watched, event);
	}
		//The editor of the cell has the focus, or is about to: it takes
		//the text; never the view, whose edit() would give it the focus
		//again
	QWidget *focus = QApplication::focusWidget();
	if (focus && (focus == editor || editor->isAncestorOf(focus))) {
		QCoreApplication::sendEvent(focus, event);
	}
	return true;
}

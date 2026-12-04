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
#ifndef EDITING_INPUT_GUARD_H
#define EDITING_INPUT_GUARD_H

#include <QObject>

class QAbstractItemView;

/**
	@brief The EditingInputGuard class
	Keeps a table from crashing QElectroTech under Wayland while one of its
	cells is edited.

	QAbstractItemView::inputMethodEvent() asks edit() for the current cell,
	and edit() of a cell whose editor is open gives that editor the focus
	again, whatever the trigger, as soon as the view has a persistent
	editor (a list set in a cell, QTableWidget::setCellWidget()). Under
	Wayland, the focus given makes the input method send an event to the
	view again: edit() again, and so on until the stack runs out (crash of
	04/12/2026, a double click on a width of the table of the kinds of
	line, every frame in Qt).

	While a cell of the view is edited, the guard takes such an event
	before the view: it goes to the widget which has the focus, the
	editor, which writes its text; none goes to the view. At rest, the
	view gets them as before.
*/
class EditingInputGuard : public QObject
{
	Q_OBJECT

	public:
			/// Guard @p view, for its life
		static void install(QAbstractItemView *view);

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		explicit EditingInputGuard(QAbstractItemView *view);
		QAbstractItemView *m_view;
};

#endif

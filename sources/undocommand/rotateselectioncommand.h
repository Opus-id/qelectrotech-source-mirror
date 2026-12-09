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
#ifndef ROTATESELECTIONCOMMAND_H
#define ROTATESELECTIONCOMMAND_H

#include <QUndoCommand>
#include <QPointer>
#include <QHash>
#include <QPointF>

class Diagram;
class ConductorTextItem;
class QPropertyUndoCommand;
class PidRunReattachCommand;
class QGraphicsItem;

/**
	@brief The RotateSelectionCommand class
	Rotate the selected items in the given diagram.
	With @p pid_upright, given by the editor's "Rotate" (step 9b-2f), each
	P&ID symbol turned in place lies or stands instead, its top up or on the
	left (PidOrientation::uprightTurn()); never when the selection turns as
	a group.
*/
class RotateSelectionCommand : public QUndoCommand
{
	public:
		RotateSelectionCommand(Diagram *diagram, qreal angle=90, QUndoCommand *parent=nullptr,
							   bool rotate_as_group=false, bool pid_upright=false);
		void undo() override;
		void redo() override;

		bool isValid();

	private:
		void addGroupPositionUndo(QGraphicsItem *item, const QPointF &pivot, qreal angle, const QPointF &anchor = QPointF());

		Diagram *m_diagram =nullptr;

		QList<QPointer<ConductorTextItem>> m_cond_text;
		QHash<ConductorTextItem *, bool> m_rotate_by_user;
		QList<QPropertyUndoCommand*> m_undo;
			/// The child moving the pipes of P&ID symbols (5l-1h), if any
		PidRunReattachCommand *m_reattach = nullptr;

};

#endif // ROTATESELECTIONCOMMAND_H

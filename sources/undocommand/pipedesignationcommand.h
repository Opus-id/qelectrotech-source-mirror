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
#ifndef PIPEDESIGNATIONCOMMAND_H
#define PIPEDESIGNATIONCOMMAND_H

#include <QPointF>
#include <QPointer>
#include <QUndoCommand>

class Conductor;

/**
	@brief The PipeDesignationCommand class
	Show the designation of a pipe where the user clicked, or take it away
	(step 10-h, E1, the tool "Designation", DiagramEventAddDesignation): the
	text of the pipe shown or not (ConductorProperties::m_show_text) and its
	place, in one undo step. Shown, it stands at the click
	(Conductor::placeDesignationAt()) and stays there; taken away, its place
	is forgotten, as if never moved. Undone, the text is shown or not as it
	was, where it was.
*/
class PipeDesignationCommand : public QUndoCommand
{
	public:
			/// Show the designation of @p pipe at @p scene_pos when @p show,
			/// else take it away
		PipeDesignationCommand(Conductor *pipe, bool show, const QPointF &scene_pos,
							   QUndoCommand *parent = nullptr);

		void undo() override;
		void redo() override;

	private:
		struct State
		{
			bool shown = false;
			QPointF pos;
			qreal rotation = 0;
			bool moved = false;
			bool rotated = false;
		};
		void setShown(bool shown);

		QPointer<Conductor> m_pipe;
		bool m_show = true;
		QPointF m_scene_pos;
		State m_before;
};

#endif // PIPEDESIGNATIONCOMMAND_H

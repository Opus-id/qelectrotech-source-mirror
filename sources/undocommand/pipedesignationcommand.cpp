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
#include "pipedesignationcommand.h"

#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/conductortextitem.h"

#include <QObject>

/**
	@brief PipeDesignationCommand::PipeDesignationCommand
	See the declaration
*/
PipeDesignationCommand::PipeDesignationCommand(Conductor *pipe, bool show,
											   const QPointF &scene_pos, QUndoCommand *parent) :
	QUndoCommand(parent),
	m_pipe(pipe),
	m_show(show),
	m_scene_pos(scene_pos)
{
	setText(show ? QObject::tr("Show the designation of a pipe", "undo caption")
				 : QObject::tr("Take away the designation of a pipe", "undo caption"));
	if (pipe && pipe->textItem()) {
		const ConductorTextItem *text = pipe->textItem();
		m_before.shown = pipe->properties().m_show_text;
		m_before.pos = text->pos();
		m_before.rotation = text->rotation();
		m_before.moved = text->wasMovedByUser();
		m_before.rotated = text->wasRotatedByUser();
	}
}

/**
	@brief PipeDesignationCommand::redo
*/
void PipeDesignationCommand::redo()
{
	if (!m_pipe || !m_pipe->textItem()) {
		return;
	}
	ConductorTextItem *text = m_pipe->textItem();
	if (m_show) {
		setShown(true);
		m_pipe->placeDesignationAt(m_scene_pos);
		return;
	}
		//Its place is forgotten: shown again, it would stand where the
		//pipe puts it
	text->forceRotateByUser(false);
	text->forceMovedByUser(false);
	setShown(false);
	m_pipe->calculateTextItemPosition();
	m_pipe->updateLeader();
}

/**
	@brief PipeDesignationCommand::undo
*/
void PipeDesignationCommand::undo()
{
	if (!m_pipe || !m_pipe->textItem()) {
		return;
	}
	ConductorTextItem *text = m_pipe->textItem();
	setShown(m_before.shown);
	text->forceRotateByUser(m_before.rotated);
	text->forceMovedByUser(m_before.moved);
	if (m_before.moved) {
		text->setRotation(m_before.rotation);
		text->setPos(m_before.pos);
	} else {
		m_pipe->calculateTextItemPosition();
	}
	m_pipe->storeLayout();
	m_pipe->updateLeader();
}

/**
	@brief PipeDesignationCommand::setShown
	The text of the pipe shown or not, nothing else of its properties
	changed
*/
void PipeDesignationCommand::setShown(bool shown)
{
	ConductorProperties properties = m_pipe->properties();
	if (properties.m_show_text == shown) {
		return;
	}
	properties.m_show_text = shown;
	m_pipe->setProperties(properties);
}

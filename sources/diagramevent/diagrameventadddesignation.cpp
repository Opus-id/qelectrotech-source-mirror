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
#include "diagrameventadddesignation.h"

#include "../diagram.h"
#include "../pidcodification.h"
#include "../pidlinedesignation.h"
#include "../pidtee.h"
#include "../qetapp.h"
#include "../qetdiagrameditor.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/conductortextitem.h"
#include "../qetproject.h"
#include "../undocommand/pipedesignationcommand.h"

#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QStatusBar>
#include <QTimer>
#include <QUndoStack>

/**
	@brief DiagramEventAddDesignation::DiagramEventAddDesignation
	@param diagram : the folio the designations are written on
*/
DiagramEventAddDesignation::DiagramEventAddDesignation(Diagram *diagram) :
	DiagramEventInterface(diagram)
{
		//Done here as well as in init(): Diagram::setEventInterface() calls
		//init() only when it replaces another tool.
	init();
		//The tool which ran before is destroyed after this constructor
		//returns, and clears the status bar: the hint waits for it.
	QTimer::singleShot(0, this, [this]() { showHint(); });
}

/**
	@brief DiagramEventAddDesignation::~DiagramEventAddDesignation
*/
DiagramEventAddDesignation::~DiagramEventAddDesignation()
{
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::DefaultContextMenu);
		}
	}
	clearHint();
}

/**
	@brief DiagramEventAddDesignation::init
	While the tool runs, the right button belongs to it alone.
*/
void DiagramEventAddDesignation::init()
{
	m_running = true;
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::NoContextMenu);
		}
	}
}

/**
	@brief DiagramEventAddDesignation::lineAt
	See the declaration
*/
Conductor *DiagramEventAddDesignation::lineAt(const Diagram *diagram, const QPointF &scene_pos)
{
	if (!diagram) {
		return nullptr;
	}
		//The designation clicked, even off its line (a leader line ties it)
	for (QGraphicsItem *item : diagram->items(scene_pos)) {
		auto *text = qgraphicsitem_cast<ConductorTextItem *>(item);
		if (text && text->isVisible() && text->parentConductor()) {
			return text->parentConductor();
		}
	}
	return PidTee::conductorAt(diagram, scene_pos);
}

/**
	@brief DiagramEventAddDesignation::clickAt
	See the declaration
*/
DiagramEventAddDesignation::Outcome DiagramEventAddDesignation::clickAt(
		Diagram *diagram, const QPointF &scene_pos, QString *message)
{
	auto say = [message](const QString &text) {
		if (message) {
			*message = text;
		}
	};
	say(QString());
	if (!diagram || diagram->isReadOnly() || !diagram->project()) {
		return Outcome::Nothing;
	}
	Conductor *line = lineAt(diagram, scene_pos);
	if (!line) {
		say(tr("No pipe here: click on a pipe.", "designation tool"));
		return Outcome::Nothing;
	}
	if (line->medium() != TerminalData::Pipe) {
		say(tr("A designation is written on a pipe only: not on a signal line nor on a wire.",
			   "designation tool"));
		return Outcome::Refused;
	}
	const PidCodification codification = diagram->project()->pidCodification();
	if (codification.tag_models.value(PidLineDesignation::modelKey()).trimmed().isEmpty()) {
		say(tr("The project has no model of designation: nothing is written. The model is a line "
			   "of the presentation of the project, as tag_model;line;{fluid} {size}.",
			   "designation tool"));
		return Outcome::Refused;
	}
	const bool shown = line->properties().m_show_text;
	diagram->undoStack().push(new PipeDesignationCommand(line, !shown, scene_pos));
	return shown ? Outcome::TakenAway : Outcome::Shown;
}

/**
	@brief DiagramEventAddDesignation::mousePressEvent
	@param event
*/
void DiagramEventAddDesignation::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	if (Q_UNLIKELY(!m_diagram || m_diagram->isReadOnly())) {
		return;
	}
		//Nothing is picked nor moved while the tool runs, whatever the button
	event->setAccepted(true);
	if (event->button() == Qt::RightButton) {
			//finish() destroys this tool: nothing after it
		m_running = false;
		emit finish();
		return;
	}
	if (event->button() != Qt::LeftButton) {
		return;
	}
	QString message;
	clickAt(m_diagram, event->scenePos(), &message);
	showHint(message);
}

/**
	@brief DiagramEventAddDesignation::mouseMoveEvent
	Nothing is dragged while the tool runs
*/
void DiagramEventAddDesignation::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddDesignation::mouseReleaseEvent
*/
void DiagramEventAddDesignation::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddDesignation::showHint
	@param message : shown instead of the usual hint when not empty
*/
void DiagramEventAddDesignation::showHint(const QString &message) const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst());
	if (!editor) {
		return;
	}
	editor->statusBar()->showMessage(
		message.isEmpty() ? tr("Click on a pipe: its designation is written there; click on a "
							   "designation: it is taken away; right click or Esc: quit the tool",
							   "designation tool")
						  : message);
}

/**
	@brief DiagramEventAddDesignation::clearHint
*/
void DiagramEventAddDesignation::clearHint() const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	if (auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst())) {
		editor->statusBar()->clearMessage();
	}
}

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
#include "diagrampropertieseditordockwidget.h"

#include <PropertiesEditor/propertieseditorwidget.h>
#include <diagram.h>
#include <factory/propertieseditorfactory.h>
#include <pidinterfaceprofile.h>
#include <qetproject.h>
#include <ui/pidnextpipewidget.h>
#include <ui/pidplacingwidget.h>

/**
	@brief DiagramPropertiesEditorDockWidget::DiagramPropertiesEditorDockWidget
	Constructor
	@param parent : parent widget
*/
DiagramPropertiesEditorDockWidget::DiagramPropertiesEditorDockWidget(QWidget *parent) :
	PropertiesEditorDockWidget(parent),
	m_diagram(nullptr),
	m_edited_qgi_type (-1)
{
		//P&ID fork (step 9b-2e): the next pipe shows by profile
	connect(&PidInterfaceProfile::instance(), &PidInterfaceProfile::changed,
			this, &DiagramPropertiesEditorDockWidget::selectionChanged);
}

/**
	@brief DiagramPropertiesEditorDockWidget::setDiagram
	Set the diagram to edit the selection.
	Connect the diagram signal selectionChanged() to this slot selectionChanged();
	If diagram = nullptr, we just disconnect all signal and remove editor.
	@param diagram
*/
void DiagramPropertiesEditorDockWidget::setDiagram(Diagram *diagram)
{
	if (m_diagram == diagram) return;

	if (m_diagram)
	{
		disconnect(m_diagram, &Diagram::selectionChanged, this, &DiagramPropertiesEditorDockWidget::selectionChanged);
		disconnect(m_diagram, &QObject::destroyed, this, &DiagramPropertiesEditorDockWidget::diagramWasDeleted);
		disconnect(m_diagram, &Diagram::eventInterfaceChanged, this, &DiagramPropertiesEditorDockWidget::selectionChanged);
	}

	if (diagram)
	{
		m_diagram = diagram;
		connect(m_diagram, &Diagram::selectionChanged, this, &DiagramPropertiesEditorDockWidget::selectionChanged, Qt::QueuedConnection);
		connect(m_diagram, &QObject::destroyed, this, &DiagramPropertiesEditorDockWidget::diagramWasDeleted);
			//P&ID fork (step 9b-2e): what a tool makes wins over the
			//selection while it runs. At once, not queued: a tool which
			//ends takes its preview away with it
		connect(m_diagram, &Diagram::eventInterfaceChanged, this, &DiagramPropertiesEditorDockWidget::selectionChanged);
		selectionChanged();
	}
	else
	{
		m_diagram = nullptr;
		m_edited_qgi_type = -1;
		clear();
	}
}

/**
	@brief DiagramPropertiesEditorDockWidget::selectionChanged
	The current selection of diagram was changed.
	We fill the dock with the appropriate ElementPropertiesWidget of the current selection.
*/
void DiagramPropertiesEditorDockWidget::selectionChanged()
{
	if (!m_diagram) {
		return;
	}
		//P&ID fork (step 9b-2e): the symbol being placed, whatever is
		//selected; never in the Electric profile
	if (Element *pending = PidPlacingWidget::wanted(m_diagram)) {
		showPlacing(pending);
		return;
	}
		//P&ID fork (step 9b-2e): the next pipe, while a tool draws pipes or
		//applies data, else while nothing is selected; never in the
		//Electric profile
	if (PidNextPipeWidget::isWanted(m_diagram)) {
		showNextPipe();
		return;
	}

	auto editor_ = PropertiesEditorFactory::propertiesEditor(
				m_diagram->selectedItems(),
				editors().count() ? editors().first() : nullptr,
				this);
	if (!editor_) {
		clear();
		return;
	}
	if (editors().count() &&
		editors().first() != editor_) {
		clear();
	}

	addEditor(editor_);
	for (PropertiesEditorWidget *pew : editors()) {
		pew->setLiveEdit(true);
	}
}

/**
	@brief DiagramPropertiesEditorDockWidget::diagramWasDeleted
	Remove current editor and set m_diagram to nullptr.
*/
void DiagramPropertiesEditorDockWidget::diagramWasDeleted()
{
	m_diagram = nullptr;
	m_edited_qgi_type = -1;
	clear();
}

/**
	@brief DiagramPropertiesEditorDockWidget::followShownDiagram
	See the declaration
*/
void DiagramPropertiesEditorDockWidget::followShownDiagram(Diagram *diagram)
{
	if (PidInterfaceProfile::current() != PidInterfaceProfile::Electric) {
		setDiagram(diagram);
	}
}

/**
	@brief DiagramPropertiesEditorDockWidget::showNextPipe
	See the declaration
*/
void DiagramPropertiesEditorDockWidget::showNextPipe()
{
	QETProject *project = m_diagram->project();
	if (!editors().isEmpty()) {
		if (auto *shown = qobject_cast<PidNextPipeWidget *>(editors().first())) {
			shown->setProject(project);
			return;
		}
		clear();
	}
	addEditor(new PidNextPipeWidget(project, this));
}

/**
	@brief DiagramPropertiesEditorDockWidget::showPlacing
	See the declaration
*/
void DiagramPropertiesEditorDockWidget::showPlacing(Element *pending)
{
	if (!editors().isEmpty()) {
		auto *shown = qobject_cast<PidPlacingWidget *>(editors().first());
		if (shown && shown->element() == pending) {
			return;
		}
		clear();
	}
	addEditor(new PidPlacingWidget(pending, this));
}

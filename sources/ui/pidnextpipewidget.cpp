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
#include "pidnextpipewidget.h"

#include "../diagram.h"
#include "../qetgraphicsitem/conductor.h"
#include "../diagramevent/diagrameventaddpipe.h"
#include "../diagramevent/diagrameventmatchapply.h"
#include "../pidcodification.h"
#include "../pidinterfaceprofile.h"
#include "../pidsection.h"
#include "../pidtooltip.h"
#include "pidenterkey.h"
#include "pidpipepreview.h"
#include "../qetproject.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLineEdit>

PidNextPipeWidget::PidNextPipeWidget(QETProject *project, QWidget *parent) :
	PropertiesEditorWidget(parent)
{
	setObjectName(QStringLiteral("pid_next_pipe_widget"));
	auto *layout = new QFormLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	QWidget *heading = PidSection::title(PidNextPipeLists::title(), this);
	heading->setToolTip(PidNextPipeLists::titleTip());
	layout->addRow(heading);
	m_preview = new PidPipePreview(this);
	m_preview->setToolTip(PidToolTip::wrapped(tr(
		"The next pipe as a new line is drawn, with its designation when the project has a model for it. "
		"A pipe drawn on a line which exists keeps the data of that line first.")));
	layout->addRow(m_preview);

		//The words and the order of the page of a pipe (PipePropertiesWidget),
		//not those of the toolbar, short of room: the list of the diameter
		//offers DN, the outside diameter being that of the material
	const QList<QPair<PidNextPipeLists::Field, QString>> rows {
		{PidNextPipeLists::Fluid, tr("Fluid:")},
		{PidNextPipeLists::PipingClass, tr("Piping class:")},
		{PidNextPipeLists::Material, tr("Material:")},
		{PidNextPipeLists::Nominal, tr("Diameter:")},
		{PidNextPipeLists::NominalPressure, tr("Nominal pressure:")},
		{PidNextPipeLists::LineKind, tr("Kind of line:")},
		{PidNextPipeLists::Unit, tr("Functional unit:")}};
	for (const auto &row : rows)
	{
		const PidNextPipeLists::Field field = row.first;
		auto *list = new QComboBox(this);
		list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		list->setMinimumContentsLength(8);
		if (field == PidNextPipeLists::NominalPressure) {
			list->setEditable(true);
			list->setInsertPolicy(QComboBox::NoInsert);
			list->lineEdit()->setPlaceholderText(tr("PN", "nominal pressure"));
			connect(list->lineEdit(), &QLineEdit::editingFinished, this,
					[this]() { picked(PidNextPipeLists::NominalPressure); });
		}
		connect(list, QOverload<int>::of(&QComboBox::activated), this,
				[this, field]() { picked(field); });
		if (field == PidNextPipeLists::Unit) {
				//The unit is that of the next symbol placed, not of a pipe:
				//under a title of its own
			QWidget *symbol_heading = PidSection::title(tr("Next symbol"), this);
			symbol_heading->setToolTip(PidToolTip::wrapped(PidNextPipeLists::whatItSets(field)));
			layout->addRow(symbol_heading);
		}
		layout->addRow(row.second, list);
		m_lists.insert(field, list);
	}

	connect(&PidNextPipe::instance(), &PidNextPipe::changed, this, [this](QETProject *changed) {
		if (changed == m_project) {
			fill();
		}
	});
	setProject(project);
	PidEnterKey::install(this);
}

/**
	@brief PidNextPipeWidget::isWanted
	See the declaration. Only the folio @p diagram is read.
*/
bool PidNextPipeWidget::isWanted(const Diagram *diagram)
{
	if (!diagram || !diagram->project()
		|| PidInterfaceProfile::current() == PidInterfaceProfile::Electric) {
		return false;
	}
	return lineToolRuns(diagram) || diagram->selectedItems().isEmpty();
}

/**
	@brief PidNextPipeWidget::lineToolRuns
	See the declaration
*/
bool PidNextPipeWidget::lineToolRuns(const Diagram *diagram)
{
	DiagramEventInterface *tool = diagram ? diagram->eventInterface() : nullptr;
	return tool && tool->isRunning()
			&& (qobject_cast<DiagramEventAddPipe *>(tool) || qobject_cast<DiagramEventMatchApply *>(tool));
}

void PidNextPipeWidget::setProject(QETProject *project)
{
	if (m_project) {
		disconnect(m_project, &QETProject::pidCodificationChanged, this, nullptr);
	}
	m_project = project;
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, &PidNextPipeWidget::fill);
	}
	fill();
}

QString PidNextPipeWidget::title() const
{
	return PidNextPipeLists::title();
}

/**
	@brief PidNextPipeWidget::fill
	The lists filled with the codes of the project, its setting chosen
*/
void PidNextPipeWidget::fill()
{
	m_filling = true;
	const PidCodification codes = m_project ? m_project->pidCodification() : PidCodification();
	const PidNextPipe::Setting setting = PidNextPipeLists::shown(PidNextPipe::of(m_project), codes);
	for (auto it = m_lists.cbegin() ; it != m_lists.cend() ; ++it)
	{
		QComboBox *list = it.value();
		list->blockSignals(true);
		PidNextPipeLists::fill(list, it.key(), codes, setting);
			//The material and the PN a class of the project gives: greyed
			//(step 9f-c)
		const bool by_class = !PidNextPipeLists::givenByClass(it.key(), codes, setting.piping_class).isEmpty();
		list->setEnabled(!m_project.isNull() && !by_class);
		list->setToolTip(PidNextPipeLists::tipOf(
			list, by_class ? PidNextPipeLists::givenByClassTip(codes, setting.piping_class)
						   : PidNextPipeLists::whatItSets(it.key())));
		list->blockSignals(false);
	}
	m_preview->setLook(PidPipePreview::ofNextPipe(m_project));
	m_filling = false;
}

/**
	@brief PidNextPipeWidget::picked
	The setting of the project with what was chosen in the list of @p field
*/
void PidNextPipeWidget::picked(PidNextPipeLists::Field field)
{
	if (m_filling || !m_project) {
		return;
	}
	QString note;
	PidNextPipe::set(m_project, PidNextPipeLists::picked(PidNextPipe::of(m_project), field,
														 PidNextPipeLists::codeOf(m_lists.value(field)),
														 m_project->pidCodification(), &note));
		//A DN taken away, said in the status bar
	PidNextPipe::say(m_project, note);
		//Shown again even when nothing changed: a code typed and cleared
	fill();
}

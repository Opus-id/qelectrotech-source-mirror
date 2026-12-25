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
#include "pidplacingwidget.h"

#include "../diagram.h"
#include "../pidinterfaceprofile.h"
#include "../pidsection.h"
#include "../pidtooltip.h"
#include "../qetgraphicsitem/element.h"
#include "abstractelementpropertieseditorwidget.h"
#include "elementnozzleswidget.h"
#include "elementoptionswidget.h"
#include "elementtagwidget.h"
#include "pidenterkey.h"

#include <QLayout>
#include <QVBoxLayout>

PidPlacingWidget::PidPlacingWidget(Element *pending, QWidget *parent) :
	PropertiesEditorWidget(parent),
	m_element(pending)
{
	setObjectName(QStringLiteral("pid_placing_widget"));
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	QWidget *heading = PidSection::title(
				tr("Symbol to place: %1").arg(pending ? pending->name() : QString()), this);
	heading->setToolTip(PidToolTip::wrapped(tr(
		"What every symbol placed from now on takes, until the tool ends (Escape, right click). "
		"The same symbol picked again starts from the defaults of the project.")));
	layout->addWidget(heading);
	if (!pending) {
		return;
	}

		//The sections of the P&ID tab of a placed symbol, in their order
	if (ElementOptionsWidget::hasOptions(pending)) {
		m_sections << new ElementOptionsWidget(pending, this);
	}
	if (ElementTagWidget::isWanted(pending)) {
		m_sections << new ElementTagWidget(pending, this);
	}
	if (ElementNozzlesWidget::hasNozzles(pending)) {
		m_sections << new ElementNozzlesWidget(pending, this);
	}
	for (AbstractElementPropertiesEditorWidget *section : std::as_const(m_sections))
	{
		layout->addWidget(PidSection::title(section->title(), this));
			//The margins of the panel only, as in the P&ID tab
		if (section->layout()) {
			section->layout()->setContentsMargins(0, 0, 0, 0);
		}
		layout->addWidget(section);
			//A field is applied when it is left
		section->setLiveEdit(true);
	}
	layout->addStretch();
	PidEnterKey::install(this);
}

/**
	@brief PidPlacingWidget::wanted
	See the declaration. Only the folio @p diagram is read.
*/
Element *PidPlacingWidget::wanted(const Diagram *diagram)
{
	if (!diagram || !diagram->project()
		|| PidInterfaceProfile::current() == PidInterfaceProfile::Electric) {
		return nullptr;
	}
	Element *pending = diagram->pendingElement();
	if (pending && (ElementOptionsWidget::hasOptions(pending) || ElementTagWidget::isWanted(pending)
					|| ElementNozzlesWidget::hasNozzles(pending))) {
		return pending;
	}
	return nullptr;
}

QString PidPlacingWidget::title() const
{
	return tr("Symbol to place");
}

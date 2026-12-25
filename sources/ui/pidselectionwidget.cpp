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
#include "pidselectionwidget.h"

#include "elementpropertieswidget.h"
#include "multielementinfowidget.h"
#include "pidenterkey.h"
#include "pidselectioncommentwidget.h"
#include "pidselectiondatawidget.h"
#include "pidselectionnozzleswidget.h"
#include "pidselectionoptionswidget.h"
#include "pidselectiontagwidget.h"

#include <diagram.h>
#include <pidsection.h>
#include <qetgraphicsitem/element.h>

#include <QLabel>
#include <QTabWidget>
#include <QUndoStack>
#include <QVBoxLayout>

#include <memory>

namespace {
	//The tab last picked in the selection properties panel, which builds a new
	//editor each time the selection goes to something else and back, as
	//ElementPropertiesWidget keeps its own; the P&ID tab until one is picked
int s_live_tab = 0;
}

/**
	@brief PidSelectionWidget::PidSelectionWidget
	@param elements : the selected elements
	@param other_items : how many other selected items are left alone
	@param parent
*/
PidSelectionWidget::PidSelectionWidget(const QList<Element *> &elements,
									   int other_items,
									   QWidget *parent) :
	PropertiesEditorWidget(parent)
{
	auto *layout = new QVBoxLayout(this);
	m_tab = new QTabWidget(this);
	layout->addWidget(m_tab);

		//No scroll area of its own: the dock of the selection properties
		//scrolls when the tab is higher than it
	m_pid_tab = new QWidget(m_tab);
	m_pid_tab->setObjectName(QStringLiteral("pid_tab"));
	auto *pid_layout = new QVBoxLayout(m_pid_tab);
	m_header = new QLabel(m_pid_tab);
	m_header->setObjectName(QStringLiteral("selection_header"));
	m_header->setWordWrap(true);
	pid_layout->addWidget(m_header);

		//In the order of the sections of one symbol; filled by setElements()
	m_options = new PidSelectionOptionsWidget(QList<Element *>(), m_pid_tab);
	m_options_section = addSection(m_options);
	m_tag = new PidSelectionTagWidget(QList<Element *>(), m_pid_tab);
	m_tag_section = addSection(m_tag);
	m_data = new PidSelectionDataWidget(QList<Element *>(), m_pid_tab);
	m_data_section = addSection(m_data);
	m_comment = new PidSelectionCommentWidget(QList<Element *>(), m_pid_tab);
	m_comment_section = addSection(m_comment);
	m_nozzles = new PidSelectionNozzlesWidget(QList<Element *>(), m_pid_tab);
	m_nozzles_section = addSection(m_nozzles);
	pid_layout->addStretch();
	PidEnterKey::install(m_pid_tab);

	m_information = new MultiElementInfoWidget(QList<Element *>(), 0, m_tab);

	m_tab->addTab(m_pid_tab, ElementPropertiesWidget::pidTabTitle());
	m_tab->addTab(m_information, tr("Information"));
	connect(m_tab, &QTabWidget::tabBarClicked, this, [this](int index) {
		if (m_live_edit && index >= 0) {
			s_live_tab = index;
		}
	});

	connect(m_options, &PidSelectionOptionsWidget::aboutToApply, this, &PidSelectionWidget::applyPending);
	connect(m_tag, &PidSelectionTagWidget::aboutToApply, this, &PidSelectionWidget::applyPending);
		//The information reads the elements again at once: a field of it left
		//alone gives back what it read, which would undo this change on its
		//next apply. Nothing of it is pending here: it was applied before
		//(applyPending(), apply()), or it applies itself (live edit).
	connect(m_tag, &PidSelectionTagWidget::applied, m_information, &MultiElementInfoWidget::updateUi);
	connect(m_options, &PidSelectionOptionsWidget::applied, m_information, &MultiElementInfoWidget::updateUi);
	connect(m_data, &PidSelectionDataWidget::applied, m_information, &MultiElementInfoWidget::updateUi);
	connect(m_comment, &PidSelectionCommentWidget::applied, m_information, &MultiElementInfoWidget::updateUi);
		//Another type or other options may have other data
	connect(m_data, &PidSelectionDataWidget::refreshed, this, [this]() {
		showSection(m_data_section, m_data->hasLines());
	});
	connect(m_comment, &PidSelectionCommentWidget::refreshed, this, [this]() {
		m_comment_section.title->findChild<QLabel *>(PidSection::titleName())->setText(m_comment->title());
		showSection(m_comment_section, m_comment->hasLines());
	});
	connect(m_nozzles, &PidSelectionNozzlesWidget::refreshed, this, [this]() {
		showSection(m_nozzles_section, m_nozzles->hasLines());
	});

	setElements(elements, other_items);
}

/**
	@brief PidSelectionWidget::elementsOf
	See the declaration
*/
QList<Element *> PidSelectionWidget::elementsOf(const QList<QGraphicsItem *> &items)
{
	QList<Element *> list;
	for (QGraphicsItem *item : items) {
		if (auto *element = qgraphicsitem_cast<Element *>(item)) {
			list << element;
		}
	}
	return list;
}

/**
	@brief PidSelectionWidget::isWanted
	See the declaration
*/
bool PidSelectionWidget::isWanted(const QList<Element *> &elements)
{
	return PidSelectionOptionsWidget::isWanted(elements)
			|| PidSelectionTagWidget::isWanted(elements)
			|| PidSelectionDataWidget::isWanted(elements)
			|| PidSelectionCommentWidget::isWanted(elements)
			|| PidSelectionNozzlesWidget::isWanted(elements);
}

/**
	@brief PidSelectionWidget::addSection
	Add @p widget at the end of the P&ID tab, under its title
	@return the section
*/
PidSelectionWidget::Section PidSelectionWidget::addSection(PropertiesEditorWidget *widget)
{
	Section section;
	section.widget = widget;
	section.title = PidSection::title(widget->title(), m_pid_tab);
	m_pid_tab->layout()->addWidget(section.title);
		//The margins of the tab only, as with one symbol
	if (widget->layout()) {
		widget->layout()->setContentsMargins(0, 0, 0, 0);
	}
	m_pid_tab->layout()->addWidget(widget);
	return section;
}

void PidSelectionWidget::showSection(const Section &section, bool shown)
{
	section.title->setVisible(shown);
	section.widget->setVisible(shown);
}

/**
	@brief PidSelectionWidget::setElements
	See the declaration
*/
void PidSelectionWidget::setElements(const QList<Element *> &elements, int other_items)
{
	m_elements.clear();
	QList<Element *> informed;
	for (Element *element : elements) {
		m_elements << QPointer<Element>(element);
		if (MultiElementInfoWidget::takesInformations(element)) {
			informed << element;
		}
	}

	QString text = tr("Symbols edited: %1").arg(elements.size());
	if (other_items > 0) {
		text += QLatin1Char('\n') + tr("Other selected items, left unchanged: %1").arg(other_items);
	}
	m_header->setText(text);

	m_options->setElements(elements);
	showSection(m_options_section, PidSelectionOptionsWidget::isWanted(elements));
	m_tag->setElements(elements);
	showSection(m_tag_section, PidSelectionTagWidget::isWanted(elements));
		//Shown or hidden as it is read (refreshed())
	m_data->setElements(elements);
	m_comment->setElements(elements);
	m_nozzles->setElements(elements);

	m_information->setElements(informed, other_items + int(elements.size() - informed.size()));
	m_tab->setTabVisible(m_tab->indexOf(m_information), !informed.isEmpty());
}

/**
	@brief PidSelectionWidget::apply
	The tag, the data, the comment, the nozzles and the information, as one
	undo step; the sections whose changes are applied at once have nothing
	pending
*/
void PidSelectionWidget::apply()
{
		//The information first, then the others on what it gave: a field of
		//the information left alone gives back the value the elements had when
		//it was filled
	QList<PropertiesEditorWidget *> pending;
	for (PropertiesEditorWidget *editor : std::initializer_list<PropertiesEditorWidget *>{m_information, m_tag, m_data, m_comment,
																					 m_nozzles}) {
		if (std::unique_ptr<QUndoCommand>(editor->associatedUndo())) {
			pending << editor;
		}
	}
	Diagram *diagram = nullptr;
	for (const auto &element : std::as_const(m_elements)) {
		if (element && element->diagram()) {
			diagram = element->diagram();
			break;
		}
	}
	const bool together = pending.size() > 1 && diagram;

	if (together) {
		diagram->undoStack().beginMacro(tr("Change the selected symbols"));
	}
	for (PropertiesEditorWidget *editor : std::as_const(pending)) {
		editor->apply();
	}
	if (together) {
		diagram->undoStack().endMacro();
	}
}

/**
	@brief PidSelectionWidget::applyPending
	A section is about to change the symbols at once: what is typed elsewhere
	in the window goes first, in a step of its own, so that reading the
	symbols again does not lose it. In live edit nothing waits.
*/
void PidSelectionWidget::applyPending()
{
	if (!m_live_edit) {
		apply();
	}
}

void PidSelectionWidget::reset()
{
	m_options->reset();
	m_tag->reset();
	m_data->reset();
	m_comment->reset();
	m_nozzles->reset();
	m_information->reset();
}

/**
	@brief PidSelectionWidget::associatedUndo
	@return the change pending in the tag, else the one of the data, of the
	comment, of the nozzles, of the information, or nullptr; apply() makes
	them one step
*/
QUndoCommand *PidSelectionWidget::associatedUndo() const
{
	if (QUndoCommand *undo = m_tag->associatedUndo()) {
		return undo;
	}
	if (QUndoCommand *undo = m_data->associatedUndo()) {
		return undo;
	}
	if (QUndoCommand *undo = m_comment->associatedUndo()) {
		return undo;
	}
	if (QUndoCommand *undo = m_nozzles->associatedUndo()) {
		return undo;
	}
	return m_information->associatedUndo();
}

QString PidSelectionWidget::title() const
{
	return tr("Properties of the selected symbols");
}

void PidSelectionWidget::updateUi()
{
	m_options->updateUi();
	m_tag->updateUi();
	m_data->updateUi();
	m_comment->updateUi();
	m_nozzles->updateUi();
	m_information->updateUi();
}

bool PidSelectionWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	m_options->setLiveEdit(live_edit);
	m_tag->setLiveEdit(live_edit);
	m_data->setLiveEdit(live_edit);
	m_comment->setLiveEdit(live_edit);
	m_nozzles->setLiveEdit(live_edit);
	m_information->setLiveEdit(live_edit);
	if (m_live_edit && m_tab->isTabVisible(s_live_tab)) {
		m_tab->setCurrentIndex(s_live_tab);
	}
	return true;
}

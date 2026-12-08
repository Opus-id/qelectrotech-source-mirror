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
#include "piddatabar.h"

#include "../diagram.h"
#include "../pidcodification.h"
#include "../pidtag.h"
#include "../pidtooltip.h"
#include "../pipeproperties.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetproject.h"
#include "elementlinewidget.h"
#include "pidselectiontagwidget.h"
#include "pipepropertieswidget.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QStylePainter>
#include <QTimer>
#include <QUndoCommand>
#include <QUndoStack>

#include <functional>

PidCodeList::PidCodeList(QWidget *parent) :
	QComboBox(parent)
{
		//As wide as its codes, not as its longest item
	setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	setMinimumContentsLength(4);
}

QString PidCodeList::shownText() const
{
	if (isEditable()) {
		return currentText();
	}
	const int index = currentIndex();
	if (index < 0) {
		return QString();
	}
	const QVariant text = itemData(index, shortRole());
	return text.isValid() ? text.toString() : itemText(index);
}

void PidCodeList::showPopup()
{
	view()->setMinimumWidth(view()->sizeHintForColumn(0) + 2 * view()->frameWidth()
							+ style()->pixelMetric(QStyle::PM_ScrollBarExtent));
	QComboBox::showPopup();
}

void PidCodeList::paintEvent(QPaintEvent *event)
{
	if (isEditable()) {
		QComboBox::paintEvent(event);
		return;
	}
	QStylePainter painter(this);
	painter.setPen(palette().color(QPalette::Text));
	QStyleOptionComboBox option;
	initStyleOption(&option);
	option.currentText = shownText();
	painter.drawComplexControl(QStyle::CC_ComboBox, option);
	painter.drawControl(QStyle::CE_ComboBoxLabel, option);
}

PidDataBar::PidDataBar(QWidget *parent) :
	QObject(parent),
	m_window(parent)
{
	m_title = new QLabel(PidNextPipeLists::title(), parent);
	m_title->setObjectName(QStringLiteral("pid_data_title"));
	m_title->setContentsMargins(4, 0, 4, 0);
	m_widgets.insert(widgetIds().first(), m_title);

	const QList<QPair<Field, QString>> titles {
		{Fluid, tr("Fluid", "P&ID data toolbar")},
		{PipingClass, tr("Class", "P&ID data toolbar, piping class")},
		{Material, tr("Material", "P&ID data toolbar")},
		{NominalPressure, tr("PN", "P&ID data toolbar, nominal pressure")},
			//"DN 80": the list says what it is
		{Nominal, QString()},
		{LineKind, tr("Line", "P&ID data toolbar, kind of line")},
		{Unit, tr("Unit", "P&ID data toolbar, functional unit")}};
	for (const auto &title : titles)
	{
		auto *box = new QWidget(parent);
		auto *layout = new QHBoxLayout(box);
		layout->setContentsMargins(4, 0, 0, 0);
		layout->setSpacing(3);
		if (!title.second.isEmpty()) {
			layout->addWidget(new QLabel(title.second, box));
		}
		auto *list = new PidCodeList(box);
		list->setObjectName(widgetId(title.first).mid(QStringLiteral("widget:").size()));
		if (title.first == NominalPressure) {
			list->setEditable(true);
			list->setInsertPolicy(QComboBox::NoInsert);
			list->lineEdit()->setPlaceholderText(tr("PN", "P&ID data toolbar, nominal pressure"));
			connect(list->lineEdit(), &QLineEdit::editingFinished, this,
					[this]() { picked(NominalPressure); });
		}
		const Field field = title.first;
		connect(list, QOverload<int>::of(&QComboBox::activated), this,
				[this, field]() { picked(field); });
		layout->addWidget(list);
		m_lists.insert(field, list);
		m_widgets.insert(widgetId(field), box);
	}

	connect(&PidNextPipe::instance(), &PidNextPipe::changed, this, [this](QETProject *project) {
		if (project == m_project) {
			fill();
		}
	});
	fill();
}

QStringList PidDataBar::widgetIds()
{
	QStringList ids {QStringLiteral("widget:pid_data_title")};
	for (Field field : PidNextPipeLists::fields()) {
		ids << widgetId(field);
	}
	return ids;
}

QString PidDataBar::widgetId(Field field)
{
	switch (field) {
		case Fluid: return QStringLiteral("widget:pid_fluid");
		case PipingClass: return QStringLiteral("widget:pid_class");
		case Material: return QStringLiteral("widget:pid_material");
		case NominalPressure: return QStringLiteral("widget:pid_pn");
		case Nominal: return QStringLiteral("widget:pid_dn");
		case LineKind: return QStringLiteral("widget:pid_line_kind");
		case Unit: return QStringLiteral("widget:pid_unit");
	}
	return QString();
}

void PidDataBar::setProject(QETProject *project)
{
	if (project == m_project) {
		return;
	}
	if (m_project) {
		disconnect(m_project, &QETProject::pidCodificationChanged, this, nullptr);
	}
	m_project = project;
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, &PidDataBar::fill);
	}
		//A folio of another project is not followed
	readSelection();
}

/**
	@brief PidDataBar::setDiagram
	See the declaration
*/
void PidDataBar::setDiagram(Diagram *diagram)
{
	if (diagram == m_diagram) {
		return;
	}
	if (m_diagram) {
		disconnect(m_diagram, &QGraphicsScene::selectionChanged, this, nullptr);
	}
	m_diagram = diagram;
	if (m_diagram) {
		connect(m_diagram, &QGraphicsScene::selectionChanged, this, &PidDataBar::readSelection);
	}
	readSelection();
}

QList<Conductor *> PidDataBar::editedPipes() const
{
	QList<Conductor *> pipes;
	for (const QPointer<Conductor> &pipe : m_pipes) {
		if (pipe) pipes << pipe;
	}
	return pipes;
}

QList<Element *> PidDataBar::editedSymbols() const
{
	QList<Element *> symbols;
	for (const QPointer<Element> &symbol : m_symbols) {
		if (symbol) symbols << symbol;
	}
	return symbols;
}

/**
	@brief PidDataBar::readSelection
	See the declaration. Only the folio shown: no other folio is built.
*/
void PidDataBar::readSelection()
{
	m_read_pending = false;
	for (const QPointer<Conductor> &pipe : std::as_const(m_pipes)) {
		if (pipe) disconnect(pipe, nullptr, this, nullptr);
	}
	for (const QPointer<Element> &symbol : std::as_const(m_symbols)) {
		if (symbol) disconnect(symbol, nullptr, this, nullptr);
	}
	m_pipes.clear();
	m_symbols.clear();
	m_pipes_selected = m_symbols_selected = 0;
	m_reducer = m_spec_break = false;
	m_by_class.clear();
	m_class_code.clear();
	m_shared = PidNextPipe::Setting();
	m_mixed.clear();

	const QList<QGraphicsItem *> items = m_diagram && m_project && m_diagram->project() == m_project
										 ? m_diagram->selectedItems() : QList<QGraphicsItem *>();
	m_editing = !items.isEmpty();
	QList<Conductor *> pipes;
	auto addPipe = [&pipes](Conductor *pipe) {
		if (!pipes.contains(pipe)) pipes << pipe;
	};
	QList<Element *> symbols;
	for (QGraphicsItem *item : items)
	{
		if (item->type() == Conductor::Type) {
			auto *conductor = static_cast<Conductor *>(item);
			if (conductor->medium() == TerminalData::Pipe) {
				++m_pipes_selected;
				addPipe(conductor);
			}
			continue;
		}
		if (item->type() != Element::Type) {
			continue;
		}
		auto *element = static_cast<Element *>(item);
			//An inline symbol for its line, a symbol which has a tag for
			//its unit
		const QList<Conductor *> line = ElementLineWidget::linePipes(element);
		const bool tagged = !PidSelectionTagWidget::taggedElements({element}).isEmpty();
		if (line.isEmpty() && !tagged) {
			continue;
		}
		++m_symbols_selected;
		if (tagged) {
			symbols << element;
		}
		for (Conductor *pipe : line) {
			addPipe(pipe);
		}
		if (!line.isEmpty()) {
			m_reducer = m_reducer || element->isReducer();
			m_spec_break = m_spec_break || element->isSpecBreak();
		}
	}

		//What they share, none where they differ
	auto shared = [this, &pipes](Field field, const std::function<QString(const PipeProperties &)> &get) {
		QString value;
		for (int i = 0 ; i < pipes.size() ; ++i) {
			const QString own = get(pipes.at(i)->properties().m_pipe);
			if (i == 0) {
				value = own;
			} else if (own != value) {
				m_mixed << field;
				return QString();
			}
		}
		return value;
	};
		//The material and the PN the class of every pipe gives: greyed
		//(step 9f-c); on some of them only, a choice changes the others
	if (!pipes.isEmpty() && m_project) {
		const PidCodification codes = m_project->pidCodification();
		m_class_code = pipes.first()->properties().m_pipe.piping_class;
		for (Field field : {Material, NominalPressure}) {
			bool all = true;
			for (const Conductor *pipe : std::as_const(pipes)) {
				all = all && !PidNextPipeLists::givenByClass(field, codes,
															 pipe->properties().m_pipe.piping_class).isEmpty();
			}
			if (all) {
				m_by_class << field;
			}
		}
	}
	m_shared.fluid = shared(Fluid, [](const PipeProperties &p) { return p.fluid; });
	m_shared.piping_class = shared(PipingClass, [](const PipeProperties &p) { return p.piping_class; });
	m_shared.material = shared(Material, [](const PipeProperties &p) { return p.material; });
	m_shared.nominal_pressure = shared(NominalPressure,
									   [](const PipeProperties &p) { return p.nominal_pressure; });
	const QString nominal = shared(Nominal, [](const PipeProperties &p) {
		return p.nominal.isSet() ? QString::number(p.nominal.tenths()) : QString();
	});
	if (!nominal.isEmpty()) {
		m_shared.nominal = PipeDiameter::fromTenths(PipeDiameter::Nominal, nominal.toInt());
	}
	m_shared.line_kind = shared(LineKind, [](const PipeProperties &p) {
		return PipeProperties::lineKindToString(p.line_kind);
	});
	for (int i = 0 ; i < symbols.size() ; ++i) {
		const QString own = symbols.at(i)->elementInformations().value(PidTag::unitKey()).toString();
		if (i == 0) {
			m_shared.unit = own;
		} else if (own != m_shared.unit) {
			m_mixed << Unit;
			m_shared.unit.clear();
			break;
		}
	}

		//Undone, redone, changed by a panel: shown again
	for (Conductor *pipe : std::as_const(pipes)) {
		m_pipes << pipe;
		connect(pipe, &Conductor::propertiesChange, this, &PidDataBar::readLater);
	}
	for (Element *symbol : std::as_const(symbols)) {
		m_symbols << symbol;
		connect(symbol, &Element::elementInfoChange, this, &PidDataBar::readLater);
	}
	fill();
}

/**
	@brief PidDataBar::readLater
	See the declaration
*/
void PidDataBar::readLater()
{
	if (m_read_pending) {
		return;
	}
	m_read_pending = true;
	QTimer::singleShot(0, this, [this]() {
		if (m_read_pending) {
			readSelection();
		}
	});
}

/**
	@brief PidDataBar::fill
	The lists filled with the codes of the project, the setting of the
	project shown, by the rules of PidNextPipeLists
*/
void PidDataBar::fill()
{
	m_filling = true;
	const PidCodification codes = m_project ? m_project->pidCodification() : PidCodification();
		//What the selection shares, or the setting of the next pipe
	const PidNextPipe::Setting setting = m_editing ? m_shared
												   : PidNextPipeLists::shown(PidNextPipe::of(m_project), codes);
	for (auto it = m_lists.cbegin() ; it != m_lists.cend() ; ++it) {
		it.value()->blockSignals(true);
		PidNextPipeLists::fill(it.value(), it.key(), codes, setting);
	}

		//A field which differs in the selection shows none
	for (Field field : std::as_const(m_mixed)) {
		QComboBox *list = m_lists.value(field);
		list->setCurrentIndex(-1);
		if (list->isEditable()) {
			list->setEditText(QString());
		}
	}

	int widest = 0;
	for (auto it = m_lists.cbegin() ; it != m_lists.cend() ; ++it)
	{
		auto *list = static_cast<PidCodeList *>(it.value());
		for (int i = 0 ; i < list->count() ; ++i) {
			widest = qMax(widest, list->itemData(i, PidCodeList::shortRole()).toString().size());
		}
		list->setMinimumContentsLength(qMax(4, widest));
		list->setEnabled(fieldEnabled(it.key()));
		showTip(it.key());
		widest = 0;
		list->blockSignals(false);
	}

	m_title->setEnabled(!m_project.isNull());
	if (!m_editing) {
		m_title->setText(PidNextPipeLists::title());
		m_title->setToolTip(PidNextPipeLists::titleTip());
	} else {
		QStringList counted;
		if (m_pipes_selected) {
			counted << tr("%n pipe(s)", "P&ID data toolbar, selection", m_pipes_selected);
		}
		if (m_symbols_selected) {
			counted << tr("%n symbol(s)", "P&ID data toolbar, selection", m_symbols_selected);
		}
		m_title->setText(counted.isEmpty()
						 ? tr("Selection: nothing to change here", "P&ID data toolbar")
						 : tr("Selection: %1", "P&ID data toolbar").arg(counted.join(QStringLiteral(", "))));
		m_title->setToolTip(PidToolTip::wrapped(
			tr("The lists show what the selection has in common, none where it differs, and a "
			   "choice changes it as its panel would: the pipe lines with their line, the symbols "
			   "their unit, nothing numbered. The next pipe keeps its setting, shown again once "
			   "nothing is selected.", "P&ID data toolbar")));
	}
	m_filling = false;
}

/**
	@brief PidDataBar::fieldEnabled
	@return whether the list of @p field may be used: with a project; with a
	selection, when it means something for it
*/
bool PidDataBar::fieldEnabled(Field field) const
{
	if (!m_project) {
		return false;
	}
	if (!m_editing) {
			//What the class of the next pipe gives (step 9f-c)
		const PidCodification codes = m_project->pidCodification();
		return PidNextPipeLists::givenByClass(
					field, codes, PidNextPipeLists::shown(PidNextPipe::of(m_project), codes).piping_class).isEmpty();
	}
	switch (field) {
		case Unit: return !m_symbols.isEmpty();
			//What a symbol selected breaks by nature
		case Nominal: return !m_pipes.isEmpty() && !m_reducer;
		case PipingClass: return !m_pipes.isEmpty() && !m_spec_break;
			//What their piping class gives them, too (step 9f-c)
		case Material:
		case NominalPressure: return !m_pipes.isEmpty() && !m_spec_break && !m_by_class.contains(field);
		case Fluid:
		case LineKind: return !m_pipes.isEmpty();
	}
	return false;
}

/**
	@brief PidDataBar::codeOf
	@return the code chosen in the list of @p field, the text typed for the PN
*/
QString PidDataBar::codeOf(Field field) const
{
	return PidNextPipeLists::codeOf(m_lists.value(field));
}

/**
	@brief PidDataBar::picked
	The setting of the project with what was chosen in the list of @p field
*/
void PidDataBar::picked(Field field)
{
	if (m_filling || !m_project) {
		return;
	}
	if (m_editing) {
		changeSelection(field);
		return;
	}
	QString note;
	PidNextPipe::set(m_project, PidNextPipeLists::picked(PidNextPipe::of(m_project), field,
														 codeOf(field), m_project->pidCodification(), &note));
		//A DN taken away, said in the status bar
	PidNextPipe::say(m_project, note);
		//Shown again even when nothing changed: a code typed and cleared
	fill();
}

/**
	@brief PidDataBar::changeSelection
	See the declaration. One undo step, as the panel makes; what it says goes
	to said(). The empty entry, or a field left without a value, changes
	nothing: the panel clears a value (decision of 07/12/2026).
*/
void PidDataBar::changeSelection(Field field)
{
	QComboBox *list = m_lists.value(field);
	const QString code = codeOf(field);
	if (code.isEmpty() || !fieldEnabled(field)) {
		fill();
		return;
	}

	if (field == Unit)
	{
		const QList<Element *> symbols = editedSymbols();
		Diagram *diagram = symbols.isEmpty() ? nullptr : symbols.first()->diagram();
		if (diagram) {
			PidSelectionTagWidget page(symbols, 0, m_window);
			page.setUnitText(code);
			if (QUndoCommand *undo = page.associatedUndo()) {
				diagram->undoStack().push(undo);
			}
		}
		readSelection();
		return;
	}

	const QList<Conductor *> pipes = editedPipes();
	Diagram *diagram = pipes.isEmpty() ? nullptr : pipes.first()->diagram();
	if (!diagram) {
		fill();
		return;
	}
		//Never shown: the page of the pipes, for its rules and its questions
	PipePropertiesWidget page(pipes, m_window);
	page.hide();
	auto *undo = new QUndoCommand(tr("Change the properties of a pipe line", "P&ID data toolbar"));
	bool changed = false;
	switch (field) {
		case Fluid: changed = page.giveFluidIn(code, undo); break;
		case PipingClass: changed = page.giveClassIn(code, undo); break;
		case Material: changed = page.giveMaterialIn(code, undo); break;
		case NominalPressure: changed = page.givePressureIn(code, undo); break;
			//As the list writes it, for the material of the selection
		case Nominal:
			changed = page.sizeLineIn(list->currentData(PidCodeList::shortRole()).toString(), undo);
			break;
		case LineKind: changed = page.giveLineKindIn(code, undo); break;
		case Unit: break;
	}
		//Before the step is pushed, which makes the page read the pipes again
	const QString message = page.lastNote();
	if (changed && undo->childCount()) {
		diagram->undoStack().push(undo);
	} else {
		delete undo;
	}
	if (!message.isEmpty()) {
		emit said(message.split(QLatin1Char('\n')).join(QLatin1Char(' ')));
	}
	readSelection();
}

/**
	@brief PidDataBar::showTip
	The tool tip of the list of @p field: what it sets, then the item chosen
	with its name
*/
void PidDataBar::showTip(Field field)
{
	QString what = PidNextPipeLists::whatItSets(field);
		//The next pipe: what its class gives is greyed (step 9f-c)
	if (!m_editing && m_project) {
		const PidCodification codes = m_project->pidCodification();
		const QString class_code = PidNextPipeLists::shown(PidNextPipe::of(m_project), codes).piping_class;
		if (!PidNextPipeLists::givenByClass(field, codes, class_code).isEmpty()) {
			what = PidNextPipeLists::givenByClassTip(codes, class_code);
		}
	}
		//On a selection, what a choice does to it, or why it does nothing
	if (m_editing) {
		if (field == Unit) {
			what = m_symbols.isEmpty()
				   ? tr("No symbol of the selection has a tag.", "P&ID data toolbar")
				   : tr("The functional unit of the symbols selected which have a tag; nothing "
						"is numbered.", "P&ID data toolbar");
		} else if (m_pipes.isEmpty()) {
			what = tr("No pipe line in the selection, nor any inline symbol on one.", "P&ID data toolbar");
		} else if (field == Nominal && m_reducer) {
			what = tr("A reducer is selected: its two DN are typed in its section Nozzles.",
					  "P&ID data toolbar");
		} else if (m_spec_break && (field == PipingClass || field == Material || field == NominalPressure)) {
			what = tr("A spec break is selected: either side of it has its own, typed on a pipe "
					  "line of that side.", "P&ID data toolbar");
		} else if (m_by_class.contains(field)) {
			what = PidNextPipeLists::givenByClassTip(m_project->pidCodification(), m_class_code);
		} else {
			what = tr("Given to the pipe lines selected and to their line, as from their panel; "
					  "the empty entry changes nothing.", "P&ID data toolbar");
		}
		if (m_mixed.contains(field)) {
			what = tr("The selection has several values.", "P&ID data toolbar") + QLatin1Char('\n') + what;
		}
	}
	QComboBox *list = m_lists.value(field);
	list->setToolTip(PidNextPipeLists::tipOf(list, what));
}

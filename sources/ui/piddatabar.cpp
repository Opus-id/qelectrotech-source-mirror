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
	m_title = new QLabel(tr("Next pipe", "P&ID data toolbar"), parent);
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
	for (Field field : {Fluid, PipingClass, Material, NominalPressure, Nominal, LineKind, Unit}) {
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
	@brief PidDataBar::select
	Make the item of @p data the current one of @p list; a code the list has
	not is added, said so with @p text
*/
void PidDataBar::select(QComboBox *list, const QVariant &data, const QString &text)
{
	int index = list->findData(data);
	if (index < 0) {
		list->addItem(text, data);
		index = list->count() - 1;
	}
	list->setCurrentIndex(index);
}

/**
	@brief PidDataBar::fill
	The lists filled with the codes of the project, the setting of the
	project shown
*/
void PidDataBar::fill()
{
	m_filling = true;
	const PidCodification codes = m_project ? m_project->pidCodification() : PidCodification();
		//What the selection shares, or the setting of the next pipe
	const PidNextPipe::Setting setting = m_editing ? m_shared : PidNextPipe::of(m_project);
	const QString none = tr("(None)");
	const auto addEntries = [](QComboBox *list, const QList<PidCodification::Entry> &entries) {
		for (const PidCodification::Entry &entry : entries) {
			list->addItem(entry.name.isEmpty() ? entry.code
											   : entry.code + QStringLiteral(" – ") + entry.name,
						  entry.code);
			list->setItemData(list->count() - 1, entry.code, PidCodeList::shortRole());
		}
	};
	const auto notInProject = [](const QString &code) {
		return tr("%1 (not in the project)", "P&ID data toolbar").arg(code);
	};

	for (QComboBox *list : std::as_const(m_lists)) {
		list->blockSignals(true);
		list->clear();
			//The PN is typed: an empty field is none
		if (!list->isEditable()) {
			list->addItem(none, QString());
			list->setItemData(0, QString(), PidCodeList::shortRole());
		}
	}

	QComboBox *fluids = m_lists.value(Fluid);
	addEntries(fluids, codes.fluids);
		//Without fluids in the project, those the panel of a pipe offers
	if (codes.fluids.isEmpty()) {
		for (const QString &fluid : PipeProperties::defaultFluids()) {
			fluids->addItem(fluid, fluid);
		}
	}
	select(fluids, setting.fluid, notInProject(setting.fluid));

	QComboBox *classes = m_lists.value(PipingClass);
	for (const PidCodification::PipingClass &piping_class : codes.piping_classes) {
		classes->addItem(piping_class.name.isEmpty()
						 ? piping_class.code
						 : piping_class.code + QStringLiteral(" – ") + piping_class.name,
						 piping_class.code);
		classes->setItemData(classes->count() - 1, piping_class.code, PidCodeList::shortRole());
	}
	select(classes, setting.piping_class, notInProject(setting.piping_class));

	QComboBox *materials = m_lists.value(Material);
	addEntries(materials, codes.materials);
	select(materials, setting.material, notInProject(setting.material));

		//The PN of the piping classes, any other typed
	QComboBox *pressures = m_lists.value(NominalPressure);
	QStringList offered;
	for (const PidCodification::PipingClass &piping_class : codes.piping_classes) {
		if (!piping_class.nominal_pressure.isEmpty() && !offered.contains(piping_class.nominal_pressure)) {
			offered << piping_class.nominal_pressure;
		}
	}
	std::sort(offered.begin(), offered.end(), PidCodification::codeLessThan);
	for (const QString &pressure : std::as_const(offered)) {
		pressures->addItem(pressure, pressure);
	}
	pressures->setCurrentIndex(pressures->findData(setting.nominal_pressure));
	pressures->setEditText(setting.nominal_pressure);

		//The DN of the material, in the range of the class
	QComboBox *sizes = m_lists.value(Nominal);
	QList<PipeDiameter> dn = codes.lineSizes(setting.material);
	if (!setting.piping_class.isEmpty()) {
		dn = codes.classSizes(dn, setting.piping_class, setting.material);
	}
	for (const PipeDiameter &size : std::as_const(dn)) {
		if (!size.isNominal()) {
			continue;
		}
		const QString text = codes.text(size, setting.material);
		sizes->addItem(text, QString::number(size.tenths()));
		sizes->setItemData(sizes->count() - 1, text, PidCodeList::shortRole());
	}
	const QString nominal = setting.nominal.isSet() ? QString::number(setting.nominal.tenths())
													: QString();
	select(sizes, nominal, codes.text(setting.nominal, setting.material));

	QComboBox *kinds = m_lists.value(LineKind);
	for (const PidCodification::LineKindEntry &entry : codes.line_kinds) {
		const QString name = codes.lineKindName(entry.code);
		kinds->addItem(name, entry.code);
		kinds->setItemData(kinds->count() - 1, name, PidCodeList::shortRole());
	}
	select(kinds, setting.line_kind, notInProject(setting.line_kind));

	QComboBox *units = m_lists.value(Unit);
	addEntries(units, codes.functional_units);
	select(units, setting.unit, notInProject(setting.unit));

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
		m_title->setText(tr("Next pipe", "P&ID data toolbar"));
		m_title->setToolTip(PidToolTip::wrapped(
			tr("The lists set what the next pipe drawn and the next symbol placed in this "
			   "project take, for the time of the session. A pipe takes first what its line "
			   "gives it: the lists fill what is left empty.", "P&ID data toolbar")));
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
		return true;
	}
	switch (field) {
		case Unit: return !m_symbols.isEmpty();
			//What a symbol selected breaks by nature
		case Nominal: return !m_pipes.isEmpty() && !m_reducer;
		case PipingClass:
		case Material:
		case NominalPressure: return !m_pipes.isEmpty() && !m_spec_break;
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
	QComboBox *list = m_lists.value(field);
	if (list->isEditable()) {
		return list->currentText().trimmed();
	}
	return list->currentData().toString();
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
	PidNextPipe::Setting setting = PidNextPipe::of(m_project);
	const QString code = codeOf(field);
	switch (field) {
		case Fluid: setting.fluid = code; break;
		case PipingClass:
			setting = PidNextPipe::withClass(setting, code, m_project->pidCodification());
			break;
		case Material: setting.material = code; break;
		case NominalPressure: setting.nominal_pressure = code; break;
		case Nominal:
			setting.nominal = code.isEmpty()
							  ? PipeDiameter()
							  : PipeDiameter::fromTenths(PipeDiameter::Nominal, code.toInt());
			break;
		case LineKind: setting.line_kind = code; break;
		case Unit: setting.unit = code; break;
	}
	PidNextPipe::set(m_project, setting);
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
	QString what;
	switch (field) {
		case Fluid:
			what = tr("The fluid of the next pipe drawn, when its line gives it none.", "P&ID data toolbar");
			break;
		case PipingClass:
			what = tr("The piping class of the next pipe drawn, when its line gives it none. "
					  "A class of the project gives its material and its PN.", "P&ID data toolbar");
			break;
		case Material:
			what = tr("The material of the next pipe drawn, when its line gives it none.", "P&ID data toolbar");
			break;
		case NominalPressure:
			what = tr("The nominal pressure of the next pipe drawn, when its line gives it none.",
					  "P&ID data toolbar");
			break;
		case Nominal:
			what = tr("The DN of the next pipe drawn, when its nozzles give it none: "
					  "those of its material, in the range of its class.", "P&ID data toolbar");
			break;
		case LineKind:
			what = tr("The kind of line of the next pipe drawn, when it carries on no line.",
					  "P&ID data toolbar");
			break;
		case Unit:
			what = tr("The functional unit written on the next symbol placed which has a tag; "
					  "the numbers come with Number.", "P&ID data toolbar");
			break;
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
		} else {
			what = tr("Given to the pipe lines selected and to their line, as from their panel; "
					  "the empty entry changes nothing.", "P&ID data toolbar");
		}
		if (m_mixed.contains(field)) {
			what = tr("The selection has several values.", "P&ID data toolbar") + QLatin1Char('\n') + what;
		}
	}
	QComboBox *list = m_lists.value(field);
	const QString chosen = list->isEditable() || list->currentIndex() <= 0
						   ? QString() : list->currentText();
	list->setToolTip(PidToolTip::wrapped(chosen.isEmpty() ? what : chosen + QLatin1Char('\n') + what));
}

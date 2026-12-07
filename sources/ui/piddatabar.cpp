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

#include "../pidcodification.h"
#include "../pidtooltip.h"
#include "../pipeproperties.h"
#include "../qetproject.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QStylePainter>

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
	QObject(parent)
{
	m_title = new QLabel(tr("Next pipe", "P&ID data toolbar"), parent);
	m_title->setObjectName(QStringLiteral("pid_data_title"));
	m_title->setContentsMargins(4, 0, 4, 0);
	m_title->setToolTip(PidToolTip::wrapped(
		tr("The lists set what the next pipe drawn and the next symbol placed in this "
		   "project take, for the time of the session. A pipe takes first what its line "
		   "gives it: the lists fill what is left empty.", "P&ID data toolbar")));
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
	fill();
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
	const PidNextPipe::Setting setting = PidNextPipe::of(m_project);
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

	int widest = 0;
	for (auto it = m_lists.cbegin() ; it != m_lists.cend() ; ++it)
	{
		auto *list = static_cast<PidCodeList *>(it.value());
		for (int i = 0 ; i < list->count() ; ++i) {
			widest = qMax(widest, list->itemData(i, PidCodeList::shortRole()).toString().size());
		}
		list->setMinimumContentsLength(qMax(4, widest));
		list->setEnabled(!m_project.isNull());
		showTip(it.key());
		widest = 0;
		list->blockSignals(false);
	}
	m_title->setEnabled(!m_project.isNull());
	m_filling = false;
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
	QComboBox *list = m_lists.value(field);
	const QString chosen = list->isEditable() || list->currentIndex() <= 0
						   ? QString() : list->currentText();
	list->setToolTip(PidToolTip::wrapped(chosen.isEmpty() ? what : chosen + QLatin1Char('\n') + what));
}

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
#include "elementtagwidget.h"

#include <autoNum/elementautonumschemecommand.h>
#include <diagram.h>
#include <diagramevent/diagrameventaddelement.h>
#include <pidcodification.h>
#include <piddataoptions.h>
#include <pidtag.h>
#include <pidtooltip.h>
#include <pidvalvetag.h>
#include <placesuggestions.h>
#include <qetgraphicsitem/element.h>
#include <qetgraphicsitem/structureboxitem.h>
#include <qetinformation.h>
#include <qetproject.h>
#include <undocommand/changeelementinformationcommand.h>

#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QUndoCommand>

/**
	@brief ElementTagWidget::ElementTagWidget
	@param element : the element whose tag is made
	@param parent
*/
ElementTagWidget::ElementTagWidget(Element *element, QWidget *parent) :
	AbstractElementPropertiesEditorWidget(parent)
{
	auto *layout = new QFormLayout(this);

	m_unit = new QComboBox(this);
	m_unit->setObjectName(QStringLiteral("unit"));
	m_unit->setEditable(true);
	m_unit->setInsertPolicy(QComboBox::NoInsert);
	m_unit->setToolTip(PidToolTip::wrapped(tr("The functional unit the element belongs to, picked in the list of the project or typed")));
	layout->addRow(tr("Functional unit:"), m_unit);

	m_identifier = new QLabel(this);
	m_identifier->setToolTip(tr("The identifier of the type of the element, given by its symbol"));
	m_identifier_title = new QLabel(tr("Identifier:"), this);
	layout->addRow(m_identifier_title, m_identifier);

		//An instrument: its letters, typed, those of the project offered
	m_letters = new QComboBox(this);
	m_letters->setObjectName(QStringLiteral("letters"));
	m_letters->setEditable(true);
	m_letters->setInsertPolicy(QComboBox::NoInsert);
	m_letters->setToolTip(PidToolTip::wrapped(tr("The letters of identification of the instrument (PT, LIC...), typed "
							 "in capitals; those of the codification of the project are offered")));
	m_letters_title = new QLabel(tr("Letters:"), this);
	layout->addRow(m_letters_title, m_letters);
		//What is typed is looked for anywhere in the code and the name, in a
		//list: "rel" offers "U02 – Relevage", not only what begins with it
	for (QComboBox *list : {m_unit, m_letters}) {
		if (QCompleter *completer = list->completer()) {
			completer->setFilterMode(Qt::MatchContains);
			completer->setCaseSensitivity(Qt::CaseInsensitive);
			completer->setCompletionMode(QCompleter::PopupCompletion);
		}
	}

	const auto *digits = new QRegularExpressionValidator(
				QRegularExpression(QStringLiteral("[0-9]*")), this);
	m_train = new QLineEdit(this);
	m_train->setObjectName(QStringLiteral("train"));
		//Numbers or a letter, as the project writes trains (updateUi())
	fitTrainField(m_train, false);
	layout->addRow(tr("Train:"), m_train);

	m_order = new QLineEdit(this);
	m_order->setObjectName(QStringLiteral("order"));
	m_order->setValidator(digits);
	m_next = new QPushButton(tr("Next number"), this);
	m_next->setObjectName(QStringLiteral("next"));
	m_next->setToolTip(PidToolTip::wrapped(tr("The order after the highest one of this functional unit, "
						  "identifier and train in the project")));
	auto *order_row = new QHBoxLayout();
	order_row->addWidget(m_order);
	order_row->addWidget(m_next);
	layout->addRow(tr("Order:"), order_row);

		//A valve: the code of its item (step 10-f)
	m_component = new QLineEdit(this);
	m_component->setObjectName(QStringLiteral("component"));
	m_component->setToolTip(PidToolTip::wrapped(tr("The code of the item of the valve in its piping class or "
												   "catalogue (66KL21), which a model of tag writes by {component}")));
	m_component_title = new QLabel(tr("Item code:"), this);
	layout->addRow(m_component_title, m_component);

		//A safety valve: its set pressure, written under its tag with the DN
		//of its nozzles (step 10-f-2)
	m_set_pressure = new QLineEdit(this);
	m_set_pressure->setObjectName(QStringLiteral("set_pressure"));
	m_set_pressure->setPlaceholderText(QStringLiteral("6 barg"));
	m_set_pressure->setToolTip(PidToolTip::wrapped(tr("The pressure at which the safety valve opens, as it is to be "
													  "read (6 barg), written under its tag after \"P =\", with the DN "
													  "of its nozzles on a second line (the words are settings of the "
													  "project)")));
	m_set_pressure_title = new QLabel(tr("Set pressure:"), this);
	layout->addRow(m_set_pressure_title, m_set_pressure);

		//A controlled valve which follows its bubble: which one
	m_loop = new QLabel(this);
	m_loop->setObjectName(QStringLiteral("loop"));
	m_loop->setWordWrap(true);
	layout->addRow(m_loop);

	m_label = new QLabel(this);
	m_label->setObjectName(QStringLiteral("label"));
	m_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	layout->addRow(tr("Label:"), m_label);

	m_duplicate = new QLabel(this);
	m_duplicate->setObjectName(QStringLiteral("duplicate"));
	m_duplicate->setWordWrap(true);
	m_duplicate->setStyleSheet(QStringLiteral("color: #c05000"));
	layout->addRow(m_duplicate);

		//An instrument: what is written beside its bubble (step 9g), what an
		//analyser measures, those of the project offered, and the limits of
		//its measurement, each side of its centre line
	m_analysis = new QComboBox(this);
	m_analysis->setObjectName(QStringLiteral("analysis"));
	m_analysis->setEditable(true);
	m_analysis->setInsertPolicy(QComboBox::NoInsert);
	m_analysis->setToolTip(PidToolTip::wrapped(tr("What the analyser measures (pH, chlorine...), written at the bottom "
												  "right of the bubble; those of the codification of the project are "
												  "offered, another may be typed. Several are separated by a comma "
												  "(pH, T°).")));
	if (QCompleter *completer = m_analysis->completer()) {
		completer->setFilterMode(Qt::MatchContains);
		completer->setCaseSensitivity(Qt::CaseInsensitive);
		completer->setCompletionMode(QCompleter::PopupCompletion);
	}
	m_analysis_title = new QLabel(tr("Analysed parameter:"), this);
	layout->addRow(m_analysis_title, m_analysis);

	m_limits_high = new QLineEdit(this);
	m_limits_high->setObjectName(QStringLiteral("limits_high"));
	m_limits_high->setPlaceholderText(QStringLiteral("AH SHH"));
	m_limits_high->setToolTip(PidToolTip::wrapped(tr("The high limits of the measurement (alarm A, switching S, "
													 "safety Z: AH SHH), separated by spaces from the nearest to the "
													 "centre line outwards; written right of the bubble, above its "
													 "centre line, one by line")));
	m_limits_high_title = new QLabel(tr("High limits:"), this);
	layout->addRow(m_limits_high_title, m_limits_high);

	m_limits_low = new QLineEdit(this);
	m_limits_low->setObjectName(QStringLiteral("limits_low"));
	m_limits_low->setPlaceholderText(QStringLiteral("AL SLL"));
	m_limits_low->setToolTip(PidToolTip::wrapped(tr("The low limits of the measurement (AL SLL), separated by "
													"spaces from the nearest to the centre line outwards; written "
													"right of the bubble, below its centre line, one by line")));
	m_limits_low_title = new QLabel(tr("Low limits:"), this);
	layout->addRow(m_limits_low_title, m_limits_low);

	connect(m_unit, &QComboBox::activated, this, &ElementTagWidget::keyFieldDone);
	connect(m_unit->lineEdit(), &QLineEdit::editingFinished, this, &ElementTagWidget::keyFieldDone);
	connect(m_letters, &QComboBox::activated, this, &ElementTagWidget::keyFieldDone);
	connect(m_letters->lineEdit(), &QLineEdit::editingFinished, this, &ElementTagWidget::keyFieldDone);
		//Capitals as they are typed, the cursor staying where it is
	connect(m_letters->lineEdit(), &QLineEdit::textEdited, this, [this](const QString &text) {
		const QString upper = text.toUpper();
		if (upper != text) {
			QLineEdit *field = m_letters->lineEdit();
			const int cursor = field->cursorPosition();
			field->setText(upper);
			field->setCursorPosition(cursor);
		}
	});
	connect(m_train, &QLineEdit::editingFinished, this, &ElementTagWidget::keyFieldDone);
	connect(m_component, &QLineEdit::editingFinished, this, &ElementTagWidget::applyIfLive);
	connect(m_component, &QLineEdit::textEdited, this, [this]() { showLabel(edited()); });
	connect(m_set_pressure, &QLineEdit::editingFinished, this, &ElementTagWidget::applyIfLive);
	connect(m_order, &QLineEdit::editingFinished, this, &ElementTagWidget::applyIfLive);
		//An order typed is the user's: it no longer follows the unit
	connect(m_order, &QLineEdit::textEdited, this, [this]() { m_auto_order.clear(); });
	connect(m_next, &QPushButton::clicked, this, [this]() {
		fillOrder(true);
		applyIfLive();
	});
		//The label follows what is typed, before it is applied
	for (QLineEdit *field : {m_unit->lineEdit(), m_letters->lineEdit(), m_train, m_order}) {
		connect(field, &QLineEdit::textEdited, this, [this]() { showLabel(edited()); });
	}
		//What is written beside the bubble, applied when left
	connect(m_analysis, &QComboBox::activated, this, &ElementTagWidget::applyIfLive);
	connect(m_analysis->lineEdit(), &QLineEdit::editingFinished, this, &ElementTagWidget::applyIfLive);
	for (QLineEdit *limits : {m_limits_high, m_limits_low}) {
		connect(limits, &QLineEdit::editingFinished, this, &ElementTagWidget::applyIfLive);
			//Capitals as they are typed, the cursor staying where it is
		connect(limits, &QLineEdit::textEdited, this, [limits](const QString &text) {
			const QString upper = text.toUpper();
			if (upper != text) {
				const int cursor = limits->cursorPosition();
				limits->setText(upper);
				limits->setCursorPosition(cursor);
			}
		});
	}

	setElement(element);
}

/**
	@brief ElementTagWidget::isWanted
	See the declaration
*/
bool ElementTagWidget::isWanted(const Element *element)
{
	if (!element) {
		return false;
	}
	const QString family = element->elementData().m_pid_family;
	return family == QLatin1String("equipment")
			|| family == QLatin1String("valve")
			|| family == PidTag::instrumentFamily();
}

/**
	@brief ElementTagWidget::shownKeys
	See the declaration
*/
QStringList ElementTagWidget::shownKeys(const Element *element)
{
	if (!isWanted(element)) {
		return QStringList();
	}
	QStringList keys{PidTag::unitKey(), PidTag::trainKey(), PidTag::orderKey()};
	if (element->elementData().m_pid_family == PidTag::instrumentFamily()) {
		keys << PidTag::lettersKey() << besideKeys();
	}
	if (element->elementData().m_pid_family == PidTag::valveFamily()) {
			//The letters taken from a bubble are the identifier this tab shows
		keys << PidTag::componentKey() << PidTag::loopLettersKey();
		if (PidValveTag::isControlledValve(element)) {
			keys << PidTag::lettersKey();
		}
		if (element->elementData().m_pid_class == PidTag::safetyValveKey()) {
			keys << QETInformation::PID_SET_PRESSURE;
		}
	}
	return keys;
}

/**
	@brief ElementTagWidget::besideKeys
	See the declaration
*/
QStringList ElementTagWidget::besideKeys()
{
	return {QETInformation::PID_ANALYSIS, QETInformation::PID_LIMITS_HIGH, QETInformation::PID_LIMITS_LOW};
}

/**
	@brief ElementTagWidget::asksLetters
	See the declaration
*/
bool ElementTagWidget::asksLetters() const
{
	return isInstrument() || PidValveTag::isControlledValve(m_element);
}

bool ElementTagWidget::isInstrument() const
{
	return m_element && m_element->pidFamily() == PidTag::instrumentFamily();
}

bool ElementTagWidget::isValve() const
{
	return m_element && m_element->pidFamily() == PidTag::valveFamily();
}

bool ElementTagWidget::isSafetyValve() const
{
	return isValve() && m_element->elementData().m_pid_class == PidTag::safetyValveKey();
}

/**
	@brief ElementTagWidget::setElement
	@param element
*/
void ElementTagWidget::setElement(Element *element)
{
	if (m_element) {
		disconnect(m_element, nullptr, this, nullptr);
	}
	if (m_project) {
		disconnect(m_project, nullptr, this, nullptr);
	}
	m_element = element;
	m_auto_order.clear();
	m_project = (element && element->diagram()) ? element->diagram()->project() : nullptr;
	if (m_element) {
			//Undone, redone, changed in the Informations tab, or a new type
		connect(m_element, &Element::elementInfoChange, this, &ElementTagWidget::updateUi);
		connect(m_element, &Element::symbolChanged, this, &ElementTagWidget::updateUi);
			//An actuator chosen or taken away: letters asked, or not
		connect(m_element, &Element::optionChoicesChanged, this, &ElementTagWidget::updateUi);
	}
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, [this]() {
			fillUnits();
			fillLetters();
			fillAnalyses();
			updateUi();
		});
	}
	fillUnits();
	fillLetters();
	fillAnalyses();
	updateUi();
}

/**
	@brief ElementTagWidget::fillAnalyses
	What the analysers of the project measure, offered while the analysed
	parameter is typed: those whose code or name holds the text typed
*/
void ElementTagWidget::fillAnalyses()
{
	const QSignalBlocker blocker(m_analysis);
	const QString typed = m_analysis->currentText();
	m_analysis->clear();
	m_analysis->addItem(QString(), QString());
	if (m_project && isInstrument()) {
		for (const PidCodification::Entry &analysis : m_project->pidCodification().analysis_parameters) {
			m_analysis->addItem(analysis.name.isEmpty() ? analysis.code
														: QStringLiteral("%1 – %2").arg(analysis.code, analysis.name),
								analysis.code);
		}
	}
	m_analysis->setEditText(typed);
}

/**
	@brief ElementTagWidget::analysisCode
	@return the code of the parameter picked, or the text typed as it is
*/
QString ElementTagWidget::analysisCode() const
{
	const QString text = m_analysis->currentText().trimmed();
	const int index = m_analysis->findText(text);
	if (index > 0) {
		return m_analysis->itemData(index).toString();
	}
	return text;
}

/**
	@brief ElementTagWidget::limitsOf
	@return the limits typed in @p field, in capitals, separated by one space
*/
QString ElementTagWidget::limitsOf(const QLineEdit *field)
{
	return field->text().toUpper().split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts)
			.join(QLatin1Char(' '));
}

/**
	@brief ElementTagWidget::fitTrainField
	Fits @p field to trains as @p letters says they are written: numbers, or
	one letter. What is typed is put in capitals, the cursor staying where it
	is; a field fitted again keeps a single validator and a single connection.
*/
void ElementTagWidget::fitTrainField(QLineEdit *field, bool letters)
{
	const QString validator_name = QStringLiteral("train_validator");
	auto *validator = field->findChild<QRegularExpressionValidator *>(validator_name,
																	   Qt::FindDirectChildrenOnly);
	if (!validator) {
		validator = new QRegularExpressionValidator(field);
		validator->setObjectName(validator_name);
		field->setValidator(validator);
		QObject::connect(field, &QLineEdit::textEdited, field, [field](const QString &text) {
			const QString upper = text.toUpper();
			if (upper != text) {
				const int cursor = field->cursorPosition();
				field->setText(upper);
				field->setCursorPosition(cursor);
			}
		});
	}
	validator->setRegularExpression(QRegularExpression(letters ? QStringLiteral("[A-Za-z]?")
															   : QStringLiteral("[0-9]*")));
	field->setMaxLength(letters ? 1 : 32767);
}

/**
	@brief ElementTagWidget::fillLetters
	The letters of the instruments of the project, offered while letters are
	typed: those which begin as the text typed
*/
void ElementTagWidget::fillLetters()
{
	const QSignalBlocker blocker(m_letters);
	const QString typed = m_letters->currentText();
	m_letters->clear();
	m_letters->addItem(QString(), QString());
		//Those of the instruments: a valve has its own (PV, TV...)
	if (m_project && isInstrument()) {
		for (const PidCodification::Entry &letters : m_project->pidCodification().instrument_letters) {
			m_letters->addItem(letters.name.isEmpty() ? letters.code
													  : QStringLiteral("%1 – %2").arg(letters.code, letters.name),
							   letters.code);
		}
	}
	m_letters->setEditText(typed);
}

/**
	@brief ElementTagWidget::lettersCode
	@return the letters picked, or those typed, in capitals
*/
QString ElementTagWidget::lettersCode() const
{
	const QString text = m_letters->currentText().trimmed();
	const int index = m_letters->findText(text);
	if (index > 0) {
		return m_letters->itemData(index).toString();
	}
	return text.toUpper();
}

/**
	@brief ElementTagWidget::fillUnits
	The functional units offered, each once: first the unit of the nearest
	symbol of its line which has one (PidTag::neighbourUnit(), step 10-h E3;
	its entry says where it comes from), then the plant the structure box
	around the element or its folio gives (only offered: the tag never reads
	either by itself), then the units of the codification of the project,
	then the other plants of the project. A valve has its unit, as any
	symbol.
*/
void ElementTagWidget::fillUnits()
{
	const QSignalBlocker blocker(m_unit);
	const QString typed = m_unit->currentText();
	m_unit->clear();
	m_unit->addItem(QString(), QString());
	if (!m_project || !m_element) {
		return;
	}
	const PidCodification &codification = m_project->pidCodification();
	QStringList offered;
	auto offer = [this, &codification, &offered](const QString &code) {
		if (code.isEmpty() || offered.contains(code)) {
			return;
		}
		offered << code;
		QString name;
		for (const PidCodification::Entry &unit : codification.functional_units) {
			if (unit.code == code) name = unit.name;
		}
		m_unit->addItem(name.isEmpty() ? code : QStringLiteral("%1 – %2").arg(code, name), code);
	};
	if (m_element->diagram()) {
		const Element *neighbour = nullptr;
		const QString unit = PidTag::neighbourUnit(m_element, &neighbour);
		if (!unit.isEmpty() && neighbour) {
			offer(unit);
			const QString label = neighbour->actualLabel().trimmed();
			m_unit->setItemData(m_unit->count() - 1, PidToolTip::wrapped(
				tr("The unit of %1, the nearest symbol of the line which has one")
					.arg(label.isEmpty() ? neighbour->name() : label)), Qt::ToolTipRole);
		}
		offer(StructureBoxItem::referencePlace(m_element).plant.trimmed());
	}
	for (const PidCodification::Entry &unit : codification.functional_units) {
		offer(unit.code);
	}
	for (const QString &plant : PlaceSuggestions::plants(m_project, m_element->uuid().toString())) {
		offer(plant);
	}
	m_unit->setEditText(typed);
}

/**
	@brief ElementTagWidget::unitCode
	@return the code of the unit picked, or the text typed
*/
QString ElementTagWidget::unitCode() const
{
	const QString text = m_unit->currentText().trimmed();
	const int index = m_unit->findText(text);
	if (index > 0) {
		return m_unit->itemData(index).toString();
	}
	return text;
}

/**
	@brief ElementTagWidget::edited
	See the declaration
*/
DiagramContext ElementTagWidget::edited() const
{
	if (!m_element) {
		return DiagramContext();
	}
	DiagramContext information = m_element->elementInformations();
	const QString order = m_order->text().trimmed();
	QString train = m_train->text().trimmed();
		//A numbered tag whose model shows the train has one: 0 for none
		//(not for {train:-} nor for letters, step 10-g-bis)
	if (train.isEmpty() && !order.isEmpty() && PidTag::zeroForNoTrain(m_element)) {
		train = QStringLiteral("0");
	}
	information.addValue(PidTag::unitKey(), unitCode());
	if (asksLetters()) {
		information.addValue(PidTag::lettersKey(), lettersCode());
	}
	if (isInstrument()) {
		information.addValue(QETInformation::PID_ANALYSIS, analysisCode());
		information.addValue(QETInformation::PID_LIMITS_HIGH, limitsOf(m_limits_high));
		information.addValue(QETInformation::PID_LIMITS_LOW, limitsOf(m_limits_low));
	}
	if (isValve()) {
		information.addValue(PidTag::componentKey(), m_component->text().trimmed());
	}
	if (isSafetyValve()) {
		information.addValue(QETInformation::PID_SET_PRESSURE, m_set_pressure->text().trimmed());
	}
	information.addValue(PidTag::trainKey(), train);
	information.addValue(PidTag::orderKey(), order);
		//A valve which follows its bubble shows the tag it takes
	return m_element->withPidLabel(PidValveTag::followed(m_element, information));
}

/**
	@brief ElementTagWidget::showLabel
	Show the label @p information carries, and who else has it
*/
void ElementTagWidget::showLabel(const DiagramContext &information)
{
	const QString label = information.value(QStringLiteral("label")).toString();
	if (!m_element || m_element->pidTagModel().isEmpty()) {
		m_label->setText(tr("The project has no model of tag for this family: "
							"the label is typed in the Informations tab."));
		m_label->setWordWrap(true);
	} else {
		m_label->setWordWrap(false);
		m_label->setText(label.isEmpty() ? tr("(none)") : QString(label).replace(QLatin1Char('\n'), QLatin1String(" / ")));
	}

	m_duplicate->clear();
		//A tag whose model has no order names a kind of item, which
		//several valves hold ("66KL21-80"): never a duplicate (step 10-f)
	const QString model = m_element ? m_element->pidTagModel() : QString();
	if (m_project && m_element && !label.isEmpty()
		&& (model.isEmpty() || PidTag::showsOrder(model))
		&& ElementAutoNumSchemeCommand::labelsHeldBesides(m_project, m_element).contains(label)) {
		m_duplicate->setText(tr("Another element of the project already has this label."));
	}
}

/**
	@brief ElementTagWidget::updateUi
	Show the fields of the element
*/
void ElementTagWidget::updateUi()
{
	if (!m_element) {
		return;
	}
	const DiagramContext information = m_element->elementInformations();
		//The train as the project writes it: a letter, or a number (step 10-g-bis)
	const bool train_letters = m_project && m_project->pidCodification().train_letters;
	fitTrainField(m_train, train_letters);
	m_train->setToolTip(PidToolTip::wrapped(train_letters
		? tr("The letter of the train, empty when there is none")
		: tr("The number of the train, 0 when there is none")));
	{
		const QSignalBlocker b1(m_unit), b2(m_train), b3(m_order), b4(m_letters),
				b5(m_analysis), b6(m_limits_high), b7(m_limits_low), b8(m_component), b9(m_set_pressure);
		m_component->setText(information.value(PidTag::componentKey()).toString());
		m_set_pressure->setText(information.value(QETInformation::PID_SET_PRESSURE).toString());
		const QString analysis = information.value(QETInformation::PID_ANALYSIS).toString();
		const int analysis_index = analysis.isEmpty() ? -1 : m_analysis->findData(analysis);
		if (analysis_index > 0) {
			m_analysis->setCurrentIndex(analysis_index);
		} else {
			m_analysis->setEditText(analysis);
		}
		m_limits_high->setText(information.value(QETInformation::PID_LIMITS_HIGH).toString());
		m_limits_low->setText(information.value(QETInformation::PID_LIMITS_LOW).toString());
		const QString letters = information.value(PidTag::lettersKey()).toString();
		const int letters_index = letters.isEmpty() ? -1 : m_letters->findData(letters);
		if (letters_index > 0) {
			m_letters->setCurrentIndex(letters_index);
		} else {
			m_letters->setEditText(letters);
		}
		const QString unit = information.value(PidTag::unitKey()).toString();
		int index = -1;
		for (int i = 1 ; i < m_unit->count() ; ++i) {
			if (m_unit->itemData(i).toString() == unit) index = i;
		}
		if (index > 0) {
			m_unit->setCurrentIndex(index);
		} else {
			m_unit->setEditText(unit);
		}
		m_train->setText(PidTag::trainText(information.value(PidTag::trainKey()).toString(), m_element.data()));
		m_order->setText(information.value(PidTag::orderKey()).toString());
	}
	const QString identifier = m_element->getPrefix();
	m_identifier->setText(identifier.isEmpty() ? tr("(none: the symbol gives none)") : identifier);
		//An instrument: its letters instead of the identifier of its symbol,
		//which stands for them while there are none
	const bool letters = asksLetters();
	m_identifier_title->setVisible(!letters);
	m_identifier->setVisible(!letters);
	m_letters_title->setVisible(letters);
	m_letters->setVisible(letters);
	for (QWidget *beside : std::initializer_list<QWidget *>{m_analysis_title, m_analysis, m_limits_high_title,
															m_limits_high, m_limits_low_title, m_limits_low}) {
		beside->setVisible(isInstrument());
	}
	m_component_title->setVisible(isValve());
	m_component->setVisible(isValve());
	m_set_pressure_title->setVisible(isSafetyValve());
	m_set_pressure->setVisible(isSafetyValve());
		//The identifier the tag has while no letters are typed: those a
		//valve takes from its bubble, else that of the symbol
	const QString loop_letters = information.value(PidTag::loopLettersKey()).toString().trimmed();
	m_letters->lineEdit()->setPlaceholderText(loop_letters.isEmpty() ? identifier : loop_letters);
		//A valve which follows its bubble: its unit, train and order are
		//those of the bubble, shown, not typed
	const Element *bubble = PidValveTag::follows(m_element) ? PidValveTag::bubbleOf(m_element) : nullptr;
	for (QWidget *field : std::initializer_list<QWidget *>{m_unit, m_train, m_order}) {
		field->setEnabled(!bubble);
	}
		//The symbol being placed has no order: its copies are numbered once
		//placed (step 9b-2e)
	const bool placing = DiagramEventAddElement::placing(m_element);
	if (placing) {
		const QString numbered_later = PidToolTip::wrapped(
					tr("The order is given by \"Number\", once the symbol is placed."));
		m_order->setEnabled(false);
		m_order->setToolTip(numbered_later);
		m_next->setToolTip(numbered_later);
	}
	m_loop->setVisible(bubble);
	if (bubble) {
		const QString bubble_label = bubble->elementInformations().value(QETInformation::ELMT_LABEL)
				.toString().replace(QLatin1Char('\n'), QLatin1Char(' ')).trimmed();
		m_loop->setText(tr("Follows the bubble %1, to which a signal line joins it: unit, train and order "
						   "are those of the bubble. Letters typed stop that.")
						.arg(bubble_label.isEmpty() ? PidTag::identifier(bubble) : bubble_label));
	}
	m_next->setEnabled(!m_element->pidTagModel().isEmpty() && !bubble && !placing);
	showLabel(information);
}

/**
	@brief ElementTagWidget::fillOrder
	Give the order field the next order of the unit, identifier and train
	of the fields (PidTag::nextOrder()). Unless @p asked (the "Next number"
	button), only an empty order, or the one this tab put in, is changed,
	and only when there is a unit; the unit gone, the order this tab put
	in goes too. Nothing without a model of tag.
*/
void ElementTagWidget::fillOrder(bool asked)
{
		//Never the symbol being placed: its copies are numbered by "Number"
	if (!m_element || m_element->pidTagModel().isEmpty()
		|| DiagramEventAddElement::placing(m_element)) {
		return;
	}
	const QString unit = unitCode();
	const QString order = m_order->text().trimmed();
	if (!asked)
	{
		const bool ours = !order.isEmpty() && order == m_auto_order;
		if (!order.isEmpty() && !ours) {
			return;
		}
		if (unit.isEmpty()) {
			if (ours) {
				m_order->clear();
				m_auto_order.clear();
				showLabel(edited());
			}
			return;
		}
	}
	m_auto_order = QString::number(PidTag::nextOrder(m_project, unit,
													 PidTag::identifier(edited(), m_element->getPrefix()),
													 m_train->text(), m_element, m_element->pidFamily()));
	m_order->setText(m_auto_order);
	if (m_train->text().trimmed().isEmpty() && PidTag::zeroForNoTrain(m_element)) {
		m_train->setText(QStringLiteral("0"));
	}
	showLabel(edited());
}

/**
	@brief ElementTagWidget::keyFieldDone
	The unit or the train is left: the order follows, then the fields are
	applied when live
*/
void ElementTagWidget::keyFieldDone()
{
	fillOrder(false);
	applyIfLive();
}

/**
	@brief ElementTagWidget::written
	See the declaration
*/
DiagramContext ElementTagWidget::written() const
{
	if (!m_element) {
		return DiagramContext();
	}
	const DiagramContext old_information = m_element->elementInformations();
	DiagramContext new_information = edited();
		//Fields left empty are not written, as a symbol that has no tag
	for (const QString &key : QStringList{PidTag::unitKey(), PidTag::trainKey(), PidTag::orderKey(),
										  PidTag::lettersKey(), PidTag::componentKey(),
										  QETInformation::PID_SET_PRESSURE} + besideKeys()) {
		if (new_information.value(key).toString().isEmpty() && !old_information.contains(key)) {
			new_information.remove(key);
		}
	}
	return new_information;
}

/**
	@brief ElementTagWidget::associatedUndo
	@return the change of the information of the element, or nullptr when
	the fields are those it has
*/
QUndoCommand *ElementTagWidget::associatedUndo() const
{
	if (!m_element) {
		return nullptr;
	}
	const DiagramContext old_information = m_element->elementInformations();
	const DiagramContext new_information = written();
	if (new_information == old_information) {
		return nullptr;
	}
		//What is written beside a bubble the first time it is filled: a text
		//is placed, in the same change, unless one of its texts shows it
		//already (one placed before, or its symbol's). Emptied, the text
		//stays and shows nothing.
	QStringList placed;
	for (const QString &key : besideKeys()) {
		if (!new_information.value(key).toString().isEmpty() && old_information.value(key).toString().isEmpty()
			&& !m_element->showsInformationText(key)) {
			placed << key;
		}
	}
		//and under a safety valve, its set pressure with the DN of its
		//nozzles, in one text (step 10-f-2)
	if (!new_information.value(QETInformation::PID_SET_PRESSURE).toString().isEmpty()
		&& old_information.value(QETInformation::PID_SET_PRESSURE).toString().isEmpty()
		&& !m_element->showsInformationText(QETInformation::PID_SAFETY_TEXT)) {
		placed << QETInformation::PID_SAFETY_TEXT;
	}
	if (placed.isEmpty()) {
		auto *undo = new ChangeElementInformationCommand(m_element, old_information, new_information);
		undo->setText(tr("Change the tag of an element"));
		return undo;
	}
	auto *undo = new QUndoCommand(tr("Change the tag of an element"));
	new ChangeElementInformationCommand(m_element, old_information, new_information, undo);
	for (const QString &key : std::as_const(placed)) {
		PidDataOptions::addTextCommand(m_element, key, undo);
	}
	return undo;
}

/**
	@brief ElementTagWidget::apply
	Give the element the fields of the tab, with undo
*/
void ElementTagWidget::apply()
{
	if (!m_element || !m_element->diagram()) {
		return;
	}
		//The symbol being placed: written as it is, for every copy, no undo
		//and no text placed on it (step 9b-2e)
	if (DiagramEventAddElement *tool = DiagramEventAddElement::placing(m_element)) {
		tool->tuneTag(written());
		return;
	}
	if (QUndoCommand *undo = associatedUndo()) {
		m_element->diagram()->undoStack().push(undo);
	}
}

void ElementTagWidget::applyIfLive()
{
	if (m_live_edit) {
		apply();
	}
}

bool ElementTagWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

QString ElementTagWidget::title() const
{
	return tr("Tag");
}

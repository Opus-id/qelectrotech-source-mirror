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
#include "pidselectiontagwidget.h"

#include "elementtagwidget.h"
#include "pidvaluelist.h"

#include <diagram.h>
#include <pidcodification.h>
#include <piddataoptions.h>
#include <pidtag.h>
#include <pidtooltip.h>
#include <placesuggestions.h>
#include <qetgraphicsitem/element.h>
#include <qetgraphicsitem/structureboxitem.h>
#include <qetinformation.h>
#include <qetproject.h>
#include <undocommand/changeelementinformationcommand.h>

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>

namespace {

using Changes = QMap<QPointer<Element>, QPair<DiagramContext, DiagramContext>>;

/**
	A change of this editor: one undo step of its own, never joined to the
	change before it (ChangeElementInformationCommand joins the changes of
	the same elements), so that numbering is undone apart from the unit.
*/
class PidSelectionTagCommand : public ChangeElementInformationCommand
{
	public:
		PidSelectionTagCommand(const Changes &changes, const QString &text) :
			ChangeElementInformationCommand(changes)
		{
			setText(text);
		}
		int id() const override {return -1;}
};

	/// A numbered tag whose model shows the train has one: 0 for none
	/// (ElementTagWidget::edited())
void giveTrain(const Element *element, DiagramContext &information)
{
	if (information.value(PidTag::trainKey()).toString().trimmed().isEmpty()
			&& !information.value(PidTag::orderKey()).toString().trimmed().isEmpty()
			&& PidTag::zeroForNoTrain(element)) {
		information.addValue(PidTag::trainKey(), QStringLiteral("0"));
	}
}

	/// What "Number" changes in @p tagged
Changes numberingChanges(QETProject *project, const QList<Element *> &tagged, bool again)
{
	Changes changes;
	if (!project) {
		return changes;
	}
	const QHash<Element *, QString> orders = PidTag::newOrders(
				project, tagged,
				again ? PidTag::Numbering::All : PidTag::Numbering::Unnumbered);
	for (auto it = orders.cbegin() ; it != orders.cend() ; ++it)
	{
		Element *element = it.key();
		const DiagramContext old_information = element->elementInformations();
		DiagramContext information = old_information;
		information.addValue(PidTag::orderKey(), it.value());
		giveTrain(element, information);
		information = element->withPidLabel(information);
		if (information != old_information) {
			changes.insert(QPointer<Element>(element), qMakePair(old_information, information));
		}
	}
	return changes;
}

}

/**
	@brief PidSelectionTagWidget::PidSelectionTagWidget
	@param elements : the selected elements
	@param parent
*/
PidSelectionTagWidget::PidSelectionTagWidget(const QList<Element *> &elements,
											 QWidget *parent) :
	PropertiesEditorWidget(parent)
{
	auto *form = new QFormLayout(this);

	m_header = new QLabel(this);
	m_header->setObjectName(QStringLiteral("header"));
	m_header->setWordWrap(true);
	form->addRow(m_header);

	m_unit = new QComboBox(this);
	m_unit->setObjectName(QStringLiteral("unit"));
	m_unit->setEditable(true);
	m_unit->setInsertPolicy(QComboBox::NoInsert);
	m_unit->setToolTip(PidToolTip::wrapped(tr("The functional unit of the P&ID symbols of the selection, picked in the list "
						  "of the project or typed; the same value as their plant")));
	if (QCompleter *completer = m_unit->completer()) {
		completer->setFilterMode(Qt::MatchContains);
		completer->setCaseSensitivity(Qt::CaseInsensitive);
		completer->setCompletionMode(QCompleter::PopupCompletion);
	}
	form->addRow(tr("Functional unit:"), m_unit);

	m_train = new QLineEdit(this);
	m_train->setObjectName(QStringLiteral("train"));
		//Numbers or a letter, as the project writes trains (readElements())
	ElementTagWidget::fitTrainField(m_train, false);
	form->addRow(tr("Train:"), m_train);

	const auto addValveField = [this, form](const QString &key, const QString &name, const QString &title,
											const QString &tool_tip, const QString &example) {
		ValveField field;
		field.key = key;
		field.example = example;
		field.edit = new QLineEdit(this);
		field.edit->setObjectName(name);
		field.edit->setToolTip(PidToolTip::wrapped(tool_tip));
		field.title = new QLabel(title, this);
		form->addRow(field.title, field.edit);
		connect(field.edit, &QLineEdit::editingFinished, this, &PidSelectionTagWidget::ownFieldDone);
		m_valve_fields << field;
	};
	addValveField(PidTag::componentKey(), QStringLiteral("component"), tr("Item code:"),
				  tr("The code of the item of the valves of the selection in their piping class or "
					 "catalogue (66KL21), which a model of tag writes by {component}"), QString());
	addValveField(QETInformation::PID_SET_PRESSURE, QStringLiteral("set_pressure"), tr("Set pressure:"),
				  tr("The pressure at which the safety valves of the selection open, as it is to be read "
					 "(6 barg), written under their tag"), QStringLiteral("6 barg"));

	m_again = new QCheckBox(tr("Number again the symbols which already have a number"), this);
	m_again->setObjectName(QStringLiteral("again"));
	m_again->setToolTip(PidToolTip::wrapped(tr("Unticked, only the symbols without a number get one. Ticked, every symbol of "
						   "the selection is numbered again, the numbers it had being freed.")));
	form->addRow(m_again);

	m_number = new QPushButton(tr("Number"), this);
	m_number->setObjectName(QStringLiteral("number"));
	m_number->setToolTip(PidToolTip::wrapped(tr("Give the P&ID symbols of the selection the next numbers of the project, "
							"folio by folio, then from left to right and from top to bottom. "
							"Done at once, the changes pending first.")));
	m_result = new QLabel(this);
	m_result->setObjectName(QStringLiteral("result"));
	m_result->setWordWrap(true);
	m_identifiers = new QPushButton(tr("Apply the identifiers"), this);
	m_identifiers->setObjectName(QStringLiteral("identifiers"));
	m_identifiers->setToolTip(PidToolTip::wrapped(tr("Give the P&ID symbols of the selection the identifier the project gives "
									 "them now: the one of the list of identifiers of its codification, else "
									 "the one of their symbol. Their labels follow. Useful after the list "
									 "is changed or imported. Done at once, the changes pending first.")));
	auto *number_row = new QHBoxLayout();
	number_row->addWidget(m_number);
	number_row->addWidget(m_identifiers);
	number_row->addWidget(m_result, 1);
	form->addRow(number_row);

	connect(m_unit, &QComboBox::activated, this, &PidSelectionTagWidget::ownFieldDone);
	connect(m_unit->lineEdit(), &QLineEdit::editingFinished, this, &PidSelectionTagWidget::ownFieldDone);
	connect(m_train, &QLineEdit::editingFinished, this, &PidSelectionTagWidget::ownFieldDone);
	connect(m_number, &QPushButton::clicked, this, [this]() { number(); });
	connect(m_identifiers, &QPushButton::clicked, this, [this]() { applyIdentifiers(); });

	setElements(elements);
}

/**
	@brief PidSelectionTagWidget::taggedElements
	See the declaration
*/
QList<Element *> PidSelectionTagWidget::taggedElements(const QList<Element *> &elements)
{
	QList<Element *> list;
	for (Element *element : elements) {
		if (ElementTagWidget::isWanted(element) && !element->pidTagModel().isEmpty()) {
			list << element;
		}
	}
	return list;
}

/**
	@brief PidSelectionTagWidget::isWanted
	See the declaration
*/
bool PidSelectionTagWidget::isWanted(const QList<Element *> &elements)
{
	return !taggedElements(elements).isEmpty()
			|| allHave(elements, PidTag::componentKey());
}

	/// Every symbol of @p elements has the information @p key in its tag
bool PidSelectionTagWidget::allHave(const QList<Element *> &elements, const QString &key)
{
	return !elements.isEmpty()
			&& std::all_of(elements.cbegin(), elements.cend(), [&key](const Element *element) {
		return ElementTagWidget::shownKeys(element).contains(key);
	});
}

/**
	@brief PidSelectionTagWidget::setElements
	Edit @p elements, forgetting any pending change
*/
void PidSelectionTagWidget::setElements(const QList<Element *> &elements)
{
	for (Element *element : selected()) {
		disconnect(element, nullptr, this, nullptr);
	}
	if (m_project) {
		disconnect(m_project, nullptr, this, nullptr);
	}

	m_selected.clear();
	m_tagged.clear();
	m_project = nullptr;
	for (Element *element : elements) {
		m_selected << QPointer<Element>(element);
			//Undone, redone, or changed by another field of the panel; another
			//type may be a safety valve or not
		connect(element, &Element::elementInfoChange, this, &PidSelectionTagWidget::elementInfoChanged);
		connect(element, &Element::symbolChanged, this, &PidSelectionTagWidget::elementInfoChanged);
	}
	for (Element *element : taggedElements(elements)) {
		m_tagged << QPointer<Element>(element);
		if (!m_project && element->diagram()) {
			m_project = element->diagram()->project();
		}
	}
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, &PidSelectionTagWidget::readElements);
	}
	m_result->clear();
	readElements();
}

QList<Element *> PidSelectionTagWidget::selected() const
{
	QList<Element *> list;
	for (const auto &element : m_selected) {
		if (element) {
			list << element.data();
		}
	}
	return list;
}

QList<Element *> PidSelectionTagWidget::tagged() const
{
	QList<Element *> list;
	for (const auto &element : m_tagged) {
		if (element) {
			list << element.data();
		}
	}
	return list;
}

QETProject *PidSelectionTagWidget::project() const
{
	return m_project.data();
}

/**
	@brief PidSelectionTagWidget::fillUnits
	The units offered, each once, as in the Tag tab of one symbol
	(ElementTagWidget::fillUnits()): first the plant the structure boxes or
	the folios give, when it is the same for every symbol (only offered),
	then the units of the codification, then the other plants of the project
*/
void PidSelectionTagWidget::fillUnits()
{
	const QSignalBlocker blocker(m_unit);
	m_unit->clear();
	m_unit->addItem(QString(), QString());
	QETProject *project = this->project();
	if (!project) {
		return;
	}
	const PidCodification &codification = project->pidCodification();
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

	QString given;
	bool first = true;
	bool same = true;
	for (Element *element : tagged()) {
		if (!element->diagram()) continue;
		const QString plant = StructureBoxItem::referencePlace(element).plant.trimmed();
		if (first) {
			given = plant;
			first = false;
		} else if (plant != given) {
			same = false;
			break;
		}
	}
	if (same) {
		offer(given);
	}
	for (const PidCodification::Entry &unit : codification.functional_units) {
		offer(unit.code);
	}
	for (const QString &plant : PlaceSuggestions::plants(project)) {
		offer(plant);
	}
}

/**
	@brief PidSelectionTagWidget::readElements
	Show the unit, the train and the fields of the valves the symbols share,
	or that they differ, forgetting what was typed
*/
void PidSelectionTagWidget::readElements()
{
	const QList<Element *> list = tagged();
	const QList<Element *> all = selected();
	static const PidCodification none;
	const PidCodification &codification = m_project ? m_project->pidCodification() : none;
		//A train as the project writes it: in letters, a 0 reads as none
	auto shared = [&codification](const QList<Element *> &elements, const QString &key,
								  QString *initial, bool *mixed) {
		initial->clear();
		*mixed = false;
		bool first = true;
		for (const Element *element : elements) {
			QString value = element->elementInformations().value(key).toString();
			if (key == PidTag::trainKey()) {
				value = PidTag::trainText(value, codification);
			}
			if (first) {
				*initial = value;
				first = false;
			} else if (value != *initial) {
				*mixed = true;
				initial->clear();
				return;
			}
		}
	};
	shared(list, PidTag::unitKey(), &m_unit_initial, &m_unit_mixed);
	shared(list, PidTag::trainKey(), &m_train_initial, &m_train_mixed);
	for (ValveField &field : m_valve_fields)
	{
		field.shown = allHave(all, field.key);
		shared(field.shown ? all : QList<Element *>(), field.key, &field.initial, &field.mixed);
		const QSignalBlocker blocker(field.edit);
		field.edit->setText(field.initial);
		field.edit->setPlaceholderText(field.mixed ? PidValueList::severalValues() : field.example);
		field.title->setVisible(field.shown);
		field.edit->setVisible(field.shown);
	}

	m_updating = true;
	fillUnits();
	ElementTagWidget::fitTrainField(m_train, codification.train_letters);
	m_train->setToolTip(PidToolTip::wrapped(codification.train_letters
			? tr("The letter of the train of the P&ID symbols of the selection, empty when there is none")
			: tr("The number of the train of the P&ID symbols of the selection, 0 when there is none")));
	{
		const QSignalBlocker b1(m_unit), b2(m_train);
		int index = -1;
		for (int i = 1 ; i < m_unit->count() ; ++i) {
			if (m_unit->itemData(i).toString() == m_unit_initial) index = i;
		}
		if (index > 0 && !m_unit_initial.isEmpty()) {
			m_unit->setCurrentIndex(index);
		} else {
			m_unit->setCurrentIndex(0);
			m_unit->setEditText(m_unit_initial);
		}
		m_unit->lineEdit()->setPlaceholderText(m_unit_mixed ? PidValueList::severalValues() : QString());
		m_train->setText(m_train_initial);
		m_train->setPlaceholderText(m_train_mixed ? PidValueList::severalValues() : QString());
	}
	m_updating = false;

	if (list.size() == all.size()) {
		m_header->setText(tr("P&ID symbols edited: %1").arg(list.size()));
	} else {
		m_header->setText(tr("P&ID symbols edited: %1 of %2 (the others have no model of tag)")
						  .arg(list.size()).arg(all.size()));
	}
		//The panel says how many symbols it edits: this one says it when
		//they are not all tagged
	m_header->setVisible(list.size() != all.size());
		//Valves without a model of tag: their own fields only
	for (QWidget *field : std::initializer_list<QWidget *>{m_unit, m_train, m_again, m_number, m_identifiers}) {
		field->setEnabled(!list.isEmpty());
	}
}

QString PidSelectionTagWidget::unitCode() const
{
	const QString text = m_unit->currentText().trimmed();
	const int index = m_unit->findText(text);
	if (index > 0) {
		return m_unit->itemData(index).toString();
	}
	return text;
}

	/// A field left alone, or given back what all the symbols had, changes
	/// nothing; emptied while they all had one value, it clears it
bool PidSelectionTagWidget::unitIsSet() const
{
	const QString code = unitCode();
	return m_unit_mixed ? !code.isEmpty() : code != m_unit_initial;
}

bool PidSelectionTagWidget::trainIsSet() const
{
	const QString train = m_train->text().trimmed();
	return m_train_mixed ? !train.isEmpty() : train != m_train_initial;
}

bool PidSelectionTagWidget::isSet(const ValveField &field)
{
	const QString text = field.edit->text().trimmed();
	return field.shown && (field.mixed ? !text.isEmpty() : text != field.initial);
}

/**
	@brief PidSelectionTagWidget::associatedUndo
	@return the change the unit, the train and the fields of the valves make,
	or nullptr. "Number" makes its own (numberingUndo()).
*/
QUndoCommand *PidSelectionTagWidget::associatedUndo() const
{
	const bool unit = unitIsSet();
	const bool train = trainIsSet();
	if (!unit && !train && std::none_of(m_valve_fields.cbegin(), m_valve_fields.cend(), &isSet)) {
		return nullptr;
	}
	Changes changes;
		//The safety valves which come to have a set pressure: the text showing
		//it is placed in the same change
	QList<Element *> safety;
	const QList<Element *> with_tag = tagged();
	for (Element *element : selected())
	{
		const DiagramContext old_information = element->elementInformations();
		DiagramContext information = old_information;
			//Shown when every symbol selected has them, whether a model labels
			//it or not: a model may be that of one kind of valve
		for (const ValveField &field : m_valve_fields) {
			if (isSet(field)) {
				const QString text = field.edit->text().trimmed();
				if (text.isEmpty()) information.remove(field.key);
				else information.addValue(field.key, text);
			}
		}
		if (PidDataOptions::needsSafetyText(element, old_information, information)) {
			safety << element;
		}
		if (!with_tag.contains(element)) {
			if (information != old_information) {
				changes.insert(QPointer<Element>(element), qMakePair(old_information, information));
			}
			continue;
		}
		if (unit) {
			const QString code = unitCode();
			if (code.isEmpty()) information.remove(PidTag::unitKey());
			else information.addValue(PidTag::unitKey(), code);
		}
		if (train) {
			const QString number = m_train->text().trimmed();
			if (number.isEmpty()) information.remove(PidTag::trainKey());
			else information.addValue(PidTag::trainKey(), number);
		}
		giveTrain(element, information);
		information = element->withPidLabel(information);
		if (information != old_information) {
			changes.insert(QPointer<Element>(element), qMakePair(old_information, information));
		}
	}
	if (changes.isEmpty()) {
		return nullptr;
	}
	auto *undo = new PidSelectionTagCommand(changes, tr("Tag the selected symbols"));
	for (Element *element : std::as_const(safety)) {
		PidDataOptions::addTextCommand(element, QETInformation::PID_SAFETY_TEXT, undo);
	}
	return undo;
}

/**
	@brief PidSelectionTagWidget::numberingUndo
	See the declaration
*/
QUndoCommand *PidSelectionTagWidget::numberingUndo() const
{
	const Changes changes = numberingChanges(project(), tagged(), m_again->isChecked());
	if (changes.isEmpty()) {
		return nullptr;
	}
	return new PidSelectionTagCommand(changes, tr("Number the selected symbols"));
}

void PidSelectionTagWidget::push(QUndoCommand *undo)
{
	if (!undo) {
		return;
	}
	const QList<Element *> list = selected();
	if (list.isEmpty() || !list.first()->diagram()) {
		delete undo;
		return;
	}
	m_applying = true;
	list.first()->diagram()->undoStack().push(undo);
	m_applying = false;
	readElements();
	emit applied();
}

/**
	@brief PidSelectionTagWidget::apply
	What is typed, as one undo step
*/
void PidSelectionTagWidget::apply()
{
	push(associatedUndo());
}

/**
	@brief PidSelectionTagWidget::number
	See the declaration
*/
int PidSelectionTagWidget::number()
{
	emit aboutToApply();
	apply();
	const Changes changes = numberingChanges(project(), tagged(), m_again->isChecked());
	if (changes.isEmpty()) {
		m_result->setText(m_again->isChecked()
						  ? tr("Nothing to change: the numbers are those already held.")
						  : tr("Nothing to number: every symbol has a number."));
		return 0;
	}
	push(new PidSelectionTagCommand(changes, tr("Number the selected symbols")));
	m_result->setText(tr("%n symbol(s) numbered", "", int(changes.size())));
	return int(changes.size());
}

/**
	@brief PidSelectionTagWidget::applyIdentifiers
	See the declaration
*/
int PidSelectionTagWidget::applyIdentifiers()
{
	emit aboutToApply();
	apply();
	int changed = 0;
	QUndoCommand *undo = PidTag::identifierUndo(project(), tagged(), &changed);
	if (!undo) {
		m_result->setText(tr("Nothing to change: every symbol has the identifier of the project."));
		return 0;
	}
	push(undo);
	m_result->setText(tr("%n symbol(s) given another identifier", "", changed));
	return changed;
}

/**
	@brief PidSelectionTagWidget::ownFieldDone
	The unit or the train is left, or a unit picked: applied when live
*/
void PidSelectionTagWidget::ownFieldDone()
{
	if (m_updating || !m_live_edit) {
		return;
	}
	push(associatedUndo());
}

/**
	@brief PidSelectionTagWidget::elementInfoChanged
	Something else than this editor changed a symbol (undo, the information
	of the selection): read them again once it is done
*/
void PidSelectionTagWidget::elementInfoChanged()
{
	if (m_applying || m_refresh_pending) {
		return;
	}
	m_refresh_pending = true;
	QTimer::singleShot(0, this, [this]() {
		m_refresh_pending = false;
		readElements();
	});
}

void PidSelectionTagWidget::reset()
{
	readElements();
}

QString PidSelectionTagWidget::title() const
{
	return tr("Tag");
}

void PidSelectionTagWidget::updateUi()
{
	readElements();
}

bool PidSelectionTagWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

void PidSelectionTagWidget::setUnitText(const QString &text)
{
	m_unit->setEditText(text);
}

void PidSelectionTagWidget::setNumberAgain(bool again)
{
	m_again->setChecked(again);
}

QString PidSelectionTagWidget::unitText() const
{
	return unitCode();
}

QString PidSelectionTagWidget::trainText() const
{
	return m_train->text();
}

QStringList PidSelectionTagWidget::offeredUnits() const
{
	QStringList list;
	for (int i = 1 ; i < m_unit->count() ; ++i) {
		list << m_unit->itemData(i).toString();
	}
	return list;
}

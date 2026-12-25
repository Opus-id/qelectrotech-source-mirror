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
#include "pidselectiondatawidget.h"

#include "elementdatawidget.h"
#include "pidvaluelist.h"

#include <diagram.h>
#include <piddataoptions.h>
#include <pidtooltip.h>
#include <qetgraphicsitem/element.h>
#include <qetinformation.h>
#include <qetproject.h>
#include <undocommand/changeelementinformationcommand.h>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>

namespace
{
	const QString yes = QStringLiteral("true");
}

/**
	@brief PidSelectionDataWidget::PidSelectionDataWidget
	@param elements : the selected elements
	@param parent
*/
PidSelectionDataWidget::PidSelectionDataWidget(const QList<Element *> &elements, QWidget *parent) :
	PropertiesEditorWidget(parent)
{
	m_form = new QFormLayout(this);
	setElements(elements);
}

/**
	@brief PidSelectionDataWidget::sharedFields
	See the declaration. A datum filled in a symbol whose class the project
	does not give it is a line of this symbol: with others which have it, it
	is edited as the project declares it.
*/
QList<PidCodification::DataField> PidSelectionDataWidget::sharedFields(const QList<Element *> &elements)
{
	if (elements.isEmpty()) {
		return QList<PidCodification::DataField>();
	}
	QList<PidCodification::DataField> shared = ElementDataWidget::fieldsOf(elements.first());
	for (int i = 1 ; i < elements.size() && !shared.isEmpty() ; ++i)
	{
		const QList<PidCodification::DataField> fields = ElementDataWidget::fieldsOf(elements.at(i));
		QList<PidCodification::DataField> kept;
		for (const PidCodification::DataField &field : std::as_const(shared))
		{
			const auto same = std::find_if(fields.cbegin(), fields.cend(),
										   [&field](const PidCodification::DataField &other) {
				return other.name == field.name;
			});
			if (same != fields.cend()) {
				kept << (field.classes.isEmpty() ? *same : field);
			}
		}
		shared = kept;
	}
	return shared;
}

/**
	@brief PidSelectionDataWidget::isWanted
	See the declaration
*/
bool PidSelectionDataWidget::isWanted(const QList<Element *> &elements)
{
	return !sharedFields(elements).isEmpty();
}

/**
	@brief PidSelectionDataWidget::setElements
	See the declaration
*/
void PidSelectionDataWidget::setElements(const QList<Element *> &elements)
{
	for (Element *element : this->elements()) {
		disconnect(element, nullptr, this, nullptr);
	}
	if (m_project) {
		disconnect(m_project, nullptr, this, nullptr);
	}

	m_elements.clear();
	m_project = nullptr;
	for (Element *element : elements) {
		m_elements << QPointer<Element>(element);
			//Undone, redone, changed elsewhere, or a new type (another class);
			//the values a list offers follow the options
		connect(element, &Element::elementInfoChange, this, &PidSelectionDataWidget::refreshLater);
		connect(element, &Element::symbolChanged, this, &PidSelectionDataWidget::refreshLater);
		connect(element, &Element::optionChoicesChanged, this, &PidSelectionDataWidget::refreshLater);
		if (!m_project && element->diagram()) {
			m_project = element->diagram()->project();
		}
	}
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, &PidSelectionDataWidget::refreshLater);
	}
	updateUi();
}

QList<Element *> PidSelectionDataWidget::elements() const
{
	QList<Element *> list;
	for (const auto &element : m_elements) {
		if (element) {
			list << element.data();
		}
	}
	return list;
}

/**
	@brief PidSelectionDataWidget::buildRows
	Make the lines of @p fields, in place of those there are
*/
void PidSelectionDataWidget::buildRows(const QList<PidCodification::DataField> &fields)
{
		//First: a field which goes while it has the keyboard says it is left
	m_rows.clear();
	while (m_form->rowCount()) {
		m_form->removeRow(0);
	}

	for (const PidCodification::DataField &field : fields)
	{
		Row row;
		row.field = field;

		auto *holder = new QWidget(this);
		auto *line = new QHBoxLayout(holder);
		line->setContentsMargins(0, 0, 0, 0);
		row.editor = ElementDataWidget::newEditor(field, holder);
		if (auto *box = qobject_cast<QCheckBox *>(row.editor)) {
			connect(box, &QCheckBox::clicked, this, &PidSelectionDataWidget::fieldDone);
		} else if (auto *list = qobject_cast<QComboBox *>(row.editor)) {
			connect(list, &QComboBox::activated, this, &PidSelectionDataWidget::fieldDone);
		} else if (auto *edit = qobject_cast<QLineEdit *>(row.editor)) {
			connect(edit, &QLineEdit::editingFinished, this, &PidSelectionDataWidget::fieldDone);
		}
		line->addWidget(row.editor, 1);
		if (!field.unit.isEmpty()) {
			line->addWidget(new QLabel(field.unit, holder));
		}
			//One the project declares has classes; one shown because it is
			//filled has none, and no name but its key
		auto *label = new QLabel(tr("%1:").arg(field.classes.isEmpty() ? field.key() : field.title()), this);
		label->setToolTip(PidToolTip::wrapped(ElementDataWidget::toolTipOf(field)));
		m_form->addRow(label, holder);
		m_rows << row;
	}
}

/**
	@brief PidSelectionDataWidget::fillRow
	Show in @p row what the symbols @p edited have
*/
void PidSelectionDataWidget::fillRow(Row &row, const QList<Element *> &edited)
{
	const QString key = row.field.key();
	QSet<QString> held;
	for (const Element *element : edited)
	{
		const QString value = element->elementInformations().value(key).toString();
			//Whatever is not "yes" is not ticked
		held.insert(row.field.kind == PidCodification::DataKind::YesNo && value != yes ? QString() : value);
	}
	row.mixed = held.size() > 1;
	const QString shared = held.size() == 1 ? *held.cbegin() : QString();

	const QSignalBlocker blocker(row.editor);
	if (auto *box = qobject_cast<QCheckBox *>(row.editor))
	{
		row.state = row.mixed ? Qt::PartiallyChecked : shared == yes ? Qt::Checked : Qt::Unchecked;
		box->setTristate(row.mixed);
		box->setCheckState(row.state);
	}
	else if (auto *list = qobject_cast<QComboBox *>(row.editor))
	{
		QStringList values{QString()};
		for (const QString &value : std::as_const(row.field.values))
		{
			const bool allowed = std::all_of(edited.cbegin(), edited.cend(), [&row, &value](const Element *element) {
				return row.field.allows(value, element->resolvedOptions());
			});
			if (allowed) {
				values << value;
			}
		}
			//A value they all have, which the list has no more or which the
			//options do not allow, is kept, and shown
		if (!row.mixed && !values.contains(shared)) {
			values << shared;
		}

		QList<PidValueList::Entry> entries;
		QSet<int> present;
		for (const QString &value : std::as_const(values))
		{
			if (held.contains(value)) {
				present.insert(int(entries.size()));
			}
			const QString description = PidCodification::dataValueDescription(row.field, value);
			entries << PidValueList::Entry{PidCodification::dataValueName(row.field, value), value, QIcon(),
										   description.isEmpty() ? QString() : PidToolTip::wrapped(description)};
		}
		PidValueList::fill(list, entries, present, row.mixed,
						   PidToolTip::wrapped(ElementDataWidget::listToolTip(row.field, shared)));
		row.shown = shared;
	}
	else if (auto *edit = qobject_cast<QLineEdit *>(row.editor))
	{
		QString text = shared;
		if (row.field.kind == PidCodification::DataKind::Number && m_project
			&& m_project->pidCodification().effectiveDecimal() == PidCodification::Decimal::Comma) {
			text.replace(QLatin1Char('.'), QLatin1Char(','));
		}
		edit->setText(text);
		edit->setPlaceholderText(row.mixed ? PidValueList::severalValues() : QString());
		row.shown = edit->text();
	}
}

/**
	@brief PidSelectionDataWidget::updateUi
	Show the data the elements share, the lines made again when they are
	others: the one just used keeps the keyboard
*/
void PidSelectionDataWidget::updateUi()
{
	const QList<Element *> edited = elements();
	const QList<PidCodification::DataField> fields = sharedFields(edited);
	QList<PidCodification::DataField> built;
	for (const Row &row : std::as_const(m_rows)) {
		built << row.field;
	}
	if (built != fields) {
		buildRows(fields);
	}
	setEnabled(!edited.isEmpty() && edited.first()->diagram() && !edited.first()->diagram()->isReadOnly());
	for (Row &row : m_rows) {
		fillRow(row, edited);
	}
	emit refreshed();
}

/**
	@brief PidSelectionDataWidget::isTouched
	@return whether the user gave @p row a value; a text typed then emptied
	where the symbols differ gives none
*/
bool PidSelectionDataWidget::isTouched(const Row &row)
{
	if (auto *box = qobject_cast<QCheckBox *>(row.editor)) {
		return box->checkState() != row.state;
	}
	if (auto *list = qobject_cast<QComboBox *>(row.editor)) {
		return list->currentIndex() >= 0 && (row.mixed || list->currentData().toString() != row.shown);
	}
	if (auto *edit = qobject_cast<QLineEdit *>(row.editor)) {
		return edit->text() != row.shown;
	}
	return false;
}

/**
	@brief PidSelectionDataWidget::valueOf
	@return what the line @p row, which was touched, gives a symbol whose
	information is now @p held
*/
QString PidSelectionDataWidget::valueOf(const Row &row, const QString &held)
{
	if (auto *box = qobject_cast<QCheckBox *>(row.editor)) {
		if (box->isChecked() == (held == yes)) {
			return held;
		}
		return box->isChecked() ? yes : QString();
	}
	if (auto *list = qobject_cast<QComboBox *>(row.editor)) {
		return list->currentData().toString();
	}
	if (auto *edit = qobject_cast<QLineEdit *>(row.editor))
	{
		QString text = edit->text().trimmed();
		if (row.field.kind == PidCodification::DataKind::Number) {
			text.replace(QLatin1Char(','), QLatin1Char('.'));
		}
		return text;
	}
	return held;
}

/**
	@brief PidSelectionDataWidget::associatedUndo
	@return the change the lines touched make, or nullptr. The change of the
	information is under a step of its own, which is never joined to the one
	before.
*/
QUndoCommand *PidSelectionDataWidget::associatedUndo() const
{
	QList<Row> touched;
	for (const Row &row : m_rows) {
		if (isTouched(row)) {
			touched << row;
		}
	}
	if (touched.isEmpty()) {
		return nullptr;
	}

	QMap<QPointer<Element>, QPair<DiagramContext, DiagramContext>> changes;
	QList<Element *> spares;
	for (Element *element : elements())
	{
		const DiagramContext old_information = element->elementInformations();
		DiagramContext information = old_information;
		for (const Row &row : std::as_const(touched))
		{
			const QString key = row.field.key();
			const QString held = information.value(key).toString();
			const QString value = valueOf(row, held);
			if (value == held) {
				continue;
			}
			if (value.isEmpty()) {
				information.remove(key);
			} else {
				information.addValue(key, value);
			}
		}
		if (information == old_information) {
			continue;
		}
		changes.insert(QPointer<Element>(element), qMakePair(old_information, information));
		if (PidDataOptions::needsStandbyText(element, old_information, information)) {
			spares << element;
		}
	}
	if (changes.isEmpty()) {
		return nullptr;
	}
	auto *undo = new QUndoCommand(tr("Change the data of the selected symbols"));
	new ChangeElementInformationCommand(changes, undo);
	for (Element *element : std::as_const(spares)) {
		PidDataOptions::addTextCommand(element, QETInformation::PID_STANDBY_TEXT, undo);
	}
	return undo;
}

/**
	@brief PidSelectionDataWidget::apply
	Give the symbols the lines touched, as one undo step
*/
void PidSelectionDataWidget::apply()
{
	QUndoCommand *undo = associatedUndo();
	if (!undo) {
		return;
	}
	Diagram *diagram = elements().first()->diagram();
	if (!diagram) {
		delete undo;
		return;
	}
	diagram->undoStack().push(undo);
		//Not now: the line which tells it may be one that goes
	refreshLater();
	emit applied();
}

/**
	@brief PidSelectionDataWidget::fieldDone
	A line is left, picked or ticked: it is applied when live
*/
void PidSelectionDataWidget::fieldDone()
{
	if (m_live_edit) {
		apply();
	}
}

/**
	@brief PidSelectionDataWidget::refreshLater
	Read the symbols again, once: a change or an undo changes them one after
	the other
*/
void PidSelectionDataWidget::refreshLater()
{
	if (m_refresh_pending) {
		return;
	}
	m_refresh_pending = true;
	QTimer::singleShot(0, this, [this]() {
		m_refresh_pending = false;
		updateUi();
	});
}

/**
	@brief PidSelectionDataWidget::fieldOf
	See the declaration
*/
QWidget *PidSelectionDataWidget::fieldOf(const QString &key) const
{
	for (const Row &row : m_rows) {
		if (row.field.key() == key) {
			return row.editor;
		}
	}
	return nullptr;
}

QString PidSelectionDataWidget::title() const
{
	return tr("Data");
}

bool PidSelectionDataWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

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
#include "elementdatawidget.h"

#include "elementcommentwidget.h"
#include "elementtagwidget.h"

#include <diagram.h>
#include <qetgraphicsitem/dynamicelementtextitem.h>
#include <qetgraphicsitem/element.h>
#include <piddataoptions.h>
#include <pidtooltip.h>
#include <qetinformation.h>
#include <qetproject.h>
#include <undocommand/changeelementinformationcommand.h>

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QHash>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QSignalBlocker>
#include <QUndoCommand>

namespace
{
	const QString yes = QStringLiteral("true");
}

/**
	@brief ElementDataWidget::ElementDataWidget
	@param element : the element whose data are typed
	@param parent
*/
ElementDataWidget::ElementDataWidget(Element *element, QWidget *parent) :
	AbstractElementPropertiesEditorWidget(parent)
{
	m_form = new QFormLayout(this);
	setElement(element);
}

/**
	@brief ElementDataWidget::fieldsOf
	See the declaration
*/
QList<PidCodification::DataField> ElementDataWidget::fieldsOf(const Element *element)
{
	QList<PidCodification::DataField> fields;
	if (!element || element->elementData().m_pid_family.isEmpty()) {
		return fields;
	}
	const QETProject *project = element->diagram() ? element->diagram()->project() : nullptr;
	const DiagramContext information = element->elementInformations();
	if (project)
	{
		const QList<PidCodification::DataField> declared =
				project->pidCodification().dataFieldsOf(element->elementData().m_pid_class);
			//A datum the options of the symbol do not have has no line,
			//unless it is filled: shown then, and reported (step 9a-bis)
		const ElementOptions::Choices resolved = element->resolvedOptions();
		for (const PidCodification::DataField &field : declared) {
			if (field.isShownWith(resolved) || !information.value(field.key()).toString().isEmpty()) {
				fields << field;
			}
		}
	}
		//What is filled and has no line anywhere else gets one here, so that
		//hides() never hides a value for good
	QStringList shown = ElementTagWidget::shownKeys(element);
	if (ElementCommentWidget::showsSlope(element)) {
		shown << QETInformation::PID_SLOPE;
	}
	for (const PidCodification::DataField &field : std::as_const(fields)) {
		shown << field.key();
	}
	const QString prefix = PidCodification::dataPrefix();
	for (const QString &key : information.keys())
	{
		if (!key.startsWith(prefix) || shown.contains(key)
			|| information.value(key).toString().isEmpty()) {
			continue;
		}
		PidCodification::DataField raw;
		raw.name = key.mid(prefix.size());
		fields << raw;
	}
	return fields;
}

/**
	@brief ElementDataWidget::isWanted
	See the declaration
*/
bool ElementDataWidget::isWanted(const Element *element)
{
	return !fieldsOf(element).isEmpty();
}

/**
	@brief ElementDataWidget::hides
	See the declaration
*/
bool ElementDataWidget::hides(const Element *element, const QString &key)
{
	return element && !element->elementData().m_pid_family.isEmpty()
			&& key.startsWith(PidCodification::dataPrefix());
}

/**
	@brief ElementDataWidget::setElement
	@param element
*/
void ElementDataWidget::setElement(Element *element)
{
	if (m_element) {
		disconnect(m_element, nullptr, this, nullptr);
	}
	if (m_project) {
		disconnect(m_project, nullptr, this, nullptr);
	}
	m_element = element;
	m_project = (element && element->diagram()) ? element->diagram()->project() : nullptr;
	if (m_element) {
			//Undone, redone, changed elsewhere, or a new type (another class)
		connect(m_element, &Element::elementInfoChange, this, &ElementDataWidget::updateUi);
		connect(m_element, &Element::symbolChanged, this, &ElementDataWidget::updateUi);
			//The values a list offers follow the options (step 9a-bis)
		connect(m_element, &Element::optionChoicesChanged, this, &ElementDataWidget::updateUi);
	}
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, &ElementDataWidget::updateUi);
	}
	updateUi();
}

/**
	@brief ElementDataWidget::decimalSign
	@return the sign the project writes the tenths with; a file has a point
*/
QChar ElementDataWidget::decimalSign() const
{
	return m_project && m_project->pidCodification().effectiveDecimal() == PidCodification::Decimal::Comma
			? QLatin1Char(',') : QLatin1Char('.');
}

/**
	@brief ElementDataWidget::toolTipOf
	@return what the line of @p field says in its tool tip: what the datum
	is, when the project says it (step 9a-quinquies), then its key, which a
	text or a script reads; for a value the project does not declare, that
	the line goes once emptied
*/
QString ElementDataWidget::toolTipOf(const PidCodification::DataField &field)
{
		//One the project declares has classes; one shown because it is
		//filled has none
	if (field.classes.isEmpty()) {
		return tr("The project declares no data field of this name for this class of symbols: "
				  "emptied, this line goes.");
	}
	const QString key = tr("The information %1 of the element, which a text of its symbol may show")
						.arg(field.key());
	return field.description.isEmpty() ? key : field.description + QLatin1Char('\n') + key;
}

/**
	@brief ElementDataWidget::listToolTip
	See the declaration
*/
QString ElementDataWidget::listToolTip(const PidCodification::DataField &field, const QString &value)
{
	QString tool_tip = toolTipOf(field);
	const QString meaning = PidCodification::dataValueDescription(field, value);
	if (!meaning.isEmpty()) {
		const int key_line = tool_tip.lastIndexOf(QLatin1Char('\n')) + 1;
		tool_tip.insert(key_line, tr("\"%1\": %2", "a value of a list and what it means")
								  .arg(PidCodification::dataValueName(field, value), meaning) + QLatin1Char('\n'));
	}
	return tool_tip;
}

/**
	@brief ElementDataWidget::newEditor
	See the declaration
*/
QWidget *ElementDataWidget::newEditor(const PidCodification::DataField &field, QWidget *parent)
{
	QWidget *editor = nullptr;
	if (field.kind == PidCodification::DataKind::YesNo) {
		editor = new QCheckBox(parent);
	}
	else if (field.kind == PidCodification::DataKind::List) {
		editor = new QComboBox(parent);
	}
	else
	{
		auto *edit = new QLineEdit(parent);
		if (field.kind == PidCodification::DataKind::Number) {
				//With a comma or a point, whatever the project writes
			edit->setValidator(new QRegularExpressionValidator(
				QRegularExpression(QStringLiteral("^-?[0-9]*([.,][0-9]*)?$")), edit));
		}
		editor = edit;
	}
	editor->setObjectName(field.key());
	editor->setToolTip(PidToolTip::wrapped(toolTipOf(field)));
	return editor;
}

/**
	@brief ElementDataWidget::buildRows
	Make the lines of @p fields, in place of those there are
*/
void ElementDataWidget::buildRows(const QList<PidCodification::DataField> &fields)
{
		//A line may be telling a change right now (emptied, it goes): its
		//widgets are deleted later
	for (int i = 0 ; i < m_rows.size() ; ++i)
	{
		const QFormLayout::TakeRowResult taken = m_form->takeRow(0);
		for (QLayoutItem *item : {taken.labelItem, taken.fieldItem})
		{
			if (item && item->widget()) {
				item->widget()->hide();
				item->widget()->deleteLater();
			}
			delete item;
		}
	}
	m_rows.clear();

	for (const PidCodification::DataField &field : fields)
	{
		Row row;
		row.field = field;
			//One the project declares has classes; one shown because it is
			//filled has none, and no name but its key
		const bool declared = !field.classes.isEmpty();

		auto *holder = new QWidget(this);
		auto *line = new QHBoxLayout(holder);
		line->setContentsMargins(0, 0, 0, 0);
		row.editor = newEditor(field, holder);
		if (auto *box = qobject_cast<QCheckBox *>(row.editor)) {
			connect(box, &QCheckBox::clicked, this, &ElementDataWidget::fieldDone);
		} else if (auto *list = qobject_cast<QComboBox *>(row.editor)) {
			connect(list, &QComboBox::activated, this, &ElementDataWidget::fieldDone);
		} else if (auto *edit = qobject_cast<QLineEdit *>(row.editor)) {
			connect(edit, &QLineEdit::editingFinished, this, &ElementDataWidget::fieldDone);
		}
		line->addWidget(row.editor, 1);
		if (!field.unit.isEmpty()) {
			line->addWidget(new QLabel(field.unit, holder));
		}
		row.label = new QLabel(tr("%1:").arg(declared ? field.title() : field.key()), this);
		m_form->insertRow(int(m_rows.size()), row.label, holder);
		m_rows << row;
	}
}

/**
	@brief ElementDataWidget::updateUi
	Show the data of the element, its lines made again when they are others
*/
void ElementDataWidget::updateUi()
{
	if (!m_element) {
		return;
	}
	const QList<PidCodification::DataField> fields = fieldsOf(m_element);
	QList<PidCodification::DataField> built;
	for (const Row &row : std::as_const(m_rows)) {
		built << row.field;
	}
	if (built != fields) {
		buildRows(fields);
	}

	const DiagramContext information = m_element->elementInformations();
	const ElementOptions::Choices resolved = m_element->resolvedOptions();
		//What the options of the symbol say against a line (step 9a-bis)
	QHash<QString, QString> faults;
	for (const PidDataOptions::Fault &fault : PidDataOptions::faults(m_element)) {
		faults.insert(fault.field.key(), PidDataOptions::warning(m_element, fault));
	}
	for (Row &row : m_rows)
	{
		const QString held = information.value(row.field.key()).toString();
		const QString fault = faults.value(row.field.key());
		if (row.label)
		{
				//In the orange of the warnings of the panels
			row.label->setStyleSheet(fault.isEmpty() ? QString() : QStringLiteral("color: #c05000;"));
				//The fault first; else what the datum is, as on its field
			row.label->setToolTip(PidToolTip::wrapped(fault.isEmpty() ? toolTipOf(row.field) : fault));
		}
		const QSignalBlocker blocker(row.editor);
		if (auto *box = qobject_cast<QCheckBox *>(row.editor)) {
			box->setChecked(held == yes);
		}
		else if (auto *list = qobject_cast<QComboBox *>(row.editor))
		{
			list->clear();
			list->addItem(QString(), QString());
				//The values the options of the symbol allow
				//by their labels, each with what it means (step 9a-quinquies)
			for (const QString &value : row.field.allowedValues(resolved)) {
				list->addItem(PidCodification::dataValueName(row.field, value), value);
				const QString description = PidCodification::dataValueDescription(row.field, value);
				if (!description.isEmpty()) {
					list->setItemData(list->count() - 1, PidToolTip::wrapped(description), Qt::ToolTipRole);
				}
			}
				//A value the list has no more, or which the options do not
				//allow, is kept, and shown
			int index = held.isEmpty() ? 0 : list->findData(held);
			if (index < 0) {
				list->addItem(PidCodification::dataValueName(row.field, held), held);
				index = list->count() - 1;
			}
			list->setCurrentIndex(index);
				//The list closed: what the datum is, what the value chosen
				//means, then the key
			list->setToolTip(PidToolTip::wrapped(listToolTip(row.field, held)));
		}
		else if (auto *edit = qobject_cast<QLineEdit *>(row.editor))
		{
			edit->setText(row.field.kind == PidCodification::DataKind::Number
						  ? QString(held).replace(QLatin1Char('.'), decimalSign()) : held);
			row.shown = edit->text();
		}
	}
}

/**
	@brief ElementDataWidget::valueOf
	@return what the line @p row gives the information which is now @p held;
	@p held itself when the line was not touched, so that a value this line
	cannot show as it is (several lines of text, "false") is not changed by
	the edit of another line
*/
QString ElementDataWidget::valueOf(const Row &row, const QString &held) const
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
		if (edit->text() == row.shown) {
			return held;
		}
		QString text = edit->text().trimmed();
		if (row.field.kind == PidCodification::DataKind::Number) {
			text.replace(QLatin1Char(','), QLatin1Char('.'));
		}
		return text;
	}
	return held;
}

/**
	@brief ElementDataWidget::edited
	See the declaration: a line emptied takes its information away
*/
DiagramContext ElementDataWidget::edited() const
{
	if (!m_element) {
		return DiagramContext();
	}
	DiagramContext information = m_element->elementInformations();
	for (const Row &row : m_rows)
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
	return information;
}

/**
	@brief ElementDataWidget::fieldOf
	See the declaration
*/
QWidget *ElementDataWidget::fieldOf(const QString &key) const
{
	for (const Row &row : m_rows) {
		if (row.field.key() == key) {
			return row.editor;
		}
	}
	return nullptr;
}

/**
	@brief ElementDataWidget::fieldDone
	A line is left, picked or ticked: it is applied when live
*/
void ElementDataWidget::fieldDone()
{
	if (m_live_edit) {
		apply();
	}
}

/**
	@brief ElementDataWidget::associatedUndo
	@return the change of the information of the element, or nullptr when
	the lines are those it has
*/
QUndoCommand *ElementDataWidget::associatedUndo() const
{
	if (!m_element) {
		return nullptr;
	}
	const DiagramContext old_information = m_element->elementInformations();
	const DiagramContext new_information = edited();
	if (new_information == old_information) {
		return nullptr;
	}
		//A symbol which becomes a spare kept in its crate says so on the
		//folio: a text is placed under it, in the same change, unless one
		//of its texts shows it already (one placed before, or its symbol's)
	if (!PidDataOptions::needsStandbyText(m_element, old_information, new_information)) {
		auto *undo = new ChangeElementInformationCommand(m_element, old_information, new_information);
		undo->setText(tr("Change the data of an element"));
		return undo;
	}
	auto *undo = new QUndoCommand(tr("Change the data of an element"));
	new ChangeElementInformationCommand(m_element, old_information, new_information, undo);
	PidDataOptions::addTextCommand(m_element, QETInformation::PID_STANDBY_TEXT, undo);
	return undo;
}

/**
	@brief ElementDataWidget::apply
	Give the element the lines of the section, with undo
*/
void ElementDataWidget::apply()
{
	if (!m_element || !m_element->diagram()) {
		return;
	}
	if (QUndoCommand *undo = associatedUndo()) {
		m_element->diagram()->undoStack().push(undo);
	}
}

bool ElementDataWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

QString ElementDataWidget::title() const
{
	return tr("Data");
}

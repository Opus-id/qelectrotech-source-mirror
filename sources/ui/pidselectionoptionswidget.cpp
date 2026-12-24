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
#include "pidselectionoptionswidget.h"

#include "elementoptionswidget.h"

#include <diagram.h>
#include <pidstatus.h>
#include <pidtooltip.h>
#include <qetgraphicsitem/element.h>

#include <QComboBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QTimer>
#include <QUndoStack>

#include <algorithm>

/**
	@brief PidSelectionOptionsWidget::PidSelectionOptionsWidget
	@param elements : the selected elements
	@param parent
*/
PidSelectionOptionsWidget::PidSelectionOptionsWidget(const QList<Element *> &elements, QWidget *parent) :
	PropertiesEditorWidget(parent)
{
	m_layout = new QFormLayout(this);
	setElements(elements);
}

/**
	@brief PidSelectionOptionsWidget::isWanted
	See the declaration
*/
bool PidSelectionOptionsWidget::isWanted(const QList<Element *> &elements)
{
	return std::any_of(elements.cbegin(), elements.cend(), &ElementOptionsWidget::hasOptions);
}

/**
	@brief PidSelectionOptionsWidget::setElements
	Edit @p elements
*/
void PidSelectionOptionsWidget::setElements(const QList<Element *> &elements)
{
	for (const auto &element : std::as_const(m_elements)) {
		if (element) {
			disconnect(element.data(), nullptr, this, nullptr);
		}
	}
	m_elements.clear();
	for (Element *element : elements) {
		m_elements << QPointer<Element>(element);
			//Undone, redone or changed elsewhere: the lists follow
		connect(element, &Element::optionChoicesChanged, this, &PidSelectionOptionsWidget::refreshLater);
		connect(element, &Element::symbolChanged, this, &PidSelectionOptionsWidget::refreshLater);
	}
	updateUi();
}

QList<Element *> PidSelectionOptionsWidget::elements() const
{
	QList<Element *> list;
	for (const auto &element : m_elements) {
		if (element) {
			list << element.data();
		}
	}
	return list;
}

	/// The elements which have a status of works
QList<Element *> PidSelectionOptionsWidget::withStatus() const
{
	QList<Element *> list;
	for (Element *element : elements()) {
		if (PidStatus::applies(element)) {
			list << element;
		}
	}
	return list;
}

/**
	@brief PidSelectionOptionsWidget::rows
	@return the lists to show, in the order of the section of one symbol
*/
QList<PidSelectionOptionsWidget::Row> PidSelectionOptionsWidget::rows()
{
	m_types.clear();
	QList<Row> list;
	const QList<Element *> edited = elements();
		//The type and the options: only what every symbol has. An electrical
		//symbol among them has no list of its types.
	if (!edited.isEmpty()
		&& std::all_of(edited.cbegin(), edited.cend(), &ElementOptionsWidget::hasOptions))
	{
		list << typeRow();
		list << optionRows();
	}
	if (!withStatus().isEmpty()) {
		list << statusRow();
	}
	return list;
}

/**
	@brief PidSelectionOptionsWidget::typeRow
	The symbols which can replace all the elements: those they have, when the
	others can take them, then the others of the folder of the first one
	(Element::otherTypes()). Asked to one element of each symbol only: a
	large selection has few of them, and Element::changeType() asks each
	element again.
*/
PidSelectionOptionsWidget::Row PidSelectionOptionsWidget::typeRow()
{
	Row row;
	row.key = typeKey();
	row.label = tr("Type:", "type of placed elements");

	QList<Element *> samples;
	QSet<QString> seen;
	for (Element *element : elements()) {
		const QString symbol = element->location().toString();
		if (!seen.contains(symbol)) {
			seen.insert(symbol);
			samples << element;
		}
	}
	row.mixed = samples.size() > 1;

	const auto byName = [](const ElementsLocation &a, const ElementsLocation &b) {
		return a.name().localeAwareCompare(b.name()) < 0;
	};
	QList<ElementsLocation> present;
	QSet<QUuid> present_uuids;
	for (Element *sample : std::as_const(samples))
	{
		const ElementsLocation location = sample->location();
		present_uuids.insert(location.uuid());
		const bool everywhere = std::all_of(samples.cbegin(), samples.cend(),
			[sample, &location](const Element *other) {
				return other == sample || other->canChangeLocationTo(location);
			});
		if (everywhere) {
			present << location;
		}
	}
		//A symbol of the selection and its file in the library are one type
	QList<ElementsLocation> all = present;
	for (const ElementsLocation &location : Element::otherTypes(samples)) {
		if (!present_uuids.contains(location.uuid())) {
			all << location;
		}
	}
	std::sort(all.begin(), all.end(), byName);

	const bool others = all.size() > (row.mixed ? 0 : 1);
	row.tool_tip = PidToolTip::wrapped(others
		? tr("The type of the symbols of the selection: another symbol of their folder, of the same size "
			 "and with the same terminals, can replace them all. Their places, their tags and what is "
			 "connected to them stay. Undo: Ctrl+Z.")
		: tr("No other symbol of their folder can replace all the symbols of the selection: "
			 "it takes the same size and the same terminals."));

	const ElementOptions::Choices choices = samples.first()->resolvedOptions();
	for (const ElementsLocation &location : std::as_const(all))
	{
		if (present.contains(location)) {
			row.present.insert(int(row.entries.size()));
		}
		row.entries << Entry{location.name(), int(m_types.size()),
							 ElementOptionsWidget::drawingIcon(location, choices, palette()), QString()};
		m_types << location;
	}
	return row;
}

/**
	@brief PidSelectionOptionsWidget::optionRows
	One list per option every element offers. Its values are drawn on the
	symbol of the first element, as in the "Options" menu of the folio.
*/
QList<PidSelectionOptionsWidget::Row> PidSelectionOptionsWidget::optionRows() const
{
	QList<Row> list;
	const QList<Element *> edited = elements();
	Element *first = edited.first();
	const ElementOptions::Choices resolved = first->resolvedOptions();
	for (const ElementOptions::Option &option : ElementOptionsWidget::sharedOptions(edited))
	{
		Row row;
		row.key = optionKey(option.name);
		row.label = tr("%1:", "label of the list of an option").arg(option.names.name(option.name));
		QSet<QString> held;
		for (const Element *element : edited) {
			held.insert(element->resolvedOptions().value(option.name));
		}
		row.mixed = held.size() > 1;
		for (const ElementOptions::Value &value : option.values)
		{
			if (held.contains(value.name)) {
				row.present.insert(int(row.entries.size()));
			}
			ElementOptions::Choices choices = resolved;
			choices.insert(option.name, value.name);
			const QString tool_tip = ElementOptionsWidget::valueToolTip(value, option.name);
			row.entries << Entry{value.names.name(value.name), value.name,
								 ElementOptionsWidget::drawingIcon(first->location(), choices, palette()),
								 tool_tip.isEmpty() ? QString() : PidToolTip::wrapped(tool_tip)};
		}
		list << row;
	}
	return list;
}

	/// The status of works, of the elements which have one
PidSelectionOptionsWidget::Row PidSelectionOptionsWidget::statusRow() const
{
	Row row;
	row.key = statusKey();
	row.label = tr("Status of works:");
	QSet<QString> held;
	for (const Element *element : withStatus()) {
		held.insert(element->optionChoices().value(PidStatus::option()));
	}
	row.mixed = held.size() > 1;
	for (const auto &status : PidStatus::statuses()) {
		if (held.contains(status.first)) {
			row.present.insert(int(row.entries.size()));
		}
		row.entries << Entry{status.second, status.first, QIcon(), QString()};
	}
	return row;
}

/**
	@brief PidSelectionOptionsWidget::updateUi
	Show the values the elements have now. The lists stay when the same are
	wanted: the one just used keeps the keyboard.
*/
void PidSelectionOptionsWidget::updateUi()
{
	QList<Row> wanted = rows();
	const bool same = std::equal(wanted.cbegin(), wanted.cend(), m_rows.cbegin(), m_rows.cend(),
								 [](const Row &a, const Row &b) {
		return a.key == b.key && a.label == b.label;
	});
	if (!same)
	{
		while (m_layout->rowCount()) {
			m_layout->removeRow(0);
		}
		for (Row &row : wanted)
		{
			row.list = new QComboBox(this);
			row.list->setObjectName(row.key);
			ElementOptionsWidget::showLargeDrawings(row.list);
			const QString key = row.key;
				//Only what the user picks: a list left alone changes nothing
			connect(row.list, &QComboBox::activated, this, [this, key](int index) {
				picked(key, index);
			});
			if (key == typeKey()) {
					//A long name must not widen the panel, and the drawing
					//with it, and the wheel must not swap the symbols
					//(eventFilter())
				row.list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
				row.list->setMinimumContentsLength(12);
				row.list->installEventFilter(this);
			}
			auto *label = new QLabel(row.label, this);
			label->setWordWrap(true);
			m_layout->addRow(label, row.list);
		}
	}
	else
	{
		for (int i = 0 ; i < wanted.size() ; ++i) {
			wanted[i].list = m_rows.at(i).list;
		}
	}
	m_rows = wanted;

	const QList<Element *> edited = elements();
	setEnabled(!edited.isEmpty() && edited.first()->diagram() && !edited.first()->diagram()->isReadOnly());
	for (const Row &row : std::as_const(m_rows)) {
		fillList(row);
	}
}

/**
	@brief PidSelectionOptionsWidget::fillList
	The value the elements share, among all in their order; or, when they
	differ, that they do, the values they have first, a line, then the others
*/
void PidSelectionOptionsWidget::fillList(const Row &row)
{
	QComboBox *list = row.list;
	const QSignalBlocker blocker(list);
	list->clear();
	list->setPlaceholderText(row.mixed ? tr("(several values)") : QString());
	const auto add = [list](const Entry &entry) {
		list->addItem(entry.icon, entry.text, entry.data);
		if (!entry.tool_tip.isEmpty()) {
			list->setItemData(list->count() - 1, entry.tool_tip, Qt::ToolTipRole);
		}
	};

	int current = -1;
	if (row.mixed)
	{
		for (int i = 0 ; i < row.entries.size() ; ++i) {
			if (row.present.contains(i)) add(row.entries.at(i));
		}
		if (!row.present.isEmpty() && row.present.size() < row.entries.size()) {
			list->insertSeparator(list->count());
		}
		for (int i = 0 ; i < row.entries.size() ; ++i) {
			if (!row.present.contains(i)) add(row.entries.at(i));
		}
	}
	else
	{
		for (int i = 0 ; i < row.entries.size() ; ++i) {
			add(row.entries.at(i));
			if (row.present.contains(i)) current = i;
		}
	}
	list->setCurrentIndex(current);

		//The list closed: what the value it shows means
	list->setToolTip(!row.tool_tip.isEmpty() ? row.tool_tip
					 : current >= 0 ? row.entries.at(current).tool_tip : QString());
		//Nothing to pick: one type only, the one they all have
	list->setEnabled(list->count() > (row.mixed ? 0 : 1));
	ElementOptionsWidget::fitPopup(list);
}

QComboBox *PidSelectionOptionsWidget::listOf(const QString &key) const
{
	for (const Row &row : m_rows) {
		if (row.key == key) return row.list;
	}
	return nullptr;
}

/**
	@brief PidSelectionOptionsWidget::picked
	Give the value picked to every symbol, in one undo step
	@param key : the row
	@param index : the line of its list
*/
void PidSelectionOptionsWidget::picked(const QString &key, int index)
{
	const QComboBox *list = listOf(key);
	const QList<Element *> edited = elements();
	if (!list || index < 0 || edited.isEmpty() || !edited.first()->diagram()) {
		return;
	}
	const QVariant value = list->itemData(index);
	if (!value.isValid()) {
		return;
	}
		//The lists show what the symbols have, whatever becomes of the change
	refreshLater();
	emit aboutToApply();

	if (key == typeKey())
	{
		const ElementsLocation location = m_types.value(value.toInt());
		if (!location.isNull() && Element::changeType(edited, location)) {
			emit applied();
		}
		return;
	}

	QUndoCommand *undo = nullptr;
	if (key == statusKey())
	{
		QList<QGraphicsItem *> items;
		for (Element *element : withStatus()) {
			items << element;
		}
		undo = PidStatus::change(items, value.toString());
	}
	else
	{
		undo = ElementOptionsWidget::choose(edited, key.mid(optionKey(QString()).size()), value.toString());
	}
	if (undo) {
		edited.first()->diagram()->undoStack().push(undo);
		emit applied();
	}
}

/**
	@brief PidSelectionOptionsWidget::refreshLater
	Read the elements again, once: a change or an undo changes them one after
	the other, and a list being used must not be filled under its own signal
*/
void PidSelectionOptionsWidget::refreshLater()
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
	@brief PidSelectionOptionsWidget::eventFilter
	The wheel never changes the type (ElementOptionsWidget::eventFilter())
*/
bool PidSelectionOptionsWidget::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::Wheel && watched == typeList()) {
		return true;
	}
	return PropertiesEditorWidget::eventFilter(watched, event);
}

QString PidSelectionOptionsWidget::title() const
{
	return tr("Type and options");
}

/**
	@brief PidSelectionOptionsWidget::setLiveEdit
	A value picked is applied at once, live or not
*/
bool PidSelectionOptionsWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

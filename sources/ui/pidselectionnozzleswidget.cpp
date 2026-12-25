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
#include "pidselectionnozzleswidget.h"

#include "diameterlist.h"
#include "elementnozzleswidget.h"
#include "pidvaluelist.h"

#include <diagram.h>
#include <pidtooltip.h>
#include <qetgraphicsitem/element.h>
#include <qetgraphicsitem/terminal.h>
#include <qetproject.h>
#include <undocommand/changenozzlediameterscommand.h>

#include <QComboBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QUndoStack>

#include <algorithm>

namespace {
const QList<NozzleLink> all_links{NozzleLink::Connection, NozzleLink::Size, NozzleLink::Mark};

	/// The nozzle @p name of @p element, or nullptr
Terminal *nozzleOf(const Element *element, const QString &name)
{
	for (Terminal *nozzle : ElementNozzlesWidget::nozzlesByName(element)) {
		if (nozzle->baseName() == name) {
			return nozzle;
		}
	}
	return nullptr;
}

	/// The name of the nozzle of @p element which gives the others what the
	/// link @p which says; empty for none
QString firstName(const Element *element, NozzleLink which)
{
	for (const Terminal *nozzle : ElementNozzlesWidget::nozzlesByName(element)) {
		if (which != NozzleLink::Size || !nozzle->followsPipe()) {
			return nozzle->baseName();
		}
	}
	return QString();
}

	/// The size @p nozzle has of its own, in inches for a thread given a DN
	/// before the threads existed
PipeDiameter ownSize(const Terminal *nozzle, const NozzleDiameters &diameters, PipeConnection::Type connection)
{
	return nozzle->followsPipe() ? PipeDiameter()
								 : PipeConnection::fitted(connection, diameters.value(nozzle->baseName()));
}

	/// That the nozzles differ, said in @p list in the width of its lines: in
	/// full, it would widen the panel, and narrow the drawing; its tool tip
	/// says it in full
void sayMixed(QComboBox *list)
{
	const QFontMetrics metrics = list->fontMetrics();
	int width = 0;
	for (int i = 0 ; i < list->count() ; ++i) {
		width = qMax(width, metrics.horizontalAdvance(list->itemText(i)));
	}
	list->setPlaceholderText(metrics.elidedText(PidValueList::severalValues(), Qt::ElideRight, width));
	const QString tip = list->toolTip();
	list->setToolTip(tip.isEmpty() ? PidValueList::severalValues()
								   : PidValueList::severalValues() + QLatin1Char('\n') + tip);
}
}

/**
	@brief PidSelectionNozzlesWidget::PidSelectionNozzlesWidget
	@param elements : the selected elements
	@param parent
*/
PidSelectionNozzlesWidget::PidSelectionNozzlesWidget(const QList<Element *> &elements, QWidget *parent) :
	PropertiesEditorWidget(parent)
{
	m_layout = new QGridLayout(this);
		//The size takes the room left
	m_layout->setColumnStretch(2, 1);
	setElements(elements);
}

/**
	@brief PidSelectionNozzlesWidget::sharedNames
	See the declaration
*/
QStringList PidSelectionNozzlesWidget::sharedNames(const QList<Element *> &elements)
{
	QStringList shared;
	for (int i = 0 ; i < elements.size() ; ++i)
	{
		QStringList names;
		for (const Terminal *nozzle : ElementNozzlesWidget::nozzlesByName(elements.at(i))) {
			names << nozzle->baseName();
		}
		if (i == 0) {
			shared = names;
			continue;
		}
		shared.erase(std::remove_if(shared.begin(), shared.end(), [&names](const QString &name) {
			return !names.contains(name);
		}), shared.end());
		if (shared.isEmpty()) {
			break;
		}
	}
	return shared;
}

/**
	@brief PidSelectionNozzlesWidget::isWanted
	See the declaration
*/
bool PidSelectionNozzlesWidget::isWanted(const QList<Element *> &elements)
{
	return !sharedNames(elements).isEmpty();
}

/**
	@brief PidSelectionNozzlesWidget::setElements
	Edit @p elements, forgetting what is pending
*/
void PidSelectionNozzlesWidget::setElements(const QList<Element *> &elements)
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
			//Undone, redone, changed elsewhere, or a new type (other nozzles)
		connect(element, &Element::nozzleDiametersChanged, this, &PidSelectionNozzlesWidget::refreshLater);
		connect(element, &Element::symbolChanged, this, &PidSelectionNozzlesWidget::refreshLater);
		if (!m_project && element->diagram()) {
			m_project = element->diagram()->project();
		}
	}
	if (m_project) {
		connect(m_project, &QETProject::pidCodificationChanged, this, &PidSelectionNozzlesWidget::refreshLater);
	}
	updateUi();
	showMessage(QStringList());
}

QList<Element *> PidSelectionNozzlesWidget::elements() const
{
	QList<Element *> list;
	for (const auto &element : m_elements) {
		if (element) {
			list << element.data();
		}
	}
	return list;
}

PidCodification PidSelectionNozzlesWidget::codification() const
{
	return m_project ? m_project->pidCodification() : PidCodification();
}

PidSelectionNozzlesWidget::Row *PidSelectionNozzlesWidget::rowOf(const QString &name)
{
	for (Row &row : m_rows) {
		if (row.name == name) {
			return &row;
		}
	}
	return nullptr;
}

/**
	@brief PidSelectionNozzlesWidget::buildRows
	Make the headers, with the links @p offered, and a line per nozzle of
	@p names, in place of those there are. The slots find their line by the
	name of its nozzle.
*/
void PidSelectionNozzlesWidget::buildRows(const QStringList &names, NozzleLinks offered)
{
		//First: a field which goes while it has the keyboard says it is left
	m_rows.clear();
	m_links.clear();
	m_message = nullptr;
	while (QLayoutItem *item = m_layout->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	m_offered = offered;
	if (names.isEmpty()) {
		return;
	}

	int column = 1;
	for (NozzleLink which : all_links)
	{
		QToolButton *link = nullptr;
		m_layout->addWidget(ElementNozzlesWidget::newHeader(which, offered.testFlag(which), &link, this),
							0, column++);
		if (link) {
			m_links.insert(which, link);
			connect(link, &QToolButton::clicked, this, [this, which](bool on) {
				m_clicked.insert(which, on);
				given();
			});
		}
	}

	int line = 1;
	for (const QString &name : names)
	{
		Row row;
		row.name = name;
		row.label = new QLabel(this);
		row.connection = new QComboBox(this);
		row.connection->setObjectName(QStringLiteral("connection_") + name);
		row.size = new QComboBox(this);
		row.size->setObjectName(QStringLiteral("size_") + name);
		DiameterList::setUp(row.size);
		row.mark = new QComboBox(this);
		row.mark->setObjectName(QStringLiteral("mark_") + name);

		connect(row.connection, &QComboBox::activated, this, [this, name](int index) {
			if (const Row *picked = rowOf(name)) {
				Given &value = m_given[name];
				value.connection = PipeConnection::Type(picked->connection->itemData(index).toInt());
				value.size_first = value.size.has_value();
				given();
			}
		});
		connect(row.mark, &QComboBox::activated, this, [this, name](int index) {
			if (const Row *picked = rowOf(name)) {
				m_given[name].mark = PipeConnection::MarkChoice(picked->mark->itemData(index).toInt());
				given();
			}
		});
			//Picked in the list, the first line of which is no size
		connect(row.size, &QComboBox::activated, this, [this, name]() {
			if (const Row *picked = rowOf(name)) {
				Given &value = m_given[name];
				value.size = picked->size->lineEdit()->text();
				value.size_first = false;
				given();
			}
		});
		connect(row.size->lineEdit(), &QLineEdit::textEdited, this, [this, name]() {
			if (Row *edited = rowOf(name)) {
				edited->typed = true;
			}
		});
		connect(row.size->lineEdit(), &QLineEdit::editingFinished, this, [this, name]() { sizeLeft(name); });

		m_layout->addWidget(row.label, line, 0);
		m_layout->addWidget(row.connection, line, 1);
		m_layout->addWidget(row.size, line, 2);
		m_layout->addWidget(row.mark, line, 3);
		++line;
		m_rows << row;
	}
	m_message = new QLabel(this);
	m_message->setObjectName(QStringLiteral("nozzle_message"));
	m_message->setWordWrap(true);
	m_message->hide();
	m_layout->addWidget(m_message, line, 0, 1, 4);
}

/**
	@brief PidSelectionNozzlesWidget::sizeLeft
	The size of the nozzle @p name is left: given when one was typed, even the
	one shown, which its line then takes as with one symbol. A text typed then
	emptied where none was shown gives nothing.
*/
void PidSelectionNozzlesWidget::sizeLeft(const QString &name)
{
	Row *row = rowOf(name);
	if (!row) {
		return;
	}
	const QString text = row->size->lineEdit()->text().trimmed();
	const bool untouched = (!row->typed && text == row->shown) || (text.isEmpty() && row->shown.isEmpty());
	row->typed = false;
	if (untouched) {
		return;
	}
	Given &value = m_given[name];
	value.size = text;
	value.size_first = false;
	given();
}

/**
	@brief PidSelectionNozzlesWidget::linkedNow
	See the declaration
*/
NozzleLinks PidSelectionNozzlesWidget::linkedNow() const
{
	NozzleLinks linked;
	const QList<Element *> edited = elements();
	for (NozzleLink which : all_links)
	{
		if (!m_offered.testFlag(which)) {
			continue;
		}
		const auto clicked = m_clicked.constFind(which);
		const bool on = clicked != m_clicked.constEnd()
				? clicked.value()
				: std::all_of(edited.cbegin(), edited.cend(), [which](const Element *element) {
					return !element->unlinkedNozzles().testFlag(which)
							&& ElementNozzlesWidget::alike(element, which);
				});
		linked.setFlag(which, on);
	}
	return linked;
}

/**
	@brief PidSelectionNozzlesWidget::stateOf
	See the declaration
	@param element
	@param linked : the links linked, see linkedNow()
	@param codes : the codification of the project
	@param notes : what is to be said of the sizes, each once
*/
PidSelectionNozzlesWidget::State PidSelectionNozzlesWidget::stateOf(
		Element *element, NozzleLinks linked, const PidCodification &codes, QStringList *notes) const
{
	State state;
	state.diameters = element->nozzleDiameters();
	state.connections = element->nozzleConnections();
	state.marks = element->nozzleMarks();
	state.unlinked = element->unlinkedNozzles();
	for (auto it = m_clicked.cbegin() ; it != m_clicked.cend() ; ++it) {
		state.unlinked.setFlag(it.key(), !it.value());
	}

	const QList<Terminal *> nozzles = ElementNozzlesWidget::nozzlesByName(element);
	const auto say = [notes](const QString &note) {
		if (notes && !note.isEmpty() && !notes->contains(note)) {
			*notes << note;
		}
	};
	const auto connection_of = [&state](const Terminal *nozzle) {
		return state.connections.value(nozzle->baseName(), nozzle->symbolConnection());
	};
	const auto sized = [element](const Terminal *nozzle) {
		return !nozzle->followsPipe() && !element->isReducer();
	};
		//What its symbol gives a nozzle is not kept
	const auto put_size = [&state](const Terminal *nozzle, const PipeDiameter &size) {
		if (!size.isSet() || size == nozzle->symbolDiameter()) {
			state.diameters.remove(nozzle->baseName());
		} else {
			state.diameters.insert(nozzle->baseName(), size);
		}
	};
	const auto give_connection = [&](const Terminal *nozzle, PipeConnection::Type connection) {
		const PipeDiameter own = ownSize(nozzle, state.diameters, connection_of(nozzle));
		if (connection == nozzle->symbolConnection()) {
			state.connections.remove(nozzle->baseName());
		} else {
			state.connections.insert(nozzle->baseName(), connection);
		}
			//It has the size of its line, whatever its connection
		if (nozzle->followsPipe()) {
			return;
		}
			//A size the new connection does not take
		const PipeDiameter before = own.isSet() ? own : nozzle->symbolDiameter();
		QString said;
		const PipeDiameter size = ElementNozzlesWidget::sizeIn(connection, before, codes, &said);
		say(said);
		if (size != before) {
			put_size(nozzle, size);
		}
	};
	QSet<QString> typed;
	const auto give_size = [&](const Terminal *nozzle, const QString &text) {
		PipeDiameter size;
		QString said;
		if (sized(nozzle) && ElementNozzlesWidget::readSize(text, connection_of(nozzle), codes, &size, &said)) {
			put_size(nozzle, size);
			typed.insert(nozzle->baseName());
		}
		say(said);
	};

	for (const Terminal *nozzle : nozzles)
	{
		const Given value = m_given.value(nozzle->baseName());
		if (value.size && value.size_first) {
			give_size(nozzle, *value.size);
		}
		if (value.connection) {
			give_connection(nozzle, *value.connection);
		}
		if (value.size && !value.size_first) {
			give_size(nozzle, *value.size);
		}
		if (value.mark) {
			if (*value.mark == PipeConnection::MarkChoice::Project) {
				state.marks.remove(nozzle->baseName());
			} else {
				state.marks.insert(nozzle->baseName(), *value.mark);
			}
		}
	}

		//The first nozzle gives the others what is linked, when it was just
		//given it or the link was just made
	const auto gives = [&](NozzleLink which, bool changed) {
		return linked.testFlag(which) && (changed || m_clicked.contains(which));
	};
	const QString first_name = firstName(element, NozzleLink::Connection);
	const Given first_given = m_given.value(first_name);
	if (gives(NozzleLink::Connection, first_given.connection.has_value())) {
		for (const Terminal *nozzle : nozzles) {
			if (nozzle->baseName() != first_name) {
				give_connection(nozzle, connection_of(nozzles.constFirst()));
			}
		}
	}
	if (gives(NozzleLink::Mark, first_given.mark.has_value())) {
		for (const Terminal *nozzle : nozzles) {
			if (state.marks.contains(first_name)) {
				state.marks.insert(nozzle->baseName(), state.marks.value(first_name));
			} else {
				state.marks.remove(nozzle->baseName());
			}
		}
	}
		//After the connections, which may have changed the sizes
	const QString sized_name = firstName(element, NozzleLink::Size);
	if (const Terminal *first = nozzleOf(element, sized_name))
	{
		const bool changed = state.diameters.value(sized_name) != element->nozzleDiameters().value(sized_name);
		if (gives(NozzleLink::Size, changed || typed.contains(sized_name)))
		{
				//Its own size; just linked, else the one it has of its symbol
				//or of its pipe
			PipeDiameter size = ownSize(first, state.diameters, connection_of(first));
			if (!size.isSet() && !changed && !typed.contains(sized_name)) {
				size = first->diameter();
			}
			for (const Terminal *nozzle : nozzles) {
				if (nozzle->baseName() != sized_name) {
					give_size(nozzle, size.text(codes.locale()));
				}
			}
		}
	}

		//What the nozzles of equipment give the pipes without a size
	const NozzleDiameters before = element->nozzleDiameters();
	for (const Terminal *nozzle : nozzles)
	{
		const PipeDiameter now = state.diameters.value(nozzle->baseName(), nozzle->symbolDiameter());
		const PipeDiameter was = before.value(nozzle->baseName(), nozzle->symbolDiameter());
		if (sized(nozzle) && now.isSet() && (now != was || typed.contains(nozzle->baseName()))) {
			state.sizes << qMakePair(nozzle, now);
		}
	}
	return state;
}

/**
	@brief PidSelectionNozzlesWidget::change
	See the declaration
*/
QUndoCommand *PidSelectionNozzlesWidget::change(QStringList *notes) const
{
	if (m_given.isEmpty() && m_clicked.isEmpty()) {
		return nullptr;
	}
	const PidCodification codes = codification();
	const NozzleLinks linked = linkedNow();
	auto *undo = new QUndoCommand(tr("Change the nozzles of the selected symbols"));
	QList<FillUnsizedPipesCommand::NozzleSize> sizes;
	for (Element *element : elements())
	{
		const State state = stateOf(element, linked, codes, notes);
		sizes << state.sizes;
		if (state.diameters == element->nozzleDiameters() && state.connections == element->nozzleConnections()
			&& state.marks == element->nozzleMarks() && state.unlinked == element->unlinkedNozzles()) {
			continue;
		}
		auto *command = new ChangeNozzleDiametersCommand(element, state.diameters, state.connections,
														 state.marks, undo);
		command->setUnlinked(state.unlinked);
	}
	const QList<FillUnsizedPipesCommand::Fill> fills = FillUnsizedPipesCommand::plan(sizes, notes);
	if (!fills.isEmpty()) {
		new FillUnsizedPipesCommand(fills, undo);
	}
	if (!undo->childCount()) {
		delete undo;
		return nullptr;
	}
	return undo;
}

QUndoCommand *PidSelectionNozzlesWidget::associatedUndo() const
{
	return change(nullptr);
}

/**
	@brief PidSelectionNozzlesWidget::apply
	Give the symbols what is pending, as one undo step
*/
void PidSelectionNozzlesWidget::apply()
{
	if (m_given.isEmpty() && m_clicked.isEmpty()) {
		return;
	}
	const QList<Element *> edited = elements();
	Diagram *diagram = edited.isEmpty() ? nullptr : edited.first()->diagram();
	QStringList notes;
	QUndoCommand *undo = diagram ? change(&notes) : nullptr;
	m_given.clear();
	m_clicked.clear();
	if (undo) {
		diagram->undoStack().push(undo);
	}
	showRows();
	showMessage(notes);
}

void PidSelectionNozzlesWidget::given()
{
	if (m_live_edit) {
		apply();
		return;
	}
	QStringList notes;
	delete change(&notes);
	showRows();
	showMessage(notes);
}

/**
	@brief PidSelectionNozzlesWidget::showRows
	Show in the lists what the nozzles have, once given what is pending
*/
void PidSelectionNozzlesWidget::showRows()
{
	const QList<Element *> edited = elements();
	if (edited.isEmpty() || m_rows.isEmpty()) {
		return;
	}
	const PidCodification codes = codification();
	const QLocale locale = codes.locale();
	const NozzleLinks linked = linkedNow();
	QList<State> states;
	for (Element *element : edited) {
		states << stateOf(element, linked, codes, nullptr);
	}
	const QList<PipeDiameter> all_sizes = codes.nozzleSizes();

	for (Row &row : m_rows)
	{
		QSet<int> connections, marks;
			//The sizes of their own, then those they have, of their pipe too
		QSet<QString> sizes, seen;
		QSet<QString> labels;
		QString label, label_tip;
		bool follows = false, reducer = false;
		for (int i = 0 ; i < edited.size() ; ++i)
		{
			const Terminal *nozzle = nozzleOf(edited.at(i), row.name);
			if (!nozzle) {
				continue;
			}
			const State &state = states.at(i);
			const auto connection = state.connections.value(row.name, nozzle->symbolConnection());
			connections.insert(int(connection));
			marks.insert(int(state.marks.value(row.name, PipeConnection::MarkChoice::Project)));
			const QString size = ownSize(nozzle, state.diameters, connection).text(locale);
			sizes.insert(size);
				//Its size just emptied, not applied yet: nothing to say
			const bool emptied = size.isEmpty() && !nozzle->followsPipe()
					&& edited.at(i)->nozzleDiameters().contains(row.name);
			seen.insert(!size.isEmpty() ? size : emptied ? QString() : nozzle->diameterText());
			follows = follows || nozzle->followsPipe();
			reducer = reducer || edited.at(i)->isReducer();
			label = ElementNozzlesWidget::labelOf(nozzle, &label_tip);
			labels.insert(label);
		}
			//The large side of one, the small one of another: its name
		row.label->setText(labels.size() == 1 ? label
											  : ElementNozzlesWidget::tr("%1:", "label of the DN of a nozzle")
												.arg(row.name));
		row.label->setToolTip(labels.size() == 1 ? label_tip : QString());

		const auto leads = [&edited, &row, linked](NozzleLink which) {
			return !linked.testFlag(which) || firstName(edited.first(), which) == row.name;
		};

		QList<PidValueList::Entry> entries;
		QSet<int> present;
		for (PipeConnection::Type type : PipeConnection::all()) {
			if (connections.contains(int(type))) {
				present.insert(int(entries.size()));
			}
			entries << PidValueList::Entry{PipeConnection::name(type), int(type), QIcon(), QString()};
		}
		PidValueList::fill(row.connection, entries, present, connections.size() > 1);
		if (connections.size() > 1) {
			sayMixed(row.connection);
		}
		row.connection->setEnabled(leads(NozzleLink::Connection));

		entries.clear();
		present.clear();
		for (const auto &choice : ElementNozzlesWidget::markChoices()) {
			if (marks.contains(int(choice.second))) {
				present.insert(int(entries.size()));
			}
			entries << PidValueList::Entry{choice.first, int(choice.second), QIcon(), QString()};
		}
		PidValueList::fill(row.mark, entries, present, marks.size() > 1, ElementNozzlesWidget::markToolTip());
		if (marks.size() > 1) {
			sayMixed(row.mark);
		}
		row.mark->setEnabled(leads(NozzleLink::Mark));

			//No size, then the sizes the connections of them all take
		entries.clear();
		present.clear();
		entries << PidValueList::Entry{DiameterList::noSize(), QVariant(), QIcon(), QString()};
		for (const PipeDiameter &size : all_sizes)
		{
			const bool taken = std::all_of(connections.cbegin(), connections.cend(), [&size](int type) {
				return PipeConnection::allows(PipeConnection::Type(type), size);
			});
			if (taken) {
				entries << PidValueList::Entry{size.text(locale), QVariant(), QIcon(),
											   DiameterList::threadNominalText(size, locale)};
			}
		}
		for (int i = 0 ; i < entries.size() ; ++i) {
			if (sizes.contains(i ? entries.at(i).text : QString())) {
				present.insert(i);
			}
		}
		const QString shown = sizes.size() == 1 ? *sizes.cbegin() : QString();
		PidValueList::offer(row.size, entries, present, sizes.size() > 1);
		QLineEdit *edit = row.size->lineEdit();
		{
			const QSignalBlocker blocker(edit);
			edit->setText(shown);
				//In grey, what the nozzles have without a size of their own
			edit->setPlaceholderText(seen.size() == 1 ? *seen.cbegin() : PidValueList::severalValues());
		}
		row.shown = shown;
		row.typed = false;
		row.size->setEnabled(!follows && !reducer && leads(NozzleLink::Size));
		row.size->setToolTip(follows ? ElementNozzlesWidget::followsToolTip()
							 : reducer ? PidToolTip::wrapped(tr("The size of a side of a reducer is given with "
																"this reducer selected alone."))
									   : DiameterList::threadNominalText(PipeDiameter::fromText(shown), locale));
	}

	for (auto it = m_links.cbegin() ; it != m_links.cend() ; ++it) {
		const QSignalBlocker blocker(it.value());
		it.value()->setChecked(linked.testFlag(it.key()));
		it.value()->setIcon(ElementNozzlesWidget::linkIcon(linked.testFlag(it.key())));
	}
}

void PidSelectionNozzlesWidget::showMessage(const QStringList &notes)
{
	if (m_message) {
		m_message->setText(notes.join(QLatin1Char('\n')));
		m_message->setVisible(!notes.isEmpty());
	}
}

QString PidSelectionNozzlesWidget::message() const
{
	return m_message ? m_message->text() : QString();
}

/**
	@brief PidSelectionNozzlesWidget::updateUi
	Read the symbols again, forgetting what is pending; the lines are made
	again when the nozzles or the links are others: the list just used keeps
	the keyboard
*/
void PidSelectionNozzlesWidget::updateUi()
{
	m_given.clear();
	m_clicked.clear();
	const QList<Element *> edited = elements();
	const QStringList names = sharedNames(edited);
	NozzleLinks offered;
	for (NozzleLink which : all_links)
	{
		if (names.isEmpty()) {
			break;
		}
		const QString first = firstName(edited.first(), which);
		offered.setFlag(which, std::all_of(edited.cbegin(), edited.cend(), [which, &first](const Element *element) {
			return ElementNozzlesWidget::hasLink(element, which) && firstName(element, which) == first;
		}));
	}
	QStringList built;
	for (const Row &row : std::as_const(m_rows)) {
		built << row.name;
	}
	if (built != names || m_offered != offered) {
		buildRows(names, offered);
	}
	setEnabled(!edited.isEmpty() && edited.first()->diagram() && !edited.first()->diagram()->isReadOnly());
	showRows();
	emit refreshed();
}

/**
	@brief PidSelectionNozzlesWidget::refreshLater
	Read the symbols again, once: a change or an undo changes them one after
	the other
*/
void PidSelectionNozzlesWidget::refreshLater()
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

QComboBox *PidSelectionNozzlesWidget::connectionFor(const QString &name) const
{
	for (const Row &row : m_rows) {
		if (row.name == name) return row.connection;
	}
	return nullptr;
}

QComboBox *PidSelectionNozzlesWidget::sizeFor(const QString &name) const
{
	for (const Row &row : m_rows) {
		if (row.name == name) return row.size;
	}
	return nullptr;
}

QComboBox *PidSelectionNozzlesWidget::markFor(const QString &name) const
{
	for (const Row &row : m_rows) {
		if (row.name == name) return row.mark;
	}
	return nullptr;
}

QString PidSelectionNozzlesWidget::title() const
{
	return ElementNozzlesWidget::tr("Nozzles");
}

bool PidSelectionNozzlesWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

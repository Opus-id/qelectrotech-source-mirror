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
#include "elementnozzleswidget.h"

#include "../diagram.h"
#include "../diagramevent/diagrameventaddelement.h"
#include "../pidcodification.h"
#include "../pidtooltip.h"
#include "../properties/terminaldata.h"
#include "../qeticons.h"
#include "../qetproject.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../undocommand/changenozzlediameterscommand.h"
#include "../utils/qetutils.h"
#include "diameterlist.h"
#include "pipepropertieswidget.h"

#include <algorithm>

#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QToolButton>
#include <QToolTip>

namespace {
	/// @p link exists and is linked
bool linked(const QToolButton *link)
{
	return link && link->isChecked();
}
}

/**
	@brief ElementNozzlesWidget::nozzlesByName
	See the declaration. The terminals of an element come in the order of
	their place in its symbol, from the top then from the left.
*/
QList<Terminal *> ElementNozzlesWidget::nozzlesByName(const Element *element)
{
	QList<Terminal *> nozzles;
	if (!element) {
		return nozzles;
	}
	for (Terminal *terminal : element->terminals()) {
		if (terminal->medium() == TerminalData::Pipe && !terminal->baseName().isEmpty()) {
			nozzles << terminal;
		}
	}
	std::stable_sort(nozzles.begin(), nozzles.end(), [](const Terminal *a, const Terminal *b) {
		return QETUtils::naturalLessThan(a->baseName(), b->baseName());
	});
	return nozzles;
}

/**
	@brief ElementNozzlesWidget::hasLink
	See the declaration. A valve, a tee have no link of the size: their
	nozzles have the size of the line; the two sides of a reducer differ by
	nature.
*/
bool ElementNozzlesWidget::hasLink(const Element *element, NozzleLink which)
{
	const QList<Terminal *> named = nozzlesByName(element);
	if (which != NozzleLink::Size) {
		return named.size() >= 2;
	}
	return !named.isEmpty() && !element->isReducer()
			&& std::count_if(named.cbegin(), named.cend(), [](const Terminal *terminal) {
				return !terminal->followsPipe();
			}) >= 2;
}

/**
	@brief ElementNozzlesWidget::alike
	See the declaration
*/
bool ElementNozzlesWidget::alike(const Element *element, NozzleLink which)
{
	const Terminal *first = nullptr;
	for (const Terminal *terminal : nozzlesByName(element))
	{
		if (which == NozzleLink::Size && terminal->followsPipe()) {
			continue;
		}
		if (!first) {
			first = terminal;
			continue;
		}
		const bool same = which == NozzleLink::Connection ? terminal->connection() == first->connection()
						: which == NozzleLink::Mark ? terminal->markChoice() == first->markChoice()
													: terminal->diameter() == first->diameter();
		if (!same) {
			return false;
		}
	}
	return true;
}

/**
	@brief ElementNozzlesWidget::labelOf
	See the declaration. A reducer which says its large side: the sides,
	which say something, its names in the tool tip (step 10-h, E2).
*/
QString ElementNozzlesWidget::labelOf(const Terminal *nozzle, QString *tip)
{
	if (const Terminal *large = nozzle->reducerLargeSide()) {
		if (tip) {
			*tip = PidToolTip::wrapped(
				tr("Nozzle %1 of the reducer, on the large or small side of its drawing.").arg(nozzle->baseName()));
		}
		return large == nozzle ? tr("Large side:", "a nozzle of a reducer")
							   : tr("Small side:", "a nozzle of a reducer");
	}
	return tr("%1:", "label of the DN of a nozzle").arg(nozzle->baseName());
}

/**
	@brief ElementNozzlesWidget::markChoices
	See the declaration. Short words: the list must not widen the panel; its
	tool tip says what it is (markToolTip()).
*/
QList<QPair<QString, PipeConnection::MarkChoice>> ElementNozzlesWidget::markChoices()
{
	return {{tr("Project", "drawing of the connection of a nozzle"), PipeConnection::MarkChoice::Project},
			{tr("Always", "drawing of the connection of a nozzle"), PipeConnection::MarkChoice::Always},
			{tr("Never", "drawing of the connection of a nozzle"), PipeConnection::MarkChoice::Never}};
}

QString ElementNozzlesWidget::markToolTip()
{
	return PidToolTip::wrapped(tr("Drawing of the connection: whether it is drawn at the end of the "
								  "nozzle. Project: as the P&ID properties of the project say, which list "
								  "the connections drawn. A connection \"Not specified\" is never drawn."));
}

QString ElementNozzlesWidget::followsToolTip()
{
	return PidToolTip::wrapped(tr("This nozzle has the size of its line: the size is given to "
								  "the pipe line."));
}

/**
	@brief ElementNozzlesWidget::newHeader
	See the declaration
*/
QWidget *ElementNozzlesWidget::newHeader(NozzleLink which, bool with_link, QToolButton **link, QWidget *parent)
{
	QString text, tip, name;
	switch (which)
	{
		case NozzleLink::Connection:
			text = tr("Connection", "header of a column of the nozzles");
			tip = tr("Same connection for all the nozzles: linked, in blue, "
					 "the first nozzle gives its connection to the others.");
			name = QStringLiteral("same_connection");
			break;
		case NozzleLink::Size:
			text = tr("Size", "header of a column of the nozzles");
			tip = tr("Same size for all the nozzles: linked, in blue, the "
					 "first nozzle gives its size to the others.");
			name = QStringLiteral("same_size");
			break;
		case NozzleLink::Mark:
			text = tr("Drawing", "header of a column of the nozzles");
			tip = tr("Same drawing of the connection for all the nozzles: "
					 "linked, in blue, the first nozzle gives its drawing to "
					 "the others.");
			name = QStringLiteral("same_mark");
			break;
	}
	auto *cell = new QWidget(parent);
	auto *row = new QHBoxLayout(cell);
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(2);
	row->addWidget(new QLabel(text, cell));
	*link = nullptr;
	if (with_link)
	{
		auto *button = new QToolButton(cell);
		button->setObjectName(name);
		button->setCheckable(true);
		button->setAutoRaise(true);
		button->setIcon(linkIcon(false));
			//Read by a screen reader; an icon only, not to widen the panel
		button->setText(tip);
		button->setToolButtonStyle(Qt::ToolButtonIconOnly);
		button->setToolTip(PidToolTip::wrapped(tip));
		row->addWidget(button);
		*link = button;
	}
	row->addStretch(1);
	return cell;
}

/**
	@brief ElementNozzlesWidget::sizesOf
	See the declaration
*/
QList<PipeDiameter> ElementNozzlesWidget::sizesOf(PipeConnection::Type connection, const PidCodification &codes)
{
	QList<PipeDiameter> sizes = codes.nozzleSizes();
	sizes.erase(std::remove_if(sizes.begin(), sizes.end(), [connection](const PipeDiameter &size) {
		return !PipeConnection::allows(connection, size);
	}), sizes.end());
	return sizes;
}

/**
	@brief ElementNozzlesWidget::readSize
	See the declaration
*/
bool ElementNozzlesWidget::readSize(const QString &typed, PipeConnection::Type connection,
									const PidCodification &codes, PipeDiameter *size, QString *message)
{
	bool ok = false;
	const QString text = typed.trimmed();
	const QLocale locale = codes.locale();
	const PipeDiameter diameter = PipeDiameter::fromText(
				text, PipeConnection::kinds(connection).constFirst(), &ok);
	message->clear();
	if (ok && !PipeConnection::allows(connection, diameter)) {
		*message = tr("%1 does not name a nozzle of this connection (%2).")
				   .arg(text, PipeConnection::name(connection));
		return false;
	}
	if (ok && codes.acceptsForNozzle(diameter)) {
		*size = diameter;
		return true;
	}
		//A size the lists have not: the nearest one of its kind
	const PipeDiameter near = ok ? PidCodification::nearest(diameter, sizesOf(connection, codes))
								 : PipeDiameter();
	if (near.isSet()) {
		*size = near;
		*message = tr("%1 → %2: the nearest size of the lists of the project.")
				   .arg(text, near.text(locale));
		return true;
	}
	*message = tr("%1 is not in the lists of diameters of the project (P&ID properties "
				  "of the project, Codification).").arg(text);
	return false;
}

/**
	@brief ElementNozzlesWidget::sizeIn
	See the declaration
*/
PipeDiameter ElementNozzlesWidget::sizeIn(PipeConnection::Type connection, const PipeDiameter &diameter,
										  const PidCodification &codes, QString *message)
{
	message->clear();
	if (PipeConnection::allows(connection, diameter)) {
		return diameter;
	}
	const QLocale locale = codes.locale();
	QList<PipeDiameter> joined;
	for (const PipeDiameter &size : sizesOf(connection, codes)) {
		if (codes.compare(diameter, size) == PidCodification::DiameterMatch::Same) {
			joined << size;
		}
	}
	if (joined.size() == 1) {
		*message = tr("%1 → %2: the size the materials of the project give it.")
				   .arg(diameter.text(locale), joined.constFirst().text(locale));
		return joined.constFirst();
	}
	*message = tr("%1 does not name a nozzle of this connection (%2): the nozzle "
				  "has no size of its own.")
			   .arg(diameter.text(locale), PipeConnection::name(connection));
	return PipeDiameter();
}

/**
	@brief ElementNozzlesWidget::linkIcon
	See the declaration. Two icons of the theme, not the On and Off states
	of one: an icon of the theme follows a change of theme, light or dark
*/
QIcon ElementNozzlesWidget::linkIcon(bool linked)
{
	return linked ? QET::Icons::ChainLinked : QET::Icons::ChainBroken;
}

/**
	@brief ElementNozzlesWidget::ElementNozzlesWidget
	@param element : the element whose nozzles are edited
	@param parent
*/
ElementNozzlesWidget::ElementNozzlesWidget(Element *element, QWidget *parent) :
	AbstractElementPropertiesEditorWidget(parent)
{
	m_layout = new QGridLayout(this);
		//The size takes the room left
	m_layout->setColumnStretch(2, 1);
	setElement(element);
}

/**
	@brief ElementNozzlesWidget::hasNozzles
	@param element
	@return true if @p element has a named nozzle: a diameter is kept by the
	name of its nozzle
*/
bool ElementNozzlesWidget::hasNozzles(const Element *element)
{
	if (!element) {
		return false;
	}
	const QList<Terminal *> terminals = element->terminals();
	return std::any_of(terminals.cbegin(), terminals.cend(), [](const Terminal *terminal) {
		return terminal->medium() == TerminalData::Pipe && !terminal->baseName().isEmpty();
	});
}

/**
	@brief ElementNozzlesWidget::setElement
	Edit the nozzles of @p element: one field per named nozzle
	@param element
*/
void ElementNozzlesWidget::setElement(Element *element)
{
	if (m_element) {
		disconnect(m_element, &Element::nozzleDiametersChanged, this, &ElementNozzlesWidget::updateUi);
	}
	m_element = element;
	buildFields();
	updateUi();
		//Undone, redone or changed elsewhere: the fields follow
	if (m_element) {
		connect(m_element, &Element::nozzleDiametersChanged, this, &ElementNozzlesWidget::updateUi);
	}
}

/**
	@brief ElementNozzlesWidget::buildFields
	Make one field per named nozzle, by name (nozzlesByName()): the first
	nozzle, which gives its values to the others, is the first by name
*/
void ElementNozzlesWidget::buildFields()
{
		//Every item of the grid is a widget (a header is one, with its
		//layout inside)
	while (QLayoutItem *item = m_layout->takeAt(0)) {
		delete item->widget();
		delete item;
	}
	m_fields.clear();
	m_same_connection = nullptr;
	m_same_size = nullptr;
	m_same_mark = nullptr;
	m_message = nullptr;
	if (!m_element) {
		return;
	}

		//The headers, even without a link: the columns are named alike
	const QList<Terminal *> named = nozzlesByName(m_element);
	m_same_connection = addHeader(1, NozzleLink::Connection);
	m_same_size = addHeader(2, NozzleLink::Size);
	m_same_mark = addHeader(3, NozzleLink::Mark);

	const PidCodification codification = projectCodification();
		//Counted here: the row count of a grid never goes down once its
		//items are taken away
	int row = 1;
	for (const Terminal *terminal : named)
	{
		const QString name = terminal->baseName();
		auto *connection = new QComboBox(this);
		connection->setObjectName(QStringLiteral("connection_list"));
		for (PipeConnection::Type type : PipeConnection::all()) {
			connection->addItem(PipeConnection::name(type), int(type));
		}
		auto *mark = new QComboBox(this);
		mark->setObjectName(QStringLiteral("mark_list"));
		for (const auto &choice : markChoices()) {
			mark->addItem(choice.first, int(choice.second));
		}
		mark->setToolTip(markToolTip());
		auto *list = new QComboBox(this);
			//A nozzle has no material: the DN, then the outside diameters
		DiameterList::setUp(list, codification.nozzleSizes(), codification.locale());
		QLineEdit *edit = list->lineEdit();
		const bool follows = terminal->followsPipe();
		QToolButton *follow = nullptr;
		if (!follows) {
				//An icon only: a word would widen the panel, and narrow the
				//drawing with it (the text is read by a screen reader)
			follow = new QToolButton(this);
			follow->setObjectName(QStringLiteral("follow_pipe"));
			follow->setText(tr("Follow the pipe"));
				//"Refresh": the nozzle is brought up to date with its line
		follow->setIcon(QET::Icons::ViewRefresh);
			follow->setToolButtonStyle(Qt::ToolButtonIconOnly);
			follow->setAutoRaise(true);
			follow->setToolTip(PidToolTip::wrapped(tr("Follow the pipe: empty the size of this nozzle, which has "
								  "the size of its line again. No pipe changes.")));
		}
		const Field field{name, terminal->symbolDiameter(), terminal->symbolConnection(),
						  connection, mark, list, edit, terminal, follows, follow};
		if (field.follows) {
			list->setToolTip(followsToolTip());
		}
			//A value given, not a field only entered and left: the size it
			//has gives its line this size back (resizedSides()). Connected
			//before what applies it, so that it is known then. Not Enter
			//alone, which goes from line to line (PidEnterKey).
		const auto typed = [this, name]() { m_typed.insert(name); };
		connect(edit, &QLineEdit::textEdited, this, typed);
		connect(list, &QComboBox::activated, this, typed);
		const auto applied = [this, field]() {
			if (field.follows || !checkField(field)) {
				return;
			}
			if (linked(m_same_size) && isFirstSized(field)) {
				copySizeOfFirst();
			}
			if (m_live_edit) {
				apply();
			}
		};
		connect(edit, &QLineEdit::editingFinished, this, applied);
		connect(list, &QComboBox::activated, this, applied);
		connect(connection, &QComboBox::activated, this, [this, field]() {
			connectionPicked(field);
			const bool copies = linked(m_same_connection) && isFirst(field);
			if (copies) {
				copyConnectionOfFirst();
			}
				//Its size may have become the one its connection takes
			if (linked(m_same_size) && (copies || isFirstSized(field))) {
				copySizeOfFirst();
			}
			if (m_live_edit) {
				apply();
			}
		});
		connect(mark, &QComboBox::activated, this, [this, field]() {
			if (linked(m_same_mark) && isFirst(field)) {
				copyMarkOfFirst();
			}
			if (m_live_edit) {
				apply();
			}
		});
			//Its thread tells its DN when the mouse rests on it
		list->installEventFilter(this);
		edit->installEventFilter(this);
			//In columns under the headers
		QString tip;
		auto *label = new QLabel(labelOf(terminal, &tip), this);
		label->setObjectName(QStringLiteral("nozzle_name"));
		label->setToolTip(tip);
		m_layout->addWidget(label, row, 0);
		m_layout->addWidget(connection, row, 1);
		m_layout->addWidget(list, row, 2);
		m_layout->addWidget(mark, row, 3);
		if (follow) {
			connect(follow, &QToolButton::clicked, this, [this, field]() { followPipe(field); });
			m_layout->addWidget(follow, row, 4);
		}
		++row;
		m_fields.append(field);
	}
	m_message = new QLabel(this);
	m_message->setObjectName(QStringLiteral("nozzle_message"));
	m_message->setWordWrap(true);
	m_layout->addWidget(m_message, row, 0, 1, 5);

	showLinks();
}

/**
	@brief ElementNozzlesWidget::addHeader
	See the declaration
*/
QToolButton *ElementNozzlesWidget::addHeader(int column, NozzleLink which)
{
	QToolButton *link = nullptr;
	QWidget *cell = newHeader(which, hasLink(m_element, which), &link, this);
	if (link)
	{
			//A click is the user's: unlinked, it stays so (chosenUnlinked())
		connect(link, &QToolButton::toggled, this, [this, link, which](bool on) {
			link->setIcon(linkIcon(on));
			m_unlinked.setFlag(which, !on);
			sameToggled();
		});
	}
	m_layout->addWidget(cell, 0, column);
	return link;
}

/**
	@brief ElementNozzlesWidget::showLinks
	See the declaration
*/
void ElementNozzlesWidget::showLinks()
{
	const NozzleLinks unlinked = m_element ? m_element->unlinkedNozzles() : NozzleLinks();
	m_unlinked = unlinked;
	const auto show = [&unlinked](QToolButton *link, NozzleLink which, bool alike) {
		if (!link) {
			return;
		}
		const QSignalBlocker blocker(link);
		link->setChecked(alike && !unlinked.testFlag(which));
			//Blocked, toggled() does not change the icon
		link->setIcon(linkIcon(link->isChecked()));
	};
	show(m_same_connection, NozzleLink::Connection, m_same_connection && alike(m_element, NozzleLink::Connection));
	show(m_same_size, NozzleLink::Size, m_same_size && alike(m_element, NozzleLink::Size));
	show(m_same_mark, NozzleLink::Mark, m_same_mark && alike(m_element, NozzleLink::Mark));
	updateLinkedFields();
}

/**
	@brief ElementNozzlesWidget::chosenUnlinked
	See the declaration
*/
NozzleLinks ElementNozzlesWidget::chosenUnlinked() const
{
		//Only the links the element shows: a symbol of another type may
		//have kept one it has not
	NozzleLinks unlinked;
	if (m_same_connection && m_unlinked.testFlag(NozzleLink::Connection))
		unlinked |= NozzleLink::Connection;
	if (m_same_size && m_unlinked.testFlag(NozzleLink::Size))
		unlinked |= NozzleLink::Size;
	if (m_same_mark && m_unlinked.testFlag(NozzleLink::Mark))
		unlinked |= NozzleLink::Mark;
	return unlinked;
}

/**
	@brief ElementNozzlesWidget::isFirst
	See the declaration
*/
bool ElementNozzlesWidget::isFirst(const Field &field) const
{
	return !m_fields.isEmpty() && m_fields.constFirst().name == field.name;
}

/**
	@brief ElementNozzlesWidget::firstSized
	See the declaration
*/
const ElementNozzlesWidget::Field *ElementNozzlesWidget::firstSized() const
{
	for (const Field &field : m_fields) {
		if (!field.follows) {
			return &field;
		}
	}
	return nullptr;
}

/**
	@brief ElementNozzlesWidget::isFirstSized
	See the declaration
*/
bool ElementNozzlesWidget::isFirstSized(const Field &field) const
{
	const Field *first = firstSized();
	return first && first->name == field.name;
}

/**
	@brief ElementNozzlesWidget::copyConnectionOfFirst
	See the declaration
*/
void ElementNozzlesWidget::copyConnectionOfFirst()
{
	if (m_fields.size() < 2) {
		return;
	}
	const Field &first = m_fields.constFirst();
	for (int i = 1 ; i < m_fields.size() ; ++i)
	{
		const Field &field = m_fields.at(i);
		{
			const QSignalBlocker blocker(field.connection);
			field.connection->setCurrentIndex(first.connection->currentIndex());
		}
		connectionPicked(field);
	}
}

/**
	@brief ElementNozzlesWidget::copyMarkOfFirst
	See the declaration
*/
void ElementNozzlesWidget::copyMarkOfFirst()
{
	if (m_fields.size() < 2) {
		return;
	}
	const Field &first = m_fields.constFirst();
	for (int i = 1 ; i < m_fields.size() ; ++i)
	{
		const QSignalBlocker blocker(m_fields.at(i).mark);
		m_fields.at(i).mark->setCurrentIndex(first.mark->currentIndex());
	}
}

/**
	@brief ElementNozzlesWidget::copySizeOfFirst
	See the declaration
*/
void ElementNozzlesWidget::copySizeOfFirst()
{
	const Field *first = firstSized();
	if (!first) {
		return;
	}
		//Its own size, else the one it has (of its symbol, of its pipe)
	QString text = first->edit->text().trimmed();
	if (text.isEmpty()) {
		text = first->edit->placeholderText();
	}
	for (const Field &field : std::as_const(m_fields))
	{
			//A nozzle which follows its pipe takes no size
		if (field.follows || field.name == first->name) {
			continue;
		}
		{
			const QSignalBlocker blocker(field.edit);
			field.edit->setText(text);
		}
		checkField(field);
	}
}

/**
	@brief ElementNozzlesWidget::sameToggled
	See the declaration
*/
void ElementNozzlesWidget::sameToggled()
{
	if (linked(m_same_connection)) {
		copyConnectionOfFirst();
	}
	if (linked(m_same_mark)) {
		copyMarkOfFirst();
	}
		//After the connection, which may have changed the sizes
	if (linked(m_same_size)) {
		copySizeOfFirst();
	}
	updateLinkedFields();
		//Unlinked too: the element keeps it (chosenUnlinked())
	if (m_live_edit) {
		apply();
	}
}

/**
	@brief ElementNozzlesWidget::updateLinkedFields
	See the declaration
*/
void ElementNozzlesWidget::updateLinkedFields()
{
	const bool same_connection = linked(m_same_connection);
	const bool same_mark = linked(m_same_mark);
	const bool same_size = linked(m_same_size);
	const Field *sized = firstSized();
	for (int i = 0 ; i < m_fields.size() ; ++i)
	{
		const Field &field = m_fields.at(i);
		if (i > 0) {
			field.connection->setEnabled(!same_connection);
			field.mark->setEnabled(!same_mark);
		}
			//Never the size of a nozzle which follows its pipe
		field.list->setEnabled(!field.follows && !(same_size && sized->name != field.name));
	}
}

/**
	@brief ElementNozzlesWidget::projectCodification
	@return the codification of the project of the element, which has the
	lists of diameters; an empty one without a project
*/
PidCodification ElementNozzlesWidget::projectCodification() const
{
	if (m_element && m_element->diagram() && m_element->diagram()->project()) {
		return m_element->diagram()->project()->pidCodification();
	}
	return PidCodification();
}

/**
	@brief ElementNozzlesWidget::checkField
	See the declaration
*/
bool ElementNozzlesWidget::checkField(const Field &field)
{
	const PidCodification codification = projectCodification();
	PipeDiameter size;
	QString said;
	const bool read = readSize(field.edit->text(), pickedConnection(field), codification, &size, &said);
	m_message->setText(said);
	if (!read) {
		showField(field);
		return false;
	}
		//Written as the lists write it, d110 as Ø 110: in the dialog too,
		//where nothing is applied before Apply
	const QSignalBlocker blocker(field.edit);
	field.edit->setText(size.text(codification.locale()));
	return true;
}

/**
	@brief ElementNozzlesWidget::threadToolTip
	See the declaration
*/
QString ElementNozzlesWidget::threadToolTip(const QString &name) const
{
	for (const Field &field : m_fields)
	{
		if (field.name != name) {
			continue;
		}
			//What is typed, else what it has without a value of its own
		QString text = field.edit->text().trimmed();
		if (text.isEmpty()) {
			text = field.edit->placeholderText();
		}
		const PipeDiameter diameter = PipeDiameter::fromText(
					text, PipeConnection::kinds(pickedConnection(field)).constFirst());
		return DiameterList::threadNominalText(diameter, projectCodification().locale());
	}
	return QString();
}

/**
	@brief ElementNozzlesWidget::eventFilter
	The mouse resting on the size of a nozzle: a thread tells its DN, else
	the tool tip of the list, if any, is shown as before
*/
bool ElementNozzlesWidget::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::ToolTip)
	{
		for (const Field &field : std::as_const(m_fields))
		{
			if (watched != field.list && watched != field.edit) {
				continue;
			}
			const QString tip = threadToolTip(field.name);
			if (tip.isEmpty()) {
				break;
			}
			QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), tip,
							   static_cast<QWidget *>(watched));
			return true;
		}
	}
	return AbstractElementPropertiesEditorWidget::eventFilter(watched, event);
}

/**
	@brief ElementNozzlesWidget::message
	See the declaration
*/
QString ElementNozzlesWidget::message() const
{
	return m_message ? m_message->text() : QString();
}

/**
	@brief ElementNozzlesWidget::showField
	Show in @p field the diameter the element gives its nozzle
*/
void ElementNozzlesWidget::showField(const Field &field)
{
	const NozzleDiameters diameters = m_element->nozzleDiameters();
	const QLocale locale = projectCodification().locale();
	const PipeConnection::Type connection = field.terminal->connection();
	{
		const QSignalBlocker connection_blocker(field.connection);
		field.connection->setCurrentIndex(field.connection->findData(int(connection)));
	}
	{
		const QSignalBlocker mark_blocker(field.mark);
		field.mark->setCurrentIndex(field.mark->findData(int(field.terminal->markChoice())));
	}
	DiameterList::fill(field.list, sizesFor(field), locale);
	const QSignalBlocker blocker(field.edit);
		//A DN given to a thread before the threads existed: in inches
	const PipeDiameter own = PipeConnection::fitted(connection, diameters.value(field.name));
	field.edit->setText(own.text(locale));
		//The list on the size shown: else the field left, the list takes
		//this size as if it were chosen there (activated), which would give
		//it to the line of a reducer again
	const int shown = field.list->findText(field.edit->text());
	if (shown >= 0) {
		const QSignalBlocker list_blocker(field.list);
		field.list->setCurrentIndex(shown);
	}
		//In grey, what the nozzle has without a value of its own: the
		//diameter of its symbol, else that of its pipe, which it follows,
		//written as the project writes the size of this pipe
	field.edit->setPlaceholderText(field.terminal->diameterText());
		//What it shows is what the element has: nothing typed left
	m_typed.remove(field.name);
		//A size of its own, which the symbol does not give: emptied, it
		//would have the one of its symbol, not of its line
	if (field.follow) {
		field.follow->setVisible(diameters.contains(field.name) && !field.symbol_diameter.isSet());
	}
}

/**
	@brief ElementNozzlesWidget::updateUi
	Show in each field the diameter the element gives its nozzle
*/
void ElementNozzlesWidget::updateUi()
{
	if (!m_element) {
		return;
	}
	for (const Field &field : std::as_const(m_fields)) {
		showField(field);
	}
		//Undone, redone: the links as the element has them now
	showLinks();
}

/**
	@brief ElementNozzlesWidget::chosen
	@return the diameters of the element with those of the fields, which
	replace the ones of the same names; a field the project refuses changes
	nothing
*/
NozzleDiameters ElementNozzlesWidget::chosen() const
{
	if (!m_element) {
		return {};
	}
	const PidCodification codification = projectCodification();
	NozzleDiameters diameters = m_element->nozzleDiameters();
	for (const Field &field : m_fields)
	{
			//It has the size of its line: none is kept for it
		if (field.follows) {
			diameters.remove(field.name);
			continue;
		}
		bool ok = false;
		const PipeConnection::Type connection = pickedConnection(field);
		const PipeDiameter diameter = PipeDiameter::fromText(
					field.edit->text(), PipeConnection::kinds(connection).constFirst(), &ok);
		if (!ok || !codification.acceptsForNozzle(diameter)
			|| !PipeConnection::allows(connection, diameter)) {
			continue;
		}
			//The one of the symbol is kept only if its connection takes it
			//not: then the element has none, which is no diameter
		if (!diameter.isSet() || diameter == field.symbol_diameter) {
			diameters.remove(field.name);
		} else {
			diameters.insert(field.name, diameter);
		}
	}
	return diameters;
}

/**
	@brief ElementNozzlesWidget::chosenConnections
	See the declaration
*/
NozzleConnections ElementNozzlesWidget::chosenConnections() const
{
	if (!m_element) {
		return {};
	}
	NozzleConnections connections = m_element->nozzleConnections();
	for (const Field &field : m_fields)
	{
		const PipeConnection::Type connection = pickedConnection(field);
		if (connection == field.symbol_connection) {
			connections.remove(field.name);
		} else {
			connections.insert(field.name, connection);
		}
	}
	return connections;
}

/**
	@brief ElementNozzlesWidget::chosenMarks
	See the declaration
*/
NozzleMarks ElementNozzlesWidget::chosenMarks() const
{
	if (!m_element) {
		return {};
	}
	NozzleMarks marks = m_element->nozzleMarks();
	for (const Field &field : m_fields)
	{
		const auto choice = PipeConnection::MarkChoice(field.mark->currentData().toInt());
		if (choice == PipeConnection::MarkChoice::Project) {
			marks.remove(field.name);
		} else {
			marks.insert(field.name, choice);
		}
	}
	return marks;
}

/**
	@brief ElementNozzlesWidget::pickedConnection
	See the declaration
*/
PipeConnection::Type ElementNozzlesWidget::pickedConnection(const Field &field)
{
	return PipeConnection::Type(field.connection->currentData().toInt());
}

/**
	@brief ElementNozzlesWidget::sizesFor
	See the declaration
*/
QList<PipeDiameter> ElementNozzlesWidget::sizesFor(const Field &field) const
{
	return sizesOf(pickedConnection(field), projectCodification());
}

/**
	@brief ElementNozzlesWidget::connectionPicked
	See the declaration
*/
void ElementNozzlesWidget::connectionPicked(const Field &field)
{
	const PidCodification codification = projectCodification();
	const QLocale locale = codification.locale();
	const PipeConnection::Type connection = pickedConnection(field);
	DiameterList::fill(field.list, sizesFor(field), locale);
		//It has the size of its line, whatever its connection
	if (field.follows) {
		m_message->clear();
		return;
	}
		//The diameter of the field, else the one of the symbol
	PipeDiameter diameter = PipeDiameter::fromText(field.edit->text());
	if (!diameter.isSet()) {
		diameter = field.symbol_diameter;
	}
	QString said;
	const PipeDiameter size = sizeIn(connection, diameter, codification, &said);
	m_message->setText(said);
	if (PipeConnection::allows(connection, diameter)) {
		return;
	}
	const QSignalBlocker blocker(field.edit);
	field.edit->setText(size.text(locale));
}

/**
	@brief ElementNozzlesWidget::fieldFor
	@param name : the name of a nozzle
	@return its field, or nullptr
*/
QLineEdit *ElementNozzlesWidget::fieldFor(const QString &name) const
{
	for (const Field &field : m_fields) {
		if (field.name == name) return field.edit;
	}
	return nullptr;
}

/**
	@brief ElementNozzlesWidget::connectionFor
	See the declaration
*/
QComboBox *ElementNozzlesWidget::connectionFor(const QString &name) const
{
	for (const Field &field : m_fields) {
		if (field.name == name) return field.connection;
	}
	return nullptr;
}

/**
	@brief ElementNozzlesWidget::markFor
	See the declaration
*/
QComboBox *ElementNozzlesWidget::markFor(const QString &name) const
{
	for (const Field &field : m_fields) {
		if (field.name == name) return field.mark;
	}
	return nullptr;
}

/**
	@brief ElementNozzlesWidget::resizedSides
	See the declaration
*/
QList<const ElementNozzlesWidget::Field *> ElementNozzlesWidget::resizedSides(
		const NozzleDiameters &diameters) const
{
	QList<const Field *> sides;
	if (!m_element || !m_element->isReducer()) {
		return sides;
	}
	const NozzleDiameters before = m_element->nozzleDiameters();
	for (const Field &field : m_fields)
	{
		if (field.follows) {
			continue;
		}
			//The one of the symbol when the element keeps none
		const PipeDiameter now = diameters.value(field.name, field.symbol_diameter);
		const PipeDiameter was = before.value(field.name, field.symbol_diameter);
			//The size it has, typed again: given to its line again
		const bool again = m_typed.contains(field.name);
		if (!now.isSet() || (now == was && !again) || field.terminal->nearestPipes().isEmpty()) {
			continue;
		}
		sides << &field;
	}
	return sides;
}

/**
	@brief ElementNozzlesWidget::filledSizes
	See the declaration
*/
QList<FillUnsizedPipesCommand::NozzleSize> ElementNozzlesWidget::filledSizes(
		const NozzleDiameters &diameters) const
{
	QList<FillUnsizedPipesCommand::NozzleSize> sizes;
		//A side of a reducer gives its size to its whole line (resizedSides())
	if (!m_element || m_element->isReducer()) {
		return sizes;
	}
	const NozzleDiameters before = m_element->nozzleDiameters();
	for (const Field &field : m_fields)
	{
		if (field.follows || !field.terminal) {
			continue;
		}
		const PipeDiameter now = diameters.value(field.name, field.symbol_diameter);
		const PipeDiameter was = before.value(field.name, field.symbol_diameter);
		if (!now.isSet() || (now == was && !m_typed.contains(field.name))) {
			continue;
		}
		sizes << qMakePair(field.terminal, now);
	}
	return sizes;
}

/**
	@brief ElementNozzlesWidget::associatedUndo
	@return the undo command giving the element the diameters of the fields,
	or nullptr when they are those it has. A side of a reducer given a size
	of its own gives it to its line in the same step (resizedSides()); the
	size it has, typed again, gives its line this size back, the element
	unchanged, or nothing if the line has it. What was typed is then known
	no more (m_typed).
*/
QUndoCommand *ElementNozzlesWidget::associatedUndo() const
{
	if (!m_element) {
		return nullptr;
	}
	const NozzleDiameters diameters = chosen();
	const NozzleConnections connections = chosenConnections();
	const NozzleMarks marks = chosenMarks();
	const NozzleLinks unlinked = chosenUnlinked();
	const bool unchanged = diameters == m_element->nozzleDiameters()
			&& connections == m_element->nozzleConnections()
			&& marks == m_element->nozzleMarks()
			&& unlinked == m_element->unlinkedNozzles();
	const QList<const Field *> sides = resizedSides(diameters);
		//The pipes without a size of the lines of the nozzles of equipment
		//given a size (step 5l-1aa)
	QStringList filled_notes;
	const QList<FillUnsizedPipesCommand::Fill> fills
			= FillUnsizedPipesCommand::plan(filledSizes(diameters), &filled_notes);
	m_typed.clear();
	if (unchanged && sides.isEmpty() && fills.isEmpty()) {
		return nullptr;
	}
	QUndoCommand *step = sides.isEmpty() && fills.isEmpty() ? nullptr : new QUndoCommand();
	auto *change = unchanged ? nullptr
							 : new ChangeNozzleDiametersCommand(m_element, diameters, connections,
																marks, step);
	if (change) {
		change->setUnlinked(unlinked);
	}
	if (!step) {
		return change;
	}
	if (!fills.isEmpty()) {
		auto *fill = new FillUnsizedPipesCommand(fills, step);
		step->setText(change ? change->text() : fill->text());
		if (m_message) {
			m_message->setText(filled_notes.join(QLatin1Char('\n')));
		}
		return step;
	}
	step->setText(change ? change->text() : tr("Give the size of a reducer to its line"));
	const QLocale locale = projectCodification().locale();
	QStringList said;
	for (const Field *field : sides)
	{
			//A thread gives its line the DN of the fixed table
		PipeDiameter size = diameters.value(field->name, field->symbol_diameter);
		if (size.isThread()) {
			size = size.threadNominal();
		}
			//Read as the page of a pipe reads a size typed, with its questions
		PipePropertiesWidget page(field->terminal->nearestPipes(),
								  const_cast<ElementNozzlesWidget *>(this));
		page.hide();
		if (m_chooser) {
			page.setChooser(m_chooser);
		}
		page.sizeLineIn(size.text(locale), step);
		const QString message = page.diameterMessage();
		if (!message.isEmpty() && !said.contains(message)) {
			said << message;
		}
	}
	if (m_message && !said.isEmpty()) {
		m_message->setText(said.join(QLatin1Char('\n')));
	}
		//Typed again on a line which has this size: nothing to undo
	if (!step->childCount()) {
		delete step;
		return nullptr;
	}
	return step;
}

/**
	@brief ElementNozzlesWidget::followPipe
	See the declaration
*/
void ElementNozzlesWidget::followPipe(const Field &field)
{
	const bool all = linked(m_same_size) && isFirstSized(field);
	for (const Field &emptied : std::as_const(m_fields))
	{
		if (emptied.follows || (emptied.name != field.name && !all)) {
			continue;
		}
		{
			const QSignalBlocker blocker(emptied.edit);
			emptied.edit->clear();
		}
		m_typed.remove(emptied.name);
		if (emptied.follow) {
			emptied.follow->hide();
		}
	}
	m_message->clear();
	if (m_live_edit) {
		apply();
	}
}

/**
	@brief ElementNozzlesWidget::followButtonFor
	See the declaration
*/
QToolButton *ElementNozzlesWidget::followButtonFor(const QString &name) const
{
	for (const Field &field : m_fields) {
		if (field.name == name) return field.follow;
	}
	return nullptr;
}

/**
	@brief ElementNozzlesWidget::apply
	Give the element the diameters of the fields, with undo
*/
void ElementNozzlesWidget::apply()
{
	if (!m_element || !m_element->diagram()) {
		return;
	}
		//The symbol being placed: set as it is, for every copy, no undo; no
		//pipe joins it yet (step 9b-2e)
	if (DiagramEventAddElement *tool = DiagramEventAddElement::placing(m_element)) {
		tool->tuneNozzles(chosen(), chosenConnections(), chosenMarks(), chosenUnlinked());
		m_typed.clear();
		return;
	}
	if (QUndoCommand *undo = associatedUndo()) {
		m_element->diagram()->undoStack().push(undo);
	}
}

/**
	@brief ElementNozzlesWidget::setLiveEdit
	Live, a value is applied when its field is left (apply())
	@param live_edit
	@return true: this tab can be live
*/
bool ElementNozzlesWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

/**
	@brief ElementNozzlesWidget::title
	@return the title of the tab
*/
QString ElementNozzlesWidget::title() const
{
	return tr("Nozzles");
}

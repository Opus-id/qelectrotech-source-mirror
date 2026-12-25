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
#include "pidselectioncommentwidget.h"

#include "elementcommentwidget.h"
#include "pidvaluelist.h"

#include <diagram.h>
#include <piddataoptions.h>
#include <qetgraphicsitem/element.h>
#include <qetinformation.h>
#include <undocommand/changeelementinformationcommand.h>

#include <QEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSet>
#include <QSignalBlocker>
#include <QTimer>
#include <QUndoStack>
#include <QVBoxLayout>

/**
	@brief PidSelectionCommentWidget::PidSelectionCommentWidget
	@param elements : the selected elements
	@param parent
*/
PidSelectionCommentWidget::PidSelectionCommentWidget(const QList<Element *> &elements, QWidget *parent) :
	PropertiesEditorWidget(parent)
{
		//The fields of one symbol, in the same order
	auto *layout = new QVBoxLayout(this);
	QLineEdit *slope = ElementCommentWidget::newSlopeField(this);
	QPlainTextEdit *comment = ElementCommentWidget::newCommentField(this);
	QLineEdit *notes = ElementCommentWidget::newNotesField(this);
	m_notes_label = new QLabel(tr("Tag on the other side"), this);
	layout->addWidget(slope);
	layout->addWidget(comment);
	layout->addWidget(m_notes_label);
	layout->addWidget(notes);

	m_lines = {Line{QETInformation::PID_SLOPE, slope, QString(), slope->placeholderText()},
			   Line{QETInformation::ELMT_COMMENT, comment, QString(), QString()},
			   Line{QETInformation::ELMT_NOTES, notes, QString(), QString()}};
	connect(slope, &QLineEdit::editingFinished, this, &PidSelectionCommentWidget::fieldDone);
	connect(notes, &QLineEdit::editingFinished, this, &PidSelectionCommentWidget::fieldDone);
		//Applied when it is left, as a line edit is when its editing ends
	comment->installEventFilter(this);
	setElements(elements);
}

/**
	@brief PidSelectionCommentWidget::sharedKeys
	See the declaration. The tag on the other side goes with the comment, as
	with one symbol.
*/
QStringList PidSelectionCommentWidget::sharedKeys(const QList<Element *> &elements)
{
	if (elements.isEmpty()) {
		return QStringList();
	}
	bool slope = true, comment = true, notes = true;
	for (const Element *element : elements)
	{
		if (!ElementCommentWidget::isWanted(element)) {
			return QStringList();
		}
		slope = slope && ElementCommentWidget::showsSlope(element);
		comment = comment && ElementCommentWidget::showsInformation(element, QETInformation::ELMT_COMMENT);
		notes = notes && ElementCommentWidget::showsInformation(element, QETInformation::ELMT_NOTES);
	}
	QStringList keys;
	if (slope) keys << QETInformation::PID_SLOPE;
	if (comment) keys << QETInformation::ELMT_COMMENT;
	if (comment && notes) keys << QETInformation::ELMT_NOTES;
	return keys;
}

/**
	@brief PidSelectionCommentWidget::isWanted
	See the declaration
*/
bool PidSelectionCommentWidget::isWanted(const QList<Element *> &elements)
{
	return !sharedKeys(elements).isEmpty();
}

/**
	@brief PidSelectionCommentWidget::setElements
	See the declaration
*/
void PidSelectionCommentWidget::setElements(const QList<Element *> &elements)
{
	for (Element *element : this->elements()) {
		disconnect(element, nullptr, this, nullptr);
	}
	m_elements.clear();
	for (Element *element : elements) {
		m_elements << QPointer<Element>(element);
			//Undone, redone, changed elsewhere, or a new type
		connect(element, &Element::elementInfoChange, this, &PidSelectionCommentWidget::refreshLater);
		connect(element, &Element::symbolChanged, this, &PidSelectionCommentWidget::refreshLater);
	}
	updateUi();
}

QList<Element *> PidSelectionCommentWidget::elements() const
{
	QList<Element *> list;
	for (const auto &element : m_elements) {
		if (element) {
			list << element.data();
		}
	}
	return list;
}

QString PidSelectionCommentWidget::textOf(const QWidget *field)
{
	if (auto *comment = qobject_cast<const QPlainTextEdit *>(field)) {
		return comment->toPlainText();
	}
	return static_cast<const QLineEdit *>(field)->text();
}

void PidSelectionCommentWidget::setTextOf(QWidget *field, const QString &text, const QString &placeholder)
{
	const QSignalBlocker blocker(field);
		//Set again only when it differs, the cursor staying where it is
	const bool differs = textOf(field) != text;
	if (auto *comment = qobject_cast<QPlainTextEdit *>(field)) {
		if (differs) comment->setPlainText(text);
		comment->setPlaceholderText(placeholder);
	} else if (auto *edit = qobject_cast<QLineEdit *>(field)) {
		if (differs) edit->setText(text);
		edit->setPlaceholderText(placeholder);
	}
}

/**
	@brief PidSelectionCommentWidget::updateUi
	Show what the symbols share, in the fields they all have
*/
void PidSelectionCommentWidget::updateUi()
{
	const QList<Element *> edited = elements();
	m_keys = sharedKeys(edited);
	setEnabled(!edited.isEmpty() && edited.first()->diagram() && !edited.first()->diagram()->isReadOnly());
	for (Line &line : m_lines)
	{
		QSet<QString> held;
		for (const Element *element : edited) {
			held.insert(element->elementInformations().value(line.key).toString());
		}
		setTextOf(line.field, held.size() == 1 ? *held.cbegin() : QString(),
				  held.size() > 1 ? PidValueList::severalValues() : line.hint);
		line.shown = textOf(line.field);
		line.field->setVisible(m_keys.contains(line.key));
	}
	m_notes_label->setVisible(m_keys.contains(QETInformation::ELMT_NOTES));
	emit refreshed();
}

/**
	@brief PidSelectionCommentWidget::associatedUndo
	@return the change the fields touched make, or nullptr, under a step of
	its own, which is never joined to the one before
*/
QUndoCommand *PidSelectionCommentWidget::associatedUndo() const
{
	QMap<QString, QString> typed;
	for (const Line &line : m_lines) {
		const QString text = textOf(line.field);
		if (m_keys.contains(line.key) && text != line.shown) {
			typed.insert(line.key, text.trimmed());
		}
	}
	if (typed.isEmpty()) {
		return nullptr;
	}

	QMap<QPointer<Element>, QPair<DiagramContext, DiagramContext>> changes;
	QList<Element *> slopes;
	for (Element *element : elements())
	{
		const DiagramContext old_information = element->elementInformations();
		DiagramContext information = old_information;
		for (auto it = typed.cbegin() ; it != typed.cend() ; ++it) {
				//A field left empty adds no information the symbol did not have
			if (!it.value().isEmpty() || old_information.contains(it.key())) {
				information.addValue(it.key(), it.value());
			}
		}
		if (information == old_information) {
			continue;
		}
		changes.insert(QPointer<Element>(element), qMakePair(old_information, information));
		if (PidDataOptions::needsSlopeText(element, old_information, information)) {
			slopes << element;
		}
	}
	if (changes.isEmpty()) {
		return nullptr;
	}
	auto *undo = new QUndoCommand(m_keys.contains(QETInformation::ELMT_COMMENT)
								  ? tr("Change the comment of the selected symbols")
								  : tr("Change the slope of the selected symbols"));
	new ChangeElementInformationCommand(changes, undo);
	for (Element *element : std::as_const(slopes)) {
		PidDataOptions::addTextCommand(element, QETInformation::PID_SLOPE, undo);
	}
	return undo;
}

/**
	@brief PidSelectionCommentWidget::apply
	Give the symbols the fields touched, as one undo step
*/
void PidSelectionCommentWidget::apply()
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
	refreshLater();
	emit applied();
}

	/// A field is left: it is applied when live
void PidSelectionCommentWidget::fieldDone()
{
	if (m_live_edit) {
		apply();
	}
}

bool PidSelectionCommentWidget::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::FocusOut) {
		fieldDone();
	}
	return PropertiesEditorWidget::eventFilter(watched, event);
}

/**
	@brief PidSelectionCommentWidget::refreshLater
	Read the symbols again, once: a change or an undo changes them one after
	the other
*/
void PidSelectionCommentWidget::refreshLater()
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
	@brief PidSelectionCommentWidget::fieldOf
	See the declaration
*/
QWidget *PidSelectionCommentWidget::fieldOf(const QString &key) const
{
	for (const Line &line : m_lines) {
		if (line.key == key && m_keys.contains(key)) {
			return line.field;
		}
	}
	return nullptr;
}

QString PidSelectionCommentWidget::title() const
{
	return m_keys == QStringList(QETInformation::PID_SLOPE) ? tr("Slope") : tr("Comment");
}

bool PidSelectionCommentWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	return true;
}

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
#include "pidenterkey.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QKeyEvent>
#include <QLineEdit>
#include <QScrollArea>
#include <QTimer>

#include <cstdlib>

/**
	@brief PidEnterKey::install
	See the declaration
*/
void PidEnterKey::install(QWidget *panel)
{
	new PidEnterKey(panel);
}

PidEnterKey::PidEnterKey(QWidget *panel) :
	QObject(panel),
	m_panel(panel)
{
		//A field does not use Enter: once it has applied its text, the key goes
		//up to the panel, whichever section it stands in
	panel->installEventFilter(this);
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) {
		focusChanged(now);
	});
}

namespace {
	/// The text field @p widget is or holds, nullptr when it has none
QLineEdit *textOf(QWidget *widget)
{
	if (auto *list = qobject_cast<QComboBox *>(widget)) {
		return list->lineEdit();
	}
	return qobject_cast<QLineEdit *>(widget);
}
}

/**
	@brief PidEnterKey::focusChanged
	Hear Enter before the field which takes the keyboard, and before the list
	of what it proposes, open while one types
*/
void PidEnterKey::focusChanged(QWidget *now)
{
	if (!now || !m_panel->isAncestorOf(now)) {
		return;
	}
	const QLineEdit *edit = textOf(now);
	if (edit || qobject_cast<QComboBox *>(now) || qobject_cast<QCheckBox *>(now)) {
		now->installEventFilter(this);
	}
	if (edit && edit->completer()) {
		edit->completer()->popup()->installEventFilter(this);
	}
}

bool PidEnterKey::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() != QEvent::KeyPress) {
		return QObject::eventFilter(watched, event);
	}
	const auto *key = static_cast<QKeyEvent *>(event);
	const Qt::KeyboardModifiers others = key->modifiers() & ~(Qt::ShiftModifier | Qt::KeypadModifier);
	if ((key->key() != Qt::Key_Return && key->key() != Qt::Key_Enter) || others) {
		return QObject::eventFilter(watched, event);
	}
	auto *widget = qobject_cast<QWidget *>(watched);
	moveLater(!(key->modifiers() & Qt::ShiftModifier));
	if (widget == m_panel) {
		return true;
	}
		//The list of proposals still takes the one chosen, and closes
	if (!m_panel->isAncestorOf(widget)) {
		return false;
	}
		//A text field still applies what is typed
	return !textOf(widget);
}

/**
	@brief PidEnterKey::moveLater
	Move once the change is done. The sections read the items again after a
	change, in the next turn of the events, which would take the selection of
	the text away; a line made then is shown in the turn after.
*/
void PidEnterKey::moveLater(bool down)
{
	QWidget *from = m_panel->focusWidget();
	if (m_pending || !from) {
		return;
	}
	m_pending = true;
	m_from = from;
	m_from_name = from->objectName();
	m_from_rect = rectOf(from);
	QTimer::singleShot(0, this, [this, down]() {
		QTimer::singleShot(0, this, [this, down]() {
			m_pending = false;
			move(down);
		});
	});
}

/**
	@brief PidEnterKey::fields
	@return the fields of the panel which can be edited now
*/
QList<QWidget *> PidEnterKey::fields() const
{
	QList<QWidget *> list;
	for (QWidget *widget : m_panel->findChildren<QWidget *>())
	{
		const auto *edit = qobject_cast<QLineEdit *>(widget);
		const bool field = (edit && !edit->isReadOnly())
				|| qobject_cast<QComboBox *>(widget)
				|| qobject_cast<QCheckBox *>(widget)
				|| qobject_cast<QAbstractSpinBox *>(widget);
			//The text of a list or of a spin box is a part of it
		const QWidget *parent = widget->parentWidget();
		if (field && widget->isVisible() && widget->isEnabled() && widget->focusPolicy() != Qt::NoFocus
			&& !qobject_cast<const QComboBox *>(parent) && !qobject_cast<const QAbstractSpinBox *>(parent)) {
			list << widget;
		}
	}
	return list;
}

	/// The place of @p widget in the panel
QRect PidEnterKey::rectOf(const QWidget *widget) const
{
	return QRect(widget->mapTo(m_panel, QPoint(0, 0)), widget->size());
}

/**
	@brief PidEnterKey::move
	Go to the field of the next line, or of the one before
*/
void PidEnterKey::move(bool down)
{
		//The user, or the change, went elsewhere meanwhile
	QWidget *now = QApplication::focusWidget();
	if (now && now != m_from && !m_panel->isAncestorOf(now)) {
		return;
	}
		//The lines which came or went are placed
	QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);

	const QList<QWidget *> list = fields();
	QWidget *from = m_from && m_from->isVisible() ? m_from.data() : nullptr;
	if (!from && !m_from_name.isEmpty()) {
			//Made again
		for (QWidget *field : list) {
			if (field->objectName() == m_from_name) from = field;
		}
	}
	int top = m_from_rect.top(), bottom = m_from_rect.top();
	int left = m_from_rect.left();
	if (from) {
		const QRect rect = rectOf(from);
		top = rect.top();
		bottom = rect.bottom();
		left = rect.left();
	}

		//The nearest line that way...
	QWidget *nearest = nullptr;
	int nearest_y = 0;
	for (QWidget *field : list)
	{
		const int y = rectOf(field).center().y();
		if (field == from || (down ? y <= bottom : y >= top)) {
			continue;
		}
		if (!nearest || (down ? y < nearest_y : y > nearest_y)) {
			nearest = field;
			nearest_y = y;
		}
	}
	if (!nearest) {
		if (from) {
			goTo(from);
		}
		return;
	}
		//...and the field of this line in the same column
	const QRect line = rectOf(nearest);
	QWidget *target = nearest;
	for (QWidget *field : list)
	{
		const QRect rect = rectOf(field);
		const int y = rect.center().y();
		if (field != from && y >= line.top() && y <= line.bottom()
			&& std::abs(rect.left() - left) < std::abs(rectOf(target).left() - left)) {
			target = field;
		}
	}
	goTo(target);
}

/**
	@brief PidEnterKey::goTo
	Give @p field the keyboard, its text selected, and show it
*/
void PidEnterKey::goTo(QWidget *field) const
{
		//As Tab does: the field selects its text
	field->setFocus(Qt::TabFocusReason);
	for (QWidget *parent = field->parentWidget() ; parent ; parent = parent->parentWidget()) {
		if (auto *area = qobject_cast<QScrollArea *>(parent)) {
			area->ensureWidgetVisible(field);
		}
	}
}

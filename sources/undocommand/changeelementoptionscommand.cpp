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
#include "changeelementoptionscommand.h"

#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../wiringrules.h"

#include <QLineF>

#include <algorithm>

/**
	@brief ChangeElementOptionsCommand::refusal
	See the declaration. A terminal hidden already, its wire kept from an
	older file, refuses nothing.
*/
QString ChangeElementOptionsCommand::refusal(const Element *element, const ElementOptions::Choices &choices)
{
	if (!element) return QString();
	const ElementOptions &options = element->elementData().m_options;
	const ElementOptions::Choices now = element->resolvedOptions();
	const ElementOptions::Choices then = options.resolved(options.withoutHidden(choices));
	const auto shown = [](const Terminal *terminal, const ElementOptions::Choices &resolved) {
		return terminal->showIf().isEmpty() || ElementOptions::isShown(terminal->showIf(), resolved);
	};
	const QList<Terminal *> terminals = element->terminals();

	for (const Terminal *hidden : terminals) {
		const int wires = hidden->conductorsCount();
		if (!wires || !shown(hidden, now) || shown(hidden, then)) continue;
		const bool go_over = std::any_of(terminals.cbegin(), terminals.cend(), [&](const Terminal *other) {
			return other != hidden && shown(other, then) && other->takesPlaceOf(hidden)
					&& WiringRules::hasRoom(other->wireLimit(), other->conductorsCount() + wires - 1);
		});
		if (go_over) continue;
		switch (hidden->medium()) {
			case TerminalData::Pipe:
				return tr("Not possible: the nozzle %1 would be hidden, and a line is connected to it. "
						  "Delete this line or connect it elsewhere first.").arg(hidden->baseName());
			case TerminalData::Signal:
				return tr("Not possible: the terminal %1 would be hidden, and a line is connected to it. "
						  "Delete this line or connect it elsewhere first.").arg(hidden->baseName());
			default:
				return tr("Not possible: the terminal %1 would be hidden, and a conductor is connected to it. "
						  "Delete this conductor or connect it elsewhere first.").arg(hidden->baseName());
		}
	}

		//The library draws no two terminals in one place; a size can
	if (element->elementData().m_stretch.origin.isEmpty()) return QString();
	for (int i = 0 ; i < terminals.size() ; ++i) {
		const Terminal *a = terminals.at(i);
		if (!shown(a, then)) continue;
		for (int j = i + 1 ; j < terminals.size() ; ++j) {
			const Terminal *b = terminals.at(j);
			if (!shown(b, then) || (shown(a, now) && shown(b, now))
				|| a->definitionOrientation() != b->definitionOrientation()
				|| QLineF(a->dockConductor(), b->dockConductor()).length() > 0.1) continue;
			return tr("Not at this size: %1 and %2 would be in the same place. Make the symbol larger first.")
					.arg(a->baseName(), b->baseName());
		}
	}
	return QString();
}

ChangeElementOptionsCommand::ChangeElementOptionsCommand(
		Element *element,
		const ElementOptions::Choices &new_choices,
		QUndoCommand *parent) :
	QUndoCommand(parent),
	m_element(element),
	m_old_choices(element->optionChoices()),
	m_new_choices(new_choices)
{
	setText(QObject::tr("Change the options of an element"));
}

void ChangeElementOptionsCommand::undo()
{
		//The wires back first, the last moved first
	for (auto it = m_moves.crbegin() ; it != m_moves.crend() ; ++it) {
		if (it->conductor && it->from && it->to) {
			it->conductor->moveEnd(it->to, it->from);
		}
	}
	if (m_element) {
		m_element->setOptionChoices(m_old_choices);
	}
}

void ChangeElementOptionsCommand::redo()
{
	if (!m_element) {
		return;
	}
	m_element->setOptionChoices(m_new_choices);
	if (!m_moves_known) {
		moveWires();
		m_moves_known = true;
		return;
	}
	for (const WireMove &move : std::as_const(m_moves)) {
		if (move.conductor && move.from && move.to) {
			move.conductor->moveEnd(move.from, move.to);
		}
	}
}

/**
	@brief ChangeElementOptionsCommand::moveWires
	Move each wire of a terminal the options now hide to the terminal shown
	in its place, while that one has room for it, and keep what was moved.
*/
void ChangeElementOptionsCommand::moveWires()
{
	for (Terminal *hidden : m_element->terminals())
	{
		Terminal *shown = hidden->replacement();
		if (!shown) {
			continue;
		}
		for (Conductor *conductor : hidden->conductors())
		{
			if (!shown->hasRoomForWire()) {
				break;
			}
			if (conductor->moveEnd(hidden, shown)) {
				m_moves.append({conductor, hidden, shown});
			}
		}
	}
}

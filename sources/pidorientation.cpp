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
#include "pidorientation.h"

#include "properties/terminaldata.h"
#include "qet.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"

/**
	@brief PidOrientation::isPid
	See the declaration
*/
bool PidOrientation::isPid(const Element *element)
{
	if (!element) {
		return false;
	}
	if (!element->pidFamily().isEmpty()) {
		return true;
	}
	for (const Terminal *terminal : element->terminals()) {
		if (terminal->medium() != TerminalData::Electrical) {
			return true;
		}
	}
	return false;
}

/**
	@brief PidOrientation::isStanding
	See the declaration
*/
bool PidOrientation::isStanding(const Element *element)
{
	return element && qRound(turned(element->rotation(), 0) / 90) % 2;
}

/**
	@brief PidOrientation::uprightTurn
	See the declaration. Lying at 0, its top up, it stands at 270 (-90), its
	top on the left; at 270 it lies again at 0. One whose top is on the
	other side (180, or 0 with its vertical mirror) stands at 90, its top
	on the right, and back.
*/
int PidOrientation::uprightTurn(const Element *element)
{
	return isStanding(element) ? 90 : -90;
}

/**
	@brief PidOrientation::turned
	See the declaration
*/
qreal PidOrientation::turned(qreal rotation, qreal turn)
{
	return QET::correctAngle(rotation + turn, true);
}

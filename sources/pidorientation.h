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
#ifndef PIDORIENTATION_H
#define PIDORIENTATION_H

#include <QtGlobal>

class Element;

/**
	@brief The PidOrientation class
	How a P&ID symbol stands (step 9b-2f). Every symbol of the P&ID library
	is drawn lying, its run from west to east, with a top (a motor, the
	control of a valve) towards the north. Lying, its top is up; standing,
	it is on the left, as a vertical text read from bottom to top. Turning
	one therefore alternates between lying and standing: a quarter turn
	anticlockwise when it lies (its top from up to the left), clockwise when
	it stands (back from the left to up). Its mirrors are its own, about its
	own axes (Element::setMirror()): the horizontal one reverses its flow,
	the vertical one puts its top on the other side; a turn keeps both.
	An electrical symbol is left as it ever was.
*/
class PidOrientation
{
	public:
			/// True for a P&ID symbol: a terminal of a medium other than
			/// electrical (a nozzle, a signal terminal), or a P&ID family
			/// (a conveyor has no terminal)
		static bool isPid(const Element *element);
			/// True when @p element stands: turned by 90 or 270 degrees
		static bool isStanding(const Element *element);
			/// The turn, in degrees, which makes @p element stand when it
			/// lies and lie when it stands, its top kept on the same side:
			/// -90 when it lies, +90 when it stands
		static int uprightTurn(const Element *element);
			/// @p rotation turned by @p turn, from 0 up to 360 (excluded):
			/// an element is never left at a negative rotation, which it
			/// would save as a negative orientation (Element::orientation())
		static qreal turned(qreal rotation, qreal turn);
};

#endif // PIDORIENTATION_H

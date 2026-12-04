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
#ifndef PID_SCALE_H
#define PID_SCALE_H

#include <QtGlobal>

class QETProject;

/**
	@brief The PidScale namespace
	What a millimetre of paper is in drawing units for what the P&ID draws
	besides its symbols (step 10-e-1). Two kinds of length:
	- a width of line and a length the project gives in mm (the width of a
	  kind of line, the stubs of an insulation, the distance of a leader
	  line): the same on paper at any module M, so as many units as the
	  module of the project says (mmToPx());
	- the drawing itself (the marks of the connections, the band of an
	  insulation, the marks of a signal line, the room a pipe keeps out of
	  a nozzle): in units, on the grid of the symbols, and so as large on
	  paper as the module makes the symbols.
	A project in pixels, and a folio without project, keep the 4 units by
	millimetre of the default module M = 2.5 mm: the drawing they had.
*/
namespace PidScale
{
		/// The drawing units of a millimetre of paper in @p project:
		/// QETProject::paperPxPerMm() in a project drawn to scale (10 / M),
		/// else that of the default module (4)
	qreal pxPerMm(const QETProject *project);
		/// @p mm of paper in drawing units of @p project
	qreal mmToPx(qreal mm, const QETProject *project);
		/// @p px drawing units of @p project in mm of paper
	qreal pxToMm(qreal px, const QETProject *project);
}

#endif

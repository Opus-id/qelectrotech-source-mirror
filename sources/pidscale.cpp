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
#include "pidscale.h"

#include "qetproject.h"
#include "qetunits.h"

qreal PidScale::pxPerMm(const QETProject *project)
{
	const qreal px_per_mm = project ? project->paperPxPerMm() : 0;
	return px_per_mm > 0 ? px_per_mm : QetUnits::defaultPxPerMm;
}

qreal PidScale::mmToPx(qreal mm, const QETProject *project)
{
	return QetUnits::mmToPx(mm, pxPerMm(project));
}

qreal PidScale::pxToMm(qreal px, const QETProject *project)
{
	return QetUnits::pxToMm(px, pxPerMm(project));
}

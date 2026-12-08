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
#include "pidnextpipe.h"

#include "diagram.h"
#include "pidcodification.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/terminal.h"
#include "qetproject.h"

#include <QStatusBar>

bool PidNextPipe::Setting::isEmpty() const
{
	return fluid.isEmpty() && piping_class.isEmpty() && material.isEmpty()
			&& nominal_pressure.isEmpty() && !nominal.isSet() && line_kind.isEmpty()
			&& unit.isEmpty();
}

PipeProperties PidNextPipe::Setting::pipe(const PidCodification &codes) const
{
	PipeProperties data;
	data.fluid = fluid;
	data.piping_class = piping_class;
		//What a class of the project gives wins: its lists show it greyed
		//(step 9f-c), even once the class is changed in the codification
	const QString class_material = codes.classMaterial(piping_class);
	const QString class_pressure = codes.classPressure(piping_class);
	data.material = class_material.isEmpty() ? material : class_material;
	data.nominal_pressure = class_pressure.isEmpty() ? nominal_pressure : class_pressure;
	data.nominal = nominal;
	if (nominal.isSet()) {
		data.outside = codes.outsideOf(nominal, data.material);
	}
	if (!line_kind.isEmpty()) {
		data.line_kind = PipeProperties::lineKindFromString(line_kind);
	}
	return data;
}

bool PidNextPipe::Setting::operator==(const Setting &other) const
{
	return fluid == other.fluid && piping_class == other.piping_class
			&& material == other.material && nominal_pressure == other.nominal_pressure
			&& nominal == other.nominal && line_kind == other.line_kind && unit == other.unit;
}

PidNextPipe &PidNextPipe::instance()
{
	static PidNextPipe next;
	return next;
}

PidNextPipe::Setting PidNextPipe::of(const QETProject *project)
{
	return instance().m_settings.value(project);
}

void PidNextPipe::set(QETProject *project, const Setting &setting)
{
	if (!project) {
		return;
	}
	PidNextPipe &next = instance();
	const bool known = next.m_settings.contains(project);
	if (known && next.m_settings.value(project) == setting) {
		return;
	}
	if (!known) {
			//Forgotten with the project: another one may be given its address
		const QETProject *key = project;
		connect(project, &QObject::destroyed, &next, [key]() {
			instance().m_settings.remove(key);
		});
	}
	next.m_settings.insert(project, setting);
	emit next.changed(project);
}

void PidNextPipe::giveTo(Conductor *pipe, QStringList *notes)
{
	if (!pipe || pipe->medium() != TerminalData::Pipe) {
		return;
	}
	const Diagram *folio = pipe->terminal1 && pipe->terminal1->diagram()
						   ? pipe->terminal1->diagram()
						   : (pipe->terminal2 ? pipe->terminal2->diagram() : nullptr);
	if (!folio || !folio->project()) {
		return;
	}
	const Setting setting = of(folio->project());
	if (setting.isEmpty()) {
		return;
	}
		//(takeChosen() reads the four codes and the DN of it)
	const PipeProperties chosen = setting.pipe(folio->project()->pidCodification());
	const QStringList said = pipe->takeChosen(chosen, setting.line_kind);
	if (notes) {
		*notes << said;
	} else if (!said.isEmpty()) {
		say(folio->project(), said.join(QLatin1Char(' ')));
	}
}

void PidNextPipe::say(QETProject *project, const QString &message)
{
	if (!project || message.isEmpty()) {
		return;
	}
	instance().m_last_note = message;
	emit instance().noted(project, message);
}

bool PidNextPipe::noteShownIn(const QStatusBar *bar)
{
	const QString &note = instance().m_last_note;
	return bar && !note.isEmpty() && bar->currentMessage() == note;
}

PidNextPipe::Setting PidNextPipe::withClass(Setting setting, const QString &code,
											const PidCodification &codes)
{
	setting.piping_class = code;
	if (const PidCodification::PipingClass *piping_class = codes.pipingClass(code)) {
		if (!piping_class->material.isEmpty()) {
			setting.material = piping_class->material;
		}
		if (!piping_class->nominal_pressure.isEmpty()) {
			setting.nominal_pressure = piping_class->nominal_pressure;
		}
	}
	return setting;
}

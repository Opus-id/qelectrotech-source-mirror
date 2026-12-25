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
#include "fillunsizedpipescommand.h"

#include "../diagram.h"
#include "../pidcodification.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetproject.h"

#include <QCoreApplication>
#include <QMap>

#include <functional>

namespace {
QString translated(const char *text, int n = -1)
{
	return QCoreApplication::translate("FillUnsizedPipesCommand", text, nullptr, n);
}

	/// The codification of the project of @p terminal, an empty one without
PidCodification codificationOf(const Terminal *terminal)
{
	const Diagram *folio = terminal ? terminal->diagram() : nullptr;
	return folio && folio->project() ? folio->project()->pidCodification() : PidCodification();
}

	/// The pipes of @p line given @p size as a new pipe takes the size of
	/// its nozzle (Conductor::giveNozzleSize()), added to @p fills; each pipe
	/// once, kept in @p reached; what their material made of the size said
	/// by @p say. @return how many changed
int fillLine(const QList<Conductor *> &line, const PipeDiameter &size, const PidCodification &codes,
			 QList<FillUnsizedPipesCommand::Fill> &fills, QList<Conductor *> &reached,
			 const std::function<void(const QString &)> &say)
{
	const QLocale locale = codes.locale();
	PipeDiameter given = size;
	if (given.isThread()) {
		given = given.threadNominal();
	}
	int filled = 0;
	for (Conductor *pipe : line)
	{
		if (reached.contains(pipe)) {
			continue;
		}
		reached << pipe;
		FillUnsizedPipesCommand::Fill fill;
		fill.pipe = pipe;
		fill.before = pipe->properties();
		fill.after = fill.before;
		PipeProperties &data = fill.after.m_pipe;
		Conductor::giveNozzleSize(data, size, codes);
		if (fill.after == fill.before) {
			continue;
		}
		fills << fill;
		++filled;
			//What its material made of the size
		const QString code = data.material;
		if (!codes.material(code)) {
			continue;
		}
		if (!given.isOutside() && data.nominal.isSet() && data.nominal != given) {
			say(translated("%1 → %2: the same size of line, as the material %3 has it.")
				.arg(given.text(locale), data.nominal.text(locale), code));
		}
		if (!codes.outsideDiameterFor(code) || !data.nominal.isSet()) {
			continue;
		}
		if (!data.outside.isSet()) {
			say(translated("%1: the material %2 has several outside diameters and no default "
						   "one for it; give it on the pipe line.")
				.arg(data.nominal.text(locale), code));
		} else if (!given.isOutside() && data.outside == codes.defaultOutside(data.nominal, code)
				   && codes.outsidesOf(data.nominal, code).size() > 1) {
			say(translated("%1 → %2: the default outside diameter of the material %3.")
				.arg(data.nominal.text(locale), data.outside.text(locale), code));
		}
	}
	return filled;
}
}

/**
	@brief FillUnsizedPipesCommand::plan
	See the declaration
*/
QList<FillUnsizedPipesCommand::Fill> FillUnsizedPipesCommand::plan(
		const QList<NozzleSize> &sizes, QStringList *notes)
{
	QList<Fill> fills;
	QList<Conductor *> reached;
		//By the name of the nozzle: that of several symbols is said once
	QMap<QString, int> filled_by;
	auto say = [notes](const QString &note) {
		if (notes && !notes->contains(note)) {
			*notes << note;
		}
	};
	for (const NozzleSize &size : sizes)
	{
		const Terminal *nozzle = size.first;
		if (!nozzle || nozzle->medium() != TerminalData::Pipe || !size.second.isSet()) {
			continue;
		}
			//Its own pipe, or the first ones beyond the valves placed against it
		QList<Conductor *> line;
		for (Conductor *pipe : nozzle->nearestPipes()) {
			for (Conductor *next : pipe->unsizedRun()) {
				if (!line.contains(next)) {
					line << next;
				}
			}
		}
		const int filled = fillLine(line, size.second, codificationOf(nozzle), fills, reached, say);
		if (filled) {
			auto count = [&nozzle](int pipes) {
				return translated("%n pipe line(s) without a size took the size of %1.", pipes).arg(nozzle->name());
			};
			int &total = filled_by[nozzle->name()];
			if (notes && total) {
				notes->removeAll(count(total));
			}
			total += filled;
			say(count(total));
		}
	}
	return fills;
}

/**
	@brief FillUnsizedPipesCommand::fromNewPipe
	See the declaration
*/
bool FillUnsizedPipesCommand::fromNewPipe(Conductor *pipe, QUndoCommand *parent, QStringList *notes,
										  const QList<Conductor *> &gone)
{
	if (!pipe || !parent || pipe->medium() != TerminalData::Pipe) {
		return false;
	}
	const PipeProperties own = pipe->properties().m_pipe;
		//The size of the line: its DN; else, for a material named by it, its
		//outside diameter
	const PipeDiameter size = own.nominal.isSet() ? own.nominal : own.outside;
	if (!size.isSet()) {
		return false;
	}
	QList<Conductor *> line = pipe->unsizedRunBeyond();
	for (Conductor *removed : gone) {
		line.removeAll(removed);
	}
	if (line.isEmpty()) {
		return false;
	}
	const PidCodification codes = codificationOf(pipe->terminal1 ? pipe->terminal1 : pipe->terminal2);
	QStringList said;
	auto say = [&said](const QString &note) {
		if (!said.contains(note)) {
			said << note;
		}
	};
	QList<Fill> fills;
	QList<Conductor *> reached;
	const int filled = fillLine(line, size, codes, fills, reached, say);
	if (!filled) {
		return false;
	}
	new FillUnsizedPipesCommand(fills, parent);
	if (notes) {
		*notes << translated("%n other pipe line(s) of the line, without a size, took its size: %1.", filled)
				  .arg(size.text(codes.locale()));
		for (const QString &note : std::as_const(said)) {
			if (!notes->contains(note)) {
				*notes << note;
			}
		}
	}
	return true;
}

FillUnsizedPipesCommand::FillUnsizedPipesCommand(const QList<Fill> &fills,
												 QUndoCommand *parent) :
	QUndoCommand(parent),
	m_fills(fills)
{
	setText(translated("Give the size of a nozzle to its line"));
}

FillUnsizedPipesCommand::FillUnsizedPipesCommand(Element *element, QUndoCommand *parent) :
	QUndoCommand(parent),
	m_planned(false)
{
	setText(translated("Give the size of a nozzle to its line"));
	if (!element) {
		return;
	}
	for (Terminal *terminal : element->terminals()) {
		if (terminal->medium() == TerminalData::Pipe) {
			m_sizes_before << qMakePair(QPointer<Terminal>(terminal), terminal->ownDiameter());
		}
	}
}

void FillUnsizedPipesCommand::undo()
{
	for (int i = m_fills.size() - 1 ; i >= 0 ; --i) {
		if (Conductor *pipe = m_fills.at(i).pipe) {
			pipe->setProperties(m_fills.at(i).before);
		}
	}
}

void FillUnsizedPipesCommand::redo()
{
		//The sizes the steps before this one gave: known now only
	if (!m_planned)
	{
		m_planned = true;
		QList<NozzleSize> sizes;
		for (const auto &before : std::as_const(m_sizes_before)) {
			Terminal *nozzle = before.first;
			if (!nozzle || nozzle->followsPipe()) {
				continue;
			}
			const PipeDiameter now = nozzle->ownDiameter();
			if (now.isSet() && now != before.second) {
				sizes << qMakePair(static_cast<const Terminal *>(nozzle), now);
			}
		}
		m_sizes_before.clear();
		m_fills = plan(sizes);
	}
	for (const Fill &fill : std::as_const(m_fills)) {
		if (Conductor *pipe = fill.pipe) {
			pipe->setProperties(fill.after);
		}
	}
}

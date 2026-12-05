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
#include "pidvalvetag.h"

#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "diagramcontext.h"
#include "pidcodification.h"
#include "pidlinedesignation.h"
#include "pidtag.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetinformation.h"
#include "qetproject.h"

#include <QList>
#include <QStringList>

namespace {

	/// The other end of the signal line @p line on @p terminal: none for a
	/// line of another medium, or a process connection (a bubble on its pipe)
Terminal *signalEnd(const Terminal *terminal, const Conductor *line)
{
	if (!line || line->medium() != TerminalData::Signal
		|| line->properties().m_signal.signal_type == SignalProperties::ProcessConnection) {
		return nullptr;
	}
	return line->terminal1 == terminal ? line->terminal2 : line->terminal1;
}

	/// The elements joined to @p element by its signal lines, each once
QList<Element *> joinedBySignal(const Element *element)
{
	QList<Element *> joined;
	for (const Terminal *terminal : element->terminals())
	{
		if (terminal->medium() != TerminalData::Signal) continue;
		for (const Conductor *line : terminal->conductors())
		{
			const Terminal *end = signalEnd(terminal, line);
			Element *other = end ? end->parentElement() : nullptr;
			if (other && other != element && !joined.contains(other)) {
				joined << other;
			}
		}
	}
	return joined;
}

	/// The codification of the project of @p element; one empty, of the
	/// defaults, for an element on no folio
const PidCodification &codificationOf(const Element *element)
{
	static const PidCodification none;
	const Diagram *folio = element ? element->diagram() : nullptr;
	return (folio && folio->project()) ? folio->project()->pidCodification() : none;
}

}

bool PidValveTag::reading(const Element *element)
{
	if (!element || element->isReadingInformations()) {
		return true;
	}
	const Diagram *folio = element->diagram();
	const QETProject *project = folio ? folio->project() : nullptr;
	if (!project) {
		return true;
	}
	if (project->state() == QETProject::ProjectParsingRunning) {
		return true;
	}
	const projectDataBase *base = const_cast<QETProject *>(project)->dataBase();
	return base && base->isBuildingFolio();
}

bool PidValveTag::isControlledValve(const Element *element)
{
	return element && element->pidFamily() == PidTag::valveFamily()
			&& element->elementData().m_pid_class != QLatin1String("safety_valve")
			&& PidTag::isControlled(element->resolvedOptions().value(QStringLiteral("command")));
}

Element *PidValveTag::bubbleOf(const Element *valve)
{
	if (!isControlledValve(valve)) {
		return nullptr;
	}
	Element *bubble = nullptr;
	for (Element *other : joinedBySignal(valve))
	{
		if (other->pidFamily() != PidTag::instrumentFamily()) continue;
		if (bubble) {
				//Two bubbles: the valve is of neither loop by itself
			return nullptr;
		}
		bubble = other;
	}
	return bubble;
}

bool PidValveTag::follows(const Element *valve)
{
	if (!valve || !valve->elementInformations().value(PidTag::lettersKey()).toString().trimmed().isEmpty()) {
		return false;
	}
	const Element *bubble = bubbleOf(valve);
	return bubble && !PidTag::identifier(bubble).trimmed().isEmpty();
}

DiagramContext PidValveTag::followed(const Element *valve, const DiagramContext &information)
{
	if (reading(valve) || !information.value(PidTag::lettersKey()).toString().trimmed().isEmpty()) {
		return information;
	}
	const Element *bubble = bubbleOf(valve);
	if (!bubble) {
		return information;
	}
	const QString letters = PidTag::identifier(bubble).trimmed();
	if (letters.isEmpty()) {
		return information;
	}
	const DiagramContext loop = bubble->elementInformations();
	DiagramContext result = information;
	result.addValue(PidTag::loopLettersKey(), letters.left(1).toUpper() + QLatin1Char('V'));
	for (const QString &key : {PidTag::unitKey(), PidTag::trainKey(), PidTag::orderKey()}) {
		const QString value = loop.value(key).toString();
		if (value.isEmpty() && !result.contains(key)) continue;
		result.addValue(key, value);
	}
	return result;
}

QString PidValveTag::dnOf(const Element *valve)
{
	if (!valve || !valve->diagram() || !valve->diagram()->project()) {
		return QString();
	}
	const PidCodification &codification = valve->diagram()->project()->pidCodification();
	QStringList sizes;
	for (const Terminal *nozzle : valve->terminals())
	{
		if (nozzle->medium() != TerminalData::Pipe || nozzle->isHiddenByOptions()) continue;
		QString size = QStringLiteral("?");
		for (const Conductor *pipe : nozzle->conductors()) {
			if (pipe->medium() == TerminalData::Pipe) {
				size = PidLineDesignation::dnText(pipe->properties().m_pipe, codification);
				break;
			}
		}
		if (!sizes.contains(size)) {
			sizes << size;
		}
	}
	return sizes.join(QLatin1Char('/'));
}

QString PidValveTag::safetyText(const Element *valve)
{
	if (!valve || valve->pidFamily() != PidTag::valveFamily()
		|| valve->elementData().m_pid_class != PidTag::safetyValveKey()) {
		return QString();
	}
	const QString pressure = valve->elementInformations().value(QETInformation::PID_SET_PRESSURE).toString().trimmed();
	if (pressure.isEmpty()) {
		return QString();
	}
	const PidCodification &codification = codificationOf(valve);
	QString sizes = dnOf(valve);
	if (sizes.isEmpty()) {
		sizes = QStringLiteral("?");
	}
	return codification.writtenText(PidCodification::setPressureWord()) + QLatin1Char(' ') + pressure
			+ QLatin1Char('\n')
			+ codification.writtenText(PidCodification::safetySizeWord()) + QLatin1Char(' ') + sizes;
}

QString PidValveTag::failText(const Element *valve)
{
	if (!isControlledValve(valve)) {
		return QString();
	}
	const QString position = valve->resolvedOptions().value(PidCodification::failPositionOption());
	if (!PidCodification::failPositions().contains(position)) {
		return QString();
	}
	const PidCodification &codification = codificationOf(valve);
	if (!codification.writesFailText()) {
		return QString();
	}
	return codification.writtenText(PidCodification::failTextWord(position));
}

void PidValveTag::refreshValvesOf(Element *bubble)
{
	if (!bubble || bubble->pidFamily() != PidTag::instrumentFamily() || reading(bubble)) {
		return;
	}
	for (Element *other : joinedBySignal(bubble)) {
		if (bubbleOf(other) == bubble) {
			refresh(other);
		}
	}
}

void PidValveTag::refresh(Element *element)
{
	if (!element || element->pidFamily() != PidTag::valveFamily() || reading(element)) {
		return;
	}
		//setElementInformations() takes what the valve follows and makes
		//its label: nothing happens when both are as they were
	element->setElementInformations(element->elementInformations());
}

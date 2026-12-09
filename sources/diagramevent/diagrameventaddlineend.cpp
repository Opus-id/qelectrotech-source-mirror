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
#include "diagrameventaddlineend.h"

#include "../diagram.h"
#include "../factory/elementfactory.h"
#include "../pidcodification.h"
#include "../piddataoptions.h"
#include "../pidflow.h"
#include "../pidfreeend.h"
#include "../qetapp.h"
#include "../qetdiagrameditor.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetproject.h"
#include "../undocommand/addgraphicsobjectcommand.h"

#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QLineF>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QUndoCommand>
#include <QUndoStack>

namespace {

		/// How near the nozzle of a free end a click takes it: one step of
		/// the grid
	constexpr qreal kReach = 10.0;

	QString whereToChoose()
	{
		return DiagramEventAddLineEnd::tr("properties of the project, P&ID, Connections",
										  "line end tool");
	}

	QString settingKey()
	{
		return QStringLiteral("pidlineends/last");
	}

		/// The place of the symbol of @p role in the project of @p diagram; a
		/// null location when it is not set or not found
	ElementsLocation toolSymbol(const Diagram *diagram, const QString &role)
	{
		QETProject *project = diagram ? diagram->project() : nullptr;
		if (!project) return ElementsLocation();
		const QString path = project->pidCodification().toolSymbol(role);
		if (path.isEmpty()) return ElementsLocation();
			//A project given turns any path into one of its own collection
		const ElementsLocation location = path.startsWith(QLatin1String("embed://"))
				? ElementsLocation(path, project) : ElementsLocation(path);
		return location.isElement() && location.exist() ? location : ElementsLocation();
	}

	bool isHorizontal(Qet::Orientation o)
	{
		return o == Qet::East || o == Qet::West;
	}

		/// @p o after a quarter turn anticlockwise (a rotation of 270)
	Qet::Orientation turnedLeft(Qet::Orientation o)
	{
		return Qet::Orientation((int(o) + 3) % 4);
	}
}

/**
	@brief DiagramEventAddLineEnd::DiagramEventAddLineEnd
	@param diagram : the folio of the tool
	@param kind : the kind of line end placed
*/
DiagramEventAddLineEnd::DiagramEventAddLineEnd(Diagram *diagram, Kind kind) :
	DiagramEventInterface(diagram),
	m_kind(kind)
{
		//Done here as well as in init(): Diagram::setEventInterface() calls
		//init() only when it replaces another tool.
	init();
		//The tool which ran before is destroyed after this constructor
		//returns, and clears the status bar: the hint waits for it.
	QTimer::singleShot(0, this, [this]() { showHint(); });
}

DiagramEventAddLineEnd::~DiagramEventAddLineEnd()
{
	hover(nullptr);
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::DefaultContextMenu);
		}
	}
	clearHint();
}

/**
	@brief DiagramEventAddLineEnd::init
	While the tool runs, the right button belongs to it alone.
*/
void DiagramEventAddLineEnd::init()
{
	m_running = true;
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::NoContextMenu);
		}
	}
}

/**
	@brief DiagramEventAddLineEnd::setKind
	See the declaration
*/
void DiagramEventAddLineEnd::setKind(Kind kind)
{
	m_kind = kind;
	showHint();
}

/**
	@brief DiagramEventAddLineEnd::key
	See the declaration
*/
QString DiagramEventAddLineEnd::key(Kind kind)
{
	switch (kind) {
		case Kind::Arrow: return QStringLiteral("arrow");
		case Kind::OffPage: return QStringLiteral("off_page");
		case Kind::Limit: return QStringLiteral("limit");
	}
	return QString();
}

/**
	@brief DiagramEventAddLineEnd::fromKey
	See the declaration
*/
DiagramEventAddLineEnd::Kind DiagramEventAddLineEnd::fromKey(const QString &key, bool *ok)
{
	for (Kind kind : kinds()) {
		if (DiagramEventAddLineEnd::key(kind) == key) {
			if (ok) *ok = true;
			return kind;
		}
	}
	if (ok) *ok = false;
	return Kind::Arrow;
}

/**
	@brief DiagramEventAddLineEnd::name
	See the declaration
*/
QString DiagramEventAddLineEnd::name(Kind kind)
{
	switch (kind) {
		case Kind::Arrow: return tr("Arrow", "line end tool");
		case Kind::OffPage: return tr("Off-page connector", "line end tool");
		case Kind::Limit: return tr("Limit of supply", "line end tool");
	}
	return QString();
}

/**
	@brief DiagramEventAddLineEnd::role
	See the declaration
*/
QString DiagramEventAddLineEnd::role(Kind kind, bool departure)
{
	return key(kind) + (departure ? QStringLiteral("_outlet") : QStringLiteral("_inlet"));
}

/**
	@brief DiagramEventAddLineEnd::isSet
	See the declaration
*/
bool DiagramEventAddLineEnd::isSet(const Diagram *diagram, Kind kind)
{
	if (!diagram || !diagram->project()) return false;
	const PidCodification &codes = diagram->project()->pidCodification();
	return !codes.toolSymbol(role(kind, false)).isEmpty() && !codes.toolSymbol(role(kind, true)).isEmpty();
}

/**
	@brief DiagramEventAddLineEnd::lastKind
	See the declaration
*/
DiagramEventAddLineEnd::Kind DiagramEventAddLineEnd::lastKind(const Diagram *diagram)
{
	bool ok = false;
	const Kind last = fromKey(QSettings().value(settingKey()).toString(), &ok);
	if (!diagram || isSet(diagram, last)) return last;
	for (Kind kind : kinds()) {
		if (isSet(diagram, kind)) return kind;
	}
	return last;
}

/**
	@brief DiagramEventAddLineEnd::rememberKind
	See the declaration
*/
void DiagramEventAddLineEnd::rememberKind(Kind kind)
{
	QSettings().setValue(settingKey(), key(kind));
}

/**
	@brief DiagramEventAddLineEnd::freeEndAt
	See the declaration
*/
Terminal *DiagramEventAddLineEnd::freeEndAt(const Diagram *diagram, const QPointF &scene_pos)
{
	if (!diagram) return nullptr;
		//On the symbol of a free end
	for (QGraphicsItem *item : diagram->items(scene_pos))
	{
		auto *element = dynamic_cast<Element *>(item);
		if (!element || !element->isFreeEnd()) continue;
		for (Terminal *t : element->terminals()) {
			if (PidFreeEnd::pipeOf(t)) return t;
		}
	}
		//Near its nozzle
	return PidFreeEnd::nozzleNear(const_cast<Diagram *>(diagram), scene_pos, kReach);
}

/**
	@brief DiagramEventAddLineEnd::isDeparture
	See the declaration
*/
bool DiagramEventAddLineEnd::isDeparture(const Terminal *free_end, bool *from_flow)
{
	if (from_flow) *from_flow = false;
	const Conductor *pipe = PidFreeEnd::pipeOf(free_end);
	if (!pipe) return false;
		//The drawing ended on the last terminal of the pipe
	const bool last = pipe->terminal2 == free_end;
	switch (PidFlow::direction(pipe)) {
		case PidFlow::Direction::Forward:
			if (from_flow) *from_flow = true;
			return last;
		case PidFlow::Direction::Backward:
			if (from_flow) *from_flow = true;
			return !last;
		default:
			break;
	}
	return last;
}

/**
	@brief DiagramEventAddLineEnd::orient
	See the declaration. The symbols of the library lie, their nozzle to the
	east or to the west: lying, a mirror reverses it; standing, a quarter
	turn anticlockwise (its top on the left), and a mirror when the nozzle
	would face the other way. A symbol drawn otherwise is turned only.
*/
bool DiagramEventAddLineEnd::orient(Element *symbol, const Terminal *nozzle, Qet::Orientation facing)
{
	if (!symbol || !nozzle) return false;
	symbol->setVerticalMirror(false);
	symbol->setHorizontalMirror(false);
	symbol->setRotation(0);
	const Qet::Orientation drawn = nozzle->orientation();
	if (isHorizontal(drawn))
	{
		if (isHorizontal(facing)) {
			symbol->setHorizontalMirror(facing != drawn);
		} else {
			symbol->setRotation(270);
			symbol->setHorizontalMirror(turnedLeft(drawn) != facing);
		}
	}
	if (nozzle->orientation() != facing)
	{
			//Turned only
		symbol->setHorizontalMirror(false);
		const int turns = (int(facing) - int(drawn) + 4) % 4;
		symbol->setRotation(90.0 * turns);
	}
	return nozzle->orientation() == facing;
}

/**
	@brief DiagramEventAddLineEnd::place
	See the declaration
*/
Element *DiagramEventAddLineEnd::place(Diagram *diagram, Terminal *free_end, Kind kind, QString *message)
{
	if (message) message->clear();
	if (!diagram || diagram->isReadOnly() || !diagram->project() || !PidFreeEnd::pipeOf(free_end)) {
		return nullptr;
	}
	bool from_flow = false;
	const bool departure = isDeparture(free_end, &from_flow);
	const QString symbol_role = role(kind, departure);
	const ElementsLocation location = toolSymbol(diagram, symbol_role);
	auto fail = [message](const QString &why) -> Element * {
		if (message) *message = why;
		return nullptr;
	};
	if (!location.isElement()) {
		return fail(diagram->project()->pidCodification().toolSymbol(symbol_role).isEmpty()
					? (departure ? tr("No symbol of %1 is set for a departure: choose one (%2).",
									  "line end tool")
								 : tr("No symbol of %1 is set for an arrival: choose one (%2).",
									  "line end tool"))
					  .arg(name(kind).toLower(), whereToChoose())
					: tr("The symbol of %1 of the project is not found: choose another one (%2).",
						 "line end tool").arg(name(kind).toLower(), whereToChoose()));
	}
	ElementsLocation used = location;
	if (!(location.isProject() && location.project() == diagram->project())) {
		used = diagram->project()->importElement(used);
	}
	int state = 0;
	Element *symbol = used.exist() ? ElementFactory::Instance()->createElement(used, nullptr, &state)
								   : nullptr;
	Terminal *nozzle = nullptr;
	if (symbol && !state) {
		for (Terminal *t : symbol->terminals()) {
			if (t->medium() == TerminalData::Pipe) {
				nozzle = t;
				break;
			}
		}
	}
	if (!nozzle || !orient(symbol, nozzle, free_end->orientation())) {
		delete symbol;
		return fail(tr("The symbol of %1 of the project needs a nozzle: choose another one (%2).",
					   "line end tool").arg(name(kind).toLower(), whereToChoose()));
	}
	const PidCodification &codes = diagram->project()->pidCodification();
	symbol->takeLabelSize(codes);
	symbol->takeOptionDefaults(codes);
	symbol->takeIdentifier(codes);
	PidDataOptions::takeData(symbol, codes);
	symbol->setPos(QPointF());
	symbol->setPos(free_end->dockConductor() - nozzle->dockConductor());

	auto *undo = new QUndoCommand(tr("put a line end", "undo caption"));
	diagram->addItem(symbol);
	new AddGraphicsObjectCommand(symbol, diagram, symbol->pos(), undo);
	if (!PidFreeEnd::close(diagram, free_end, nozzle, undo)) {
		diagram->removeItem(symbol);
			//Its command lets the symbol go
		delete undo;
		return fail(tr("The line end could not be put there.", "line end tool"));
	}
	diagram->undoStack().push(undo);
	if (message) {
		if (departure) {
			*message = from_flow
					? tr("Line end placed as a departure (%1): the fluid goes out there.", "line end tool")
					  .arg(name(kind))
					: tr("Line end placed as a departure (%1): the line was drawn up to there (no "
						 "direction of flow known).", "line end tool").arg(name(kind));
		} else {
			*message = from_flow
					? tr("Line end placed as an arrival (%1): the fluid comes in there.", "line end tool")
					  .arg(name(kind))
					: tr("Line end placed as an arrival (%1): the line was drawn from there (no "
						 "direction of flow known).", "line end tool").arg(name(kind));
		}
	}
	return symbol;
}

/**
	@brief DiagramEventAddLineEnd::hover
	The nozzle of the free end under the mouse lit, the one before not
*/
void DiagramEventAddLineEnd::hover(Terminal *terminal)
{
	if (m_hovered == terminal) return;
	if (m_hovered) {
		m_hovered->showHover(false, QColor());
	}
	m_hovered = terminal;
	if (m_hovered) {
		m_hovered->showHover(true, QColor(Qt::darkGreen));
	}
}

/**
	@brief DiagramEventAddLineEnd::mousePressEvent
*/
void DiagramEventAddLineEnd::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	if (Q_UNLIKELY(!m_diagram || m_diagram->isReadOnly())) {
		return;
	}
		//Nothing is picked nor moved while the tool runs, whatever the button
	event->setAccepted(true);
	if (event->button() == Qt::RightButton)
	{
			//finish() destroys this tool: nothing after it
		m_running = false;
		emit finish();
		return;
	}
	if (event->button() != Qt::LeftButton) {
		return;
	}
	Terminal *free_end = freeEndAt(m_diagram, event->scenePos());
	if (!free_end) {
		showHint(tr("Nothing here: click on a free end of a line.", "line end tool"));
		return;
	}
		//The free end goes: no light left on its nozzle
	hover(nullptr);
	QString message;
	place(m_diagram, free_end, m_kind, &message);
	showHint(message);
}

/**
	@brief DiagramEventAddLineEnd::mouseMoveEvent
*/
void DiagramEventAddLineEnd::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
	hover(freeEndAt(m_diagram, event->scenePos()));
}

/**
	@brief DiagramEventAddLineEnd::mouseReleaseEvent
*/
void DiagramEventAddLineEnd::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddLineEnd::showHint
	@param message : shown before the usual hint when not empty
*/
void DiagramEventAddLineEnd::showHint(const QString &message) const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst());
	if (!editor) {
		return;
	}
	const QString hint = tr("%1: click on a free end of a line; the arrow of the button: another kind; "
							"right click or Esc: quit the tool", "line end tool").arg(name(m_kind));
	editor->statusBar()->showMessage(message.isEmpty() ? hint : message + QLatin1Char(' ') + hint);
}

/**
	@brief DiagramEventAddLineEnd::clearHint
*/
void DiagramEventAddLineEnd::clearHint() const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	if (auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst())) {
		editor->statusBar()->clearMessage();
	}
}

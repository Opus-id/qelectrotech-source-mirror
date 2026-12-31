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
#include "diagrameventaddbubble.h"

#include "../conductorautonumerotation.h"
#include "../diagram.h"
#include "../factory/elementfactory.h"
#include "../pidcodification.h"
#include "../piddataoptions.h"
#include "../pidfreeend.h"
#include "../pidnextpipe.h"
#include "../pidorientation.h"
#include "../pidprocessconnection.h"
#include "../pidtag.h"
#include "../qetapp.h"
#include "../qetdiagrameditor.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetproject.h"
#include "../signalproperties.h"
#include "../undocommand/addgraphicsobjectcommand.h"

#include <QGraphicsPathItem>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QKeyEvent>
#include <QLineF>
#include <QPainterPath>
#include <QPen>
#include <QStatusBar>
#include <QTimer>
#include <QUndoCommand>
#include <QUndoStack>

namespace {

		/// How near a terminal a click takes it: one step of the grid
	constexpr qreal kReach = 10.0;

	QString whereToChoose()
	{
		return DiagramEventAddBubble::tr("properties of the project, P&ID, Connections",
										 "linked bubble tool");
	}

		/// A free signal terminal: one more line may end on it
	bool isFreeSignal(const Terminal *terminal)
	{
		return terminal && terminal->parentElement() && terminal->medium() == TerminalData::Signal
				&& !terminal->isHiddenByOptions() && terminal->hasRoomForWire();
	}

		/// What a terminal is to the tool: a signal end, a process end, or
		/// nothing
	DiagramEventAddBubble::Link linkTo(const Terminal *terminal)
	{
		if (isFreeSignal(terminal)) return DiagramEventAddBubble::Link::Signal;
		if (terminal && !terminal->isHiddenByOptions() && PidProcessConnection::isProcessEnd(terminal)) {
			return DiagramEventAddBubble::Link::Process;
		}
		return DiagramEventAddBubble::Link::None;
	}

	Qet::Orientation opposite(Qet::Orientation o)
	{
		return Qet::Orientation((int(o) + 2) % 4);
	}

		/// The way the link leaves what is measured
	Qet::Orientation wayOutOf(const DiagramEventAddBubble::Target &target, const QPointF &toward)
	{
		if (target.link == DiagramEventAddBubble::Link::Tap) {
			return PidTee::branchFacing(target.spot, toward);
		}
		return target.terminal ? PidProcessConnection::wayOut(target.terminal) : Qet::North;
	}
}

/**
	@brief DiagramEventAddBubble::Target::isValid
*/
bool DiagramEventAddBubble::Target::isValid() const
{
	if (!refusal.isEmpty()) return false;
	switch (link) {
		case Link::Signal:
		case Link::Process: return !terminal.isNull();
		case Link::Tap: return spot.isValid();
		case Link::None: break;
	}
	return false;
}

/**
	@brief DiagramEventAddBubble::Target::point
*/
QPointF DiagramEventAddBubble::Target::point() const
{
	if (link == Link::Tap) return spot.point;
	return terminal ? terminal->dockConductor() : QPointF();
}

/**
	@brief DiagramEventAddBubble::DiagramEventAddBubble
	@param diagram : the folio of the tool
*/
DiagramEventAddBubble::DiagramEventAddBubble(Diagram *diagram) :
	DiagramEventInterface(diagram)
{
		//Done here as well as in init(): Diagram::setEventInterface() calls
		//init() only when it replaces another tool.
	init();
		//The tool which ran before is destroyed after this constructor
		//returns, and clears the status bar: the hint waits for it.
	QTimer::singleShot(0, this, [this]() { showHint(); });
}

DiagramEventAddBubble::~DiagramEventAddBubble()
{
	clearPreview();
	if (m_hovered) {
		m_hovered->showHover(false, QColor());
	}
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::DefaultContextMenu);
		}
	}
	clearHint();
}

/**
	@brief DiagramEventAddBubble::init
	While the tool runs, the right button belongs to it alone.
*/
void DiagramEventAddBubble::init()
{
	m_running = true;
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::NoContextMenu);
		}
	}
}

/**
	@brief DiagramEventAddBubble::toolSymbol
	See the declaration
*/
ElementsLocation DiagramEventAddBubble::toolSymbol(const Diagram *diagram, const QString &role)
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

/**
	@brief DiagramEventAddBubble::waysOf
	See the declaration
*/
bool DiagramEventAddBubble::waysOf(const Element *tap, Terminal **run1, Terminal **run2,
								   Terminal **signal)
{
	if (!tap) return false;
	QList<Terminal *> nozzles, signals_;
	for (Terminal *t : tap->terminals()) {
		if (t->medium() == TerminalData::Pipe) nozzles << t;
		else if (t->medium() == TerminalData::Signal && !t->isHiddenByOptions()) signals_ << t;
	}
	if (nozzles.size() != 2 || signals_.size() != 1
		|| !Qet::isOpposed(nozzles.at(0)->orientation(), nozzles.at(1)->orientation())
		|| Qet::isOpposed(nozzles.at(0)->orientation(), signals_.at(0)->orientation())
		|| nozzles.at(0)->orientation() == signals_.at(0)->orientation()
		|| nozzles.at(1)->orientation() == signals_.at(0)->orientation()) {
		return false;
	}
	if (run1) *run1 = nozzles.at(0);
	if (run2) *run2 = nozzles.at(1);
	if (signal) *signal = signals_.at(0);
	return true;
}

/**
	@brief DiagramEventAddBubble::armOf
	See the declaration
*/
qreal DiagramEventAddBubble::armOf(const Element *tap)
{
	Terminal *run1 = nullptr, *run2 = nullptr;
	if (!waysOf(tap, &run1, &run2, nullptr)) return 0;
	return QLineF(run1->dockConductor(), run2->dockConductor()).length() / 2;
}

/**
	@brief DiagramEventAddBubble::build
	See the declaration
*/
Element *DiagramEventAddBubble::build(Diagram *diagram, const QString &role, QString *error,
									  bool import)
{
	const bool tap = role == PidCodification::instrumentTapRole();
	auto fail = [error, tap](bool set) -> Element * {
		if (error) {
			if (!set) {
				*error = tap ? tr("No instrument tap is set to put on a pipe: choose one (%1).",
								  "linked bubble tool").arg(whereToChoose())
							 : tr("No bubble is set for the tool: choose one (%1).",
								  "linked bubble tool").arg(whereToChoose());
			} else {
				*error = tap ? tr("The instrument tap of the project needs two nozzles facing each "
								  "other and a signal terminal aside: choose another one (%1).",
								  "linked bubble tool").arg(whereToChoose())
							 : tr("The bubble of the project needs a signal terminal: choose another "
								  "one (%1).", "linked bubble tool").arg(whereToChoose());
			}
		}
		return nullptr;
	};
	if (!diagram || !diagram->project()) return fail(false);
	const ElementsLocation location = toolSymbol(diagram, role);
	if (!location.isElement()) {
		return fail(!diagram->project()->pidCodification().toolSymbol(role).isEmpty());
	}
	ElementsLocation used = location;
	if (import && !(location.isProject() && location.project() == diagram->project())) {
		used = diagram->project()->importElement(used);
	}
	if (!used.exist()) return fail(true);
	int state = 0;
	Element *element = ElementFactory::Instance()->createElement(used, nullptr, &state);
	if (!element || state) {
		delete element;
		return fail(true);
	}
	const PidCodification &codes = diagram->project()->pidCodification();
	element->takeLabelSize(codes);
	element->takeOptionDefaults(codes);
	element->takeIdentifier(codes);
		//A list its options leave one value has it at once (step 9a-bis)
	PidDataOptions::takeData(element, codes);
	const bool fits = tap ? waysOf(element, nullptr, nullptr, nullptr)
						  : bubbleEnd(element, QPointF()) != nullptr;
	if (!fits) {
		delete element;
		return fail(true);
	}
	return element;
}

/**
	@brief DiagramEventAddBubble::fit
	See the declaration
*/
Terminal *DiagramEventAddBubble::fit(Element *tap, const PidTee::Spot &spot, Qet::Orientation aside)
{
	Terminal *run1 = nullptr, *run2 = nullptr, *signal = nullptr;
	if (spot.corner || !waysOf(tap, &run1, &run2, &signal)) return nullptr;
	const int turns = (int(aside) - int(signal->orientation()) + 4) % 4;
	tap->setRotation(tap->rotation() + 90.0 * turns);
	tap->setPos(QPointF());
	const QPointF middle = (run1->dockConductor() + run2->dockConductor()) / 2;
	tap->setPos(spot.point - middle);
		//Its nozzles along the pipe
	bool back = false, forward = false;
	for (const Terminal *t : {run1, run2}) {
		back = back || t->orientation() == spot.back;
		forward = forward || t->orientation() == spot.forward;
	}
	return back && forward ? signal : nullptr;
}

/**
	@brief DiagramEventAddBubble::bubbleEnd
	See the declaration
*/
Terminal *DiagramEventAddBubble::bubbleEnd(const Element *bubble, const QPointF &point)
{
	if (!bubble) return nullptr;
	Terminal *nearest = nullptr;
	qreal nearest_distance = 0;
	for (Terminal *t : bubble->terminals())
	{
		if (t->medium() != TerminalData::Signal || t->isHiddenByOptions() || !t->hasRoomForWire()) {
			continue;
		}
		const qreal distance = QLineF(t->dockConductor(), point).length();
		if (!nearest || distance < nearest_distance) {
			nearest = t;
			nearest_distance = distance;
		}
	}
	return nearest;
}

/**
	@brief DiagramEventAddBubble::targetAt
	See the declaration
*/
DiagramEventAddBubble::Target DiagramEventAddBubble::targetAt(const Diagram *diagram,
															  const QPointF &scene_pos)
{
	Target target;
	if (!diagram) return target;

		//A terminal near the click
	const QRectF area(scene_pos.x() - kReach, scene_pos.y() - kReach, 2 * kReach, 2 * kReach);
	qreal nearest = 0;
	for (QGraphicsItem *item : diagram->items(area))
	{
		auto *terminal = qgraphicsitem_cast<Terminal *>(item);
		const Link link = linkTo(terminal);
		if (link == Link::None) continue;
		const qreal distance = QLineF(scene_pos, terminal->dockConductor()).length();
		if (distance > kReach) continue;
		if (!target.terminal || distance < nearest) {
			target.terminal = terminal;
			target.link = link;
			nearest = distance;
		}
	}

		//Else the symbol clicked: its nearest free signal terminal, else
		//its nearest free nozzle
	if (!target.terminal)
	{
		Element *symbol = nullptr;
		for (QGraphicsItem *item : diagram->items(scene_pos)) {
			if (item->isVisible() && item->topLevelItem()->type() == Element::Type) {
				symbol = static_cast<Element *>(item->topLevelItem());
				break;
			}
		}
		if (symbol)
		{
			for (Link wanted : {Link::Signal, Link::Process})
			{
				for (Terminal *t : symbol->terminals())
				{
					if (linkTo(t) != wanted) continue;
					const qreal distance = QLineF(scene_pos, t->dockConductor()).length();
					if (!target.terminal || distance < nearest) {
						target.terminal = t;
						target.link = wanted;
						nearest = distance;
					}
				}
				if (target.terminal) break;
			}
			if (!target.terminal) {
				target.refusal = tr("This symbol has no free signal terminal nor free nozzle to link "
									"a bubble to.", "linked bubble tool");
				return target;
			}
		}
	}

	if (target.terminal)
	{
			//A free end is closed by the blind flange of the project: there
			//must be one (PidProcessConnection::draw())
		if (target.link == Link::Process && PidFreeEnd::pipeOf(target.terminal)
			&& !PidProcessConnection::blindFlangeSymbol(diagram).isElement()) {
			target.refusal = tr("No blind flange is set to close a free end: choose one (%1).",
								"linked bubble tool").arg(whereToChoose());
		}
		return target;
	}

		//Else the pipe clicked: the instrument tap goes there
	Conductor *line = PidTee::conductorAt(diagram, scene_pos);
	if (!line) {
		target.refusal = tr("Nothing here: click on a pipe, a free nozzle, a free end or a free signal "
							"terminal.", "linked bubble tool");
		return target;
	}
	target.link = Link::Tap;
	if (line->medium() != TerminalData::Pipe) {
		target.refusal = tr("A bubble is linked to a pipe, not to a signal line nor to a wire.",
							"linked bubble tool");
		return target;
	}
	QString why;
	Element *tap = build(const_cast<Diagram *>(diagram), PidCodification::instrumentTapRole(), &why,
						 false);
	if (!tap) {
		target.refusal = why;
		return target;
	}
	const qreal arm = armOf(tap);
	delete tap;
	target.spot = PidTee::spotOn(line, scene_pos, arm);
	if (!target.spot.refusal.isEmpty() || target.spot.corner) {
		target.refusal = tr("No room for an instrument tap here: it keeps one step of the grid from "
							"the nozzles and the bends. Click further from them.", "linked bubble tool");
	}
	return target;
}

/**
	@brief DiagramEventAddBubble::place
	See the declaration
*/
Element *DiagramEventAddBubble::place(Diagram *diagram, const Target &target,
									  const QPointF &bubble_pos, QString *message, qreal rotation)
{
	auto say = [message](const QString &text) {
		if (message) *message = text;
	};
	say(QString());
	if (!diagram || diagram->isReadOnly() || !diagram->project()) return nullptr;
	if (!target.isValid()) {
		say(target.refusal);
		return nullptr;
	}
	QString why;
	Element *bubble = build(diagram, PidCodification::bubbleRole(), &why);
	if (!bubble) {
		say(why);
		return nullptr;
	}
	bubble->setRotation(rotation);
	bubble->setPos(bubble_pos);

	Element *tap = nullptr;
	Terminal *tap_signal = nullptr;
	if (target.link == Link::Tap)
	{
		tap = build(diagram, PidCodification::instrumentTapRole(), &why);
		if (tap) {
			tap_signal = fit(tap, target.spot, PidTee::branchFacing(target.spot, bubble_pos));
		}
		if (!tap_signal) {
			delete tap;
			delete bubble;
			say(why.isEmpty() ? target.refusal : why);
			return nullptr;
		}
	}

	const QPointF reached = tap_signal ? tap_signal->dockConductor() : target.point();
	Terminal *end = bubbleEnd(bubble, reached);
	auto *undo = new QUndoCommand(tr("add a linked bubble", "undo caption"));
	if (tap) {
		PidTee::cut(diagram, target.spot.pipe, {target.spot}, {tap}, undo);
	}
	diagram->addItem(bubble);
	new AddGraphicsObjectCommand(bubble, diagram, bubble->pos(), undo);
	bubble->setUpFormula(true, undo);
		//The unit of the "P&ID data" toolbar, as any symbol placed (step
		//9b-2a): nothing numbered. Its model is known once on the folio
	const QString unit = PidNextPipe::of(diagram->project()).unit;
	if (!unit.isEmpty() && !bubble->pidTagModel().isEmpty()) {
		DiagramContext information = bubble->elementInformations();
		information.addValue(PidTag::unitKey(), unit);
		bubble->setElementInformations(information);
	}

	QUndoStack &stack = diagram->undoStack();
	if (tap)
	{
			//A process connection from the signal terminal of the tap
		auto *line = new Conductor(end, tap_signal);
		ConductorProperties properties = line->properties();
		properties.m_signal.signal_type = SignalProperties::ProcessConnection;
		line->setProperties(properties);
		new AddGraphicsObjectCommand(line, diagram, QPointF(), undo);
		ConductorAutoNumerotation numbering(line, diagram, undo);
		numbering.numerate();
		stack.push(undo);
		say(tr("Bubble placed, linked to the instrument tap put on the pipe.", "linked bubble tool"));
		return bubble;
	}

		//The line drawn after the bubble is on the folio: one step for both
	stack.beginMacro(undo->text());
	stack.push(undo);
	Conductor *line = nullptr;
	QString note;
	if (target.link == Link::Process) {
		line = PidProcessConnection::draw(end, target.terminal, &note);
	} else {
		QStringList notes;
		line = end->connectTo(target.terminal, &notes);
		note = notes.join(QLatin1Char(' '));
	}
	stack.endMacro();
	if (!line) {
			//Nothing left of the bubble
		stack.undo();
		say(note.isEmpty() ? tr("The bubble could not be linked there.", "linked bubble tool") : note);
		return nullptr;
	}
	QString said = target.link == Link::Process
			? tr("Bubble placed, linked to the process.", "linked bubble tool")
			: tr("Bubble placed, linked by a signal line.", "linked bubble tool");
	if (!note.isEmpty()) said += QLatin1Char(' ') + note;
	say(said);
	return bubble;
}

/**
	@brief DiagramEventAddBubble::choose
	The first click: what the bubble is linked to
*/
void DiagramEventAddBubble::choose(const QPointF &scene_pos)
{
	const Target target = targetAt(m_diagram, scene_pos);
	if (!target.isValid()) {
		showHint(target.refusal);
		return;
	}
	QString why;
	m_preview = build(m_diagram, PidCodification::bubbleRole(), &why, false);
	if (!m_preview) {
		showHint(why);
		return;
	}
	m_target = target;
	m_mouse = scene_pos;
	m_preview->setOpacity(0.5);
	m_preview->setAcceptedMouseButtons(Qt::NoButton);
	m_diagram->addItem(m_preview);
	if (m_target.terminal) {
		m_hovered = m_target.terminal;
		m_hovered->showHover(true, QColor(Qt::darkGreen));
	}
	showPreview(scene_pos);
	showHint();
}

/**
	@brief DiagramEventAddBubble::takeBack
	The first click taken back
*/
void DiagramEventAddBubble::takeBack()
{
	clearPreview();
	if (m_hovered) {
		m_hovered->showHover(false, QColor());
		m_hovered.clear();
	}
	m_target = Target();
}

/**
	@brief DiagramEventAddBubble::showPreview
	The bubble on the grid at the mouse, and the line which will link it
*/
void DiagramEventAddBubble::showPreview(const QPointF &scene_pos)
{
	if (!m_preview || !m_diagram) return;
	m_preview->setPos(Diagram::snapToGrid(scene_pos));
	const QPointF from = m_target.point();
	const Terminal *end = bubbleEnd(m_preview, from);
	if (!end) return;
	const QList<QPointF> route = Conductor::defaultRoute(from, wayOutOf(m_target, m_preview->pos()),
														 end->dockConductor(), end->orientation(), 0,
														 Conductor::turnsAtTerminals(m_diagram));
	QPainterPath path;
	if (route.size() >= 2) {
		path.moveTo(route.constFirst());
		for (int i = 1 ; i < route.size() ; ++i) path.lineTo(route.at(i));
	}
	if (!m_link_preview)
	{
		m_link_preview = new QGraphicsPathItem();
		m_link_preview->setZValue(1000000);
		m_link_preview->setAcceptedMouseButtons(Qt::NoButton);
		m_link_preview->setBrush(Qt::NoBrush);
		QPen pen(Qt::darkGreen, 1.0, Qt::DashLine);
		pen.setCosmetic(true);
		m_link_preview->setPen(pen);
		m_diagram->addItem(m_link_preview);
	}
	m_link_preview->setPath(path);
}

/**
	@brief DiagramEventAddBubble::clearPreview
*/
void DiagramEventAddBubble::clearPreview()
{
	if (m_preview) {
		if (m_diagram && m_preview->scene() == m_diagram) m_diagram->removeItem(m_preview);
		delete m_preview;
		m_preview = nullptr;
	}
	if (m_link_preview) {
		if (m_diagram && m_link_preview->scene() == m_diagram) m_diagram->removeItem(m_link_preview);
		delete m_link_preview;
		m_link_preview = nullptr;
	}
}

/**
	@brief DiagramEventAddBubble::mousePressEvent
*/
void DiagramEventAddBubble::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	if (Q_UNLIKELY(!m_diagram || m_diagram->isReadOnly())) {
		return;
	}
		//Nothing is picked nor moved while the tool runs, whatever the button
	event->setAccepted(true);
	if (event->button() == Qt::RightButton)
	{
		if (m_preview) {
			takeBack();
			showHint();
			return;
		}
			//finish() destroys this tool: nothing after it
		m_running = false;
		emit finish();
		return;
	}
	if (event->button() != Qt::LeftButton) {
		return;
	}
	if (!m_preview) {
		choose(event->scenePos());
		return;
	}
	const Target target = m_target;
	const QPointF where = m_preview->pos();
	const qreal rotation = m_preview->rotation();
		//Neither the bubble which follows the mouse nor the mark in the way
	takeBack();
	QString message;
	place(m_diagram, target, where, &message, rotation);
	showHint(message);
}

/**
	@brief DiagramEventAddBubble::handlesShortcutOverride
	Space belongs to the tool while a bubble follows the mouse: it never
	rotates a selection meanwhile
*/
bool DiagramEventAddBubble::handlesShortcutOverride(QKeyEvent *event) const
{
	return m_preview && event && event->key() == Qt::Key_Space
			&& event->modifiers() == Qt::NoModifier;
}

/**
	@brief DiagramEventAddBubble::keyPressEvent
	Space, while a bubble follows the mouse, makes it stand or lie (step
	9b-2f); Esc leaves the tool
*/
void DiagramEventAddBubble::keyPressEvent(QKeyEvent *event)
{
	if (m_preview && event->key() == Qt::Key_Space && event->modifiers() == Qt::NoModifier)
	{
		m_preview->setRotation(PidOrientation::turned(m_preview->rotation(),
													  PidOrientation::uprightTurn(m_preview)));
		showPreview(m_mouse);
		event->setAccepted(true);
		return;
	}
	DiagramEventInterface::keyPressEvent(event);
}

/**
	@brief DiagramEventAddBubble::mouseMoveEvent
*/
void DiagramEventAddBubble::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
	m_mouse = event->scenePos();
	if (m_preview) {
		showPreview(m_mouse);
	}
}

/**
	@brief DiagramEventAddBubble::mouseReleaseEvent
*/
void DiagramEventAddBubble::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddBubble::showHint
	@param message : shown before the usual hint when not empty
*/
void DiagramEventAddBubble::showHint(const QString &message) const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst());
	if (!editor) {
		return;
	}
	const QString hint = m_preview
			? tr("Click where the bubble goes; Space: stand or lie; right click: take back; Esc: "
				 "quit the tool", "linked bubble tool")
			: tr("Click on what is measured or controlled: a pipe, a free nozzle, a free end or a "
				 "free signal terminal; right click or Esc: quit the tool", "linked bubble tool");
	editor->statusBar()->showMessage(message.isEmpty() ? hint : message + QLatin1Char(' ') + hint);
}

/**
	@brief DiagramEventAddBubble::clearHint
*/
void DiagramEventAddBubble::clearHint() const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	if (auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst())) {
		editor->statusBar()->clearMessage();
	}
}

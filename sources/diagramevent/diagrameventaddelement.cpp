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
#include "diagrameventaddelement.h"
#include "../projectcheck/contactdirection.h"
#include "../projectcheck/designationside.h"
#include "../devicetype/devicetypeplacement.h"
#include "../ui/devicetypechooser.h"
#include "../ui/elementtagwidget.h"
#include "../ui/placelabelpartdialog.h"
#include "../utils/qetsettings.h"
#include <qetproject.h>
#include <conductorautonumerotation.h>
#include <diagram.h>
#include <undocommand/addgraphicsobjectcommand.h>
#include <undocommand/deleteqgraphicsitemcommand.h>
#include <undocommand/fillunsizedpipescommand.h>
#include <factory/elementfactory.h>
#include <qetapp.h>
#include <qetdiagrameditor.h>
#include <qetgraphicsitem/element.h>
#include <qetgraphicsitem/conductor.h>
#include <qetgraphicsitem/terminal.h>
#include <qet.h>
#include <qetinformation.h>
#include <autobreakconductor.h>
#include <connectionsymbols.h>
#include <diagramcontent.h>
#include <autoconnect.h>
#include <pidtag.h>
#include <pidnextpipe.h>
#include <piddataoptions.h>
#include <pidnozzlemagnet.h>
#include <pidlinemagnet.h>
#include <pidorientation.h>
#include <shortcutmanager.h>
#include <QPointer>
#include <QTimer>
#include <QGraphicsLineItem>
#include <QGraphicsPathItem>
#include <QPainterPath>
#include <limits>

/**
	@brief DiagramEventAddElement::DiagramEventAddElement
	Defaut constructor
	@param location :location of diagram
	@param diagram : diagram owner of this event
	@param pos : first pos of item ( optional, by defaut QPointF(0,0) )
*/
DiagramEventAddElement::DiagramEventAddElement(ElementsLocation &location, Diagram *diagram, QPointF pos) :
	DiagramEventInterface(diagram),
	m_location(location),
	m_element(nullptr)
{
		//Check if there is an element at this location
	if (location.isElement() && location.exist())
	{
			//location is an element, we build it, if build fail,
			//m_running stay to false (by default), so this interface will be deleted at next event
		if (buildElement())
		{
			init();
			m_element -> setPos(pos);
				//Where it stands until the mouse moves (changeType())
			m_last_pos = pos;
			m_element -> displayHelpLine(true);
			m_element -> setFlag(QGraphicsItem::ItemIsSelectable, false);
			m_diagram -> addItem(m_element);
			m_running = true;
				//P&ID fork (step 9b-2e): it shows the functional unit of the
				//next symbol of its project, and follows it
			followNextUnit();
			connect(&PidNextPipe::instance(), &PidNextPipe::changed, this, [this](QETProject *project) {
				if (m_diagram && project == m_diagram->project()) {
					followNextUnit();
				}
			});

			if (!diagram->views().isEmpty()) {
				const auto qde = QETApp::diagramEditorAncestorOf(diagram->views().at(0));
				if (qde) {
					m_status_bar = qde->statusBar();
				}
			} else {
				m_status_bar.clear();
			}
		}
	}
}

/**
	@brief DiagramEventAddElement::~DiagramEventAddElement
	Destructor
	Enable context menu for each view of diagram
*/
DiagramEventAddElement::~DiagramEventAddElement()
{
	PidNozzleMagnet::clearMark();
	PidLineMagnet::clearMark();
	endDrag();
	if (m_element)
	{
		m_diagram->removeItem(m_element);
		m_element->deleteLater();
	}

		//Not what was said of a pipe joined automatically (step 9b-2a)
	if (m_status_bar && !PidNextPipe::noteShownIn(m_status_bar)) {
		m_status_bar->clearMessage();
	}

	for (auto view : m_diagram->views())
		view -> setContextMenuPolicy(Qt::DefaultContextMenu);
}

/**
	@brief DiagramEventAddElement::mouseMoveEvent
	Move the element to new pos of mouse
	the event is always accepted
	@param event
*/
void DiagramEventAddElement::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
		//Pressed and dragged: copies along the drag
	if (m_element && m_pressed && (event->buttons() & Qt::LeftButton))
	{
		const QPointF to = Diagram::snapToGrid(event->scenePos());
		if (!m_dragging && QLineF(m_press_pos, to).length() >= Diagram::xGrid)
			m_dragging = true;
		if (m_dragging) {
			updateDrag(to);
			event->setAccepted(true);
			return;
		}
	}

	if (m_element)
	{
			//Ctrl held places without the magnets, as it frees from the
			//axis in the pipe tool (step 8r-4)
		follow(event->scenePos(), (event->modifiers() & Qt::ControlModifier)
			   ? 0 : Terminal::magnetSceneRadius(event));
	}
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddElement::follow
	See the declaration
*/
void DiagramEventAddElement::follow(const QPointF &scene_pos, qreal radius)
{
	m_last_pos = scene_pos;
	m_last_radius = radius;
		//The quarter turn of the magnet of the lines is its own, and the
		//mirrors it gave on a bend: taken back before looking again
	PidLineMagnet::Snap given;
	given.turn = m_line_turn;
	given.flip_h = m_line_flip_h;
	given.flip_v = m_line_flip_v;
	PidLineMagnet::takeBack(m_element, given);
	m_line_turn = 0;
	m_line_flip_h = m_line_flip_v = false;
	m_on_line = false;
	m_element->setPos(Diagram::snapToGrid(scene_pos));
		//Near a free nozzle of another symbol, a nozzle of this one comes
		//against it (P&ID, 5l-1c)
	const PidNozzleMagnet::Snap snap = PidNozzleMagnet::find({m_element}, radius);
	if (!snap.isNull()) {
		PidLineMagnet::clearMark();
		m_element->QGraphicsItem::setPos(m_element->pos() + snap.step);
			//An end of a line stands as it will once dropped, turned about
			//its nozzle (step 10-d-1); taken back as the quarter turn of the
			//magnet of the lines
		if (snap.turn != 0) {
			const QPointF dock = snap.own->dockConductor();
			m_element->setRotation(PidOrientation::turned(m_element->rotation(), snap.turn));
			m_element->QGraphicsItem::setPos(m_element->pos() + dock - snap.own->dockConductor());
			m_line_turn = snap.turn;
		}
		PidNozzleMagnet::mark(snap.target);
		showPlacingHint();
		return;
	}
	PidNozzleMagnet::clearMark();
		//Else near a pipe, a symbol of a line comes onto its axis, turned
		//along it (step 8r-4 a, b)
	const PidLineMagnet::Snap line = PidLineMagnet::catchOn(m_element, radius, {m_element});
	if (line.isNull()) {
		PidLineMagnet::clearMark();
	} else {
		m_line_turn = line.turn;
		m_line_flip_h = line.flip_h;
		m_line_flip_v = line.flip_v;
		m_on_line = true;
		m_element->QGraphicsItem::setPos(m_element->pos() + line.step);
		PidLineMagnet::mark(line);
	}
	showPlacingHint();
}

/**
	@brief DiagramEventAddElement::showPlacingHint
	See the declaration. Where the symbol is, as before; for a P&ID symbol
	the keys it takes while placed (step 8r-4).
*/
void DiagramEventAddElement::showPlacingHint() const
{
	if (!m_status_bar || !m_element) {
		return;
	}
		//What was said of a pipe the last symbol placed joined stays for
		//its time (step 9b-2a)
	if (PidNextPipe::noteShownIn(m_status_bar)) {
		return;
	}
	const QPointF pos_ = m_element->pos();
	QString text = QString("x %1 : y %2").arg(QString::number(pos_.x()), QString::number(pos_.y()));
	if (PidOrientation::isPid(m_element)) {
		text += QStringLiteral(" ; ") + tr("Space: lying / standing; M: flow; F: top on the other side; "
										   "Ctrl: no magnet", "placing a symbol");
	}
	m_status_bar->showMessage(text);
}

/**
	@brief DiagramEventAddElement::mirrorKey
	See the declaration
*/
int DiagramEventAddElement::mirrorKey(const QKeyEvent *event) const
{
	if (!m_element || !event || !PidOrientation::isPid(m_element)) {
		return 0;
	}
	const int key = event->key();
	if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt || key == Qt::Key_Meta) {
		return 0;
	}
	const Qt::KeyboardModifiers mods = event->modifiers()
			& (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
	const QKeySequence pressed(mods != Qt::NoModifier ? (int(mods) | key) : key);
		//The keys of the mirrors of the selection, as the user set them; M
		//and F, their defaults, when no editor registered them
	const auto matches = [&pressed](const char *action, Qt::Key default_key) {
		QKeySequence sequence = ShortcutManager::instance().currentSequence(QString::fromLatin1(action));
		if (sequence.isEmpty()) {
			sequence = QKeySequence(default_key);
		}
		return sequence.matches(pressed) == QKeySequence::ExactMatch;
	};
	if (matches("diagrameditor.mirror_horizontal", Qt::Key_M)) {
		return 1;
	}
	if (matches("diagrameditor.mirror_vertical", Qt::Key_F)) {
		return 2;
	}
	return 0;
}

/**
	@brief DiagramEventAddElement::handlesShortcutOverride
	See the declaration
*/
bool DiagramEventAddElement::handlesShortcutOverride(QKeyEvent *event) const
{
	return mirrorKey(event) != 0;
}

/**
	@brief DiagramEventAddElement::mousePressEvent
	Do nothing, but return true for not transit the event to other thing in diagram.
	the event is always accepted
	@param event
*/
void DiagramEventAddElement::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	m_drag_cancelled = false;
	if (m_element && event->button() == Qt::LeftButton && !m_placed
		&& (AutoConnect::isOn(m_diagram)
		    || (m_diagram->project()->autoConductor() && AutoConnect::dragPlacesWithAutoConductor()))) {
		m_pressed = true;
		m_press_pos = Diagram::snapToGrid(event->scenePos());
	}
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddElement::mouseReleaseEvent
	Right button finish this event (isRunning = false) and emit finish.
	Left button add an element to diagram
	the event is always accepted
	@param event
*/
void DiagramEventAddElement::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	if (m_element)
	{
		if (event->button() == Qt::RightButton)
		{
			m_diagram->removeItem(m_element);
			m_element->deleteLater();
			m_element = nullptr;
			m_running = false;
			emit finish();
		}
		else if (event->button() == Qt::LeftButton)
		{
			if (m_drag_cancelled) {
					//The release of a drag given up with Escape places nothing
				m_drag_cancelled = false;
			} else if (m_dragging) {
				const QList<QPointF> positions = m_drag_positions;
				endDrag();
				addElements(positions);
			} else {
				endDrag();
				addElement();
			}
		}
	}

	event->setAccepted(true);
}

/**
	@brief DiagramEventAddElement::mouseDoubleClickEvent
	If mouse left double clic, finish this event (isRunning = false) and emit finish
	the event is always accepted
	@param event
*/
void DiagramEventAddElement::mouseDoubleClickEvent(QGraphicsSceneMouseEvent *event)
{
	if (m_element && (event -> button() == Qt::LeftButton))
	{
		m_diagram->removeItem(m_element);
		m_element->deleteLater();
		m_element = nullptr;
		m_running = false;
		emit finish();
	}
	
	event->setAccepted(true);
}

/**
	@brief DiagramEventAddElement::keyPressEvent
	Press space key rotate the element to 90° (return true)
	else  call DiagramEventInterface::keyPressEvent(event), and return the value.
	@param event
*/
void DiagramEventAddElement::keyPressEvent(QKeyEvent *event)
{
	if (m_element && event->key() == Qt::Key_Space && PidOrientation::isPid(m_element))
	{
			//A P&ID symbol lies or stands, its top up or on the left (step
			//9b-2f). Where the mouse is, the turn the magnets gave is taken
			//back first: the symbol as the user turned it lies or stands,
			//then the magnets look again
		if (m_dragging) {
			m_element->setRotation(PidOrientation::turned(m_element->rotation(),
														  PidOrientation::uprightTurn(m_element)));
			if (m_drag_line)
				updateDrag(m_drag_line->line().p2());
		} else {
			const bool on_line = m_on_line;
			PidLineMagnet::Snap given;
			given.turn = m_line_turn;
			given.flip_h = m_line_flip_h;
			given.flip_v = m_line_flip_v;
			PidLineMagnet::takeBack(m_element, given);
			m_line_turn = 0;
			m_line_flip_h = m_line_flip_v = false;
				//On a line, which says how it lies, its flow reversed, as M
				//does: its top stays where it is
			if (on_line) {
				m_element->setHorizontalMirror(!m_element->hasHorizontalMirror());
			} else {
				m_element->setRotation(PidOrientation::turned(m_element->rotation(),
															  PidOrientation::uprightTurn(m_element)));
			}
			follow(m_last_pos, m_last_radius);
		}
		event->setAccepted(true);
	}
	else if (m_element && event->key() == Qt::Key_Space)
	{
			//On a line, end for end: it stays along it (step 8r-4 b)
		if (m_on_line && !m_dragging) {
			m_element->setRotation(m_element->rotation() + 180);
			follow(m_last_pos, m_last_radius);
		} else if (m_diagram->project() && m_diagram->project()->contactsIecWay()
				   && ContactDirection::isContact(m_element)) {
				//IEC 61082-1 7.4.4.4, when the project asks for it: a
				//contact goes from operating left to right on a vertical line
				//to operating upwards on a horizontal one, and back
			m_element->setRotation(ContactDirection::nextIecRotation(
									   m_element, m_element->rotation()));
		} else {
			m_element->setRotation(m_element->rotation() + 90);
		}
		if (m_dragging && m_drag_line)
			updateDrag(m_drag_line->line().p2());
		event->setAccepted(true);
	}
	else if (const int mirror = mirrorKey(event))
	{
			//A mirror of the symbol itself, lying or standing (step 9b-2f):
			//M reverses its flow, F puts its top on the other side. A P&ID
			//symbol is mirrored about its hotspot, on the axis of its line,
			//which is where the mouse holds it (step 8r-4)
		if (mirror == 1) {
			m_element->setHorizontalMirror(!m_element->hasHorizontalMirror());
		} else {
			m_element->setVerticalMirror(!m_element->hasVerticalMirror());
		}
		if (m_dragging && m_drag_line)
			updateDrag(m_drag_line->line().p2());
		event->setAccepted(true);
	}
	else if (m_dragging && event->key() == Qt::Key_Escape)
	{
			//Escape gives up the drag, not the placing
		endDrag();
		m_drag_cancelled = true;
		event->setAccepted(true);
	}
	else {
		DiagramEventInterface::keyPressEvent(event);
	}
}

/**
	@brief DiagramEventAddElement::init
	Init this event.
*/
void DiagramEventAddElement::init()
{
	foreach(QGraphicsView *view, m_diagram->views())
		view->setContextMenuPolicy(Qt::NoContextMenu);
}

/**
	@brief DiagramEventAddElement::setLike
	Make the symbol being placed, and every copy dropped from now on, look
	like @a source: same options (status of works included), same diameters of
	its nozzles and same rotation. A P&ID symbol also gives what its tag
	section shows (carriedKeys(): its functional unit, train, letters, the
	code of the item of a valve, the set pressure of a safety valve, what is
	written beside a bubble), written on the symbol being placed, where the
	panel shows it and may change it (step 9b-2e); when its project has a
	model of tag, each copy dropped gets the next order (tagLike()).
	What belongs to the device itself -- its order, label, the other
	information -- is not copied.
*/
void DiagramEventAddElement::setLike(const Element *source)
{
	if (!source || !m_element) {
		return;
	}
	m_like = true;
	m_like_choices = source->optionChoices();
	m_element->setOptionChoices(m_like_choices);
	m_like_nozzles = source->nozzleDiameters();
	m_element->setNozzleDiameters(m_like_nozzles);
	m_like_connections = source->nozzleConnections();
	m_element->setNozzleConnections(m_like_connections);
	m_like_marks = source->nozzleMarks();
	m_element->setNozzleMarks(m_like_marks);
	m_like_unlinked = source->unlinkedNozzles();
	m_element->setUnlinkedNozzles(m_like_unlinked);
	m_element->setRotation(source->rotation());
		//What the tag section shows of the model, its order left out: on the
		//symbol which follows the mouse, where the panel shows it and every
		//copy takes it (step 9b-2e); the unit of the next symbol no more
	DiagramContext information = m_element->elementInformations();
	const DiagramContext &model = source->elementInformations();
	for (const QString &key : carriedKeys(source))
	{
		const QString value = model.value(key).toString().trimmed();
		if (value.isEmpty()) {
			information.remove(key);
		} else {
			information.addValue(key, value);
		}
		m_set_tag.insert(key, value);
	}
	m_element->setElementInformations(information);
}

/**
	@brief DiagramEventAddElement::placing
	See the declaration
*/
DiagramEventAddElement *DiagramEventAddElement::placing(const Element *element)
{
	const Diagram *folio = element ? element->diagram() : nullptr;
	auto *tool = folio ? qobject_cast<DiagramEventAddElement *>(folio->eventInterface()) : nullptr;
	return tool && tool->isRunning() && tool->m_element == element ? tool : nullptr;
}

/**
	@brief DiagramEventAddElement::carriedKeys
	See the declaration. The letters a valve takes from its bubble are not
	its own.
*/
QStringList DiagramEventAddElement::carriedKeys(const Element *element)
{
	QStringList keys = ElementTagWidget::shownKeys(element);
	keys.removeAll(PidTag::orderKey());
	keys.removeAll(PidTag::loopLettersKey());
	return keys;
}

/**
	@brief DiagramEventAddElement::tuneOptions
	See the declaration
*/
void DiagramEventAddElement::tuneOptions(const ElementOptions::Choices &choices)
{
	if (!m_element) {
		return;
	}
	m_element->setOptionChoices(m_element->elementData().m_options.withoutHidden(choices));
	m_like_choices = m_element->optionChoices();
	m_tuned_options = true;
}

/**
	@brief DiagramEventAddElement::tuneTag
	See the declaration
*/
void DiagramEventAddElement::tuneTag(const DiagramContext &information)
{
	if (!m_element) {
		return;
	}
	const auto unit = [this]() {
		return m_element->elementInformations().value(PidTag::unitKey()).toString().trimmed();
	};
	const QString before = unit();
		//What the panel changed stays with another type (changeType())
	const DiagramContext shown = m_element->elementInformations();
	for (const QString &key : carriedKeys(m_element)) {
		const QString value = information.value(key).toString().trimmed();
		if (shown.value(key).toString().trimmed() != value) {
			m_set_tag.insert(key, value);
		}
	}
	m_element->setElementInformations(information);
	const QString after = unit();
		//A "Create similar": the unit of its series only
	if (m_like || after == before || !m_diagram || !m_diagram->project()) {
		return;
	}
		//Known as given before the setting says it changed (followNextUnit())
	m_given_unit = after;
	PidNextPipe::Setting next = PidNextPipe::of(m_diagram->project());
	if (next.unit != after) {
		next.unit = after;
		PidNextPipe::set(m_diagram->project(), next);
	}
}

/**
	@brief DiagramEventAddElement::tuneNozzles
	See the declaration. In the order ChangeNozzleDiametersCommand gives them.
*/
void DiagramEventAddElement::tuneNozzles(const NozzleDiameters &diameters,
										 const NozzleConnections &connections,
										 const NozzleMarks &marks, const NozzleLinks &unlinked)
{
	if (!m_element) {
		return;
	}
	m_element->setNozzleMarks(marks);
	m_element->setNozzleConnections(connections);
	m_element->setNozzleDiameters(diameters);
	m_element->setUnlinkedNozzles(unlinked);
	m_like_nozzles = diameters;
	m_like_connections = connections;
	m_like_marks = marks;
	m_like_unlinked = unlinked;
}

/**
	@brief DiagramEventAddElement::changeType
	The symbol which follows the mouse becomes the one at @p location, which
	must be another type of it as "Change type" takes them
	(Element::canChangeLocationTo(): same size, same terminals). It is made
	anew from its symbol, as a copy dropped is, where the other stood, turned
	and mirrored the same, and keeps what was set in the panel or taken from
	the model of a "Create similar": the options the new symbol offers, the
	nozzles (they have the same names), the fields its tag section shows
	which were set, and its functional unit. An option never set is at the
	default of the project for the new symbol; the identifier of the tag is
	the one of the new type. No undo: nothing is on the folio yet. The panel
	of the selection is told by Diagram::eventInterfaceChanged(), "insert
	last element" and the buttons of the families by typeChanged().
	@param location : a symbol of a collection, or of the project
	@return true when the symbol being placed changed
*/
bool DiagramEventAddElement::changeType(const ElementsLocation &location)
{
	if (!m_element || m_dragging || !m_diagram || !m_diagram->project()) {
		return false;
	}
	ElementsLocation source = location;
	const ElementsLocation imported = m_diagram->project()->importElement(source);
	if (!imported.exist() || imported.projectCollectionPath() == m_integrate_path
		|| !m_element->canChangeLocationTo(imported)) {
		return false;
	}

		//Made as a copy dropped: options, nozzles and mirrors (createElement())
	const QString old_path = m_integrate_path;
	m_integrate_path = imported.projectCollectionPath();
	Element *next = createElement();
	if (!next) {
		m_integrate_path = old_path;
		return false;
	}
	if (m_like || m_tuned_options) {
			//An option the new symbol hides is forgotten, as "Change type"
			//does (ChangeElementLocationCommand)
		next->setOptionChoices(next->elementData().m_options.withoutHidden(m_like_choices));
		m_like_choices = next->optionChoices();
	}

		//What the tag section of the new symbol shows: the fields set, which
		//wait for a symbol showing them as the options do, and the unit,
		//which is the one of the next symbol when it was not set
	DiagramContext information = next->elementInformations();
	const QString unit = m_element->elementInformations().value(PidTag::unitKey()).toString().trimmed();
	for (const QString &key : carriedKeys(next))
	{
		const bool is_unit = key == PidTag::unitKey();
		if (is_unit ? unit.isEmpty() : !m_set_tag.contains(key)) {
			continue;
		}
		const QString value = is_unit ? unit : m_set_tag.value(key);
		if (value.isEmpty()) {
			information.remove(key);
		} else {
			information.addValue(key, value);
		}
	}
	next->setElementInformations(information);
		//Without a unit, it takes the one of the next symbol anew
		//(followNextUnit(), below)
	if (information.value(PidTag::unitKey()).toString().trimmed().isEmpty()) {
		m_given_unit.clear();
	}

	next->setFlag(QGraphicsItem::ItemIsSelectable, false);
	next->displayHelpLine(true);
	next->setRotation(m_element->rotation());
	next->setVisible(m_element->isVisible());
	PidNozzleMagnet::clearMark();
	PidLineMagnet::clearMark();
	m_diagram->removeItem(m_element);
	m_element->deleteLater();
	m_element = next;
	m_diagram->addItem(m_element);
	m_location = location;
		//A symbol a model of tag labels now, which the other was not
	followNextUnit();
		//Where the mouse was, the magnets looked at again: the quarter turn
		//and the mirrors a line gave the other are taken back from this one
	follow(m_last_pos, m_last_radius);

	emit typeChanged(location);
	emit m_diagram->eventInterfaceChanged();
	return true;
}

/**
	@brief DiagramEventAddElement::followNextUnit
	The symbol which follows the mouse takes the functional unit of the next
	symbol of its project (PidNextPipe, step 9b-2a), when a model of tag of
	its project labels it and it has no unit of its own, and follows that
	setting while it has the unit it was given: the panel shows the unit the
	copies take (step 9b-2e). Not in a "Create similar", whose copies take
	the unit of their model.
*/
void DiagramEventAddElement::followNextUnit()
{
	if (m_like || !m_element || !m_diagram || !m_diagram->project()
		|| m_element->pidTagModel().isEmpty()) {
		return;
	}
	DiagramContext information = m_element->elementInformations();
	if (information.value(PidTag::unitKey()).toString().trimmed() != m_given_unit) {
		return;
	}
	const QString unit = PidNextPipe::of(m_diagram->project()).unit;
	if (unit == m_given_unit) {
		return;
	}
	if (unit.isEmpty()) {
		information.remove(PidTag::unitKey());
	} else {
		information.addValue(PidTag::unitKey(), unit);
	}
	m_given_unit = unit;
	m_element->setElementInformations(information);
}

/**
	@brief DiagramEventAddElement::tagLike
	Give @a elements, just dropped on the folio by a "Create similar", the
	functional unit and the train of their model, then the next orders of
	them and the label they make, as a paste numbers its copies
	(PidTag::numberPasted(), from left to right then from top to bottom).
	Only the copies dropped get it: neither the symbol that follows the mouse
	nor the previews of a drag, which would count in the next order.
*/
void DiagramEventAddElement::tagLike(const QList<Element *> &elements) const
{
	if (!m_like || !m_element) {
		return;
	}
	const DiagramContext model = m_element->elementInformations();
	const QString unit = model.value(PidTag::unitKey()).toString().trimmed();
	if (unit.isEmpty()) {
		return;
	}
	const QString model_train = model.value(PidTag::trainKey()).toString().trimmed();
	QList<Element *> tagged;
	for (Element *element : elements)
	{
		if (!element || element->pidTagModel().isEmpty()) {
			continue;
		}
		QString train = model_train;
		if (train.isEmpty() && PidTag::zeroForNoTrain(element)) {
			train = QStringLiteral("0");
		}
		DiagramContext information = element->elementInformations();
		information.addValue(PidTag::unitKey(), unit);
		information.addValue(PidTag::trainKey(), train);
		information.addValue(PidTag::orderKey(), QString());
		element->setElementInformations(information);
		tagged << element;
	}
	PidTag::numberPasted(m_diagram->project(), tagged, true, true);
}

/**
	@brief DiagramEventAddElement::carryTag
	Give @p elements, just dropped on the folio, what the tag section shows
	of the symbol which follows the mouse (carriedKeys()), where it is
	filled: the functional unit of the next symbol of the project (PidNextPipe,
	step 9b-2a; followNextUnit()), what the panel set (step 9b-2e), what a
	"Create similar" took from its model. Their label is made again, nothing
	numbered: the numbers come with "Number", or with tagLike(). What is
	written beside a bubble, and under a safety valve, gets its text, as the
	tag section places it. Never for a paste.
*/
void DiagramEventAddElement::carryTag(const QList<Element *> &elements) const
{
	if (!m_element) {
		return;
	}
	const QStringList keys = carriedKeys(m_element);
	if (keys.isEmpty()) {
		return;
	}
	const DiagramContext model = m_element->elementInformations();
	for (Element *element : elements)
	{
		if (!element) {
			continue;
		}
		DiagramContext information = element->elementInformations();
		bool changed = false;
		for (const QString &key : keys)
		{
			const QString value = model.value(key).toString().trimmed();
			if (!value.isEmpty() && information.value(key).toString() != value) {
				information.addValue(key, value);
				changed = true;
			}
		}
		if (!changed) {
			continue;
		}
		element->setElementInformations(information);
		QStringList texts;
		for (const QString &key : ElementTagWidget::besideKeys()) {
			if (!information.value(key).toString().isEmpty()) {
				texts << key;
			}
		}
		if (!information.value(QETInformation::PID_SET_PRESSURE).toString().isEmpty()) {
			texts << QETInformation::PID_SAFETY_TEXT;
		}
		for (const QString &key : std::as_const(texts)) {
			if (!element->showsInformationText(key)) {
				element->addDynamicTextItem(element->newPidText(key));
			}
		}
	}
}

/**
	@brief DiagramEventAddElement::buildElement
	Build the element, if the element is build successfully, we return true, otherwise false
*/
bool DiagramEventAddElement::buildElement()
{
	ElementsLocation import_loc = m_diagram->project()->importElement(m_location);
	if (import_loc.exist()) {
		m_integrate_path = import_loc.projectCollectionPath();
	}
	else {
		qDebug() << "DiagramView::addDroppedElement : Impossible d'ajouter l'element.";
		return false;
	}

	int state;
	ElementsLocation loc(m_integrate_path);
	m_element = ElementFactory::Instance() -> createElement(loc, nullptr, &state);
		//The creation of element failed, we delete it
	if (state) {
			//Nothing must point at the deleted element: the mouse moves,
			//Space and the destructor would all use it after it is gone
		delete m_element;
		m_element = nullptr;
		return(false);
	}
	m_element->takeLabelSize(m_diagram->project()->pidCodification());
	m_element->takeOptionDefaults(m_diagram->project()->pidCodification());
	m_element->takeIdentifier(m_diagram->project()->pidCodification());
		//Everything is good
	return true;
}

namespace {
	bool isJunction(Element *element)
	{
		return ConnectionSymbols::isJunction(element->location());
	}

	/**
		With ConnectionSymbols::newJunctionReplacesOld(), a corner or
		T-junction @a element placed where another one stands takes its
		place: the old one goes, and each of its wires goes to the new
		one's terminal at the same point, keeping its properties. A wire
		with no such terminal goes with the old symbol.
		@return the symbols replaced, still on the folio until @a parent
		is pushed
	*/
	QList<Element *> replaceJunctions(Diagram *diagram, Element *element,
					  Element *preview, QUndoCommand *parent)
	{
		QList<Element *> replaced;
		if (!ConnectionSymbols::newJunctionReplacesOld() || !isJunction(element))
			return replaced;
		for (Element *old : diagram->elements()) {
			if (old == element || old == preview
			    || QLineF(old->scenePos(), element->scenePos()).length() > 0.5
			    || !isJunction(old))
				continue;
			replaced << old;
			DiagramContent content;
			content.m_elements << old;
			for (Conductor *c : old->conductors())
				if (!content.m_other_conductors.contains(c))
					content.m_other_conductors << c;
			new DeleteQGraphicsItemCommand(diagram, content, parent);
			for (Conductor *c : std::as_const(content.m_other_conductors)) {
				const bool first_is_old = c->terminal1->parentElement() == old;
				Terminal *at_old = first_is_old ? c->terminal1 : c->terminal2;
				Terminal *other = first_is_old ? c->terminal2 : c->terminal1;
				if (other->parentElement() == old)
					continue;
				Terminal *taker = nullptr;
				for (Terminal *t : element->terminals())
					if (QLineF(t->dockConductor(), at_old->dockConductor()).length() < 0.5
					    && (t->sameMediumAs(other) || !at_old->sameMediumAs(other)))
						taker = t;
				if (!taker)
					continue;
				auto *moved = new Conductor(taker, other);
					//The section a cable gives its core stays with the
					//core: the cable lists the old wire, not this one
				ConductorProperties properties = c->properties();
				properties.dropCableSection();
				moved->setProperties(properties);
				new AddGraphicsObjectCommand(moved, diagram, QPointF(), parent);
			}
		}
			//Not in the way of the wiring below
		for (Element *old : std::as_const(replaced))
			diagram->removeItem(old);
		return replaced;
	}
}

/**
	@brief DiagramEventAddElement::addElement
	Add an element at the current pos and current rotation,
	if project autoconductor option is enable, and the element can be wired, we do it.
*/
/**
	@brief DiagramEventAddElement::createElement
	@return a new copy of the element being placed, or nullptr when it
	cannot be built
*/
Element *DiagramEventAddElement::createElement() const
{
	int state;
	Element *element;
	if (m_integrate_path.isEmpty())
		element = ElementFactory::Instance() -> createElement(m_location, nullptr, &state);
	else
		element = ElementFactory::Instance() -> createElement(ElementsLocation(m_integrate_path), nullptr, &state);

		//Build failed
	if (state)
	{
		delete element;
		return nullptr;
	}
		//A copy like another keeps its choices, those at their default
		//too, as one whose options were set in the panel (step 9b-2e): only
		//a symbol placed new takes the defaults of the project
	if (m_like || m_tuned_options) {
		element->setOptionChoices(m_like_choices);
	} else {
		element->takeOptionDefaults(m_diagram->project()->pidCodification());
	}
	if (!m_like_nozzles.isEmpty()) {
		element->setNozzleDiameters(m_like_nozzles);
	}
	if (!m_like_connections.isEmpty()) {
		element->setNozzleConnections(m_like_connections);
	}
	if (!m_like_marks.isEmpty()) {
		element->setNozzleMarks(m_like_marks);
	}
	if (m_like_unlinked) {
		element->setUnlinkedNozzles(m_like_unlinked);
	}
	element->takeLabelSize(m_diagram->project()->pidCodification());
		//The identifier the project gives its symbol (step 9e)
	element->takeIdentifier(m_diagram->project()->pidCodification());
		//A list its options leave one value has it at once (step 9a-bis)
	PidDataOptions::takeData(element, m_diagram->project()->pidCodification());
		//The mirrors given while it was placed (step 8r-4)
	if (m_element) {
		element->setHorizontalMirror(m_element->hasHorizontalMirror());
		element->setVerticalMirror(m_element->hasVerticalMirror());
	}
	return element;
}

void DiagramEventAddElement::addElement()
{
	Element *element = createElement();
	if (!element)
		return;

		//We must add item to scene (even if addItemCommand do this)
		//for create the autoconnection below
	element -> setPos(m_element->pos());
		//Off the grid when the magnet of the nozzles brought it there
	if (element->pos() != m_element->pos()) {
		element->QGraphicsItem::setPos(m_element->pos());
	}
	PidNozzleMagnet::clearMark();
	PidLineMagnet::clearMark();
	element -> setRotation(m_element -> rotation());
	m_diagram -> addItem(element);
		//A motor with two speeds says so at once, in the words of its
		//project (step 9a-quater)
	PidDataOptions::takeSpeedText(element);
		//and a controlled valve its fail position (step 10-f-2)
	PidDataOptions::takeFailText(element);

	QUndoCommand *undo_object = new QUndoCommand(tr("insert %1").arg(element->name()));
	new AddGraphicsObjectCommand(element, m_diagram, m_element -> pos(), undo_object);

	//When we search for free aligned terminal we temporally remove m_element to
	//avoid any interaction with the function Element::AlignedFreeTerminals
	//This is useful when an element has two (or more) terminals on opposite sides,
	//because m_element is exactly at the same pos of the new element
	//added to the scene so new conductor are created between terminal of the new element
	//and the opposite terminal of m_element.
	m_diagram->removeItem(m_element);
	const QList<Element *> replaced = replaceJunctions(m_diagram, element, m_element, undo_object);

		//Auto break conductor: if a terminal of the new element lies on an existing
		//conductor, break the conductor and reconnect through the new element's terminal.
		//Track the endpoints of broken conductors so auto-connect doesn't create duplicates.
	QList<Conductor *> conductors_handled;
	QSet<Terminal *> used_terminals;
	QList<BrokenConductor> broken;
	QSet<Terminal *> broken_endpoints = autoBreakConductors(m_diagram, element, undo_object,
							    conductors_handled, used_terminals,
							    &broken);
	numberBrokenConductors(m_diagram, element->name(), broken,
			       conductors_handled, undo_object);

		//Auto-connect: collect all aligned pairs first, then filter and process.
	QList<QPair<Terminal *, Terminal *>> aligned_pairs;
	if (AutoConnect::isOn(m_diagram))
		AutoConnect::update(m_diagram, {element}, {}, undo_object);
	else if (m_diagram->project()->autoConductor())
		aligned_pairs = element->AlignedFreeTerminals();

	for (const QPair<Terminal *, Terminal *> &pair : aligned_pairs)
	{
			//Skip if the other terminal was an endpoint of a broken conductor
		if (broken_endpoints.contains(pair.second))
			continue;

		Conductor *conductor = new Conductor(pair.first, pair.second);
			//What the "P&ID data" toolbar sets, where its line leaves it
			//without, as a pipe drawn (P&ID, step 9b-2a); nothing for a wire
		PidNextPipe::giveTo(conductor);
		new AddGraphicsObjectCommand(conductor, m_diagram, QPointF(), undo_object);

			//An empty side of a function separated terminal element takes
			//what the separation lets through from its other side (@see
			//Conductor::applySeparatedNodePropertiesIfEmpty)
		conductor->applySeparatedNodePropertiesIfEmpty();
		conductor->applyNextPotentialType();

			//Autonum the new conductor, the undo command associated for this, have for parent undo_object
		ConductorAutoNumerotation can  (conductor, m_diagram, undo_object);
		can.numerate();
			//The size it took, given to the pipes without one of its line,
			//in this step (step 10-h, E3)
		FillUnsizedPipesCommand::fromNewPipe(conductor, undo_object);
		if (m_diagram->freezeNewConductors() || m_diagram->project()->isFreezeNewConductors()) {
			conductor->setFreezeLabel(true);
		}
	}
	m_diagram->addItem(m_element);
		//Back until the push takes them away for good, as an undo would
	for (Element *old : replaced)
		m_diagram->addItem(old);

		//Autonum the new element before pushing undo_object, so the counter
		//change it triggers is part of the same undo macro as the element's
		//own placement (one Ctrl+Z reverts both, instead of silently
		//leaving the counter advanced).
	if (m_placed)
		m_placed(element, undo_object);
	else
		element->setUpFormula(true, undo_object);
		//After the numbering of QElectroTech: what the tag section shows of
		//the symbol being placed, the unit of the next symbol with it (steps
		//9b-2a, 9b-2e); then a P&ID tag makes the label (a "Create similar"
		//only: nothing without a model)
	carryTag({element});
	tagLike({element});

		//IEC 61082-1 7.1.6.1, when the project asks for it: the
		//designation to the left of the symbol, or above it, in the same
		//undo step as the placing
	DesignationSide::onPlacing(element, undo_object);

	push(undo_object, {element});
	element->freezeNewAddedElement();

		//The label and the part of a symbol just placed, when the setting
		//says so (PlaceLabelPartDialog); it goes on with the device type
		//question when the part did not bring a type
	if (!m_placed && PlaceLabelPartDialog::asksFor(element))
	{
		QPointer<Element> placed = element;
		QWidget *view = m_diagram->views().value(0);
		const MaterialRecord part = m_part;
		QTimer::singleShot(0, element, [placed, view, part]() {
			if (placed) PlaceLabelPartDialog::askFor(placed, view, part);
		});
	}
		//A master placed in a project following the device types: which
		//type is it? Asked once the placing is pushed (DeviceTypeChooser).
		//Then, when asked for, how to go on with the parts of its type
	else if (!m_placed && m_diagram->project()
		&& (m_diagram->project()->followDeviceTypes() || DeviceTypePlacement::askAfterHead())
		&& (element->linkType() & Element::Master))
	{
		QPointer<Element> placed = element;
		QWidget *view = m_diagram->views().value(0);
		QTimer::singleShot(0, element, [placed, view]() {
			if (placed) DeviceTypeChooser::askFor(placed, view);
			if (placed) DeviceTypePlacement::offerParts(placed, view);
		});
	}

	if (m_placed)
	{
		m_diagram->removeItem(m_element);
		m_element->deleteLater();
		m_element = nullptr;
		m_running = false;
		emit finish();
	}
}

/**
	@brief DiagramEventAddElement::push
	Push @a undo_object, which places @a added. When a part of the
	materials lists is placed (setPart()), its values and its device type go
	to each symbol in the same undo step.
*/
void DiagramEventAddElement::push(QUndoCommand *undo_object, const QList<Element *> &added)
{
	if (m_part.values.isEmpty()) {
		m_diagram->undoStack().push(undo_object);
		return;
	}
		//The part is given once the symbol is placed and numbered: what it
		//changes starts from the informations the symbol then has
	m_diagram->undoStack().beginMacro(undo_object->text());
	m_diagram->undoStack().push(undo_object);
	for (Element *element : added)
		if (QUndoCommand *part = PlaceLabelPartDialog::apply(element, QString(), m_part))
			m_diagram->undoStack().push(part);
	m_diagram->undoStack().endMacro();
}

/**
	@brief DiagramEventAddElement::updateDrag
	Show the drag from where the mouse was pressed to @a to, and a preview
	of each copy it places.
*/
void DiagramEventAddElement::updateDrag(const QPointF &to)
{
	if (!m_drag_line) {
		m_drag_line = new QGraphicsLineItem();
		QPen pen(Qt::blue, 0, Qt::DashLine);
		pen.setCosmetic(true);
		m_drag_line->setPen(pen);
		m_drag_line->setZValue(1e6);
		m_diagram->addItem(m_drag_line);
	}
	m_drag_line->setLine(QLineF(m_press_pos, to));
	m_element->setVisible(false);

	QSet<const Element *> ignore;
	for (Element *ghost : std::as_const(m_ghosts))
		ignore << ghost;
	m_drag_positions = AutoConnect::dragPlacements(
				m_diagram, m_element, m_drag_line->line(), ignore);

	while (m_ghosts.size() < m_drag_positions.size())
	{
		Element *ghost = createElement();
		if (!ghost)
			break;
		ghost->setFlag(QGraphicsItem::ItemIsSelectable, false);
		ghost->setOpacity(0.5);
		m_diagram->addItem(ghost);
		m_ghosts << ghost;
	}
	for (int i = 0; i < m_ghosts.size(); ++i)
	{
		Element *ghost = m_ghosts.at(i);
		ghost->setVisible(i < m_drag_positions.size());
		ghost->setRotation(m_element->rotation());
		if (i < m_drag_positions.size())
			ghost->setPos(m_drag_positions.at(i));
	}

		//Grey lines from each copy to the terminals it will be joined to
	if (!m_preview_wires) {
		m_preview_wires = new QGraphicsPathItem();
		QPen pen(QColor(150, 150, 150), 0);
		pen.setCosmetic(true);
		m_preview_wires->setPen(pen);
		m_preview_wires->setZValue(1e6 - 1);
		m_diagram->addItem(m_preview_wires);
	}
	QList<Element *> shown;
	QSet<const Element *> outside {m_element};
	for (int i = 0; i < m_ghosts.size(); ++i) {
		if (i < m_drag_positions.size())
			shown << m_ghosts.at(i);
		else
			outside << m_ghosts.at(i);
	}
	QPainterPath path;
	for (const QLineF &wire : AutoConnect::previewWires(m_diagram, shown, outside)) {
		path.moveTo(wire.p1());
		path.lineTo(wire.p2());
	}
	m_preview_wires->setPath(path);

	if (m_status_bar)
		m_status_bar->showMessage(tr("%n symbol(s) along the drag", "", int(m_drag_positions.size())));
}

/**
	@brief DiagramEventAddElement::endDrag
	Remove the drag line and the previews.
*/
void DiagramEventAddElement::endDrag()
{
	m_pressed = false;
	m_dragging = false;
	m_drag_positions.clear();
	if (m_drag_line) {
		m_diagram->removeItem(m_drag_line);
		delete m_drag_line;
		m_drag_line = nullptr;
	}
	if (m_preview_wires) {
		m_diagram->removeItem(m_preview_wires);
		delete m_preview_wires;
		m_preview_wires = nullptr;
	}
	for (Element *ghost : std::as_const(m_ghosts)) {
		m_diagram->removeItem(ghost);
		ghost->deleteLater();
	}
	m_ghosts.clear();
	if (m_element)
		m_element->setVisible(true);
}

/**
	@brief DiagramEventAddElement::addElements
	Add a copy at each of @a positions, at the current rotation, in one
	undo step; the automatic connections go with it.
*/
void DiagramEventAddElement::addElements(const QList<QPointF> &positions)
{
	if (positions.isEmpty())
		return;

	QList<Element *> added;
	QUndoCommand *undo_object = new QUndoCommand();
	for (const QPointF &pos : positions)
	{
		Element *element = createElement();
		if (!element)
			continue;
		element->setPos(pos);
		element->setRotation(m_element->rotation());
		m_diagram->addItem(element);
		new AddGraphicsObjectCommand(element, m_diagram, pos, undo_object);
		added << element;
	}
	if (added.isEmpty()) {
		delete undo_object;
		return;
	}
	undo_object->setText(tr("insert %1 × %2").arg(added.size()).arg(added.first()->name()));

		//As addElement(): the element that follows the mouse is not part
		//of the folio
	m_diagram->removeItem(m_element);
	if (AutoConnect::isOn(m_diagram))
		AutoConnect::update(m_diagram, added, {}, undo_object);
	else
		AutoConnect::connectOnce(m_diagram, added, undo_object);
	m_diagram->addItem(m_element);

	for (Element *element : std::as_const(added))
		element->setUpFormula(true, undo_object);
		//What the tag section shows of the symbol being placed (steps 9b-2a,
		//9b-2e); then P&ID tags from left to right, then from top to bottom
	carryTag(added);
	tagLike(added);
		//As addElement(): the designation to the left of the symbol, or
		//above it, when the project asks for it, once it is written
	for (Element *element : std::as_const(added))
		DesignationSide::onPlacing(element, undo_object);
	push(undo_object, added);
	for (Element *element : std::as_const(added))
		element->freezeNewAddedElement();

		//As addElement(): the label and the part, asked once for the row
	if (QetSettings::askLabelAndPartForRow() && PlaceLabelPartDialog::asksFor(added.first()))
	{
		const QList<QPointer<Element>> placed(added.cbegin(), added.cend());
		QWidget *view = m_diagram->views().value(0);
		const MaterialRecord part = m_part;
		QTimer::singleShot(0, added.first(), [placed, view, part]() {
			PlaceLabelPartDialog::askForRow(placed, view, part);
		});
	}
}

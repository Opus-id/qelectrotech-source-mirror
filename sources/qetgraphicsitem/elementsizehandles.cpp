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
#include "elementsizehandles.h"

#include "../QetGraphicsItemModeler/qetgraphicshandleritem.h"
#include "../diagram.h"
#include "../diagramevent/diagrameventaddelement.h"
#include "../pidscale.h"
#include "../pidtooltip.h"
#include "../properties/elementstretch.h"
#include "../qetapp.h"
#include "../qetdiagrameditor.h"
#include "../undocommand/stretchelementcommand.h"
#include "../utils/qetutils.h"
#include "element.h"

#include <QCursor>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QKeyEvent>
#include <QLocale>
#include <QPainter>
#include <QStatusBar>
#include <QToolTip>
#include <QUndoStack>

namespace
{
		/// The sides and the corners, clockwise from the top left one
	const QList<Qt::Edges> places {
		Qt::TopEdge | Qt::LeftEdge, Qt::TopEdge, Qt::TopEdge | Qt::RightEdge, Qt::RightEdge,
		Qt::BottomEdge | Qt::RightEdge, Qt::BottomEdge, Qt::BottomEdge | Qt::LeftEdge, Qt::LeftEdge};

		/// Above every item of a folio
	constexpr qreal above = 1000000;

		/// -1, 0 or 1: the way an edge goes away from the body, across and down
	int across(Qt::Edges edges) { return edges & Qt::LeftEdge ? -1 : edges & Qt::RightEdge ? 1 : 0; }
	int down(Qt::Edges edges) { return edges & Qt::TopEdge ? -1 : edges & Qt::BottomEdge ? 1 : 0; }

		/// The body of @p element, in its own coordinates: between its lines,
		/// its frame in a direction which does not stretch
	QRectF bodyOf(const Element *element)
	{
		const ElementStretch stretch = element->elementData().m_stretch;
		QRectF body(-QPointF(element->hotspot()), QSizeF(element->size()));
		if (stretch.horizontal.isValid()) {
			body.setLeft(stretch.horizontal.from);
			body.setRight(stretch.horizontal.to);
		}
		if (stretch.vertical.isValid()) {
			body.setTop(stretch.vertical.from);
			body.setBottom(stretch.vertical.to);
		}
		return body;
	}

		/// Whether the edges of a handle are all free to move
	bool isUseful(Qt::Edges edges, const ElementStretch &stretch)
	{
		return (!across(edges) || stretch.horizontal.isValid()) && (!down(edges) || stretch.vertical.isValid());
	}
}

/**
	@brief The ElementSizeHandles::SizeLabel class
	The size to come, beside the mouse, at the same size at any zoom. Not a
	tool tip: one which follows the mouse blinks on some platforms.
*/
class ElementSizeHandles::SizeLabel : public QGraphicsItem
{
	public:
		explicit SizeLabel(QGraphicsItem *parent) : QGraphicsItem(parent)
		{
			setFlag(QGraphicsItem::ItemIgnoresTransformations);
			setAcceptedMouseButtons(Qt::NoButton);
			setZValue(1);
			hide();
		}

		QString text() const { return m_text; }

		void setText(const QString &text)
		{
			if (text == m_text) return;
			prepareGeometryChange();
			m_text = text;
			const QSizeF size = QFontMetricsF(QToolTip::font()).size(Qt::TextSingleLine, m_text);
				//Clear of the pointer
			m_rect = QRectF(QPointF(16, 16), size + QSizeF(12, 6));
		}

		QRectF boundingRect() const override { return m_rect.adjusted(-1, -1, 1, 1); }

		void paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *) override
		{
			const QPalette palette = QToolTip::palette();
			painter->setFont(QToolTip::font());
			painter->setBrush(palette.color(QPalette::Inactive, QPalette::ToolTipBase));
			painter->setPen(palette.color(QPalette::Inactive, QPalette::ToolTipText));
			painter->drawRect(m_rect);
			painter->drawText(m_rect, Qt::AlignCenter, m_text);
		}

	private:
		QString m_text;
		QRectF m_rect;
};

Element *ElementSizeHandles::resizable(const QList<QGraphicsItem *> &items)
{
	Element *element = items.size() == 1 ? qgraphicsitem_cast<Element *>(items.first()) : nullptr;
	return element && element->diagram() && !element->diagram()->isReadOnly()
			&& !element->elementData().m_stretch.isEmpty() && !DiagramEventAddElement::placing(element)
			? element : nullptr;
}

/**
	@brief ElementSizeHandles::start
	See the declaration. The handles stand for the crop of a picture as far as
	the keyboard goes: the view gives them its keys first
	(Diagram::setKeyboardItem()).
*/
ElementSizeHandles *ElementSizeHandles::start(Element *element, QString *refusal)
{
	if (refusal) refusal->clear();
	if (!resizable({element})) return nullptr;
	if (StretchElementCommand::origin(element).isNull()) {
		if (refusal) *refusal = StretchElementCommand::noOriginText();
		return nullptr;
	}
	Diagram *folio = element->diagram();
	if (ElementSizeHandles *shown = on(folio)) {
		if (shown->element() == element) return shown;
		shown->finish();
	}
	if (folio->selectedItems() != QList<QGraphicsItem *>{element}) {
		folio->clearSelection();
		element->setSelected(true);
	}
	return new ElementSizeHandles(element);
}

ElementSizeHandles *ElementSizeHandles::on(const Diagram *folio)
{
	return folio ? qobject_cast<ElementSizeHandles *>(folio->keyboardItem()) : nullptr;
}

ElementSizeHandles::ElementSizeHandles(Element *element) :
	m_element(element)
{
	setZValue(above);
	setAcceptedMouseButtons(Qt::NoButton);
	m_label = new SizeLabel(this);

	const qreal size = QETUtils::graphicsHandlerSize(element);
	const QString tip = PidToolTip::wrapped(
			tr("Drag to change the size of the symbol: the opposite side stays in place, "
			   "what is connected follows. Enter, Escape or a click elsewhere: done."));
	for (const Qt::Edges edges : places) {
		auto *handle = new QetGraphicsHandlerItem(size);
		handle->setParentItem(this);
		handle->setColor(Qt::blue);
		handle->setToolTip(tip);
		m_handles.insert(edges.toInt(), handle);
	}

	Diagram *scene = element->diagram();
		//As the handles of a shape: nothing of the folio, not to be counted
		//among its elements
	scene->QGraphicsScene::addItem(this);
	for (QetGraphicsHandlerItem *handle : std::as_const(m_handles)) handle->installSceneEventFilter(this);
	scene->setKeyboardItem(this);
		//Started from the properties: the keys must reach the folio
	const QList<QGraphicsView *> views = scene->views();
	if (!views.isEmpty()) views.first()->setFocus();

		//Moved, turned, given a size by the properties, undone, deleted...
	for (const auto signal : {&QGraphicsObject::xChanged, &QGraphicsObject::yChanged, &QGraphicsObject::rotationChanged})
		connect(element, signal, this, &ElementSizeHandles::refresh);
	connect(element, &Element::symbolSizeChanged, this, &ElementSizeHandles::refresh);
	connect(element, &Element::symbolChanged, this, &ElementSizeHandles::refresh);
	connect(element, &QObject::destroyed, this, &ElementSizeHandles::finish);
		//A mirror says nothing by itself
	connect(&scene->undoStack(), &QUndoStack::indexChanged, this, &ElementSizeHandles::refresh);
	connect(scene, &QGraphicsScene::selectionChanged, this, &ElementSizeHandles::selectionChanged);

	refresh();
	showStatusHint(tr("Size: drag a handle, the opposite side stays in place. Enter, Escape or a click elsewhere: done"));
}

ElementSizeHandles::~ElementSizeHandles() = default;

Element *ElementSizeHandles::element() const
{
	return m_element;
}

Diagram *ElementSizeHandles::folio() const
{
	return qobject_cast<Diagram *>(scene());
}

QString ElementSizeHandles::sizeText() const
{
	return m_label->isVisible() ? m_label->text() : QString();
}

/**
	@brief ElementSizeHandles::finish
	See the declaration. Out of the folio at once, deleted later: a handle may
	be the one which has the mouse, or this may be in one of its own events.
*/
void ElementSizeHandles::finish()
{
	if (m_finished) return;
	m_finished = true;
	endDrag();
	if (Diagram *shown_on = folio()) {
		if (shown_on->keyboardItem() == this) shown_on->setKeyboardItem(nullptr);
		showStatusHint(QString());
	}
	if (scene()) scene()->removeItem(this);
	deleteLater();
}

/**
	@brief ElementSizeHandles::refresh
	Put the handles where the symbol is now. A drag in progress was for the
	symbol as it was: given up.
*/
void ElementSizeHandles::refresh()
{
	if (m_finished) return;
	if (!m_element || !scene() || m_element->scene() != scene()
		|| m_element->elementData().m_stretch.isEmpty()) {
		finish();
		return;
	}
	endDrag();
	const ElementStretch stretch = m_element->elementData().m_stretch;
	const QPointF origin = m_element->mapToScene(QPointF());
	for (const Qt::Edges edges : places) {
		QetGraphicsHandlerItem *handle = m_handles.value(edges.toInt());
		handle->setVisible(isUseful(edges, stretch));
			//The way it goes on the folio, the symbol being turned or mirrored
		const QPointF way = m_element->mapToScene(QPointF(across(edges), down(edges))) - origin;
		handle->setCursor(qAbs(way.y()) < 0.1 ? Qt::SizeHorCursor
						  : qAbs(way.x()) < 0.1 ? Qt::SizeVerCursor
						  : way.x() * way.y() > 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
	}
	place(stretch.size());
}

/**
	@brief ElementSizeHandles::place
	Put the handles around the body at the size @p size, the side opposite to
	the one dragged where it is
*/
void ElementSizeHandles::place(const QSizeF &size)
{
	const QSizeF more = size - m_element->elementData().m_stretch.size();
	QRectF body = bodyOf(m_element);
	if (m_dragged & Qt::LeftEdge) body.setLeft(body.left() - more.width());
	else body.setRight(body.right() + more.width());
	if (m_dragged & Qt::TopEdge) body.setTop(body.top() - more.height());
	else body.setBottom(body.bottom() + more.height());

	const QPointF middle = body.center();
	const ElementStretch stretch = m_element->elementData().m_stretch;
	for (const Qt::Edges edges : places)
		m_handles.value(edges.toInt())->setPos(m_element->mapToScene(stretch.leaned(
			middle + QPointF(across(edges) * body.width() / 2, down(edges) * body.height() / 2))));

	prepareGeometryChange();
	m_frame = m_dragged ? m_element->mapToScene(QPolygonF({
			stretch.leaned(body.topLeft()), stretch.leaned(body.topRight()),
			stretch.leaned(body.bottomRight()), stretch.leaned(body.bottomLeft())})) : QPolygonF();
}

/**
	@brief ElementSizeHandles::selectionChanged
	The handles are those of the selection: another one, or none, and they go
*/
void ElementSizeHandles::selectionChanged()
{
	if (m_finished) return;
	const Diagram *shown_on = folio();
	if (!shown_on || shown_on->selectedItems() != QList<QGraphicsItem *>{m_element.data()}) finish();
}

QRectF ElementSizeHandles::boundingRect() const
{
	return m_frame.isEmpty() ? QRectF() : m_frame.boundingRect().adjusted(-5, -5, 5, 5);
}

void ElementSizeHandles::paint(QPainter *painter, const QStyleOptionGraphicsItem *, QWidget *)
{
	if (m_frame.isEmpty()) return;
	QPen pen(Qt::blue, 1.5, Qt::DashLine);
	pen.setCosmetic(true);
	painter->setPen(pen);
	painter->setBrush(Qt::NoBrush);
	painter->drawPolygon(m_frame);
}

bool ElementSizeHandles::sceneEventFilter(QGraphicsItem *watched, QEvent *event)
{
	const int edges = m_handles.key(static_cast<QetGraphicsHandlerItem *>(watched), 0);
	if (!edges || !m_element) return false;

	switch (event->type())
	{
		case QEvent::GraphicsSceneMousePress:
		{
			auto *mouse_event = static_cast<QGraphicsSceneMouseEvent *>(event);
			if (mouse_event->button() != Qt::LeftButton) return false;
			pressed(Qt::Edges::fromInt(edges), mouse_event->scenePos());
			return true;
		}
		case QEvent::GraphicsSceneMouseMove:
			moved(static_cast<QGraphicsSceneMouseEvent *>(event)->scenePos());
			return true;
		case QEvent::GraphicsSceneMouseRelease:
			released(static_cast<QGraphicsSceneMouseEvent *>(event)->screenPos());
			return true;
		case QEvent::GraphicsSceneMouseDoubleClick:
			return true;
		default:
			return false;
	}
}

/**
	@brief ElementSizeHandles::keyPressEvent
	Escape gives up the drag, else ends; Enter ends. Any other key is left to
	the view.
*/
void ElementSizeHandles::keyPressEvent(QKeyEvent *event)
{
	const bool escape = event->key() == Qt::Key_Escape;
	if (!escape && event->key() != Qt::Key_Return && event->key() != Qt::Key_Enter) {
		event->ignore();
		return;
	}
	event->accept();
	if (escape && m_dragged) refresh();
	else finish();
}

void ElementSizeHandles::pressed(Qt::Edges edges, const QPointF &scene_pos)
{
	m_dragged = edges;
	m_press = m_element->mapFromScene(scene_pos);
	m_wanted = m_element->elementData().m_stretch.size();
}

/**
	@brief ElementSizeHandles::moved
	@param scene_pos : where the mouse is. The symbol does not change before
	the release: its coordinates are those of the press.
*/
void ElementSizeHandles::moved(const QPointF &scene_pos)
{
		//Given up: the button is still down
	if (!m_dragged) return;
	const ElementStretch stretch = m_element->elementData().m_stretch;
	const QPointF way = m_element->mapFromScene(scene_pos) - m_press;
	m_wanted = stretch.allowed(stretch.size() + QSizeF(across(m_dragged) * way.x(), down(m_dragged) * way.y()));
	place(m_wanted);

		//As the boxes of the properties say it, the heads of a vessel counted
	const QETProject *project = folio() ? folio()->project() : nullptr;
	const QSizeF shown = m_wanted + stretch.shownSize() - stretch.size();
	const auto mm = [project](qreal length) {
		return QLocale().toString(PidScale::pxToMm(length, project), 'g', 5);
	};
	m_label->setText(stretch.horizontal.isValid() && stretch.vertical.isValid()
			? tr("%1 × %2 mm", "width and height of a symbol on the sheet").arg(mm(shown.width()), mm(shown.height()))
			: tr("%1 mm", "width or height of a symbol on the sheet")
			  .arg(mm(stretch.horizontal.isValid() ? shown.width() : shown.height())));
	m_label->setPos(scene_pos);
	m_label->show();
	update();
}

/**
	@brief ElementSizeHandles::released
	Give the symbol the size of the frame, with undo; refused, it keeps the
	one it has and a bubble says why, at @p screen_pos
*/
void ElementSizeHandles::released(const QPoint &screen_pos)
{
	if (!m_dragged) return;
	const Qt::Edges dragged = m_dragged;
	endDrag();
	QString refusal;
	if (QUndoCommand *undo = StretchElementCommand::toSize(m_element, m_wanted, &refusal, dragged))
		m_element->diagram()->undoStack().push(undo);
	refresh();
	if (!refusal.isEmpty()) QToolTip::showText(screen_pos, PidToolTip::wrapped(refusal));
}

void ElementSizeHandles::endDrag()
{
	m_dragged = {};
	m_label->hide();
	prepareGeometryChange();
	m_frame.clear();
}

void ElementSizeHandles::showStatusHint(const QString &text) const
{
	const Diagram *shown_on = folio();
	if (!shown_on || shown_on->views().isEmpty()) return;
	if (auto *editor = QETApp::diagramEditorAncestorOf(shown_on->views().constFirst())) {
		if (text.isEmpty()) editor->statusBar()->clearMessage();
		else editor->statusBar()->showMessage(text);
	}
}

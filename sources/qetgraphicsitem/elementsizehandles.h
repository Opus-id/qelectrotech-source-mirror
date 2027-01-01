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
#ifndef ELEMENTSIZEHANDLES_H
#define ELEMENTSIZEHANDLES_H

#include <QGraphicsObject>
#include <QHash>
#include <QPointer>
#include <QPolygonF>
#include <QSizeF>

class Diagram;
class Element;
class QetGraphicsHandlerItem;

/**
	@brief The ElementSizeHandles class
	Change the width and the height of a placed symbol which stretches
	(ElementStretch) with the mouse, on the folio: eight handles, at the
	corners and in the middle of the sides of its body.

	They are not shown by the selection, where they would cover the terminals
	of the symbol: start() shows them (context menu, button of the properties),
	until Enter, Escape or a click elsewhere, as for the crop of a picture on
	the folio.

	While a handle is dragged a frame shows the size to come, by grid steps,
	with its value in mm of paper. The symbol takes it on release, in one undo
	step (StretchElementCommand), the opposite side staying in place. Escape
	gives up the drag.

	An item of the folio on its own, above the others, not a child of the
	element: a symbol placed on a tank does not hide its handles.
*/
class ElementSizeHandles : public QGraphicsObject
{
		Q_OBJECT

	public:
			/// The element of @p items whose size can be changed so, when it
			/// is the only item; nullptr otherwise
		static Element *resizable(const QList<QGraphicsItem *> &items);
			/// Show the handles of @p element, which becomes the selection.
			/// nullptr when its size cannot change: @p refusal says why, if
			/// there is something to say.
		static ElementSizeHandles *start(Element *element, QString *refusal = nullptr);
			/// The handles shown on @p folio, or nullptr
		static ElementSizeHandles *on(const Diagram *folio);

		~ElementSizeHandles() override;

		Element *element() const;
			/// The handle of a side or of a corner of the symbol, before it is
			/// turned or mirrored
		QetGraphicsHandlerItem *handle(Qt::Edges edges) const { return m_handles.value(edges.toInt()); }
			/// The size shown while a handle is dragged, empty otherwise
		QString sizeText() const;
			/// Take the handles away
		void finish();

		QRectF boundingRect() const override;
		void paint(QPainter *painter, const QStyleOptionGraphicsItem *option, QWidget *widget) override;

	protected:
		bool sceneEventFilter(QGraphicsItem *watched, QEvent *event) override;
		void keyPressEvent(QKeyEvent *event) override;

	private:
		class SizeLabel;

		explicit ElementSizeHandles(Element *element);
		Diagram *folio() const;
		void refresh();
		void selectionChanged();
		void place(const QSizeF &size);
		void pressed(Qt::Edges edges, const QPointF &scene_pos);
		void moved(const QPointF &scene_pos);
		void released(const QPoint &screen_pos);
		void endDrag();
		void showStatusHint(const QString &text) const;

		QPointer<Element> m_element;
			/// By side or corner (Qt::Edges)
		QHash<int, QetGraphicsHandlerItem *> m_handles;
		SizeLabel *m_label = nullptr;
		bool m_finished = false;

			//The drag in progress; no edge: none
		Qt::Edges m_dragged;
		QPointF m_press;
		QSizeF m_wanted;
			/// The frame of the size to come, on the folio
		QPolygonF m_frame;
};

#endif // ELEMENTSIZEHANDLES_H

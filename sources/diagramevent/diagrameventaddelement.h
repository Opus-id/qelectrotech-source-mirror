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
#ifndef DIAGRAMEVENTADDELEMENT_H
#define DIAGRAMEVENTADDELEMENT_H

#include <ElementsCollection/elementslocation.h>
#include "diagrameventinterface.h"

#include "../properties/elementoptions.h"
#include "../pipeconnection.h"
#include "../pipediameter.h"
#include <QPointF>

#include <functional>

class Element;
class QGraphicsLineItem;
class QGraphicsPathItem;
class QStatusBar;
class QUndoCommand;

/**
	@brief The DiagramEventAddElement class
	This diagram event add a new element, for each left click button at the position of click.
	Space key rotate current element by 90°, right click button finish this event.
	With the project's automatic connections on, or its "auto conductor"
	and AutoConnect::dragPlacesWithAutoConductor(),
	pressing and dragging places one copy on every line that crosses the
	drag (corners, T-junctions, folio reports); see
	AutoConnect::dragPlacements(). Without automatic connections the copies
	are joined once, with ordinary wires.
*/
class DiagramEventAddElement : public DiagramEventInterface
{
		Q_OBJECT

	public:
		DiagramEventAddElement(ElementsLocation &location, Diagram *diagram, QPointF pos = QPointF(0,0));
		~DiagramEventAddElement() override;

		void mouseMoveEvent        (QGraphicsSceneMouseEvent *event) override;
		void mousePressEvent       (QGraphicsSceneMouseEvent *event) override;
		void mouseReleaseEvent     (QGraphicsSceneMouseEvent *event) override;
		void mouseDoubleClickEvent (QGraphicsSceneMouseEvent *event) override;
		void keyPressEvent (QKeyEvent *event) override;
			/// The keys of the mirrors (M, F) mirror the P&ID symbol being
			/// placed, never the selection (step 8r-4)
		bool handlesShortcutOverride(QKeyEvent *event) const override;
		void init() override;
			/// The symbol that follows the mouse, until it is dropped
		Element *pendingElement() const { return m_element; }
		void setLike(const Element *source);
			/// Place one symbol only, without numbering it: @p placed is
			/// given it and the command placing it, then this event ends
		void placeOnce(std::function<void(Element *, QUndoCommand *)> placed)
		{ m_placed = std::move(placed); }

	private:
		bool buildElement();
		Element *createElement() const;
		void addElement();
		void updateDrag(const QPointF &to);
		void endDrag();
		void addElements(const QList<QPointF> &positions);
		void tagLike(const QList<Element *> &elements) const;
			/// The functional unit set in the "P&ID data" toolbar given to
			/// @p elements just placed (step 9b-2a): see the definition
		void giveNextUnit(const QList<Element *> &elements) const;
			/// The mirror on the folio a key gives the symbol being placed:
			/// 0 none, 1 horizontal (M), 2 vertical (F); none for a symbol
			/// which is not of a P&ID
		int mirrorKey(const QKeyEvent *event) const;
			/// The keys of the placing in the status bar, with where it is
		void showPlacingHint() const;
			/// The symbol being placed brought to @p scene_pos, on the grid,
			/// then by the magnets (of the nozzles, then of the lines, step
			/// 8r-4 a, b) within @p radius (0: none, Ctrl held)
		void follow(const QPointF &scene_pos, qreal radius);

	private:
		ElementsLocation m_location;
		Element *m_element;
		QString m_integrate_path;
			/// Every copy is like another symbol (setLike()): it takes its
			/// options, not the defaults of the project
		bool m_like = false;
			/// Options (and status) every copy takes, see setLike()
		ElementOptions::Choices m_like_choices;
			/// Diameters of nozzles every copy takes, see setLike()
		NozzleDiameters m_like_nozzles;
			/// Connections of nozzles every copy takes, see setLike()
		NozzleConnections m_like_connections;
			/// Choices of the marks of nozzles every copy takes, see setLike()
		NozzleMarks m_like_marks;
			/// Links of the tab of the nozzles undone in every copy, see
			/// setLike()
		NozzleLinks m_like_unlinked;
			/// Functional unit, train and letters (an instrument) of the
			/// P&ID tag every copy takes, with the next order (see
			/// setLike()); none when m_like_unit is empty
		QString m_like_unit;
		QString m_like_train;
		QString m_like_letters;
		QPointer<QStatusBar> m_status_bar;
		std::function<void(Element *, QUndoCommand *)> m_placed;

			/// Placing along a drag
		bool m_pressed = false,
			 m_dragging = false,
			 m_drag_cancelled = false;
		QPointF m_press_pos;
		QGraphicsLineItem *m_drag_line = nullptr;
		QGraphicsPathItem *m_preview_wires = nullptr;	///< grey, to each copy's partners
		QList<Element *> m_ghosts;		///< previews of the copies
		QList<QPointF> m_drag_positions;

			/// The magnet of the lines (step 8r-4 a, b): the quarter turn it
			/// gave the symbol (taken back at the next move), where the mouse
			/// was and how near it caught; on a bend, the mirrors it changed
			/// too (10-d-2)
		qreal m_line_turn = 0;
		bool m_line_flip_h = false;
		bool m_line_flip_v = false;
		bool m_on_line = false;
		QPointF m_last_pos;
		qreal m_last_radius = 0;
};

#endif // DIAGRAMEVENTADDELEMENT_H

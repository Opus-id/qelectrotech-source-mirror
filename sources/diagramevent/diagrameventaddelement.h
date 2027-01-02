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
#include "../materiallist/materiallist.h"

#include "../properties/elementoptions.h"
#include "../pipeconnection.h"
#include "../pipediameter.h"
#include <QHash>
#include <QPointF>

#include <functional>

class DiagramContext;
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

	P&ID fork (step 9b-2e): the panel of the selection shows the symbol
	being placed (PidPlacingWidget), whose sections set it through tune*():
	written on the symbol which follows the mouse, without undo and without
	the project knowing, then taken by every copy dropped until the tool
	ends. What the tag section shows goes with it, the order left out
	(carriedKeys()): a copy is numbered by "Number", or by a "Create
	similar". The symbol which follows the mouse shows the functional unit of
	the next symbol (PidNextPipe) and follows it; a unit set in the panel is
	that setting, but in a "Create similar", whose series alone takes it.
	The "Type" list of the panel swaps the symbol being placed for another
	type of it (changeType()).
	A P&ID symbol (step 9b-2f) lies or stands, its top up or on the left
	(PidOrientation): Space alternates between them, and on a line, which
	says how it lies, reverses its flow; M and F are its own mirrors.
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
			/// The part of the materials lists the symbols placed are: each
			/// takes its values and its device type, in the undo step
			/// placing it (@see PartPlacement)
		void setPart(const MaterialRecord &part) { m_part = part; }

			/// The tool which runs on the folio of @p element and whose
			/// symbol following the mouse is @p element; nullptr for any
			/// other symbol (step 9b-2e)
		static DiagramEventAddElement *placing(const Element *element);
			/// The keys of the information of @p element every copy takes
			/// from the symbol being placed: what its tag section shows
			/// (ElementTagWidget::shownKeys()), the order left out
		static QStringList carriedKeys(const Element *element);
			/// The symbol being placed and every copy dropped from now on
			/// take the options @p choices, those the others hide left out;
			/// no undo (step 9b-2e)
		void tuneOptions(const ElementOptions::Choices &choices);
			/// ... the information @p information: its functional unit,
			/// when it changes, is the one of the next symbol of the
			/// project (PidNextPipe), but in a "Create similar"
		void tuneTag(const DiagramContext &information);
			/// ... the sizes, connections and marks of nozzles, and the
			/// links undone of their tab
		void tuneNozzles(const NozzleDiameters &diameters, const NozzleConnections &connections,
						 const NozzleMarks &marks, const NozzleLinks &unlinked);
			/// The symbol being placed becomes the one at @p location,
			/// another type of it (Element::otherTypes()), keeping what was
			/// set: see the definition
		bool changeType(const ElementsLocation &location);

	signals:
			/// The symbol being placed is now the one at @p location
			/// (changeType()): "insert last element" and the button of its
			/// family remember it, as any symbol placed
		void typeChanged(const ElementsLocation &location);

	private:
		bool buildElement();
		Element *createElement() const;
		void addElement();
		void updateDrag(const QPointF &to);
		void endDrag();
		void addElements(const QList<QPointF> &positions);
		void tagLike(const QList<Element *> &elements) const;
			/// What the tag section shows of the symbol being placed given
			/// to @p elements just placed, nothing numbered (steps 9b-2a,
			/// 9b-2e): see the definition
		void carryTag(const QList<Element *> &elements) const;
			/// The symbol being placed takes the functional unit of the
			/// next symbol of its project: see the definition
		void followNextUnit();
			/// The mirror of its own a key gives the symbol being placed
			/// (step 9b-2f): 0 none, 1 horizontal, its flow reversed (M), 2
			/// vertical, its top on the other side (F); none for a symbol
			/// which is not of a P&ID (PidOrientation::isPid())
		int mirrorKey(const QKeyEvent *event) const;
			/// The keys of the placing in the status bar, with where it is
		void showPlacingHint() const;
			/// The symbol being placed brought to @p scene_pos, on the grid,
			/// then by the magnets (of the nozzles, then of the lines, step
			/// 8r-4 a, b) within @p radius (0: none, Ctrl held)
		void follow(const QPointF &scene_pos, qreal radius);
		void push(QUndoCommand *undo_object, const QList<Element *> &added);

	private:
		ElementsLocation m_location;
		Element *m_element;
		QString m_integrate_path;
			/// Every copy is like another symbol (setLike()): it takes its
			/// options, not the defaults of the project, and is numbered
		bool m_like = false;
			/// The options were set in the panel (tuneOptions()): every copy
			/// takes them, not the defaults of the project
		bool m_tuned_options = false;
			/// Options (and status) every copy takes, see setLike() and
			/// tuneOptions()
		ElementOptions::Choices m_like_choices;
			/// Diameters of nozzles every copy takes, see setLike() and
			/// tuneNozzles()
		NozzleDiameters m_like_nozzles;
			/// Connections of nozzles every copy takes
		NozzleConnections m_like_connections;
			/// Choices of the marks of nozzles every copy takes
		NozzleMarks m_like_marks;
			/// Links of the tab of the nozzles undone in every copy
		NozzleLinks m_like_unlinked;
			/// The functional unit the symbol being placed was given from
			/// the next symbol of its project (followNextUnit()): it follows
			/// that setting while it has this one
		QString m_given_unit;
			/// The fields of the tag section set in the panel (tuneTag()) or
			/// taken from the model of a "Create similar" (setLike()), by
			/// key: another type which shows them takes these values, and
			/// keeps its own for the others (changeType())
		QHash<QString, QString> m_set_tag;
		QPointer<QStatusBar> m_status_bar;
		std::function<void(Element *, QUndoCommand *)> m_placed;
		MaterialRecord m_part;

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

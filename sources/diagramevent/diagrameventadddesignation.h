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
#ifndef DIAGRAMEVENTADDDESIGNATION_H
#define DIAGRAMEVENTADDDESIGNATION_H

#include "diagrameventinterface.h"

#include <QPointF>
#include <QString>

class Conductor;

/**
	@brief The DiagramEventAddDesignation class: the tool "Designation"
	(P&ID, step 10-h, E1).

	A click on a pipe which does not show its designation writes it there,
	where the click is (Conductor::placeDesignationAt()), and it stays there;
	a click on a pipe which shows it, or on the designation itself, takes it
	away. One undo step per click (PipeDesignationCommand). The other pipes
	of the line are never touched: a line may show its designation on
	several pipes, as many as one wants (one only is kept where a symbol
	cuts a pipe: Conductor::keepOneDesignation()).

	While the tool runs a click never picks nor moves anything, and the tool
	stays on; a right click or Esc leaves it. Nothing is written on a signal
	line nor on a wire, nor in a project without a model of designation of
	the lines (PidLineDesignation::modelKey()): the status bar says why.
*/
class DiagramEventAddDesignation : public DiagramEventInterface
{
		Q_OBJECT

	public:
		explicit DiagramEventAddDesignation(Diagram *diagram);
		~DiagramEventAddDesignation() override;

		void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
			// No mouseDoubleClickEvent(): the folio gives the tool the second
			// press of two quick clicks (Diagram::mouseDoubleClickEvent()),
			// which shows or takes away the designation again
		void init() override;

			/// What a click did
		enum class Outcome { Shown, TakenAway, Refused, Nothing };
			/// A click of the tool at @p scene_pos on @p diagram: the
			/// designation of the pipe there shown at the click, or taken
			/// away, in one undo step pushed on the folio. @p message, when
			/// given, takes what the status bar says: why nothing was written
			static Outcome clickAt(Diagram *diagram, const QPointF &scene_pos,
								   QString *message = nullptr);
			/// The pipe, the signal line or the wire a click at @p scene_pos
			/// is on: the one of the designation clicked first, else the
			/// nearest line; nullptr for none
		static Conductor *lineAt(const Diagram *diagram, const QPointF &scene_pos);

	private:
		void showHint(const QString &message = QString()) const;
		void clearHint() const;
};

#endif // DIAGRAMEVENTADDDESIGNATION_H

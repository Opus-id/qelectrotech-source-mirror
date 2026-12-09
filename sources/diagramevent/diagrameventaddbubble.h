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
#ifndef DIAGRAMEVENTADDBUBBLE_H
#define DIAGRAMEVENTADDBUBBLE_H

#include "diagrameventinterface.h"
#include "../ElementsCollection/elementslocation.h"
#include "../pidtee.h"
#include "../qet.h"

#include <QPointF>
#include <QPointer>
#include <QString>

class Element;
class QGraphicsPathItem;
class Terminal;

/**
	@brief The DiagramEventAddBubble class: the tool "Linked bubble" of the
	"P&ID" toolbar (step 9b-2d of the P&ID fork).

	A first click on what is measured or controlled, a second click where
	the bubble goes: the bubble of the project is placed there
	(PidCodification::tool_symbols, role "bubble") and linked to what was
	clicked first, in one undo step:
	- a free signal terminal (an actuator, an inline instrument, a motor):
	  a signal line from the bubble;
	- a free nozzle or a free end: a process connection from the bubble
	  (PidProcessConnection::draw(), a free end closed by the blind flange);
	- a pipe: the instrument tap of the project (role "instrument_tap") is
	  put on it where clicked, as the tool "Draw a pipe" puts a tee (the pipe
	  cut through it, PidTee::cut()), and the process connection goes from
	  its signal terminal, turned toward the bubble.
	The bubble takes the options the project sets for its family and the
	unit of the "P&ID data" toolbar, as any symbol placed (nothing
	numbered). Between the two clicks, Space makes the bubble which follows
	the mouse stand or lie (PidOrientation, step 9b-2f); each bubble starts
	lying. The tool then waits for the next bubble; a right click takes
	back the first click, or leaves the tool when there is none; Esc leaves
	it.

	Decisions of the user, questionnaire of 09/12/2026 (plan\
	phase-en-cours.md, 9b-2d). Nothing for a wire nor an electrical symbol:
	only signal terminals, nozzles and pipes are taken.
*/
class DiagramEventAddBubble : public DiagramEventInterface
{
		Q_OBJECT

	public:
		explicit DiagramEventAddBubble(Diagram *diagram);
		~DiagramEventAddBubble() override;

		void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
		void keyPressEvent(QKeyEvent *event) override;
		bool handlesShortcutOverride(QKeyEvent *event) const override;
		void init() override;

			/// What the bubble is linked to
		enum class Link { None, Signal, Process, Tap };
			/// What a first click at a point is on
		struct Target
		{
			Link link = Link::None;
				/// The free signal terminal, nozzle or free end clicked
			QPointer<Terminal> terminal;
				/// Where the instrument tap goes, on the pipe clicked
			PidTee::Spot spot;
				/// Why nothing may be linked there, empty when it may
			QString refusal;
			bool isValid() const;
				/// Where the link reaches what is measured: the terminal, or
				/// the middle of the tap
			QPointF point() const;
		};
			/// The first click at @p scene_pos on @p diagram: a free signal
			/// terminal or a process end near it, then the symbol clicked
			/// (its nearest free signal terminal, else its nearest free
			/// nozzle), then the pipe clicked
		static Target targetAt(const Diagram *diagram, const QPointF &scene_pos);
			/// The bubble placed at @p bubble_pos on @p diagram (its point of
			/// insertion, on the grid), turned by @p rotation, and linked to
			/// @p target, in one undo step pushed on the folio. @p message,
			/// when given, takes what the status bar says. @return the bubble,
			/// nullptr when nothing was done
		static Element *place(Diagram *diagram, const Target &target, const QPointF &bubble_pos,
							  QString *message = nullptr, qreal rotation = 0);

			/// The symbol of the project of @p diagram for @p role (bubble,
			/// instrument tap), invalid when not set or not found
		static ElementsLocation toolSymbol(const Diagram *diagram, const QString &role);
			/// The symbol of @p role of the project, built, not on the folio:
			/// nullptr when there is none or it does not fit (@p error says
			/// why). Taken into the project unless @p import is false
		static Element *build(Diagram *diagram, const QString &role, QString *error = nullptr,
							  bool import = true);
			/// The ways of an instrument tap: its two nozzles facing each
			/// other and its signal terminal aside; false when @p tap has not
			/// them
		static bool waysOf(const Element *tap, Terminal **run1, Terminal **run2, Terminal **signal);
			/// How far the nozzles of @p tap are from its middle, 0 when it is
			/// not an instrument tap
		static qreal armOf(const Element *tap);
			/// Turn and move @p tap onto @p spot, its signal terminal facing
			/// @p aside; @return that terminal, nullptr when it does not fit
		static Terminal *fit(Element *tap, const PidTee::Spot &spot, Qet::Orientation aside);
			/// The free signal terminal of @p bubble nearest to @p point
		static Terminal *bubbleEnd(const Element *bubble, const QPointF &point);

	private:
		void choose(const QPointF &scene_pos);
		void takeBack();
		void showPreview(const QPointF &scene_pos);
		void clearPreview();
		void showHint(const QString &message = QString()) const;
		void clearHint() const;

			/// The first click, while the bubble follows the mouse
		Target m_target;
			/// The bubble which follows the mouse, and its link
		Element *m_preview = nullptr;
		QGraphicsPathItem *m_link_preview = nullptr;
		QPointer<Terminal> m_hovered;
			/// Where the mouse was last, for the bubble turned by Space
		QPointF m_mouse;
};

#endif // DIAGRAMEVENTADDBUBBLE_H

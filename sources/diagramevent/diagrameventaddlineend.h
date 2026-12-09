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
#ifndef DIAGRAMEVENTADDLINEEND_H
#define DIAGRAMEVENTADDLINEEND_H

#include "../qet.h"
#include "diagrameventinterface.h"

#include <QList>
#include <QPointer>
#include <QPointF>
#include <QString>

class Element;
class Terminal;

/**
	@brief The DiagramEventAddLineEnd class
	The tool "Line end" of the "P&ID" toolbar (step 9b-2d): a click on a
	free end of a line puts there, in its place, the line end of the kind
	chosen: an arrow, an off-page connector or a limit of supply. Each kind
	has two symbols, set by the project (properties of the project, P&ID,
	Connections, "Line ends"): an arrival, where the line comes in, and a
	departure, where it goes out. Which one is taken:
	- after the direction of flow of the pipe, when it is known one way
	  (PidFlow::direction());
	- else after the way the line was drawn: a departure at the end where
	  the drawing ended, an arrival at the end it started from.
	The status bar says which, and why. The symbol takes the place and the
	way of the free end, its top up or on the left (step 9b-2f); the pipe
	keeps its route and its data; one undo step. The tool then waits for
	the next free end; a right click or Esc leaves it. The button of the
	tool remembers the last kind, on the computer.
*/
class DiagramEventAddLineEnd : public DiagramEventInterface
{
	Q_OBJECT

	public:
		enum class Kind { Arrow, OffPage, Limit };

		DiagramEventAddLineEnd(Diagram *diagram, Kind kind);
		~DiagramEventAddLineEnd() override;

		Kind kind() const { return m_kind; }
			/// The kind placed from now on (the arrow of the button chose
			/// another one while the tool runs)
		void setKind(Kind kind);

			/// The three kinds, in the order of the menu
		static QList<Kind> kinds() { return {Kind::Arrow, Kind::OffPage, Kind::Limit}; }
			/// The kind as written in the settings: "arrow", "off_page",
			/// "limit"
		static QString key(Kind kind);
			/// The kind written @p key; @p ok, when given, says whether it is
			/// one
		static Kind fromKey(const QString &key, bool *ok = nullptr);
			/// The name of @p kind, for the menu and the status bar
		static QString name(Kind kind);
			/// The role of the symbol of @p kind (PidCodification::lineEndRoles()),
			/// the departure or the arrival
		static QString role(Kind kind, bool departure);
			/// Whether the project of @p diagram sets the two symbols of @p kind
		static bool isSet(const Diagram *diagram, Kind kind);
			/// The kind the button places: the last one chosen on this
			/// computer, when the project sets it; else the first one it sets;
			/// else the last one chosen
		static Kind lastKind(const Diagram *diagram = nullptr);
			/// @p kind is the last one chosen, on this computer
		static void rememberKind(Kind kind);

			/// The nozzle of the free end of @p diagram clicked at
			/// @p scene_pos: on the symbol or near its nozzle, holding one
			/// pipe; nullptr for none
		static Terminal *freeEndAt(const Diagram *diagram, const QPointF &scene_pos);
			/// Whether the line leaves the folio at @p free_end (a departure),
			/// rather than coming in (an arrival); @p from_flow, when given,
			/// says whether the direction of flow said it, rather than the way
			/// the line was drawn
		static bool isDeparture(const Terminal *free_end, bool *from_flow = nullptr);
			/// @p symbol (not on a folio) turned and mirrored so that its
			/// nozzle @p nozzle faces @p facing, its top up or on the left;
			/// false when no way does it
		static bool orient(Element *symbol, const Terminal *nozzle, Qet::Orientation facing);
			/// The line end of @p kind put in place of the free end of
			/// @p free_end, in one undo step pushed on its folio. @p message,
			/// when given, takes what the status bar says. @return the symbol
			/// placed, nullptr when nothing was done
		static Element *place(Diagram *diagram, Terminal *free_end, Kind kind,
							  QString *message = nullptr);

	protected:
		void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
		void init() override;

	private:
		void hover(Terminal *terminal);
		void showHint(const QString &message = QString()) const;
		void clearHint() const;

		Kind m_kind;
		QPointer<Terminal> m_hovered;
};

#endif // DIAGRAMEVENTADDLINEEND_H

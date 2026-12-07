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
#ifndef DIAGRAMEVENTMATCHAPPLY_H
#define DIAGRAMEVENTMATCHAPPLY_H

#include "diagrameventinterface.h"

#include <QList>
#include <QPointF>
#include <QString>

class Conductor;
class Element;
class QWidget;

/**
	@brief The DiagramEventMatchApply class: the tools "Match" and "Apply"
	of the "P&ID" toolbar (step 9b-2b of the P&ID fork), around the setting
	of the next pipe (PidNextPipe), which the "P&ID data" toolbar shows.

	Match, as an eyedropper: a click on a pipe makes its six data (fluid,
	piping class, material, PN, DN, kind of line) the setting, empty ones
	included; on an inline symbol, those of its line, on the side nearest
	the click; on a symbol which has a tag, its unit; on a valve, both. The
	tool then stops: one click, back to the selection. Alt+click does the
	same while the tool "Pipe" or the tool "Apply" runs.

	Apply: each click gives what is clicked the lists of the setting which
	are filled, in the order piping class, material, PN, DN, fluid, kind of
	line, by the functions of the panel of a pipe (its whole line follows,
	its questions and its messages), then the unit to a symbol which has a
	tag (nothing numbered); one undo step per click. What a reducer or a
	spec break breaks by nature is left alone. The tool stays on; a right
	click or Esc leaves it.

	Decisions of the user, plan\conception-10h-9b2.md, § 6 (06 and
	07/12/2026). Nothing for a wire, a signal line or an electrical symbol.
*/
class DiagramEventMatchApply : public DiagramEventInterface
{
		Q_OBJECT

	public:
		enum class Mode { Match, Apply };
			/// What a click did
		enum class Outcome { Taken, Applied, Refused, Nothing };

		DiagramEventMatchApply(Diagram *diagram, Mode mode);
		~DiagramEventMatchApply() override;

		Mode mode() const { return m_mode; }

		void mousePressEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseMoveEvent(QGraphicsSceneMouseEvent *event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent *event) override;
		void init() override;

			/// What a click at @p scene_pos on @p diagram is on: a pipe, a
			/// signal line or a wire, or a symbol
		struct Hit
		{
				/// The pipe, the signal line or the wire clicked
			Conductor *line = nullptr;
				/// The symbol clicked
			Element *symbol = nullptr;
				/// Its line, either side, and the pipe of the side nearest
				/// the click; none for a symbol not inline
			QList<Conductor *> symbol_line;
			Conductor *nearest_side = nullptr;
				/// The symbol has a tag (a model of its project makes it)
			bool tagged = false;
			bool isNull() const { return !line && !symbol; }
		};
		static Hit hitAt(const Diagram *diagram, const QPointF &scene_pos);

			/// Match: a click at @p scene_pos on @p diagram. @p message,
			/// when given, takes what the status bar says
		static Outcome matchAt(Diagram *diagram, const QPointF &scene_pos,
							   QString *message = nullptr);
			/// Apply: a click at @p scene_pos on @p diagram, in one undo step
			/// pushed on the folio; @p window is the parent of the questions
			/// of the panel
		static Outcome applyAt(Diagram *diagram, const QPointF &scene_pos, QWidget *window,
							   QString *message = nullptr);

	private:
		static QString notAPipe();
		void showHint(const QString &message = QString()) const;
		void clearHint() const;
		QWidget *window() const;

		Mode m_mode;
			/// The message of the last click stays once the tool is gone
		bool m_keep_message = false;
};

#endif // DIAGRAMEVENTMATCHAPPLY_H

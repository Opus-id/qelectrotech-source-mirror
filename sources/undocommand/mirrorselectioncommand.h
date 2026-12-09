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
#ifndef MIRRORSELECTIONCOMMAND_H
#define MIRRORSELECTIONCOMMAND_H

#include <QList>
#include <QPair>
#include <QUndoCommand>

class Diagram;
class Element;
class PidRunReattachCommand;

/**
	@brief The MirrorSelectionCommand class
	Mirror elements in place, horizontally (left and right swap) or
	vertically (top and bottom swap), on the folio. See Element::setMirror()
	With @p pid_own_axes, given by the editor's mirrors (step 9b-2f), a P&ID
	symbol (PidOrientation::isPid()) is mirrored about its own axes instead,
	lying or standing: horizontally, its flow reversed; vertically, its top
	on the other side.
*/
class MirrorSelectionCommand : public QUndoCommand
{
	public:
		MirrorSelectionCommand(Diagram *diagram,
							   Qt::Orientation orientation,
							   QUndoCommand *parent = nullptr,
							   bool pid_own_axes = false);
		MirrorSelectionCommand(const QList<Element *> &elements,
							   Qt::Orientation orientation,
							   QUndoCommand *parent = nullptr,
							   bool pid_own_axes = false);
			/// Each element mirrored its own way on the folio, in one undo
			/// step (P&ID, 8a-bis-3: the flow arrows of a line, each about
			/// the axis of its pipe)
		MirrorSelectionCommand(const QList<QPair<Element *, Qt::Orientation>> &mirrors,
							   QUndoCommand *parent = nullptr);

		void undo() override;
		bool isValid() const;
			/// A P&ID symbol is mirrored about its hotspot, an electrical
			/// one about its centre
		static bool aboutHotspot(const Element *element);

	private:
		static QList<Element *> selectedElements(const Diagram *diagram);
		void mirror(Element *element, Qt::Orientation orientation);
		void reattach(const QList<Element *> &elements);

			/// The child moving the pipes of P&ID symbols (5l-1h), if any
		PidRunReattachCommand *m_reattach = nullptr;
			/// A P&ID symbol mirrored about its own axes (step 9b-2f)
		bool m_pid_own_axes = false;
};

#endif // MIRRORSELECTIONCOMMAND_H

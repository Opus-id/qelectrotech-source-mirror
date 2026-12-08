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
#ifndef PIDPIPEPREVIEW_H
#define PIDPIPEPREVIEW_H

#include <QColor>
#include <QFont>
#include <QList>
#include <QString>
#include <QWidget>

class Conductor;
class QETProject;

/**
	@brief The PidPipePreview class
	A pipe as the folio draws it, at the head of a panel (step 9b-2e of the
	P&ID fork): a line on the paper of the folios, in the colour, the width
	and the dashes of the pipe, at the scale of a folio seen at 100 %, and
	over it its designation, as the model of the project writes it. A
	project without a model for the designations shows the line alone.

	Two panels show one:
	- "Next pipe" (PidNextPipeWidget), for a pipe of the setting of the
	  project (ofNextPipe()): a new line, without a line number, which the
	  setting has not. A pipe drawn on a line which exists keeps the data of
	  that line first.
	- the page of the pipes selected (PipePropertiesWidget), for a pipe of
	  the folio (of()): its status of works, its own colour, its line number.
	  Neither its insulation nor its jacket is drawn.
	The designation is shown whether the pipe writes it on the folio or not.

	Nothing is drawn by rules of its own: the colour is that of
	Conductor::pipeColor(), the width and the dashes those of the kind of
	line of the project, the text that of PidLineDesignation.
*/
class PidPipePreview : public QWidget
{
		Q_OBJECT

	public:
			/// How a pipe is drawn
		struct Look
		{
				/// The colour of the line; invalid: none, drawn in black
			QColor color;
				/// The width of the line, in drawing units
			qreal width = 0;
				/// Its dashes, in widths of the line; none: a solid line
			QList<qreal> dashes;
				/// The designation; empty: none
			QString text;
				/// How many lines the model of the project writes; 0: the
				/// project has no model
			int text_lines = 0;
			QFont font;
				/// The colour of the designation
			QColor ink;

			bool operator==(const Look &other) const;
			bool operator!=(const Look &other) const { return !(*this == other); }
		};

		explicit PidPipePreview(QWidget *parent = nullptr);

			/// How the next pipe of @p project is drawn (PidNextPipe); a
			/// main line in black, nothing written, without a project
		static Look ofNextPipe(const QETProject *project);
			/// How the pipe @p pipe is drawn on its folio; as
			/// ofNextPipe() without a project for none, or for a wire
		static Look of(const Conductor *pipe);

		void setLook(const Look &look);
		const Look &look() const { return m_look; }

		QSize sizeHint() const override;
		QSize minimumSizeHint() const override;

	protected:
		void paintEvent(QPaintEvent *event) override;

	private:
			/// The height kept for the line, a thick one too
		qreal band() const;
			/// The height kept for the designation: that of the lines of
			/// the model, so that the panel keeps its height while the data
			/// change
		qreal textHeight() const;

		Look m_look;
};

#endif // PIDPIPEPREVIEW_H

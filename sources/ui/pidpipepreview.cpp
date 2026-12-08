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
#include "pidpipepreview.h"

#include "../diagram.h"
#include "../pidcodification.h"
#include "../pidlinedesignation.h"
#include "../pidnextpipe.h"
#include "../pidscale.h"
#include "../qetapp.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetproject.h"

#include <QFontMetricsF>
#include <QPainter>

#include <cmath>

namespace
{
		/// Between the frame and what is drawn
	const qreal margin = 6;
		/// Between the designation and the line
	const qreal gap = 2;

		/// @p look, the line of a pipe of @p pipe data, with its designation
		/// as @p codes writes it and as a pipe whose text is that of @p own
		/// shows it
	PidPipePreview::Look written(PidPipePreview::Look look, const PipeProperties &pipe,
								 const PidCodification &codes, const ConductorProperties &own)
	{
		const QString model = codes.tag_models.value(PidLineDesignation::modelKey());
		look.text = PidLineDesignation::text(model, pipe, codes);
		look.text_lines = model.trimmed().isEmpty() ? 0 : model.count(QStringLiteral("\\n")) + 1;
		look.font = QETApp::diagramTextsItemFont();
		look.font.setPointSizeF(PidLineDesignation::pointSize(codes, own.text_size));
		look.ink = PidLineDesignation::ink(codes, look.color, own.text_color);
		return look;
	}
}

bool PidPipePreview::Look::operator==(const Look &other) const
{
	return color == other.color && qFuzzyCompare(width + 1, other.width + 1)
			&& dashes == other.dashes && text == other.text
			&& text_lines == other.text_lines && font == other.font && ink == other.ink;
}

PidPipePreview::PidPipePreview(QWidget *parent) :
	QWidget(parent),
	m_look(ofNextPipe(nullptr))
{
	setObjectName(QStringLiteral("pid_pipe_preview"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

/**
	@brief PidPipePreview::ofNextPipe
	See the declaration
*/
PidPipePreview::Look PidPipePreview::ofNextPipe(const QETProject *project)
{
	Look look;
	const PidCodification codes = project ? project->pidCodification() : PidCodification();
	const PipeProperties pipe = PidNextPipe::of(project).pipe(codes);
	look.color = Conductor::pipeColor(pipe, codes);
	const PidCodification::LineKindEntry kind = codes.lineKind(pipe.line_kind);
	look.width = kind.width * PidScale::pxPerMm(project);
	look.dashes = PidCodification::dashPattern(kind.pattern);
		//The text of a new pipe: that of the conductors of the project
	return written(look, pipe, codes, project ? project->defaultConductorProperties()
											  : ConductorProperties());
}

/**
	@brief PidPipePreview::of
	See the declaration
*/
PidPipePreview::Look PidPipePreview::of(const Conductor *pipe)
{
	if (!pipe || pipe->medium() != TerminalData::Pipe) {
		return ofNextPipe(nullptr);
	}
	const QETProject *project = pipe->diagram() ? pipe->diagram()->project() : nullptr;
	const PidCodification codes = project ? project->pidCodification() : PidCodification();
	const ConductorProperties own = pipe->properties();
	Look look;
	look.color = pipe->pipeColor();
	look.width = pipe->lineWidth();
	look.dashes = pipe->pipeDashes();
	return written(look, own.m_pipe, codes, own);
}

void PidPipePreview::setLook(const Look &look)
{
	if (m_look == look) {
		return;
	}
	m_look = look;
	updateGeometry();
	update();
}

qreal PidPipePreview::band() const
{
	return qMax(12.0, m_look.width + 4);
}

qreal PidPipePreview::textHeight() const
{
	if (m_look.text_lines <= 0) {
		return 0;
	}
	return m_look.text_lines * QFontMetricsF(m_look.font).lineSpacing() + gap;
}

QSize PidPipePreview::sizeHint() const
{
	return QSize(160, int(std::ceil(2 * margin + textHeight() + band())) + 1);
}

QSize PidPipePreview::minimumSizeHint() const
{
	return QSize(60, sizeHint().height());
}

/**
	@brief PidPipePreview::paintEvent
	The paper of the folios, the designation, then the line under it
*/
void PidPipePreview::paintEvent(QPaintEvent *event)
{
	Q_UNUSED(event)
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing);
	const QRectF sheet = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
	painter.setPen(palette().color(QPalette::Mid));
	painter.setBrush(Diagram::background_color);
	painter.drawRect(sheet);
	const QRectF inside = sheet.adjusted(margin, margin, -margin, -margin);
	if (inside.width() <= 0) {
		return;
	}

	if (!m_look.text.isEmpty())
	{
		painter.setFont(m_look.font);
		painter.setPen(m_look.ink.isValid() ? m_look.ink : QColor(Qt::black));
		const QFontMetricsF metrics(m_look.font);
		QStringList lines = m_look.text.split(QLatin1Char('\n'));
		for (QString &line : lines) {
			line = metrics.elidedText(line, Qt::ElideRight, inside.width());
		}
		const QRectF text(inside.left(), inside.top(), inside.width(), inside.height() - band());
		painter.drawText(text, Qt::AlignHCenter | Qt::AlignBottom, lines.join(QLatin1Char('\n')));
	}

		//The pen of a pipe (Conductor::conductor_pen): square ends, which
		//make its dashes what they are on the folio
	QPen pen(m_look.color.isValid() ? m_look.color : QColor(Qt::black));
	pen.setWidthF(m_look.width);
	pen.setCapStyle(Qt::SquareCap);
	pen.setJoinStyle(Qt::MiterJoin);
	if (!m_look.dashes.isEmpty()) {
		pen.setDashPattern(m_look.dashes);
	}
	painter.setPen(pen);
	const qreal y = inside.bottom() - band() / 2;
	const qreal end = m_look.width / 2;
	if (inside.width() > 2 * end) {
		painter.drawLine(QPointF(inside.left() + end, y), QPointF(inside.right() - end, y));
	}
}

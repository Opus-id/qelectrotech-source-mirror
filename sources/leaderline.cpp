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
#include "leaderline.h"

#include <QLineF>
#include <QPair>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <limits>

QString LeaderLine::toString(End end)
{
	switch (end) {
		case End::Dot:   return QStringLiteral("dot");
		case End::Arrow: return QStringLiteral("arrow");
		case End::None:  break;
	}
	return QStringLiteral("none");
}

LeaderLine::End LeaderLine::fromString(const QString &string)
{
	if (string == QLatin1String("dot"))   return End::Dot;
	if (string == QLatin1String("arrow")) return End::Arrow;
	return End::None;
}

qreal LeaderLine::distanceToLine(const QPointF &point, const QList<QPointF> &points,
								 QPointF *nearest)
{
	qreal best = std::numeric_limits<qreal>::max();
	QPointF best_point = points.isEmpty() ? point : points.first();
	for (int i = 0 ; i + 1 < points.size() ; ++i) {
		const QPointF a = points.at(i);
		const QPointF along = points.at(i + 1) - a;
		const qreal length2 = QPointF::dotProduct(along, along);
		const qreal t = length2 > 0
				? qBound(0.0, QPointF::dotProduct(point - a, along) / length2, 1.0)
				: 0.0;
		const QPointF on = a + t * along;
		const qreal distance = QLineF(point, on).length();
		if (distance < best) {
			best = distance;
			best_point = on;
		}
	}
	if (points.size() == 1) {
		best = QLineF(point, best_point).length();
	}
	if (nearest) {
		*nearest = best_point;
	}
	return best;
}

QPointF LeaderLine::anchor(const QRectF &text, const QList<QPointF> &points,
						   const QList<QPointF> &spots, const QList<QRectF> &areas,
						   qreal margin, const QPointF &fallback)
{
		//How far a point is from the text, and a little from its middle:
		//both convex along a segment, so their sum too
	const QPointF centre = text.center();
	auto cost = [&text, &centre](const QPointF &p) {
		const qreal dx = qMax(qMax(text.left() - p.x(), 0.0), p.x() - text.right());
		const qreal dy = qMax(qMax(text.top() - p.y(), 0.0), p.y() - text.bottom());
		return std::hypot(dx, dy) + 0.001 * QLineF(p, centre).length();
	};

	qreal best_cost = std::numeric_limits<qreal>::max();
	QPointF best = fallback;
	for (int i = 0 ; i + 1 < points.size() ; ++i)
	{
		const QPointF a = points.at(i);
		const qreal length = QLineF(a, points.at(i + 1)).length();
		if (length <= 2 * margin) {
			continue;
		}
		const QPointF d = (points.at(i + 1) - a) / length;
		auto at = [&a, &d](qreal t) { return a + d * t; };

			//What is not free along the segment, from its start
		QList<QPair<qreal, qreal>> taken{{0, margin}, {length - margin, length}};
		for (const QPointF &spot : spots) {
			const QPointF v = spot - a;
			const qreal along = v.x() * d.x() + v.y() * d.y();
			const qreal across = v.x() * d.y() - v.y() * d.x();
			if (qAbs(across) <= margin && along > -margin && along < length + margin) {
				taken << qMakePair(along - margin, along + margin);
			}
		}
		for (const QRectF &area : areas) {
				//The part of the segment within the area (Liang-Barsky)
			qreal t0 = 0, t1 = length;
			bool out = false;
			auto clip = [&](qreal p, qreal q) {
				if (qFuzzyIsNull(p)) {
					out = out || q < 0;
				} else if (p < 0) {
					t0 = qMax(t0, q / p);
				} else {
					t1 = qMin(t1, q / p);
				}
			};
			clip(-d.x(), a.x() - area.left());
			clip(d.x(), area.right() - a.x());
			clip(-d.y(), a.y() - area.top());
			clip(d.y(), area.bottom() - a.y());
			if (!out && t0 < t1) {
				taken << qMakePair(t0, t1);
			}
		}
		std::sort(taken.begin(), taken.end());

			//The best point of the whole segment, then of each free part
		qreal low = 0, high = length;
		for (int step = 0 ; step < 100 && high - low > 0.001 ; ++step) {
			const qreal m1 = low + (high - low) / 3;
			const qreal m2 = high - (high - low) / 3;
			if (cost(at(m1)) <= cost(at(m2))) {
				high = m2;
			} else {
				low = m1;
			}
		}
		const qreal ideal = (low + high) / 2;
		qreal free_from = 0;
		auto tryPart = [&](qreal from, qreal to) {
			if (to - from < 0.001) {
				return;
			}
			const QPointF p = at(qBound(from, ideal, to));
			const qreal c = cost(p);
			if (c < best_cost) {
				best_cost = c;
				best = p;
			}
		};
		for (const auto &part : std::as_const(taken)) {
			tryPart(free_from, part.first);
			free_from = qMax(free_from, part.second);
		}
		tryPart(free_from, length);
	}
	return best;
}

QPainterPath LeaderLine::path(const QRectF &text, const QList<QPointF> &points, const QPointF &anchor,
							  qreal from, End end, qreal size, qreal clearance)
{
	QPainterPath leader;
	if (from <= 0 || points.isEmpty() || !text.isValid()) {
		return leader;
	}
	auto clamped = [&text](const QPointF &point) {
		return QPointF(qBound(text.left(), point.x(), text.right()),
					   qBound(text.top(), point.y(), text.bottom()));
	};
		//How far the text is from its conductor: the nearest points of the
		//text and of the conductor, found in turn, from the centre of the
		//text, then twice from the point of the text nearest to it, which
		//is enough for straight segments
	QPointF nearest;
	distanceToLine(text.center(), points, &nearest);
	QPointF near_text = clamped(nearest);
	for (int i = 0 ; i < 2 ; ++i) {
		distanceToLine(near_text, points, &nearest);
		near_text = clamped(nearest);
	}
	if (QLineF(near_text, nearest).length() <= from) {
		return leader;
	}
		//Drawn from the point of the text nearest to the anchor to it
	const QPointF on_line = anchor;
	const QPointF on_text = clamped(anchor);
	const QLineF line(on_text, on_line);
	if (line.length() <= 0) {
		return leader;
	}

		//A plain end and an arrow stop a little short of the conductor; a
		//dot is on it
	QPointF tip = on_line;
	if (end != End::Dot && clearance > 0) {
		QLineF shortened(on_line, on_text);
		shortened.setLength(qMin(clearance, line.length()));
		tip = shortened.p2();
	}
	leader.moveTo(on_text);
	leader.lineTo(tip);
	if (end == End::Dot) {
		leader.addEllipse(on_line, size / 2, size / 2);
	} else if (end == End::Arrow) {
			//Two strokes back from its tip, either side of the line
		QLineF back(tip, on_text);
		back.setLength(size * 1.5);
		QLineF left = back;
		left.setAngle(back.angle() + 25);
		QLineF right = back;
		right.setAngle(back.angle() - 25);
		leader.moveTo(left.p2());
		leader.lineTo(tip);
		leader.lineTo(right.p2());
	}
	return leader;
}

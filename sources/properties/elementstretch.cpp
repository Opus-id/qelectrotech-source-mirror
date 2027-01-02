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
#include "elementstretch.h"

#include "../factory/elementpicturefactory.h"
#include "../qet.h"

#include <QList>
#include <QPicture>
#include <QPixmap>
#include <QPointF>
#include <QRectF>
#include <QUuid>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
	const QString stretch_tag = QStringLiteral("stretch");

		/// Two places closer than this are the same one: the coordinates of a
		/// symbol are often rounded to the hundredth
	constexpr qreal same = 0.1;
	constexpr qreal least = 2 * ElementStretch::grid;

	bool close(qreal a, qreal b) { return qAbs(a - b) < same; }
	bool close(const QPointF &a, const QPointF &b) { return close(a.x(), b.x()) && close(a.y(), b.y()); }

	qreal real(const QDomElement &part, const QString &name)
	{
		qreal value = 0;
		return QET::attributeIsAReal(part, name, &value) ? value : 0;
	}

	QPointF point(const QDomElement &part, const QString &x, const QString &y)
	{
		return QPointF(real(part, x), real(part, y));
	}

	QPointF place(const QDomElement &part)
	{
		return point(part, QStringLiteral("x"), QStringLiteral("y"));
	}

	QString number(qreal value)
	{
		const qreal rounded = std::round(value * 10000) / 10000;
			//Never "-0"
		return QString::number(rounded == 0 ? 0 : rounded, 'g', 12);
	}

		/// A value which does not change stays written as it was
	void set(QDomElement &part, const QString &name, qreal value)
	{
		if (qAbs(real(part, name) - value) > 0.00005) {
			part.setAttribute(name, number(value));
		}
	}

		/// One direction: where its lines were, where they are now
	struct Axis
	{
		ElementStretch::Direction before, after;

		bool changes() const { return before.isValid() && !qFuzzyCompare(before.length(), after.length()); }
		bool isBetween(qreal value) const { return value > before.from + same && value < before.to - same; }

		qreal map(qreal value) const
		{
			if (!changes()) return value;
			if (value <= before.from) return value + after.from - before.from;
			if (value >= before.to) return value + after.to - before.to;
			return after.from + (value - before.from) * after.length() / before.length();
		}

			/// Where a terminal goes: on the grid, one step from the corners
		qreal mapTerminal(qreal value) const
		{
			constexpr qreal grid = ElementStretch::grid;
			if (!changes() || !isBetween(value)) return map(value);
				//Cleared of the noise of the division before the half is rounded
			const qreal exact = std::round(map(value) * 10000) / 10000;
			const qreal first = std::ceil((after.from + grid) / grid - 0.0001) * grid;
			const qreal last = std::floor((after.to - grid) / grid + 0.0001) * grid;
			const qreal nearest = std::round(exact / grid) * grid;
			return first <= last ? qBound(first, nearest, last) : nearest;
		}
	};

		/// How a part moves: as its points do, or whole in a direction
	struct Move
	{
		const Axis *x = nullptr;
		const Axis *y = nullptr;
		bool whole_x = false, whole_y = false;
		qreal dx = 0, dy = 0;
			/// The direction this part is repeated in, if it is
		const Axis *repeated = nullptr;

		qreal mapX(qreal value) const { return whole_x ? value + dx : x->map(value); }
		qreal mapY(qreal value) const { return whole_y ? value + dy : y->map(value); }
		QPointF map(const QPointF &p) const { return QPointF(mapX(p.x()), mapY(p.y())); }
	};

	struct NozzlePlace
	{
		QPointF before, after;
			/// Conductors leave it up or down
		bool upright = false;
	};

	bool isBox(const QDomElement &part)
	{
		const QString tag = part.tagName();
		return tag == QLatin1String("rect") || tag == QLatin1String("ellipse")
				|| tag == QLatin1String("circle") || tag == QLatin1String("arc")
				|| (tag == QLatin1String("image") && qFuzzyIsNull(real(part, QStringLiteral("rotation"))));
	}

		/// The rectangle a box part is written with
	QRectF boxOf(const QDomElement &part)
	{
		if (part.tagName() == QLatin1String("circle")) {
			const qreal diameter = real(part, QStringLiteral("diameter"));
			return QRectF(place(part), QSizeF(diameter, diameter));
		}
		return QRectF(place(part), QSizeF(real(part, QStringLiteral("width")),
										  real(part, QStringLiteral("height"))));
	}

		/// Whether an arc of @p start and @p span degrees goes through @p angle
	bool goesThrough(qreal start, qreal span, qreal angle, qreal tolerance = 0)
	{
		if (span < 0) {
			start += span;
			span = -span;
		}
		qreal from_start = std::fmod(angle - start, 360);
		if (from_start < 0) from_start += 360;
		return from_start <= span + tolerance || from_start >= 360 - tolerance;
	}

		/// What is seen of a box part: of an arc, the rectangle around the
		/// curve itself, its own one being that of the whole ellipse
	QRectF seenBox(const QDomElement &part)
	{
		const QRectF box = boxOf(part);
		if (part.tagName() != QLatin1String("arc")) return box;

		const qreal start = real(part, QStringLiteral("start"));
		const qreal span = real(part, QStringLiteral("angle"));
		QList<qreal> angles {start, start + span};
		for (const qreal quarter : {0.0, 90.0, 180.0, 270.0})
			if (goesThrough(start, span, quarter)) angles << quarter;

		qreal left = 0, right = 0, top = 0, bottom = 0;
		bool first = true;
		for (const qreal angle : std::as_const(angles)) {
			const qreal x = box.center().x() + box.width() / 2 * std::cos(qDegreesToRadians(angle));
			const qreal y = box.center().y() - box.height() / 2 * std::sin(qDegreesToRadians(angle));
			left = first ? x : qMin(left, x);
			right = first ? x : qMax(right, x);
			top = first ? y : qMin(top, y);
			bottom = first ? y : qMax(bottom, y);
			first = false;
		}
		return QRectF(QPointF(left, top), QPointF(right, bottom));
	}

		/// The rectangle of a box part once moved: what is seen of it goes
		/// where @p move says, and the rest of the ellipse of an arc follows.
		/// The angles of an arc are those of the circle it is drawn from, so
		/// they do not change.
	QRectF movedBox(const QDomElement &part, const Move &move)
	{
		const QRectF box = boxOf(part), seen = seenBox(part);
		const auto side = [](qreal from, qreal length, qreal seen_from, qreal seen_to,
							 qreal new_from, qreal new_to) {
			const qreal factor = seen_to - seen_from > same
					? (new_to - new_from) / (seen_to - seen_from) : 1;
			return qMakePair(new_from + (from - seen_from) * factor, length * factor);
		};
		const auto x = side(box.x(), box.width(), seen.left(), seen.right(),
							move.mapX(seen.left()), move.mapX(seen.right()));
		const auto y = side(box.y(), box.height(), seen.top(), seen.bottom(),
							move.mapY(seen.top()), move.mapY(seen.bottom()));
		return QRectF(x.first, y.first, x.second, y.second);
	}

	QList<QPointF> polygonPoints(const QDomElement &part)
	{
		QList<QPointF> points;
		for (int i = 1 ; ; ++i) {
			const QString x = QStringLiteral("x%1").arg(i), y = QStringLiteral("y%1").arg(i);
			if (!QET::attributeIsAReal(part, x) || !QET::attributeIsAReal(part, y)) return points;
			points << point(part, x, y);
		}
	}

		/// The points a line or a polygon is drawn through
	QList<QPointF> pointsOf(const QDomElement &part)
	{
		if (part.tagName() == QLatin1String("line") || part.tagName() == QLatin1String("polygon"))
			return polygonPoints(part);
		return {};
	}

		/// What is seen of a part of the drawing; false for a text, a
		/// terminal or a part this class does not know
	bool extent(const QDomElement &part, QRectF &rect)
	{
		if (isBox(part)) {
			rect = seenBox(part).normalized();
			return true;
		}
		const QList<QPointF> points = pointsOf(part);
		if (points.isEmpty()) return false;
		QPointF low = points.first(), high = points.first();
		for (const QPointF &p : points) {
			low = QPointF(qMin(low.x(), p.x()), qMin(low.y(), p.y()));
			high = QPointF(qMax(high.x(), p.x()), qMax(high.y(), p.y()));
		}
		rect = QRectF(low, high);
		return true;
	}

		/// What is drawn outside the body, on one side of it, and reaches none
		/// of its corners keeps its size: the lines of a manhole go together,
		/// with the terminal they are drawn around.
		/// @param on_x : left or right of the body, else above or under it
		/// @param first : left or above
	void keepWhole(const QList<QDomElement> &parts, QList<Move> &moves,
				   const QList<NozzlePlace> &nozzles, const Axis &x, const Axis &y,
				   bool on_x, bool first)
	{
		const Axis &across = on_x ? x : y, &along = on_x ? y : x;
		if (!across.before.isValid() || !along.changes()) return;
			//Outside, or against the line for a terminal
		const auto outside = [&across, first](qreal from, qreal to, bool strictly) {
			const qreal margin = strictly ? same : -same;
			return first ? to < across.before.from + same && from < across.before.from - margin
						 : from > across.before.to - same && to > across.before.to + margin;
		};

		struct Span { qreal from, to; QList<int> parts; };
		QList<Span> spans;
		for (int i = 0 ; i < parts.size() ; ++i) {
			QRectF rect;
			if (moves.at(i).repeated == &along || !extent(parts.at(i), rect)) continue;
			const qreal from = on_x ? rect.top() : rect.left(), to = on_x ? rect.bottom() : rect.right();
			if (!along.isBetween(from) || !along.isBetween(to)
				|| !outside(on_x ? rect.left() : rect.top(), on_x ? rect.right() : rect.bottom(), true))
				continue;
			spans << Span{from, to, {i}};
		}
		std::sort(spans.begin(), spans.end(), [](const Span &a, const Span &b) { return a.from < b.from; });
		QList<Span> groups;
		for (const Span &span : std::as_const(spans)) {
			if (!groups.isEmpty() && span.from <= groups.last().to + same) {
				groups.last().to = qMax(groups.last().to, span.to);
				groups.last().parts << span.parts;
			} else {
				groups << span;
			}
		}

		for (const Span &group : std::as_const(groups)) {
			const qreal middle = (group.from + group.to) / 2;
			qreal shift = along.map(middle) - middle;
			qreal distance = -1;
			for (const NozzlePlace &nozzle : nozzles) {
				const qreal at = on_x ? nozzle.before.y() : nozzle.before.x();
				const qreal depth = on_x ? nozzle.before.x() : nozzle.before.y();
				if (!outside(depth, depth, false) || at < group.from - same || at > group.to + same
					|| (distance >= 0 && qAbs(at - middle) >= distance))
					continue;
				distance = qAbs(at - middle);
				shift = (on_x ? nozzle.after.y() : nozzle.after.x()) - at;
			}
			for (const int i : group.parts) {
				(on_x ? moves[i].whole_y : moves[i].whole_x) = true;
				(on_x ? moves[i].dy : moves[i].dx) = shift;
			}
		}
	}

		/// An end of an upright or level line which was on a curve of the
		/// drawing goes back on it, the line having moved aside
	QPointF backOnCurve(const QPointF &before, const QPointF &after, bool upright,
						const QList<QDomElement> &parts, const QList<Move> &moves)
	{
		for (int i = 0 ; i < parts.size() ; ++i)
		{
			const QDomElement &part = parts.at(i);
			const QString tag = part.tagName();
			const bool arc = tag == QLatin1String("arc");
			if (!arc && tag != QLatin1String("ellipse") && tag != QLatin1String("circle")) continue;
			const QRectF old_box = boxOf(part);
			if (old_box.width() < same || old_box.height() < same) continue;
			const qreal u = (before.x() - old_box.center().x()) / (old_box.width() / 2);
			const qreal v = (before.y() - old_box.center().y()) / (old_box.height() / 2);
			if (qAbs(std::hypot(u, v) - 1) * qMin(old_box.width(), old_box.height()) / 2 > same) continue;
			if (arc && !goesThrough(real(part, QStringLiteral("start")), real(part, QStringLiteral("angle")),
									qRadiansToDegrees(std::atan2(-v, u)), 1))
				continue;

			const QRectF box = movedBox(part, moves.at(i));
			const qreal aside = upright ? (after.x() - box.center().x()) / (box.width() / 2)
										: (after.y() - box.center().y()) / (box.height() / 2);
			if (qAbs(aside) > 1) continue;
			const qreal along = std::sqrt(1 - aside * aside) * ((upright ? v : u) < 0 ? -1 : 1);
			return upright ? QPointF(after.x(), box.center().y() + along * box.height() / 2)
						   : QPointF(box.center().x() + along * box.width() / 2, after.y());
		}
		return after;
	}

	void stretchLine(const QDomElement &part, Move move, const QList<NozzlePlace> &nozzles,
					 const QList<QDomElement> &parts, const QList<Move> &moves,
					 QPointF &start, QPointF &end)
	{
		const QPointF p[2] = {point(part, QStringLiteral("x1"), QStringLiteral("y1")),
							  point(part, QStringLiteral("x2"), QStringLiteral("y2"))};
		const bool upright = close(p[0].x(), p[1].x()), level = close(p[0].y(), p[1].y());
		const NozzlePlace *held[2] = {nullptr, nullptr};
		for (int i = 0 ; i < 2 ; ++i)
			for (const NozzlePlace &nozzle : nozzles)
				if (close(nozzle.before, p[i])) {
					held[i] = &nozzle;
						//Drawn the way the conductor leaves: the whole line follows
					if (nozzle.upright && upright && !level) {
						move.whole_x = true;
						move.dx = nozzle.after.x() - nozzle.before.x();
					} else if (!nozzle.upright && level && !upright) {
						move.whole_y = true;
						move.dy = nozzle.after.y() - nozzle.before.y();
					}
					break;
				}
		QPointF q[2];
		for (int i = 0 ; i < 2 ; ++i) {
			q[i] = held[i] ? held[i]->after : move.map(p[i]);
			if (!held[i] && !move.repeated && upright != level && (upright ? move.whole_x : move.whole_y))
				q[i] = backOnCurve(p[i], q[i], upright, parts, moves);
		}
		start = q[0];
		end = q[1];
	}

		/// From the place a text is written with to the point it is laid out
		/// about: its middle, or its edge when it is aligned on it. An empty
		/// text is as wide as its two margins.
	QPointF textAnchor(const QDomElement &text)
	{
		if (text.tagName() != QLatin1String("dynamic_text")) return QPointF();
		constexpr qreal margins = 8;
		const qreal own_width = real(text, QStringLiteral("text_width"));
		const qreal width = own_width > 0 ? own_width : margins;
		const QString alignment = text.attribute(QStringLiteral("Halignment"));
		const qreal x = alignment == QLatin1String("AlignHCenter") ? width / 2
						: alignment == QLatin1String("AlignRight") ? width : 0;
			//Not measured: the same file must give the same symbol on any
			//computer. A line is about 1.15 times as high as its font, in
			//pixels of 96 per inch.
		const QStringList font = text.attribute(QStringLiteral("font")).split(QLatin1Char(','));
		const qreal points = font.size() > 1 && font.at(1).toDouble() > 0 ? font.at(1).toDouble() : 9;
		const qreal y = (points * 96 / 72 * 1.15 + margins) / 2;

		const qreal angle = qDegreesToRadians(real(text, QStringLiteral("rotation")));
		return QPointF(x * std::cos(angle) - y * std::sin(angle), x * std::sin(angle) + y * std::cos(angle));
	}

		/// Move every point of a part by what @p shift says for its place. What
		/// is not drawn point by point goes whole, by what its middle does.
	template <typename Shift>
	void displace(QDomElement &part, Shift shift)
	{
		const auto add = [&part](const QString &name, qreal by) { set(part, name, real(part, name) + by); };
		QPointF pivot;
		const bool letter = ElementPictureFactory::readablePivot(part, pivot);
		if (letter) {
			const QPointF moved = pivot + shift(pivot);
			part.setAttribute(QStringLiteral("readable"), number(moved.x()) + QLatin1Char(',') + number(moved.y()));
		}
		const QList<QPointF> points = pointsOf(part);
		for (int i = 0 ; i < points.size() ; ++i) {
			const QPointF by = shift(letter ? pivot : points.at(i));
			add(QStringLiteral("x%1").arg(i + 1), by.x());
			add(QStringLiteral("y%1").arg(i + 1), by.y());
		}
		if (!points.isEmpty() || !QET::attributeIsAReal(part, QStringLiteral("x"))
			|| !QET::attributeIsAReal(part, QStringLiteral("y")))
			return;
		const QPointF by = shift(letter ? pivot : isBox(part) ? boxOf(part).center() : place(part) + textAnchor(part));
		add(QStringLiteral("x"), by.x());
		add(QStringLiteral("y"), by.y());
	}

		/// A pattern of the drawing (attribute "repeat"), at the new size
	struct Pattern
	{
		const Axis *axis = nullptr;
		qreal step = 0;
			/// Where its first copy goes, and how many there are
		qreal shift = 0;
		int count = 0;
			/// The parts of the first copy, by their rank
		QList<int> first;
	};

		/// The patterns repeated in a direction which changes. Only the first
		/// copy of each stays in the drawing and in @p parts: it is moved as
		/// any part, then copied (repeat()).
	QList<Pattern> takePatterns(QList<QDomElement> &parts, const Axis &x, const Axis &y)
	{
		QList<Pattern> patterns;
		QStringList names;
		QList<qreal> lowest;
		QList<std::pair<int, qreal>> where;	//pattern and place of each part
		for (const QDomElement &part : std::as_const(parts))
		{
			where << std::make_pair(-1, qreal(0));
			const QString name = part.attribute(QStringLiteral("repeat"));
			const QStringList said = name.split(QLatin1Char(':'));
			const bool on_x = said.first() == QLatin1String("x");
			const Axis &axis = on_x ? x : y;
			const qreal step = said.value(1).toDouble();
			if ((!on_x && said.first() != QLatin1String("y")) || step < same || !axis.changes()) continue;

			QRectF rect;
			const QPointF middle = extent(part, rect) ? rect.center() : place(part);
			const qreal at = on_x ? middle.x() : middle.y();
			int rank = names.indexOf(name);
			if (rank < 0) {
				rank = names.size();
				names << name;
				lowest << at;
				patterns << Pattern{&axis, step, 0, 0, {}};
			}
			lowest[rank] = qMin(lowest.at(rank), at);
			where.last() = std::make_pair(rank, at);
		}
		if (patterns.isEmpty()) return patterns;

		QList<QDomElement> kept;
		for (int i = 0 ; i < parts.size() ; ++i)
		{
			const int rank = where.at(i).first;
			if (rank < 0) {
				kept << parts.at(i);
				continue;
			}
			Pattern &pattern = patterns[rank];
			const int copy = int(std::floor((where.at(i).second - lowest.at(rank)) / pattern.step + 0.01));
			pattern.count = qMax(pattern.count, copy + 1);
			if (copy > 0) {
				parts.at(i).parentNode().removeChild(parts.at(i));
			} else {
				pattern.first << kept.size();
				kept << parts.at(i);
			}
		}
		parts = kept;

		for (Pattern &pattern : patterns)
		{
			const ElementStretch::Direction &before = pattern.axis->before, &after = pattern.axis->after;
			const qreal longer = after.length() - before.length();
			const int more = qMax(int(std::floor(longer / pattern.step + 0.0001)), 1 - pattern.count);
			pattern.count += more;
			pattern.shift = after.from - before.from + (longer - more * pattern.step) / 2;
		}
		return patterns;
	}

		/// Draw the other copies of @p pattern after its first one, and add
		/// them to @p parts
	void repeat(const Pattern &pattern, bool on_x, QList<QDomElement> &parts)
	{
		QDomElement last = parts.at(pattern.first.last());
		for (int i = 1 ; i < pattern.count ; ++i) {
			const QPointF by = on_x ? QPointF(i * pattern.step, 0) : QPointF(0, i * pattern.step);
			for (const int rank : pattern.first) {
				QDomElement copy = parts.at(rank).cloneNode(true).toElement();
				displace(copy, [&by](const QPointF &) { return by; });
				last.parentNode().insertAfter(copy, last);
				last = copy;
				parts << copy;
			}
		}
	}

	ElementStretch::Direction readDirection(const QDomElement &xml)
	{
		ElementStretch::Direction direction;
		qreal from = 0, to = 0, min = 0;
		if (!QET::attributeIsAReal(xml, QStringLiteral("from"), &from)
			|| !QET::attributeIsAReal(xml, QStringLiteral("to"), &to) || to - from < same) {
			return direction;
		}
		direction.from = from;
		direction.to = to;
		if (!QET::attributeIsAReal(xml, QStringLiteral("min"), &min)) min = least;
			//The size of the definition is always allowed
		direction.min = qMin(qMax(min, least), direction.length());
		qreal beyond = 0;
		if (QET::attributeIsAReal(xml, QStringLiteral("beyond"), &beyond)) direction.beyond = qMax(beyond, qreal(0));
		return direction;
	}
}

bool ElementStretch::Direction::operator==(const Direction &other) const
{
	return from == other.from && to == other.to && min == other.min && beyond == other.beyond;
}

/**
	@brief ElementStretch::fromXml
	See the declaration
*/
void ElementStretch::fromXml(const QDomElement &definition)
{
	const QDomElement block = definition.firstChildElement(stretch_tag);
	horizontal = readDirection(block.firstChildElement(QStringLiteral("x")));
	vertical = readDirection(block.firstChildElement(QStringLiteral("y")));
	origin = block.attribute(QStringLiteral("origin"));
	slant = real(block, QStringLiteral("slant"));
}

/**
	@brief ElementStretch::toXml
	@param document
	@return the <stretch> block, a direction which does not stretch left out
*/
QDomElement ElementStretch::toXml(QDomDocument &document) const
{
	QDomElement block = document.createElement(stretch_tag);
	if (!origin.isEmpty()) block.setAttribute(QStringLiteral("origin"), origin);
	if (!qFuzzyIsNull(slant)) block.setAttribute(QStringLiteral("slant"), number(slant));
	const auto append = [&document, &block](const QString &tag, const Direction &direction) {
		if (!direction.isValid()) return;
		QDomElement xml = document.createElement(tag);
		xml.setAttribute(QStringLiteral("from"), number(direction.from));
		xml.setAttribute(QStringLiteral("to"), number(direction.to));
		if (direction.min > qMin(least, direction.length())) {
			xml.setAttribute(QStringLiteral("min"), number(direction.min));
		}
		if (direction.beyond > 0) xml.setAttribute(QStringLiteral("beyond"), number(direction.beyond));
		block.appendChild(xml);
	};
	append(QStringLiteral("x"), horizontal);
	append(QStringLiteral("y"), vertical);
	return block;
}

QSizeF ElementStretch::size() const
{
	return QSizeF(horizontal.isValid() ? horizontal.length() : 0,
				  vertical.isValid() ? vertical.length() : 0);
}

QSizeF ElementStretch::shownSize() const
{
	return size() + QSizeF(horizontal.isValid() ? horizontal.beyond : 0,
						   vertical.isValid() ? vertical.beyond : 0);
}

QSizeF ElementStretch::sizeFor(const QSizeF &shown) const
{
	return shown - (shownSize() - size());
}

QUuid ElementStretch::uuidAt(const QUuid &uuid, const QSizeF &size)
{
	return QUuid::createUuidV5(uuid, QStringLiteral("stretch %1x%2")
									 .arg(number(size.width()), number(size.height())));
}

ElementStretch ElementStretch::translated(const QPointF &offset) const
{
	ElementStretch moved = *this;
	if (horizontal.isValid()) {
		moved.horizontal.from += offset.x();
		moved.horizontal.to += offset.x();
	}
	if (vertical.isValid()) {
		moved.vertical.from += offset.y();
		moved.vertical.to += offset.y();
	}
	return moved;
}

QPointF ElementStretch::mapped(const QPointF &point, const ElementStretch &to) const
{
	const QPointF upright = point * 2 - leaned(point);
	return to.leaned(QPointF(Axis{horizontal, to.horizontal}.map(upright.x()),
							 Axis{vertical, to.vertical}.map(upright.y())));
}

QPointF ElementStretch::leaned(const QPointF &point) const
{
	return vertical.isValid() ? point + QPointF(slant * (point.y() - vertical.to), 0) : point;
}

/**
	@brief ElementStretch::allowed
	See the declaration. Both edges must stay on the grid: the axis being
	fixed, the width goes by two steps.
*/
QSizeF ElementStretch::allowed(const QSizeF &wanted) const
{
	const auto nearest = [](const Direction &direction, qreal length, qreal step) {
		if (!direction.isValid()) return qreal(0);
		const qreal steps = std::round((length - direction.length()) / step);
		const qreal fewest = std::ceil((direction.min - direction.length()) / step - 0.0001);
		return direction.length() + qMax(steps, fewest) * step;
	};
	return QSizeF(nearest(horizontal, wanted.width(), 2 * grid), nearest(vertical, wanted.height(), grid));
}

/**
	@brief ElementStretch::stretched
	See the declaration and the rules in the description of the class
*/
QDomDocument ElementStretch::stretched(const QDomElement &definition, const QSizeF &wanted)
{
	QDomDocument document;
	document.appendChild(document.importNode(definition, true));
	QDomElement root = document.documentElement();

	ElementStretch stretch;
	stretch.fromXml(definition);
	const QSizeF size = stretch.allowed(wanted), own = stretch.size();
	if (stretch.isEmpty() || size == own) return document;

	Axis x{stretch.horizontal, stretch.horizontal}, y{stretch.vertical, stretch.vertical};
	const qreal wider = size.width() - own.width();
	x.after.from -= wider / 2;
	x.after.to += wider / 2;
	y.after.from -= size.height() - own.height();

		//A body which leans is worked out upright, its bottom line in place,
		//then leans again
	const bool leans = !qFuzzyIsNull(stretch.slant) && stretch.vertical.isValid();
	const auto lean = [&stretch](qreal way) {
		return [&stretch, way](const QPointF &at) { return (stretch.leaned(at) - at) * way; };
	};

	QList<QDomElement> parts;
	QList<NozzlePlace> nozzles;
	for (QDomElement description = root.firstChildElement(QStringLiteral("description")) ;
		 !description.isNull() ; description = description.nextSiblingElement(QStringLiteral("description")))
		for (QDomElement part = description.firstChildElement() ; !part.isNull() ; part = part.nextSiblingElement())
		{
			if (leans) displace(part, lean(-1));
			if (part.tagName() != QLatin1String("terminal")) {
				parts << part;
				continue;
			}
			const Qet::Orientation way = Qet::orientationFromString(part.attribute(QStringLiteral("orientation")));
			const QPointF at = place(part);
			nozzles << NozzlePlace{at, QPointF(x.mapTerminal(at.x()), y.mapTerminal(at.y())),
								   way == Qet::North || way == Qet::South};
			const QPointF after = nozzles.last().after;
			set(part, QStringLiteral("x"), leans ? std::round(stretch.leaned(after).x() / grid) * grid : after.x());
			set(part, QStringLiteral("y"), after.y());
		}

		//How each part moves
	const QList<Pattern> patterns = takePatterns(parts, x, y);
	QList<Move> moves;
	for (const QDomElement &part : std::as_const(parts)) {
		Move move;
		move.x = &x;
		move.y = &y;
		QPointF pivot;
		if (ElementPictureFactory::readablePivot(part, pivot)) {
			move.whole_x = move.whole_y = true;
			move.dx = x.map(pivot.x()) - pivot.x();
			move.dy = y.map(pivot.y()) - pivot.y();
		}
		moves << move;
	}
	for (const Pattern &pattern : patterns) {
		const bool on_x = pattern.axis == &x;
		for (const int i : pattern.first) {
			moves[i].repeated = pattern.axis;
			(on_x ? moves[i].whole_x : moves[i].whole_y) = true;
			(on_x ? moves[i].dx : moves[i].dy) = pattern.shift;
		}
	}
	for (const bool on_x : {true, false})
		for (const bool first : {true, false})
			keepWhole(parts, moves, nozzles, x, y, on_x, first);

		//Worked out for all the parts before any is written: the end of a line
		//is looked for on the curves as they were
	QList<std::pair<QPointF, QPointF>> ends;
	QList<QRectF> boxes;
	for (int i = 0 ; i < parts.size() ; ++i) {
		QPointF start, end;
		if (parts.at(i).tagName() == QLatin1String("line"))
			stretchLine(parts.at(i), moves.at(i), moves.at(i).repeated ? QList<NozzlePlace>() : nozzles,
						parts, moves, start, end);
		ends << std::make_pair(start, end);
		boxes << (isBox(parts.at(i)) ? movedBox(parts.at(i), moves.at(i)) : QRectF());
	}

	for (int i = 0 ; i < parts.size() ; ++i)
	{
		QDomElement &part = parts[i];
		const Move &move = moves.at(i);
		const QString tag = part.tagName();
		QPointF pivot;
		if (ElementPictureFactory::readablePivot(part, pivot)) {
			pivot = move.map(pivot);
			part.setAttribute(QStringLiteral("readable"),
							  number(pivot.x()) + QLatin1Char(',') + number(pivot.y()));
		}

		if (tag == QLatin1String("line")) {
			set(part, QStringLiteral("x1"), ends.at(i).first.x());
			set(part, QStringLiteral("y1"), ends.at(i).first.y());
			set(part, QStringLiteral("x2"), ends.at(i).second.x());
			set(part, QStringLiteral("y2"), ends.at(i).second.y());
		} else if (tag == QLatin1String("polygon")) {
			const QList<QPointF> points = polygonPoints(part);
			for (int j = 0 ; j < points.size() ; ++j) {
				const QPointF moved = move.map(points.at(j));
				set(part, QStringLiteral("x%1").arg(j + 1), moved.x());
				set(part, QStringLiteral("y%1").arg(j + 1), moved.y());
			}
		} else if (isBox(part)) {
			const QRectF &box = boxes.at(i);
			set(part, QStringLiteral("x"), box.x());
			set(part, QStringLiteral("y"), box.y());
			if (tag == QLatin1String("circle") && qAbs(box.width() - box.height()) < 0.00005) {
				set(part, QStringLiteral("diameter"), box.width());
			} else {
				if (tag == QLatin1String("circle")) {
					part.setTagName(QStringLiteral("ellipse"));
					part.removeAttribute(QStringLiteral("diameter"));
				}
				set(part, QStringLiteral("width"), box.width());
				set(part, QStringLiteral("height"), box.height());
			}
		} else if (QET::attributeIsAReal(part, QStringLiteral("x"))
				   && QET::attributeIsAReal(part, QStringLiteral("y"))) {
				//A text, a turned picture, a table: moved, never stretched
			QPointF anchor = place(part) + textAnchor(part);
			if (tag == QLatin1String("image")) anchor = boxOf(part).center();
			const QPointF moved = place(part) + move.map(anchor) - anchor;
			set(part, QStringLiteral("x"), moved.x());
			set(part, QStringLiteral("y"), moved.y());
		}
	}

	for (const Pattern &pattern : patterns) repeat(pattern, pattern.axis == &x, parts);
	if (leans)
		for (QDomElement &part : parts) displace(part, lean(1));

		//The frame, its margins kept
	const int hotspot_x = root.attribute(QStringLiteral("hotspot_x")).toInt();
	const int hotspot_y = root.attribute(QStringLiteral("hotspot_y")).toInt();
	int left = qRound(x.map(-hotspot_x));
	const int top = qRound(y.map(-hotspot_y));
	int right = qRound(x.map(root.attribute(QStringLiteral("width")).toInt() - hotspot_x));
	const int bottom = qRound(y.map(root.attribute(QStringLiteral("height")).toInt() - hotspot_y));
	if (leans) {
			//The side its top leans to, to the grid outwards
		const qreal aside = stretch.slant * (top + hotspot_y);
		if (stretch.slant > 0) left = int(std::floor((left + aside) / grid) * grid);
		else right = int(std::ceil((right + aside) / grid) * grid);
	}
	root.setAttribute(QStringLiteral("width"), right - left);
	root.setAttribute(QStringLiteral("height"), bottom - top);
	root.setAttribute(QStringLiteral("hotspot_x"), -left);
	root.setAttribute(QStringLiteral("hotspot_y"), -top);

	stretch.horizontal = x.after;
	stretch.vertical = y.after;
	root.replaceChild(stretch.toXml(document), root.firstChildElement(stretch_tag));

	QDomElement uuid = root.firstChildElement(QStringLiteral("uuid"));
	if (!uuid.isNull()) {
		uuid.setAttribute(QStringLiteral("uuid"),
						  uuidAt(QUuid(uuid.attribute(QStringLiteral("uuid"))), size).toString());
	}
	return document;
}

/**
	@brief ElementStretch::meetingTerminals
	See the declaration. The terminals are told apart by their rank:
	stretched() keeps their order.
*/
QStringList ElementStretch::meetingTerminals(const QDomElement &before, const QDomElement &after,
											 const ElementOptions::Choices &resolved)
{
	const QList<QDomElement> old_ones = QET::findInDomElement(
				before, QStringLiteral("description"), QStringLiteral("terminal"));
	const QList<QDomElement> new_ones = QET::findInDomElement(
				after, QStringLiteral("description"), QStringLiteral("terminal"));
	const auto shown = [&resolved](const QDomElement &terminal) {
		return ElementOptions::isShown(terminal.attribute(QStringLiteral("show_if")), resolved);
	};
	const int count = qMin(old_ones.size(), new_ones.size());
	for (int i = 0 ; i < count ; ++i) {
		if (!shown(new_ones.at(i))) continue;
		for (int j = i + 1 ; j < count ; ++j)
			if (shown(new_ones.at(j)) && close(place(new_ones.at(i)), place(new_ones.at(j)))
				&& !close(place(old_ones.at(i)), place(old_ones.at(j))))
				return {new_ones.at(i).attribute(QStringLiteral("name")),
						new_ones.at(j).attribute(QStringLiteral("name"))};
	}
	return {};
}

bool ElementStretch::operator==(const ElementStretch &other) const
{
	return horizontal == other.horizontal && vertical == other.vertical && origin == other.origin
			&& slant == other.slant;
}

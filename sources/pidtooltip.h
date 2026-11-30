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
#ifndef PIDTOOLTIP_H
#define PIDTOOLTIP_H

#include <QString>
#include <QStringList>

/**
	The tool tips of the P&ID. Qt cuts a tool tip on several lines only
	when it is rich text: a long sentence otherwise runs off the screen.
*/
namespace PidToolTip {

/// The longest line of a tool tip, in characters
constexpr int longestLine() { return 70; }

/**
	@brief cut
	@return @p line cut at its spaces into lines of longestLine() characters
	at most; a word longer than that stays whole
*/
inline QStringList cut(const QString &line)
{
	QStringList lines;
	QString rest = line;
	while (rest.size() > longestLine())
	{
		int space = rest.lastIndexOf(QLatin1Char(' '), longestLine());
		if (space <= 0) {
			space = rest.indexOf(QLatin1Char(' '), longestLine());
		}
		if (space <= 0) {
			break;
		}
		lines << rest.left(space);
		rest = rest.mid(space + 1);
	}
	lines << rest;
	return lines;
}

/**
	@brief wrapped
	@return @p text as a tool tip on several lines: a line longer than
	longestLine() is cut at its spaces, its line breaks kept. Rich text whose
	white space is kept as it is: Qt cuts a rich tool tip by itself, but
	much narrower (four short lines for a sentence of 80 characters, seen at
	the test of step 9a-quinquies). A text whose lines are all short stays
	as it is, so that "Flange" is still "Flange"; nothing for no text.
*/
inline QString wrapped(const QString &text)
{
	const QStringList lines = text.split(QLatin1Char('\n'));
	bool long_line = false;
	for (const QString &line : lines) {
		long_line = long_line || line.size() > longestLine();
	}
	if (!long_line) {
		return text;
	}
	QStringList escaped;
	for (const QString &line : lines) {
		for (const QString &part : cut(line)) {
			escaped << part.toHtmlEscaped();
		}
	}
	return QStringLiteral("<p style=\"white-space:pre\">") + escaped.join(QStringLiteral("<br>"))
			+ QStringLiteral("</p>");
}

} // namespace PidToolTip

#endif // PIDTOOLTIP_H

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
#ifndef PIDENTERKEY_H
#define PIDENTERKEY_H

#include <QObject>
#include <QPointer>
#include <QRect>

class QWidget;

/**
	@brief The PidEnterKey class
	Enter in a P&ID panel, as in a spreadsheet: the field applies what is
	typed, as it does already, then the field of the next line takes the
	keyboard, its text selected, ready to be typed over; Shift+Enter goes to
	the line before. The lines are those seen: from a field of a table (the
	nozzles), the one below in the same column. The buttons are skipped, so is
	a text of several lines, where Enter is a new line; on the last line the
	keyboard stays. A field gone through, nothing typed, changes nothing. In a
	window, Enter presses no button of it any more.
*/
class PidEnterKey : public QObject
{
		Q_OBJECT

	public:
			/// Give @p panel this key, for as long as it lives; its fields may
			/// come and go. One panel holds the fields of all its sections: not
			/// to be given to a section of its own.
		static void install(QWidget *panel);

		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		explicit PidEnterKey(QWidget *panel);

		void focusChanged(QWidget *now);
		void moveLater(bool down);
		void move(bool down);
		QList<QWidget *> fields() const;
		QRect rectOf(const QWidget *widget) const;
		void goTo(QWidget *field) const;

		QWidget *m_panel = nullptr;
			/// The field Enter was pressed in, its name and its place: applying
			/// it may take it away, or make it again
		QPointer<QWidget> m_from;
		QString m_from_name;
		QRect m_from_rect;
		bool m_pending = false;
};

#endif // PIDENTERKEY_H

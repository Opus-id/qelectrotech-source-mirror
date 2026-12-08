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
#ifndef PIDNEXTPIPE_H
#define PIDNEXTPIPE_H

#include "pipediameter.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

class Conductor;
class PidCodification;
class PipeProperties;
class QETProject;
class QStatusBar;

/**
	@brief The PidNextPipe class
	What the "P&ID data" toolbar sets for the next pipe drawn and the next
	symbol placed (step 9b-2a of the P&ID fork): a fluid, a piping class, a
	material, a nominal pressure, a DN, a kind of line, and the functional
	unit of the symbols. One setting for each project open, for the time of
	the session: nothing in the project, nothing in the settings (as the
	colour of the next wire, LastUsedStyle). An empty field gives nothing.

	The pipe drawn keeps what its line gives it first; this fills what it
	is left without (decision of 06/12/2026, plan\conception-10h-9b2.md, § 1).
*/
class PidNextPipe : public QObject
{
		Q_OBJECT

	public:
		struct Setting
		{
			QString fluid;
			QString piping_class;
			QString material;
			QString nominal_pressure;
				/// A DN, the size of the line
			PipeDiameter nominal;
				/// A word of PipeProperties::LineKind; empty: none
			QString line_kind;
				/// A functional unit of the codification of the project
			QString unit;

			bool isEmpty() const;
				/// The data of a pipe which has this setting and nothing
				/// else, as one drawn on no line and between no nozzle: the
				/// material and the nominal pressure its piping class gives,
				/// when it is one of @p codes which gives them (step 9f-c); its
				/// outside diameter is the one @p codes gives its DN in its
				/// material without a question (PidCodification::outsideOf())
			PipeProperties pipe(const PidCodification &codes) const;
			bool operator==(const Setting &other) const;
			bool operator!=(const Setting &other) const { return !(*this == other); }
		};

			/// The one object which says when a setting changes
		static PidNextPipe &instance();

			/// The setting of @p project, empty for a project never set
		static Setting of(const QETProject *project);
			/// Give @p project the setting @p setting; changed() is emitted
			/// when it is another one. Forgotten when the project is closed.
		static void set(QETProject *project, const Setting &setting);
			/// @p setting with the piping class of code @p code: a class of
			/// @p codes gives its material and its nominal pressure, those it
			/// leaves empty changing nothing (as the panel of a pipe does); a
			/// class it has not, or none, changes the class only
		static Setting withClass(Setting setting, const QString &code,
								 const PidCodification &codes);
			/// Give the new pipe @p pipe the setting of its project where its
			/// line leaves it without (Conductor::takeChosen()). To call once,
			/// right after a gesture of drawing makes it, before it gives its
			/// size to its line (FillUnsizedPipesCommand::fromNewPipe()); never
			/// for a pipe read, pasted or cut in two. What its line or a nozzle
			/// has other than the setting is added to @p notes; without
			/// @p notes, for a pipe the automatic connections make, it is
			/// said by noted(). Nothing for a wire or a signal line.
		static void giveTo(Conductor *pipe, QStringList *notes = nullptr);
			/// True while @p bar shows the last message of noted(): the
			/// hints of a symbol placed or moved leave it there for its time,
			/// or the user would never see it
		static bool noteShownIn(const QStatusBar *bar);
			/// @p message said for @p project by noted(), for the status bar
		static void say(QETProject *project, const QString &message);

	signals:
		void changed(QETProject *project);
			/// What a pipe of @p project made by a gesture which says
			/// nothing itself has other than the setting, for the status bar
		void noted(QETProject *project, const QString &message);

	private:
		PidNextPipe() = default;
		QHash<const QETProject *, Setting> m_settings;
			/// The last message of noted()
		QString m_last_note;
};

#endif // PIDNEXTPIPE_H

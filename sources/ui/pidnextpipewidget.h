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
#ifndef PIDNEXTPIPEWIDGET_H
#define PIDNEXTPIPEWIDGET_H

#include "../PropertiesEditor/propertieseditorwidget.h"
#include "pidnextpipelists.h"

#include <QHash>
#include <QPointer>

class Diagram;
class PidPipePreview;
class QComboBox;
class QETProject;

/**
	@brief The PidNextPipeWidget class
	The panel "Next pipe" of the selection properties (step 9b-2e of the
	P&ID fork), as the Properties palette of Revit shows what comes next:
	the pipe as the folio would draw it (PidPipePreview), then seven lists:
	Fluid, Piping class, Material, Diameter (a DN), Nominal pressure and Kind
	of line under the title "Next pipe", in the words and the order of the
	page of a pipe (PipePropertiesWidget); Functional unit under the title
	"Next symbol" (a pipe has no functional unit). They show and set what
	the next pipe drawn and the next symbol placed in the project take
	(PidNextPipe), by the rules of PidNextPipeLists, the code and the name
	shown. The setting changes as
	soon as a list does: nothing to apply, nothing to undo, nothing in the
	project. It follows PidNextPipe::changed(): the "P&ID data" toolbar, a
	Match, show the same setting.
	The panel shows it while a tool draws pipes or applies data on the folio
	shown, else while nothing is selected on it; never in the Electric
	profile (isWanted()).
*/
class PidNextPipeWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidNextPipeWidget(QETProject *project, QWidget *parent = nullptr);

			/// Whether the panel of the selection of @p diagram shows the
			/// next pipe: out of the Electric profile, for a folio of a
			/// project, while the tool Pipe, Match or Apply runs on it, else
			/// while nothing is selected on it
		static bool isWanted(const Diagram *diagram);
			/// Whether the tool which runs on @p diagram sets or uses the
			/// next pipe: the tool Pipe, Match or Apply
		static bool lineToolRuns(const Diagram *diagram);

		void setProject(QETProject *project);
		QETProject *project() const { return m_project; }
		QString title() const override;
			/// The list of @p field
		QComboBox *list(PidNextPipeLists::Field field) const { return m_lists.value(field); }
			/// The next pipe as the folio would draw it, under the title
		PidPipePreview *preview() const { return m_preview; }

	private:
		void fill();
		void picked(PidNextPipeLists::Field field);

		QPointer<QETProject> m_project;
		QHash<PidNextPipeLists::Field, QComboBox *> m_lists;
		PidPipePreview *m_preview = nullptr;
		bool m_filling = false;
};

#endif // PIDNEXTPIPEWIDGET_H

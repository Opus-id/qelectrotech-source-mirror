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
#ifndef PIDNEXTPIPELISTS_H
#define PIDNEXTPIPELISTS_H

#include "../pidnextpipe.h"

#include <QCoreApplication>
#include <QList>
#include <QString>

class PidCodification;
class QComboBox;

/**
	@brief The PidNextPipeLists class
	The rules of the seven lists which show and set what the next pipe drawn
	and the next symbol placed in a project take (PidNextPipe), written once
	for the two places which show them (step 9b-2e of the P&ID fork): the
	panel "Next pipe" of the selection properties (PidNextPipeWidget) and
	the "P&ID data" toolbar (PidDataBar). The codes of the codification of
	the project, an empty entry first, which gives nothing; a piping class
	of the project gives its material and its PN; the DN offered are those
	of the material, in the range of the class, each written as the pipe
	drawn writes its size ("Ø 90" for a material named by its outside
	diameter, which gives this DN one without a question); the PN is typed.
*/
class PidNextPipeLists
{
		Q_DECLARE_TR_FUNCTIONS(PidNextPipeLists)

	public:
		enum Field { Fluid, PipingClass, Material, NominalPressure, Nominal, LineKind, Unit };

			/// Every field, in the order of the lists
		static QList<Field> fields();
			/// The role of the text a list of the toolbar shows closed: the
			/// code alone (PidCodeList)
		static constexpr int shortRole() { return Qt::UserRole + 1; }

			/// @p list, the list of @p field, filled with the codes of
			/// @p codes, the value of @p setting chosen; a code the project
			/// has not is added, said so. Its signals are left as they are:
			/// to block by the caller
		static void fill(QComboBox *list, Field field, const PidCodification &codes,
						 const PidNextPipe::Setting &setting);
			/// The code chosen in @p list, the text typed for the PN
		static QString codeOf(const QComboBox *list);
			/// @p setting with @p code chosen in the list of @p field: a
			/// class of @p codes gives its material and its PN, which its
			/// lists then show greyed (step 9f-c). A DN chosen before which
			/// the material or the class no longer offers is taken away,
			/// which @p note says (questionnaire of 08/12/2026)
		static PidNextPipe::Setting picked(PidNextPipe::Setting setting, Field field,
										   const QString &code, const PidCodification &codes,
										   QString *note = nullptr);
			/// @p setting as its lists show it: with what its piping class
			/// gives, when it is one of @p codes (PidNextPipe::withClass())
		static PidNextPipe::Setting shown(const PidNextPipe::Setting &setting,
										  const PidCodification &codes);
			/// The DN the list of the DN offers for @p setting: those of its
			/// material, in the range of its class
		static QList<PipeDiameter> offeredNominals(const PidNextPipe::Setting &setting,
												   const PidCodification &codes);
			/// What the piping class of code @p class_code gives the field
			/// @p field, the material or the PN: empty when it gives nothing,
			/// and the list may be used (step 9f-c)
		static QString givenByClass(Field field, const PidCodification &codes,
									const QString &class_code);
			/// What the tool tip of a list greyed by the class of code
			/// @p class_code says
		static QString givenByClassTip(const PidCodification &codes, const QString &class_code);

			/// What the list of @p field sets, for its tool tip
		static QString whatItSets(Field field);
			/// The tool tip of @p list: the item chosen with its name, then
			/// @p what, wrapped (PidToolTip::wrapped())
		static QString tipOf(const QComboBox *list, const QString &what);
			/// The title of the lists, "Next pipe", and its tool tip
		static QString title();
		static QString titleTip();
};

#endif // PIDNEXTPIPELISTS_H

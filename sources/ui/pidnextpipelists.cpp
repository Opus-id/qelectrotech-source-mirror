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
#include "pidnextpipelists.h"

#include "../pidcodification.h"
#include "../pidtooltip.h"
#include "../pipeproperties.h"

#include <QComboBox>

#include <algorithm>

QList<PidNextPipeLists::Field> PidNextPipeLists::fields()
{
	return {Fluid, PipingClass, Material, NominalPressure, Nominal, LineKind, Unit};
}

/**
	@brief PidNextPipeLists::fill
	See the declaration
*/
void PidNextPipeLists::fill(QComboBox *list, Field field, const PidCodification &codes,
							const PidNextPipe::Setting &setting)
{
	list->clear();
		//The PN is typed: an empty field is none
	if (!list->isEditable()) {
		list->addItem(tr("(None)"), QString());
		list->setItemData(0, QString(), shortRole());
	}
	const auto addEntries = [list](const QList<PidCodification::Entry> &entries) {
		for (const PidCodification::Entry &entry : entries) {
			list->addItem(entry.name.isEmpty() ? entry.code
											   : entry.code + QStringLiteral(" – ") + entry.name,
						  entry.code);
			list->setItemData(list->count() - 1, entry.code, shortRole());
		}
	};
		//The item of @p data chosen; a code the list has not is added,
		//said so with @p text
	const auto select = [list](const QVariant &data, const QString &text) {
		int index = list->findData(data);
		if (index < 0) {
			list->addItem(text, data);
			index = list->count() - 1;
		}
		list->setCurrentIndex(index);
	};
	const auto notInProject = [](const QString &code) {
		return tr("%1 (not in the project)", "lists of the next pipe").arg(code);
	};

	switch (field)
	{
		case Fluid:
			addEntries(codes.fluids);
				//Without fluids in the project, those the panel of a pipe offers
			if (codes.fluids.isEmpty()) {
				for (const QString &fluid : PipeProperties::defaultFluids()) {
					list->addItem(fluid, fluid);
				}
			}
			select(setting.fluid, notInProject(setting.fluid));
			break;
		case PipingClass:
			for (const PidCodification::PipingClass &piping_class : codes.piping_classes) {
				list->addItem(piping_class.name.isEmpty()
							  ? piping_class.code
							  : piping_class.code + QStringLiteral(" – ") + piping_class.name,
							  piping_class.code);
				list->setItemData(list->count() - 1, piping_class.code, shortRole());
			}
			select(setting.piping_class, notInProject(setting.piping_class));
			break;
		case Material:
			addEntries(codes.materials);
			select(setting.material, notInProject(setting.material));
			break;
		case NominalPressure:
		{
				//The PN of the piping classes, any other typed
			QStringList offered;
			for (const PidCodification::PipingClass &piping_class : codes.piping_classes) {
				if (!piping_class.nominal_pressure.isEmpty()
					&& !offered.contains(piping_class.nominal_pressure)) {
					offered << piping_class.nominal_pressure;
				}
			}
			std::sort(offered.begin(), offered.end(), PidCodification::codeLessThan);
			for (const QString &pressure : std::as_const(offered)) {
				list->addItem(pressure, pressure);
			}
			list->setCurrentIndex(list->findData(setting.nominal_pressure));
			list->setEditText(setting.nominal_pressure);
			break;
		}
		case Nominal:
		{
				//The DN of the material, in the range of the class
			const QList<PipeDiameter> dn = offeredNominals(setting, codes);
				//Each DN as the pipe drawn writes its size, as the page of a
				//pipe does: for a material named by its outside diameter, the
				//one it gives this DN without a question ("Ø 90"), else the DN
			const auto written = [&codes, &setting](const PipeDiameter &size) {
				PidNextPipe::Setting sized = setting;
				sized.nominal = size;
				const PipeProperties pipe = sized.pipe(codes);
				return codes.text(pipe.writtenSize(codes.outsideDiameterFor(setting.material)),
								  setting.material);
			};
			for (const PipeDiameter &size : std::as_const(dn)) {
				if (!size.isNominal()) {
					continue;
				}
				const QString text = written(size);
				list->addItem(text, QString::number(size.tenths()));
				list->setItemData(list->count() - 1, text, shortRole());
			}
			const QString nominal = setting.nominal.isSet() ? QString::number(setting.nominal.tenths())
															: QString();
			select(nominal, setting.nominal.isSet() ? written(setting.nominal) : QString());
			break;
		}
		case LineKind:
			for (const PidCodification::LineKindEntry &entry : codes.line_kinds) {
				const QString name = codes.lineKindName(entry.code);
				list->addItem(name, entry.code);
				list->setItemData(list->count() - 1, name, shortRole());
			}
			select(setting.line_kind, notInProject(setting.line_kind));
			break;
		case Unit:
			addEntries(codes.functional_units);
			select(setting.unit, notInProject(setting.unit));
			break;
	}
}

/**
	@brief PidNextPipeLists::codeOf
	See the declaration
*/
QString PidNextPipeLists::codeOf(const QComboBox *list)
{
	if (list->isEditable()) {
		return list->currentText().trimmed();
	}
	return list->currentData().toString();
}

/**
	@brief PidNextPipeLists::picked
	See the declaration
*/
PidNextPipe::Setting PidNextPipeLists::picked(PidNextPipe::Setting setting, Field field,
											  const QString &code, const PidCodification &codes,
											  QString *note)
{
	if (note) {
		note->clear();
	}
		//What its class gives, as its lists show it
	setting = shown(setting, codes);
	switch (field) {
		case Fluid: setting.fluid = code; break;
		case PipingClass: setting = PidNextPipe::withClass(setting, code, codes); break;
			//Greyed while its class gives it
		case Material:
			if (givenByClass(Material, codes, setting.piping_class).isEmpty()) {
				setting.material = code;
			}
			break;
		case NominalPressure:
			if (givenByClass(NominalPressure, codes, setting.piping_class).isEmpty()) {
				setting.nominal_pressure = code;
			}
			break;
		case Nominal:
			setting.nominal = code.isEmpty()
							  ? PipeDiameter()
							  : PipeDiameter::fromTenths(PipeDiameter::Nominal, code.toInt());
			break;
		case LineKind: setting.line_kind = code; break;
		case Unit: setting.unit = code; break;
	}

		//A DN the material or the class no longer offers: taken away, said
	if (setting.nominal.isSet()) {
		const int dn = setting.nominal.tenths() / 10;
		auto offers = [&codes, dn](const QList<PipeDiameter> &sizes) {
			for (const PipeDiameter &size : sizes) {
				if (size.isNominal() && codes.sameNominal(size.tenths() / 10, dn)) {
					return true;
				}
			}
			return false;
		};
		if (!offers(offeredNominals(setting, codes))) {
			const QString text = setting.nominal.text(codes.locale());
			const PidCodification::PipingClass *piping_class = codes.pipingClass(setting.piping_class);
			if (note) {
				*note = offers(codes.lineSizes(setting.material)) && piping_class
						? tr("%1 taken away from the next pipe: out of the range of the class %2 (%3).",
							 "lists of the next pipe")
						  .arg(text, setting.piping_class, PidCodification::rangeText(*piping_class))
						: tr("%1 taken away from the next pipe: not a size of the material %2.",
							 "lists of the next pipe")
						  .arg(text, setting.material);
			}
			setting.nominal = PipeDiameter();
		}
	}
	return setting;
}

/**
	@brief PidNextPipeLists::shown
	See the declaration
*/
PidNextPipe::Setting PidNextPipeLists::shown(const PidNextPipe::Setting &setting,
											 const PidCodification &codes)
{
	return PidNextPipe::withClass(setting, setting.piping_class, codes);
}

/**
	@brief PidNextPipeLists::offeredNominals
	See the declaration
*/
QList<PipeDiameter> PidNextPipeLists::offeredNominals(const PidNextPipe::Setting &setting,
													  const PidCodification &codes)
{
	QList<PipeDiameter> dn = codes.lineSizes(setting.material);
	if (!setting.piping_class.isEmpty()) {
		dn = codes.classSizes(dn, setting.piping_class, setting.material);
	}
	return dn;
}

/**
	@brief PidNextPipeLists::givenByClass
	See the declaration
*/
QString PidNextPipeLists::givenByClass(Field field, const PidCodification &codes,
									   const QString &class_code)
{
	switch (field) {
		case Material: return codes.classMaterial(class_code);
		case NominalPressure: return codes.classPressure(class_code);
		default: break;
	}
	return QString();
}

/**
	@brief PidNextPipeLists::givenByClassTip
	See the declaration
*/
QString PidNextPipeLists::givenByClassTip(const PidCodification &codes, const QString &class_code)
{
	const PidCodification::PipingClass *piping_class = codes.pipingClass(class_code.trimmed());
	const QString name = !piping_class || piping_class->name.isEmpty()
			? class_code.trimmed() : piping_class->code + QStringLiteral(" – ") + piping_class->name;
	return tr("Given by the piping class %1: to change it, choose another class or none.",
			  "lists of the next pipe").arg(name);
}

/**
	@brief PidNextPipeLists::whatItSets
	See the declaration
*/
QString PidNextPipeLists::whatItSets(Field field)
{
	switch (field) {
		case Fluid:
			return tr("The fluid of the next pipe drawn, when its line gives it none.",
					  "lists of the next pipe");
		case PipingClass:
			return tr("The piping class of the next pipe drawn, when its line gives it none. "
					  "A class of the project gives its material and its PN.", "lists of the next pipe");
		case Material:
			return tr("The material of the next pipe drawn, when its line gives it none.",
					  "lists of the next pipe");
		case NominalPressure:
			return tr("The nominal pressure of the next pipe drawn, when its line gives it none.",
					  "lists of the next pipe");
		case Nominal:
			return tr("The DN of the next pipe drawn, when its nozzles give it none: "
					  "those of its material, in the range of its class.", "lists of the next pipe");
		case LineKind:
			return tr("The kind of line of the next pipe drawn, when it carries on no line.",
					  "lists of the next pipe");
		case Unit:
			return tr("The functional unit written on the next symbol placed which has a tag; "
					  "the numbers come with Number.", "lists of the next pipe");
	}
	return QString();
}

/**
	@brief PidNextPipeLists::tipOf
	See the declaration
*/
QString PidNextPipeLists::tipOf(const QComboBox *list, const QString &what)
{
	const QString chosen = list->isEditable() || list->currentIndex() <= 0
						   ? QString() : list->currentText();
	return PidToolTip::wrapped(chosen.isEmpty() ? what : chosen + QLatin1Char('\n') + what);
}

QString PidNextPipeLists::title()
{
	return tr("Next pipe", "lists of the next pipe");
}

QString PidNextPipeLists::titleTip()
{
	return PidToolTip::wrapped(
		tr("The lists set what the next pipe drawn and the next symbol placed in this "
		   "project take, for the time of the session. A pipe takes first what its line "
		   "gives it: the lists fill what is left empty.", "lists of the next pipe"));
}

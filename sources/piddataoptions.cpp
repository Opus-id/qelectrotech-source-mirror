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
// SPDX-License-Identifier: GPL-2.0-or-later
#include "piddataoptions.h"

#include "diagram.h"
#include "factory/elementpicturefactory.h"
#include "pidtag.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetinformation.h"
#include "qetpalette.h"
#include "qetproject.h"
#include "undocommand/changeelementinformationcommand.h"
#include "undocommand/changeelementoptionscommand.h"

#include <QCoreApplication>
#include <QGraphicsScene>
#include <QPainter>
#include <QUndoCommand>

#include <algorithm>

namespace
{
		/// The options @p condition speaks of which @p resolved has
	QStringList namedOptions(const QString &condition, const ElementOptions::Choices &resolved)
	{
		QStringList names;
		for (const QString &name : ElementOptions::optionNames(condition)) {
			if (resolved.contains(name)) {
				names << name;
			}
		}
		return names;
	}

		/// "Speed: fixed" for each option @p names of @p element, with the
		/// value it has, by the names of its symbol
	QString optionsText(const Element *element, const QStringList &names)
	{
		const ElementOptions &options = element->elementData().m_options;
		const ElementOptions::Choices resolved = element->resolvedOptions();
		QStringList texts;
		for (const QString &name : names)
		{
			const ElementOptions::Option *option = options.option(name);
			if (!option) {
				continue;
			}
			const QString value = resolved.value(name);
			QString value_name = value;
			for (const ElementOptions::Value &known : option->values) {
				if (known.name == value) {
					value_name = known.names.name(value);
				}
			}
			texts << QCoreApplication::translate("PidDataOptions", "%1: %2", "an option of a symbol and its value").arg(option->names.name(name), value_name);
		}
		return texts.join(QStringLiteral("; "));
	}

		/// See PidDataOptions::addTextCommand()
	class AddTextCommand : public QUndoCommand
	{
		public:
			AddTextCommand(Element *element, const QString &info_name, QUndoCommand *parent) :
				QUndoCommand(parent), m_element(element), m_info_name(info_name) {}

			~AddTextCommand() override
			{
				if (m_text && (!m_element || !m_element->dynamicTextItems().contains(m_text.data()))) {
					delete m_text.data();
				}
			}

			void redo() override
			{
				if (!m_element) {
					return;
				}
				if (!m_text) {
					m_text = m_element->newPidText(m_info_name);
				}
				m_text->setParentItem(m_element.data());
				m_element->addDynamicTextItem(m_text.data());
			}

			void undo() override
			{
				if (!m_element || !m_text) {
					return;
				}
				m_element->removeDynamicTextItem(m_text.data());
				if (m_text->scene()) {
					m_text->scene()->removeItem(m_text.data());
				}
			}

		private:
			QPointer<Element> m_element;
			QString m_info_name;
			QPointer<DynamicElementTextItem> m_text;
	};

		/// Take @p text away from @p element, given back by the undo
		/// (step 10-g-ter: the text of an option the others come to hide)
	class RemoveTextCommand : public QUndoCommand
	{
		public:
			RemoveTextCommand(Element *element, DynamicElementTextItem *text, QUndoCommand *parent) :
				QUndoCommand(parent), m_element(element), m_text(text) {}

			~RemoveTextCommand() override
			{
				if (m_text && (!m_element || !m_element->dynamicTextItems().contains(m_text.data()))) {
					delete m_text.data();
				}
			}

			void redo() override
			{
				if (!m_element || !m_text) {
					return;
				}
				m_element->removeDynamicTextItem(m_text.data());
				if (m_text->scene()) {
					m_text->scene()->removeItem(m_text.data());
				}
			}

			void undo() override
			{
				if (!m_element || !m_text) {
					return;
				}
				m_text->setParentItem(m_element.data());
				m_element->addDynamicTextItem(m_text.data());
			}

		private:
			QPointer<Element> m_element;
			QPointer<DynamicElementTextItem> m_text;
	};

		/// The texts of @p element showing the information @p info_name by
		/// themselves, not in a group
	QList<DynamicElementTextItem *> textsShowing(const Element *element, const QString &info_name)
	{
		QList<DynamicElementTextItem *> texts;
		for (DynamicElementTextItem *text : element->dynamicTextItems()) {
			if (text->textFrom() == DynamicElementTextItem::ElementInfo && text->infoName() == info_name) {
				texts << text;
			}
		}
		return texts;
	}

		/// The symbol a right click on @p item is about: the symbol, or the
		/// symbol of a text of its own
	Element *symbolOf(QGraphicsItem *item)
	{
		if (!item) {
			return nullptr;
		}
		if (auto *element = dynamic_cast<Element *>(item)) {
			return element;
		}
		if (auto *text = dynamic_cast<DynamicElementTextItem *>(item)) {
			return text->parentElement();
		}
		return nullptr;
	}
}

QList<PidCodification::DataField> PidDataOptions::fieldsOf(const Element *element)
{
	if (!element || element->elementData().m_pid_family.isEmpty()) {
		return {};
	}
	const Diagram *folio = element->diagram();
	const QETProject *project = folio ? folio->project() : nullptr;
	if (!project) {
		return {};
	}
	return project->pidCodification().dataFieldsOf(element->elementData().m_pid_class);
}

DiagramContext PidDataOptions::followed(const QList<PidCodification::DataField> &fields,
										const ElementOptions::Choices &old_resolved,
										const ElementOptions::Choices &new_resolved,
										const DiagramContext &information)
{
	DiagramContext result = information;
	for (const PidCodification::DataField &field : fields)
	{
		if (field.kind != PidCodification::DataKind::List || field.value_conditions.isEmpty()
			|| !field.isShownWith(new_resolved)) {
			continue;
		}
		const QString key = field.key();
		const QString held = result.value(key).toString();
		const QStringList allowed = field.allowedValues(new_resolved);
		if (!held.isEmpty())
		{
				//Kept when it is still right; one which was wrong already is
				//reported, never changed unasked
			if (field.allows(held, new_resolved) || !field.allows(held, old_resolved)) {
				continue;
			}
			if (allowed.size() == 1) {
				result.addValue(key, allowed.first());
			} else {
				result.remove(key);
			}
		}
			//Filled when the options come to leave it one value: not when
			//they left it that one already and the line was emptied
		else if (allowed.size() == 1 && allowed != field.allowedValues(old_resolved)) {
			result.addValue(key, allowed.first());
		}
	}
	return result;
}

QUndoCommand *PidDataOptions::optionsCommand(Element *element, const ElementOptions::Choices &choices,
											 QUndoCommand *parent)
{
	if (!element) {
		return nullptr;
	}
	const ElementOptions &options = element->elementData().m_options;
		//What was chosen for an option the others now hide is forgotten
		//(step 10-g-ter): shown again, it has its default
	const ElementOptions::Choices new_choices = options.withoutHidden(choices);
	if (new_choices == element->optionChoices()) {
		return nullptr;
	}
	const ElementOptions::Choices old_resolved = options.resolved(element->optionChoices());
	const ElementOptions::Choices new_resolved = options.resolved(new_choices);
	const DiagramContext old_information = element->elementInformations();
	const DiagramContext new_information = followed(fieldsOf(element), old_resolved,
													new_resolved, old_information);
	const bool speed_text = needsSpeedText(element, old_resolved, new_resolved);
	const bool fail_text = needsFailText(element, old_resolved, new_resolved);
		//The text of an option the others come to hide goes with it (step
		//10-g-ter, decision of 05/12/2026): put back where it was by the
		//undo, at its usual place when the option is given again
	QList<DynamicElementTextItem *> gone;
	const QList<QPair<QString, QString>> option_texts{
		{PidCodification::failPositionOption(), QETInformation::PID_FAIL_TEXT},
		{PidCodification::speedOption(), QETInformation::PID_SPEED_TEXT}};
	for (const auto &option_text : option_texts) {
		if (options.isOffered(option_text.first, old_resolved)
				&& !options.isOffered(option_text.first, new_resolved)) {
			gone << textsShowing(element, option_text.second);
		}
	}
	if (new_information == old_information && !speed_text && !fail_text && gone.isEmpty()) {
		return new ChangeElementOptionsCommand(element, new_choices, parent);
	}
	auto *undo = new QUndoCommand(parent);
	auto *change = new ChangeElementOptionsCommand(element, new_choices, undo);
	undo->setText(change->text());
	if (new_information != old_information) {
		new ChangeElementInformationCommand(element, old_information, new_information, undo);
	}
		//After the options: the text is made with the motor it speaks of
	if (speed_text) {
		addTextCommand(element, QETInformation::PID_SPEED_TEXT, undo);
	}
		//and the fail position, right of the arrow it speaks of (step 10-f-2)
	if (fail_text) {
		addTextCommand(element, QETInformation::PID_FAIL_TEXT, undo);
	}
	for (DynamicElementTextItem *text : std::as_const(gone)) {
		new RemoveTextCommand(element, text, undo);
	}
	return undo;
}

QString PidDataOptions::choiceEffect(const Element *element, const QString &option, const QString &value)
{
	if (!element) {
		return QString();
	}
	const ElementOptions &options = element->elementData().m_options;
	const ElementOptions::Option *offered = options.option(option);
	const ElementOptions::Choices old_resolved = element->resolvedOptions();
	if (!offered || !offered->hasValue(value) || old_resolved.value(option) == value) {
		return QString();
	}
	ElementOptions::Choices choices = element->optionChoices();
	if (value == offered->default_value) {
		choices.remove(option);
	} else {
		choices.insert(option, value);
	}
	const ElementOptions::Choices new_resolved = options.resolved(choices);
	const QList<PidCodification::DataField> fields = fieldsOf(element);
	const DiagramContext old_information = element->elementInformations();
	const DiagramContext new_information = followed(fields, old_resolved, new_resolved, old_information);
	QStringList effects;
	for (const PidCodification::DataField &field : fields)
	{
		const QString old_value = old_information.value(field.key()).toString();
		const QString new_value = new_information.value(field.key()).toString();
		const bool shown_before = field.isShownWith(old_resolved);
		const bool shown_after = field.isShownWith(new_resolved);
		if (old_value != new_value)
		{
			effects << (new_value.isEmpty()
						? QCoreApplication::translate("PidDataOptions", "empties %1",
													  "what a choice of an option does: a datum of the symbol")
						  .arg(field.title())
						: QCoreApplication::translate("PidDataOptions", "sets %1 to \"%2\"",
													  "what a choice of an option does: a datum of the symbol, its value")
						  .arg(field.title(), PidCodification::dataValueName(field, new_value)));
		}
		else if (!shown_before && shown_after) {
			effects << QCoreApplication::translate("PidDataOptions", "adds %1",
												   "what a choice of an option does: a datum of the symbol")
					   .arg(field.title());
		}
		else if (shown_before && !shown_after) {
			effects << QCoreApplication::translate("PidDataOptions", "hides %1",
												   "what a choice of an option does: a datum of the symbol")
					   .arg(field.title());
		}
	}
	if (effects.isEmpty()) {
		return QString();
	}
	return QCoreApplication::translate("PidDataOptions", "This choice: %1.",
									   "what a choice of an option does to the data of the symbol")
			.arg(effects.join(QCoreApplication::translate("PidDataOptions", "; ",
														  "between two things a choice of an option does")));
}

QUndoCommand *PidDataOptions::addTextCommand(Element *element, const QString &info_name, QUndoCommand *parent)
{
	return new AddTextCommand(element, info_name, parent);
}

bool PidDataOptions::needsStandbyText(const Element *element, const DiagramContext &old_information,
									  const DiagramContext &new_information)
{
	const QString key = PidCodification::standbyKey();
	return element
			&& new_information.value(key).toString() == PidCodification::standbySpare()
			&& old_information.value(key).toString() != PidCodification::standbySpare()
			&& !element->showsInformationText(QETInformation::PID_STANDBY_TEXT);
}

bool PidDataOptions::needsSafetyText(const Element *element, const DiagramContext &old_information,
									 const DiagramContext &new_information)
{
	const QString key = QETInformation::PID_SET_PRESSURE;
	return element
			&& !new_information.value(key).toString().isEmpty()
			&& old_information.value(key).toString().isEmpty()
			&& !element->showsInformationText(QETInformation::PID_SAFETY_TEXT);
}

bool PidDataOptions::needsSlopeText(const Element *element, const DiagramContext &old_information,
									const DiagramContext &new_information)
{
	const QString key = QETInformation::PID_SLOPE;
	return element
			&& !new_information.value(key).toString().isEmpty()
			&& old_information.value(key).toString().isEmpty()
			&& !element->showsInformationText(key);
}

bool PidDataOptions::needsSpeedText(const Element *element, const ElementOptions::Choices &old_resolved,
									const ElementOptions::Choices &new_resolved)
{
	const QString option = PidCodification::speedOption();
	return element && !element->elementData().m_pid_family.isEmpty()
			&& new_resolved.value(option) == PidCodification::twoSpeeds()
			&& old_resolved.value(option) != PidCodification::twoSpeeds()
			&& !element->showsInformationText(QETInformation::PID_SPEED_TEXT);
}

void PidDataOptions::takeSpeedText(Element *element)
{
	if (!needsSpeedText(element, ElementOptions::Choices(), element ? element->resolvedOptions()
																	 : ElementOptions::Choices())) {
		return;
	}
	DynamicElementTextItem *text = element->newPidText(QETInformation::PID_SPEED_TEXT);
	element->addDynamicTextItem(text);
}

bool PidDataOptions::needsFailText(const Element *element, const ElementOptions::Choices &old_resolved,
								   const ElementOptions::Choices &new_resolved)
{
	if (!element || element->pidFamily() != PidTag::valveFamily()
		|| element->elementData().m_pid_class == PidTag::safetyValveKey()) {
		return false;
	}
	auto has_position = [](const ElementOptions::Choices &resolved) {
		return PidTag::isControlled(resolved.value(QStringLiteral("command")))
				&& PidCodification::failPositions().contains(
					resolved.value(PidCodification::failPositionOption()));
	};
	return has_position(new_resolved) && !has_position(old_resolved)
			&& !element->showsInformationText(QETInformation::PID_FAIL_TEXT);
}

void PidDataOptions::takeFailText(Element *element)
{
	if (!needsFailText(element, ElementOptions::Choices(), element ? element->resolvedOptions()
																	: ElementOptions::Choices())) {
		return;
	}
	element->addDynamicTextItem(element->newPidText(QETInformation::PID_FAIL_TEXT));
}

void PidDataOptions::takeData(Element *element, const PidCodification &codification)
{
	if (!element || element->elementData().m_pid_family.isEmpty()) {
		return;
	}
	const ElementOptions::Choices resolved = element->resolvedOptions();
	DiagramContext information = element->elementInformations();
	bool changed = false;
	for (const PidCodification::DataField &field : codification.dataFieldsOf(element->elementData().m_pid_class))
	{
		if (field.kind != PidCodification::DataKind::List || field.value_conditions.isEmpty()
			|| !field.isShownWith(resolved) || !information.value(field.key()).toString().isEmpty()) {
			continue;
		}
		const QStringList allowed = field.allowedValues(resolved);
		if (allowed.size() == 1) {
			information.addValue(field.key(), allowed.first());
			changed = true;
		}
	}
	if (changed) {
		element->setElementInformations(information);
	}
}

QList<PidDataOptions::Fault> PidDataOptions::faults(const Element *element)
{
	QList<Fault> found;
	const QList<PidCodification::DataField> fields = fieldsOf(element);
	if (fields.isEmpty()) {
		return found;
	}
	const ElementOptions::Choices resolved = element->resolvedOptions();
	const DiagramContext information = element->elementInformations();
	for (const PidCodification::DataField &field : fields)
	{
		const QString held = information.value(field.key()).toString();
		if (held.isEmpty()) {
			continue;
		}
		Fault fault;
		fault.field = field;
		fault.value = held;
		if (!field.isShownWith(resolved)) {
			fault.kind = Fault::Datum;
			fault.options = namedOptions(field.condition, resolved);
		} else if (field.kind == PidCodification::DataKind::List && !field.allows(held, resolved)) {
			fault.kind = Fault::Value;
			fault.options = namedOptions(field.value_conditions.value(held), resolved);
		} else {
			continue;
		}
		found << fault;
	}
	return found;
}

QStringList PidDataOptions::warnings(const Element *element)
{
	QStringList lines;
	for (const Fault &fault : faults(element)) {
		lines << warning(element, fault);
	}
	return lines;
}

QString PidDataOptions::warning(const Element *element, const Fault &fault)
{
	const QString options = optionsText(element, fault.options);
	if (fault.kind == Fault::Value) {
		return QCoreApplication::translate("PidDataOptions",
										   "%1 \"%2\" does not go with the options of the symbol (%3).",
										   "a datum of a symbol, its value, the options in cause")
				.arg(fault.field.title(), PidCodification::dataValueName(fault.field, fault.value), options);
	}
	return QCoreApplication::translate("PidDataOptions",
									   "%1 is filled, but the symbol has no such datum with its options (%2).",
									   "a datum of a symbol, the options in cause")
			.arg(fault.field.title(), options);
}

QRectF PidDataOptions::veilRect(const Element *element)
{
	const QList<Fault> found = faults(element);
	if (found.isEmpty()) {
		return QRectF();
	}
		//Every option the datum speaks of, not only the one at fault: a
		//pump at fixed speed draws nothing of its speed, but its motor
	const ElementOptions::Choices resolved = element->resolvedOptions();
	QStringList options;
	for (const Fault &fault : found)
	{
		QStringList conditions = fault.field.value_conditions.values();
		conditions << fault.field.condition;
		for (const QString &condition : std::as_const(conditions)) {
			for (const QString &name : namedOptions(condition, resolved)) {
				if (!options.contains(name)) {
					options << name;
				}
			}
		}
	}
	const QRectF parts = options.isEmpty()
			? QRectF()
			: ElementPictureFactory::instance()->optionPartsRect(element->location(),
																 element->optionChoices(), options);
	return parts.isEmpty() ? element->drawingRect() : parts;
}

void PidDataOptions::drawVeil(const Element *element, QPainter *painter)
{
	const Diagram *folio = element ? element->diagram() : nullptr;
	if (!folio || !folio->drawWarnings()) {
		return;
	}
	const QRectF rect = veilRect(element);
	if (rect.isEmpty()) {
		return;
	}
	QColor veil_colour = QET::Palette::signalColor();
	veil_colour.setAlpha(80);
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);
	painter->setPen(Qt::NoPen);
	painter->setBrush(veil_colour);
	painter->drawRect(rect.adjusted(-2, -2, 2, 2));
	painter->restore();
}

QList<PidDataOptions::Proposal> PidDataOptions::proposals(QGraphicsItem *item)
{
	QList<Proposal> found;
	Element *element = symbolOf(item);
	const QList<Fault> wrong = faults(element);
	if (wrong.isEmpty()) {
		return found;
	}
	const ElementOptions &options = element->elementData().m_options;
	const ElementOptions::Choices resolved = element->resolvedOptions();
	for (const Fault &fault : wrong)
	{
			//The values the options allow
		if (fault.kind == Fault::Value) {
			for (const QString &value : fault.field.allowedValues(resolved))
			{
				Proposal proposal;
				proposal.kind = Proposal::SetValue;
				proposal.element = element;
				proposal.key = fault.field.key();
				proposal.value = value;
				proposal.text = QCoreApplication::translate("PidDataOptions", "Set %1 to %2",
															"context menu action: a datum of a symbol, a value")
								.arg(fault.field.title(), PidCodification::dataValueName(fault.field, value));
				found << proposal;
			}
		}
			//A value of one option which makes it right
		for (const QString &name : fault.options)
		{
			const ElementOptions::Option *option = options.option(name);
			if (!option) {
				continue;
			}
			for (const ElementOptions::Value &value : option->values)
			{
				if (value.name == resolved.value(name)) {
					continue;
				}
				ElementOptions::Choices choices = element->optionChoices();
				if (value.name == option->default_value) {
					choices.remove(name);
				} else {
					choices.insert(name, value.name);
				}
				const ElementOptions::Choices then = options.resolved(choices);
				const bool right = fault.kind == Fault::Value
						? fault.field.allows(fault.value, then)
						: fault.field.isShownWith(then);
				if (!right || !ChangeElementOptionsCommand::refusal(element, choices).isEmpty()) {
					continue;
				}
				Proposal proposal;
				proposal.kind = Proposal::SetOption;
				proposal.element = element;
				proposal.choices = choices;
				proposal.text = QCoreApplication::translate("HiddenTerminalCorrections", "Set %1 to %2",
															"context menu action: an option of a symbol, a value")
								.arg(option->names.name(option->name), value.names.name(value.name));
				const bool known = std::any_of(found.cbegin(), found.cend(), [&proposal](const Proposal &other) {
					return other.kind == Proposal::SetOption && other.choices == proposal.choices;
				});
				if (!known) {
					found << proposal;
				}
			}
		}
			//A datum the options do not have: emptied
		if (fault.kind == Fault::Datum)
		{
			Proposal proposal;
			proposal.kind = Proposal::SetValue;
			proposal.element = element;
			proposal.key = fault.field.key();
			proposal.text = QCoreApplication::translate("PidDataOptions", "Empty %1",
														"context menu action: a datum of a symbol")
							.arg(fault.field.title());
			found << proposal;
		}
	}
	return found;
}

QUndoCommand *PidDataOptions::apply(const Proposal &proposal)
{
	Element *element = proposal.element.data();
	if (!element) {
		return nullptr;
	}
	if (proposal.kind == Proposal::SetOption)
	{
		QUndoCommand *undo = optionsCommand(element, proposal.choices);
		if (undo) {
			undo->setText(proposal.text);
		}
		return undo;
	}
	const DiagramContext old_information = element->elementInformations();
	DiagramContext new_information = old_information;
	if (proposal.value.isEmpty()) {
		new_information.remove(proposal.key);
	} else {
		new_information.addValue(proposal.key, proposal.value);
	}
	if (new_information == old_information) {
		return nullptr;
	}
	auto *undo = new ChangeElementInformationCommand(element, old_information, new_information);
	undo->setText(proposal.text);
	return undo;
}

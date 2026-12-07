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
#include "pidtag.h"

#include "ElementsCollection/elementslocation.h"
#include "dataBase/projectdatabase.h"
#include "diagram.h"
#include "diagramcontext.h"
#include "pidcodification.h"
#include "pidprocessconnection.h"
#include "qet.h"
#include "qetgraphicsitem/conductor.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/terminal.h"
#include "qetgraphicsitem/elementtextitemgroup.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "undocommand/changeelementinformationcommand.h"

#include <QCoreApplication>
#include <QDomElement>
#include <QHash>
#include <QPair>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace {

	/// A tag held in a project; element is null on a folio not built
struct Held
{
	const Element *element = nullptr;
	QString unit;
	QString id;
	QString train;
	QString order;
	QString family;
	QString label;   ///< as written, trimmed
};

	/// A number as its value ("05" is "5"), any other text trimmed
QString normalized(const QString &text)
{
	bool number = false;
	const int value = text.trimmed().toInt(&number);
	return number ? QString::number(value) : text.trimmed();
}

	/// What numbers a tag: its unit, identifier and train; no train is
	/// train 0, as a tag numbered before the train was required has it; a
	/// train of letters whatever their case ("a" is "A", step 10-g-bis)
QString keyOf(const QString &unit, const QString &id, const QString &train)
{
	const QString train_number = normalized(train).toUpper();
	return unit.trimmed() + QChar(0x1f) + id.trimmed() + QChar(0x1f)
			+ (train_number.isEmpty() ? QStringLiteral("0") : train_number);
}

	/// What counts the orders of a tag of @p family in @p project: as
	/// keyOf(), but an instrument counts by loop (ANSI/ISA-5.1, A.6): with
	/// all the instruments of its unit and train in series, with those of
	/// its measured variable, its first letter, in parallel
QString counterOf(const QETProject *project, const QString &unit, const QString &id,
				  const QString &train, const QString &family)
{
	if (family != PidTag::instrumentFamily() || !project) {
		return keyOf(unit, id, train);
	}
		//No identifier begins with this character: no other tag shares the key
	QString loop(QChar(0x1e));
	if (project->pidCodification().parallel_numbering) {
		loop += id.trimmed().left(1).toUpper();
	}
	return keyOf(unit, loop, train);
}

	/// What two tags share when they are the same (PidTag::sameTagKey()):
	/// their fields (keyOf() and the order as its value) and their text, so
	/// that two families whose models write them differently never clash
QString sameTag(const QString &unit, const QString &id, const QString &train,
				const QString &order, const QString &label)
{
	return keyOf(unit, id, train) + QChar(0x1f) + normalized(order)
			+ QChar(0x1f) + label.trimmed();
}

	/// The train a numbered tag of @p model is written with in @p project:
	/// 0 for none when PidTag::zeroForNoTrain() (ElementTagWidget::edited())
QString trainWritten(const QETProject *project, const QString &model, const QString &train)
{
	const bool zero = project ? PidTag::zeroForNoTrain(model, project->pidCodification())
							  : PidTag::zeroForNoTrain(model, PidCodification());
	return train.trimmed().isEmpty() && zero ? QStringLiteral("0") : train;
}

	/// A P&ID symbol of a project (symbolsOf()); element is null on a
	/// folio not built
struct Symbol
{
	const Element *element = nullptr;
	QUuid uuid;
	QUuid folio;
	DiagramContext information;
	QString prefix;   ///< the identifier its symbol gives
	QString family;
	bool report = false;
	QString pid_class;   ///< ElementData::m_pid_class
};

	/// The P&ID symbols (a family) of @p project, folios not built included,
	/// as the database has them; those whose information @p wanted refuses
	/// are left out before anything more is read
QList<Symbol> symbolsOf(QETProject *project, bool (*wanted)(const DiagramContext &))
{
	QList<Symbol> list;
	if (!project) {
		return list;
	}
	QList<QUuid> unbuilt;
		//folios(), not diagrams(), which would build them all
	const QList<Diagram *> folios = project->folios();
	for (Diagram *folio : folios)
	{
		if (!folio->isLoaded()) {
			unbuilt << folio->uuid();
			continue;
		}
		const QList<QGraphicsItem *> items = folio->items();
		for (QGraphicsItem *item : items)
		{
			const auto *element = qgraphicsitem_cast<Element *>(item);
			if (!element || element->pidFamily().isEmpty()) continue;
			const DiagramContext &information = element->elementInformations();
			if (!wanted(information)) continue;
			list << Symbol{element, element->uuid(), folio->uuid(), information,
						   element->getPrefix(), element->pidFamily(),
						   bool(element->linkType() & Element::AllReport),
						   element->elementData().m_pid_class};
		}
	}
	if (unbuilt.isEmpty()) {
		return list;
	}

		//A folio not built: its symbols as the database has them, the
		//identifier being the prefix the placed symbol was saved with
	projectDataBase *base = project->dataBase();
	if (!base) {
		return list;
	}
	const QList<projectDataBase::FolioSymbol> symbols = base->symbolsOnFolios(unbuilt);
		//The family and the class of a symbol, read once by definition
	QHash<QString, QPair<QString, QString>> families;
	for (const projectDataBase::FolioSymbol &symbol : symbols)
	{
		const DiagramContext information = base->elementInformation(symbol.uuid);
		if (!wanted(information)) continue;
		auto kind = families.constFind(symbol.location);
		if (kind == families.constEnd()) {
			const QDomElement definition = ElementsLocation(symbol.location, project).xml();
			kind = families.insert(symbol.location,
								   qMakePair(definition.attribute(QStringLiteral("pid_family")),
											 definition.attribute(QStringLiteral("pid_class"))));
		}
		const QString *family = &kind->first;
		if (family->isEmpty()) continue;
		QString id;
		const QList<projectDataBase::ProjectSetting> values = base->elementValueRows(symbol.uuid);
		for (const projectDataBase::ProjectSetting &value : values) {
			if (value.name == QLatin1String("prefix")) id = value.value;
		}
		list << Symbol{nullptr, symbol.uuid, symbol.folio, information, id, *family,
					   bool(ElementData::typeFromString(symbol.kind) & ElementData::AllReport),
					   kind->second};
	}
	return list;
}

	/// Every tag of @p project, folios not built included: those of the P&ID
	/// symbols only (a family), as the unit is the plant, which any
	/// electrical symbol may hold too
QList<Held> heldTags(QETProject *project)
{
	QList<Held> list;
	for (const Symbol &symbol : symbolsOf(project, &PidTag::hasFields))
	{
		const DiagramContext &information = symbol.information;
		list << Held{symbol.element,
					 information.value(PidTag::unitKey()).toString(),
					 PidTag::identifier(information, symbol.prefix),
					 information.value(PidTag::trainKey()).toString(),
					 information.value(PidTag::orderKey()).toString(),
					 symbol.family,
					 information.value(QETInformation::ELMT_LABEL).toString().trimmed()};
	}
	return list;
}

	/// What the numbered tags of @p held are, but @p besides (sameTag()):
	/// an order whose tag is one of them is taken, whatever its counter
QSet<QString> takenTags(const QList<Held> &held, const QSet<const Element *> &besides)
{
	QSet<QString> taken;
	for (const Held &tag : held) {
		if (tag.element && besides.contains(tag.element)) continue;
		if (tag.order.trimmed().isEmpty()) continue;
		taken.insert(sameTag(tag.unit, tag.id, tag.train, tag.order, tag.label));
	}
	return taken;
}

	/// A field of a tag, or a label: what a symbol may be tagged with
bool tagOrLabel(const DiagramContext &information)
{
	return PidTag::hasFields(information)
			|| !information.value(QETInformation::ELMT_LABEL).toString().trimmed().isEmpty();
}

	/// Give @p element @p information, its texts staying where they are
void setInformation(Element *element, const DiagramContext &information)
{
	for (DynamicElementTextItem *text : element->dynamicTextItems())
		text->m_block_alignment = true;
	for (ElementTextItemGroup *group : element->textGroups())
		group->blockAlignmentUpdate(true);
	element->setElementInformations(information);
	for (DynamicElementTextItem *text : element->dynamicTextItems())
		text->m_block_alignment = false;
	for (ElementTextItemGroup *group : element->textGroups())
		group->blockAlignmentUpdate(false);
}

}

QString PidTag::unitKey()  { return QETInformation::ELMT_PLANT; }
QString PidTag::trainKey() { return QStringLiteral("pid_train"); }
QString PidTag::orderKey() { return QStringLiteral("pid_order"); }
QString PidTag::lettersKey() { return QStringLiteral("pid_letters"); }
QString PidTag::loopLettersKey() { return QStringLiteral("pid_loop_letters"); }
QString PidTag::componentKey() { return QStringLiteral("pid_component"); }
QString PidTag::instrumentFamily() { return QStringLiteral("instrument"); }
QString PidTag::valveFamily() { return QStringLiteral("valve"); }
QString PidTag::manualValveKey() { return QStringLiteral("manual_valve"); }
QString PidTag::controlledValveKey() { return QStringLiteral("controlled_valve"); }
QString PidTag::safetyValveKey() { return QStringLiteral("safety_valve"); }

bool PidTag::isControlled(const QString &command)
{
		//By hand under a valve box too (step 10-g: it was taken for a
		//controlled valve)
	static const QStringList unpowered{QString(), QStringLiteral("none"), QStringLiteral("manual"),
									   QStringLiteral("key_box"), QStringLiteral("float"),
									   QStringLiteral("counterweight")};
	return !unpowered.contains(command.trimmed());
}

QString PidTag::modelKey(const QString &family, const QString &pid_class, const QString &command)
{
	if (family != valveFamily()) {
		return family;
	}
	if (pid_class == QLatin1String("safety_valve")) {
		return safetyValveKey();
	}
	return isControlled(command) ? controlledValveKey() : manualValveKey();
}

QString PidTag::modelOf(const QMap<QString, QString> &models, const QString &family,
						const QString &pid_class, const QString &command)
{
	const QString own = models.value(modelKey(family, pid_class, command));
	return own.trimmed().isEmpty() ? models.value(family) : own;
}

bool PidTag::hasModel(const QMap<QString, QString> &models, const QString &family)
{
	if (!models.value(family).trimmed().isEmpty()) {
		return true;
	}
	if (family != valveFamily()) {
		return false;
	}
	for (const QString &key : {manualValveKey(), controlledValveKey(), safetyValveKey()}) {
		if (!models.value(key).trimmed().isEmpty()) {
			return true;
		}
	}
	return false;
}

QString PidTag::identifier(const DiagramContext &information, const QString &prefix)
{
	const QString letters = information.value(lettersKey()).toString().trimmed();
	if (!letters.isEmpty()) {
		return letters;
	}
	const QString loop = information.value(loopLettersKey()).toString().trimmed();
	return loop.isEmpty() ? prefix : loop;
}

QString PidTag::identifier(const Element *element)
{
	return element ? identifier(element->elementInformations(), element->getPrefix()) : QString();
}

bool PidTag::showsTrain(const QString &model)
{
	static const QRegularExpression train(QStringLiteral("\\{train(?::[^{}]*)?\\}"));
	return model.contains(train);
}

bool PidTag::zeroForNoTrain(const QString &model, const PidCodification &codification)
{
		//{train:-} writes nothing without a train: no 0 for it
	static const QRegularExpression train(QStringLiteral("\\{train(?::\\d{1,2})?\\}"));
	return !codification.train_letters && model.contains(train);
}

bool PidTag::zeroForNoTrain(const Element *element)
{
	if (!element) {
		return false;
	}
	const Diagram *folio = element->diagram();
	const QETProject *project = folio ? folio->project() : nullptr;
	return project ? zeroForNoTrain(element->pidTagModel(), project->pidCodification())
				   : zeroForNoTrain(element->pidTagModel(), PidCodification());
}

QString PidTag::trainText(const QString &train, const PidCodification &codification)
{
	if (!codification.train_letters) {
		return train;
	}
	const QString text = train.trimmed().toUpper();
	return normalized(text) == QLatin1String("0") ? QString() : text;
}

QString PidTag::trainText(const QString &train, const Element *element)
{
	const Diagram *folio = element ? element->diagram() : nullptr;
	const QETProject *project = folio ? folio->project() : nullptr;
	return project ? trainText(train, project->pidCodification()) : train;
}

bool PidTag::showsUnit(const QString &model)
{
	static const QRegularExpression unit(QStringLiteral("\\{unit(?::[^{}]*)?\\}"));
	return model.contains(unit);
}

QString PidTag::neighbourUnit(const Element *element, const Element **neighbour)
{
	if (neighbour) {
		*neighbour = nullptr;
	}
	if (!element) {
		return QString();
	}
	const Diagram *folio = element->diagram();
	const bool bubble = element->pidFamily() == instrumentFamily();
	auto unitOf = [](const Element *symbol) {
		return symbol->elementInformations().value(unitKey()).toString().trimmed();
	};
		//A symbol reached, and whether the walk goes on by all its nozzles
		//(the element, the symbol a process connection reaches) or by those
		//a line runs through only
	struct Step {
		const Element *symbol;
		bool all;
	};
	QList<const Element *> seen {element};
	QList<Step> layer {{element, true}};
	while (!layer.isEmpty())
	{
		QList<Step> next;
		for (const Step &step : std::as_const(layer))
		{
			const QStringList run = step.symbol->pipeRun();
			for (Terminal *terminal : step.symbol->terminals())
			{
				const bool pipe = terminal->medium() == TerminalData::Pipe;
				const bool process = !pipe && bubble && step.symbol == element
						&& terminal->medium() == TerminalData::Signal;
				if ((!pipe && !process) || (pipe && !step.all && !run.contains(terminal->baseName()))) {
					continue;
				}
					//A symbol placed against this nozzle, no pipe between
					//them: as near as one beyond a pipe
				if (pipe) {
					const Terminal *against = terminal->contactNozzle();
					const Element *reached = against ? against->parentElement() : nullptr;
					if (reached && !seen.contains(reached) && reached->diagram() == folio) {
						seen << reached;
						next << Step {reached, false};
					}
				}
				for (Conductor *line : terminal->conductors())
				{
					Terminal *other = line->terminal1 == terminal ? line->terminal2 : line->terminal1;
					if (!other) {
						continue;
					}
						//Along a pipe; from a bubble, its process connections:
						//a signal line to a nozzle, or to the signal terminal of
						//the closure (blind flange) a free end took, which
						//holds the line
					if (pipe ? line->medium() != TerminalData::Pipe
							 : other->medium() != TerminalData::Pipe
							   && !PidProcessConnection::isClosureSignal(other)) {
						continue;
					}
					const Element *reached = other->parentElement();
					if (!reached || seen.contains(reached) || reached->diagram() != folio) {
						continue;
					}
					seen << reached;
					next << Step {reached, process};
				}
			}
		}
			//The nearest: the first of the nearest ones
		for (const Step &step : std::as_const(next)) {
			const QString unit = unitOf(step.symbol);
			if (!unit.isEmpty()) {
				if (neighbour) {
					*neighbour = step.symbol;
				}
				return unit;
			}
		}
			//On through the symbols a line runs through only: the walk stops
			//at equipment
		layer.clear();
		for (const Step &step : std::as_const(next)) {
			if (step.all || !step.symbol->pipeRun().isEmpty()) {
				layer << step;
			}
		}
	}
	return QString();
}

bool PidTag::hasFields(const DiagramContext &information)
{
	for (const QString &key : {unitKey(), trainKey(), orderKey(), lettersKey(), loopLettersKey(), componentKey()}) {
		if (!information.value(key).toString().trimmed().isEmpty()) {
			return true;
		}
	}
	return false;
}

QString PidTag::label(const QString &model,
					  const QString &unit,
					  const QString &id,
					  const QString &train,
					  const QString &order,
					  const QHash<QString, QString> &more)
{
		//After the colon: a width (two digits at most), else a text written
		//before the field when it is filled (step 10-g-bis)
	static const QRegularExpression field(
			QStringLiteral("\\{(unit|id|train|order|component|dn)(?::(\\d{1,2})|:([^{}]*))?\\}"));
	static const QRegularExpression spaces(QStringLiteral(" {2,}"));
	static const QRegularExpression order_field(QStringLiteral("\\{order(?::[^{}]*)?\\}"));

		//Not numbered yet: no tag, rather than a part of one
	if (order.trimmed().isEmpty() && model.contains(order_field)) {
		return QString();
	}

	QString result;
	int from = 0;
	auto it = field.globalMatch(model);
	while (it.hasNext())
	{
		const QRegularExpressionMatch match = it.next();
		result += model.mid(from, match.capturedStart() - from);
		from = match.capturedEnd();
		const QString name = match.captured(1);
		QString value = name == QLatin1String("unit")  ? unit.trimmed()
					  : name == QLatin1String("id")    ? id.trimmed()
					  : name == QLatin1String("train") ? train.trimmed()
					  : name == QLatin1String("order") ? order.trimmed()
					  : more.value(name).trimmed();
		bool number = false;
		const int digits = value.toInt(&number);
			//A train of 0 is none (keyOf()): {train:-} writes nothing for it
		if (name == QLatin1String("train") && number && digits == 0 && match.hasCaptured(3)) {
			value.clear();
		}
		if (number && !match.captured(2).isEmpty()) {
			value = value.rightJustified(match.captured(2).toInt(), QLatin1Char('0'));
		}
		if (!value.isEmpty()) {
			result += match.captured(3);
		}
		result += value;
	}
	result += model.mid(from);

	QStringList lines = result.split(QStringLiteral("\\n"));
	for (QString &line : lines) {
		line = line.replace(spaces, QStringLiteral(" ")).trimmed();
	}
	return lines.join(QLatin1Char('\n'));
}

bool PidTag::showsValveFields(const QString &model)
{
	static const QRegularExpression fields(QStringLiteral("\\{(component|dn)(?::[^{}]*)?\\}"));
	return model.contains(fields);
}

bool PidTag::showsOrder(const QString &model)
{
	static const QRegularExpression order(QStringLiteral("\\{order(?::[^{}]*)?\\}"));
	return model.contains(order);
}

QString PidTag::labelWithoutIdentifier(const QString &model,
									   const QString &unit,
									   const QString &train,
									   const QString &order)
{
	static const QRegularExpression id(QStringLiteral("\\{id(?::[^{}]*)?\\}"));
	static const QRegularExpression ends(QStringLiteral("^[-._/ ]+|[-._/ ]+$"));
	QString without = model;
	without.remove(id);
	QStringList lines = label(without, unit, QString(), train, order).split(QLatin1Char('\n'));
	for (QString &line : lines) {
		line.remove(ends);
	}
	lines.removeAll(QString());
	return lines.join(QLatin1Char(' '));
}

int PidTag::nextOrder(QETProject *project,
					  const QString &unit,
					  const QString &id,
					  const QString &train,
					  const Element *besides,
					  const QString &family)
{
	const QString key = counterOf(project, unit, id, train, family);
	const QList<Held> held_tags = heldTags(project);
	int highest = 0;
	for (const Held &held : held_tags)
	{
		if (besides && held.element == besides) continue;
		if (counterOf(project, held.unit, held.id, held.train, held.family) != key) continue;
		bool number = false;
		const int order = held.order.trimmed().toInt(&number);
		if (number && order > highest) highest = order;
	}
	int next = highest + 1;

		//An order whose tag another family holds, counted apart (a pump PC
		//and a controller PC whose models write them alike), is skipped
		//The model of the element numbered, which may be that of its kind
		//of valve (step 10-f)
	const QString model = besides && besides->pidFamily() == family && !besides->pidTagModel().isEmpty()
			? besides->pidTagModel()
			: project ? project->pidCodification().tag_models.value(family) : QString();
	if (model.isEmpty()) {
		return next;
	}
	const QSet<QString> taken = takenTags(held_tags, {besides});
		//Written with its train as a tag writes it (trainText()), and with 0
		//for none when the model shows it (ElementTagWidget::fillOrder() gives it)
	static const PidCodification none;
	const PidCodification &codification = project ? project->pidCodification() : none;
	const QString written_train = trainText(trainWritten(project, model, train), codification);
	const QString own_train = trainText(train, codification);
	auto takenOrder = [&](int order) {
		const QString text = QString::number(order);
		return taken.contains(sameTag(unit, id, train, text, label(model, unit, id, written_train, text)))
				|| taken.contains(sameTag(unit, id, train, text, label(model, unit, id, own_train, text)));
	};
	while (takenOrder(next)) {
		++next;
	}
	return next;
}

namespace {

	/// The elements of @p elements which have a model of tag (and a field,
	/// when @p with_fields), folio by folio, then from left to right and from
	/// top to bottom
QList<Element *> sortedTagged(QETProject *project, const QList<Element *> &elements,
							  bool with_fields)
{
	QList<Element *> tagged;
	for (Element *element : elements) {
		if (element && !element->pidTagModel().isEmpty()
				&& (!with_fields || PidTag::hasFields(element->elementInformations()))) {
			tagged << element;
		}
	}
	const QList<Diagram *> folios = project->folios();
	std::stable_sort(tagged.begin(), tagged.end(), [&folios](Element *a, Element *b) {
		const int folio_a = folios.indexOf(a->diagram());
		const int folio_b = folios.indexOf(b->diagram());
		if (folio_a != folio_b) return folio_a < folio_b;
		if (!qFuzzyCompare(a->pos().x() + 1, b->pos().x() + 1)) return a->pos().x() < b->pos().x();
		return a->pos().y() < b->pos().y();
	});
	return tagged;
}

	/// The new orders of @p tagged (sortedTagged()), by @p how, whose
	/// clashes are counted against the elements of @p project out of @p numbered
QHash<Element *, QString> ordersOf(QETProject *project, const QList<Element *> &tagged,
								   const QList<Element *> &numbered, PidTag::Numbering how)
{
	using PidTag::Numbering;
	const bool fresh = how == Numbering::Fresh;

		//A tag is held by its fields and its text (sameTag()), whatever its
		//family; its order is counted with others for an instrument numbered
		//by loop (counterOf()): PT 105 and PIC 105 do not clash, yet the next
		//is 106
	const QSet<const Element *> numbered_set(numbered.cbegin(), numbered.cend());
	const QList<Held> held_tags = heldTags(project);
	QSet<QString> held = takenTags(held_tags, numbered_set);
	QHash<QString, int> highest;          //highest numeric order, by counter
	auto count = [&highest](const QString &counter, const QString &order) {
		bool number = false;
		const int value = order.trimmed().toInt(&number);
		if (number && value > highest.value(counter)) highest.insert(counter, value);
	};
	for (const Held &tag : held_tags) {
		if (tag.element && numbered_set.contains(tag.element)) continue;
		count(counterOf(project, tag.unit, tag.id, tag.train, tag.family), tag.order);
	}
	auto keysOf = [project](const Element *element, QString *counter) {
		const DiagramContext &information = element->elementInformations();
		const QString unit = information.value(PidTag::unitKey()).toString();
		const QString id = PidTag::identifier(element);
		const QString train = information.value(PidTag::trainKey()).toString();
		*counter = counterOf(project, unit, id, train, element->pidFamily());
		return keyOf(unit, id, train);
	};
		//The tags @p element has with @p order, its label as the model writes
		//it then (the one it holds may have been erased on copy): with its
		//train, and with 0 for none when the model shows it, as "Number" and
		//"Give the next number" write it (no train is train 0, keyOf())
	auto tagsOf = [project](const Element *element, const QString &order) {
		DiagramContext information = element->elementInformations();
		information.addValue(PidTag::orderKey(), order);
		const QString unit = information.value(PidTag::unitKey()).toString();
		const QString id = PidTag::identifier(element);
		const QString train = information.value(PidTag::trainKey()).toString();
		QSet<QString> tags{sameTag(unit, id, train, order,
								   element->withPidLabel(information).value(QETInformation::ELMT_LABEL).toString())};
		const QString written = trainWritten(project, element->pidTagModel(), train);
		if (written != train) {
			information.addValue(PidTag::trainKey(), written);
			tags.insert(sameTag(unit, id, train, order,
								element->withPidLabel(information).value(QETInformation::ELMT_LABEL).toString()));
		}
		return tags;
	};
	auto taken = [&held, &tagsOf](const Element *element, const QString &order) {
		return held.intersects(tagsOf(element, order));
	};
	auto hold = [&held, &count, &tagsOf](const Element *element, const QString &counter, const QString &order) {
		held.unite(tagsOf(element, order));
		count(counter, order);
	};

		//The elements that keep their order come first, so that a new
		//number goes past theirs
	QList<Element *> clashing;
	for (Element *element : tagged)
	{
			//A new device, or all numbered again: the next order, in the
			//order of the sort
		if (fresh || how == Numbering::All) {
			clashing << element;
			continue;
		}
		const QString order = element->elementInformations().value(PidTag::orderKey()).toString();
		if (order.trimmed().isEmpty()) {
			if (how == Numbering::Unnumbered) clashing << element;
			continue;
		}
		QString counter;
		keysOf(element, &counter);
		if (how == Numbering::Clashing && taken(element, order)) {
			clashing << element;
		} else {
			hold(element, counter, order);
		}
	}

	QHash<Element *, QString> new_orders;
		//A loop copied whole stays one loop: its instruments which had the
		//same order get the same new one (PT 105, PIC 105 -> PT 106, PIC 106)
	QHash<QString, QString> loops;
	for (Element *element : std::as_const(clashing))
	{
		QString counter;
		const QString key = keysOf(element, &counter);
		const QString old_order = element->elementInformations().value(PidTag::orderKey()).toString();
		const bool by_loop = counter != key && !fresh && !old_order.trimmed().isEmpty();
		const QString loop = counter + QChar(0x1f) + normalized(old_order);
		QString order = by_loop ? loops.value(loop) : QString();
		if (order.isEmpty() || taken(element, order)) {
				//The next of its counter, past an order whose tag another
				//family holds (a pump PC and a controller PC)
			int next = highest.value(counter) + 1;
			while (taken(element, QString::number(next))) {
				++next;
			}
			order = QString::number(next);
		}
		hold(element, counter, order);
		if (by_loop) {
			loops.insert(loop, order);
		}
		new_orders.insert(element, order);
	}
	return new_orders;
}

}

QHash<Element *, QString> PidTag::newOrders(QETProject *project,
											const QList<Element *> &elements,
											Numbering how)
{
	if (!project) {
		return {};
	}
	const bool with_fields = how == Numbering::Clashing || how == Numbering::Fresh;
	return ordersOf(project, sortedTagged(project, elements, with_fields), elements, how);
}

int PidTag::numberPasted(QETProject *project,
						 const QList<Element *> &pasted,
						 bool renumber,
						 bool fresh)
{
	if (!project) {
		return 0;
	}
	const QList<Element *> tagged = sortedTagged(project, pasted, true);
	if (tagged.isEmpty()) {
		return 0;
	}
		//Without renumber, every order is kept: Clashing which never clashes
	QHash<Element *, QString> new_orders;
	if (fresh) {
		new_orders = ordersOf(project, tagged, pasted, Numbering::Fresh);
	} else if (renumber) {
		new_orders = ordersOf(project, tagged, pasted, Numbering::Clashing);
	}

	for (Element *element : std::as_const(tagged))
	{
		DiagramContext information = element->elementInformations();
		if (new_orders.contains(element)) {
			information.addValue(orderKey(), new_orders.value(element));
		}
		information = element->withPidLabel(information);
		if (information == element->elementInformations()) {
			continue;
		}
			//A pasted text stays where it was put; the text of a new device
			//still has to take its place around its anchor, as on any
			//symbol placed from the collection
		if (fresh) {
			element->setElementInformations(information);
		} else {
			setInformation(element, information);
		}
	}
	return new_orders.size();
}

QList<PidTag::Tagged> PidTag::tagged(QETProject *project)
{
	QList<Tagged> list;
	if (!project) {
		return list;
	}
	const auto models = project->pidCodification().tag_models;
	if (models.isEmpty()) {
		return list;
	}
	for (const Symbol &symbol : symbolsOf(project, &tagOrLabel))
	{
		const DiagramContext &information = symbol.information;
		if (symbol.report || !hasModel(models, symbol.family)
				|| QET::infoFlagIsTrue(information.value(QStringLiteral("exclude_from_bom")).toString())) {
			continue;
		}
		Tagged tag;
		tag.element = symbol.uuid;
		tag.folio = symbol.folio;
		tag.built = symbol.element;
		tag.unit = information.value(unitKey()).toString();
		tag.id = identifier(information, symbol.prefix);
		tag.train = information.value(trainKey()).toString();
		tag.order = information.value(orderKey()).toString();
		tag.family = symbol.family;
		tag.label = information.value(QETInformation::ELMT_LABEL).toString().trimmed();
		tag.fields = hasFields(information);
			//The model of its kind of valve (step 10-f): on a folio not built,
			//a valve with letters, typed or taken from its bubble, is taken
			//for a controlled one, its option not being read
		const QString model = symbol.element
				? symbol.element->pidTagModel()
				: modelOf(models, symbol.family, symbol.pid_class,
						  information.value(lettersKey()).toString().trimmed().isEmpty()
						  && information.value(loopLettersKey()).toString().trimmed().isEmpty()
						  ? QStringLiteral("manual") : QStringLiteral("motor"));
		tag.numbered = showsOrder(model);
		list << tag;
	}
	return list;
}

QString PidTag::sameTagKey(const Tagged &tag)
{
	const QString order = normalized(tag.order);
	if (!tag.fields || !tag.numbered || order.isEmpty()) {
		return QString();
	}
	return sameTag(tag.unit, tag.id, tag.train, order, tag.label);
}

namespace {

/**
	The identifiers of symbols given again (PidTag::identifierUndo()): the
	identifier of each element, then its information, whose label the model
	makes of the new identifier. Never joined to the step before it.
*/
class PidIdentifierCommand : public ChangeElementInformationCommand
{
	public:
		using Prefixes = QMap<QPointer<Element>, QPair<QString, QString>>;
		PidIdentifierCommand(const Prefixes &prefixes,
							 const QMap<QPointer<Element>, QPair<DiagramContext, DiagramContext>> &information) :
			ChangeElementInformationCommand(information),
			m_prefixes(prefixes)
		{
			setText(QCoreApplication::translate("PidTag", "Apply the identifiers of the project"));
		}
		int id() const override {return -1;}
		void undo() override
		{
			for (auto it = m_prefixes.cbegin() ; it != m_prefixes.cend() ; ++it) {
				if (it.key()) it.key()->changePrefix(it.value().first);
			}
			ChangeElementInformationCommand::undo();
		}
		void redo() override
		{
			for (auto it = m_prefixes.cbegin() ; it != m_prefixes.cend() ; ++it) {
				if (it.key()) it.key()->changePrefix(it.value().second);
			}
			ChangeElementInformationCommand::redo();
		}

	private:
		Prefixes m_prefixes;
};

}

QUndoCommand *PidTag::identifierUndo(QETProject *project,
									 const QList<Element *> &elements,
									 int *changed)
{
	if (changed) {
		*changed = 0;
	}
	if (!project) {
		return nullptr;
	}
	const PidCodification &codification = project->pidCodification();
	PidIdentifierCommand::Prefixes prefixes;
	QMap<QPointer<Element>, QPair<DiagramContext, DiagramContext>> information;
	for (Element *element : elements)
	{
		if (!element || element->pidFamily().isEmpty()) continue;
		const QString old_prefix = element->getPrefix();
		const QString new_prefix = element->identifierIn(codification);
		if (new_prefix == old_prefix) continue;
		const QPointer<Element> pointer(element);
		prefixes.insert(pointer, qMakePair(old_prefix, new_prefix));
		const DiagramContext old_information = element->elementInformations();
		information.insert(pointer, qMakePair(old_information,
											  element->withPidLabel(old_information, new_prefix)));
	}
	if (prefixes.isEmpty()) {
		return nullptr;
	}
	if (changed) {
		*changed = int(prefixes.size());
	}
	return new PidIdentifierCommand(prefixes, information);
}

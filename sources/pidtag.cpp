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
#include "qet.h"
#include "qetgraphicsitem/dynamicelementtextitem.h"
#include "qetgraphicsitem/element.h"
#include "qetgraphicsitem/elementtextitemgroup.h"
#include "qetinformation.h"
#include "qetproject.h"
#include "undocommand/changeelementinformationcommand.h"

#include <QCoreApplication>
#include <QHash>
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
};

	/// A number as its value ("05" is "5"), any other text trimmed
QString normalized(const QString &text)
{
	bool number = false;
	const int value = text.trimmed().toInt(&number);
	return number ? QString::number(value) : text.trimmed();
}

	/// What numbers a tag: its unit, identifier and train; no train is
	/// train 0, as a tag numbered before the train was required has it
QString keyOf(const QString &unit, const QString &id, const QString &train)
{
	const QString train_number = normalized(train);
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
						   bool(element->linkType() & Element::AllReport)};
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
		//The family of a symbol, read once by definition
	QHash<QString, QString> families;
	for (const projectDataBase::FolioSymbol &symbol : symbols)
	{
		const DiagramContext information = base->elementInformation(symbol.uuid);
		if (!wanted(information)) continue;
		auto family = families.constFind(symbol.location);
		if (family == families.constEnd()) {
			family = families.insert(symbol.location,
									 ElementsLocation(symbol.location, project).xml()
									 .attribute(QStringLiteral("pid_family")));
		}
		if (family->isEmpty()) continue;
		QString id;
		const QList<projectDataBase::ProjectSetting> values = base->elementValueRows(symbol.uuid);
		for (const projectDataBase::ProjectSetting &value : values) {
			if (value.name == QLatin1String("prefix")) id = value.value;
		}
		list << Symbol{nullptr, symbol.uuid, symbol.folio, information, id, *family,
					   bool(ElementData::typeFromString(symbol.kind) & ElementData::AllReport)};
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
					 symbol.family};
	}
	return list;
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
QString PidTag::instrumentFamily() { return QStringLiteral("instrument"); }

QString PidTag::identifier(const DiagramContext &information, const QString &prefix)
{
	const QString letters = information.value(lettersKey()).toString().trimmed();
	return letters.isEmpty() ? prefix : letters;
}

QString PidTag::identifier(const Element *element)
{
	return element ? identifier(element->elementInformations(), element->getPrefix()) : QString();
}

bool PidTag::showsTrain(const QString &model)
{
	static const QRegularExpression train(QStringLiteral("\\{train(?::\\d{1,2})?\\}"));
	return model.contains(train);
}

bool PidTag::showsUnit(const QString &model)
{
	static const QRegularExpression unit(QStringLiteral("\\{unit(?::\\d{1,2})?\\}"));
	return model.contains(unit);
}

bool PidTag::hasFields(const DiagramContext &information)
{
	for (const QString &key : {unitKey(), trainKey(), orderKey(), lettersKey()}) {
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
					  const QString &order)
{
	static const QRegularExpression field(QStringLiteral("\\{(unit|id|train|order)(?::(\\d{1,2}))?\\}"));
	static const QRegularExpression spaces(QStringLiteral(" {2,}"));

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
					  : order.trimmed();
		bool number = false;
		value.toInt(&number);
		if (number && !match.captured(2).isEmpty()) {
			value = value.rightJustified(match.captured(2).toInt(), QLatin1Char('0'));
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

QString PidTag::labelWithoutIdentifier(const QString &model,
									   const QString &unit,
									   const QString &train,
									   const QString &order)
{
	static const QRegularExpression id(QStringLiteral("\\{id(?::\\d{1,2})?\\}"));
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
	int highest = 0;
	for (const Held &held : heldTags(project))
	{
		if (besides && held.element == besides) continue;
		if (counterOf(project, held.unit, held.id, held.train, held.family) != key) continue;
		bool number = false;
		const int order = held.order.trimmed().toInt(&number);
		if (number && order > highest) highest = order;
	}
	return highest + 1;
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

		//A tag is held by its unit, identifier and train (keyOf()); its order
		//is counted with others for an instrument numbered by loop
		//(counterOf()): PT 105 and PIC 105 do not clash, yet the next is 106
	QHash<QString, QSet<QString>> held;   //orders held, by key
	QHash<QString, int> highest;          //highest numeric order, by counter
	auto hold = [&held, &highest](const QString &key, const QString &counter, const QString &order) {
		held[key].insert(normalized(order));
		bool number = false;
		const int value = order.trimmed().toInt(&number);
		if (number && value > highest.value(counter)) highest.insert(counter, value);
	};
	const QSet<const Element *> numbered_set(numbered.cbegin(), numbered.cend());
	for (const Held &tag : heldTags(project)) {
		if (tag.element && numbered_set.contains(tag.element)) continue;
		if (tag.order.trimmed().isEmpty()) continue;
		hold(keyOf(tag.unit, tag.id, tag.train),
			 counterOf(project, tag.unit, tag.id, tag.train, tag.family), tag.order);
	}
	auto keysOf = [project](const Element *element, QString *counter) {
		const DiagramContext &information = element->elementInformations();
		const QString unit = information.value(PidTag::unitKey()).toString();
		const QString id = PidTag::identifier(element);
		const QString train = information.value(PidTag::trainKey()).toString();
		*counter = counterOf(project, unit, id, train, element->pidFamily());
		return keyOf(unit, id, train);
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
		const QString key = keysOf(element, &counter);
		if (how == Numbering::Clashing && held.value(key).contains(normalized(order))) {
			clashing << element;
		} else {
			hold(key, counter, order);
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
		if (order.isEmpty() || held.value(key).contains(order)) {
			order = QString::number(highest.value(counter) + 1);
		}
		hold(key, counter, order);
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
		if (symbol.report || models.value(symbol.family).isEmpty()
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
		list << tag;
	}
	return list;
}

QString PidTag::sameTagKey(const Tagged &tag)
{
	const QString order = normalized(tag.order);
	if (!tag.fields || order.isEmpty()) {
		return QString();
	}
	return keyOf(tag.unit, tag.id, tag.train) + QChar(0x1f) + order;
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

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
#include "stretchelementcommand.h"

#include "../ElementsCollection/xmlelementcollection.h"
#include "../NameList/nameslist.h"
#include "../diagram.h"
#include "../properties/elementstretch.h"
#include "../qet.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/conductortextitem.h"
#include "../qetgraphicsitem/dynamicelementtextitem.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/elementtextitemgroup.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetproject.h"

#include <QSet>

#include <algorithm>
#include <cmath>

namespace
{
	const QString import_dir = QStringLiteral("import/");

	ElementStretch stretchOf(const ElementsLocation &location)
	{
		ElementStretch stretch;
		if (location.exist()) stretch.fromXml(location.xml());
		return stretch;
	}

	QDomDocument copyOf(const QDomElement &definition)
	{
		QDomDocument document;
		document.appendChild(document.importNode(definition, true));
		return document;
	}

	QUuid uuidOf(const QDomDocument &definition)
	{
		return QUuid(definition.documentElement().firstChildElement(QStringLiteral("uuid"))
					 .attribute(QStringLiteral("uuid")));
	}

		/// Where the symbol @p uuid is, or can go, in the collection of
		/// @p project: @p folder, or one beside it when another symbol has its
		/// file name there. The name never changes: the identifier of a tag is
		/// found by it (Element::identifierIn()).
	ElementsLocation placeFor(const QString &folder, const QString &file, const QUuid &uuid, QETProject *project)
	{
		for (int i = 1 ; ; ++i) {
			const QString path = (i == 1 ? folder : folder + QLatin1Char('-') + QString::number(i))
					+ QLatin1Char('/') + file;
			const ElementsLocation location(path, project);
			if (!project->embeddedElementCollection()->exist(path) || location.uuid() == uuid) return location;
		}
	}
}

/**
	@brief StretchElementCommand::origin
	See the declaration. A symbol of the library counts only if the one this
	element has was made from it as it is now.
*/
ElementsLocation StretchElementCommand::origin(const Element *element)
{
	if (!element) return ElementsLocation();
	const ElementStretch stretch = element->elementData().m_stretch;
	if (stretch.isEmpty()) return ElementsLocation();
	if (stretch.origin.isEmpty()) return element->location();

	const ElementsLocation embedded(stretch.origin, element->location().project());
	if (!stretchOf(embedded).isEmpty()) return embedded;

	if (stretch.origin.startsWith(import_dir)) {
		for (const QString &protocol : {QStringLiteral("custom://"), QStringLiteral("company://"),
										QStringLiteral("common://")}) {
			const ElementsLocation source(protocol + stretch.origin.mid(import_dir.size()));
			if (!stretchOf(source).isEmpty()
				&& ElementStretch::uuidAt(source.uuid(), stretch.size()) == element->location().uuid())
				return source;
		}
	}
	return ElementsLocation();
}

QString StretchElementCommand::noOriginText()
{
	return tr("The size of this symbol cannot change: the symbol it was made from is neither in the "
			  "project nor in the library any more.");
}

/**
	@brief StretchElementCommand::toSize
	See the declaration
*/
StretchElementCommand *StretchElementCommand::toSize(Element *element, const QSizeF &wanted, QString *refusal,
													 Qt::Edges dragged)
{
	const auto refuse = [refusal](const QString &why) -> StretchElementCommand * {
		if (refusal) *refusal = why;
		return nullptr;
	};
	if (refusal) refusal->clear();
	Diagram *folio = element ? element->diagram() : nullptr;
	QETProject *project = folio ? folio->project() : nullptr;
	if (!project || folio->isReadOnly()) return nullptr;
	const ElementStretch now = element->elementData().m_stretch;
	if (now.isEmpty()) return nullptr;

	const ElementsLocation source = origin(element);
	const ElementStretch own = stretchOf(source);
	if (own.isEmpty()) return refuse(noOriginText());
	const QSizeF size = own.allowed(wanted);
	if (size == now.size()) return nullptr;

		//The symbol itself: where it is in the project, or where it would be
	const QDomElement first = source.xml();
	const QString path = now.origin.isEmpty() ? source.collectionPath(false) : now.origin;
	const QString folder = path.section(QLatin1Char('/'), 0, -2), file = path.section(QLatin1Char('/'), -1);

	Symbol symbol;
	if (size == own.size()) {
		symbol.definition = copyOf(first);
		symbol.location = placeFor(folder, file, source.uuid(), project);
	} else {
		symbol.definition = ElementStretch::stretched(first, size);
		symbol.definition.documentElement().firstChildElement(QStringLiteral("stretch"))
				.setAttribute(QStringLiteral("origin"), path);
		symbol.location = placeFor(folder + QStringLiteral("/%1x%2").arg(qRound(size.width())).arg(qRound(size.height())),
								   file, uuidOf(symbol.definition), project);
	}
	const QDomElement after = symbol.definition.documentElement();

	const QList<QDomElement> terminals = QET::findInDomElement(
				after, QStringLiteral("description"), QStringLiteral("terminal"));
	QSet<QUuid> uuids;
	for (const QDomElement &terminal : terminals) uuids << QUuid(terminal.attribute(QStringLiteral("uuid")));
	const QList<Terminal *> placed = element->terminals();
	bool paired = placed.size() == terminals.size() && uuids.size() == terminals.size();
	for (const Terminal *terminal : placed) paired = paired && uuids.contains(terminal->uuid());
	if (!paired)
		return refuse(tr("The size of this symbol cannot change: its terminals are not those of the symbol "
						 "it was made from."));

	const QStringList met = ElementStretch::meetingTerminals(first, after, element->resolvedOptions());
	if (!met.isEmpty()) {
		const bool nozzles = std::any_of(terminals.cbegin(), terminals.cend(), [&met](const QDomElement &terminal) {
			return terminal.attribute(QStringLiteral("name")) == met.first()
					&& terminal.attribute(QStringLiteral("medium")) == QLatin1String("pipe");
		});
		return refuse(nozzles
			? tr("Not at this size: the nozzles %1 and %2 would be in the same place.").arg(met.first(), met.last())
			: tr("Not at this size: the terminals %1 and %2 would be in the same place.").arg(met.first(), met.last()));
	}

		//The drawing stretches about its axis and its bottom line: the element
		//moves by what the side to keep would. The width goes by two grid
		//steps, so the insertion point stays on the grid.
	const QSizeF more = size - now.size();
	QPointF shift;
	if (dragged & Qt::RightEdge) shift.setX(more.width() / 2);
	else if (dragged & Qt::LeftEdge) shift.setX(-more.width() / 2);
	if (dragged & Qt::BottomEdge) {
		shift.setY(more.height());
			//The top of a body which leans goes aside as it goes higher; to
			//the grid, as the insertion point
		const qreal aside = own.slant * more.height();
		shift.rx() += std::round(aside / ElementStretch::grid) * ElementStretch::grid;
	}
		//On the folio, cleared of the noise of a quarter turn
	const QPointF moved = element->mapToParent(shift) - element->mapToParent(QPointF());
	const auto clean = [](qreal value) { return std::round(value * 1000) / 1000; };
	return new StretchElementCommand(element, symbol,
									 element->pos() + QPointF(clean(moved.x()), clean(moved.y())));
}

StretchElementCommand::StretchElementCommand(Element *element, const Symbol &symbol, const QPointF &pos) :
	m_element(element),
	m_new(symbol),
	m_old_pos(element->pos()),
	m_new_pos(pos)
{
	setText(tr("Change the size of a symbol", "undo caption"));
	m_old.location = element->location();
	m_old.definition = copyOf(m_old.location.xml());
	for (DynamicElementTextItem *text : element->dynamicTextItems())
		m_texts << TextPlace{text, text->pos(), text->font(), text->textWidth()};
	for (ElementTextItemGroup *group : element->textGroups())
		m_groups << qMakePair(QPointer<ElementTextItemGroup>(group), group->pos());
	const QList<Conductor *> conductors = element->conductors();
	for (Conductor *conductor : QSet<Conductor *>(conductors.cbegin(), conductors.cend())) {
		const ConductorTextItem *text = conductor->textItem();
		m_routes << Route{conductor, conductor->profiles(), text && text->wasMovedByUser(),
						  text ? text->pos() : QPointF()};
	}
}

void StretchElementCommand::redo()
{
	if (!m_element) return;
	m_new.embed();
		//The place first: the conductors are then routed once, to where the
		//terminals end up. Not the setPos() of the element, which would put
		//one placed off the grid back on it.
	m_element->QGraphicsItem::setPos(m_new_pos);
	if (!m_element->changeSize(m_new.location)) m_element->QGraphicsItem::setPos(m_old_pos);
}

/**
	@brief StretchElementCommand::undo
	The symbol, then what its size had moved and it cannot give back alone:
	the texts placed by hand and the routes of the conductors
*/
void StretchElementCommand::undo()
{
	if (!m_element) return;
	m_old.embed();
	m_element->QGraphicsItem::setPos(m_old_pos);
	m_element->changeSize(m_old.location);
	for (const TextPlace &place : std::as_const(m_texts)) {
		if (!place.text) continue;
			//The width and the font can move a text which is not aligned left
		if (place.text->font() != place.font) place.text->setFont(place.font);
		if (!qFuzzyCompare(place.text->textWidth(), place.width)) place.text->setTextWidth(place.width);
		place.text->setPos(place.pos);
	}
	for (const auto &group : std::as_const(m_groups))
		if (group.first) group.first->setPos(group.second);
	for (const Route &route : std::as_const(m_routes)) {
		if (!route.conductor) continue;
		route.conductor->setProfiles(route.profiles);
		if (route.text_moved && route.conductor->textItem()) {
			route.conductor->textItem()->setPos(route.text_pos);
			route.conductor->storeLayout();
			route.conductor->updateLeader();
		}
	}
}

/**
	@brief StretchElementCommand::Symbol::embed
	Put the symbol in the collection of its project, unless it is there
*/
void StretchElementCommand::Symbol::embed() const
{
	XmlElementCollection *collection = location.projectCollection();
	const QString path = location.collectionPath(false);
	if (!collection || collection->exist(path)) return;
	collection->importCategory();
	const QStringList folders = path.section(QLatin1Char('/'), 0, -2).split(QLatin1Char('/'));
	QString folder = folders.first();
	for (const QString &name : folders.mid(1)) {
		NamesList names;
		names.addName(QStringLiteral("en"), name);
		collection->createDir(folder, name, names);
		folder += QLatin1Char('/') + name;
	}
	collection->addElementDefinition(folder, path.section(QLatin1Char('/'), -1), definition.documentElement());
}

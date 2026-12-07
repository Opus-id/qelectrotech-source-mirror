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
#include "elementlinewidget.h"

#include "../diagram.h"
#include "../pidcodification.h"
#include "../pidtooltip.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetproject.h"
#include "pipepropertieswidget.h"

#include <QLabel>
#include <QLayout>
#include <QVBoxLayout>

#include <functional>
#include <utility>

namespace {

	/// What either side of a symbol has, @p value of the first pipe of each
	/// side which has one: one value when both have the same, else both,
	/// "–" for none ("DN 80 / DN 50", "CS / –")
QString bySide(const QList<Terminal *> &sides,
			   const std::function<QString(const Terminal *, const Conductor *)> &value)
{
	QStringList values;
	for (const Terminal *side : sides)
	{
		const QList<Conductor *> pipes = side->nearestPipes();
		values << value(side, pipes.isEmpty() ? nullptr : pipes.first());
	}
	if (values.size() == 2 && values.first() == values.last()) {
		return values.first();
	}
	for (QString &text : values) {
		if (text.isEmpty()) {
			text = QStringLiteral("–");
		}
	}
	return values.join(QStringLiteral(" / "));
}

}

/**
	@brief ElementLineWidget::ElementLineWidget
	@param element : the symbol whose line is edited
	@param parent
*/
ElementLineWidget::ElementLineWidget(Element *element, QWidget *parent) :
	AbstractElementPropertiesEditorWidget(parent)
{
	m_live_edit = true;
	auto *layout = new QVBoxLayout(this);
	auto *intro = new QLabel(tr("Written on the pipe lines either side of the symbol, and on along "
								"their line as from the page of a pipe line."), this);
	intro->setObjectName(QStringLiteral("line_intro"));
	intro->setWordWrap(true);
	layout->addWidget(intro);
	m_page = new PipePropertiesWidget(QList<Conductor *>(), PipePropertiesWidget::Fields::Line, this);
		//The margins of the tab only
	if (m_page->layout()) {
		m_page->layout()->setContentsMargins(0, 0, 0, 0);
	}
	layout->addWidget(m_page);
	setElement(element);
}

/**
	@brief ElementLineWidget::sides
	See the declaration
*/
QList<Terminal *> ElementLineWidget::sides(const Element *element)
{
	QList<Terminal *> sides;
	if (!element) {
		return sides;
	}
		//The two nozzles of its run (a valve, a spec break; the run of an
		//injection lance, not its reagent), or the two of a reducer
	const QStringList run = element->pipeRun();
	for (Terminal *terminal : element->terminals())
	{
		if (terminal->medium() != TerminalData::Pipe) {
			continue;
		}
		if (run.isEmpty() ? element->isReducer() : run.contains(terminal->baseName())) {
			sides << terminal;
		}
	}
	if (sides.size() != 2) {
		return {};
	}
	if (element->isReducer() && sides.last()->baseName() == element->largeNozzle()) {
		sides.swapItemsAt(0, 1);
	}
	return sides;
}

/**
	@brief ElementLineWidget::linePipes
	See the declaration
*/
QList<Conductor *> ElementLineWidget::linePipes(const Element *element)
{
	QList<Conductor *> pipes;
	for (const Terminal *side : sides(element)) {
		for (Conductor *pipe : side->nearestPipes()) {
			if (!pipes.contains(pipe)) {
				pipes << pipe;
			}
		}
	}
	return pipes;
}

/**
	@brief ElementLineWidget::isWanted
	See the declaration
*/
bool ElementLineWidget::isWanted(const Element *element)
{
	return !linePipes(element).isEmpty();
}

/**
	@brief ElementLineWidget::setElement
	Edit the line of @p element instead
*/
void ElementLineWidget::setElement(Element *element)
{
	m_element = element;
	m_page->setPipes(linePipes(element));
	fixFields();
}

/**
	@brief ElementLineWidget::fixFields
	See the declaration
*/
void ElementLineWidget::fixFields()
{
	using Field = PipePropertiesWidget::LineField;
	const Element *element = m_element.data();
	const bool reducer = element && element->isReducer();
	const bool spec_break = element && element->isSpecBreak();
	QPointer<Element> symbol = m_element;
		//What the side of a pipe has, by its codification
	auto codes = [symbol]() {
		const QETProject *project = symbol && symbol->diagram() ? symbol->diagram()->project() : nullptr;
		return project ? project->pidCodification() : PidCodification();
	};

	if (reducer) {
		m_page->setFixed(Field::Diameter, [symbol, codes]() {
				//As its section Nozzles writes them: "DN 65", never the
				//equal DN of a pipe without material, "DN 60/65"
			const QLocale locale = codes().locale();
			return bySide(sides(symbol), [&locale](const Terminal *side, const Conductor *) {
				const PipeDiameter size = side->diameter(false);
				return size.isSet() ? size.text(locale) : QString();
			});
		}, tr("The two sizes of the reducer, the large side first: they are typed in its section "
			  "Nozzles."));
	} else {
		m_page->setFixed(Field::Diameter, nullptr);
	}

	const QList<std::pair<Field, std::function<QString(const PipeProperties &)>>> specs{
		{Field::PipingClass, [](const PipeProperties &p) { return p.piping_class; }},
		{Field::Material, [](const PipeProperties &p) { return p.material; }},
		{Field::NominalPressure, [](const PipeProperties &p) { return p.nominal_pressure; }}};
	for (const auto &spec : specs)
	{
		if (!spec_break) {
			m_page->setFixed(spec.first, nullptr);
			continue;
		}
		const auto get = spec.second;
		m_page->setFixed(spec.first, [symbol, get]() {
			return bySide(sides(symbol), [&get](const Terminal *, const Conductor *pipe) {
				return pipe ? get(pipe->properties().m_pipe) : QString();
			});
		}, tr("Either side of a spec break, its own: typed on a pipe line of that side."));
	}
}

/**
	@brief ElementLineWidget::updateUi
	The fields of the line shown again
*/
void ElementLineWidget::updateUi()
{
	m_page->updateUi();
}

/**
	@brief ElementLineWidget::setLiveEdit
	The line is always changed at once, as from the page of a pipe line
	@return true
*/
bool ElementLineWidget::setLiveEdit(bool live_edit)
{
	Q_UNUSED(live_edit)
	m_live_edit = true;
	return true;
}

/**
	@brief ElementLineWidget::title
	@return the title of this section
*/
QString ElementLineWidget::title() const
{
	return tr("Line", "section of the P&ID tab of an inline symbol");
}

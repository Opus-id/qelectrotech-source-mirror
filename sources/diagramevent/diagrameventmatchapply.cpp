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
#include "diagrameventmatchapply.h"

#include "../diagram.h"
#include "../pidcodification.h"
#include "../pidnextpipe.h"
#include "../pidtag.h"
#include "../pidtee.h"
#include "../pipeproperties.h"
#include "../qetapp.h"
#include "../qetdiagrameditor.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qetgraphicsitem/conductortextitem.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/terminal.h"
#include "../qetproject.h"
#include "../ui/elementlinewidget.h"
#include "../ui/pidselectiontagwidget.h"
#include "../ui/pipepropertieswidget.h"

#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QLineF>
#include <QStatusBar>
#include <QTimer>
#include <QUndoCommand>
#include <QUndoStack>

namespace {
	/// How long the message of the click which ends the tool Match stays
	constexpr int kLastMessageMs = 10000;
}

/**
	@brief DiagramEventMatchApply::notAPipe
	@return why a wire or a signal line is refused, the same words for both
	tools
*/
QString DiagramEventMatchApply::notAPipe()
{
	return tr("Only a pipe line gives or takes the P&ID data: not a signal line nor a wire.",
			  "match and apply tools");
}

/**
	@brief DiagramEventMatchApply::DiagramEventMatchApply
	@param diagram : the folio clicked
	@param mode : Match or Apply
*/
DiagramEventMatchApply::DiagramEventMatchApply(Diagram *diagram, Mode mode) :
	DiagramEventInterface(diagram),
	m_mode(mode)
{
		//Done here as well as in init(): Diagram::setEventInterface() calls
		//init() only when it replaces another tool.
	init();
		//The tool which ran before is destroyed after this constructor
		//returns, and clears the status bar: the hint waits for it.
	QTimer::singleShot(0, this, [this]() { showHint(); });
}

DiagramEventMatchApply::~DiagramEventMatchApply()
{
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::DefaultContextMenu);
		}
	}
	if (!m_keep_message) {
		clearHint();
	}
}

/**
	@brief DiagramEventMatchApply::init
	While the tool runs, the right button belongs to it alone.
*/
void DiagramEventMatchApply::init()
{
	m_running = true;
	if (m_diagram) {
		for (QGraphicsView *view : m_diagram->views()) {
			view->setContextMenuPolicy(Qt::NoContextMenu);
		}
	}
}

/**
	@brief DiagramEventMatchApply::hitAt
	See the declaration. The item on top under the click first: a symbol
	(its texts included), a line or its designation; else the line nearest
	the click (PidTee::conductorAt()).
*/
DiagramEventMatchApply::Hit DiagramEventMatchApply::hitAt(const Diagram *diagram, const QPointF &scene_pos)
{
	Hit hit;
	if (!diagram) {
		return hit;
	}
	for (QGraphicsItem *item : diagram->items(scene_pos))
	{
		if (!item->isVisible()) {
			continue;
		}
		if (auto *text = qgraphicsitem_cast<ConductorTextItem *>(item)) {
			if (text->parentConductor()) {
				hit.line = text->parentConductor();
				break;
			}
		}
		QGraphicsItem *top = item->topLevelItem();
		if (top->type() == Element::Type) {
			hit.symbol = static_cast<Element *>(top);
			break;
		}
		if (top->type() == Conductor::Type) {
			hit.line = static_cast<Conductor *>(top);
			break;
		}
	}
	if (hit.isNull()) {
		hit.line = PidTee::conductorAt(diagram, scene_pos);
	}
	if (!hit.symbol) {
		return hit;
	}

	hit.symbol_line = ElementLineWidget::linePipes(hit.symbol);
	hit.tagged = !PidSelectionTagWidget::taggedElements({hit.symbol}).isEmpty();
		//The side nearest the click which has a pipe: a reducer, a spec
		//break give the data of the side clicked (decision of 07/12/2026)
	qreal nearest = -1;
	for (const Terminal *side : ElementLineWidget::sides(hit.symbol))
	{
		const QList<Conductor *> pipes = side->nearestPipes();
		if (pipes.isEmpty()) {
			continue;
		}
		const qreal distance = QLineF(side->dockConductor(), scene_pos).length();
		if (nearest < 0 || distance < nearest) {
			nearest = distance;
			hit.nearest_side = pipes.first();
		}
	}
	return hit;
}

/**
	@brief DiagramEventMatchApply::matchAt
	See the declaration. The setting of the project changes: what a pipe has
	is copied, empty fields included; the unit of a symbol which has a tag
	too. Nothing is written on the folio.
*/
DiagramEventMatchApply::Outcome DiagramEventMatchApply::matchAt(
		Diagram *diagram, const QPointF &scene_pos, QString *message)
{
	auto say = [message](const QString &text) {
		if (message) {
			*message = text;
		}
	};
	say(QString());
	QETProject *project = diagram ? diagram->project() : nullptr;
	if (!project) {
		return Outcome::Nothing;
	}
	const Hit hit = hitAt(diagram, scene_pos);
	if (hit.isNull()) {
		say(tr("Nothing here: click on a pipe or a symbol.", "match and apply tools"));
		return Outcome::Nothing;
	}
	if (hit.line && hit.line->medium() != TerminalData::Pipe) {
		say(notAPipe());
		return Outcome::Refused;
	}
	Conductor *source = hit.line ? hit.line : hit.nearest_side;
	if (!source && !hit.tagged) {
		say(tr("This symbol is on no pipe line and has no tag: nothing to take.", "match tool"));
		return Outcome::Refused;
	}

	const PidCodification codes = project->pidCodification();
	PidNextPipe::Setting setting = PidNextPipe::of(project);
	QStringList said;
	if (source)
	{
		const PipeProperties &p = source->properties().m_pipe;
		setting.fluid = p.fluid;
		setting.piping_class = p.piping_class;
		setting.material = p.material;
		setting.nominal_pressure = p.nominal_pressure;
		setting.nominal = p.nominal.isNominal() ? p.nominal : PipeDiameter();
		setting.line_kind = PipeProperties::lineKindToString(p.line_kind);

		QStringList taken;
		for (const QString &code : {setting.fluid, setting.piping_class, setting.material}) {
			if (!code.isEmpty()) {
				taken << code;
			}
		}
		if (!setting.nominal_pressure.isEmpty()) {
			taken << tr("PN %1", "match tool").arg(setting.nominal_pressure);
		}
		if (setting.nominal.isSet()) {
			taken << codes.text(setting.nominal, setting.material);
		}
		taken << codes.lineKindName(setting.line_kind);
		said << tr("Taken for the next pipe: %1.", "match tool").arg(taken.join(QStringLiteral(", ")));
	}
	if (hit.symbol && hit.tagged)
	{
		setting.unit = hit.symbol->elementInformations().value(PidTag::unitKey()).toString();
		said << (setting.unit.isEmpty()
				 ? tr("Unit taken: none, this symbol has no unit.", "match tool")
				 : tr("Unit taken: %1.", "match tool").arg(setting.unit));
	}
	PidNextPipe::set(project, setting);
	say(said.join(QLatin1Char(' ')));
	return Outcome::Taken;
}

/**
	@brief DiagramEventMatchApply::applyAt
	See the declaration. One field after the other, each read again once the
	one before is done (a class gives a material, which gives the sizes of
	the DN): every change is pushed at once, in one macro, opened only when
	something changes.
*/
DiagramEventMatchApply::Outcome DiagramEventMatchApply::applyAt(
		Diagram *diagram, const QPointF &scene_pos, QWidget *window, QString *message)
{
	auto say = [message](const QString &text) {
		if (message) {
			*message = text;
		}
	};
	say(QString());
	QETProject *project = diagram ? diagram->project() : nullptr;
	if (!project || diagram->isReadOnly()) {
		return Outcome::Nothing;
	}
	const Hit hit = hitAt(diagram, scene_pos);
	if (hit.isNull()) {
		say(tr("Nothing here: click on a pipe or a symbol.", "match and apply tools"));
		return Outcome::Nothing;
	}
	if (hit.line && hit.line->medium() != TerminalData::Pipe) {
		say(notAPipe());
		return Outcome::Refused;
	}

	QList<Conductor *> pipes;
	bool reducer = false;
	bool spec_break = false;
	Element *tagged = nullptr;
	if (hit.line) {
		pipes << hit.line;
	} else {
		pipes = hit.symbol_line;
		if (!pipes.isEmpty()) {
			reducer = hit.symbol->isReducer();
			spec_break = hit.symbol->isSpecBreak();
		}
		if (hit.tagged) {
			tagged = hit.symbol;
		}
		if (pipes.isEmpty() && !tagged) {
			say(tr("This symbol is on no pipe line and has no tag: nothing to give.", "apply tool"));
			return Outcome::Refused;
		}
	}

		//The lists filled, in the order of the decision of 06/12/2026; what
		//the symbol breaks by nature left alone
	enum Field { PipingClass, Material, NominalPressure, Nominal, Fluid, LineKind };
	const PidNextPipe::Setting setting = PidNextPipe::of(project);
	QList<QPair<Field, QString>> steps;
	if (!pipes.isEmpty())
	{
		if (!spec_break) {
			steps << qMakePair(PipingClass, setting.piping_class)
				  << qMakePair(Material, setting.material)
				  << qMakePair(NominalPressure, setting.nominal_pressure);
		}
		if (!reducer && setting.nominal.isSet()) {
			steps << qMakePair(Nominal, QString::number(setting.nominal.tenths()));
		}
		steps << qMakePair(Fluid, setting.fluid) << qMakePair(LineKind, setting.line_kind);
	}
	for (int i = steps.size() - 1 ; i >= 0 ; --i) {
		if (steps.at(i).second.isEmpty()) {
			steps.removeAt(i);
		}
	}
	const bool unit = tagged && !setting.unit.isEmpty();
	if (steps.isEmpty() && !unit) {
		say(tr("The lists of the P&ID data toolbar give nothing here: choose a value in them first.",
			   "apply tool"));
		return Outcome::Nothing;
	}

	const PidCodification codes = project->pidCodification();
	QUndoStack &stack = diagram->undoStack();
	bool open = false;
	auto openMacro = [&stack, &open]() {
		if (!open) {
			stack.beginMacro(tr("Apply the P&ID data toolbar", "apply tool"));
			open = true;
		}
	};
	QStringList notes;
	QStringList given;
	for (const auto &step : std::as_const(steps))
	{
			//A page of its own for each field: it reads what the one before did
		PipePropertiesWidget page(pipes, window);
		page.hide();
		auto *undo = new QUndoCommand();
		bool changed = false;
		QString shown = step.second;
		switch (step.first) {
			case PipingClass: changed = page.giveClassIn(step.second, undo); break;
			case Material: changed = page.giveMaterialIn(step.second, undo); break;
			case NominalPressure:
				changed = page.givePressureIn(step.second, undo);
				shown = tr("PN %1", "match tool").arg(step.second);
				break;
				//As the list of the toolbar writes it, for the material the
				//line has now
			case Nominal:
				shown = codes.text(setting.nominal, pipes.first()->properties().m_pipe.material);
				changed = page.sizeLineIn(shown, undo);
				break;
			case Fluid: changed = page.giveFluidIn(step.second, undo); break;
			case LineKind:
				changed = page.giveLineKindIn(step.second, undo);
				shown = codes.lineKindName(step.second);
				break;
		}
			//Before the step is pushed, which makes the page read the pipes
			//again
		const QString note = page.lastNote();
		if (!note.isEmpty()) {
			notes << note.split(QLatin1Char('\n')).join(QLatin1Char(' '));
		}
		if (changed && undo->childCount()) {
			openMacro();
			stack.push(undo);
			given << shown;
		} else {
			delete undo;
		}
	}
	if (unit)
	{
		PidSelectionTagWidget page({tagged}, 0, window);
		page.hide();
		page.setUnitText(setting.unit);
		if (QUndoCommand *undo = page.associatedUndo()) {
			openMacro();
			stack.push(undo);
			given << tr("unit %1", "apply tool").arg(setting.unit);
		}
	}
	if (open) {
		stack.endMacro();
	}

	QStringList said;
	if (!given.isEmpty()) {
		said << tr("Given: %1.", "apply tool").arg(given.join(QStringLiteral(", ")));
	}
	said << notes;
	if (said.isEmpty()) {
		said << tr("Nothing changed: it has the data of the toolbar already.", "apply tool");
	}
	say(said.join(QLatin1Char(' ')));
	return open ? Outcome::Applied : Outcome::Nothing;
}

/**
	@brief DiagramEventMatchApply::mousePressEvent
	@param event
*/
void DiagramEventMatchApply::mousePressEvent(QGraphicsSceneMouseEvent *event)
{
	if (Q_UNLIKELY(!m_diagram || m_diagram->isReadOnly())) {
		return;
	}
		//Nothing is picked nor moved while the tool runs, whatever the button
	event->setAccepted(true);
	if (event->button() == Qt::RightButton) {
			//finish() destroys this tool: nothing after it
		m_running = false;
		emit finish();
		return;
	}
	if (event->button() != Qt::LeftButton) {
		return;
	}
	QString message;
	if (m_mode == Mode::Match || (event->modifiers() & Qt::AltModifier))
	{
		const Outcome outcome = matchAt(m_diagram, event->scenePos(), &message);
			//One click: back to the selection, the message left in sight
		if (m_mode == Mode::Match && outcome == Outcome::Taken) {
			if (auto *editor = m_diagram->views().isEmpty()
							   ? nullptr
							   : QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst())) {
				editor->statusBar()->showMessage(message, kLastMessageMs);
			}
			m_keep_message = true;
			m_running = false;
			emit finish();
			return;
		}
		showHint(message);
		return;
	}
	applyAt(m_diagram, event->scenePos(), window(), &message);
	showHint(message);
}

/**
	@brief DiagramEventMatchApply::mouseMoveEvent
	Nothing is dragged while the tool runs
*/
void DiagramEventMatchApply::mouseMoveEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
}

/**
	@brief DiagramEventMatchApply::mouseReleaseEvent
*/
void DiagramEventMatchApply::mouseReleaseEvent(QGraphicsSceneMouseEvent *event)
{
	event->setAccepted(true);
}

/**
	@brief DiagramEventMatchApply::window
	@return the window of the folio, the parent of the questions of the panel
*/
QWidget *DiagramEventMatchApply::window() const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return nullptr;
	}
	return QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst());
}

/**
	@brief DiagramEventMatchApply::showHint
	@param message : shown instead of the usual hint when not empty
*/
void DiagramEventMatchApply::showHint(const QString &message) const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst());
	if (!editor) {
		return;
	}
	QString text = message;
	if (text.isEmpty()) {
		text = m_mode == Mode::Match
			   ? tr("Click on a pipe or a symbol: its data become those of the next pipe, in the P&ID "
					"data toolbar; right click or Esc: quit the tool", "match tool")
			   : tr("Click on a pipe or a symbol: it takes the values chosen in the P&ID data "
					"toolbar, its line following; Alt+click: take the data of a pipe or a symbol; "
					"right click or Esc: quit the tool", "apply tool");
	}
	editor->statusBar()->showMessage(text);
}

/**
	@brief DiagramEventMatchApply::clearHint
*/
void DiagramEventMatchApply::clearHint() const
{
	if (!m_diagram || m_diagram->views().isEmpty()) {
		return;
	}
	if (auto *editor = QETApp::diagramEditorAncestorOf(m_diagram->views().constFirst())) {
		editor->statusBar()->clearMessage();
	}
}

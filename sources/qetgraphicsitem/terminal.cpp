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
#include <qetgraphicsitem/terminal.h>
#include <ElementsCollection/terminaluuids.h>
#include <qet.h>
#include <qetpalette.h>
#include <qetproject.h>
#include <dataBase/projectdatabase.h>
#include <conductorautonumerotation.h>
#include <diagram.h>
#include <diagramview.h>
#include <undocommand/addgraphicsobjectcommand.h>
#include <undocommand/fillunsizedpipescommand.h>
#include <properties/terminaldata.h>
#include <qetgraphicsitem/conductor.h>
#include <qetgraphicsitem/dynamicelementtextitem.h>
#include <qetgraphicsitem/element.h>
#include "conductortextitem.h"
#include <wiringrules.h>
#include <autoconnect.h>
#include <pidtooltip.h>
#include <pidtee.h>
#include <pidfreeend.h>
#include <pidnextpipe.h>
#include <pidprocessconnection.h>
#include <pidtag.h>
#include <qetinformation.h>
#include <pidvalvetag.h>
#include <pipeconnection.h>
#include <properties/elementoptions.h>
#include <signalproperties.h>
#include <qetgraphicsitem/terminalelement.h>
#include <TerminalStrip/terminalstrip.h>
#include <TerminalStrip/terminalstripbridge.h>
#include <TerminalStrip/realterminal.h>
#include <bridge/bridge.h>

#include <QGraphicsSceneMouseEvent>
#include <QGraphicsView>
#include <QPointer>
#include <QSettings>
#include <QToolTip>

#include <QtCore/qnumeric.h>
#include <utility>

QColor Terminal::neutralColor      = QColor(Qt::blue);
QColor Terminal::allowedColor      = QColor(Qt::darkGreen);
QColor Terminal::warningColor      = QColor("#ff8000");
QColor Terminal::forbiddenColor    = QColor(Qt::red);
const qreal Terminal::terminalSize = 4.0;
const qreal Terminal::magnetRadius = 20.0;

/**
	@brief Terminal::magnetSceneRadius
	@param e : a mouse event of the folio
	@return Terminal::magnetRadius in units of the folio, at the zoom of
	the view @p e comes from: the catch stays the same on screen whatever
	the zoom. Without a view (a test), in the folio's units.
*/
qreal Terminal::magnetSceneRadius(const QGraphicsSceneMouseEvent *e)
{
	qreal scale = 1.0;
	if (e && e->widget()) {
		if (auto *view = qobject_cast<QGraphicsView *>(e->widget()->parentWidget())) {
			scale = qAbs(view->transform().m11());
		}
	}
	return magnetRadius / qMax(scale, 0.01);
}

/**
	@brief Terminal::stemColor
	The stem of a terminal, the short line to its docking point, tells the
	medium it connects, on the folio and in the element editor: red for an
	electrical terminal, as it always was, and a color of its own for each
	other medium. None of them is green or orange, which tell while a wire
	is drawn whether it may go to a terminal. The terminals are not printed.
	@param medium the medium the terminal connects
	@return the color of its stem
*/
QColor Terminal::stemColor(TerminalData::Medium medium)
{
	switch (medium) {
		case TerminalData::Electrical: return QColor(Qt::red);
		case TerminalData::Pipe:       return QColor(0x00, 0x80, 0x80); // teal
		case TerminalData::Signal:     return QColor(0xc0, 0x00, 0xc0); // magenta
	}
	return QColor(Qt::red);
}

/**
	@brief Terminal::mediumName
	@param medium
	@return the name of @p medium, to be read in a sentence ("electrical",
	"pipe"...)
*/
QString Terminal::mediumName(TerminalData::Medium medium)
{
	switch (medium) {
		case TerminalData::Electrical: return tr("electrical", "medium of a terminal, in a sentence");
		case TerminalData::Pipe:       return tr("pipe", "medium of a terminal, in a sentence");
		case TerminalData::Signal:     return tr("signal", "medium of a terminal, in a sentence");
	}
	return tr("electrical", "medium of a terminal, in a sentence");
}

namespace {
	/// See Terminal::takesConductorColor(); -1 until read from the settings
	int s_takes_conductor_color = -1;
}

/**
	@brief Terminal::takesConductorColor
	@return true if a connected terminal is drawn in the color of its
	(first) conductor rather than in red, so it does not stand out within
	a wire of another color. Off by default.
*/
bool Terminal::takesConductorColor()
{
	if (s_takes_conductor_color < 0) {
		QSettings settings;
		s_takes_conductor_color = settings.value(
			QStringLiteral("diagrameditor/terminal_takes_conductor_color"), false).toBool();
	}
	return s_takes_conductor_color;
}

/**
	@brief Terminal::setTakesConductorColor
	@param takes : see takesConductorColor(); kept in the settings
*/
void Terminal::setTakesConductorColor(bool takes)
{
	s_takes_conductor_color = takes;
	QSettings settings;
	settings.setValue(QStringLiteral("diagrameditor/terminal_takes_conductor_color"), takes);
}
const qreal Terminal::Z = 1000;

/**
	@brief Terminal::init
	Methode privee pour initialiser la borne.
	Private method to initialize the terminal.
	@param number of terminal
	@param name of terminal
	@param hiddenName
*/
void Terminal::init()
{
		//Calculate the docking point of the element
		//m_pos of d is the docking point of conductor
	dock_elmt_ = d->m_pos;
	switch(d->m_orientation) {
		case Qet::North: dock_elmt_ += QPointF(0, Terminal::terminalSize);  break;
		case Qet::East : dock_elmt_ += QPointF(-Terminal::terminalSize, 0); break;
		case Qet::West : dock_elmt_ += QPointF(Terminal::terminalSize, 0);  break;
		case Qet::South: dock_elmt_ += QPointF(0, -Terminal::terminalSize); break;
	}

		//Calculate the bounding rect
	qreal dcx = d->m_pos.x();
	qreal dcy = d->m_pos.y();
	qreal dex = dock_elmt_.x();
	qreal dey = dock_elmt_.y();
	QPointF origin = (dcx <= dex && dcy <= dey ? d->m_pos : dock_elmt_);
	origin += QPointF(-3.0, -3.0);
	qreal w = qAbs(dcx - dex) + 7;
	qreal h = qAbs(dcy - dey) + 7;
	m_br = QRectF(origin, QSizeF(w, h));

	setAcceptHoverEvents(true);
	setAcceptedMouseButtons(Qt::LeftButton);
	setOwnToolTip(QObject::tr("Terminal", "tooltip"));
		//A nozzle says how a pipe is joined to it
		//and where the fluid comes in or goes out (step 8a-bis)
	if (d->m_medium == TerminalData::Pipe) {
		QString tip = PipeConnection::toolTipText(d->m_connection);
		if (d->m_flow_role == TerminalData::FlowIn) {
			tip += QLatin1Char('\n') + tr("Inlet of the fluid");
		} else if (d->m_flow_role == TerminalData::FlowOut) {
			tip += QLatin1Char('\n') + tr("Outlet of the fluid");
		} else if (d->m_flow_role == TerminalData::FlowBoth) {
			tip += QLatin1Char('\n') + tr("The fluid goes both ways");
		}
		setOwnToolTip(tip);
	}
	setZValue(Z);
}

Terminal::Terminal(TerminalData* data, Element* e) :
	QGraphicsObject(e),
	d(data),
	parent_element_(e)
{
	d->setParent(this);
	m_definition_label = TerminalLabel::fromData(*d);
	init();
}

/**
 * @brief Terminal::~Terminal
 * Destruction of the terminal, and also docked conductor
 */
Terminal::~Terminal() {
	// Each conductor's destructor calls removeConductor() on both its
	// terminals, which mutates m_conductors_list while qDeleteAll() is
	// still iterating it. Delete from a snapshot so the live list can
	// change underneath without affecting the iteration.
	const QList<Conductor *> conductors_to_delete = m_conductors_list;
	qDeleteAll(conductors_to_delete);
	delete d;
}

/**
	Permet de connaitre l'orientation de la borne. Si le parent de la borne
	est bien un Element, cette fonction renvoie l'orientation par rapport a
	la scene de la borne, en tenant compte du fait que l'element ait pu etre
	pivote. Sinon elle renvoie son sens normal.
	Used to find out the orientation of the terminal. If the terminal's parent
	is in fact an Element, this function returns the orientation of the
	terminal with respect to the scene, taking into account the angle of
	rotation. scene, taking into account the fact that the element may have
	been rotated. Otherwise it returns its normal direction.
	@return L'orientation actuelle de la Terminal.
*/
Qet::Orientation Terminal::orientation() const
{
	if (Element *elt = qgraphicsitem_cast<Element *>(parentItem())) {
		// orientations actuelle et par defaut de l'element
		// current and default element orientations
		int ori_cur = elt -> orientation();
		// The mirrors of an element are about its own axes, before it is
		// rotated (Element::setMirror()): a horizontal one swaps east and
		// west, a vertical one north and south
		Qet::Orientation ori_elmt = d->m_orientation;
		if (Qet::isHorizontal(ori_elmt) ? elt -> hasHorizontalMirror()
										: elt -> hasVerticalMirror())
			ori_elmt = (Qet::Orientation)((ori_elmt + 2) % 4);
	if (ori_cur == 0) return(ori_elmt);
		else {
			// calcul l'angle de rotation implique par l'orientation de l'element parent
			// angle de rotation de la borne sur la scene, divise par 90
			// calculates the angle of rotation implied by the orientation of the parent
			// element angle of rotation of the terminal on the scene, divided by 90
			int angle = ori_cur + ori_elmt;
			while (angle >= 4) angle -= 4;
			return((Qet::Orientation)angle);
		}
	} else return(d->m_orientation);
}

/**
	@brief Terminal::addConductor
	Add a conductor to this terminal
	@param conductor : the conductor to add.
	@return true if the conductor was successfully added
*/
bool Terminal::addConductor(Conductor *conductor)
{
	if (!conductor) return(false);

	Q_ASSERT_X(((conductor -> terminal1 == this) ^ (conductor -> terminal2 == this)),
		   "Terminal::addConductor",
		   "The conductor must be linked exactly once to this terminal");

	//Get the other terminal where the conductor must be linked
	Terminal *other_terminal = (conductor -> terminal1 == this)
			? conductor->terminal2 : conductor->terminal1;

	//Check if this terminal isn't already linked with other_terminal
	foreach (Conductor* cond, m_conductors_list)
		if (cond -> terminal1 == other_terminal || cond -> terminal2 == other_terminal)
			return false; //They already a conductor linked to this and other_terminal

	m_conductors_list.append(conductor);
		//A nozzle joined to one on the same point draws no mark
	if (takesConductorColor() || d->m_medium == TerminalData::Pipe || isHiddenByOptions()) update();
	emit conductorWasAdded(conductor);
		//A controlled valve joined to its bubble takes its tag (step 10-f)
	if (d->m_medium == TerminalData::Signal) PidValveTag::refresh(parent_element_);
	return(true);
}

/**
	@brief Terminal::removeConductor
	Remove a conductor from this terminal
	@param conductor : conductor to remove
*/
void Terminal::removeConductor(Conductor *conductor)
{
	int index = m_conductors_list.indexOf(conductor);
	if (index == -1) return;
	m_conductors_list.removeAt(index);
		//A hidden terminal goes with its last wire (isKeptByWire())
	if (takesConductorColor() || d->m_medium == TerminalData::Pipe || isHiddenByOptions()) update();
		//and the mark of a line of another medium with that line
	if (m_mixed_media) refreshMediumMix();
	emit conductorWasRemoved(conductor);
		//A valve left by its bubble keeps its tag, unless it now has one
		//bubble only (step 10-f)
	if (d->m_medium == TerminalData::Signal) PidValveTag::refresh(parent_element_);
}

/**
	@brief Terminal::isOfAnotherMedium
	@return true when @p line, which ends on this terminal, carries another
	medium than the one this terminal connects; never for a process
	connection on a nozzle (see joinsAnotherMedium())
*/
bool Terminal::isOfAnotherMedium(const Conductor *line) const
{
	const TerminalData::Medium carried = line->medium();
	if (carried == d->m_medium) {
		return false;
	}
	return !(d->m_medium == TerminalData::Pipe && carried == TerminalData::Signal
			 && line->properties().m_signal.signal_type == SignalProperties::ProcessConnection);
}

/**
	@brief Terminal::refreshMediumMix
	See the declaration
*/
void Terminal::refreshMediumMix()
{
	bool mixed = false;
	for (const Conductor *line : std::as_const(m_conductors_list)) {
		if (isOfAnotherMedium(line)) {
			mixed = true;
			break;
		}
	}
	if (mixed == m_mixed_media) {
		return;
	}
		//Room for the mark (boundingRect())
	prepareGeometryChange();
	m_mixed_media = mixed;
	update();
}

/**
	@brief Terminal::paint
	Fonction de dessin des bornes
	@param painter Le QPainter a utiliser
	@param options Les options de dessin
*/
void Terminal::paint(
		QPainter *painter,
		const QStyleOptionGraphicsItem *options,
		QWidget *)
{
	// en dessous d'un certain zoom, les bornes ne sont plus dessinees
	// below a certain zoom level, the terminals are no longer drawn
	// A terminal of a P&ID keeps its help lines: a sheet of that size is
	// often worked on below that zoom
	const bool low_zoom = options
			&& options->levelOfDetailFromTransform(painter->worldTransform()) < 0.5;
	const bool electrical = d->m_medium == TerminalData::Electrical;
	if (low_zoom && electrical)
		return;
		//Hidden by the options of its symbol, and free: nothing to show
	if (m_conductors_list.isEmpty() && isHiddenByOptions())
		return;
	painter -> save();

	// annulation des renderhints
	// cancel renderhints
	painter -> setRenderHint(QPainter::Antialiasing,          false);
	painter -> setRenderHint(QPainter::TextAntialiasing,      false);
	painter -> setRenderHint(QPainter::SmoothPixmapTransform, false);

	// on travaille avec les coordonnees de l'element parent
	// work with the coordinates of the parent element
	QPointF c = mapFromParent(d->m_pos);
	QPointF e = mapFromParent(dock_elmt_);

	QPen t;
	t.setWidthF(1.0);

	if (options && options->levelOfDetailFromTransform(painter->worldTransform()) < 1.0)
	{
		t.setCosmetic(true);
	}

	// dessin de la borne en rouge
	// draw the terminal in red, or in the color of its medium
	const bool terminals = !diagram() || diagram()->drawTerminals();
		//Hidden by the options, a wire still on it: an orange stem, wider,
		//and an orange disc of 3 mm at its end, seen above and under the
		//line at any zoom (isKeptByWire()); a mark, drawn on paper too
		//when the options of rendering ask for it, terminals or not
	const bool kept = !low_zoom && (!diagram() || diagram()->drawWarnings()) && isKeptByWire();
	if (!low_zoom && (terminals || kept)) {
		t.setColor(takesConductorColor() && !m_conductors_list.isEmpty()
				   ? m_conductors_list.first()->drawnColor()
				   : stemColor(d->m_medium));
		if (kept) {
			t.setColor(QET::Palette::signalColor());
			t.setWidthF(2.0);
		}
		painter -> setPen(t);
		painter -> drawLine(c, e);
		if (kept) {
			QColor disc = QET::Palette::signalColor();
			disc.setAlpha(110);
			t.setWidthF(1.0);
			painter -> setPen(t);
			painter -> setBrush(disc);
			painter -> setRenderHint(QPainter::Antialiasing, true);
			painter -> drawEllipse(c, keptMarkRadius, keptMarkRadius);
			painter -> setRenderHint(QPainter::Antialiasing, false);
			painter -> setBrush(Qt::NoBrush);
		}

		// dessin du point d'amarrage au conducteur en bleu
		// draw the docking point to the conductor in blue
		if (terminals) {
			t.setColor(m_hovered_color);
			painter -> setPen(t);
			painter -> setBrush(m_hovered_color);
			if (m_hovered) {
				painter -> setRenderHint(QPainter::Antialiasing, true);
				painter -> drawEllipse(QRectF(c.x() - 2.5, c.y() - 2.5, 5.0, 5.0));
			} else painter -> drawPoint(c);
		}
	}

		//A line of another medium ends here (joinsAnotherMedium()): the same
		//orange disc, the stem as it is; a mark, terminals drawn or not
	if (m_mixed_media && !low_zoom && !kept && (!diagram() || diagram()->drawWarnings())) {
		QColor disc = QET::Palette::signalColor();
		QPen ring(disc);
		ring.setWidthF(1.0);
		ring.setCosmetic(t.isCosmetic());
		disc.setAlpha(110);
		painter -> setPen(ring);
		painter -> setBrush(disc);
		painter -> setRenderHint(QPainter::Antialiasing, true);
		painter -> drawEllipse(c, keptMarkRadius, keptMarkRadius);
		painter -> setRenderHint(QPainter::Antialiasing, false);
		painter -> setBrush(Qt::NoBrush);
	}

		//The mark of the connection of a nozzle: part of the drawing, at any
		//zoom and on paper
	if (drawsOwnMark()) {
		drawConnectionMark(painter, options ? options->levelOfDetailFromTransform(painter->worldTransform())
											: 1.0);
	}

		//Two sizes where this nozzle is placed against another one: the
		//orange diamond a pipe draws at its ends, on the screen only
	if (diagram() && diagram()->drawWarnings() && marksContactGap()) {
		const QColor orange = QET::Palette::signalColor();
		QPen pen(orange);
		pen.setCosmetic(true);
		painter->setPen(pen);
		painter->setBrush(orange);
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->drawPolygon(QPolygonF({c + QPointF(0, -6), c + QPointF(6, 0),
										c + QPointF(0, 6), c + QPointF(-6, 0)}));
		painter->setBrush(Qt::NoBrush);
	}

	//Draw help line if needed,
	if (diagram() && m_draw_help_line)
	{
		//Draw the help line with same orientation of terminal
		//Only if there isn't docked conductor
		if (conductors().isEmpty())
		{
			if (!m_help_line)
				m_help_line = new QGraphicsLineItem(this);
			QPen pen;
			pen.setColor(Qt::darkBlue);
			pen.setCosmetic(!electrical); // one pixel at any zoom

			QLineF line(HelpLine());

			if (diagram() -> project() -> autoConductor())
			{
				Terminal *t = alignedWithTerminal();
					//green: these two would be wired automatically, which
					//never joins two media
				if (t && sameMediumAs(t))
				{
					line.setP2(t -> dockConductor());
					pen.setColor(Qt::darkGreen);
				}
			}

			//Map the line (in scene coordinate) to m_help_line coordinate
			line.setP1(m_help_line -> mapFromScene(line.p1()));
			line.setP2(m_help_line -> mapFromScene(line.p2()));
			m_help_line -> setPen(pen);
			m_help_line -> setLine(line);
		}

		//Draw the help line perpendicular to the terminal. Not with the
		//crosshair: it already crosses the folio through the terminal
		//nearest the mouse, and lines through the other terminals beside
		//it only blur where the symbol lands
		if (DiagramView::crosshairShown())
		{
			delete m_help_line_a;
			m_help_line_a = nullptr;
		}
		else
		{
		if (!m_help_line_a)
		{
			m_help_line_a = new QGraphicsLineItem(this);
			QPen pen;
			pen.setColor(Diagram::background_color == Qt::darkGray ? Qt::lightGray : Qt::darkGray);
			pen.setCosmetic(!electrical);
			m_help_line_a -> setPen(pen);
		}

		QRectF rect = diagram() -> border_and_titleblock.insideBorderRect();
		QLineF line;

		if (Qet::isHorizontal(orientation()))
		{
			line.setP1(QPointF(dockConductor().x(), rect.topLeft().y()));
			line.setP2(QPointF(dockConductor().x(), rect.bottomLeft().y()));
		}
		else
		{
			line.setP1(QPointF(rect.topLeft().x(), dockConductor().y()));
			line.setP2(QPointF(rect.topRight().x(), dockConductor().y()));
		}

			//Map the line (in scene coordinate) to m_help_line_a coordinate
		line.setP1(m_help_line_a -> mapFromScene(line.p1()));
		line.setP2(m_help_line_a -> mapFromScene(line.p2()));
		m_help_line_a -> setLine(line);
		}
	}

	// Draw label if show_name is enabled and terminal names are allowed
	const QString display_name = labelText();
		// A small image of a folio keeps the texts its paper would have
	const bool on_screen = painter->device()
			&& painter->device()->devType() == QInternal::Widget;
	if ((!low_zoom || !on_screen) && d->m_show_name && !display_name.isEmpty()
		&& labelIsDrawn()) {
		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setRenderHint(QPainter::TextAntialiasing, true);
		const QFont label_font = labelFont();
		painter->setFont(label_font);
		painter->setPen(d->m_label_color);

			// A nozzle writes its name and its size beside its pipe, as the
			// pipe leaves on the sheet (step 5l-1o): the place, the
			// alignment and the rotation the symbol gives are not read
		if (d->m_medium == TerminalData::Pipe) {
			const QFontMetrics metrics(label_font);
			const QString name_text = name();
			const QString size_text = sizeLabelText();
			const TerminalData::NozzleLabels labels = nozzleLabelsFor(
						name_text.isEmpty() ? QSizeF() : TerminalData::labelSize(metrics, name_text),
						size_text.isEmpty() ? QSizeF() : TerminalData::labelSize(metrics, size_text));
			painter->save();
			painter->setTransform(nozzleLabelFrame(labels.rotation), true);
			for (const auto &[rect, text] : {std::pair{labels.name, name_text},
											 std::pair{labels.size, size_text}}) {
				if (text.isEmpty()) {
					continue;
				}
				if (d->m_label_frame) {
					painter->drawRect(rect.adjusted(-1, -1, 1, 1));
				}
				painter->drawText(rect, static_cast<int>(Qt::AlignLeft | Qt::AlignTop), text);
			}
			painter->restore();
			painter->restore();
			return;
		}

		QPointF label_pos = d->m_pos + d->m_label_pos;
		QFontMetrics fm(label_font);
		QSizeF text_size = TerminalData::labelSize(fm, display_name);

			// When the element mirrors its symbol, or turns it in a project
			// that keeps symbol texts horizontal, undo that on the name
			// about the centre of its box, in the frame it is drawn in
			// (turned by label_rotation): its box stays where the element
			// puts it, but it reads as in the symbol (Element::keepReadable())
		const Element *element = qgraphicsitem_cast<Element *>(parentItem());
		const QTransform texts_transform = element ? element->symbolTextsTransform()
												   : QTransform();
		auto keep_readable = [painter, &texts_transform](const QRectF &rect, qreal label_rotation) {
			if (texts_transform.isIdentity()) return;
			const QTransform undo = QTransform().rotate(label_rotation)
									* texts_transform.inverted()
									* QTransform().rotate(-label_rotation);
			const QPointF c = rect.center();
			painter->setTransform(QTransform::fromTranslate(-c.x(), -c.y())
								  * undo
								  * QTransform::fromTranslate(c.x(), c.y()), true);
		};

		if (!qFuzzyIsNull(d->m_label_rotation)) {
			painter->save();
			painter->translate(label_pos);
			painter->rotate(d->m_label_rotation);

			qreal rx = 0, ry = 0;
			if (d->m_label_halignment & Qt::AlignLeft) rx = 0;
			else if (d->m_label_halignment & Qt::AlignHCenter) rx = -text_size.width() / 2.0;
			else if (d->m_label_halignment & Qt::AlignRight) rx = -text_size.width();

			if (d->m_label_valignment & Qt::AlignTop) ry = 0;
			else if (d->m_label_valignment & Qt::AlignVCenter) ry = -text_size.height() / 2.0;
			else if (d->m_label_valignment & Qt::AlignBottom) ry = -text_size.height();

			QRectF text_rect(QPointF(rx, ry), text_size);
			keep_readable(text_rect, d->m_label_rotation);
			painter->drawText(text_rect, static_cast<int>(d->m_label_halignment | d->m_label_valignment), display_name);
			painter->restore();
		} else {
			qreal dx = 0, dy = 0;
			if (d->m_label_halignment & Qt::AlignLeft) dx = 0;
			else if (d->m_label_halignment & Qt::AlignHCenter) dx = -text_size.width() / 2.0;
			else if (d->m_label_halignment & Qt::AlignRight) dx = -text_size.width();

			if (d->m_label_valignment & Qt::AlignTop) dy = 0;
			else if (d->m_label_valignment & Qt::AlignVCenter) dy = -text_size.height() / 2.0;
			else if (d->m_label_valignment & Qt::AlignBottom) dy = -text_size.height();

			QRectF text_rect(label_pos + QPointF(dx, dy), text_size);
			keep_readable(text_rect, 0);
			if (d->m_label_frame) {
				painter->drawRect(text_rect.adjusted(-1, -1, 1, 1));
			}
			painter->drawText(text_rect, static_cast<int>(d->m_label_halignment | d->m_label_valignment), display_name);
		}
	}

	painter -> restore();
}

/**
	@brief Terminal::drawHelpLine
	@param draw : true, display the help line
	false, hide it.
*/
void Terminal::drawHelpLine(bool draw)
{
	if (draw && !DiagramView::terminalHelpLinesShown()) draw = false;
	if (m_draw_help_line == draw) return;

	m_draw_help_line = draw;

	if (!draw)
	{
		if (m_help_line)
		{
			delete m_help_line;
			m_help_line = nullptr;
		}
		if (m_help_line_a)
		{
			delete m_help_line_a;
			m_help_line_a = nullptr;
		}
	}
}

/**
	@brief Terminal::HelpLine
	@return a line with coordinate P1 the dock point of conductor
	and P2 the border of diagram, according to the orientation of terminal
	The line is in scene coordinate;
*/
QLineF Terminal::HelpLine() const
{
	QPointF scene_dock = dockConductor();
	QRectF  rect       = diagram() -> border_and_titleblock.insideBorderRect();

	QLineF line(scene_dock , QPointF());

		//Set the second point of line to the edge of diagram,
		//according with the orientation of this terminal
	switch (orientation())
	{
		case Qet::North:
			line.setP2(QPointF(scene_dock.x(), rect.top()));
			break;
		case Qet::East:
			line.setP2(QPointF(rect.right() , scene_dock.y()));
			break;
		case Qet::South:
			line.setP2(QPointF(scene_dock.x(), rect.bottom()));
			break;
		case Qet::West:
			line.setP2(QPointF(rect.left(), scene_dock.y()));
			break;
	}

	return line;
}

/**
	@brief Terminal::boundingRect
	@return Le rectangle (en precision flottante) delimitant la borne et ses alentours.
	The room of a nozzle holds the mark of any connection, drawn or not: the
	room does not change when the project draws another one.
*/
QRectF Terminal::boundingRect() const
{
	QRectF own = ownRect();
		//Room for the disc of isKeptByWire(), on any terminal the options
		//may hide (none is electrical: their room is as before), and for
		//the same disc on a terminal a line of another medium ends on
	if (!d->m_show_if.isEmpty() || m_mixed_media) {
		const qreal r = keptMarkRadius + 1;
		own = own.united(QRectF(d->m_pos - QPointF(r, r), QSizeF(2 * r, 2 * r)));
	}
	if (d->m_medium != TerminalData::Pipe) {
		return own;
	}
		//The largest mark, with its pen; behind the point, the diamond of
		//two sizes at a contact
	const qreal h = PipeConnection::markHalfHeight + 3;
	return own.united(markTransform().mapRect(QRectF(-7, -h, 16, 2 * h)));
}

/**
	@brief Terminal::shape
	Only the terminal itself takes the mouse, not its name: the name's
	box reaches over the terminals beside it, and the one on top took
	their clicks, so a terminal close to a named one could not be
	reached (bugtracker #349).
	A nozzle takes it on its texts too, each apart, the pipe between
	them staying the pipe's to click.
	@return the shape of the terminal, without its name
*/
QPainterPath Terminal::shape() const
{
	QPainterPath path;
	path.addRect(m_br);
	if (d->m_medium == TerminalData::Pipe && d->m_show_name) {
		for (const QRectF &text : nozzleLabelRooms()) {
			path.addRect(text);
		}
	}
	return path;
}

QList<QRectF> Terminal::nozzleLabelRooms() const
{
	const QString own_name = name();
	const QFontMetrics fm(labelFont());
		//The widest size it may write: "Ø 99999", or several DN a project
		//says equal, "DN 00/000"
	QSizeF size = TerminalData::labelSize(fm, PipeDiameter::outside(99999).text());
	size = size.expandedTo(TerminalData::labelSize(fm, QStringLiteral("DN 00/000")));
	const TerminalData::NozzleLabels labels = nozzleLabelsFor(
				own_name.isEmpty() ? QSizeF() : TerminalData::labelSize(fm, own_name), size);
	const QTransform frame = nozzleLabelFrame(labels.rotation);
	QList<QRectF> rooms{frame.mapRect(labels.size).adjusted(-2, -2, 2, 2)};
	if (!own_name.isEmpty()) {
		rooms << frame.mapRect(labels.name).adjusted(-2, -2, 2, 2);
	}
	return rooms;
}

/**
	@brief Terminal::ownRect
	See the declaration
*/
QRectF Terminal::ownRect() const {
		//A nozzle keeps room for the DN under its name: that DN comes and
		//goes with its pipe, which does not tell the scene
	const QString display_name = d->m_medium == TerminalData::Pipe
			? TerminalData::labelText(name(), PipeDiameter::outside(99999)) : name();
	if (!d->m_show_name || display_name.isEmpty()) {
		return m_br;
	}

		//A nozzle: its name and its size beside its pipe (step 5l-1o)
	if (d->m_medium == TerminalData::Pipe)
	{
		QRectF room = m_br;
		for (const QRectF &text : nozzleLabelRooms()) {
			room = room.united(text);
		}
		return room;
	}
	QFontMetrics fm(labelFont());
	QSizeF text_size = TerminalData::labelSize(fm, display_name);
	QPointF label_pos = d->m_pos + d->m_label_pos;

	qreal dx = 0, dy = 0;
	if (d->m_label_halignment & Qt::AlignLeft) dx = 0;
	else if (d->m_label_halignment & Qt::AlignHCenter) dx = -text_size.width() / 2.0;
	else if (d->m_label_halignment & Qt::AlignRight) dx = -text_size.width();

	if (d->m_label_valignment & Qt::AlignTop) dy = 0;
	else if (d->m_label_valignment & Qt::AlignVCenter) dy = -text_size.height() / 2.0;
	else if (d->m_label_valignment & Qt::AlignBottom) dy = -text_size.height();

		// A turned name is drawn turned about label_pos (see paint()),
		// so its box must be turned the same way to cover it
	QRectF label_rect;
	if (!qFuzzyIsNull(d->m_label_rotation)) {
		const QTransform t = QTransform::fromTranslate(label_pos.x(), label_pos.y())
							 .rotate(d->m_label_rotation);
		label_rect = t.mapRect(QRectF(QPointF(dx, dy), text_size));
	} else {
		label_rect = QRectF(label_pos + QPointF(dx, dy), text_size);
	}
	label_rect = label_rect.adjusted(-2, -2, 2, 2);

	return m_br.united(label_rect);
}

/**
	@brief Terminal::alignedWithTerminal
	If this terminal is aligned with an other terminal
	and is orientation is opposed return the other terminal
	else return nullptr
	@return
*/
Terminal* Terminal::alignedWithTerminal() const
{
	const QPointF symbolDock = mapToScene(dock_elmt_);
	const QLineF searchLine(symbolDock, HelpLine().p2());
	const Qet::Orientation facing = orientation();

	QPainterPath path;
	path.moveTo(symbolDock);
	path.lineTo(searchLine.p2());

	Terminal *nearest_terminal = nullptr;
	qreal nearest_distance = searchLine.length();
	for (QGraphicsItem *item : diagram()->items(path)) {
		auto *terminal = qgraphicsitem_cast<Terminal *>(item);
		if (!terminal || terminal->parentElement() == parent_element_ ||
			!Qet::isOpposed(facing, terminal->orientation()))
			continue;
		const QPointF otherSymbolDock = terminal->mapToScene(terminal->dock_elmt_);
		if (!QET::lineContainsPoint(searchLine, otherSymbolDock))
			continue;
		const qreal distance = QLineF(symbolDock, otherSymbolDock).length();
		if (!nearest_terminal || distance < nearest_distance) {
			nearest_distance = distance;
			nearest_terminal = terminal;
		}
	}

	return nearest_terminal;
}

/**
	@brief Terminal::hoverEnterEvent
	Gere l'entree de la souris sur la zone de la Borne.
*/
void Terminal::hoverEnterEvent(QGraphicsSceneHoverEvent *)
{
	if (m_conductors_list.isEmpty() && isHiddenByOptions())
		return;
	showToolTip();
	m_hovered = true;
	update();
}

/**
	@brief Terminal::hoverMoveEvent
	Gere les mouvements de la souris sur la zone de la Borne.
*/
void Terminal::hoverMoveEvent(QGraphicsSceneHoverEvent *) {}

/**
	@brief Terminal::hoverLeaveEvent
	Gere le fait que la souris sorte de la zone de la Borne.
*/
void Terminal::hoverLeaveEvent(QGraphicsSceneHoverEvent *)
{
	m_hovered = false;
	update();
}

namespace {
		//With live automatic connections, AutoConnect lays the wires: the
		//user steers them with the symbols, a corner, a T-junction or an
		//interruption point, and draws none of their own
	bool wiredAutomatically(const Terminal *terminal)
	{
		return AutoConnect::isOn(terminal->diagram());
	}
}

/**
	@brief Terminal::mousePressEvent
	Gere le fait qu'on enfonce un bouton de la souris sur la Borne.
	@param e L'evenement souris correspondant
*/
void Terminal::mousePressEvent(QGraphicsSceneMouseEvent *e)
{
	if (wiredAutomatically(this)
			|| (m_conductors_list.isEmpty() && isHiddenByOptions())) {
		e->ignore();
		return;
	}
	if (Diagram *diag = diagram()) {
		diag -> setConductorStart(mapToScene(QPointF(d->m_pos)));
		diag -> setConductorStop(e -> scenePos());
		diag -> setConductor(true);
		//setCursor(Qt::CrossCursor);
	}
}

namespace {
	/**
		@return the topmost terminal at @p pos of @p diagram, or nullptr.
		A wire ending on a terminal is drawn over it, so the topmost item
		there is often that wire, not the terminal.
		A line of a P&ID drawn from @p from, where several terminals share
		the point (the nozzle and the signal terminal of a blind flange, back
		to back, against the nozzle of a valve): the one @p from may be
		linked to, of its medium first (a pipe to the nozzle, a signal line
		to the signal terminal), then the one a process connection may end
		on; none of them, the first as before (step 10-d-1). A terminal is
		drawn from its point inwards, so two of them back to back lie
		either side of their point: those which share the point of one
		under the pointer are looked at too. A wire always takes the first:
		nothing changes for it.
	*/
	Terminal *terminalUnder(Diagram *diagram, const QPointF &pos, Terminal *from = nullptr)
	{
			//A free terminal the options of its symbol hide is not there
		auto shown = [](const Terminal *terminal) {
			return terminal && !(terminal->conductors().isEmpty() && terminal->isHiddenByOptions());
		};
		QList<Terminal *> found;
		for (QGraphicsItem *item : diagram->items(pos)) {
			auto *terminal = qgraphicsitem_cast<Terminal *>(item);
			if (!shown(terminal))
				continue;
			if (!from || from->medium() == TerminalData::Electrical)
				return terminal;
			found << terminal;
		}
		const qreal same = 0.5;
		const int under = found.size();
		for (int i = 0 ; i < under ; ++i) {
			const QPointF dock = found.at(i)->dockConductor();
			const QRectF area(dock.x() - same, dock.y() - same, 2 * same, 2 * same);
			for (QGraphicsItem *item : diagram->items(area)) {
				auto *terminal = qgraphicsitem_cast<Terminal *>(item);
				if (shown(terminal) && !found.contains(terminal)
					&& QLineF(terminal->dockConductor(), dock).length() < same)
					found << terminal;
			}
		}
		Terminal *process = nullptr;
		for (Terminal *terminal : std::as_const(found)) {
			if (terminal != from && from->sameMediumAs(terminal) && from->canBeLinkedTo(terminal))
				return terminal;
			if (!process && PidProcessConnection::mayJoin(from, terminal))
				process = terminal;
		}
		if (process)
			return process;
		return found.isEmpty() ? nullptr : found.first();
	}

	/**
		@return the terminal a process connection drawn from @p from would
		end on near @p scene_pos, as with the tool "Draw a pipe"
		(PidProcessConnection::endNear()): a free nozzle or a free end from
		a signal terminal, a signal terminal from a nozzle; nullptr for none,
		and for a wire
	*/
	Terminal *processEndNear(Terminal *from, const QPointF &scene_pos, qreal radius)
	{
		if (from->medium() == TerminalData::Electrical || !from->diagram()) {
			return nullptr;
		}
		return PidProcessConnection::endNear(from->diagram(), scene_pos, radius, from);
	}

		//The tee of a drag from a nozzle, fitted on the pipe under the
		//pointer to show the route of the branch, never placed: built at
		//the first need of a drag, deleted at its release
	Element *drag_tee = nullptr;
	const Diagram *drag_tee_diagram = nullptr;

	void dropDragTee()
	{
		delete drag_tee;
		drag_tee = nullptr;
		drag_tee_diagram = nullptr;
	}

		//The free end a drag from a nozzle would take up, hidden while the
		//preview reaches it (PidFreeEnd, 5l-1p-quater)
	QPointer<Terminal> drag_concealed;

	void concealForDrag(Terminal *nozzle)
	{
		if (drag_concealed == nozzle) return;
		if (drag_concealed) PidFreeEnd::conceal(drag_concealed, false);
		drag_concealed = nozzle;
		if (nozzle) PidFreeEnd::conceal(nozzle, true);
	}

		/// Whether a drag from @p from released on @p to takes up a line at
		/// its free end (PidFreeEnd::mayJoin()), as the tool "Draw a pipe"
		/// does: from a free nozzle to a free end, from a free end to a free
		/// nozzle, which moves the end of its pipe there, from a free end to
		/// another, which makes two lines one (step 10-h E3, choices of the
		/// user of 07/12)
	bool takesUp(const Terminal *from, const Terminal *to)
	{
		return from && from->medium() == TerminalData::Pipe && PidFreeEnd::mayJoin(from, to);
	}

		/// The free end a drag which takes up a line hides (takesUp()): the
		/// one it is released on, else the one it starts from
	Terminal *freeEndOf(Terminal *from, Terminal *to)
	{
		return PidFreeEnd::pipeOf(to) ? to : from;
	}

	/**
		@return the route of the branch a release at @p scene_pos would
		draw from @p nozzle to a tee on the pipe there (PidTee::branchFrom()),
		carried on to the middle of the tee; empty when it would draw none
	*/
	QList<QPointF> teeRoute(Terminal *nozzle, const QPointF &scene_pos)
	{
		Diagram *diagram = nozzle->diagram();
		if (!diagram || diagram->isReadOnly() || !PidTee::isSet(diagram)
			|| nozzle->medium() != TerminalData::Pipe || !nozzle->parentElement()
			|| !nozzle->hasRoomForWire()) {
			return {};
		}
		const PidTee::Spot spot = PidTee::spotAt(diagram, scene_pos);
		if (!spot.isValid()) return {};
		if (drag_tee_diagram != diagram) {
			dropDragTee();
			drag_tee = PidTee::build(diagram, nullptr, false);
			drag_tee_diagram = diagram;
		}
		if (!drag_tee) return {};
		const Terminal *out = PidTee::fit(drag_tee, spot,
										  PidTee::branchFacing(spot, nozzle->dockConductor()));
		if (!out) return {};
		QList<QPointF> route = Conductor::defaultRoute(nozzle->dockConductor(), nozzle->orientation(),
													   out->dockConductor(), out->orientation(),
													   PipeConnection::pipeExit);
			//The tee is not drawn: the line goes on, straight, to the pipe it cuts
		const QPointF middle = PidTee::middleOf(drag_tee);
		if (!middle.isNull()) route.append(middle);
		return route;
	}
}

/**
	@brief Terminal::mouseMoveEvent
	Gere le fait qu'on bouge la souris sur la Borne.
	@param e L'evenement souris correspondant
*/
void Terminal::mouseMoveEvent(QGraphicsSceneMouseEvent *e)
{
	// pendant la pose d'un conducteur, on adopte un autre curseur
	//setCursor(Qt::CrossCursor);

	// d'un mouvement a l'autre, il faut retirer l'effet hover de la borne precedente
	if (m_previous_terminal) {
		if (m_previous_terminal == this) m_hovered = true;
		else m_previous_terminal -> m_hovered = false;
		m_previous_terminal -> m_hovered_color = m_previous_terminal -> neutralColor;
		m_previous_terminal -> update();
	}

	Diagram *diag = diagram();
	if (!diag) return;
	// si la scene est un Diagram, on actualise le poseur de conducteur
	diag -> setConductorStop(e -> scenePos());

	// on recupere la liste des qgi sous le pointeur
	QList<QGraphicsItem *> qgis = diag -> items(e -> scenePos());

	/* le qgi le plus haut
	   = le poseur de conductor
	   = le premier element de la liste
	   = la liste ne peut etre vide
	   = on prend le deuxieme element de la liste
	*/
	Q_ASSERT_X(!(qgis.isEmpty()), "Terminal::mouseMoveEvent", "La liste d'items ne devrait pas etre vide");

		//The first terminal under the pointer, even under the end of a
		//wire already on it: the wire is drawn over the terminal
	Terminal *other_terminal = qgis.size() > 1 ? terminalUnder(diag, e->scenePos(), this)
											   : nullptr;
	if (!other_terminal)
	{
			//Not on a terminal: a pipe is caught by a free nozzle nearby,
			//or a free end it takes up, and the preview shows where it goes
		other_terminal = magnetTarget(e->scenePos(), magnetSceneRadius(e));
		if (!other_terminal && medium() == TerminalData::Pipe && !PidFreeEnd::pipeOf(this)) {
			other_terminal = PidFreeEnd::nozzleNear(diag, e->scenePos(), magnetSceneRadius(e), this);
		}
			//or by the end of a process connection (10-d-1)
		if (!other_terminal) {
			other_terminal = processEndNear(this, e->scenePos(), magnetSceneRadius(e));
		}
		if (!other_terminal) {
			concealForDrag(nullptr);
				//A pipe over a pipe: the route to the tee a release would
				//put there; elsewhere the straight line
			if (medium() == TerminalData::Pipe) {
				diag->setConductorRoute(teeRoute(this, e->scenePos()));
			} else if (medium() == TerminalData::Signal) {
					//A signal line off any terminal: the straight line again
				diag->setConductorRoute({});
			}
			return;
		}
		diag->setConductorStop(other_terminal->dockConductor());
	}
	m_previous_terminal = other_terminal;

		//A free end taken up: allowed, hidden, the route on along the line
	if (takesUp(this, other_terminal)) {
		concealForDrag(freeEndOf(this, other_terminal));
		other_terminal->m_hovered_color = allowedColor;
		other_terminal->m_hovered = true;
		other_terminal->update();
		diag->setConductorStop(other_terminal->dockConductor());
		diag->setConductorRoute(PidFreeEnd::route(this, other_terminal));
		return;
	}
	concealForDrag(nullptr);

		//A signal terminal and the process: a process connection, as the
		//tool "Draw a pipe" draws it (10-d-1); allowed, a thin line which
		//leaves a free end past it, out of the blind flange which closes it
	if (PidProcessConnection::mayJoin(this, other_terminal) && !wiredAutomatically(other_terminal)) {
		other_terminal->m_hovered_color = allowedColor;
		other_terminal->m_hovered = true;
		other_terminal->update();
		diag->setConductorRoute(Conductor::defaultRoute(dockConductor(),
														PidProcessConnection::wayOut(this),
														other_terminal->dockConductor(),
														PidProcessConnection::wayOut(other_terminal),
														0, Conductor::turnsAtTerminals(diag)));
		return;
	}

	// s'il s'agit d'une borne, on lui applique l'effet hover approprie
	if (!canBeLinkedTo(other_terminal) || wiredAutomatically(other_terminal)) {
		other_terminal -> m_hovered_color = forbiddenColor;
	} else if (other_terminal -> conductorsCount()) {
			//orange: allowed, but worth a look (the terminal is already
			//wired)
		other_terminal -> m_hovered_color = warningColor;
	} else {
		other_terminal -> m_hovered_color = allowedColor;
	}

	other_terminal -> m_hovered = true;
	other_terminal -> update();

		//A pipe shows the route a release would give it, bends included
		//(Conductor::defaultRoute()), and so does a signal line, which
		//leaves its terminals as a wire does; a wire keeps the straight line
	if (medium() == TerminalData::Pipe || medium() == TerminalData::Signal) {
		const bool linked = canBeLinkedTo(other_terminal) && !wiredAutomatically(other_terminal);
		const qreal exit_room = medium() == TerminalData::Pipe ? PipeConnection::pipeExit : 0;
		diag->setConductorRoute(linked ? Conductor::defaultRoute(dockConductor(), orientation(),
																 other_terminal->dockConductor(),
																 other_terminal->orientation(),
																 exit_room, Conductor::turnsAtTerminals(diag))
									   : QList<QPointF>());
	}
}


/**
	@brief Terminal::mouseReleaseEvent
	@param e
*/
void Terminal::mouseReleaseEvent(QGraphicsSceneMouseEvent *e)
{
	m_previous_terminal = nullptr;
	m_hovered_color     = neutralColor;
	dropDragTee();
	concealForDrag(nullptr);

	if (!diagram()) return;

	//Stop conductor preview
	diagram() -> setConductor(false);

		//The terminal under the cursor, even when the end of a wire
		//already on it is drawn over it
	Terminal *other_terminal = terminalUnder(diagram(), e->scenePos(), this);
		//else a pipe is caught by a free nozzle nearby (magnetTarget()),
		//or by a free end it takes up
	if (!other_terminal) {
		other_terminal = magnetTarget(e->scenePos(), magnetSceneRadius(e));
	}
	if (!other_terminal && medium() == TerminalData::Pipe && !PidFreeEnd::pipeOf(this)) {
		other_terminal = PidFreeEnd::nozzleNear(diagram(), e->scenePos(), magnetSceneRadius(e), this);
	}
		//or by the end of a process connection (10-d-1)
	if (!other_terminal) {
		other_terminal = processEndNear(this, e->scenePos(), magnetSceneRadius(e));
	}
		//The line taken up at its free end: one pipe, its route and data kept
	if (takesUp(this, other_terminal)) {
		other_terminal->m_hovered_color = neutralColor;
		other_terminal->m_hovered = false;
		other_terminal->update();
			//What was set aside, and the size given to the pipes without one
			//of the line (step 10-h E3)
		QString message;
		if (PidFreeEnd::carryOn(this, other_terminal, &message) && !message.isEmpty()) {
			QToolTip::showText(e->screenPos(), PidToolTip::wrapped(message));
		}
		return;
	}
	if (!other_terminal)
	{
			//A pipe released on a pipe: a tee there, when the project has
			//one (PidTee); a wire, or a nozzle without, does nothing
		QString refusal;
		QStringList notes;
		if (PidTee::branchFrom(this, e->scenePos(), &refusal, &notes)) {
			if (!refusal.isEmpty()) {
				QToolTip::showText(e->screenPos(), refusal);
			} else if (!notes.isEmpty()) {
					//What the new pipe has other than the "P&ID data"
					//toolbar, as a pipe dragged between two nozzles
				QToolTip::showText(e->screenPos(), PidToolTip::wrapped(notes.join(QLatin1Char('\n'))));
			}
		}
		return;
	}

	other_terminal -> m_hovered_color = neutralColor;
	other_terminal -> m_hovered       = false;

	if (wiredAutomatically(other_terminal))
		return;

		//A signal terminal and the process, whichever end the drag started
		//from: a process connection, as the tool "Draw a pipe" draws it,
		//never a pipe between a bubble and a nozzle (P&ID, 10-d-1)
	if (PidProcessConnection::mayJoin(this, other_terminal))
	{
		other_terminal->update();
		QString message;
		PidProcessConnection::draw(this, other_terminal, &message);
		if (!message.isEmpty()) {
			QToolTip::showText(e->screenPos(), PidToolTip::wrapped(message));
		}
		return;
	}

		//A click on a nozzle which has its pipe asks for no other
	if (other_terminal == this && medium() == TerminalData::Pipe)
		return;

	//We stop her if we can't link this terminal with other terminal
	if (!canBeLinkedTo(other_terminal))
	{
			//Say why when it is the wire limit (discussion #1158): a red
			//terminal alone does not tell the user what to do instead.
			//(not a terminal the options of its symbol hide: it is not full)
		const Terminal *full = !hasRoomForWire() && !isHiddenByOptions() ? this
							 : !other_terminal->hasRoomForWire()
							   && !other_terminal->isHiddenByOptions() ? other_terminal
							 : nullptr;
		const bool wire_to_nozzle = !sameMediumAs(other_terminal)
				&& medium() != TerminalData::Signal
				&& other_terminal->medium() != TerminalData::Signal;
		if (wire_to_nozzle) {
			QToolTip::showText(e->screenPos(),
							   tr("A wire cannot be connected to a nozzle: a nozzle takes a pipe.",
								  "connection refused between an electrical terminal and a nozzle"));
		} else if (full && full->medium() == TerminalData::Pipe) {
			QToolTip::showText(e->screenPos(),
							   tr("This nozzle is already connected: a nozzle takes one pipe. "
								  "Draw a branch on the pipe instead.",
								  "pipe refused by a nozzle already connected"));
		} else if (!sameMediumAs(other_terminal)) {
			QToolTip::showText(e->screenPos(),
							   tr("A line joins two terminals of the same medium: "
								  "these connect different media (%1, %2).",
								  "connection refused between terminals of different media")
							   .arg(mediumName(medium()), mediumName(other_terminal->medium())));
		} else if (full) {
			QToolTip::showText(e->screenPos(),
							   tr("This terminal already has %n conductors, the project's "
								  "limit. Add a terminal to connect one more conductor.",
								  "wire refused by the wires-per-terminal limit",
								  full->wireLimit()));
		}
		return;
	}

		//A pipe which gave its size to the pipes without one of its line
		//says so (P&ID, step 10-h E3)
	QStringList notes;
	connectTo(other_terminal, &notes);
	if (!notes.isEmpty()) {
		QToolTip::showText(e->screenPos(), PidToolTip::wrapped(notes.join(QLatin1Char('\n'))));
	}
}

/**
	@brief Terminal::connectTo
	What a release of the mouse on @p other_terminal does once it may be
	linked to this terminal: a conductor between them, with the properties
	of its potential or a number of its own, in one undo step. Shared by
	the drag of the folio and the pipe drawing tool.
	@param other_terminal : where the conductor ends
	@param notes : receives what is said of a pipe which gave the size it
	took to the pipes without one of its line, in the same step (P&ID, step
	10-h E3, FillUnsizedPipesCommand::fromNewPipe())
	@return the new conductor, nullptr when they may not be linked
*/
Conductor *Terminal::connectTo(Terminal *other_terminal, QStringList *notes)
{
	if (!diagram() || !other_terminal || !canBeLinkedTo(other_terminal)) {
		return nullptr;
	}

	//Create conductor
	Conductor *new_conductor = new Conductor(this, other_terminal);
		//P&ID: what the "P&ID data" toolbar sets fills what its line leaves
		//empty, before its size goes to its line (step 9b-2a)
	PidNextPipe::giveTo(new_conductor, notes);
		//To or from the signal terminal of a closure: a process connection,
		//whatever the type the line would take (P&ID, 6b-3c2)
	if (new_conductor->medium() == TerminalData::Signal) {
		for (const Terminal *end : {static_cast<const Terminal *>(this),
									static_cast<const Terminal *>(other_terminal)}) {
			if (end->medium() == TerminalData::Signal && end->parentElement()
				&& end->parentElement()->isClosure()) {
				ConductorProperties process = new_conductor->properties();
				process.m_signal.signal_type = SignalProperties::ProcessConnection;
				new_conductor->setProperties(process);
				break;
			}
		}
	}

	//Get all conductors at the same potential of new conductors
	QSet <Conductor *> conductors_list = new_conductor->relatedPotentialConductors();

	//Compare the properties of every conductors stored in conductors_list,
	//if every conductors properties is equal, we use this properties for the new conductor.
	ConductorProperties others_properties;
	bool use_properties = false;
	if (!conductors_list.isEmpty())
	{
		use_properties = true;
		others_properties = (*conductors_list.begin())->properties();
		foreach (Conductor *conductor, conductors_list) {
				//The block of a global overwrite marks one wire and
				//never travels: it may not keep this comparison from
				//seeing that the wires hold the same properties
			if (!conductor->properties().sameValuesAs(others_properties))
				use_properties = false;
		}
	}


	QUndoCommand *undo = new QUndoCommand();
	QUndoCommand *aic = new AddGraphicsObjectCommand(new_conductor, diagram(), QPointF(), undo);
	undo->setText(aic->text());

	if (use_properties)
	{
		Conductor *other = conductors_list.values().first();
		new_conductor->replaceSequenceNum(other->sequenceNum());
			//A new conductor is never born blocking
		ConductorProperties inherited = others_properties.withoutBlock();
			//Nor the section a cable gives its core: the new wire is no core
		inherited.dropCableSection();
		new_conductor->setProperties(inherited);
	}
	else
	{
			//This side of a function separated terminal element holds no
			//wire to take anything from: what the separation lets through
			//comes from the other side of it (@see
			//Conductor::applySeparatedNodePropertiesIfEmpty)
		new_conductor->applySeparatedNodePropertiesIfEmpty();
		new_conductor->applyNextPotentialType();
		//Autonum it
		ConductorAutoNumerotation can (new_conductor, diagram(), undo);
		can.numerate();
	}
		//A pipe which took a size gives it to the pipes without one of its
		//line, in this step (P&ID; nothing for a wire)
	FillUnsizedPipesCommand::fromNewPipe(new_conductor, undo, notes);
	//Add undo command to the parent diagram
	diagram() -> undoStack().push(undo);
	if (use_properties)
	{
		Conductor *other = conductors_list.values().first();
		ConductorProperties inherited = other->properties().withoutBlock();
		inherited.dropCableSection();
		new_conductor->setProperties(inherited);
	}
	return new_conductor;
}

/**
	@brief Terminal::showHover
	@param hovered : whether the terminal is drawn as hovered
	@param color : the color of the effect
*/
void Terminal::showHover(bool hovered, const QColor &color)
{
	m_hovered = hovered;
	m_hovered_color = color;
	update();
}

/**
	@brief Terminal::updateConductor
	Update the path of conductor docked to this terminal
*/
void Terminal::updateConductor()
{
	foreach (Conductor *conductor, m_conductors_list)
		conductor->updatePath();
}

/**
	@brief Terminal::isLinkedTo
	@param other_terminal Autre borne
	@return true si cette borne est reliee a other_terminal, false sion
*/
bool Terminal::isLinkedTo(Terminal *other_terminal) {
	if (other_terminal == this) return(false);

	bool already_linked = false;
	foreach (Conductor *c, m_conductors_list) {
		if (c -> terminal1 == other_terminal || c -> terminal2 == other_terminal) {
			already_linked = true;
			break;
		}
	}
	return(already_linked);
}

/**
	@brief Terminal::canBeLinkedTo
	Checking if the terminal can be linked to \p other_terminal or not
	Reasons for not linable:
	 - \p other_terminal is this terminal
	 - this terminal is already connected to \p other_terminal
	 - either terminal already has as many wires as the project allows,
	   or is a nozzle with its pipe
	 - they connect different media
	@param other_terminal
	@return true if this terminal can be linked to other_terminal,
	otherwise false
*/
bool Terminal::canBeLinkedTo(Terminal *other_terminal)
{
	if (other_terminal == this || isLinkedTo(other_terminal))
		return false;

		//A pair cross-reference is a drawing only: its contact is wired
		//where it really stands (@sa Element::pairOf())
	if ((parentElement() && parentElement()->isPairRepresentation())
		|| (other_terminal->parentElement() && other_terminal->parentElement()->isPairRepresentation()))
		return false;

	if (!hasRoomForWire() || !other_terminal->hasRoomForWire())
		return false;

	if (!sameMediumAs(other_terminal))
		return false;

	return true;
}

/**
	@brief Terminal::sameMediumAs
	@param other
	@return true if this terminal and @p other connect the same medium
	(TerminalData::Medium): two electrical terminals, two nozzles... A new
	line joins no others; one of an older file stays as it is.
*/
bool Terminal::sameMediumAs(const Terminal *other) const
{
	return other && d->m_medium == other->d->m_medium;
}

/**
	@brief Terminal::magnetTarget
	Drawing a pipe at a low zoom, hitting a nozzle exactly is hard: a pipe
	drawn from this nozzle and released near another one, rather than on
	it, is caught by it. A signal line drawn from a signal terminal is
	caught the same way by another signal terminal. Only nozzles catch
	pipes and only signal terminals catch signal lines, so that the wires
	keep the behaviour they always had.
	@param scene_pos : where the mouse is, on the folio
	@param radius : how near, in units of the folio
	@return the terminal of the same medium nearest to @p scene_pos within
	@p radius that this one may be linked to (with room, of another symbol),
	or nullptr; always nullptr when this terminal is neither a nozzle nor a
	signal terminal
*/
Terminal *Terminal::magnetTarget(const QPointF &scene_pos, qreal radius)
{
	Diagram *parent_diagram = diagram();
	const bool catches = d->m_medium == TerminalData::Pipe || d->m_medium == TerminalData::Signal;
	if (!catches || !parent_diagram || radius <= 0) {
		return nullptr;
	}

	const QRectF area(scene_pos.x() - radius, scene_pos.y() - radius,
					  2 * radius, 2 * radius);
	Terminal *nearest = nullptr;
	qreal nearest_distance = 0;
	for (QGraphicsItem *item : parent_diagram->items(area))
	{
		Terminal *terminal = qgraphicsitem_cast<Terminal *>(item);
			//Not the other nozzles of its own symbol: released just off the
			//nozzle it starts from, a pipe would loop back to its symbol
			//From a free end, which holds its pipe: the nozzles it may take
			//its line on to (takesUp(), step 10-h E3)
		if (!terminal || terminal == this
				|| terminal->parentElement() == parentElement()
				|| !sameMediumAs(terminal)
				|| !(canBeLinkedTo(terminal)
					 || (PidFreeEnd::pipeOf(this) && takesUp(this, terminal)))) {
			continue;
		}
		const qreal distance = QLineF(scene_pos, terminal->dockConductor()).length();
		if (distance > radius) {
			continue;
		}
		if (!nearest || distance < nearest_distance) {
			nearest = terminal;
			nearest_distance = distance;
		}
	}
	return nearest;
}

/**
	@brief Terminal::wireLimit
	@return the most wires this terminal may take under its project's
	wiring rules (discussion #1158), 0 for no limit. A nozzle (a terminal
	of the pipe medium) takes one, whatever the rules: it is a single
	flange, and a branch is drawn on the pipe, not on the nozzle.
*/
int Terminal::wireLimit() const
{
	if (d->m_medium == TerminalData::Pipe) {
		return 1;
	}
		//The signal terminal of a closure: one process connection, from the
		//place of measure to its instrument (P&ID, 6b-3c2)
	if (d->m_medium == TerminalData::Signal && parentElement() && parentElement()->isClosure()) {
		return 1;
	}
	const Diagram *parent_diagram = diagram();
	if (!parent_diagram || !parent_diagram->project()) {
		return 0;
	}
	const Element *element = parentElement();
	const bool is_report = element
			&& (element->linkType() & (Element::NextReport | Element::PreviousReport));
	return WiringRules::limit(parent_diagram->project()->wiringRules(),
							  WiringRules::masterEnabled(),
							  is_report);
}

/**
	@brief Terminal::hasRoomForWire
	@return true if one more wire may be connected to this terminal
*/
bool Terminal::hasRoomForWire() const
{
	if (isHiddenByOptions()) {
		return false;
	}
	return WiringRules::hasRoom(wireLimit(), conductorsCount());
}

/**
	@brief Terminal::isHiddenByOptions
	A terminal may depend on the options of its symbol, as a part of its
	drawing does (attribute show_if, ElementOptions::isShown()): the signal
	terminal of a valve is there for a motor, not for a hand lever. A hidden
	terminal is still a terminal of the symbol (Change type keeps it), but it
	takes no new wire and, while free, is not drawn and lets the mouse through.
	A wire already connected stays, and so does the terminal it ends on.
	@return true if the options chosen for the element hide this terminal
*/
bool Terminal::isHiddenByOptions() const
{
	if (d->m_show_if.isEmpty()) {
		return false;
	}
	const Element *element = parentElement();
	return element && !ElementOptions::isShown(d->m_show_if, element->resolvedOptions());
}

/**
	@brief Terminal::isKeptByWire
	A terminal the options of its symbol hide while a wire is still
	connected to it: the wire stays (isHiddenByOptions()), but the symbol
	no longer draws what leads to it, so the folio marks it without
	blocking anything: an orange stem on the screen, and a word in the
	tool tip (the suction of a submersible pump set back to submerged, the
	signal terminal of a valve set back to a hand lever).
	@return true for such a terminal
*/
bool Terminal::isKeptByWire() const
{
	return !m_conductors_list.isEmpty() && isHiddenByOptions();
}

void Terminal::setOwnToolTip(const QString &text)
{
	m_own_tool_tip = text;
	showToolTip();
}

/**
	@brief Terminal::showToolTip
	The tool tip of the terminal, with the warning of isKeptByWire() when
	it applies: done again each time the mouse comes over the terminal,
	the options and the wires changing without it
*/
void Terminal::showToolTip()
{
	QString tip = m_own_tool_tip;
	if (isKeptByWire()) {
		tip += QLatin1Char('\n') + tr("Hidden by the options of its symbol: the line stays "
									  "connected, but the symbol no longer shows this terminal.");
	}
	if (m_mixed_media) {
		for (const Conductor *line : std::as_const(m_conductors_list)) {
			if (!isOfAnotherMedium(line)) continue;
			tip += QLatin1Char('\n') + tr("Different media: this terminal (%1) holds a line of "
										  "another medium (%2).",
										  "mark of a terminal joined to a line of another medium")
					.arg(mediumName(d->m_medium), mediumName(line->medium()));
		}
	}
	setToolTip(PidToolTip::wrapped(tip));
}

bool Terminal::takesPlaceOf(const Terminal *other) const
{
	return (!d->m_replaces.isEmpty() && d->m_replaces == other->baseName())
			|| (!other->replaces().isEmpty() && other->replaces() == baseName());
}

/**
	@brief Terminal::replacement
	A terminal hidden by the options of its symbol may have another terminal
	of the symbol in its place: the side terminal of an oval bubble, where
	the round one had its own. Either of the two names the other (attribute
	replaces), the same pair serving both ways. The wires of the hidden one
	go over to it when an option is changed (ChangeElementOptionsCommand).
	@return that terminal when it is shown; nullptr when there is none, or
	when this terminal is not hidden
*/
Terminal *Terminal::replacement() const
{
	if (!isHiddenByOptions()) {
		return nullptr;
	}
	const Element *element = parentElement();
	if (!element) {
		return nullptr;
	}
	for (Terminal *other : element->terminals())
	{
		if (other == this || other->isHiddenByOptions()) {
			continue;
		}
		if (takesPlaceOf(other)) {
			return other;
		}
	}
	return nullptr;
}

/**
	@brief Terminal::conductors
	@return La liste des conducteurs lies a cette borne
*/
QList<Conductor *> Terminal::conductors() const
{
	return(m_conductors_list);
}

/**
	@brief Terminal::toXml
	Methode d'export en XML
	@param doc Le Document XML a utiliser pour creer l'element XML
	@return un QDomElement representant cette borne
*/
QDomElement Terminal::toXml(QDomDocument &doc) const
{
	QDomElement qdo = doc.createElement("terminal");

	// for backward compatibility
	qdo.setAttribute("x", QString("%1").arg(dock_elmt_.x()));
	qdo.setAttribute("y", QString("%1").arg(dock_elmt_.y()));
	// end for backward compatibility

	qdo.setAttribute("orientation", d->m_orientation);
	return(qdo);
}

/**
	@brief Terminal::valideXml
	Permet de savoir si un element XML represente une borne
	@param terminal Le QDomElement a analyser
	@return true si le QDomElement passe en parametre est une borne, false sinon
*/
bool Terminal::valideXml(QDomElement &terminal)
{
	// verifie le nom du tag
	if (terminal.tagName() != "terminal") return(false);

	// verifie la presence des attributs minimaux
	if (!terminal.hasAttribute("x")) return(false);
	if (!terminal.hasAttribute("y")) return(false);
	if (!terminal.hasAttribute("orientation")) return(false);

	bool conv_ok;
		//QString::toDouble() accepts "nan"/"inf"/"-inf" and reports a
		//successful conversion for them, so conv_ok alone doesn't reject a
		//non-finite coordinate -- see the matching comment in
		//Element::valideXml().
	// parse l'abscisse
	double x = terminal.attribute("x").toDouble(&conv_ok);
	if (!conv_ok || !qIsFinite(x)) return(false);

	// parse l'ordonnee
	double y = terminal.attribute("y").toDouble(&conv_ok);
	if (!conv_ok || !qIsFinite(y)) return(false);

	// parse l'id
	terminal.attribute("id").toInt(&conv_ok);
	if (!conv_ok) return(false);

	// parse l'orientation
	int terminal_or = terminal.attribute("orientation").toInt(&conv_ok);
	if (!conv_ok) return(false);
	if (terminal_or != Qet::North
			&& terminal_or != Qet::South
			&& terminal_or != Qet::East
			&& terminal_or != Qet::West) return(false);

	// a ce stade, la borne est syntaxiquement correcte
	return(true);
}

/**
	@brief Terminal::fromXml
	Enables you to find out whether an XML element represents this terminal.
	Warning, the XML element is not checked
	Permet de savoir si un element XML represente cette borne. Attention,
	l'element XML n'est pas verifie
	@param terminal Le QDomElement a analyser / QDomElement to check
	@return true si la borne "se reconnait"
	(memes coordonnes, meme orientation), false sinon
	true, if the terminal ‘recognises’ itself (same coordinates,
	same orientation), false otherwise
*/
bool Terminal::fromXml(QDomElement &terminal)
{
	return (
		qFuzzyCompare(terminal.attribute("x").toDouble(), dock_elmt_.x()) &&
		qFuzzyCompare(terminal.attribute("y").toDouble(), dock_elmt_.y()) &&
		(terminal.attribute("orientation").toInt() == d->m_orientation)
	);
}

/**
	@brief Terminal::dockConductor
	@return the position, relative to the scene, of the docking point for
	conductors.
*/
QPointF Terminal::dockConductor() const
{
	return(mapToScene(d->m_pos));
}

/**
	@brief Terminal::diagram
	@return le Diagram auquel cette borne appartient,
	ou 0 si cette borne est independant
*/
Diagram *Terminal::diagram() const
{
	return(qobject_cast<Diagram *>(scene()));
}

/**
	@brief Terminal::parentElement
	@return L'element auquel cette borne est rattachee
*/
Element *Terminal::parentElement() const
{
	return(parent_element_);
}

QUuid Terminal::uuid() const
{
	return d->m_uuid;
}

/**
	@brief Terminal::setUuid
	Give this terminal the uuid of the terminal that replaces it in another
	definition of its symbol (see Element::changeLocation()), so that the
	conductors saved against it find it again when the project is reopened.
	@param uuid
*/
void Terminal::setUuid(const QUuid &uuid)
{
	d->m_uuid = uuid;
}

/**
	@brief Terminal::stableUuid
	An identity for this terminal that exists on every element, not only on
	those saved by a uuid-aware element editor.

	uuid() comes from the catalog .elmt definition and is empty for every
	element authored before that field existed -- which is most of the
	installed base. Anything keyed on uuid() alone therefore cannot see those
	elements at all.

	When there is no uuid, derive one from the terminal's local position and
	orientation inside its element. That is not an arbitrary choice: it is the
	same thing the project format itself uses to match a conductor back to a
	terminal ("each connection is made by using the local position of the
	terminal and a dynamic id" -- TerminalData::m_uuid). m_pos is the position
	read from the definition and is not touched by moving the element on the
	folio, so the result is stable across loads, saves and folio moves, and it
	is unique within an element except where a definition genuinely declares
	two terminals at the same point -- three cases in the whole example
	corpus. Opening a project gives every terminal of its symbols a uuid
	(TerminalUuids::fillMissing()), the same value for all but the second
	of such a pair, so in a project this is the fallback for terminals of a
	symbol imported since it was opened.

	Derived values are UUID v5 in a fixed namespace, so they are reproducible
	without being written to the file, and cannot collide with the v4 uuids
	the element editor generates.

	@return the terminal's own uuid when it has one, otherwise a derived one
*/
/**
	@brief Terminal::newUuid
	Give this terminal a brand new identity: a copied terminal carries
	the uuid of the one it was copied from, and two terminals of one
	name would have every end docked to one of them stolen by the other.
*/
void Terminal::newUuid()
{
	d->m_uuid = QUuid::createUuid();
}

QUuid Terminal::stableUuid() const
{
	if (!d->m_uuid.isNull()) {
		return d->m_uuid;
	}
	return derivedUuid();
}

/**
	@brief Terminal::derivedUuid
	The identity worked out from this terminal's local position and
	orientation, whether or not it carries a uuid of its own: the value
	stableUuid() gives when it has none, and the one a project gives it
	when it is opened (TerminalUuids::fillMissing()).

	Position and orientation only. The name is deliberately excluded: it
	is not stable across a save cycle -- QET rewrites a terminal named "_"
	as unnamed, which would silently change the identity of 1421 of
	industrial.qet's 1790 terminals on the first resave. It is also not
	needed: keying on geometry alone produces exactly the same number of
	collisions across the example corpus, and it means renaming a terminal
	does not change what it is.

	A second terminal at the same point with the same orientation gets the
	next occurrence (see setPlaceRank()), as TerminalUuids::fillMissing()
	gives it, so the two terminals of such a pair are told apart.
*/
QUuid Terminal::derivedUuid() const
{
	return TerminalUuids::derived(d->m_pos.x(),
								  d->m_pos.y(),
								  static_cast<int>(d->m_orientation),
								  m_place_rank);
}

/**
	@brief Terminal::setPlaceRank
	@param rank : how many terminals of the definition, before this one in
	document order, sit at the same point with the same orientation.
	Set by Element::parseTerminal().
*/
void Terminal::setPlaceRank(int rank)
{
	m_place_rank = rank;
}

QList<Terminal *> Terminal::runSiblings() const
{
	QList<Terminal *> siblings;
	if (d->m_medium != TerminalData::Pipe || !parent_element_) {
		return siblings;
	}
	const QStringList run = parent_element_->pipeRun();
	if (!run.contains(d->m_name)) {
		return siblings;
	}
	for (Terminal *terminal : parent_element_->terminals()) {
		if (terminal != this && terminal->medium() == TerminalData::Pipe
			&& run.contains(terminal->d->m_name)) {
			siblings << terminal;
		}
	}
	return siblings;
}

QList<Terminal *> Terminal::lineSiblings() const
{
	const QList<Terminal *> siblings = runSiblings();
		//A valve: the other nozzle, wherever it is
	if (siblings.size() < 2) {
		return siblings;
	}
		//A tee, a cross: the line goes on straight, a branch is another line
	QList<Terminal *> straight;
	for (Terminal *sibling : siblings) {
		if (Qet::isOpposed(orientation(), sibling->orientation())) {
			straight << sibling;
		}
	}
	return straight;
}

bool Terminal::followsPipe() const
{
	if (d->m_medium != TerminalData::Pipe || !parent_element_) {
		return false;
	}
	if (!runSiblings().isEmpty()) {
		return true;
	}
		//The only nozzle of a piece of pipe: a free end, a vent
	if (!parent_element_->followsPipes()) {
		return false;
	}
	for (const Terminal *terminal : parent_element_->terminals()) {
		if (terminal != this && terminal->medium() == TerminalData::Pipe) {
			return false;
		}
	}
	return true;
}

PipeDiameter Terminal::ownDiameter() const
{
	if (d->m_medium != TerminalData::Pipe || followsPipe()) {
		return PipeDiameter();
	}
	PipeDiameter given = d->m_diameter;
	if (parent_element_) {
		const NozzleDiameters own = parent_element_->nozzleDiameters();
		const auto it = own.constFind(d->m_name);
		if (it != own.constEnd()) {
			given = it.value();
		}
	}
		//A DN on a thread, or the reverse: by the fixed table
	return PipeConnection::fitted(connection(), given);
}

PipeConnection::Type Terminal::connection() const
{
	if (d->m_medium != TerminalData::Pipe) {
		return PipeConnection::Flange;
	}
	if (parent_element_) {
		const NozzleConnections own = parent_element_->nozzleConnections();
		const auto it = own.constFind(d->m_name);
		if (it != own.constEnd()) {
			return it.value();
		}
	}
	return d->m_connection;
}

void Terminal::setSymbolConnection(PipeConnection::Type connection)
{
	d->m_connection = connection;
	updateDiameterToolTip();
	updateConnectionMark();
}

void Terminal::setSymbolFlowRole(TerminalData::FlowRole role)
{
	d->m_flow_role = role;
	updateDiameterToolTip();
}

Terminal *Terminal::chamberPartner() const
{
	const QString own = chamber();
	if (own.isEmpty() || !parent_element_) {
		return nullptr;
	}
	Terminal *partner = nullptr;
	for (Terminal *terminal : parent_element_->terminals()) {
		if (terminal == this || terminal->chamber() != own) {
			continue;
		}
		if (partner) {
			return nullptr;
		}
		partner = terminal;
	}
	return partner;
}

PipeConnection::MarkChoice Terminal::markChoice() const
{
	if (d->m_medium != TerminalData::Pipe || !parent_element_) {
		return PipeConnection::MarkChoice::Project;
	}
	return parent_element_->nozzleMarks().value(d->m_name, PipeConnection::MarkChoice::Project);
}

bool Terminal::drawsConnectionMark() const
{
	if (d->m_medium != TerminalData::Pipe) {
		return false;
	}
		//A spec break, an insulation limit is a mark on the line, no piece:
		//it never draws a connection, whatever is chosen for its nozzles
	if (parent_element_ && parent_element_->isLineMark()) {
		return false;
	}
	const Diagram *folio = diagram();
	if (!folio || !folio->project()) {
		return false;
	}
	const PipeConnection::Type type = connection();
		//A connection not specified has nothing to draw, even asked for: so
		//are a tee, a reducer or the end of a line when their symbol says so
	if (!PipeConnection::isDrawable(type)) {
		return false;
	}
	switch (markChoice()) {
		case PipeConnection::MarkChoice::Never:
			return false;
		case PipeConnection::MarkChoice::Always:
			break;
		case PipeConnection::MarkChoice::Project:
		{
				//A connection the project draws, on a family of symbols it
				//draws them on
			const PidCodification &codification = folio->project()->pidCodification();
			if (!codification.drawsConnection(PipeConnection::drawnWith(type))
				|| (parent_element_
					&& !codification.drawsOnFamily(parent_element_->pidFamily()))) {
				return false;
			}
			break;
		}
	}
	return !touchesNozzle();
}

qreal Terminal::markDistance() const
{
	return parent_element_ && parent_element_->isPipeInline()
			? PipeConnection::inlineMarkDistance : 0;
}

bool Terminal::drawsOwnMark() const
{
	if (!drawsConnectionMark() || !PipeConnection::hasOwnMark(connection())) {
		return false;
	}
	return connection() != PipeConnection::Flange
			|| !parent_element_ || !parent_element_->isPipeInline();
}

bool Terminal::touchesNozzle() const
{
		//Against a spec break: as if the mark were not there (step 5l-1l)
	auto on_spec_break = [](const Terminal *other) {
		return other && other->parent_element_ && other->parent_element_->isLineMark();
	};
	for (const Conductor *conductor : m_conductors_list) {
		const Terminal *other = conductor->terminal1 == this ? conductor->terminal2 : conductor->terminal1;
		if (conductor->endsTouch() && !on_spec_break(other)) {
			return true;
		}
	}
		//Placed against each other without a pipe
	const QGraphicsScene *folio = scene();
	if (!folio) {
		return false;
	}
	const QPointF dock = dockConductor();
	for (QGraphicsItem *item : folio->items(dock)) {
		const Terminal *other = qgraphicsitem_cast<Terminal *>(item);
		if (other && other != this && other->parent_element_ != parent_element_
			&& other->d->m_medium == TerminalData::Pipe && other->dockConductor() == dock
			&& !on_spec_break(other)) {
			return true;
		}
	}
	return false;
}

const Terminal *Terminal::acrossSpecBreak() const
{
	if (d->m_medium != TerminalData::Pipe || !parent_element_ || !parent_element_->isLineMark()) {
		return nullptr;
	}
	for (const Terminal *sibling : runSiblings()) {
		if (const Terminal *against = sibling->contactNozzle()) {
			return against;
		}
	}
	return nullptr;
}

void Terminal::updateConnectionMark()
{
	update();
	if (d->m_medium != TerminalData::Pipe) {
		return;
	}
	for (Conductor *conductor : std::as_const(m_conductors_list)) {
		conductor->update();
	}
}

QTransform Terminal::markTransform() const
{
	qreal angle = 0;
	switch (d->m_orientation) {
		case Qet::East:  angle = 0;   break;
		case Qet::South: angle = 90;  break;
		case Qet::West:  angle = 180; break;
		case Qet::North: angle = 270; break;
	}
	const QPointF c = mapFromParent(d->m_pos);
	return QTransform().rotate(angle) * QTransform::fromTranslate(c.x(), c.y());
}

/**
	@brief Terminal::drawConnectionMark
	Draw the mark of the connection of this nozzle in the ink of its symbol,
	with the lines of a valve (one unit), but never thinner than a pixel on
	the screen
	@param painter
	@param detail : the level of detail of the drawing
*/
void Terminal::drawConnectionMark(QPainter *painter, qreal detail) const
{
	QPainterPath strokes, fills;
	PipeConnection::markShapes(connection(), markDistance(), &strokes, &fills);
	const QColor ink = parent_element_ ? parent_element_->symbolInk() : QColor(Qt::black);
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, true);
	painter->setTransform(markTransform(), true);
	QPen pen(ink, 1.0, Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin);
	const bool on_screen = painter->device()
			&& painter->device()->devType() == QInternal::Widget;
	if (on_screen && detail < 1.0) {
		pen.setCosmetic(true);
	}
	painter->setPen(pen);
	painter->setBrush(Qt::NoBrush);
	painter->drawPath(strokes);
	painter->setPen(Qt::NoPen);
	painter->setBrush(ink);
	painter->drawPath(fills);
	painter->restore();
}

PipeDiameter Terminal::connectedDiameter(const Conductor **pipe) const
{
	if (d->m_medium != TerminalData::Pipe) {
		return PipeDiameter();
	}
	for (const Conductor *conductor : m_conductors_list) {
		if (conductor->medium() == TerminalData::Pipe) {
			const PipeDiameter size = conductor->properties().m_pipe.lineSize();
			if (pipe && size.isSet()) {
				*pipe = conductor;
			}
			return size;
		}
	}
	return PipeDiameter();
}

QString Terminal::sizeText(const PipeDiameter &size, const Conductor *pipe) const
{
	static const PidCodification none;
	const Diagram *folio = diagram();
	const PidCodification &codification = folio && folio->project()
			? folio->project()->pidCodification() : none;
	return pipe ? codification.text(size, pipe->properties().m_pipe.material)
				: size.text(codification.locale());
}

PipeDiameter Terminal::comparedDiameter() const
{
	if (ownDiameter().isOutside()) {
		for (const Conductor *conductor : m_conductors_list) {
			if (conductor->medium() == TerminalData::Pipe) {
				const PipeDiameter outside = conductor->properties().m_pipe.outside;
				if (outside.isSet()) {
					return outside;
				}
				break;
			}
		}
	}
	return facingDiameter();
}

Terminal *Terminal::contactNozzle() const
{
	if (d->m_medium != TerminalData::Pipe) {
		return nullptr;
	}
		//Joined by a pipe of no length, which is neither drawn nor clicked
		//(Conductor::endsTouch()): the automatic connection makes one
	for (const Conductor *conductor : m_conductors_list) {
		if (conductor->medium() != TerminalData::Pipe || !conductor->endsTouch()) {
			continue;
		}
		Terminal *other = conductor->terminal1 == this ? conductor->terminal2 : conductor->terminal1;
		if (other && other != this && other->d->m_medium == TerminalData::Pipe) {
			return other;
		}
	}
	if (!m_conductors_list.isEmpty()) {
		return nullptr;
	}
	const QGraphicsScene *folio = scene();
	if (!folio) {
		return nullptr;
	}
	const QPointF dock = dockConductor();
	for (QGraphicsItem *item : folio->items(dock)) {
		Terminal *other = qgraphicsitem_cast<Terminal *>(item);
		if (other && other != this && other->parent_element_ != parent_element_
			&& other->d->m_medium == TerminalData::Pipe
			&& other->m_conductors_list.isEmpty() && other->dockConductor() == dock) {
			return other;
		}
	}
	return nullptr;
}

QList<Terminal *> Terminal::contactGroup() const
{
	QList<Terminal *> group{const_cast<Terminal *>(this)};
	for (int i = 0 ; i < group.size() ; ++i)
	{
		QList<Terminal *> next = group.at(i)->runSiblings();
		if (Terminal *against = group.at(i)->contactNozzle()) {
			next << against;
		}
		for (Terminal *nozzle : std::as_const(next)) {
			if (!group.contains(nozzle)) {
				group << nozzle;
			}
		}
	}
	return group;
}

QList<Conductor *> Terminal::nearestPipes() const
{
	QList<Conductor *> pipes;
	if (d->m_medium != TerminalData::Pipe) {
		return pipes;
	}
	QList<const Terminal *> seen{this};
	QList<const Terminal *> todo{this};
	for (int i = 0 ; i < todo.size() ; ++i)
	{
		const Terminal *nozzle = todo.at(i);
		for (Conductor *pipe : nozzle->conductors()) {
			if (pipe->medium() == TerminalData::Pipe && !pipes.contains(pipe)) {
				pipes << pipe;
			}
		}
			//Against a symbol which follows its line: on through its run
		const Terminal *against = nozzle->contactNozzle();
		if (!against || seen.contains(against) || !against->followsPipe()) {
			continue;
		}
		seen << against;
		for (Conductor *pipe : against->conductors()) {
			if (pipe->medium() == TerminalData::Pipe && !pipes.contains(pipe)) {
				pipes << pipe;
			}
		}
			//Straight on through a tee: its branch has a size of its own
		for (const Terminal *sibling : against->lineSiblings()) {
			if (!seen.contains(sibling)) {
				seen << sibling;
				todo << sibling;
			}
		}
	}
	return pipes;
}

PipeDiameter Terminal::lineDiameter(QList<const Terminal *> todo, QList<const Terminal *> seen,
									bool pipes_only, const Conductor **pipe_found,
									bool by_default)
{
	seen << todo;
		//Straight on through a tee; by default through its branch too
	const auto siblingsOf = [by_default](const Terminal *nozzle) {
		return by_default ? nozzle->runSiblings() : nozzle->lineSiblings();
	};
	auto add = [&todo, &seen](const QList<Terminal *> &nozzles) {
		for (const Terminal *nozzle : nozzles) {
			if (!seen.contains(nozzle)) {
				seen << nozzle;
				todo << nozzle;
			}
		}
	};
	for (int i = 0 ; i < todo.size() ; ++i)
	{
		const Terminal *nozzle = todo.at(i);
		const PipeDiameter pipe = nozzle->connectedDiameter(pipe_found);
		if (pipe.isSet()) {
			return pipe;
		}
			//Against the nozzle of another symbol: its size, or its line
		const Terminal *against = nozzle->contactNozzle();
		if (against && !seen.contains(against)) {
			seen << against;
			const PipeDiameter own = against->ownDiameter();
			if (own.isSet() && !pipes_only) {
				return own;
			}
			add(siblingsOf(against));
		}
		add(siblingsOf(nozzle));
	}
	return PipeDiameter();
}

PipeDiameter Terminal::facingDiameter(const Conductor **pipe, bool by_default) const
{
	const PipeDiameter connected = connectedDiameter(pipe);
	if (connected.isSet()) {
		return connected;
	}
		//Against another nozzle, or joined to it by a pipe of no length
		//which was given no size
	const Terminal *against = contactNozzle();
	if (!against) {
		return PipeDiameter();
	}
	const auto constList = [](const QList<Terminal *> &nozzles) {
		QList<const Terminal *> list;
		for (const Terminal *nozzle : nozzles) {
			list << nozzle;
		}
		return list;
	};
	const PipeDiameter own = against->ownDiameter();
	if (own.isSet()) {
			//The size lives on the line: a nozzle which follows a line
			//with a size keeps it, and the nozzle against it marks the
			//difference; without one, it has the size of that nozzle
		const PipeDiameter mine = lineDiameter(constList(lineSiblings()), {this, against}, true, pipe);
		return mine.isSet() ? mine : own;
	}
		//The line beyond the symbol placed against this nozzle: straight
		//on through a tee, by default through its branch too
	return lineDiameter(constList(by_default ? against->runSiblings() : against->lineSiblings()),
						{this, against}, false, pipe, by_default);
}

PipeDiameter Terminal::pipeDiameter(const Conductor **pipe, bool with_default) const
{
	QList<const Terminal *> seen{this};
	if (const Terminal *against = contactNozzle()) {
		seen << against;
	}
		//The size of its line first; then the one a tee has by default: its
		//branch the size of its line, a line without a size that of its
		//branch (step 6b-1c)
	for (const bool by_default : {false, true})
	{
		if (by_default && !with_default) {
			break;
		}
		const PipeDiameter facing = facingDiameter(pipe, by_default);
		if (facing.isSet()) {
			return facing;
		}
			//What is brought to another nozzle of its run
		QList<const Terminal *> siblings;
		for (const Terminal *sibling : by_default ? runSiblings() : lineSiblings()) {
			siblings << sibling;
		}
		const PipeDiameter line = lineDiameter(siblings, seen, false, pipe, by_default);
		if (line.isSet()) {
			return line;
		}
	}
	return PipeDiameter();
}

const Terminal *Terminal::runSiblingOtherThan(const PipeDiameter &pipe) const
{
	for (const Terminal *sibling : lineSiblings()) {
		if (compareDiameters(pipe, sibling->facingDiameter()) != PidCodification::DiameterMatch::Same) {
			return sibling;
		}
	}
	return nullptr;
}

void Terminal::refreshSizes()
{
	const QList<Terminal *> group = contactGroup();
	QList<Terminal *> others;
	for (Terminal *nozzle : group) {
		nozzle->updateDiameterToolTip();
		nozzle->update();
			//The other side of a reducer says whether both have one size
		Terminal *other = nozzle->reducerOtherSide();
		if (other && !group.contains(other)) {
			for (Terminal *beyond : other->contactGroup()) {
				if (!group.contains(beyond) && !others.contains(beyond)) {
					others << beyond;
				}
			}
		}
	}
	for (Terminal *nozzle : std::as_const(others)) {
		nozzle->updateDiameterToolTip();
		nozzle->update();
	}
}

void Terminal::refreshContact()
{
	if (d->m_medium != TerminalData::Pipe) {
		return;
	}
	Terminal *now = contactNozzle();
	Terminal *before = m_contact.data();
	if (now == before) {
		return;
	}
	m_contact = now;
	if (before && before->m_contact == this) {
		before->m_contact = nullptr;
	}
	if (now) {
		now->m_contact = this;
	}
		//Both sides: the one it left has other sizes too
	refreshSizes();
	if (before) {
		before->refreshSizes();
	}
		//On a spec break, the pipe on its other nozzle meets another
		//connection now (acrossSpecBreak()): drawn again, the symbol which
		//came or went too
	for (Terminal *terminal : {this, now, before}) {
		if (!terminal || !terminal->parent_element_ || !terminal->parent_element_->isLineMark()) {
			continue;
		}
		for (Terminal *sibling : terminal->runSiblings()) {
			sibling->updateConnectionMark();
		}
		for (Terminal *other : {this, now, before}) {
			if (other && other != terminal) {
				other->updateConnectionMark();
			}
		}
	}
}

bool Terminal::marksContactGap() const
{
	const Terminal *against = contactNozzle();
		//Either of the two: the symbol of one may hide the other
	return against && (hasDiameterGap() || against->hasDiameterGap());
}

PipeDiameter Terminal::diameter(bool with_default) const
{
	const PipeDiameter own = ownDiameter();
	return own.isSet() ? own : pipeDiameter(nullptr, with_default);
}

PidCodification::DiameterMatch Terminal::compareDiameters(const PipeDiameter &a,
														  const PipeDiameter &b) const
{
	const Diagram *folio = diagram();
	if (folio && folio->project()) {
		return folio->project()->pidCodification().compare(a, b);
	}
	return PidCodification().compare(a, b);
}

bool Terminal::hasDiameterGap() const
{
	const PipeDiameter pipe = facingDiameter();
	if (!pipe.isSet()) {
		return false;
	}
		//Another pipe of its run, which differs
	if (runSiblingOtherThan(pipe)) {
		return true;
	}
		//A reducer which keeps the size
	if (reducesNothing() || reducerReversed()) {
		return true;
	}
	return compareDiameters(ownDiameter(), comparedDiameter()) != PidCodification::DiameterMatch::Same;
}

/**
	@brief Terminal::diameterGap
	See the declaration: the cases of updateDiameterToolTip(), in its order
*/
Terminal::DiameterGap Terminal::diameterGap() const
{
	DiameterGap gap;
	if (d->m_medium != TerminalData::Pipe || !hasDiameterGap()) {
		return gap;
	}
	gap.here = facingDiameter(&gap.here_pipe);
	gap.sibling = runSiblingOtherThan(gap.here);
	if (gap.sibling) {
		gap.there = gap.sibling->facingDiameter(&gap.there_pipe);
	} else {
		gap.there = gap.here;
		gap.there_pipe = gap.here_pipe;
	}
	gap.own = ownDiameter();
	if (compareDiameters(gap.here, gap.there) != PidCodification::DiameterMatch::Same) {
		gap.kind = DiameterGap::Inline;
		return gap;
	}
	gap.sibling = nullptr;
	if (compareDiameters(gap.own, comparedDiameter()) == PidCodification::DiameterMatch::Same
		&& (reducesNothing() || reducerReversed())) {
		gap.kind = DiameterGap::Reducer;
		return gap;
	}
		//An outside diameter against that of the pipe, when it has one
	const PipeDiameter compared = comparedDiameter();
	if (compared != gap.here) {
		gap.here_pipe = nullptr;
	}
	gap.here = compared;
	gap.there = PipeDiameter();
	gap.there_pipe = nullptr;
	gap.kind = DiameterGap::Nozzle;
	return gap;
}

Terminal *Terminal::reducerOtherSide() const
{
	if (d->m_medium != TerminalData::Pipe || !parent_element_ || !parent_element_->isReducer()) {
		return nullptr;
	}
	Terminal *other = nullptr;
	for (Terminal *terminal : parent_element_->terminals())
	{
		if (terminal == this || terminal->medium() != TerminalData::Pipe) {
			continue;
		}
			//More than two sides: none is the other one
		if (other) {
			return nullptr;
		}
		other = terminal;
	}
	return other;
}

bool Terminal::reducesNothing() const
{
	const Terminal *other = reducerOtherSide();
	if (!other) {
		return false;
	}
		//Never the size a tee has by default: nothing says it is the one
	const PipeDiameter mine = diameter(false);
	const PipeDiameter theirs = other->diameter(false);
	return mine.isSet() && theirs.isSet()
			&& compareDiameters(mine, theirs) == PidCodification::DiameterMatch::Same;
}

const Terminal *Terminal::reducerLargeSide() const
{
	const Terminal *other = reducerOtherSide();
	if (!other) {
		return nullptr;
	}
	const QString &large = parent_element_->largeNozzle();
	if (large.isEmpty()) {
		return nullptr;
	}
	if (baseName() == large) {
		return this;
	}
	return other->baseName() == large ? other : nullptr;
}

bool Terminal::reducerReversed() const
{
	const Terminal *large = reducerLargeSide();
	if (!large) {
		return false;
	}
	const Terminal *small = large == this ? reducerOtherSide() : this;
	static const PidCodification without_project;
	const Diagram *folio = diagram();
	const PidCodification &codification = folio && folio->project() ? folio->project()->pidCodification()
																	 : without_project;
	const PipeDiameter dn_large = codification.lineNominal(large->diameter(false));
	const PipeDiameter dn_small = codification.lineNominal(small->diameter(false));
	if (!dn_large.isSet() || !dn_small.isSet()
		|| codification.compare(dn_large, dn_small) == PidCodification::DiameterMatch::Same) {
		return false;
	}
	return dn_large.tenths() < dn_small.tenths();
}

/**
	@brief Terminal::updateDiameterToolTip
	Say how a pipe is joined to a nozzle, and what differs on a nozzle
	marked by its element (hasDiameterGap())
*/
void Terminal::updateDiameterToolTip()
{
	if (d->m_medium != TerminalData::Pipe) {
		return;
	}
		//The pipes these sizes are of, when they are those of pipes: a
		//pipe without material is written with the DN said equal to its own
	const DiameterGap gap = diameterGap();
	const QLocale locale = sizeLocale();
	const auto unknown = tr("The materials of the project give %1 no DN, or not the same.");
		//The sizes of both sides, the large one first (step 5l-1ab)
	const auto reversedText = [this]() {
		const Terminal *large = reducerLargeSide();
		const Terminal *small = large == this ? reducerOtherSide() : this;
		return QLatin1Char('\n') + tr("Reducer laid the wrong way: large side %1, small side %2")
								   .arg(large->diameterText(), small->diameterText());
	};
	QString tip = PipeConnection::toolTipText(connection());
		//Where the fluid comes in or goes out, as the symbol says (step 8a-bis)
	if (flowRole() == TerminalData::FlowIn) {
		tip += QLatin1Char('\n') + tr("Inlet of the fluid");
	} else if (flowRole() == TerminalData::FlowOut) {
		tip += QLatin1Char('\n') + tr("Outlet of the fluid");
	} else if (flowRole() == TerminalData::FlowBoth) {
		tip += QLatin1Char('\n') + tr("The fluid goes both ways");
	}
	if (gap.kind == DiameterGap::None) {
			//The connection alone
	} else if (gap.kind == DiameterGap::Inline) {
		tip += QLatin1Char('\n') + tr("Inline item between %1 and %2, without a reducer")
								   .arg(sizeText(gap.here, gap.here_pipe), sizeText(gap.there, gap.there_pipe));
		if (compareDiameters(gap.here, gap.there) == PidCodification::DiameterMatch::Unknown) {
			tip += QLatin1Char('\n') + unknown.arg((gap.here.isOutside() ? gap.here : gap.there).text(locale));
		}
	} else if (gap.kind == DiameterGap::Reducer) {
		if (reducesNothing()) {
				//The size of this side on both
			tip += QLatin1Char('\n') + tr("Reducer without a change of size: %1 on both sides")
									   .arg(diameterText());
		} else {
			tip += reversedText();
		}
	} else {
		tip += QLatin1Char('\n') + (contactNozzle()
				? tr("Nozzle %1 against %2, without a pipe")
				: tr("Nozzle %1, pipe %2")).arg(gap.own.text(locale),
												sizeText(gap.here, gap.here_pipe));
		if (compareDiameters(gap.own, gap.here) == PidCodification::DiameterMatch::Unknown) {
			tip += QLatin1Char('\n') + unknown.arg((gap.here.isOutside() ? gap.here : gap.own).text(locale));
		}
		if (reducerReversed()) {
			tip += reversedText();
		}
	}
	setOwnToolTip(tip);
		//The pipe draws the mark
	for (Conductor *conductor : std::as_const(m_conductors_list)) {
		conductor->update();
	}
		//and a reducer writes its sizes (step 8r-3 e)
	if (parent_element_) {
		parent_element_->refreshReducerSizes();
			//and a valve whose tag writes its DN its tag (step 10-f)
		if (PidTag::showsValveFields(parent_element_->pidTagModel())) {
			PidValveTag::refresh(parent_element_);
		}
			//and a safety valve the DN under its tag (step 10-f-2)
		if (parent_element_->elementData().m_pid_class == PidTag::safetyValveKey()) {
			parent_element_->refreshInformationText(QETInformation::PID_SAFETY_TEXT);
		}
	}
}

void Terminal::setSymbolDiameter(const PipeDiameter &diameter)
{
	d->m_diameter = diameter;
	updateDiameterToolTip();
	update();
}

QString Terminal::labelText() const
{
	const Diagram *folio = diagram();
	if (folio && folio->project() && !folio->project()->pidCodification().show_nozzle_sizes) {
		return name();
	}
	QString shown = diameterText();
	if (shown.isEmpty()) {
		return name();
	}
		//"100" for "DN 100" when the project says so: Ø and G stay
	static const QString dn = QStringLiteral("DN ");
	if (folio && folio->project() && !folio->project()->pidCodification().nozzle_dn_prefix
		&& shown.startsWith(dn)) {
		shown.remove(0, dn.size());
	}
	return name().isEmpty() ? shown : name() + QLatin1Char('\n') + shown;
}

QString Terminal::sizeLabelText() const
{
	const QString text = labelText();
	if (text == name()) {
		return QString();
	}
	return name().isEmpty() ? text : text.section(QLatin1Char('\n'), 1);
}

TerminalData::NozzleLabels Terminal::nozzleLabelsFor(const QSizeF &name, const QSizeF &size) const
{
		//A project keeping the texts of its symbols horizontal keeps those
		//of a vertical nozzle so too
	const bool upright = parent_element_ && parent_element_->hasUprightSymbolTexts();
		//Else they turn with the symbol as its texts do: along the symbol
		//upright, they read from the left (a horizontal nozzle) or from
		//the bottom (a vertical one), each quarter turn of the symbol
		//turning them clockwise; one that would read from the top is
		//turned round when vertical texts read from the bottom
		//(Element::readsVerticalFromBottom())
	bool top_down = false;
	if (!upright && parent_element_ && !parent_element_->readsVerticalFromBottom()) {
		const int quarters = (Qet::isHorizontal(d->m_orientation) ? 0 : 3)
				+ parent_element_->orientation();
		top_down = quarters % 4 == 1;
	}
	const QFontMetrics metrics(labelFont());
	return TerminalData::nozzleLabels(orientation(), !upright, name, size,
									  TerminalData::roomUnderLetters(metrics),
									  TerminalData::roomAboveCapitals(metrics), top_down);
}

QTransform Terminal::nozzleLabelFrame(qreal rotation) const
{
		//From the sheet to this terminal: what its element does (turn,
		//mirror) is undone, so that the texts read as on the sheet
	const QPointF end = dockConductor();
	return QTransform().rotate(rotation)
			* QTransform::fromTranslate(end.x(), end.y())
			* sceneTransform().inverted();
}

void Terminal::updateLabelPlace()
{
	if (d->m_medium != TerminalData::Pipe || !d->m_show_name) {
		return;
	}
	prepareGeometryChange();
	update();
}

QString Terminal::diameterText() const
{
		//Its own size, else that of its line, written as the project
		//writes the size of this pipe
	const Conductor *pipe = nullptr;
	PipeDiameter size = ownDiameter();
	if (!size.isSet())
	{
		size = pipeDiameter(&pipe);
			//There is no flange of DN 60: a flanged nozzle on a line of cast
			//iron DN 60 is written with the usual DN of those the project
			//says equal, DN 65. Its plain end stays as the cast iron has it.
		if (size.isNominal() && connection() == PipeConnection::Flange)
		{
			const Diagram *folio = diagram();
			const int dn = size.tenths() / 10;
			const int usual = folio && folio->project()
					? folio->project()->pidCodification().usualNominal(dn) : dn;
			if (usual != dn) {
				return sizeText(PipeDiameter::nominal(usual), nullptr);
			}
		}
	}
	return size.isSet() ? sizeText(size, pipe) : QString();
}

QString Terminal::writtenSizeText() const
{
		//An outside diameter or a thread of its own: as it is
	const PipeDiameter own = ownDiameter();
	if (own.isSet() && !own.isNominal()) {
		return diameterText();
	}
	const Conductor *pipe = nullptr;
	if (!pipeDiameter(&pipe).isSet() || !pipe) {
		return diameterText();
	}
	static const PidCodification none;
	const Diagram *folio = diagram();
	const PidCodification &codification = folio && folio->project()
			? folio->project()->pidCodification() : none;
	const PipeProperties properties = pipe->properties().m_pipe;
	const bool by_outside = codification.outsideDiameterFor(properties.material);
	if (!own.isSet())
	{
		const PipeDiameter written = properties.writtenSize(by_outside);
		return written.isOutside() ? codification.text(written, properties.material)
								   : diameterText();
	}
		//A DN of its own on a pipe named by its outside diameter: written by
		//an outside diameter in every case (decision of the user,
		//07/12/2026): that of the pipe when it has this DN, else the one the
		//material gives this DN without a question, else the first of its
		//outside diameters of this DN; the DN only when the material has none
	if (!by_outside) {
		return diameterText();
	}
	PipeDiameter outside = properties.nominal == own && properties.outside.isOutside()
						   ? properties.outside
						   : codification.outsideOf(own, properties.material);
	if (!outside.isOutside()) {
		const QList<PipeDiameter> outsides = codification.outsidesOf(own, properties.material);
		if (!outsides.isEmpty()) {
			outside = outsides.first();
		}
	}
	return outside.isOutside() ? codification.text(outside, properties.material) : diameterText();
}

QLocale Terminal::sizeLocale() const
{
	const Diagram *folio = diagram();
	return folio && folio->project() ? folio->project()->pidCodification().locale()
									 : PidCodification().locale();
}

QFont Terminal::labelFont() const
{
	QFont font = d->m_label_font;
	const Diagram *folio = diagram();
	if (d->m_medium == TerminalData::Pipe && folio && folio->project())
	{
		const qreal size = folio->project()->pidCodification().text_sizes.value(
					PidCodification::nozzleTexts());
		if (size > 0) {
			font.setPointSizeF(size);
		}
	}
	return font;
}

bool Terminal::labelIsDrawn() const
{
	const Diagram *folio = diagram();
	if (!folio) {
		return true;
	}
	return d->m_medium == TerminalData::Pipe ? folio->drawNozzleNames()
											 : folio->drawTerminalNames();
}

QString Terminal::name() const
{
	if (d->m_use_master_label && parent_element_) {
		for (Element *elmt : parent_element_->linkedElements()) {
			if (elmt->linkType() == Element::Master) {
				int group_idx = elmt->groupIndexForElement(parent_element_);
				if (group_idx >= 0) {
					if (elmt->elementData().m_master_type == ElementData::PLC) {
						const auto &plc_data = elmt->elementData().plcMasterData();
						if (group_idx < plc_data.ios.size()) {
							int label_idx = d->m_master_label_index;
							const QStringList labels = plc_data.ios.at(group_idx).effectiveTerminals();
							if (label_idx >= 0 && label_idx < labels.size()) {
								return labels.at(label_idx);
							}
						}
					} else {
						const auto &groups = elmt->elementData().m_slave_contact_groups;
						if (group_idx < groups.size()) {
							int label_idx = d->m_master_label_index;
							const QStringList &labels = groups.at(group_idx).labels;
							if (label_idx >= 0 && label_idx < labels.size()) {
								return labels.at(label_idx);
							}
						}
					}
				}
				break;
			}
		}
	}
	return d->m_name;
}

/**
	@brief Terminal::baseName
	Return the terminal name the definition of this symbol gives (T1,
	T2...), neither the master label a link gives the terminal nor the
	name this one placed symbol was given.

	Used wherever a terminal is told apart by its name rather than shown
	with it: the pins of a device type, the pin plan of a terminal strip,
	the terminals matched when a symbol is replaced.
*/
QString Terminal::baseName() const
{
	return m_definition_label.m_name;
}

/**
	@brief Terminal::label
	@return the name of this terminal and how it is drawn, as this placed
	symbol gives them; the definition keeps its own values
	(@see Element::terminalLabels())
*/
TerminalLabel Terminal::label() const
{
	return TerminalLabel::fromData(*d);
}

/**
	@brief Terminal::definitionLabel
	@return the name of this terminal and how it is drawn, as the
	definition of this symbol gives them, whatever this placed symbol was
	given afterwards
*/
TerminalLabel Terminal::definitionLabel() const
{
	return m_definition_label;
}

/**
	@brief Terminal::labelIsOverridden
	@return true when this placed symbol gives this terminal a name or a
	drawing the definition does not
*/
bool Terminal::labelIsOverridden() const
{
	return label() != m_definition_label;
}

/**
	@brief Terminal::setLabel
	Give this terminal the name and the drawing of @p label.
	The terminal measures itself again -- its name is part of the box it
	takes in the scene -- and repaints.
	@param label what the terminal shows from now on
*/
void Terminal::setLabel(const TerminalLabel &label)
{
	if (label == TerminalLabel::fromData(*d))
		return;
	prepareGeometryChange();
	label.applyTo(*d);
	update();
}

/**
	@brief Terminal::terminalType
	@return the type of this terminal (Generic, Inner, Outer, No, Nc, Common)
*/
TerminalData::Type Terminal::terminalType() const
{
	return d->m_type;
}

/**
	@brief Terminal::medium
	@return the medium this terminal connects (electrical, pipe, signal),
	as its symbol defines it
*/
TerminalData::Medium Terminal::medium() const
{
	return d->m_medium;
}

/**
	@brief Terminal::potential
	@return this terminal's own potential-group identifier (@see
	TerminalData::m_potential).
	An author-chosen grouping used only
	within a single multi-terminal element.
*/
QString Terminal::potential() const
{
	return d->m_potential;
}

/**
	@brief Terminal::setUseMasterLabel
	Set whether this terminal uses a label from the master's contact group
	@param use true to use master label
*/
void Terminal::setUseMasterLabel(bool use)
{
	d->m_use_master_label = use;
	update();
}

/**
	@brief Terminal::setMasterLabelIndex
	Set the index into the master's contact group labels
	@param index the label index (0-based)
*/
void Terminal::setMasterLabelIndex(int index)
{
	d->m_master_label_index = index;
	update();
}

namespace {
		/// True when @p element is a terminal block whose function
		/// separation is ticked: its terminals are kept apart on purpose
	bool isolatesItsTerminals(const Element *element)
	{
		return element && (element->linkType() & Element::Terminale)
			&& QET::infoFlagIsTrue(element->elementInformations()
				.value(QStringLiteral("potential_isolating")).toString());
	}

		/**
			The terminal blocks a bridge joins to @p element, when its
			project says bridges join the circuit (#2048): the bridges of
			the terminal strip editor it sits in, and the bridges drawn
			over it on the folios. A block whose function separation is
			ticked is never joined -- nothing tells which of its sides
			the bridge sits on, and a separation made on purpose stays.
		*/
	QList<Element *> directlyBridgedBlocks(Element *element, QETProject *project,
										   bool all_diagram)
	{
		QList<Element *> blocks;
		Diagram *diagram_of = element->diagram();

			//The bridges of the terminal strip editor, the ones the drawing
			//brought into the strip included
		if (auto *block = qobject_cast<TerminalElement *>(element)) {
			const auto real = block->realTerminal();
			TerminalStrip *strip = block->parentTerminalStrip();
			if (real && strip) {
					//A symbol joined to a level is in the bridges of the
					//level, and the symbols joined to a bridged level are
					//bridged with it (issue #2136)
				for (const auto &bridge : strip->bridgesOf(real->blockHead())) {
					for (const auto &other : bridge->realTerminals()) {
						if (!other) continue;
						QList<Element *> drawings {other->element()};
						for (const auto &joined : other->joinedDrawings())
							if (joined) drawings << joined->element();
						for (Element *other_element : std::as_const(drawings)) {
							if (other_element && other_element != element
								&& !blocks.contains(other_element)
								&& (all_diagram || other_element->diagram() == diagram_of))
								blocks << other_element;
						}
					}
				}
			}
		}

			//The bridges drawn over terminals: a bridge holds them by uuid,
			//on the folios its lines are drawn on
		const QUuid uuid = element->uuid();
		for (Bridge *bridge : project->bridges()) {
			if (!bridge) continue;
			const auto terminals = bridge->terminals();
			QSet<QUuid> wanted;
			bool lands_here = false;
			for (const BridgeTerminal &terminal : terminals) {
				if (terminal.element == uuid) lands_here = true;
				else wanted.insert(terminal.element);
			}
			if (!lands_here || wanted.isEmpty()) continue;
			for (const BridgePartData &part : bridge->parts()) {
				Diagram *folio = project->diagramByUuid(part.diagram);
				if (!folio) continue;
					//Asked for one folio: the blocks on it only, and no
					//other folio is built (the rule a folio report follows)
				if (!all_diagram && folio != diagram_of) continue;
					//A folio not built yet is built, the way the partner of
					//a folio report is, so that a potential is followed as
					//far as when every folio is
				if (!folio->isLoaded()
					&& project->state() != QETProject::ProjectParsingRunning) {
					project->buildFolios({folio});
				}
				for (Element *other : folio->elements()) {
					if (other && wanted.remove(other->uuid()))
						blocks << other;
				}
				if (wanted.isEmpty()) break;
			}
		}

		return blocks;
	}

		/// The other symbols drawing the same terminal as @p element
		/// (issue #2136), on its folio only unless @p all_diagram
	QList<Element *> otherDrawings(Element *element, bool all_diagram)
	{
		QList<Element *> others;
		if (const auto *block = qobject_cast<TerminalElement *>(element))
			for (TerminalElement *other : block->otherDrawings())
				if (all_diagram || other->diagram() == element->diagram())
					others << other;
		return others;
	}

		/**
			As directlyBridgedBlocks(), and on over the blocks reached
			(@p all_diagram false: on the element's own folio only):
			two bridges meeting at a block with no wire of its own still
			make one potential, though no wire leads the walk on from it.
			The symbols joined as one terminal count the same way when the
			project says they are one circuit (issue #2136).
		*/
	QList<Element *> bridgedBlocks(Element *element, bool all_diagram)
	{
		QList<Element *> joined;
		Diagram *diagram = element ? element->diagram() : nullptr;
		QETProject *project = diagram ? diagram->project() : nullptr;
		const bool bridges = project && project->bridgesJoinPotential();
		const bool drawings = project && project->joinedTerminalsOneCircuit();
		if ((!bridges && !drawings) || isolatesItsTerminals(element)) {
			return joined;
		}
		QList<Element *> pending {element};
		QSet<Element *> seen {element};
		while (!pending.isEmpty()) {
			Element *reached = pending.takeLast();
			QList<Element *> next;
			if (bridges)
				next << directlyBridgedBlocks(reached, project, all_diagram);
			if (drawings)
				next << otherDrawings(reached, all_diagram);
			for (Element *block : std::as_const(next)) {
				if (seen.contains(block) || isolatesItsTerminals(block)) continue;
				seen.insert(block);
				joined << block;
				pending << block;
			}
		}
		return joined;
	}
}

namespace {
	/**
		The reports @p report is linked to, their folios built.
		A partner on a folio not built yet (lazy folios) is built, so that
		a potential is followed as far as when every folio is; not while
		folios are being read or built, which would build whole report
		chains
	*/
	QList<Element *> linkedReports(Element *report)
	{
		QETProject *project = report->diagram() ? report->diagram()->project() : nullptr;
		const bool may_build = project
				&& project->state() != QETProject::ProjectParsingRunning;
		const QSet<QUuid> waiting = project && project->unloadedFolioCount()
				? project->dataBase()->waitingPartners(report->uuid(), project->symbolsOnUnbuiltFolios())
				: QSet<QUuid>();
		if (!waiting.isEmpty() && may_build) {
			project->buildFoliosHoldingSymbols(waiting);
		}
			//A partner built alone (stage D5b) has no wires
			//yet: its folio is built
		QList<Diagram *> no_wires;
		for (Element *partner : report->linkedElements()) {
			Diagram *folio = partner->diagram();
			if (folio && !folio->isLoaded() && !no_wires.contains(folio))
				no_wires << folio;
		}
		if (!no_wires.isEmpty() && may_build) {
			project->buildFolios(no_wires);
		}
		return report->linkedElements();
	}
}

/**
	@brief linkedReportTerminals
	@return the terminals of the first report the folio report of
	@p terminal is linked to: where a wire ending there goes on, for a
	text that names one place. The other reports of a star are on the
	same potential, see relatedPotentialTerminal(), but a wire going to
	one of them does not go to the others.
*/
QList<Terminal *> linkedReportTerminals(const Terminal *terminal)
{
	const QList<Element *> partners = linkedReports(terminal->parentElement());
	return partners.isEmpty() ? QList<Terminal *>() : partners.first()->terminals();
}

/**
	@brief Conductor::relatedPotentialTerminal
	Return terminal at the same potential from the same
	parent element of terminal.
	For folio report, return the terminal of linked other report, and of
	every other report the star among them is linked to.
	For Terminal element, return the other terminal of terminal element.
	For junction, the same: its terminals share one potential, so a wire
	passes through it with its voltage, colour and section.
	@param terminal : to start search
	@param all_diagram :if true return all related terminal,
	false return only terminal in the same diagram of t
	@param ignore_function_separation : if true, a parent element whose
	function separation (element information potential_isolating) is
	enabled does not keep its terminals apart: they all count as one
	potential, the way they do when the option is disabled. Only the
	callers that need the conductors a separation hides -- so that the
	few properties still allowed to cross it, the voltage / protocol and
	the drawing of the wire, can be applied there
	(@see Conductor::functionSeparatedConductors) --
	pass true; every other caller keeps the default.
	@param stop_at_report_links : if true, a folio report does not join
	its two wires: a name written over a potential stays on the folio it
	is written on, and the chaining makes the links again afterwards
	(QETProject::reportKeySourceChanged)
	@return the list of terminal at the same potential
*/
QList<Terminal *> relatedPotentialTerminal (
		const Terminal *terminal, const bool all_diagram,
		const bool ignore_function_separation,
		const bool stop_at_report_links)
{
	// If terminal parent element is a folio report.
	if (all_diagram && terminal -> parentElement() -> linkType() & Element::AllReport)
	{
			//The wires a report joins are one wire, but they need not
			//carry the same name: the name written over the potential
			//stays on its folio
		if (stop_at_report_links) {
			return {};
		}
			//A star has a report on each of many folios, and a report of
			//its is one of them: all their wires are one potential
		QList<Element *> reports {terminal->parentElement()};
		QList<Terminal *> joined;
		for (int i = 0 ; i < reports.size() ; ++i)
			for (Element *partner : linkedReports(reports.at(i)))
				if (!reports.contains(partner)) {
					reports << partner;
					joined << partner->terminals();
				}
		return joined;
	}
	// If terminal parent element is a Terminal element, or a junction:
	// both pass a potential through their own terminals, which is the whole
	// point of a junction being more than a drawing (#1500).
	else if (terminal -> parentElement() -> linkType()
			 & (Element::Terminale | Element::Junction))
	{
		// English: Check if the user activated the function separation
		// checkbox for this terminal (the checkbox that used to be called
		// potential separation -- the stored flag is still
		// "potential_isolating" so existing elements keep their setting).
		// Read for a terminal only: a junction has no separation to ask
		// for, its terminals are one node whatever its definition says, so
		// a flag left in it from before it was retyped stops nothing (#1500).
		if (!ignore_function_separation
			&& (terminal -> parentElement()->linkType() & Element::Terminale)
			&& QET::infoFlagIsTrue(terminal->parentElement()->elementInformations().value(QStringLiteral("potential_isolating")).toString())) {
			// English: The terminals are function separated -- but terminals
			// sharing this terminal's own, non-empty potential-group
			// identifier (@see TerminalData::m_potential, set per-terminal in
			// the element editor) still belong to the same physical terminal
			// and stay linked to each other. An empty/unset potential on
			// every terminal reproduces the previous, fully-separated
			// behavior exactly, so existing elements are unaffected.
			const QString this_potential = terminal->potential();
			QList<Terminal *> same_potential;
			if (!this_potential.isEmpty()) {
				for (Terminal *t : terminal->parentElement()->terminals()) {
					if (t != terminal && t->potential() == this_potential)
						same_potential << t;
				}
			}
			return same_potential;
		}

		QList <Terminal *> terminals = terminal->parentElement()->terminals();
		terminals.removeAll(const_cast<Terminal *>(terminal));
			//A bridge joins the circuit when the project says so (#2048):
			//the blocks it lies across are one potential with this one
		for (Element *block : bridgedBlocks(terminal->parentElement(), all_diagram))
			terminals += block->terminals();
		return terminals;
	}

	return QList<Terminal *>();
}

	//The walk itself, kept out of the way: the junctions already passed on
	//this path are carried along it, so a drawing which runs back to one
	//stops instead of walking around for ever -- and two wires reaching the
	//same junction by different paths are each followed, the way the lists
	//follow them (#1500)
static QList<Terminal *> walkPastJunctions(Terminal *end, QSet<QUuid> passed)
{
	if (!end || !end->parentElement()) {
		return QList<Terminal *>();
	}
	Element *element = end->parentElement();
	if (!(element->linkType() & Element::Junction)) {
			//Not a junction: this is where the wire ends, and it names
			//the end as it stands
		return QList<Terminal *>() << end;
	}
	if (passed.contains(element->uuid())) {
			//A loop: two junctions wired to each other, say
		return QList<Terminal *>();
	}
	passed.insert(element->uuid());

		//The chain says which way the wire runs on from here: the
		//connection it comes from, or the first one it goes on to when
		//this is the source. A junction nothing was ever set on, or a
		//connection with no role in the chain, leads nowhere -- it is
		//left unnamed rather than named by a guess (#1500)
	const auto neighbours = junctionChainNeighbours(end);
	const Terminal *next = neighbours.first ? neighbours.first
					     : neighbours.second;
	if (!next) {
		return QList<Terminal *>();
	}

	QList<Terminal *> reached;
	for (const Conductor *conductor : next->conductors())
	{
			//A wire does not go on through a signal line
		if (!conductor || !conductor->terminal1 || !conductor->terminal2
				|| conductor->medium() != TerminalData::Electrical) {
			continue;
		}
		Terminal *far = conductor->terminal1 == next
				? conductor->terminal2 : conductor->terminal1;
			//A junction reached that way is passed in turn: it is
			//a connection point on the wire rather than a piece of
			//it, so a run through two of them in a row -- a T
			//followed by a corner -- is followed all the way to
			//where it really ends (#1500)
		reached += walkPastJunctions(far, passed);
	}
	return reached;
}

QList<Terminal *> endsPastJunctions(Terminal *end)
{
	QSet<QUuid> passed;
	return walkPastJunctions(end, passed);
}

JunctionRoles junctionRolesOf(const QDomElement &definition)
{
	JunctionRoles roles;
	if (definition.isNull()) {
		return roles;
	}

		//The roles are kind information, where they were introduced with
		//the junction type itself. Symbols written before that move keep
		//them among their element information instead -- the ones in the
		//wild do, including the junction symbols uploaded to the forum --
		//so that block is read too, and the kind one wins when it has
		//anything to say (#1500)
	const auto readBlock = [&definition](const QString &block_name,
					   const QString &entry_name) {
		JunctionRoles read;
		QString targets[3];
		const QStringList target_keys = junctionTargetKeys();
		const QDomElement block = definition.firstChildElement(block_name);
		for (QDomElement entry = block.firstChildElement(entry_name) ;
		     !entry.isNull() ; entry = entry.nextSiblingElement(entry_name))
		{
			const QString name = entry.attribute(QStringLiteral("name"));
			const QString value = entry.text().trimmed();
			const int index = target_keys.indexOf(name);
			if (name == junctionSourceKey()) {
				read.source = value;
			} else if (index >= 0 && index < 3) {
				targets[index] = value;
			}
		}
			//The targets are read by their number rather than by the
			//order the file holds them in: the chain follows them
			//1, 2, 3 either way
		for (const QString &target : targets) {
			if (!target.isEmpty()) {
				read.targets << target;
			}
		}
		return read;
	};

	const JunctionRoles from_kind = readBlock(QStringLiteral("kindInformations"),
						   QStringLiteral("kindInformation"));
	if (!from_kind.source.isEmpty() || !from_kind.targets.isEmpty()) {
		return from_kind;
	}
	return readBlock(QStringLiteral("elementInformations"),
			 QStringLiteral("elementInformation"));
}

JunctionRoles junctionRolesOf(const Element *junction)
{
	JunctionRoles roles;
	if (!junction) {
		return roles;
	}
		//Read from the symbol as it stands rather than out of its
		//definition once more: kindInfoFromXml() has already put every
		//name it does not know into the element's data, and this is
		//looked up once per junction connection per wire in the strip,
		//the cable list and the wiring lists (#1500)
	const ElementData data = junction->elementData();
	QString targets[3];
	const QStringList target_keys = junctionTargetKeys();
	for (const auto &entry : data.m_other_kind_informations)
	{
		const int index = target_keys.indexOf(entry.first);
		if (entry.first == junctionSourceKey()) {
			roles.source = entry.second;
		} else if (index >= 0 && index < 3) {
			targets[index] = entry.second;
		}
	}
		//The targets are read by their number rather than by the order
		//the file holds them in: the chain follows them 1, 2, 3 either way
	for (const QString &target : targets) {
		if (!target.isEmpty()) {
			roles.targets << target;
		}
	}
	if (!roles.source.isEmpty() || !roles.targets.isEmpty()) {
		return roles;
	}
		//Nothing among the kind informations: a symbol written before
		//the roles moved keeps them among its element information, so
		//the definition is read for those -- only for those, which is
		//the rare case rather than every lookup (#1500)
	return junctionRolesOf(junction->location().xml());
}

QString junctionSourceKey()
{
	return QStringLiteral("junction_source");
}

QStringList junctionTargetKeys()
{
	return {QStringLiteral("junction_target_1"),
		QStringLiteral("junction_target_2"),
		QStringLiteral("junction_target_3")};
}

QStringList junctionRoleKeys()
{
	return QStringList{junctionSourceKey()} << junctionTargetKeys();
}

namespace {

/**
	@brief sameUuid
	Two uuids the same, whichever way the file wrote them: with the braces
	or without. An empty one is never the same as anything, not even as
	another empty one, so a terminal which has no uuid cannot be matched
	by accident.
	@param a first uuid
	@param b second uuid
	@return true when both name the same thing
*/
bool sameUuid(const QString &a, const QString &b)
{
	if (a.isEmpty() || b.isEmpty()) {
		return false;
	}
	if (a == b) {
		return true;
	}
	const QUuid ua(a);
	const QUuid ub(b);
	return !ua.isNull() && ua == ub;
}

} // namespace

/**
	@brief junctionPassThrough
	@return the one other connection of a junction to go on to when there is
	exactly one, and nothing when there are none or several: a junction with
	a single way out of it has nothing to tell apart (#1500).
	@param wired the other connections of that junction which carry a wire
*/
QString junctionPassThrough(const QStringList &wired)
{
	return wired.size() == 1 ? wired.first() : QString();
}

/**
	@brief junctionChainRoles
	@return the two connections of a chain around @a at: the one the wire
	comes from, and the one it goes on to, either of them empty when there
	is none.

	The chain itself -- source, then target 1, then target 2, then target 3
	-- read as plain uuids rather than as elements, so the drawing and the
	lists, which hold their rows as uuids, follow one rule (#1500).

	@param source the connection the wire comes in at, empty when the
	junction has none set
	@param targets where it goes on to, in the order the lists follow them
	@param at the connection to read the chain at, empty for none
	@return {the connection before, the connection after}, in chain order
*/
QPair<QString, QString> junctionChainRoles(const QString &source, const QStringList &targets,
					   const QString &at)
{
	const QPair<QString, QString> nowhere;
	if (source.isEmpty() || at.isEmpty()) {
			//No source set: there is no chain to read (#1500)
		return nowhere;
	}
	if (sameUuid(at, source)) {
			//The source comes from nowhere and leads on to the first
			//target
		return qMakePair(QString(), targets.isEmpty() ? QString()
							     : targets.first());
	}
	int index = -1;
	for (int i = 0 ; i < targets.size() ; ++i)
	{
		if (sameUuid(at, targets.at(i))) {
			index = i;
			break;
		}
	}
	if (index < 0) {
			//A connection the definition gives no role
		return nowhere;
	}
		//What leads to it, and what it leads on to: a target in the
		//middle of the chain has both, the first one only what leads
		//to it, the last one only what it leads on to
	const QString before = index == 0 ? source : targets.at(index - 1);
	const QString after = index + 1 < targets.size() ? targets.at(index + 1)
							: QString();
	return qMakePair(before, after);
}

QPair<Terminal *, Terminal *> junctionChainNeighbours(Terminal *at)
{
	const QPair<Terminal *, Terminal *> nowhere(nullptr, nullptr);
	if (!at || !at->parentElement()) {
		return nowhere;
	}
	Element *junction = at->parentElement();
	if (!(junction->linkType() & Element::Junction)) {
		return nowhere;
	}
	const JunctionRoles roles = junctionRolesOf(junction);

		//The connection of this junction a uuid names
	const auto connection = [&junction](const QString &terminal_uuid) {
		for (Terminal *candidate : junction->terminals())
		{
			if (sameUuid(candidate->uuid().toString(), terminal_uuid)) {
				return candidate;
			}
		}
		return static_cast<Terminal *>(nullptr);
	};

	//The chain as uuids, read by the one rule the lists read it by
	const auto chain = junctionChainRoles(roles.source, roles.targets,
					      at->uuid().toString());
	Terminal *before = chain.first.isEmpty() ? nullptr : connection(chain.first);
	Terminal *after = chain.second.isEmpty() ? nullptr : connection(chain.second);
	if (!before && !after) {
			//The chain does not say, or names a connection this
			//symbol does not have -- which is how a corner whose
			//source points at a terminal it was never drawn with
			//still passes a wire on (#1500). A junction with one way
			//out of it has nothing to tell apart, so the wire goes
			//that way without needing a source set on it.
		QStringList wired;
		for (Terminal *other : junction->terminals())
		{
			if (other != at && !other->conductors().isEmpty()) {
				wired << other->uuid().toString();
			}
		}
		const QString way_on = junctionPassThrough(wired);
		if (way_on.isEmpty()) {
				//More than one way on, or none at all: nothing
				//to follow, and nothing to guess (#1500)
			return nowhere;
		}
		return qMakePair(static_cast<Terminal *>(nullptr), connection(way_on));
	}
	return qMakePair(before, after);
}


/**
	@brief Terminal::shiftInSymbol
	Move the terminal by @p offset in the coordinates of its symbol, as its
	definition moved it: the symbol's insertion point moved (see
	Element::followMovedOrigin()) or the terminal itself did (see
	Element::followMovedTerminals()). The attached conductors are not told:
	in the first case the symbol moves back by the same offset right after,
	in the second they are redrawn once all the terminals moved.
*/
void Terminal::shiftInSymbol(const QPointF &offset)
{
	prepareGeometryChange();
	d->m_pos += offset;
	init();
	update();
}

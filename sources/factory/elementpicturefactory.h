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
#ifndef ELEMENTPICTUREFACTORY_H
#define ELEMENTPICTUREFACTORY_H

#include <QColor>
#include <QMutex>
#include <QSharedPointer>
#include <QHash>
#include <QMap>
#include <QMultiHash>
#include <QSet>
#include <QPair>
#include <QString>
#include <QTransform>
#include <QColor>

class ElementsLocation;
class QPicture;
class QUuid;
class QDomElement;
class QPainter;
class QGraphicsSimpleTextItem;

/**
	@brief The ElementPictureFactory class
	This class is singleton factory, use
	to create and get the picture use by elements
*/
class ElementPictureFactory
{
	public :
			/// The parts of a drawing kept readable about the same pivot
			/// (attribute readable="x,y" of a line, a polygon, an arc...):
			/// the strokes of a letter, which stays upright and unmirrored
			/// where the element that turns or mirrors its symbol puts the
			/// pivot. The lists are those of primitives.
		struct readable_parts
		{
			QPointF m_pivot;
			QList<QLineF> m_lines;
			QList<QRectF> m_rectangles;
			QList<QRectF> m_circles;
			QList<QVector<QPointF>> m_polygons;
			QList<QVector<qreal>> m_arcs;
		};

		struct primitives
		{
			QList<QLineF> m_lines;
			QList<QRectF> m_rectangles;
			QList<QRectF> m_circles;
			QList<QVector<QPointF>> m_polygons;
			QList<QVector<qreal>> m_arcs;
			QList<QGraphicsSimpleTextItem*> m_texts;
				/// The parts kept readable, by pivot, as the symbol has
				/// them; they are in none of the lists above
			QList<readable_parts> m_readable;
				/// Whether each part above shows on paper: a visible
				/// line or fill. False for a part drawn with no pen
				/// (line-weight none), a white or transparent pen and no
				/// fill, and for a picture's outline. One per part, in
				/// the same order.
			QList<bool> m_lines_drawn;
			QList<bool> m_rectangles_drawn;
			QList<bool> m_circles_drawn;
			QList<bool> m_polygons_drawn;
			QList<bool> m_arcs_drawn;
		};
		
		
		/**
			@brief instance
			@return The instance of the factory
		*/
		static ElementPictureFactory* instance()
		{
			static QMutex mutex;
			if (!m_factory)
			{
				mutex.lock();
				if (!m_factory) {
					m_factory = new ElementPictureFactory();	
				}
				mutex.unlock();
			}
			return m_factory;
		}
		
		/**
			@brief dropInstance
			Drop the instance of factory
		*/
		static void dropInstance()
		{
			static QMutex mutex;
			if (m_factory)
			{
				mutex.lock();
				delete m_factory;
				m_factory = nullptr;
				mutex.unlock();
			}
		}

			/// The choices of a placed element among the options of its
			/// symbol (ElementOptions::Choices): none draws the defaults
		using Choices = QMap<QString, QString>;
			/// The entry of the choices which draws the symbol in another
			/// colour than black (a colour name): only the ink changes, the
			/// white that masks and the colours chosen in the symbol stay
		static QString inkChoice() { return QStringLiteral("__ink"); }
			/// The entry of the choices which draws the "normal" and the
			/// "strong" (hight) line weights of a P&ID symbol with the
			/// widths its project sets (step 10-e-2), in px: weightsText().
			/// Each drawing has its key, as for the ink; a symbol of no
			/// family (pid_family) is drawn as always.
		static QString weightsChoice() { return QStringLiteral("__weights"); }
			/// A choice reserved to the program, not an option of the
			/// symbol: how the project of a controlled valve shows its fail
			/// position (PidCodification::failMarkToString(), step 10-f-2),
			/// given only when it is not the arrow. Kept among the options
			/// resolved, so that a part may say show_if="__fail_mark=arrow,both";
			/// not given, the condition is left aside and the part drawn, as
			/// a version of QElectroTech which knows nothing of it draws it.
		static QString failMarkChoice() { return QStringLiteral("__fail_mark"); }
			/// The value of weightsChoice() for @p normal_px and
			/// @p strong_px, 0 for one drawn as always
		static QString weightsText(qreal normal_px, qreal strong_px);

			/// The "thin" line weight of an element part, in px: 0.5 px as
			/// drawn since always, or @a thin_px (thinPx()) for a folio of
			/// a project drawn to scale; 0 is as always
		static qreal thinWidth(qreal thin_px);
			/// The thin line weight in a project drawn to scale: 0.18 mm
			/// (ISO 128-20 very thin) at @a px_per_mm pixels per mm
		static constexpr qreal thin_line_mm = 0.18;
			/// The other weights of a symbol part in a project drawn to
			/// scale that asks for them, in mm: line groups of ISO 128-20,
			/// thick 0.5 mm being twice thin 0.25 mm, and 1.0 mm for the
			/// extra thick one
		static constexpr qreal normal_line_mm = 0.25;
		static constexpr qreal thick_line_mm = 0.5;
		static constexpr qreal extra_thick_line_mm = 1.0;
		static qreal thinPx(qreal px_per_mm);
			/// The width in px of the line weight @a weight of a symbol
			/// part ("thin", "normal", "hight" or "eleve"), 0 for another
			/// one. @a thin_px (thinPx()) is 0 for the plain drawing:
			/// 0.5, 1, 2 and 5 px. @a iso_px_per_mm is 0 unless the
			/// project is drawn to scale and draws the weights at the
			/// widths of ISO 128-20: then they are in mm at that many px
			/// per mm. Thin follows @a thin_px in both cases.
		static qreal weightWidth(const QString &weight, qreal thin_px, qreal iso_px_per_mm = 0);
			/// @a color : the colour the definition's own colours are
			/// drawn in, for a symbol whose definition says it takes the
			/// colour of its conductors. An invalid colour draws the
			/// definition exactly as it is, which is what every symbol
			/// that does not say so gets.
		void getPictures(const ElementsLocation &location, QPicture &picture, QPicture &low_picture,
						 const Choices &choices = Choices(), qreal thin_px = 0,
						 const QColor &color = QColor(), qreal iso_px_per_mm = 0);
		void getReadablePictures(const ElementsLocation &location, const QTransform &texts_transform,
								 const QTransform &parts_transform,
								 QPicture &picture, QPicture &low_picture,
								 const Choices &choices = Choices(), qreal thin_px = 0,
								 const QColor &color = QColor(), qreal iso_px_per_mm = 0);
			/// Whether the symbol at @p location has a part kept readable
			/// (attribute readable="x,y", see readable_parts), whatever its
			/// options draw
		bool hasReadableParts(const ElementsLocation &location);
			/// The pivot the part @p part of a drawing is kept readable
			/// about, if it is: a line, a rectangle, an ellipse, a circle,
			/// an arc or a polygon whose attribute readable is "x,y". A
			/// text has its own rule (getReadablePictures()).
		static bool readablePivot(const QDomElement &part, QPointF &pivot);
		QPixmap pixmap(const ElementsLocation &location, const Choices &choices = Choices());
		QByteArray getSvg(const ElementsLocation &location);
			/// The side of the square thumbnail of every P&ID symbol, framed
			/// on what it draws (pixmap()): one size for all, so that the
			/// names of a collection stand in line
		static int pidThumbnailSide() { return 64; }
			/// The part of that side what a P&ID symbol of the family
			/// @p family draws spans at most, the rest a margin around it:
			/// an equipment (a pump, its motor above it) fills more, a valve
			/// less (0.87 made the valves too large, 0.7 the pumps too
			/// small, the user's choice of 23/11)
		static qreal pidThumbnailFill(const QString &family) {
			return family == QLatin1String("equipment") ? 0.87 : 0.7;
		}
		ElementPictureFactory::primitives getPrimitives(const ElementsLocation &location,
														const Choices &choices = Choices());
		void dropCache(const ElementsLocation &location);
		QPicture pictureFromDefinition(const QDomElement &definition,
									   const Choices &choices = Choices()) const;
			/// What the parts of the symbol at @p location drawn with the
			/// options @p choices cover, of those whose show_if speaks of
			/// one of @p options (ElementOptions::optionNames()): where a
			/// mark about these options goes. Empty when none is drawn.
		QRectF optionPartsRect(const ElementsLocation &location, const Choices &choices,
							   const QStringList &options);

	private:
		ElementPictureFactory() {}
		ElementPictureFactory (const ElementPictureFactory &);
		ElementPictureFactory operator= (const ElementPictureFactory &);
		~ElementPictureFactory();

		static QUuid cacheKey(const ElementsLocation &location, const Choices &choices = Choices());
		static QUuid thinKey(const QUuid &key, qreal thin_px, qreal iso_px_per_mm = 0);
			/// The key of the drawing of a definition whose colours are
			/// @a color, beside the plain one: cached for each colour a
			/// symbol takes from its conductors, see colourKey()
		static QUuid colourKey(const QUuid &key, const QColor &color);
		static QUuid keyFor(const ElementsLocation &location, qreal thin_px, const QColor &color,
							const Choices &choices = Choices(), qreal iso_px_per_mm = 0);
		static int readableKey(const QTransform &texts_transform,
							   const QTransform &parts_transform = QTransform());
		bool build(const ElementsLocation &location, QPicture *picture=nullptr, QPicture *low_picture=nullptr,
				   const QTransform &texts_transform=QTransform(), const Choices &choices = Choices(),
				   qreal thin_px=0, const QColor &color=QColor(), qreal iso_px_per_mm=0,
				   const QTransform &parts_transform=QTransform());
		void dropKey(const QUuid &uuid);
		void parseElement(const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parsePart   (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseLine   (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseRect   (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseEllipse(const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseCircle (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseArc    (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parsePolygon(const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseText   (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parseImage  (const QDomElement &dom, QPainter &painter, primitives &prim) const;
		void parsePlcTable(const QDomElement &dom, const QDomElement &plc_data, QPainter &painter) const;
		void setPainterStyle(const QDomElement &dom, QPainter &painter) const;
		static bool drawsSomething(const QPainter &painter, bool filled = true);
			/// @a color, one colour of the definition, in the colour the
			/// drawing takes: itself when there is none to take or when it
			/// is white, which covers what is under it rather than inks it
		QColor buildColor(const QColor &color) const;
		
		QHash<QUuid, QPicture> m_pictures_H;
		QHash<QUuid, QPicture> m_low_pictures_H;
			/// Drawings whose texts read normally once an element has
			/// mirrored or turned them, by element and readableKey(), see
			/// getReadablePictures()
		QHash<QPair<QUuid, int>, QPicture> m_readable_pictures_H;
		QHash<QPair<QUuid, int>, QPicture> m_readable_low_pictures_H;
			/// What build() undoes on each text, read by parseText()
		QTransform m_build_texts_undo;
			/// What build() undoes on each part kept readable, about its
			/// pivot: read by parseElement()
		QTransform m_build_parts_undo;
			/// See hasReadableParts(), by cacheKey(); emptied by dropCache()
		QHash<QUuid, bool> m_has_readable_parts_H;
			/// See inkChoice(), for the drawing being built
		QColor m_build_ink;
			/// The drawing being built is that of a P&ID symbol (pid_family)
		bool m_build_pid = false;
			/// What build() draws thin lines with, read by setPainterStyle()
		qreal m_build_thin_px = 0;
			/// What build() draws the normal and the strong line weights of
			/// a P&ID symbol with (weightsChoice()), 0 as always: read by
			/// setPainterStyle()
		qreal m_build_normal_px = 0;
		qreal m_build_strong_px = 0;
			/// px per mm of the weights in mm of the build, 0 for 1, 2 and 5 px
		qreal m_build_iso_px_per_mm = 0;
			/// What build() draws the definition's colours in, read by
			/// setPainterStyle() and parseText(); invalid draws it as the
			/// definition has it
		QColor m_build_color;
			/// The thin widths drawings were cached for, see dropCache()
		QSet<QPair<qreal, qreal>> m_thin_widths;
			/// The colours drawings were cached in, so dropCache() can
			/// find their keys again, see colourKey()
		QSet<QRgb> m_colours;
		QHash<QUuid, QPixmap> m_pixmap_H;
		QHash<QUuid, primitives> m_primitives_H;
			/// The keys of the drawings of a symbol with options chosen
			/// (cacheKey() with choices), by the key of its plain drawing,
			/// for dropCache()
		QMultiHash<QUuid, QUuid> m_option_keys;
			/// See optionPartsRect(), emptied by dropCache()
		QHash<QString, QRectF> m_option_parts_rects;
		static ElementPictureFactory* m_factory;
};

#endif // ELEMENTPICTUREFACTORY_H

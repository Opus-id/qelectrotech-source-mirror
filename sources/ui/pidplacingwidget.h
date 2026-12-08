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
#ifndef PIDPLACINGWIDGET_H
#define PIDPLACINGWIDGET_H

#include "../PropertiesEditor/propertieseditorwidget.h"

#include <QList>
#include <QPointer>

class AbstractElementPropertiesEditorWidget;
class Diagram;
class Element;

/**
	@brief The PidPlacingWidget class
	The panel "Symbol to place" of the selection properties (step 9b-2e of
	the P&ID fork): while a symbol follows the mouse, what its copies will
	be, in the sections of the P&ID tab of a placed symbol which make sense
	before it is placed: Type and options (ElementOptionsWidget), Tag
	(ElementTagWidget, its order greyed) and Nozzles (ElementNozzlesWidget);
	neither its line, its data nor its comment, nor the other tabs. Each
	section sets the symbol which follows the mouse as it is, with no undo
	(DiagramEventAddElement::tuneOptions(), tuneTag(), tuneNozzles()): every
	copy dropped until the tool ends takes it, and is undone in one step.
	The panel shows it whatever is selected, for a symbol which has one of
	these sections; never in the Electric profile (wanted()).
*/
class PidPlacingWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidPlacingWidget(Element *pending, QWidget *parent = nullptr);

			/// The symbol being placed on @p diagram the panel of its
			/// selection shows: out of the Electric profile, one which has
			/// options, a tag or nozzles; nullptr else
		static Element *wanted(const Diagram *diagram);

			/// The symbol which follows the mouse
		Element *element() const { return m_element; }
		QString title() const override;
			/// The sections shown, in their order
		QList<AbstractElementPropertiesEditorWidget *> sections() const { return m_sections; }
			/// The section of class @p Section, nullptr when it is not shown
		template <class Section> Section *section() const
		{
			for (AbstractElementPropertiesEditorWidget *shown : m_sections) {
				if (auto *found = qobject_cast<Section *>(shown)) return found;
			}
			return nullptr;
		}

	private:
		QPointer<Element> m_element;
		QList<AbstractElementPropertiesEditorWidget *> m_sections;
};

#endif // PIDPLACINGWIDGET_H

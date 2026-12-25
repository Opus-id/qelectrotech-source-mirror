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
#ifndef PIDSELECTIONWIDGET_H
#define PIDSELECTIONWIDGET_H

#include <PropertiesEditor/propertieseditorwidget.h>

#include <QList>
#include <QPointer>

class Element;
class MultiElementInfoWidget;
class PidSelectionCommentWidget;
class PidSelectionDataWidget;
class PidSelectionNozzlesWidget;
class PidSelectionOptionsWidget;
class PidSelectionTagWidget;
class QGraphicsItem;
class QLabel;
class QTabWidget;

/**
	@brief The PidSelectionWidget class
	The properties of a selection of several symbols, P&ID ones among them
	(step 5l-1e), in two tabs:
	- "P&ID", shown first: the sections of the P&ID tab of one symbol
	  (ElementPropertiesWidget), in the same order, each editing the symbols
	  it means something for: "Type and options"
	  (PidSelectionOptionsWidget), "Tag" (PidSelectionTagWidget), "Data"
	  (PidSelectionDataWidget), "Comment" or "Slope"
	  (PidSelectionCommentWidget), then "Nozzles"
	  (PidSelectionNozzlesWidget);
	- "Information": MultiElementInfoWidget, as it is for any selection,
	  hidden when no symbol of the selection takes information.
	A selection of electrical symbols alone keeps MultiElementInfoWidget.
*/
class PidSelectionWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidSelectionWidget(const QList<Element *> &elements,
									int other_items = 0,
									QWidget *parent = nullptr);

			/// The elements of @p items
		static QList<Element *> elementsOf(const QList<QGraphicsItem *> &items);
			/// One section at least has something to edit in @p elements: the
			/// selection takes this editor rather than MultiElementInfoWidget
			/// alone
		static bool isWanted(const QList<Element *> &elements);

			/// Edit @p elements, forgetting any pending change; @p other_items
			/// other selected items are left alone
		void setElements(const QList<Element *> &elements, int other_items = 0);

		PidSelectionOptionsWidget *optionsWidget() const {return m_options;}
		PidSelectionTagWidget *tagWidget() const {return m_tag;}
		PidSelectionDataWidget *dataWidget() const {return m_data;}
		PidSelectionCommentWidget *commentWidget() const {return m_comment;}
		PidSelectionNozzlesWidget *nozzlesWidget() const {return m_nozzles;}
		MultiElementInfoWidget *informationWidget() const {return m_information;}

		void apply() override;
		void reset() override;
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

	private:
			/// A section of the P&ID tab and its title, shown together
		struct Section
		{
			QWidget *title = nullptr;
			PropertiesEditorWidget *widget = nullptr;
		};
		Section addSection(PropertiesEditorWidget *widget);
		static void showSection(const Section &section, bool shown);
		void applyPending();

		QList<QPointer<Element>> m_elements;
		QTabWidget *m_tab = nullptr;
		QWidget *m_pid_tab = nullptr;
		QLabel *m_header = nullptr;
		Section m_options_section;
		Section m_tag_section;
		Section m_data_section;
		Section m_comment_section;
		Section m_nozzles_section;
		PidSelectionOptionsWidget *m_options = nullptr;
		PidSelectionTagWidget *m_tag = nullptr;
		PidSelectionDataWidget *m_data = nullptr;
		PidSelectionCommentWidget *m_comment = nullptr;
		PidSelectionNozzlesWidget *m_nozzles = nullptr;
		MultiElementInfoWidget *m_information = nullptr;
};

#endif // PIDSELECTIONWIDGET_H

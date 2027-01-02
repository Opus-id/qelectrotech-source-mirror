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
#ifndef ELEMENTOPTIONSWIDGET_H
#define ELEMENTOPTIONSWIDGET_H

#include "../ElementsCollection/elementslocation.h"
#include "../properties/elementoptions.h"
#include "abstractelementpropertieseditorwidget.h"

#include <QList>
#include <QPair>
#include <QSize>

class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QIcon;
class QPalette;
class QTimer;
class QToolButton;
class QUndoCommand;

/**
	@brief The ElementOptionsWidget class
	The "Type and options" section of the P&ID tab of the properties of a
	placed element: first the list of the types its symbol can be swapped
	for ("Change type"), then the width and the height of a symbol which
	stretches (ElementStretch), then the options of its symbol
	(ElementOptions), one list per option, such as the motor of a pump, then
	its status of works. A choice is applied at once, with undo, in the dialog of the
	element as in the dock (the drawing follows it); a type picked as well,
	as by the context menu.
*/
class ElementOptionsWidget : public AbstractElementPropertiesEditorWidget
{
		Q_OBJECT
	public:
		explicit ElementOptionsWidget(Element *element, QWidget *parent = nullptr);

			/// Whether the symbol of @p element offers options, so that this
			/// tab is worth showing
		static bool hasOptions(const Element *element);
			/// The drawing of the symbol at @p location with @p choices, for a
			/// list or a menu, its ink fit for @p palette
		static QIcon drawingIcon(const ElementsLocation &location,
								 const ElementOptions::Choices &choices,
								 const QPalette &palette);
			/// One undo step giving each of @p elements the value @p value of
			/// its option @p option; nullptr when none changes
		static QUndoCommand *choose(const QList<Element *> &elements,
									const QString &option, const QString &value,
									 QString *refusal = nullptr);
			/// The options every one of @p elements offers now (same name),
			/// each with the values they all have, at least two; in the order
			/// of the first element
		static QList<ElementOptions::Option> sharedOptions(const QList<Element *> &elements);
			/// Drawings large enough to be read in the list shown of @p list,
			/// the list closed keeping the height of the other fields
		static void showLargeDrawings(QComboBox *list);
			/// The list shown of @p list as wide as its drawings and names
		static void fitPopup(QComboBox *list);
			/// Show @p refusal in a bubble under @p field, once the key or
			/// the click which was refused is over: it would close it
		static void showRefusal(QWidget *field, const QString &refusal);
			/// The size of the drawings in the list shown of a type or of an
			/// option
		static QSize listIconSize() { return QSize(64, 32); }
			/// The tool tip of the value @p value of the option @p option, in
			/// its list or menu: what it means, said by the symbol, then, for
			/// @p element if given, what choosing it does to its data (step
			/// 9a-quinquies); empty when there is nothing to say
		static QString valueToolTip(const ElementOptions::Value &value, const QString &option,
									const Element *element = nullptr);

		void setElement(Element *element) override;
		void apply() override;
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// The choices the lists give, the others of the element kept; a
			/// default chosen is no choice, so that the element is saved as
			/// one that chose nothing
		ElementOptions::Choices chosen() const;
			/// The list of the option @p name, or nullptr
		QComboBox *comboFor(const QString &name) const;
			/// The list of the types: the symbol of the element and those
			/// it can be swapped for, by name
		QComboBox *typeList() const { return m_type; }
			/// The width and the height of a symbol which stretches, in mm of
			/// paper; nullptr for a direction which does not
		QDoubleSpinBox *widthBox() const { return m_width; }
		QDoubleSpinBox *heightBox() const { return m_height; }
			/// Beside the first of these boxes: the handles on the folio
			/// (ElementSizeHandles). Hidden in a dialog, which keeps the folio
			/// from the mouse; nullptr without boxes
		QToolButton *sizeButton() const { return m_size_button; }
			/// The symbol of each line of typeList()
		QList<ElementsLocation> types() const { return m_types; }

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		void buildLists();
		void buildTypeList();
		void fillTypeList();
		void typePicked(int index);
		void buildSizeBoxes();
		void updateSizeBoxes();
		void applySize();
		void showSizeHandles();
		void symbolSizeChanged();

		QFormLayout *m_layout = nullptr;
			/// The type of the element, then the options
		QComboBox *m_type = nullptr;
		QList<ElementsLocation> m_types;
		QDoubleSpinBox *m_width = nullptr;
		QDoubleSpinBox *m_height = nullptr;
		QToolButton *m_size_button = nullptr;
			/// Several clicks on an arrow of a box are one change
		QTimer *m_size_timer = nullptr;
			/// One list per option, with the name of its option
		QList<QPair<QString, QComboBox *>> m_lists;
			/// The status of works, for a symbol of a family of objects
		QComboBox *m_status = nullptr;
};

#endif // ELEMENTOPTIONSWIDGET_H

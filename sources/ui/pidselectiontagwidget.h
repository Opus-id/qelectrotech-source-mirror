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
#ifndef PIDSELECTIONTAGWIDGET_H
#define PIDSELECTIONTAGWIDGET_H

#include <PropertiesEditor/propertieseditorwidget.h>

#include <QList>
#include <QPointer>

class Element;
class QCheckBox;
class QComboBox;
class QETProject;
class QLabel;
class QLineEdit;
class QPushButton;

/**
	@brief The PidSelectionTagWidget class
	The tag of several P&ID symbols at once, the "Tag" section of the P&ID
	tab of a selection (PidSelectionWidget): "on dessine d'abord, on repère
	ensuite". It edits the symbols of the selection which a model of tag of
	their project labels (taggedElements()), the others being left alone:
	- the functional unit, the plant of QElectroTech, the very key the
	  "Plant" row of the information writes, the units of the codification
	  offered;
	- the train;
	- the item code when every symbol selected is a valve, the set pressure
	  when every one is a safety valve; a safety valve which comes to have
	  one gets the text showing it, as in the tag of one symbol;
	- "Number":the symbols without an order get the next ones, folio by
	  folio, then from left to right and from top to bottom
	  (PidTag::newOrders()); with "Number again", every symbol of the
	  selection, the orders it had being freed;
	- "Apply the identifiers": each symbol takes the identifier its project
	  gives it now (PidTag::identifierUndo(), step 9e), as after a change of
	  the list of identifiers of the codification.
	Giving a unit or a train numbers nothing. Each change is one undo step,
	never joined to another one.
*/
class PidSelectionTagWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidSelectionTagWidget(const QList<Element *> &elements,
									   QWidget *parent = nullptr);

			/// The elements of @p elements whose tag a model of their project
			/// makes: equipments, valves and instruments
		static QList<Element *> taggedElements(const QList<Element *> &elements);
			/// @p elements has at least one of them, or is made of valves,
			/// which have an item code without any model: this section is shown
		static bool isWanted(const QList<Element *> &elements);

		void setElements(const QList<Element *> &elements);

		void apply() override;
		void reset() override;
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// "Number", as the button: the pending changes applied first,
			/// those of the panel as well (aboutToApply())
			/// @return how many symbols were given an order
		int number();
			/// The change "Number" would make, or nullptr when none
		QUndoCommand *numberingUndo() const;
			/// "Apply the identifiers", as the button: the pending changes
			/// applied first. @return how many symbols changed identifier
		int applyIdentifiers();

			/// As the user would: type, tick
		void setUnitText(const QString &text);
		void setNumberAgain(bool again);
		QString unitText() const;
		QString trainText() const;
		bool unitIsMixed() const {return m_unit_mixed;}
			/// The units offered, as their codes, in their order
		QStringList offeredUnits() const;

	signals:
			/// A button is about to change the symbols: what is pending
			/// elsewhere in the panel goes first
		void aboutToApply();
			/// The symbols were changed by this section: the others read them
			/// again
		void applied();

	private:
			/// A field shown when every symbol selected has the information
			/// @a key in its tag (ElementTagWidget::shownKeys())
		struct ValveField
		{
			QString key;
			QLabel *title = nullptr;
			QLineEdit *edit = nullptr;
				/// What it shows in grey when the symbols have no value
			QString example;
			QString initial;
			bool mixed = false;
			bool shown = false;
		};

		QList<Element *> selected() const;
		QList<Element *> tagged() const;
		QETProject *project() const;
		QString unitCode() const;
		bool unitIsSet() const;
		bool trainIsSet() const;
		static bool isSet(const ValveField &field);
		static bool allHave(const QList<Element *> &elements, const QString &key);
		void fillUnits();
		void readElements();
		void ownFieldDone();
		void elementInfoChanged();
		void push(QUndoCommand *undo);

		QList<QPointer<Element>> m_selected;
		QList<QPointer<Element>> m_tagged;
		QPointer<QETProject> m_project;

		QLabel *m_header = nullptr;
		QComboBox *m_unit = nullptr;
		QLineEdit *m_train = nullptr;
		QList<ValveField> m_valve_fields;
		QCheckBox *m_again = nullptr;
		QPushButton *m_number = nullptr;
		QPushButton *m_identifiers = nullptr;
		QLabel *m_result = nullptr;

		QString m_unit_initial;
		QString m_train_initial;
		bool m_unit_mixed = false;
		bool m_train_mixed = false;
		bool m_updating = false;
		bool m_applying = false;
		bool m_refresh_pending = false;
};

#endif // PIDSELECTIONTAGWIDGET_H

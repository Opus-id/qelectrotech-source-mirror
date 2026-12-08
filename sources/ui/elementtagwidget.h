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
#ifndef ELEMENTTAGWIDGET_H
#define ELEMENTTAGWIDGET_H

#include "abstractelementpropertieseditorwidget.h"

#include <diagramcontext.h>

#include <QPointer>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QETProject;

/**
	@brief The ElementTagWidget class
	The tab of the properties of a placed P&ID symbol where its tag is made
	(PidTag): its functional unit, picked in the list of its project or
	typed, its train and its order; the identifier comes from the symbol.
	An instrument has letters of identification instead (PidTag::lettersKey()),
	typed in capitals, those of its project offered while they are typed
	(PidCodification::instrument_letters). The tab shows the label the model of the project makes of them, and
	tells when another element of the project already has it. Live, a field
	is applied when it is left, with undo.

	An instrument has besides what is written beside its bubble (step 9g,
	besideKeys()): what an analyser measures, those of its project offered
	(PidCodification::analysis_parameters), another typed as it is, and the
	limits of its measurement, high and low, typed in capitals. A text
	showing one is placed by the same change when it is first filled
	(Element::newPidText()); emptied, the text stays and shows nothing.

	A valve has the code of its item (PidTag::componentKey(), step 10-f),
	which a model writes by {component}. A controlled valve has letters
	too, typed: while it has none and is joined to a bubble by a signal
	line, it follows it (PidValveTag): its unit, train and order are those
	of the bubble, shown and not typed, and the tab says which bubble.

	When the project has a model of tag for the family, an empty order is
	given the next one of its unit, identifier and train
	(PidTag::nextOrder()) as soon as the unit is there, and follows them
	while it is untouched; "Next number" gives it again on demand. An order
	typed is never changed. When the model shows the train ({train}, not
	{train:-}) and trains are numbers, a tag with an order and no train gets
	train 0, so that all tags have as many digits (PidTag::zeroForNoTrain()).
	When the project writes trains in letters, the train is one letter, in
	capitals, and a 0 written before reads as none (step 10-g-bis).

	The symbol being placed (step 9b-2e, DiagramEventAddElement::placing()):
	its fields are written on it as they are, for every copy dropped, with no
	undo and no text placed on it; its order is greyed, never filled: a copy
	is numbered once placed.
*/
class ElementTagWidget : public AbstractElementPropertiesEditorWidget
{
		Q_OBJECT
	public:
		explicit ElementTagWidget(Element *element, QWidget *parent = nullptr);

			/// Whether @p element is a P&ID symbol that takes a tag: an
			/// equipment, a valve or an instrument
		static bool isWanted(const Element *element);
			/// The keys of the information of @p element this section shows:
			/// the fields of its tag, the letters for an instrument or a
			/// controlled valve, the code of the item for a valve; none
			/// when it is not wanted
		static QStringList shownKeys(const Element *element);
			/// The keys of what is written beside an instrument bubble: the
			/// parameter analysed, the high and the low limits
		static QStringList besideKeys();
			/// The limits typed in @p field, in capitals, one space between
			/// two
		static QString limitsOf(const QLineEdit *field);
			/// The field @p field of a train as @p letters says trains are
			/// written (PidCodification::train_letters, step 10-g-bis):
			/// numbers, or one letter, put in capitals as it is typed
		static void fitTrainField(QLineEdit *field, bool letters);

		void setElement(Element *element) override;
		void apply() override;
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// The information of the element with the fields of the tab and
			/// the label they make
		DiagramContext edited() const;
			/// edited(), a field left empty which the element has not left
			/// out: what apply() gives the element
		DiagramContext written() const;

		QComboBox *unitField() const { return m_unit; }
		QComboBox *lettersField() const { return m_letters; }
			/// The letters are asked: the element is an instrument, or a
			/// controlled valve (step 10-f)
		bool asksLetters() const;
			/// The element is an instrument: what is written beside its
			/// bubble is asked
		bool isInstrument() const;
			/// The element is a valve: the code of its item is asked
		bool isValve() const;
		QLineEdit *componentField() const { return m_component; }
			/// The element is a safety valve: its set pressure is asked,
			/// written under its tag with the DN of its nozzles (step 10-f-2)
		bool isSafetyValve() const;
		QLineEdit *setPressureField() const { return m_set_pressure; }
			/// What the tab says of the bubble a valve follows; hidden else
		QLabel *loopShown() const { return m_loop; }
		QLineEdit *trainField() const { return m_train; }
		QLineEdit *orderField() const { return m_order; }
		QPushButton *nextButton() const { return m_next; }
		QComboBox *analysisField() const { return m_analysis; }
		QLineEdit *limitsHighField() const { return m_limits_high; }
		QLineEdit *limitsLowField() const { return m_limits_low; }
		QLabel *labelShown() const { return m_label; }
		QLabel *duplicateShown() const { return m_duplicate; }

	private:
		void fillUnits();
		void fillLetters();
		void fillAnalyses();
		QString unitCode() const;
		QString lettersCode() const;
		QString analysisCode() const;
		void showLabel(const DiagramContext &information);
		void applyIfLive();
		void fillOrder(bool asked);
		void keyFieldDone();

		QComboBox *m_unit = nullptr;
		QLabel *m_identifier = nullptr;
		QLabel *m_identifier_title = nullptr;
		QComboBox *m_letters = nullptr;
		QLabel *m_letters_title = nullptr;
		QLineEdit *m_train = nullptr;
		QLineEdit *m_order = nullptr;
		QPushButton *m_next = nullptr;
			/// The order this tab put in, while it is untouched: it follows
			/// the unit and the train; an order typed is never changed
		QString m_auto_order;
		QLabel *m_label = nullptr;
		QLabel *m_duplicate = nullptr;
		QComboBox *m_analysis = nullptr;
		QLabel *m_analysis_title = nullptr;
		QLineEdit *m_limits_high = nullptr;
		QLabel *m_limits_high_title = nullptr;
		QLineEdit *m_limits_low = nullptr;
		QLabel *m_limits_low_title = nullptr;
		QLineEdit *m_component = nullptr;
		QLabel *m_component_title = nullptr;
		QLineEdit *m_set_pressure = nullptr;
		QLabel *m_set_pressure_title = nullptr;
		QLabel *m_loop = nullptr;
		QPointer<QETProject> m_project;
};

#endif // ELEMENTTAGWIDGET_H

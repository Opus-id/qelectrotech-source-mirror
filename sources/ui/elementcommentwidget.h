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
#ifndef ELEMENTCOMMENTWIDGET_H
#define ELEMENTCOMMENTWIDGET_H

#include "abstractelementpropertieseditorwidget.h"

class QLineEdit;
class QPlainTextEdit;

/**
	@brief The ElementCommentWidget class
	A section of the P&ID tab of a placed symbol which shows its comment on
	the folio (a text of the symbol taken from the element information
	"comment"): the arrows of inlet and outlet of the fluids write there
	where the fluid comes from or goes to (step 8b). The same field as the
	comment of the Informations tab, typed here without looking for it among
	the electrical ones. A field of a few lines: Enter goes to the next line,
	Tab to the next field. Live, it is applied when it is left, with undo.

	A symbol may show its comment inside a composite text too, as the off-page
	connectors and battery limits do (step 8c-1, "%{comment}" then "to
	%{notes}"); one which shows its notes there also gets a line for them:
	the tag of the equipment on the other side. Both are applied as one change.
	The Informations tab is not there to type them on a folio report.

	A slope symbol (step 10-g, C5) shows its slope above its triangle (the
	element information QETInformation::PID_SLOPE): the section, then called
	"Slope", has a line for it alone, no comment. Filled the first time, the
	text is placed in the same change (Element::newPidText()).
*/
class ElementCommentWidget : public AbstractElementPropertiesEditorWidget
{
		Q_OBJECT
	public:
		explicit ElementCommentWidget(Element *element, QWidget *parent = nullptr);

			/// Whether @p element is a P&ID symbol which shows its comment or
			/// its slope
		static bool isWanted(const Element *element);
			/// Whether a text of @p element shows its information @p key:
			/// read alone, or as %{key} in a composite text
		static bool showsInformation(const Element *element, const QString &key);
			/// Whether @p element is a slope symbol, or shows a slope
			/// (QETInformation::PID_SLOPE): the section has a line for it
		static bool showsSlope(const Element *element);

			/// The fields of this section, which that of several symbols has
			/// too (PidSelectionCommentWidget): the comment, the tag on the
			/// other side, the slope
		static QPlainTextEdit *newCommentField(QWidget *parent);
		static QLineEdit *newNotesField(QWidget *parent);
		static QLineEdit *newSlopeField(QWidget *parent);

		void setElement(Element *element) override;
		void apply() override;
		QUndoCommand *associatedUndo() const override;
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// nullptr when the symbol does not show its comment
		QPlainTextEdit *commentField() const { return m_comment; }
			/// The tag on the other side; nullptr when the symbol does not show it
		QLineEdit *notesField() const { return m_notes; }
			/// The slope; nullptr when the symbol does not show it
		QLineEdit *slopeField() const { return m_slope; }

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		QPlainTextEdit *m_comment = nullptr;
		QLineEdit *m_notes = nullptr;
		QLineEdit *m_slope = nullptr;
};

#endif // ELEMENTCOMMENTWIDGET_H

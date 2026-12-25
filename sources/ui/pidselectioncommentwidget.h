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
#ifndef PIDSELECTIONCOMMENTWIDGET_H
#define PIDSELECTIONCOMMENTWIDGET_H

#include <PropertiesEditor/propertieseditorwidget.h>

#include <QList>
#include <QPointer>

class Element;
class QLabel;

/**
	@brief The PidSelectionCommentWidget class
	The comment of several symbols at once, the tag on the other side and the
	slope: the "Comment" or "Slope" section of the P&ID tab of a selection
	(PidSelectionWidget), as ElementCommentWidget is that of one symbol. Each
	field is there when every symbol shows this information on the folio.

	A field shows what the symbols share, or says in grey that they differ.
	Left alone it changes nothing; what is typed goes to every symbol, in one
	undo step, with the text of the slope above those which get one.
*/
class PidSelectionCommentWidget : public PropertiesEditorWidget
{
		Q_OBJECT

	public:
		explicit PidSelectionCommentWidget(const QList<Element *> &elements,
										   QWidget *parent = nullptr);

			/// The informations every symbol of @p elements has a field for
		static QStringList sharedKeys(const QList<Element *> &elements);
			/// There is one at least: this section is shown
		static bool isWanted(const QList<Element *> &elements);

			/// Edit @p elements, forgetting any pending change
		void setElements(const QList<Element *> &elements);

		void apply() override;
		void reset() override {updateUi();}
		QUndoCommand *associatedUndo() const override;
			/// "Slope" when the slope alone is edited, "Comment" otherwise
		QString title() const override;
		void updateUi() override;
		bool setLiveEdit(bool live_edit) override;

			/// The section has fields now
		bool hasLines() const {return !m_keys.isEmpty();}
			/// The field of the information @p key (a QPlainTextEdit for the
			/// comment, else a QLineEdit), nullptr when it is not edited
		QWidget *fieldOf(const QString &key) const;

	signals:
			/// The symbols were changed by this section
		void applied();
			/// The symbols were read again: the section may have come to have
			/// fields, or to have none
		void refreshed();

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override;

	private:
		struct Line
		{
			QString key;
			QWidget *field = nullptr;
				/// What the field was given: while it has it, it was not touched
			QString shown;
				/// What it says in grey when nothing is typed
			QString hint;
		};

		QList<Element *> elements() const;
		static QString textOf(const QWidget *field);
		static void setTextOf(QWidget *field, const QString &text, const QString &placeholder);
		void fieldDone();
		void refreshLater();

		QList<QPointer<Element>> m_elements;
		QList<Line> m_lines;
			/// The keys of the lines shown
		QStringList m_keys;
		QLabel *m_notes_label = nullptr;
		bool m_refresh_pending = false;
};

#endif // PIDSELECTIONCOMMENTWIDGET_H

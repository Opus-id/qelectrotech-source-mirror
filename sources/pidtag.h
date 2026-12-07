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
#ifndef PID_TAG_H
#define PID_TAG_H

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <QUuid>

class DiagramContext;
class Element;
class PidCodification;
class QETProject;
class QUndoCommand;

/**
	@brief The PidTag namespace
	The tag of a P&ID symbol is made of fields, which the model of its
	project puts together into its label: the functional unit it belongs
	to, the identifier of its type (Element::getPrefix(): the one the project
	gives its symbol, PidCodification::symbol_identifiers, else the one of
	the symbol), the train it is in and its order, as "{unit} {id} {train}{order:2}".

	The unit, the train and the order are information of the placed element
	(its elementInformations, saved as any other). The functional unit is the
	plant of QElectroTech (QETInformation::ELMT_PLANT, the "=" of IEC 81346),
	the value the symbol holds itself: what a structure box or the folio
	gives is only offered (ElementTagWidget), never read into the tag, so
	that a tag never changes when its symbol is moved. The identifier comes from
	the symbol, so that changing the type of the element changes it. An
	instrument has letters of identification instead ("PT", "LIC"), typed
	on the placed element (lettersKey()), as its symbol, a bubble, may be
	any instrument: typed, they are its identifier. A model
	belongs to the project (PidCodification::tag_models), one for each family
	of objects: QElectroTech has none, and without one the label is written
	by hand, as before.
*/
namespace PidTag
{
		/// The keys of the fields in the information of an element; the
		/// unit is the plant of QElectroTech (QETInformation::ELMT_PLANT)
	QString unitKey();
	QString trainKey();
	QString orderKey();
		/// The letters of identification of an instrument, or of a
		/// controlled valve, typed
	QString lettersKey();
		/// The letters a controlled valve takes from the bubble it is
		/// joined to (PidValveTag, step 10-f): the first letter of the
		/// bubble and V ("PICSA" gives "PV"); letters typed come first
	QString loopLettersKey();
		/// The code of the item of a valve ("66KL21"), written by the
		/// field {component} of a model (step 10-f)
	QString componentKey();

		/// The family of the symbols which have letters (ElementData::m_pid_family)
	QString instrumentFamily();
		/// The family of the valves, whose tags have three models of their
		/// own besides the one of the family (modelKey())
	QString valveFamily();

		/// The keys of the models of the valves in PidCodification::tag_models,
		/// besides valveFamily(): a manual valve, a controlled valve, a
		/// safety valve (step 10-f)
	QString manualValveKey();
	QString controlledValveKey();
	QString safetyValveKey();

		/// A valve whose actuator, the value @p command of its option
		/// "command", is driven: none of none, manual, float or
		/// counterweight, which no loop drives
	bool isControlled(const QString &command);
		/// The key of the model a symbol of @p family, of class @p pid_class
		/// (ElementData::m_pid_class), whose option "command" is at @p
		/// command, takes: for a valve, safetyValveKey() for the class
		/// "safety_valve", controlledValveKey() when isControlled(), else
		/// manualValveKey(); @p family for any other
	QString modelKey(const QString &family, const QString &pid_class, const QString &command);
		/// The model of @p models (PidCodification::tag_models) of such a
		/// symbol: the one of its key, else, empty, the one of its family
	QString modelOf(const QMap<QString, QString> &models, const QString &family,
					const QString &pid_class, const QString &command);
		/// @p models has a model for a symbol of @p family, of whatever kind
	bool hasModel(const QMap<QString, QString> &models, const QString &family);

		/// @p information holds at least one field of a tag
	bool hasFields(const DiagramContext &information);

		/// The identifier of the tag of an element of @p information whose
		/// symbol gives @p prefix: its letters when it has some, else those
		/// it takes from its bubble (loopLettersKey()), else @p prefix
	QString identifier(const DiagramContext &information, const QString &prefix);
		/// The identifier of the tag of @p element (identifier() above)
	QString identifier(const Element *element);

		/// @p model shows the train ({train}, {train:N} or {train:text})
	bool showsTrain(const QString &model);
		/**
			A numbered tag of @p model has the train 0 when it has none, so
			that all the tags of the project have as many digits: when the
			trains are numbers (PidCodification::train_letters) and @p model
			writes {train} or {train:N}. Never for {train:text}, which writes
			nothing without a train (step 10-g-bis), nor for letters.
		*/
	bool zeroForNoTrain(const QString &model, const PidCodification &codification);
		/// zeroForNoTrain() for the model of @p element in its project
	bool zeroForNoTrain(const Element *element);
		/**
			The train @p train as a tag writes it: with letters
			(PidCodification::train_letters), in capitals, and none for 0,
			which numbers wrote for none; with numbers, as it is.
		*/
	QString trainText(const QString &train, const PidCodification &codification);
		/// trainText() in the project of @p element
	QString trainText(const QString &train, const Element *element);
		/// @p model shows the functional unit ({unit}): the label already
		/// says the plant, which the reference designation of IEC 81346
		/// would write a second time (Element::designationForDisplay())
	bool showsUnit(const QString &model);
		/**
			The functional unit of the nearest symbol of the line of @p
			element which has one (step 10-h, E3): the walk goes along the
			pipes of its nozzles and across the symbols placed against them
			(Terminal::contactNozzle()), through the symbols a line runs
			through (Element::pipeRun(): valves, tees, reducers), up to the
			equipment at its ends, nearest first (counted in pipes); a
			bubble starts by its process connections (a signal line to a
			nozzle, or to the signal terminal of a closure, which holds
			its line). Its folio only, built: no other folio is built. Only
			offered to the user (ElementTagWidget), never written by
			itself. @p neighbour, if given, receives the symbol it comes
			from. @return none when no symbol of the line has a unit
		*/
	QString neighbourUnit(const Element *element, const Element **neighbour = nullptr);

		/**
			The label @p model gives: {unit}, {id}, {train} and {order} are
			replaced by the fields, {order:N} by the order with N digits at
			least (zeros in front, when it is a number), {train:text} (any
			field, a text that is not a number after the colon) by the text
			then the field when the field is filled, by nothing otherwise
			(step 10-g-bis: "{order:2}{train:-}" gives "05-A" or "05"),
			and "\n" (backslash
			then n, as written in a file) starts a new line. In each line,
			spaces in a row are made one and those at the ends go, so that a
			missing field leaves no gap. An unknown {word} stays as it is.
			Nothing while a model which shows the order has none: a tag
			without its number is no tag yet, and what the model writes
			between its fields would stand alone ("47.").
			A valve has two more fields (step 10-f), given by @p more under
			their names: {component}, the code of its item, and {dn}, the DN
			of its pipes. A model without the order writes its tag whatever
			the order: "{component}-{dn}" gives "66KL21-80".
		*/
	QString label(const QString &model,
				  const QString &unit,
				  const QString &id,
				  const QString &train,
				  const QString &order,
				  const QHash<QString, QString> &more = {});
		/// @p model holds a field {component} or {dn} of a valve
	bool showsValveFields(const QString &model);
		/// @p model shows the order ({order} or {order:N}): a tag without
		/// one never is the same as another (sameTagKey())
	bool showsOrder(const QString &model);

		/**
			The label @p model gives without its identifier ({id} left out),
			for the lower half of an instrument bubble (ISA 5.1 annex B.3.1:
			the letters above, the rest below): "{unit} {id} {train}{order:2}"
			gives "U01 105". The separators the identifier leaves at the ends
			("-", ".", "_", "/") go with it.
		*/
	QString labelWithoutIdentifier(const QString &model,
								   const QString &unit,
								   const QString &train,
								   const QString &order);

		/**
			The order the next element of @p unit, @p id and @p train gets in
			@p project: one more than the highest order these hold, 1 when
			there is none. A number freed by a deletion is not given again
			while a higher one is held: it may stand on a document already
			sent. Orders which are no number do not count, and "05" is 5;
			no train counts as train 0.
			@p besides, the element being numbered, is left out. The folios
			not built yet (lazy folios) count, read from the project database.
			No counter is kept anywhere: the project is read each time.
			The instruments (@p family instrumentFamily()) are numbered by
			loop (ANSI/ISA-5.1, annex A.6), a number being that of a loop which
			several instruments share (PT 105, PIC 105): their order is
			counted by unit and train whatever their letters (in series), or
			by unit, train and measured variable, the first letter, when the
			project says so (PidCodification::parallel_numbering).
			An order whose tag another element holds, counted apart (another
			family: a pump PC and a controller PC whose models write them
			alike), is skipped (sameTagKey()): numbering never makes a
			duplicate.
		*/
	int nextOrder(QETProject *project,
				  const QString &unit,
				  const QString &id,
				  const QString &train,
				  const Element *besides = nullptr,
				  const QString &family = QString());

		/**
			After a paste or the copy of a folio: a pasted element whose tag
			(unit, identifier, train, order) another element of @p project
			holds gets the next order (nextOrder(), by loop for an
			instrument: the instruments of a loop copied whole get the same
			new order), when @p renumber; one
			which holds it alone keeps it (a cut and paste). Folio by folio,
			then from left to right and from top to bottom. Every pasted
			element with a tag and a model then writes its label again, which
			the "erase the label on copy" preference may have emptied. Only
			for elements that are not in an undo stack yet: nothing here is
			undone on its own.
			With @p fresh (the copies of a "Create similar", new devices),
			every pasted element with a tag gets the next order, the one
			without an order too, whatever @p renumber says, and its texts
			take their place around their anchor as the label grows.
			@return how many elements were given another order
		*/
	int numberPasted(QETProject *project,
					 const QList<Element *> &pasted,
					 bool renumber = true,
					 bool fresh = false);

		/// Which elements newOrders() gives an order
	enum class Numbering {
		Clashing,   ///< as numberPasted(): an order another element holds
		Fresh,      ///< as numberPasted() with fresh: every element
		Unnumbered, ///< the elements without an order; the others keep theirs
		All         ///< every element again, the orders it had being freed
	};

		/**
			The orders numberPasted() would give @p elements, by @p how,
			nothing being written: the element and its new order, for
			those which get one. The elements are taken folio by folio, then
			from left to right and from top to bottom, each after the highest
			order the other elements of @p project hold in its unit, identifier
			and train (its loop, for an instrument). With All, instruments
			which had the same order still share one (a loop stays a loop).
			An order is taken when another element holds the same tag
			(sameTagKey()), whatever its family: a new order skips it.
			Clashing and Fresh take the elements which have a model of tag
			and a field (numberPasted()); Unnumbered and All those with a
			model of tag, a field or not: "Number" of a selection.
		*/
	QHash<Element *, QString> newOrders(QETProject *project,
										const QList<Element *> &elements,
										Numbering how);

		/// A symbol of a project whose family has a model of tag (tagged())
	struct Tagged {
		QUuid element;
		QUuid folio;
		const Element *built = nullptr;   ///< null on a folio not built
		QString unit;
		QString id;                       ///< its letters, or its prefix
		QString train;
		QString order;
		QString family;
		QString label;                    ///< trimmed
		bool fields = false;              ///< its label is made by the model
			/// Its model shows the order (showsOrder()): a tag without one,
			/// "66KL21-80", names a kind of item, which several hold
		bool numbered = true;
	};

		/**
			Every symbol of @p project whose family has a model of tag and
			which has a field of a tag or a label, folios not built
			included, read from the project database (none is built). The
			folio reports and the symbols excluded from the parts list
			(exclude_from_bom: a device drawn twice on purpose) are left
			out: what the duplicate tags compare (PidDuplicateTags).
		*/
	QList<Tagged> tagged(QETProject *project);

		/// What two tags made by the model share when they are the same:
		/// unit, identifier, train (none is 0) and order, a number as its
		/// value ("05" is 5), and the text written: two families whose
		/// models write the same fields differently never clash. Empty for a
		/// label typed by hand, a tag without an order or whose model does
		/// not show it (Tagged::numbered), which no other tag is the same as
	QString sameTagKey(const Tagged &tag);

		/**
			The step which gives each P&ID symbol of @p elements (a family)
			the identifier @p project gives it now (Element::identifierIn():
			its list of identifiers, else its symbol, else its folder), its
			label being made again by the model (step 9e): one undo step, or
			nullptr when no identifier changes. @p changed, when given, is
			how many symbols change. Only the elements given: never every
			symbol of the project, whose folios would all be built.
		*/
	QUndoCommand *identifierUndo(QETProject *project,
								 const QList<Element *> &elements,
								 int *changed = nullptr);
}

#endif

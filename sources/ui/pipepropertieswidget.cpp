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
#include "pipepropertieswidget.h"

#include "../QPropertyUndoCommand/qpropertyundocommand.h"
#include "../conductorproperties.h"
#include "../diagram.h"
#include "../pidcodification.h"
#include "../pidflow.h"
#include "../pidlinedesignation.h"
#include "../pidsection.h"
#include "../pidstatus.h"
#include "../pidtooltip.h"
#include "../qetgraphicsitem/conductor.h"
#include "../qeticons.h"
#include "../qetproject.h"
#include "../undocommand/changepidcodificationcommand.h"
#include "diameterlist.h"
#include "pidenterkey.h"
#include "pidnextpipelists.h"
#include "pidpipepreview.h"
#include "pidvaluelist.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QSet>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

namespace {

	/// The one size the panel shows of the pipe @p p, the one its material
	/// names it by (PipeProperties::writtenSize())
PipeDiameter writtenSize(const PipeProperties &p, const PidCodification &codes)
{
	return p.writtenSize(codes.outsideDiameterFor(p.material));
}

	/// The DN the pipe @p p has once given the material of code @p code: its
	/// DN (PidCodification::pipeNominal()), the size of the line, as this
	/// material has it (PidCodification::nominalIn(): DN 65 becomes DN 60 in
	/// a material which has that one only, when the project says them equal)
PipeDiameter nominalInMaterial(const PipeProperties &p, const QString &code,
							   const PidCodification &codes,
							   const QMap<int, PipeDiameter> &chosen)
{
	return codes.nominalIn(codes.pipeNominal(p, chosen), code);
}

	/// See PidCodification::choiceKey()
QString sizeKey(const QString &code, const PipeDiameter &dn)
{
	return PidCodification::choiceKey(code, dn);
}

	/// What @p get gives for each of @p pipes
QStringList valuesOf(const QList<Conductor *> &pipes,
					 const std::function<QString(const PipeProperties &)> &get)
{
	QStringList values;
	for (const Conductor *pipe : pipes) {
		values << get(pipe->properties().m_pipe);
	}
	return values;
}

	/// "(None)", to clear the field, then the codes @p entries of the project
	/// with their names; without any, the texts @p fallback
QList<PidValueList::Entry> codeEntries(const QList<PidCodification::Entry> &entries,
									   const QStringList &fallback = QStringList())
{
	QList<PidValueList::Entry> offered{{PipePropertiesWidget::tr("(None)"), QString(), QIcon(), QString()}};
	for (const PidCodification::Entry &entry : entries) {
		offered << PidValueList::Entry{entry.name.isEmpty() ? entry.code
															: entry.code + QStringLiteral(" – ") + entry.name,
									   entry.code, QIcon(), QString()};
	}
	if (entries.isEmpty()) {
		for (const QString &text : fallback) {
			offered << PidValueList::Entry{text, text, QIcon(), QString()};
		}
	}
	return offered;
}

	/// DiameterList::noSize(), then the sizes written as @p texts
QList<PidValueList::Entry> sizeEntries(const QStringList &texts)
{
	QList<PidValueList::Entry> offered{{DiameterList::noSize(), QString(), QIcon(), QString()}};
	for (const QString &text : texts) {
		offered << PidValueList::Entry{text, QVariant(), QIcon(), QString()};
	}
	return offered;
}

	/// Offer @p entries in @p list; when @p values, those of the pipes, differ,
	/// those they have first, a line, then the others (step 5l-1e). A value is
	/// the data of its entry, its text without data. With @p free_text, a
	/// value typed freely is offered too, then.
	/// @return true when the values differ
bool offerValues(QComboBox *list, const QList<PidValueList::Entry> &entries, const QStringList &values,
				 bool free_text = false)
{
	const auto value_of = [](const PidValueList::Entry &entry) {
		return entry.data.isValid() ? entry.data.toString() : entry.text;
	};
	const bool mixed = std::any_of(values.cbegin(), values.cend(), [&values](const QString &value) {
		return value != values.constFirst();
	});
	QList<PidValueList::Entry> offered;
	if (mixed && free_text)
	{
		QStringList known;
		for (const PidValueList::Entry &entry : entries) {
			known << value_of(entry);
		}
		for (const QString &value : values) {
			if (!known.contains(value)) {
				known << value;
				offered << PidValueList::Entry{value, value, QIcon(), QString()};
			}
		}
	}
	offered << entries;
	QSet<int> present;
	for (int i = 0 ; i < offered.size() ; ++i) {
		if (values.contains(value_of(offered.at(i)))) {
			present.insert(i);
		}
	}
	PidValueList::offer(list, offered, present, mixed);
	if (!list->isEditable()) {
		list->setPlaceholderText(mixed ? PidValueList::severalValues() : QString());
	}
	return mixed;
}

}

/**
	@brief PipePropertiesWidget::PipePropertiesWidget
	@param pipes : the pipes to edit
	@param parent
*/
PipePropertiesWidget::PipePropertiesWidget(const QList<Conductor *> &pipes, QWidget *parent) :
	PipePropertiesWidget(pipes, Fields::All, parent)
{}

/**
	@brief PipePropertiesWidget::PipePropertiesWidget
	@param pipes : the pipes to edit
	@param fields : all their data, or those of their line only
	@param parent
*/
PipePropertiesWidget::PipePropertiesWidget(const QList<Conductor *> &pipes, Fields fields,
										   QWidget *parent) :
	PropertiesEditorWidget(parent),
	m_fields(fields)
{
	m_live_edit = true;
	buildUi();
	setPipes(pipes);
		//The fields of the line are a section of the tab of a symbol, which has it
	if (m_fields == Fields::All) {
		PidEnterKey::install(this);
	}
}

/**
	@brief PipePropertiesWidget::setFixed
	See the declaration
*/
void PipePropertiesWidget::setFixed(LineField field, const std::function<QString()> &text,
									const QString &tip)
{
	QWidget *widget = fieldWidget(field);
	const auto it = m_fixed.find(field);
	if (!text) {
		if (it != m_fixed.end()) {
			widget->setToolTip(it->own_tip);
			m_fixed.erase(it);
			widget->setEnabled(true);
			updateUi();
		}
		return;
	}
	const QString own_tip = it != m_fixed.end() ? it->own_tip : widget->toolTip();
	m_fixed.insert(field, Fixed{text, own_tip});
	widget->setToolTip(tip.isEmpty() ? own_tip : PidToolTip::wrapped(tip));
	updateUi();
}

/**
	@brief PipePropertiesWidget::showFixed
	See the declaration
*/
void PipePropertiesWidget::showFixed()
{
	for (auto it = m_fixed.cbegin() ; it != m_fixed.cend() ; ++it)
	{
			//The list and its field, or the field alone
		QWidget *widget = fieldWidget(it.key());
		auto *list = qobject_cast<QComboBox *>(widget);
		QLineEdit *edit = list ? list->lineEdit() : static_cast<QLineEdit *>(widget);
		const QSignalBlocker blocker(edit);
		edit->setText(it->text());
		edit->setPlaceholderText(QString());
		edit->setModified(false);
		widget->setEnabled(false);
	}
}

/**
	@brief PipePropertiesWidget::showByClass
	See the declaration
*/
void PipePropertiesWidget::showByClass()
{
	const PidCodification codes = codification();
	const QList<Conductor *> list = pipes();
	for (LineField field : {LineField::Material, LineField::NominalPressure})
	{
		QWidget *widget = fieldWidget(field);
		auto *combo = qobject_cast<QComboBox *>(widget);
		QLineEdit *edit = combo ? combo->lineEdit() : static_cast<QLineEdit *>(widget);
		edit->setPalette(QPalette());
			//What a symbol breaks by nature goes first
		if (m_fixed.contains(field)) {
			continue;
		}
		const bool pressure = field == LineField::NominalPressure;
		bool all = !list.isEmpty();
		bool against = false;
		QString class_code;
		for (Conductor *pipe : list)
		{
			const PipeProperties &p = pipe->properties().m_pipe;
			const QString given = givenByClass(field, p, codes);
			if (given.isEmpty()) {
				all = false;
				break;
			}
			if (class_code.isEmpty()) {
				class_code = p.piping_class;
			}
			against = against || (pressure ? p.nominal_pressure.trimmed() : p.material) != given;
		}
		widget->setEnabled(!all);
		if (!all) {
			widget->setToolTip(m_own_tips.value(field));
			continue;
		}
			//Its own value, in orange when it goes against its class: pasted,
			//its class changed in the codification
		QString tip = PidNextPipeLists::givenByClassTip(codes, class_code);
		if (against) {
			QPalette orange = edit->palette();
			orange.setColor(QPalette::Disabled, QPalette::Text, QColor(0xc0, 0x50, 0x00));
			edit->setPalette(orange);
			tip += QLatin1Char('\n')
				   + tr("A pipe line goes against its class: Correct > Apply the class again.");
		}
		widget->setToolTip(PidToolTip::wrapped(tip));
	}
}

/**
	@brief PipePropertiesWidget::fieldWidget
	See the declaration
*/
QWidget *PipePropertiesWidget::fieldWidget(LineField field) const
{
	switch (field) {
		case LineField::Diameter:    return m_diameter;
		case LineField::PipingClass: return m_piping_class;
		case LineField::Material:    return m_material;
		case LineField::NominalPressure: break;
	}
	return m_nominal_pressure;
}

/**
	@brief PipePropertiesWidget::setPipes
	Edit @p pipes instead
	@param pipes
*/
void PipePropertiesWidget::setPipes(const QList<Conductor *> &pipes)
{
	for (const QPointer<Conductor> &pipe : std::as_const(m_pipes)) {
		if (pipe) {
			disconnect(pipe, &Conductor::propertiesChange, this, nullptr);
		}
	}
	m_pipes.clear();
	m_refused.clear();
	for (Conductor *pipe : pipes) {
		if (pipe) {
			m_pipes << pipe;
				//Undone, redone or changed elsewhere: the fields follow, and
				//a value refused before is no longer what matters
			connect(pipe, &Conductor::propertiesChange, this, [this]() {
				m_refused.clear();
				m_jacket_refused.clear();
				updateUi();
			});
		}
	}

		//The codification of their project, followed when it changes
	QETProject *project = nullptr;
	if (!m_pipes.isEmpty() && m_pipes.first()->diagram()) {
		project = m_pipes.first()->diagram()->project();
	}
	if (project != m_project)
	{
		if (m_project) {
			disconnect(m_project, &QETProject::pidCodificationChanged, this, nullptr);
		}
		m_project = project;
		if (m_project) {
			connect(m_project, &QETProject::pidCodificationChanged, this, [this]() { updateUi(); });
		}
	}
	updateUi();
}

/**
	@brief PipePropertiesWidget::pipes
	@return the pipes edited
*/
QList<Conductor *> PipePropertiesWidget::pipes() const
{
	QList<Conductor *> list;
	for (const QPointer<Conductor> &pipe : m_pipes) {
		if (pipe) list << pipe;
	}
	return list;
}

/**
	@brief PipePropertiesWidget::buildUi
	The fields in three sections, as the P&ID tab of a symbol: the
	designation of the line, in its order, then what is drawn, then the
	other data. Titles, never folded: nothing is hidden.
*/
void PipePropertiesWidget::buildUi()
{
	auto *layout = new QFormLayout(this);
	m_count = new QLabel(this);
	layout->addRow(m_count);

		//The fields of the line only: under the title of the section which
		//holds them
	if (m_fields == Fields::All) {
		layout->addRow(PidSection::title(tr("Designation", "section of the page of a pipe"), this));
			//The pipe as the folio draws it, as the panel "Next pipe" shows
			//the next one (step 9b-2e)
		m_preview = new PidPipePreview(this);
		m_preview->setToolTip(PidToolTip::wrapped(tr(
			"The line as the folio draws it, and its designation, written on the folio when the box "
			"below is checked. Neither its insulation nor its jacket is shown.")));
		layout->addRow(m_preview);
	}
		//The same number on the whole line, through spec breaks too, straight
		//on through a tee, never into its branch (step 5l-1k)
	addTextField(QStringLiteral("line_number"), tr("Line number:"),
				 [](const PipeProperties &p) { return p.line_number; },
				 [](PipeProperties &p, const QString &t) { p.line_number = t; }, Reach::LineNumber);

		//The same fluid on the whole line: on through spec breaks too, up to
		//equipment and injection lances (step 5l-1z)
	m_fluid = addListField(QStringLiteral("fluid"), tr("Fluid:"),
						   [](PipeProperties &p, const QString &code) { p.fluid = code; },
						   [this](const QString &code) {
		const QString note = lineNote([](const PipeProperties &p) { return p.fluid; },
									  code, Reach::Fluid);
		applyChange([code](PipeProperties &p) { p.fluid = code; }, Reach::Fluid);
			//Said after the change, which clears what was said
		m_refused = note;
	});

		//The piping class before the material, which it gives with the
		//nominal pressure; on the spec of the line, up to the spec breaks
		//(step 9f-b): a class of the project, or free text
	m_piping_class = addListField(QStringLiteral("piping_class"), tr("Piping class:"),
								  [](PipeProperties &p, const QString &code) { p.piping_class = code; },
								  [this](const QString &code) { classEdited(code); });
	m_piping_class->setToolTip(PidToolTip::wrapped(
		tr("A class of the project gives the whole line, up to the spec breaks, its material and its "
		   "nominal pressure, which stay written on the pipes, and offers the sizes of its range. A "
		   "pipe which goes against its class is marked in orange; Correct > Apply the class again. "
		   "Choose it again after changing the class in the settings. Free text is kept as it is.")));

		//The material first: it gives the sizes
	m_material = addListField(QStringLiteral("material"), tr("Material:"),
							  [](PipeProperties &p, const QString &code) { p.material = code; },
							  [this](const QString &code) { materialEdited(code); });

	m_diameter = new QComboBox(this);
	m_diameter->setObjectName(QStringLiteral("diameter_list"));
	DiameterList::setUp(m_diameter);
	QLineEdit *diameter_edit = m_diameter->lineEdit();
	diameter_edit->setObjectName(QStringLiteral("diameter"));
	m_diameter->setToolTip(PidToolTip::wrapped(tr("A DN (DN 100) or an outside diameter (Ø 110): the DN is the size of "
							  "the line, the material chooses which one is written. A plastic pipe "
							  "has both.")));
	layout->addRow(tr("Diameter:"), m_diameter);
	m_diameter_message = new QLabel(this);
	m_diameter_message->setObjectName(QStringLiteral("diameter_message"));
	m_diameter_message->setWordWrap(true);
	m_diameter_message->setStyleSheet(QStringLiteral("color: #c05000"));
	layout->addRow(QString(), m_diameter_message);
	connect(diameter_edit, &QLineEdit::editingFinished, this, [this, diameter_edit]() {
			//Only once the user changed it: leaving a field which shows
			//nothing, for several values, changes nothing
		if (diameter_edit->isModified()) {
			diameter_edit->setModified(false);
			diameterEdited();
		}
	});
		//Picked in the list: as if typed
	connect(m_diameter, &QComboBox::activated, this, &PipePropertiesWidget::diameterEdited);

		//The spec of the line: on through valves, tees and reducers, up to
		//the spec breaks, as the material
		//(the pipes whose class gives one keep it, step 9f-c)
	m_nominal_pressure = new QLineEdit(this);
	m_nominal_pressure->setObjectName(QStringLiteral("nominal_pressure"));
	layout->addRow(tr("Nominal pressure:"), m_nominal_pressure);
	m_text_fields.append({m_nominal_pressure, [](const PipeProperties &p) { return p.nominal_pressure; }});
	connect(m_nominal_pressure, &QLineEdit::editingFinished, this, [this]() {
		if (!m_nominal_pressure->isModified()) {
			return;
		}
		m_nominal_pressure->setModified(false);
		const QString note = givePressure(m_nominal_pressure->text(), nullptr);
			//Said after the change, which clears what was said
		m_refused = note;
		updateUi();
	});
		//Their tool tips when their class does not grey them
	m_own_tips.insert(LineField::Material, m_material->toolTip());
	m_own_tips.insert(LineField::NominalPressure, m_nominal_pressure->toolTip());
	if (m_fields == Fields::Line) {
		return;
	}

		//The designation written along the pipe, which the model of the
		//project makes of these data: on the pipes one chooses, none by
		//default (step 7b)
	m_show_designation = new QCheckBox(tr("Show the designation on the folio"), this);
	m_show_designation->setObjectName(QStringLiteral("show_designation"));
	layout->addRow(QString(), m_show_designation);
	connect(m_show_designation, &QCheckBox::clicked, this, [this]() {
		const bool shown = m_show_designation->checkState() != Qt::Unchecked;
		applyPropertiesChange([shown](ConductorProperties &p) { p.m_show_text = shown; });
	});

	layout->addRow(PidSection::title(tr("Drawing", "section of the page of a pipe"), this));
	m_kind = new QComboBox(this);
	m_kind->setObjectName(QStringLiteral("line_kind"));
		//The kinds of line of the project, filled with the pipes shown
		//(showKinds()): those of ISO 10628-1, then those it adds (step 8r-6)
	layout->addRow(tr("Kind of line:"), m_kind);
		//The same kind on the whole line, as its number: straight on through
		//a tee, never into its branch (step 6b-1c)
	connect(m_kind, &QComboBox::activated, this, [this](int index) {
		const PipeProperties::LineKind kind = m_kind->itemData(index).toString();
		const QString note = lineNote(
					[](const PipeProperties &p) { return PipeProperties::lineKindToString(p.line_kind); },
					PipeProperties::lineKindToString(kind), Reach::LineKind);
		applyChange([kind](PipeProperties &p) { p.line_kind = kind; }, Reach::LineKind);
			//Said after the change, which clears what was said
		if (!note.isEmpty()) {
			m_refused = note;
			updateUi();
		}
	});

	m_status = new QComboBox(this);
	m_status->setObjectName(QStringLiteral("status"));
	layout->addRow(tr("Status of works:"), m_status);
	connect(m_status, &QComboBox::activated, this, [this](int index) {
		const QString status = m_status->itemData(index).toString();
		applyChange([status](PipeProperties &p) { p.status = status; });
	});

		//Its insulation, heat tracing or both, its text and its mark: on the
		//whole line, through valves, reducers, tees, spec breaks and flow
		//arrows, up to an insulation limit or equipment (step 7d-bis, choice
		//of the user of 22/11, instead of this pipe only). It draws stubs
		//where the insulated part begins and ends
	m_insulation_kind = new QComboBox(this);
	m_insulation_kind->setObjectName(QStringLiteral("insulation_kind"));
	m_insulation_kind->setToolTip(PidToolTip::wrapped(
		tr("Given to the whole line, through valves, tees and flow arrows, up to an "
		   "insulation limit or equipment. A hatched stub (insulation), dashed (heat tracing) "
		   "or both is drawn where the insulated part of the line begins and ends: at "
		   "equipment, at a free end, at an insulation limit, beside a pipe which has none.")));
	layout->addRow(tr("Insulation:"), m_insulation_kind);
	connect(m_insulation_kind, &QComboBox::activated, this, [this](int index) {
		const auto kind = PipeProperties::InsulationKind(m_insulation_kind->itemData(index).toInt());
			//The other kinds said by their names in the list
		auto name = [](PipeProperties::InsulationKind k) {
			for (const auto &entry : PipeProperties::insulationKinds()) {
				if (entry.first == k) {
					return entry.second;
				}
			}
			return QString();
		};
		const QString note = lineNote([name](const PipeProperties &p) {
			return p.insulation_kind == PipeProperties::NoInsulation ? QString()
																	 : name(p.insulation_kind);
		}, kind == PipeProperties::NoInsulation ? QString() : name(kind), Reach::Insulation);
		applyChange([kind](PipeProperties &p) { p.insulation_kind = kind; }, Reach::Insulation);
			//Said after the change, which clears what was said
		if (!note.isEmpty()) {
			m_refused = note;
			updateUi();
		}
	});
	QLineEdit *insulation = addTextField(QStringLiteral("insulation"), tr("Insulation text:"),
				 [](const PipeProperties &p) { return p.insulation; },
				 [](PipeProperties &p, const QString &t) { p.insulation = t; }, Reach::Insulation);
	insulation->setPlaceholderText(tr("Q 80"));
	insulation->setToolTip(PidToolTip::wrapped(
		tr("Written by {insulation} in the designation, and beside the mark in the middle.")));
	m_insulation_mark = new QCheckBox(tr("Hatched mark in the middle"), this);
	m_insulation_mark->setObjectName(QStringLiteral("insulation_mark"));
	layout->addRow(QString(), m_insulation_mark);
	connect(m_insulation_mark, &QCheckBox::clicked, this, [this]() {
		markInsulation(m_insulation_mark->checkState() != Qt::Unchecked);
	});

		//Its jacket, for a double containment pipe: a material and a size,
		//on the whole line as the insulation, up to a jacket limit or
		//equipment; drawn as two lines either side where it begins and
		//ends, or along the whole pipe (step 8r-1)
	m_jacket_material = addListField(QStringLiteral("jacket_material"), tr("Jacket:"),
									 [](PipeProperties &p, const QString &code) { p.jacket_material = code; },
									 [this](const QString &code) { jacketMaterialEdited(code); });
	m_jacket_material->setToolTip(PidToolTip::wrapped(
		tr("The material of the jacket a double containment pipe runs in. Given to the whole line, "
		   "through valves and tees, up to a jacket limit or equipment. (None) takes the jacket away.")));
	m_jacket_size = new QComboBox(this);
	m_jacket_size->setObjectName(QStringLiteral("jacket_size_list"));
	DiameterList::setUp(m_jacket_size);
	QLineEdit *jacket_size_edit = m_jacket_size->lineEdit();
	jacket_size_edit->setObjectName(QStringLiteral("jacket_size"));
	m_jacket_size->setToolTip(PidToolTip::wrapped(
		tr("A size of the material of the jacket: an outside diameter (Ø 63) for a material named "
		   "by it, else a DN.")));
	layout->addRow(tr("Jacket size:"), m_jacket_size);
	connect(jacket_size_edit, &QLineEdit::editingFinished, this, [this, jacket_size_edit]() {
		if (jacket_size_edit->isModified()) {
			jacket_size_edit->setModified(false);
			jacketSizeEdited();
		}
	});
	connect(m_jacket_size, &QComboBox::activated, this, &PipePropertiesWidget::jacketSizeEdited);
	m_jacket_full = new QCheckBox(tr("Jacket along the whole pipe"), this);
	m_jacket_full->setObjectName(QStringLiteral("jacket_full"));
	m_jacket_full->setToolTip(PidToolTip::wrapped(
		tr("Draw the two lines of the jacket along this pipe, not only where the jacket begins and "
		   "ends. This pipe only.")));
	layout->addRow(QString(), m_jacket_full);
	connect(m_jacket_full, &QCheckBox::clicked, this, [this]() {
		const bool full = m_jacket_full->checkState() != Qt::Unchecked;
		applyChange([full](PipeProperties &p) { p.jacket_full = full; });
	});
	m_jacket_message = new QLabel(this);
	m_jacket_message->setObjectName(QStringLiteral("jacket_message"));
	m_jacket_message->setWordWrap(true);
	m_jacket_message->setStyleSheet(QStringLiteral("color: #c05000"));
	layout->addRow(QString(), m_jacket_message);

		//One button shows the colour drawn and where it comes from, and
		//opens the dialog; a small one beside it gives the automatic colour
		//back
	m_color = new QPushButton(this);
	m_color->setObjectName(QStringLiteral("color"));
	m_automatic_color = new QToolButton(this);
	m_automatic_color->setObjectName(QStringLiteral("automatic_color"));
	m_automatic_color->setIcon(QET::Icons::EditUndo);
	m_automatic_color->setAutoRaise(true);
	m_automatic_color->setToolTip(tr("Back to the automatic colour"));
	auto *color_row = new QHBoxLayout();
	color_row->addWidget(m_color, 1);
	color_row->addWidget(m_automatic_color);
	layout->addRow(tr("Color:"), color_row);
	connect(m_color, &QPushButton::clicked, this, [this]() {
		const QList<Conductor *> list = pipes();
		QColor current;
		if (!list.isEmpty()) {
			current = list.first()->properties().m_pipe.color;
			if (!current.isValid()) {
				current = list.first()->drawnColor();
			}
		}
		const QColor color = QColorDialog::getColor(current, this, title());
		if (color.isValid()) {
			setManualColor(color);
		}
	});
	connect(m_automatic_color, &QToolButton::clicked, this, [this]() { setManualColor(QColor()); });

	layout->addRow(PidSection::title(tr("Other data", "section of the page of a pipe"), this));
		//The direction of flow, found from the flow arrows, the check valves
		//and the pumps of the line: read only, nothing written (step 8a-bis)
	m_flow_direction = new QLabel(this);
	m_flow_direction->setObjectName(QStringLiteral("flow_direction"));
	m_flow_direction->setWordWrap(true);
	m_flow_direction->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_flow_direction->setToolTip(PidToolTip::wrapped(
		tr("Found from the symbols of the line: flow arrows, check valves, pumps, and through "
		   "valves, reducers, tees and the sides of heat exchangers. Turn or mirror a symbol to "
		   "change it.")));
	layout->addRow(tr("Direction of flow:"), m_flow_direction);
		//The flow of the line up to its tees, where it parts (step 5l-1k),
		//and to its injection points (step 6b-1c)
	addTextField(QStringLiteral("flow"), tr("Flow:"),
				 [](const PipeProperties &p) { return p.flow; },
				 [](PipeProperties &p, const QString &t) { p.flow = t; }, Reach::Flow);
	addTextField(QStringLiteral("spool"), tr("Spool number:"),
				 [](const PipeProperties &p) { return p.spool; },
				 [](PipeProperties &p, const QString &t) { p.spool = t; });
	addTextField(QStringLiteral("external_finish"), tr("External finish:"),
				 [](const PipeProperties &p) { return p.external_finish; },
				 [](PipeProperties &p, const QString &t) { p.external_finish = t; });
}

/**
	@brief PipePropertiesWidget::showColor
	The colour of the pipes edited on the button m_color: a swatch of the
	colour drawn, and where it comes from; the button which gives the
	automatic colour back is enabled when one of them has a colour of its
	own
*/
void PipePropertiesWidget::showColor()
{
	const QList<Conductor *> list = pipes();
	if (list.isEmpty()) {
		return;
	}
	const QColor manual = list.first()->properties().m_pipe.color;
	bool same_manual = true, same_source = true, same_drawn = true, any_manual = false;
	Conductor::PipeColorSource source;
	const QColor drawn = list.first()->pipeColor(&source);
	for (Conductor *pipe : list) {
		const QColor own = pipe->properties().m_pipe.color;
		Conductor::PipeColorSource s;
		const QColor d = pipe->pipeColor(&s);
		same_manual = same_manual && own == manual;
		same_source = same_source && s == source;
		same_drawn = same_drawn && d == drawn;
		any_manual = any_manual || own.isValid();
	}

	QString text;
	QString tip;
	if (!same_manual) {
		text = tr("(several values)");
	} else if (!same_source) {
		text = manual.isValid() ? manual.name() : tr("Automatic");
	} else {
		switch (source) {
			case Conductor::PipeColorSource::Status:
				text = tr("Status of works");
				tip = tr("The colour of the status of works comes first.");
				if (manual.isValid()) {
					tip += QLatin1Char('\n')
						   + tr("Colour chosen, kept for when the status has none: %1")
							 .arg(manual.name());
				}
				break;
			case Conductor::PipeColorSource::Manual:
				text = manual.name();
				break;
			case Conductor::PipeColorSource::Fluid:
				text = tr("Automatic (fluid)");
				break;
			case Conductor::PipeColorSource::Family:
				text = tr("Automatic (pipe lines)");
				break;
			case Conductor::PipeColorSource::None:
				text = tr("Automatic (black)");
				break;
		}
	}
	m_color->setText(text);
	m_color->setToolTip(tip);

		//The swatch: the colour drawn; none when the pipes are not drawn
		//in one colour
	QIcon swatch;
	if (same_manual && same_source && same_drawn) {
		const int side = m_color->iconSize().height();
		QPixmap pixmap(side, side);
		pixmap.fill(list.first()->drawnColor());
		QPainter painter(&pixmap);
		painter.setPen(palette().color(QPalette::WindowText));
		painter.drawRect(0, 0, side - 1, side - 1);
		painter.end();
		swatch = QIcon(pixmap);
	}
	m_color->setIcon(swatch);
	m_automatic_color->setEnabled(any_manual);
}

/**
	@brief PipePropertiesWidget::setManualColor
	See the declaration
*/
void PipePropertiesWidget::setManualColor(const QColor &color)
{
	applyChange([color](PipeProperties &p) { p.color = color; });
}

/**
	@brief PipePropertiesWidget::addListField
	Add a list of the codes of the codification of the project ("W01 - Raw
	water"), in which free text may be typed too; once a code is picked or a
	text typed, does @p set to the properties of every pipe edited with the
	code, or the text when it is none; or @p apply_code when it is given
	@return the list
*/
QComboBox *PipePropertiesWidget::addListField(
		const QString &name, const QString &label,
		const std::function<void(PipeProperties &, const QString &)> &set,
		const std::function<void(const QString &)> &apply_code)
{
	auto *list = new QComboBox(this);
	list->setObjectName(name);
	list->setEditable(true);
	list->setInsertPolicy(QComboBox::NoInsert);
		//What is typed is looked for in the code and in the name, anywhere:
		//"eau" offers "W01 – Eau brute"
	list->completer()->setFilterMode(Qt::MatchContains);
	list->completer()->setCaseSensitivity(Qt::CaseInsensitive);
	list->completer()->setCompletionMode(QCompleter::PopupCompletion);
	static_cast<QFormLayout *>(layout())->addRow(label, list);
	auto apply = [this, list, set, apply_code]() {
		const QString code = codeOf(list, list->currentText());
		if (apply_code) {
			apply_code(code);
		} else {
			applyChange([set, code](PipeProperties &p) { set(p, code); });
		}
			//Even when nothing changed: "(None)" picked on an empty field
			//must not stay written in it
		updateUi();
	};
	connect(list, &QComboBox::activated, this, apply);
	connect(list->lineEdit(), &QLineEdit::editingFinished, this, [list, apply]() {
		if (list->lineEdit()->isModified()) {
			list->lineEdit()->setModified(false);
			apply();
		}
	});
	return list;
}

/**
	@brief PipePropertiesWidget::codeOf
	@param list : a list made by addListField()
	@param text : a text shown or typed in it
	@return the code of the entry shown as @p text, or of the entry whose code
	is @p text; else @p text itself, trimmed, which is free text
*/
QString PipePropertiesWidget::codeOf(const QComboBox *list, const QString &text)
{
	const QString trimmed = text.trimmed();
	for (int i = 0 ; i < list->count() ; ++i)
	{
		if (list->itemText(i) == trimmed || list->itemData(i).toString() == trimmed) {
			return list->itemData(i).toString();
		}
	}
	return trimmed;
}

PidCodification PipePropertiesWidget::codification() const
{
	return m_project ? m_project->pidCodification() : PidCodification();
}

/**
	@brief PipePropertiesWidget::sizeRule
	See the declaration
*/
PidCodification::SizeRule PipePropertiesWidget::sizeRule(QList<PipeDiameter> *sizes,
														  bool *several, QString *piping_class) const
{
	const PidCodification codes = codification();
	const QList<Conductor *> list = pipes();
	QString material, class_code;
	bool same = true, same_class = true;
	for (int i = 0 ; i < list.size() ; ++i) {
		const QString code = list.at(i)->properties().m_pipe.material;
		const QString pipe_class = list.at(i)->properties().m_pipe.piping_class;
		if (i == 0) {
			material = code;
			class_code = pipe_class;
		} else {
			same = same && code == material;
			same_class = same_class && pipe_class == class_code;
		}
	}
		//The range of their class, when they have one of the project which
		//has one (step 9f-b)
	const PidCodification::PipingClass *range = same_class && !class_code.isEmpty()
			? codes.pipingClass(class_code) : nullptr;
	if (range && !range->dn_min && !range->dn_max) {
		range = nullptr;
	}
	if (piping_class) {
		*piping_class = range ? class_code : QString();
	}
	if (several) {
		*several = !same && !codes.materials.isEmpty();
	}
	if (!same && !codes.materials.isEmpty()) {
			//A DN for all of them, unless one of them has no sizes
		for (Conductor *pipe : list) {
			if (codes.pipeSizes(pipe->properties().m_pipe.material)
				== PidCodification::SizeRule::NoSeries) {
				if (sizes) sizes->clear();
				return PidCodification::SizeRule::NoSeries;
			}
		}
		if (sizes) *sizes = codes.classSizes(codes.nominalSizes(), range ? class_code : QString(), QString());
		return PidCodification::SizeRule::NoMaterial;
	}
	const PidCodification::SizeRule rule = codes.pipeSizes(material, sizes);
		//No material, or one the project has not: a DN, the size of a line
		//whatever its material
	if (rule == PidCodification::SizeRule::NoMaterial && sizes) {
		*sizes = codes.nominalSizes();
	}
	if (sizes && range) {
		*sizes = codes.classSizes(*sizes, class_code, material);
	}
	return rule;
}

/**
	@brief PipePropertiesWidget::diameterEdited
	See the declaration. A number alone is of the kind the material names
	its pipes by.
*/
void PipePropertiesWidget::diameterEdited()
{
	sizeLine(m_diameter->lineEdit()->text().trimmed(), nullptr);
		//Written as the lists write it, or the value back
	updateUi();
}

/**
	@brief PipePropertiesWidget::sizeLineIn
	See the declaration
*/
bool PipePropertiesWidget::sizeLineIn(const QString &text, QUndoCommand *parent)
{
	const bool given = sizeLine(text.trimmed(), parent);
	updateUi();
	return given;
}

/**
	@brief PipePropertiesWidget::sizeLine
	See the declaration
*/
bool PipePropertiesWidget::sizeLine(const QString &text, QUndoCommand *parent)
{
	const QList<Conductor *> list = pipes();
	QList<PipeDiameter> sizes;
	bool several = false;
	QString piping_class;
	sizeRule(&sizes, &several, &piping_class);
		//Several materials, one without sizes among them: nothing to give
	if (list.isEmpty() || (several && sizes.isEmpty())) {
		return false;
	}
	const PidCodification codes = codification();
	const QLocale locale = codes.locale();
		//Several materials: a DN for all of them, as without material
	const QString material = several ? QString() : list.first()->properties().m_pipe.material;
	const bool known = codes.material(material);
	const bool by_outside = codes.outsideDiameterFor(material);
		//A size out of the range of their piping class, which is said
		//(step 9f-b)
	const PidCodification::PipingClass *range = piping_class.isEmpty() ? nullptr
																	   : codes.pipingClass(piping_class);
	auto out_of_range = [&](const PipeDiameter &size) {
		const PipeDiameter dn = size.isOutside() ? codes.nominalOf(size, material) : size;
		return range && dn.isNominal() && !codes.inRange(*range, dn.tenths() / 10);
	};
		//What all the pipes edited have, none when they differ
	auto shared = [&list](PipeDiameter PipeProperties::*size) {
		const PipeDiameter value = list.first()->properties().m_pipe.*size;
		for (Conductor *pipe : list) {
			if (pipe->properties().m_pipe.*size != value) {
				return PipeDiameter();
			}
		}
		return value;
	};
	auto nearest_note = [&](const PipeDiameter &from, const PipeDiameter &to) {
		if (out_of_range(from)) {
			return tr("%1 → %2: the nearest size of the class %3 (%4).")
					.arg(from.text(locale), to.text(locale), piping_class,
						 PidCodification::rangeText(*range));
		}
		return (known ? tr("%1 → %2: the nearest size of the material.")
					  : tr("%1 → %2: the nearest DN the project offers."))
				.arg(from.text(locale), to.text(locale));
	};
	const QString out_of_series = tr("%1 is not a size of the material (P&ID properties of "
									 "the project, Codification): nothing changed.").arg(text);
		//DN 65 typed for a material which has DN 60, said equal; without
		//material both are one, written "DN 60/65", and nothing is said
	auto as_the_material_has_it = [&](const PipeDiameter &dn, QStringList &said) {
		const PipeDiameter own = codes.nominalIn(dn, material);
		if (own != dn && known) {
			said << tr("%1 → %2: the same size of line, as the material %3 has it.")
					.arg(dn.text(locale), own.text(locale), material);
		}
		return own;
	};

		//Several DN the project says equal, as the list writes them
	bool ok = false;
	PipeDiameter typed = codes.nominalOfEqualText(text);
	if (typed.isSet()) {
		ok = true;
	} else {
		typed = PipeDiameter::fromText(
					text, by_outside ? PipeDiameter::Outside : PipeDiameter::Nominal, &ok);
	}
	PipeDiameter nominal, outside;
	QStringList notes;
	QString refusal;
	bool cancelled = false;
	if (!ok || typed.isThread())
	{
		refusal = tr("%1 is not a size a pipe line may have: nothing changed.").arg(text);
	}
	else if (!typed.isSet())
	{
			//Emptied: no size
	}
	else if (by_outside && typed.isOutside())
	{
			//The outside diameter of a plastic pipe, one of its sizes, which
			//gives its DN
		outside = typed;
		if (!sizes.contains(outside)) {
			outside = PidCodification::nearest(typed, sizes);
			if (outside.isSet()) {
				notes << nearest_note(typed, outside);
			} else {
				refusal = out_of_series;
			}
		}
		if (outside.isSet()) {
			const QList<PipeDiameter> joined = codes.nominalsOf(outside, material);
			const PipeDiameter kept = shared(&PipeProperties::nominal);
			if (joined.size() == 1) {
				nominal = joined.first();
			} else if (kept.isSet() && joined.contains(kept)) {
				nominal = kept;
			} else if (joined.size() > 1) {
				nominal = chooseSize(tr("%1 may be joined to several DN. Which one is the size of "
										"the line?").arg(outside.text(locale)),
									 joined, tr("Leave the DN empty"));
			}
		}
	}
	else if (by_outside)
	{
			//The DN of a plastic pipe: its outside diameter is the one the
			//material has for it
		nominal = as_the_material_has_it(typed, notes);
		const QList<PipeDiameter> allowed = codes.classSizes(codes.lineSizes(material), piping_class,
															 material);
		if (!allowed.isEmpty() && !allowed.contains(nominal)) {
			const PipeDiameter near = PidCodification::nearest(typed, allowed);
			notes << (out_of_range(nominal)
					  ? tr("%1 → %2: the nearest size of the class %3 (%4).")
						.arg(typed.text(locale), near.text(locale), piping_class,
							 PidCodification::rangeText(*range))
					  : tr("%1 → %2: the nearest DN of the sizes of the material.")
						.arg(typed.text(locale), near.text(locale)));
			nominal = near;
		}
		const QList<PipeDiameter> outsides = codes.outsidesOf(nominal, material);
		const PipeDiameter kept = shared(&PipeProperties::outside);
		const PipeDiameter usual = codes.defaultOutside(nominal, material);
		if (outsides.size() == 1) {
			outside = outsides.first();
		} else if (kept.isSet() && outsides.contains(kept)) {
			outside = kept;
		} else if (usual.isSet()) {
				//The default one of the material: no question, and said
			outside = usual;
			notes << tr("%1 → %2: the default outside diameter of the material %3.")
					 .arg(nominal.text(locale), outside.text(locale), material);
		} else if (outsides.size() > 1) {
			outside = chooseOutside(nominal, material, outsides, notes);
		}
	}
	else
	{
			//A pipe named by its DN, or without material: a DN only; an
			//outside diameter typed gives the DN the materials have for it
		nominal = typed;
		if (typed.isOutside()) {
			const QList<PipeDiameter> joined = codes.nominalsOf(typed, material);
			nominal = PipeDiameter();
			if (joined.isEmpty()) {
				refusal = tr("%1: no material of the project has a DN for it: nothing changed.")
						  .arg(typed.text(locale));
			} else if (joined.size() == 1) {
				nominal = joined.first();
			} else {
				nominal = chooseSize(tr("%1 may be joined to several DN. Which one is the size of "
										"the line?").arg(typed.text(locale)),
									 joined, tr("Change nothing"));
				cancelled = !nominal.isSet();
			}
			if (nominal.isSet()) {
				notes << tr("%1 → %2: its DN in the sizes of the materials.")
						 .arg(typed.text(locale), nominal.text(locale));
			}
		}
		else {
			nominal = as_the_material_has_it(typed, notes);
		}
		if (nominal.isSet() && !sizes.contains(nominal)) {
			const PipeDiameter near = PidCodification::nearest(nominal, sizes);
			if (near.isSet()) {
				notes << nearest_note(nominal, near);
				nominal = near;
			} else {
				refusal = out_of_series;
			}
		}
	}

	if (!refusal.isEmpty() || cancelled) {
		m_refused = refusal;
			//Nothing changed: no default outside diameter either
		m_new_defaults.clear();
		return false;
	}
	m_refused.clear();
		//The pipes continued through valves get the same size of line
	resizeLine(nominal, outside, several ? QString() : material, !several, notes, parent);
		//Said after the change, which clears what was said
	m_refused = notes.join(QLatin1Char('\n'));
	return true;
}

/**
	@brief PipePropertiesWidget::resizeLine
	See the declaration
*/
void PipePropertiesWidget::resizeLine(const PipeDiameter &nominal, const PipeDiameter &outside,
									  const QString &material, bool one_material,
									  QStringList &notes, QUndoCommand *parent)
{
	const PidCodification codes = codification();
	const QLocale locale = codes.locale();
	const QList<Conductor *> line = changedPipes(Reach::Size);
		//The pipes of the material of those edited take the sizes chosen
		//for them as they are
	auto as_edited = [one_material, material](const PipeProperties &p) {
		return one_material && p.material == material;
	};

		//What is asked once, whatever the number of pipes: the outside
		//diameter of a DN their material has several for, and no default
		//one, by material and DN
	QMap<QString, PipeDiameter> outside_of;
	for (Conductor *pipe : line)
	{
		const PipeProperties p = pipe->properties().m_pipe;
		if (!nominal.isSet() || as_edited(p) || !codes.outsideDiameterFor(p.material)) {
			continue;
		}
		const PipeDiameter dn = codes.nominalIn(nominal, p.material);
		const QString key = sizeKey(p.material, dn);
		const QList<PipeDiameter> outsides = codes.outsidesOf(dn, p.material);
		if (outside_of.contains(key) || outsides.size() < 2 || outsides.contains(p.outside)
			|| codes.defaultOutside(dn, p.material).isSet()) {
			continue;
		}
		outside_of.insert(key, chooseOutside(dn, p.material, outsides, notes));
	}

	auto resize = [&](PipeProperties &p) {
		if (as_edited(p)) {
			p.nominal = nominal;
			p.outside = outside;
		} else if (nominal.isSet()) {
			codes.giveLineSize(p, nominal, outside_of);
		} else if (!outside.isSet()) {
				//Emptied: the line has no size any more
			p.nominal = PipeDiameter();
			p.outside = PipeDiameter();
		}
			//An outside diameter without DN means nothing to another material
	};

		//What is said of the pipes of another material: a DN as their
		//material has it, or which it has not, an outside diameter taken
	for (Conductor *pipe : line)
	{
		const PipeProperties before = pipe->properties().m_pipe;
		if (as_edited(before)) {
			continue;
		}
		PipeProperties after = before;
		resize(after);
		const QString code = after.material;
		if (!after.nominal.isSet() || !codes.material(code)) {
			continue;
		}
		QStringList said;
		if (!codes.lineSizes(code).contains(after.nominal)) {
			said << tr("%1 is not a size of the material %2.").arg(after.nominal.text(locale), code);
		} else if (after.nominal != nominal) {
			said << tr("%1 → %2: the same size of line, as the material %3 has it.")
					.arg(nominal.text(locale), after.nominal.text(locale), code);
		}
		if (after.outside.isSet() && after.outside != before.outside) {
			said << (after.outside == codes.defaultOutside(after.nominal, code)
					 ? tr("%1 → %2: the default outside diameter of the material %3.")
					 : tr("%1 → %2: the outside diameter of the material %3."))
					.arg(after.nominal.text(locale), after.outside.text(locale), code);
		}
		for (const QString &note : std::as_const(said)) {
			if (!notes.contains(note)) {
				notes << note;
			}
		}
	}
	applyChange(resize, Reach::Size, parent);
}

/**
	@brief PipePropertiesWidget::materialEdited
	See the declaration
*/
void PipePropertiesWidget::materialEdited(const QString &code)
{
		//What is said of it: a default outside diameter remembered, a DN
		//found, an outside diameter replaced
	QStringList notes;
		//Said last, of the line as it is before the change; the pipes whose
		//class gives a material keep it (step 9f-c)
	const PidCodification codes = codification();
	auto kept = [&codes](const PipeProperties &p) {
		return !givenByClass(LineField::Material, p, codes).isEmpty();
	};
	const QString line_note = lineNote([](const PipeProperties &p) { return p.material; }, code,
									   Reach::Spec, kept);
	const QString kept_note = keptByClass(LineField::Material, code);
	changeSpec(code, true, nullptr, notes, nullptr, true);
	if (!line_note.isEmpty()) {
		notes << line_note;
	}
	if (!kept_note.isEmpty()) {
		notes << kept_note;
	}
		//Said after the change, which clears what was said
	m_refused = notes.join(QLatin1Char('\n'));
	updateUi();
}

/**
	@brief PipePropertiesWidget::classEdited
	See the declaration
*/
void PipePropertiesWidget::classEdited(const QString &code, QUndoCommand *parent)
{
	const PidCodification codes = codification();
	QStringList notes;
		//Said after what the material changed, of the line as it is before
	const QString line_note = lineNote([](const PipeProperties &p) { return p.piping_class; }, code);
	const PidCodification::PipingClass *found = code.isEmpty() ? nullptr : codes.pipingClass(code);
	if (!found) {
			//Free text, a class the project has not, or none: the class alone
		applyChange([code](PipeProperties &p) { p.piping_class = code; }, Reach::Spec, parent);
	} else {
		const PidCodification::PipingClass piping_class = *found;
		changeSpec(piping_class.material, !piping_class.material.isEmpty(),
				   [piping_class](PipeProperties &p) {
			p.piping_class = piping_class.code;
			if (!piping_class.nominal_pressure.isEmpty()) {
				p.nominal_pressure = piping_class.nominal_pressure;
			}
		}, notes, parent);
			//The sizes of the line out of its range, as the material gives
			//them, each once: said, nothing changed
		for (Conductor *pipe : changedPipes(Reach::Spec))
		{
			PipeProperties after = pipe->properties().m_pipe;
			codes.giveClass(after, piping_class);
				//Once given, only a size out of its range is left to say
			for (const QString &note : codes.classNotes(after)) {
				if (!notes.contains(note)) {
					notes << note;
				}
			}
		}
	}
	if (!line_note.isEmpty()) {
		notes << line_note;
	}
		//Said after the change, which clears what was said
	m_refused = notes.join(QLatin1Char('\n'));
}

/**
	@brief PipePropertiesWidget::giveClassIn
	See the declaration
*/
bool PipePropertiesWidget::giveClassIn(const QString &code, QUndoCommand *parent)
{
	const int before = parent ? parent->childCount() : 0;
	classEdited(code, parent);
		//What the change does, not what is wrong before it, which the
		//pipes still say until the step is pushed
	m_diameter_message->setText(m_refused);
	return parent && parent->childCount() > before;
}

/**
	@brief PipePropertiesWidget::saidIn
	See the declaration
*/
bool PipePropertiesWidget::saidIn(const QString &note, const QUndoCommand *parent, int before)
{
	m_refused = note;
		//What the change does, not what is wrong before it, which the
		//pipes still say until the step is pushed
	m_diameter_message->setText(m_refused);
	return parent && parent->childCount() > before;
}

/**
	@brief PipePropertiesWidget::giveFluidIn
	See the declaration. As a fluid chosen in its list.
*/
bool PipePropertiesWidget::giveFluidIn(const QString &value, QUndoCommand *parent)
{
	const int before = parent ? parent->childCount() : 0;
	const QString note = lineNote([](const PipeProperties &p) { return p.fluid; }, value, Reach::Fluid);
	applyChange([value](PipeProperties &p) { p.fluid = value; }, Reach::Fluid, parent);
	return saidIn(note, parent, before);
}

/**
	@brief PipePropertiesWidget::giveMaterialIn
	See the declaration. As materialEdited().
*/
bool PipePropertiesWidget::giveMaterialIn(const QString &value, QUndoCommand *parent)
{
	const int before = parent ? parent->childCount() : 0;
	QStringList notes;
		//The pipes whose class gives a material keep it (step 9f-c)
	const PidCodification codes = codification();
	auto kept = [&codes](const PipeProperties &p) {
		return !givenByClass(LineField::Material, p, codes).isEmpty();
	};
	const QString line_note = lineNote([](const PipeProperties &p) { return p.material; }, value,
									   Reach::Spec, kept);
	const QString kept_note = keptByClass(LineField::Material, value);
	changeSpec(value, true, nullptr, notes, parent, true);
	if (!line_note.isEmpty()) {
		notes << line_note;
	}
	if (!kept_note.isEmpty()) {
		notes << kept_note;
	}
	return saidIn(notes.join(QLatin1Char('\n')), parent, before);
}

/**
	@brief PipePropertiesWidget::givePressureIn
	See the declaration. As the nominal pressure typed in its field.
*/
bool PipePropertiesWidget::givePressureIn(const QString &value, QUndoCommand *parent)
{
	const int before = parent ? parent->childCount() : 0;
	return saidIn(givePressure(value, parent), parent, before);
}

/**
	@brief PipePropertiesWidget::givePressure
	See the declaration
*/
QString PipePropertiesWidget::givePressure(const QString &value, QUndoCommand *parent)
{
	const QString text = value.trimmed();
	const PidCodification codes = codification();
	auto kept = [codes](const PipeProperties &p) {
		return !givenByClass(LineField::NominalPressure, p, codes).isEmpty();
	};
	QStringList notes;
	notes << lineNote([](const PipeProperties &p) { return p.nominal_pressure; }, text, Reach::Spec, kept)
		  << keptByClass(LineField::NominalPressure, text);
	notes.removeAll(QString());
	applyChange([text, kept](PipeProperties &p) {
		if (!kept(p)) {
			p.nominal_pressure = text;
		}
	}, Reach::Spec, parent);
	return notes.join(QLatin1Char('\n'));
}

/**
	@brief PipePropertiesWidget::givenByClass
	See the declaration
*/
QString PipePropertiesWidget::givenByClass(LineField field, const PipeProperties &p,
										   const PidCodification &codes)
{
	switch (field) {
		case LineField::Material: return codes.classMaterial(p.piping_class);
		case LineField::NominalPressure: return codes.classPressure(p.piping_class);
		default: break;
	}
	return QString();
}

/**
	@brief PipePropertiesWidget::keptByClass
	See the declaration
*/
QString PipePropertiesWidget::keptByClass(LineField field, const QString &value) const
{
	const PidCodification codes = codification();
	const bool pressure = field == LineField::NominalPressure;
	int kept = 0;
	for (Conductor *pipe : changedPipes(Reach::Spec))
	{
		const PipeProperties &p = pipe->properties().m_pipe;
		const QString own = pressure ? p.nominal_pressure.trimmed() : p.material;
		if (!givenByClass(field, p, codes).isEmpty() && own != value) {
			++kept;
		}
	}
	if (!kept) {
		return QString();
	}
	return pressure ? tr("%n pipe line(s) keep the nominal pressure of their piping class.", "", kept)
					: tr("%n pipe line(s) keep the material of their piping class.", "", kept);
}

/**
	@brief PipePropertiesWidget::giveLineKindIn
	See the declaration. As a kind chosen in its list.
*/
bool PipePropertiesWidget::giveLineKindIn(const QString &value, QUndoCommand *parent)
{
	const int before = parent ? parent->childCount() : 0;
	const PipeProperties::LineKind kind = PipeProperties::lineKindFromString(value);
	const QString note = lineNote(
				[](const PipeProperties &p) { return PipeProperties::lineKindToString(p.line_kind); },
				PipeProperties::lineKindToString(kind), Reach::LineKind);
	applyChange([kind](PipeProperties &p) { p.line_kind = kind; }, Reach::LineKind, parent);
	return saidIn(note, parent, before);
}

/**
	@brief PipePropertiesWidget::changeSpec
	See the declaration
*/
void PipePropertiesWidget::changeSpec(const QString &code, bool give_material,
									  const std::function<void(PipeProperties &)> &also,
									  QStringList &notes, QUndoCommand *parent, bool class_wins)
{
	const PidCodification codes = codification();
	const QLocale locale = codes.locale();
	const bool by_outside = give_material && codes.outsideDiameterFor(code);
		//The pipes whose class gives a material keep it: nothing asked,
		//nothing said, nothing changed of them (step 9f-c)
	auto takes = [give_material, class_wins, codes](const PipeProperties &p) {
		return give_material
				&& !(class_wins && !givenByClass(LineField::Material, p, codes).isEmpty());
	};
		//What is asked once, whatever the number of pipes: the DN of an
		//outside diameter the materials give several, by outside diameter;
		//the outside diameter of a DN the material has several for, by DN
	QMap<int, PipeDiameter> nominal_of;
	QMap<QString, PipeDiameter> outside_of;
		//The rest of their line too, up to the spec breaks: its sizes are
		//asked for as those of the pipes selected
	QList<Conductor *> line;
	for (Conductor *pipe : give_material ? changedPipes(Reach::Spec) : QList<Conductor *>()) {
		if (takes(pipe->properties().m_pipe)) {
			line << pipe;
		}
	}
	for (Conductor *pipe : line)
	{
		const PipeProperties p = pipe->properties().m_pipe;
		if (!p.nominal.isSet() && p.outside.isSet() && !nominal_of.contains(p.outside.tenths())) {
			const QList<PipeDiameter> joined = codes.nominalsOf(p.outside, p.material);
			if (joined.size() > 1) {
				nominal_of.insert(p.outside.tenths(),
								  chooseSize(tr("%1 may be joined to several DN. Which one is the "
												"size of the line?").arg(p.outside.text(locale)),
											 joined, tr("Keep it as it is")));
			}
		}
		const PipeDiameter dn = nominalInMaterial(p, code, codes, nominal_of);
		if (!by_outside || !dn.isSet() || outside_of.contains(sizeKey(code, dn))) {
			continue;
		}
			//Nothing is asked for a DN the material has a default one for
		const QList<PipeDiameter> outsides = codes.outsidesOf(dn, code);
		if (outsides.size() > 1 && !outsides.contains(p.outside)
			&& !codes.defaultOutside(dn, code).isSet()) {
			outside_of.insert(sizeKey(code, dn), chooseOutside(dn, code, outsides, notes));
		}
	}
	for (Conductor *pipe : line)
	{
		const PipeProperties before = pipe->properties().m_pipe;
		PipeProperties after = before;
		codes.giveMaterial(after, code, nominal_of, outside_of);
		QString note;
		if (!before.nominal.isSet() && after.nominal.isSet()) {
			note = tr("%1 → %2: its DN in the sizes of the materials.")
				   .arg(before.outside.text(locale), after.nominal.text(locale));
		} else if (before.nominal.isSet() && after.nominal != before.nominal && codes.material(code)) {
			note = tr("%1 → %2: the same size of line, as the material %3 has it.")
				   .arg(before.nominal.text(locale), after.nominal.text(locale), code);
		} else if (after.outside.isSet() && before.outside != after.outside
				   && after.outside == codes.defaultOutside(after.nominal, code)) {
			note = tr("%1 → %2: the default outside diameter of the material %3.")
				   .arg(after.nominal.text(locale), after.outside.text(locale), code);
		} else if (before.outside.isSet() && after.outside.isSet() && before.outside != after.outside) {
			note = tr("%1 → %2: the outside diameter of %3 in the material %4.")
				   .arg(before.outside.text(locale), after.outside.text(locale),
						after.nominal.text(locale), code);
		}
		if (!note.isEmpty() && !notes.contains(note)) {
			notes << note;
		}
	}
	applyChange([code, takes, codes, nominal_of, outside_of, also](PipeProperties &p) {
		if (takes(p)) {
			codes.giveMaterial(p, code, nominal_of, outside_of);
		}
		if (also) {
			also(p);
		}
	}, Reach::Spec, parent);
}

/**
	@brief PipePropertiesWidget::choose
	See the declaration
*/
int PipePropertiesWidget::choose(const QString &question, const QStringList &items,
								 const QString &none, const QString &remember, bool *remembered)
{
	if (remembered) {
		*remembered = false;
	}
	if (m_chooser) {
		const int index = m_chooser(question, items);
		if (remembered && !remember.isEmpty() && index >= 0 && m_rememberer) {
			*remembered = m_rememberer(remember);
		}
		return index;
	}
	QStringList offered = items;
	offered << none;
	if (remember.isEmpty() || !remembered) {
		bool ok = false;
		const QString picked = QInputDialog::getItem(this, title(), question, offered, 0, false, &ok);
		return ok ? int(items.indexOf(picked)) : -1;
	}
		//The list, and the box which keeps the answer
	QDialog dialog(this);
	dialog.setWindowTitle(title());
	auto *layout = new QVBoxLayout(&dialog);
	auto *label = new QLabel(question, &dialog);
	label->setWordWrap(true);
	auto *list = new QComboBox(&dialog);
	list->addItems(offered);
	auto *box = new QCheckBox(remember, &dialog);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
	layout->addWidget(label);
	layout->addWidget(list);
	layout->addWidget(box);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
		//Nothing to remember for none
	const int count = int(items.size());
	connect(list, &QComboBox::currentIndexChanged, box, [box, count](int index) {
		box->setEnabled(index < count);
	});
	if (dialog.exec() != QDialog::Accepted) {
		return -1;
	}
	const int index = list->currentIndex() < count ? list->currentIndex() : -1;
	*remembered = index >= 0 && box->isChecked();
	return index;
}

/**
	@brief PipePropertiesWidget::chooseSize
	See the declaration
*/
PipeDiameter PipePropertiesWidget::chooseSize(const QString &question, const QList<PipeDiameter> &sizes,
											  const QString &none, const QString &remember,
											  bool *remembered)
{
	const QLocale locale = codification().locale();
	QStringList items;
	for (const PipeDiameter &size : sizes) {
		items << size.text(locale);
	}
	const int index = choose(question, items, none, remember, remembered);
	return index >= 0 && index < sizes.size() ? sizes.at(index) : PipeDiameter();
}

/**
	@brief PipePropertiesWidget::chooseOutside
	See the declaration
*/
PipeDiameter PipePropertiesWidget::chooseOutside(const PipeDiameter &nominal, const QString &material,
												 const QList<PipeDiameter> &outsides, QStringList &notes)
{
	const QLocale locale = codification().locale();
	bool remembered = false;
	const PipeDiameter outside = chooseSize(
				tr("Which outside diameter for %1 in the material %2?").arg(nominal.text(locale), material),
				outsides, tr("Leave it empty"),
				m_project ? tr("Remember it as the default outside diameter of %1 in the material %2")
							.arg(nominal.text(locale), material)
						  : QString(),
				&remembered);
	if (remembered && outside.isSet()) {
		m_new_defaults << qMakePair(material, outside);
		notes << tr("%1 is now the default outside diameter of %2 in the material %3 (Codification).")
				 .arg(outside.text(locale), nominal.text(locale), material);
	}
	return outside;
}

/**
	@brief PipePropertiesWidget::diameterWarning
	See the declaration
*/
QString PipePropertiesWidget::diameterWarning() const
{
	const PidCodification codes = codification();
	const QLocale locale = codes.locale();
	for (Conductor *pipe : pipes())
	{
		const PipeProperties p = pipe->properties().m_pipe;
		const PidCodification::Entry *material = codes.material(p.material);
		if (material && material->outside_diameter)
		{
				//A pipe named by its outside diameter has both sizes
			if (p.outside.isSet()) {
				if (!codes.acceptsForPipe(p.outside, p.material)) {
					return tr("%1 is not a size of the material %2.")
							.arg(p.outside.text(locale), p.material);
				}
				if (!p.nominal.isSet()) {
					return tr("%1 has no DN: the sizes of the material %2 give it none.")
							.arg(p.outside.text(locale), p.material);
				}
			} else if (p.nominal.isSet()) {
				return codes.outsidesOf(p.nominal, p.material).isEmpty()
						? tr("%1: the material %2 has no outside diameter for this DN.")
						  .arg(p.nominal.text(locale), p.material)
						: tr("%1: the outside diameter of the material %2 is not chosen yet.")
						  .arg(p.nominal.text(locale), p.material);
			}
			continue;
		}
		const PipeDiameter size = p.lineSize();
		if (!size.isSet() || codes.acceptsForPipe(size, p.material)) {
			continue;
		}
		if (material) {
			return size.isOutside()
					? tr("%1: the material %2 names its pipes by their DN.")
					  .arg(size.text(locale), p.material)
					: tr("%1 is not a size of the material %2.")
					  .arg(size.text(locale), p.material);
		}
		if (codes.materials.isEmpty()) {
			return tr("%1 is not a DN of ISO 6708.").arg(size.text(locale));
		}
	}
	return QString();
}

/**
	@brief PipePropertiesWidget::diameterMessage
	See the declaration
*/
QString PipePropertiesWidget::diameterMessage() const
{
	return m_diameter_message->text();
}

/**
	@brief PipePropertiesWidget::addTextField
	Add a text field which shows @p get of the properties and, once edited,
	does @p set to those of every pipe edited
	@return the field
*/
QLineEdit *PipePropertiesWidget::addTextField(
		const QString &name, const QString &label,
		const std::function<QString(const PipeProperties &)> &get,
		const std::function<void(PipeProperties &, const QString &)> &set,
		Reach reach)
{
	auto *edit = new QLineEdit(this);
	edit->setObjectName(name);
	static_cast<QFormLayout *>(layout())->addRow(label, edit);
	bindTextField(edit, get, set, reach);
	return edit;
}

/**
	@brief PipePropertiesWidget::bindTextField
	Make @p edit show @p get of the properties and, once edited, do @p set to
	those of every pipe edited
*/
void PipePropertiesWidget::bindTextField(
		QLineEdit *edit,
		const std::function<QString(const PipeProperties &)> &get,
		const std::function<void(PipeProperties &, const QString &)> &set,
		Reach reach)
{
	m_text_fields.append({edit, get});
		//Only once the user changed it: leaving a field which shows
		//nothing, for several values, changes nothing
	connect(edit, &QLineEdit::editingFinished, this, [this, edit, get, set, reach]() {
		if (!edit->isModified()) {
			return;
		}
		edit->setModified(false);
		const QString text = edit->text().trimmed();
			//Said after the change, which clears what was said
		const QString note = reach == Reach::Selection || reach == Reach::Size
				? QString() : lineNote(get, text, reach);
		applyChange([set, text](PipeProperties &p) { set(p, text); }, reach);
		if (!note.isEmpty()) {
			m_refused = note;
			updateUi();
		}
	});
}

/**
	@brief PipePropertiesWidget::changedPipes
	See the declaration
*/
QList<Conductor *> PipePropertiesWidget::changedPipes(Reach reach) const
{
	QList<Conductor *> changed = pipes();
	if (reach != Reach::Selection) {
			//The kind of a line goes as far as its number
		const Conductor::LineReach line_reach = reach == Reach::Spec       ? Conductor::LineReach::Spec
											  : reach == Reach::Fluid      ? Conductor::LineReach::Fluid
											  : reach == Reach::LineNumber ? Conductor::LineReach::LineNumber
											  : reach == Reach::LineKind   ? Conductor::LineReach::LineNumber
											  : reach == Reach::Flow       ? Conductor::LineReach::Flow
											  : reach == Reach::Insulation ? Conductor::LineReach::Insulation
											  : reach == Reach::Jacket     ? Conductor::LineReach::Jacket
																		   : Conductor::LineReach::Size;
		for (Conductor *pipe : pipes()) {
			for (Conductor *next : pipe->inlineRun(line_reach)) {
				if (!changed.contains(next)) {
					changed << next;
				}
			}
		}
	}
	return changed;
}

/**
	@brief PipePropertiesWidget::lineNote
	See the declaration
*/
QString PipePropertiesWidget::lineNote(const std::function<QString(const PipeProperties &)> &get,
									   const QString &value, Reach reach,
									   const std::function<bool(const PipeProperties &)> &skip) const
{
	const QList<Conductor *> selected = pipes();
	int changed = 0;
	int replaced = 0;
	QStringList values;
	for (Conductor *pipe : changedPipes(reach))
	{
			//Left as they are by the change (step 9f-c)
		if (selected.contains(pipe) || (skip && skip(pipe->properties().m_pipe))) {
			continue;
		}
		const QString before = get(pipe->properties().m_pipe);
		if (before == value) {
			continue;
		}
		++changed;
			//An empty field filled replaces nothing
		if (before.isEmpty()) {
			continue;
		}
		++replaced;
		if (!values.contains(before)) {
			values << before;
		}
	}
	if (!changed) {
		return QString();
	}
	values.sort();
	QString note = tr("%n other pipe line(s) of the line changed too.", "", changed);
	if (replaced && reach == Reach::Fluid) {
		note += QLatin1Char(' ')
				+ tr("%n of them had another fluid (%1): only equipment or an injection lance "
					 "keeps two fluids apart.", "", replaced)
				  .arg(values.join(QStringLiteral(", ")));
	} else if (replaced && reach == Reach::LineNumber) {
		note += QLatin1Char(' ')
				+ tr("%n of them had another line number (%1): only equipment, an injection lance "
					 "or the branch of a tee keeps two line numbers apart.", "", replaced)
				  .arg(values.join(QStringLiteral(", ")));
	} else if (replaced && reach == Reach::LineKind) {
			//Every pipe changed had another kind: nothing more to say
	} else if (replaced && reach == Reach::Flow) {
		note += QLatin1Char(' ')
				+ tr("%n of them had another flow (%1): only a tee, an injection point or "
					 "equipment keeps two flows apart.", "", replaced)
				  .arg(values.join(QStringLiteral(", ")));
	} else if (replaced && reach == Reach::Insulation) {
		note += QLatin1Char(' ')
				+ tr("%n of them had another insulation (%1): only an insulation limit or "
					 "equipment keeps two insulations apart.", "", replaced)
				  .arg(values.join(QStringLiteral(", ")));
	} else if (replaced && reach == Reach::Jacket) {
		note += QLatin1Char(' ')
				+ tr("%n of them had another jacket (%1): only a jacket limit or equipment keeps "
					 "two jackets apart.", "", replaced)
				  .arg(values.join(QStringLiteral(", ")));
	} else if (replaced) {
		note += QLatin1Char(' ')
				+ tr("%n of them had another value (%1): a spec break keeps a part of a line "
					 "from such a change.", "", replaced)
				  .arg(values.join(QStringLiteral(", ")));
	}
	return note;
}

/**
	@brief PipePropertiesWidget::applyChange
	Do @p change to the data of every pipe edited, in one undo step, if it
	changes anything
	@param change
	@param reach : also to the pipes their size or their spec passes to,
	see changedPipes()
	@param parent : the step the commands are added to, which is not pushed;
	without one, a step of its own, pushed
*/
void PipePropertiesWidget::applyChange(const std::function<void(PipeProperties &)> &change,
									   Reach reach, QUndoCommand *parent)
{
	applyPropertiesChange([&change](ConductorProperties &properties) { change(properties.m_pipe); },
						  reach, parent);
}

/**
	@brief PipePropertiesWidget::applyPropertiesChange
	See applyChange(): @p change is done to the properties of the pipes as
	conductors
*/
void PipePropertiesWidget::applyPropertiesChange(const std::function<void(ConductorProperties &)> &change,
												 Reach reach, QUndoCommand *parent)
{
	applyEachChange([&change](Conductor *, ConductorProperties &properties) { change(properties); },
					reach, parent);
}

/**
	@brief PipePropertiesWidget::markInsulation
	See the declaration
*/
void PipePropertiesWidget::markInsulation(bool marked)
{
	QSet<const Conductor *> keep;
	if (marked) {
		QSet<const Conductor *> lined;
		for (Conductor *pipe : pipes()) {
			if (lined.contains(pipe)) {
				continue;
			}
			keep << pipe;
			for (const Conductor *next : pipe->inlineRun(Conductor::LineReach::Insulation)) {
				lined << next;
			}
		}
	}
	applyEachChange([&keep](Conductor *pipe, ConductorProperties &properties) {
		properties.m_pipe.insulation_mark = keep.contains(pipe);
	}, Reach::Insulation);
}

/**
	@brief PipePropertiesWidget::applyEachChange
	See the declaration
*/
void PipePropertiesWidget::applyEachChange(
		const std::function<void(Conductor *, ConductorProperties &)> &change,
		Reach reach, QUndoCommand *parent)
{
	const QList<Conductor *> changed = changedPipes(reach);
	auto *undo = parent ? parent : new QUndoCommand(tr("Change the properties of a pipe line"));
	Diagram *diagram = nullptr;
		//The outside diameters the user chose to remember become the
		//default ones of their DN, first: the pipes are drawn with them
	const QList<QPair<QString, PipeDiameter>> new_defaults = m_new_defaults;
	m_new_defaults.clear();
	if (!new_defaults.isEmpty() && m_project) {
		PidCodification codes = m_project->pidCodification();
		for (const auto &chosen : new_defaults) {
			for (PidCodification::Entry &entry : codes.materials) {
				if (entry.code == chosen.first) {
					entry.setDefaultSize(chosen.second.tenths());
				}
			}
		}
		if (!(codes == m_project->pidCodification())) {
			new ChangePidCodificationCommand(m_project, codes, {}, undo);
			for (Conductor *pipe : std::as_const(m_pipes)) {
				if (pipe && pipe->diagram()) {
					diagram = pipe->diagram();
					break;
				}
			}
		}
	}
	for (Conductor *pipe : changed)
	{
		ConductorProperties properties = pipe->properties();
		change(pipe, properties);
		if (properties == pipe->properties()) {
			continue;
		}
		QVariant old_value, new_value;
		old_value.setValue(pipe->properties());
		new_value.setValue(properties);
		new QPropertyUndoCommand(pipe, "properties", old_value, new_value, undo);
		if (!diagram) {
			diagram = pipe->diagram();
		}
	}
	if (parent) {
		return;
	}
	if (!undo->childCount() || !diagram) {
		delete undo;
		return;
	}
	diagram->undoStack().push(undo);
}

/**
	@brief PipePropertiesWidget::showText
	Show in @p edit the value @p get gives for the pipes, or nothing and
	"(several values)" when they differ
*/
void PipePropertiesWidget::showText(QLineEdit *edit,
									const std::function<QString(const PipeProperties &)> &get)
{
	const QList<Conductor *> list = pipes();
	QString value;
	bool same = true;
	for (int i = 0 ; i < list.size() ; ++i)
	{
		const QString v = get(list.at(i)->properties().m_pipe);
		if (i == 0) {
			value = v;
		} else if (v != value) {
			same = false;
			break;
		}
	}
	const QSignalBlocker blocker(edit);
	edit->setText(same ? value : QString());
	edit->setPlaceholderText(same ? QString() : tr("(several values)"));
	edit->setModified(false);
}

/**
	@brief PipePropertiesWidget::updateUi
	Show the data of the pipes edited
*/
void PipePropertiesWidget::updateUi()
{
	const QList<Conductor *> list = pipes();
	m_count->setText(tr("%n pipe line(s) selected", "", int(list.size())));
		//The pipes either side of a symbol are not a selection
	m_count->setVisible(list.size() > 1 && m_fields == Fields::All);
	setEnabled(!list.isEmpty());
	if (list.isEmpty()) {
		return;
	}

		//One pipe, or several drawn alike with the same designation: else
		//there is not one pipe to show
	if (m_preview) {
		const PidPipePreview::Look look = PidPipePreview::of(list.first());
		bool alike = true;
		for (const Conductor *pipe : list) {
			if (alike && pipe != list.first() && PidPipePreview::of(pipe) != look) {
				alike = false;
			}
		}
		m_preview->setVisible(alike);
		if (alike) {
			m_preview->setLook(look);
		}
	}

	for (const auto &field : std::as_const(m_text_fields)) {
		showText(field.first, field.second);
	}
		//Each pipe has its own ends: one pipe only
	if (m_flow_direction) {
		m_flow_direction->setText(list.size() == 1 ? PidFlow::text(list.first())
												   : tr("(several values)"));
	}
		//A code shown with its name, as the list offers it; no code, nothing
	auto shown = [](const QComboBox *list, const QString &code) {
		if (code.isEmpty()) {
			return QString();
		}
		const int index = list->findData(code);
		return index >= 0 ? list->itemText(index) : code;
	};
	const PidCodification codes = codification();
	offerValues(m_fluid, codeEntries(codes.fluids, PipeProperties::defaultFluids()),
				valuesOf(list, [](const PipeProperties &p) { return p.fluid; }), true);
	offerValues(m_material, codeEntries(codes.materials),
				valuesOf(list, [](const PipeProperties &p) { return p.material; }), true);
	showText(m_fluid->lineEdit(), [this, shown](const PipeProperties &p) { return shown(m_fluid, p.fluid); });
	showText(m_material->lineEdit(), [this, shown](const PipeProperties &p) { return shown(m_material, p.material); });

		//The sizes of the material, or the DN of the project without
		//material or with several; none, greyed, for a material without
		//sizes
	QList<PipeDiameter> sizes;
	bool several = false;
	const PidCodification::SizeRule rule = sizeRule(&sizes, &several);
		//Written as the project writes them for this material: without
		//material, or with several, the DN it says equal as one, "DN 60/65"
	const QString material = several ? QString() : list.first()->properties().m_pipe.material;
		//The piping classes of the project, then those of the pipes it has
		//not, said so (step 9f-b); in a project without classes, the code
		//typed alone, as before
	{
		QList<PidValueList::Entry> classes = codeEntries({});
		for (const PidCodification::PipingClass &piping_class : codes.piping_classes) {
			classes << PidValueList::Entry{piping_class.name.isEmpty()
										   ? piping_class.code
										   : piping_class.code + QStringLiteral(" – ") + piping_class.name,
										   piping_class.code, QIcon(), QString()};
		}
		const QStringList values = valuesOf(list, [](const PipeProperties &p) { return p.piping_class; });
		QStringList unknown;
		for (const QString &code : values) {
			if (!codes.piping_classes.isEmpty() && !code.isEmpty() && !codes.pipingClass(code)
				&& !unknown.contains(code)) {
				unknown << code;
				classes << PidValueList::Entry{tr("%1 (not in the project)", "a piping class").arg(code), code,
											   QIcon(), QString()};
			}
		}
		offerValues(m_piping_class, classes, values, true);
	}
	showText(m_piping_class->lineEdit(), [this, shown](const PipeProperties &p) {
		return shown(m_piping_class, p.piping_class);
	});
	QStringList size_texts;
	for (const PipeDiameter &size : std::as_const(sizes)) {
		size_texts << codes.text(size, material);
	}
	const auto size_text = [codes, several](const PipeProperties &p) {
			//Several materials: the DN they share, the size of the line
		if (several && p.nominal.isSet()) {
			return codes.text(codes.nominalIn(p.nominal, QString()), QString());
		}
		return codes.text(writtenSize(p, codes), p.material);
	};
	offerValues(m_diameter, sizeEntries(size_texts), valuesOf(list, size_text));
	m_diameter->setEnabled(!sizes.isEmpty());
	showText(m_diameter->lineEdit(), size_text);
		//What was just done or refused, then what is wrong now
	QStringList lines;
	if (!m_refused.isEmpty()) {
		lines << m_refused;
	}
	if (rule == PidCodification::SizeRule::NoSeries) {
		QString without = list.first()->properties().m_pipe.material;
		const QStringList none = codes.materialsWithoutSizes();
		for (Conductor *pipe : list) {
			if (none.contains(pipe->properties().m_pipe.material)) {
				without = pipe->properties().m_pipe.material;
				break;
			}
		}
		lines << tr("The material %1 has no sizes (P&ID properties of the project, Codification).")
				 .arg(without);
	}
	const QString warning = diameterWarning();
	if (!warning.isEmpty()) {
		lines << warning;
	}
		//What they go against in their piping class, as the orange band
		//says it (step 9f-b)
	for (Conductor *pipe : list) {
		for (const QString &note : codes.classNotes(pipe->properties().m_pipe)) {
			if (!lines.contains(note)) {
				lines << note;
			}
		}
	}
	const QString message = lines.join(QLatin1Char('\n'));
	m_diameter_message->setText(message);
	m_diameter_message->setVisible(!message.isEmpty());
	showByClass();
	showFixed();
	if (m_fields == Fields::Line) {
		return;
	}

		//The kinds of the project, and the one of a pipe it does not know
	const QStringList kinds = valuesOf(list, [](const PipeProperties &p) {
		return PipeProperties::lineKindToString(p.line_kind);
	});
	QList<PidValueList::Entry> entries;
	QStringList known;
	for (const PidCodification::LineKindEntry &entry : codes.line_kinds) {
		known << entry.code;
		entries << PidValueList::Entry{codes.lineKindName(entry.code), entry.code, QIcon(), QString()};
	}
	for (const QString &word : kinds) {
		if (!known.contains(word)) {
			known << word;
			entries << PidValueList::Entry{tr("%1 (not in the project)", "a kind of line").arg(word), word,
										   QIcon(), QString()};
		}
	}
	offerValues(m_kind, entries, kinds);

	entries.clear();
	for (const auto &status : PidStatus::statuses()) {
		entries << PidValueList::Entry{status.second, status.first, QIcon(), QString()};
	}
	offerValues(m_status, entries, valuesOf(list, [](const PipeProperties &p) { return p.status; }));

	entries.clear();
	for (const auto &kind : PipeProperties::insulationKinds()) {
		entries << PidValueList::Entry{kind.second, int(kind.first), QIcon(), QString()};
	}
	offerValues(m_insulation_kind, entries, valuesOf(list, [](const PipeProperties &p) {
		return QString::number(int(p.insulation_kind));
	}));
	int marks = 0;
	for (Conductor *pipe : list) {
		if (pipe->properties().m_pipe.insulation_mark) {
			++marks;
		}
	}
		//On some of them only: half checked, and a click draws it on all
	const QSignalBlocker mark_blocker(m_insulation_mark);
	const bool mixed_marks = marks && marks < list.size();
	m_insulation_mark->setTristate(mixed_marks);
	m_insulation_mark->setCheckState(mixed_marks ? Qt::PartiallyChecked
												 : marks ? Qt::Checked : Qt::Unchecked);

	showJacket();

		//Shown on some of them only: half checked, and a click shows it on all
	int designations = 0;
	for (Conductor *pipe : list) {
		if (pipe->properties().m_show_text) {
			++designations;
		}
	}
	const QSignalBlocker designation_blocker(m_show_designation);
	const bool mixed = designations && designations < list.size();
	m_show_designation->setTristate(mixed);
	m_show_designation->setCheckState(mixed ? Qt::PartiallyChecked
											: designations ? Qt::Checked : Qt::Unchecked);
	const bool model = !codes.tag_models.value(PidLineDesignation::modelKey()).trimmed().isEmpty();
	m_show_designation->setToolTip(PidToolTip::wrapped(
		model ? tr("The designation is written after the model of the project: %1")
				.arg(codes.tag_models.value(PidLineDesignation::modelKey()))
			  : tr("The project has no model of designation: nothing is written. The model is "
				   "a line of the presentation of the project, as tag_model;line;{fluid} {size}.")));

	showColor();
}

/**
	@brief PipePropertiesWidget::jacketMaterialEdited
	See the declaration
*/
void PipePropertiesWidget::jacketMaterialEdited(const QString &code)
{
	m_jacket_refused.clear();
		//The other jackets of the line said by their material
	auto said = [](const PipeProperties &p) { return p.jacketed() ? p.jacket_material : QString(); };
	const QString note = lineNote(said, code, Reach::Jacket);
	if (code.isEmpty()) {
			//No jacket any more: its size goes with its material
		applyChange([](PipeProperties &p) { p.takeJacket(PipeProperties()); }, Reach::Jacket);
	} else {
			//A size the new material does not name its pipes by is written
			//as it names them: the outside diameter of a DN, or the reverse
		const PidCodification codes = codification();
		applyChange([code, codes](PipeProperties &p) {
			p.jacket_material = code;
			const bool by_outside = codes.outsideDiameterFor(code);
			if (by_outside && !p.jacket_outside.isSet() && p.jacket_nominal.isSet()) {
				p.jacket_outside = codes.outsideOf(p.jacket_nominal, code);
			} else if (!by_outside && p.jacket_outside.isSet() && !p.jacket_nominal.isSet()) {
				p.jacket_nominal = codes.nominalOf(p.jacket_outside, code);
			}
			if (!by_outside && codes.material(code)) {
				p.jacket_outside = PipeDiameter();
			}
		}, Reach::Jacket);
	}
		//Said after the change, which clears what was said
	m_jacket_refused = note;
	updateUi();
}

/**
	@brief PipePropertiesWidget::jacketSizeEdited
	See the declaration. A number alone is of the kind the material of the
	jacket names its pipes by.
*/
void PipePropertiesWidget::jacketSizeEdited()
{
	m_jacket_refused.clear();
	const QList<Conductor *> list = pipes();
	if (list.isEmpty()) {
		return;
	}
	const QString text = m_jacket_size->lineEdit()->text().trimmed();
	const PidCodification codes = codification();
	const QString material = list.first()->properties().m_pipe.jacket_material;
	const bool by_outside = codes.outsideDiameterFor(material);
	PipeDiameter typed = codes.nominalOfEqualText(text);
	bool ok = true;
	if (!typed.isSet()) {
		typed = PipeDiameter::fromText(text, by_outside ? PipeDiameter::Outside : PipeDiameter::Nominal, &ok);
	}
	if (!ok || typed.isThread()) {
		m_jacket_refused = tr("%1 is not a size of jacket.").arg(text);
		updateUi();
		return;
	}
	if (typed.isSet() && codes.pipeSizes(material) == PidCodification::SizeRule::Series
		&& !codes.acceptsForPipe(typed, material)) {
		m_jacket_refused = tr("%1 is not a size of the material %2 (P&ID properties of the project, "
							  "Codification).").arg(text, material);
		updateUi();
		return;
	}
		//The DN and the outside diameter, the one typed giving the other
		//through the series of the material
	PipeDiameter nominal, outside;
	if (typed.isOutside()) {
		outside = typed;
		nominal = codes.nominalOf(typed, material);
	} else if (typed.isNominal()) {
		nominal = codes.nominalIn(typed, material);
		if (by_outside) {
			outside = codes.outsideOf(nominal, material);
		}
	}
	const QString note = lineNote(
			[codes](const PipeProperties &p) {
				const PipeDiameter size = p.jacketWrittenSize(codes.outsideDiameterFor(p.jacket_material));
				return size.isSet() ? codes.text(size, p.jacket_material) : QString();
			},
			typed.isSet() ? codes.text(by_outside && outside.isSet() ? outside : nominal, material) : QString(),
			Reach::Jacket);
	applyChange([nominal, outside](PipeProperties &p) {
		p.jacket_nominal = nominal;
		p.jacket_outside = outside;
	}, Reach::Jacket);
		//Said after the change, which clears what was said
	m_jacket_refused = note;
	updateUi();
}

/**
	@brief PipePropertiesWidget::showJacket
	See the declaration
*/
void PipePropertiesWidget::showJacket()
{
	const QList<Conductor *> list = pipes();
	if (list.isEmpty()) {
		return;
	}
	const PidCodification codes = codification();
	auto shown = [this](const QString &code) {
		if (code.isEmpty()) {
			return QString();
		}
		const int index = m_jacket_material->findData(code);
		return index >= 0 ? m_jacket_material->itemText(index) : code;
	};
	offerValues(m_jacket_material, codeEntries(codes.materials),
				valuesOf(list, [](const PipeProperties &p) { return p.jacket_material; }), true);
	showText(m_jacket_material->lineEdit(),
			 [shown](const PipeProperties &p) { return shown(p.jacket_material); });

		//The sizes of the material of the jacket, or the DN of the project
		//without one; a material without sizes: whatever is typed
	const QString material = list.first()->properties().m_pipe.jacket_material;
	QList<PipeDiameter> sizes;
	if (codes.pipeSizes(material, &sizes) == PidCodification::SizeRule::NoMaterial) {
		sizes = codes.nominalSizes();
	}
	QStringList size_texts;
	for (const PipeDiameter &size : std::as_const(sizes)) {
		size_texts << codes.text(size, material);
	}
	const auto size_text = [codes](const PipeProperties &p) {
		const PipeDiameter size = p.jacketWrittenSize(codes.outsideDiameterFor(p.jacket_material));
		return size.isSet() ? codes.text(size, p.jacket_material) : QString();
	};
	offerValues(m_jacket_size, sizeEntries(size_texts), valuesOf(list, size_text));
	showText(m_jacket_size->lineEdit(), size_text);

	int full = 0;
	for (Conductor *pipe : list) {
		if (pipe->properties().m_pipe.jacket_full) {
			++full;
		}
	}
	const QSignalBlocker full_blocker(m_jacket_full);
	const bool mixed = full && full < list.size();
	m_jacket_full->setTristate(mixed);
	m_jacket_full->setCheckState(mixed ? Qt::PartiallyChecked : full ? Qt::Checked : Qt::Unchecked);

	const QString message = jacketMessage();
	m_jacket_message->setText(message);
	m_jacket_message->setVisible(!message.isEmpty());
}

/**
	@brief PipePropertiesWidget::jacketMessage
	See the declaration. A jacket whose size is not larger than that of its
	pipe is said, nothing being refused (jacketWarning()): by their outside
	diameters when both have one, else by the DN of their lines; nothing
	when one of them is not known.
*/
QString PipePropertiesWidget::jacketMessage() const
{
	QStringList lines;
	if (!m_jacket_refused.isEmpty()) {
		lines << m_jacket_refused;
	}
	const QString warning = jacketWarning();
	if (!warning.isEmpty()) {
		lines << warning;
	}
	return lines.join(QLatin1Char('\n'));
}

/**
	@brief PipePropertiesWidget::jacketWarning
	See jacketMessage()
*/
QString PipePropertiesWidget::jacketWarning() const
{
	const PidCodification codes = codification();
	for (Conductor *pipe : pipes())
	{
		const PipeProperties p = pipe->properties().m_pipe;
		if (!p.jacketed()) {
			continue;
		}
		bool smaller = false;
		if (p.outside.isOutside() && p.jacket_outside.isOutside()) {
			smaller = p.jacket_outside.tenths() <= p.outside.tenths();
		} else {
			const PipeDiameter own = p.nominal.isSet() ? p.nominal : codes.lineNominal(p.outside);
			const PipeDiameter jacket = p.jacket_nominal.isSet() ? p.jacket_nominal
																 : codes.lineNominal(p.jacket_outside);
			smaller = own.isNominal() && jacket.isNominal() && jacket.tenths() <= own.tenths();
		}
		if (smaller) {
			const PipeDiameter jacket = p.jacketWrittenSize(codes.outsideDiameterFor(p.jacket_material));
			const PipeDiameter own = p.writtenSize(codes.outsideDiameterFor(p.material));
			return tr("The jacket (%1) is not larger than its pipe (%2).")
					.arg(codes.text(jacket, p.jacket_material), codes.text(own, p.material));
		}
	}
	return QString();
}

/**
	@brief PipePropertiesWidget::setLiveEdit
	The data of a pipe are always applied at once, in the dock as in the
	dialog of editInDialog()
	@return true
*/
bool PipePropertiesWidget::setLiveEdit(bool live_edit)
{
	Q_UNUSED(live_edit)
	m_live_edit = true;
	return true;
}

/**
	@brief PipePropertiesWidget::title
	@return the title of this editor
*/
QString PipePropertiesWidget::title() const
{
	return tr("Pipe line");
}

/**
	@brief PipePropertiesWidget::editInDialog
	Edit @p pipe in a dialog of its own: what a double click on a conductor
	opens. Each change is applied at once, so there is only a button to close
	it, and undo to go back.
	@param pipe
	@param parent
*/
void PipePropertiesWidget::editInDialog(Conductor *pipe, QWidget *parent)
{
	QDialog dialog(parent);
	auto *widget = new PipePropertiesWidget({pipe}, &dialog);
	dialog.setWindowTitle(widget->title());
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	auto *layout = new QVBoxLayout(&dialog);
	layout->addWidget(widget);
	layout->addWidget(buttons);
	dialog.exec();
}

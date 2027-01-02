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
#include "elementoptionswidget.h"

#include "../diagram.h"
#include "../diagramevent/diagrameventaddelement.h"
#include "../factory/elementpicturefactory.h"
#include "../piddataoptions.h"
#include "../pidscale.h"
#include "../pidstatus.h"
#include "../pidtooltip.h"
#include "../qeticons.h"
#include "../qetpalette.h"
#include "../qetgraphicsitem/element.h"
#include "../qetgraphicsitem/elementsizehandles.h"
#include "../undocommand/changeelementoptionscommand.h"
#include "../undocommand/stretchelementcommand.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QSignalBlocker>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace {

/**
	The items of a list with their drawings, and the line of a separator
	(QComboBox::insertSeparator()), which QStyledItemDelegate leaves blank
*/
class DrawingDelegate : public QStyledItemDelegate
{
	public:
		using QStyledItemDelegate::QStyledItemDelegate;

		void paint(QPainter *painter, const QStyleOptionViewItem &option,
				   const QModelIndex &index) const override
		{
			if (!isSeparator(index)) {
				QStyledItemDelegate::paint(painter, option, index);
				return;
			}
			painter->save();
			painter->setPen(option.palette.color(QPalette::Mid));
			const int y = option.rect.center().y();
			painter->drawLine(option.rect.left() + 2, y, option.rect.right() - 2, y);
			painter->restore();
		}

		QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
		{
			return isSeparator(index) ? QSize(1, 7) : QStyledItemDelegate::sizeHint(option, index);
		}

	private:
			/// As QComboBox marks it
		static bool isSeparator(const QModelIndex &index)
		{
			return index.data(Qt::AccessibleDescriptionRole).toString() == QLatin1String("separator");
		}
};

}

/**
	@brief ElementOptionsWidget::ElementOptionsWidget
	@param element : the element whose options are chosen
	@param parent
*/
ElementOptionsWidget::ElementOptionsWidget(Element *element, QWidget *parent) :
	AbstractElementPropertiesEditorWidget(parent)
{
	m_layout = new QFormLayout(this);
	m_size_timer = new QTimer(this);
	m_size_timer->setSingleShot(true);
	m_size_timer->setInterval(400);
	connect(m_size_timer, &QTimer::timeout, this, &ElementOptionsWidget::applySize);
	setElement(element);
}

/**
	@brief ElementOptionsWidget::hasOptions
	@param element
	@return true if the symbol of @p element offers options, a status of
	works, or a width and a height
*/
bool ElementOptionsWidget::hasOptions(const Element *element)
{
	return element && (!element->elementData().m_options.isEmpty()
					   || !element->elementData().m_stretch.isEmpty()
					   || !element->elementData().m_pid_family.isEmpty());
}

/**
	@brief ElementOptionsWidget::setElement
	Edit the options of @p element: one list per option of its symbol
	@param element
*/
void ElementOptionsWidget::setElement(Element *element)
{
		//A size still waiting is that of the element before
	if (m_size_timer->isActive()) {
		applySize();
	}
	if (m_element) {
		disconnect(m_element, &Element::optionChoicesChanged, this, &ElementOptionsWidget::updateUi);
		disconnect(m_element, &Element::symbolSizeChanged, this, &ElementOptionsWidget::symbolSizeChanged);
	}
	m_element = element;
	buildLists();
	updateUi();
		//Undone, redone or changed elsewhere: the lists follow
	if (m_element) {
		connect(m_element, &Element::optionChoicesChanged, this, &ElementOptionsWidget::updateUi);
		connect(m_element, &Element::symbolSizeChanged, this, &ElementOptionsWidget::symbolSizeChanged);
	}
}

/**
	@brief ElementOptionsWidget::buildLists
	Make one list per option of the symbol, its values in their order
*/
void ElementOptionsWidget::buildLists()
{
	while (m_layout->rowCount()) {
		m_layout->removeRow(0);
	}
	m_lists.clear();
	m_status = nullptr;
	m_type = nullptr;
	m_width = nullptr;
	m_height = nullptr;
	m_size_button = nullptr;
	m_types.clear();
	if (!m_element) {
		return;
	}

	buildTypeList();
	buildSizeBoxes();

	for (const ElementOptions::Option &option : m_element->elementData().m_options.options())
	{
		auto *list = new QComboBox(this);
			//Each value with the drawing it gives (updateUi())
		showLargeDrawings(list);
		for (const ElementOptions::Value &value : option.values) {
			list->addItem(value.names.name(value.name), value.name);
		}
			//Applied at once, in the dialog of the element as in the dock:
			//the drawing follows the choice, as it follows the type
		connect(list, &QComboBox::currentIndexChanged, this, &ElementOptionsWidget::apply);
			//A long name goes on two lines: an option shown by a choice
			//must not widen the panel, which would move the drawing
		auto *label = new QLabel(tr("%1:", "label of the list of an option").arg(option.names.name(option.name)), this);
		label->setWordWrap(true);
		m_layout->addRow(label, list);
		m_lists.append({option.name, list});
	}

	if (!m_element->elementData().m_pid_family.isEmpty())
	{
		m_status = new QComboBox(this);
		m_status->setObjectName(QStringLiteral("status"));
		for (const auto &status : PidStatus::statuses()) {
			m_status->addItem(status.second, status.first);
		}
		connect(m_status, &QComboBox::currentIndexChanged, this, &ElementOptionsWidget::apply);
		m_layout->addRow(tr("Status of works:"), m_status);
	}
}

/**
	@brief ElementOptionsWidget::buildTypeList
	The first row: the symbol of the element and the others of its folder
	which can replace it (Element::otherTypes(), as the "Change type" menu),
	by name, the one of the element shown. Greyed when there is no other.
*/
void ElementOptionsWidget::buildTypeList()
{
	m_type = new QComboBox(this);
	m_type->setObjectName(QStringLiteral("type_list"));
		//A long name must not widen the panel, and the drawing with it:
		//the list shown is as wide as its names
	m_type->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	m_type->setMinimumContentsLength(12);
		//Each type with its drawing, with the options of the element
		//(updateUi())
	showLargeDrawings(m_type);
	fillTypeList();
		//The panel applies a type at once: the wheel must not swap the
		//symbol while the panel is scrolled
	m_type->installEventFilter(this);
	connect(m_type, &QComboBox::activated, this, &ElementOptionsWidget::typePicked);
	m_layout->addRow(tr("Type:", "type of a placed element"), m_type);
}

/**
	@brief ElementOptionsWidget::fillTypeList
	The lines of the list of the types, without their drawings (updateUi()):
	another size of the symbol gives others
*/
void ElementOptionsWidget::fillTypeList()
{
	m_types = Element::otherTypes({m_element.data()});
	const bool others = !m_types.isEmpty();
	const ElementsLocation current = m_element->location();
	m_types << current;
	std::sort(m_types.begin(), m_types.end(),
		  [](const ElementsLocation &a, const ElementsLocation &b) {
		return a.name().localeAwareCompare(b.name()) < 0;
	});
	m_type->clear();
	for (const ElementsLocation &location : std::as_const(m_types)) {
		m_type->addItem(location.name());
	}
	m_type->setCurrentIndex(int(m_types.indexOf(current)));
		//The symbol being placed is swapped by its tool, without undo
		//(typePicked(), step 9b-2e)
	const bool placing = DiagramEventAddElement::placing(m_element);
	m_type->setEnabled(others);
	m_type->setToolTip(PidToolTip::wrapped(!others
		? tr("No other symbol of the folder of this one has its size and its terminals.")
		: placing
		? tr("The type of the symbol being placed: another symbol of its folder, of the same "
			 "size and with the same terminals, can replace it. What was set in this panel stays.")
		: tr("The type of the element: another symbol of its folder, of the same size and "
			 "with the same terminals, can replace it. Its place, its tag and what is connected "
			 "to it stay. Undo: Ctrl+Z.")));
}

/**
	@brief ElementOptionsWidget::buildSizeBoxes
	One box by direction the symbol stretches in (ElementStretch), in mm of
	paper. Not for a symbol being placed: its size is set once it is.
*/
void ElementOptionsWidget::buildSizeBoxes()
{
	const ElementStretch stretch = m_element->elementData().m_stretch;
	if (stretch.isEmpty() || !m_element->diagram() || DiagramEventAddElement::placing(m_element)) {
		return;
	}
	const auto box = [this](const QString &name, const QString &label) {
		auto *made = new QDoubleSpinBox(this);
		made->setObjectName(name);
		made->setSuffix(tr(" mm"));
			//Typed: applied once the box is left or Enter pressed
		made->setKeyboardTracking(false);
		made->setCorrectionMode(QAbstractSpinBox::CorrectToNearestValue);
		made->installEventFilter(this);
		connect(made, &QDoubleSpinBox::valueChanged, m_size_timer, qOverload<>(&QTimer::start));
		connect(made, &QDoubleSpinBox::editingFinished, this, [this]() {
			if (m_size_timer->isActive()) applySize();
		});
			//One button for both boxes, beside the first
		if (m_size_button) {
			m_layout->addRow(label, made);
			return made;
		}
		m_size_button = new QToolButton(this);
		m_size_button->setObjectName(QStringLiteral("symbol_size_handles"));
		m_size_button->setIcon(QET::Icons::resize_image);
		m_size_button->setVisible(m_live_edit);
		connect(m_size_button, &QToolButton::clicked, this, &ElementOptionsWidget::showSizeHandles);
		auto *row = new QHBoxLayout();
		row->addWidget(made, 1);
		row->addWidget(m_size_button);
		m_layout->addRow(label, row);
		return made;
	};
	if (stretch.horizontal.isValid()) {
		m_width = box(QStringLiteral("symbol_width"), tr("Width:", "width of a symbol on the sheet"));
	}
	if (stretch.vertical.isValid()) {
		m_height = box(QStringLiteral("symbol_height"), tr("Height:", "height of a symbol on the sheet"));
	}
}

/**
	@brief ElementOptionsWidget::updateSizeBoxes
	Show the size the symbol has, in the module of the project: by two grid
	steps for the width, whose axis stays in place, by one for the height
*/
void ElementOptionsWidget::updateSizeBoxes()
{
	if (!m_width && !m_height) {
		return;
	}
	const Diagram *folio = m_element->diagram();
	const QETProject *project = folio ? folio->project() : nullptr;
	const ElementStretch stretch = m_element->elementData().m_stretch;
	const bool known = !StretchElementCommand::origin(m_element).isNull();
	const QSizeF shown = stretch.shownSize();
	const QSizeF least = stretch.allowed(QSizeF(0, 0)) + shown - stretch.size();

	const auto fill = [&](QDoubleSpinBox *box, qreal value, qreal minimum, qreal step, const QString &what) {
		if (!box) return;
		const QSignalBlocker blocker(box);
		const qreal step_mm = PidScale::pxToMm(step, project), value_mm = PidScale::pxToMm(value, project);
			//As many decimals as a size of this module has
		int decimals = 0;
		for (const qreal mm : {step_mm, value_mm})
			while (decimals < 2 && qAbs(mm * std::pow(10, decimals) - std::round(mm * std::pow(10, decimals))) > 0.001)
				++decimals;
		box->setDecimals(decimals);
		box->setRange(PidScale::pxToMm(minimum, project), 2000);
		box->setSingleStep(step_mm);
		box->setValue(value_mm);
		box->setEnabled(known && folio && !folio->isReadOnly());
		box->setToolTip(PidToolTip::wrapped(known
			? what + QLatin1Char('\n') + tr("By steps of %1 mm, so that what is connected stays on the grid.")
										  .arg(locale().toString(step_mm, 'g', 4))
			: StretchElementCommand::noOriginText()));
	};
	fill(m_width, shown.width(), least.width(), 2 * ElementStretch::grid,
		 tr("The width of the symbol on the sheet, before it is turned; not that of the real object. "
			"The axis of the symbol stays in place, what is connected follows."));
	fill(m_height, shown.height(), least.height(), ElementStretch::grid,
		 tr("The height of the symbol on the sheet, before it is turned; not that of the real object. "
			"The bottom of the symbol stays in place, what is connected follows."));
	m_size_button->setEnabled(known && folio && !folio->isReadOnly());
	m_size_button->setToolTip(PidToolTip::wrapped(known
		? tr("Change the size on the sheet, with handles around the symbol")
		: StretchElementCommand::noOriginText()));
}

/**
	@brief ElementOptionsWidget::showSizeHandles
	Show the handles which change the size on the folio. A size typed and not
	applied yet comes first: they start from it.
*/
void ElementOptionsWidget::showSizeHandles()
{
	if (m_size_timer->isActive()) {
		applySize();
	}
		//Last: the selection may change, and this panel with it
	ElementSizeHandles::start(m_element);
}

/**
	@brief ElementOptionsWidget::applySize
	Give the symbol the size of the boxes, with undo; a size it cannot take
	is refused with the reason, and the boxes show the one it has
*/
void ElementOptionsWidget::applySize()
{
	m_size_timer->stop();
	if (!m_element || !m_element->diagram() || (!m_width && !m_height)) {
		return;
	}
	const QETProject *project = m_element->diagram()->project();
	const ElementStretch stretch = m_element->elementData().m_stretch;
	const QSizeF shown(m_width ? PidScale::mmToPx(m_width->value(), project) : 0,
					   m_height ? PidScale::mmToPx(m_height->value(), project) : 0);
		//The box which was changed, for the bubble
	QDoubleSpinBox *changed = m_width && (!m_height || qAbs(shown.width() - stretch.shownSize().width()) > 0.1)
			? m_width : m_height;

	QString refusal;
	if (QUndoCommand *undo = StretchElementCommand::toSize(m_element, stretch.sizeFor(shown), &refusal)) {
		m_element->diagram()->undoStack().push(undo);
	}
		//Rounded, or refused
	updateSizeBoxes();
	if (!refusal.isEmpty()) {
		showRefusal(changed, refusal);
	}
}

void ElementOptionsWidget::showRefusal(QWidget *field, const QString &refusal)
{
	if (!field) {
		return;
	}
	QTimer::singleShot(100, field, [field, refusal]() {
		QToolTip::showText(field->mapToGlobal(QPoint(0, field->height())), PidToolTip::wrapped(refusal), field);
	});
}

/**
	@brief ElementOptionsWidget::symbolSizeChanged
	The boxes stay, one of them may have the keyboard: only what they show
	changes, with the types and the drawings of the lists
*/
void ElementOptionsWidget::symbolSizeChanged()
{
	if (!m_element) {
		return;
	}
	if (m_type) {
		const QSignalBlocker blocker(m_type);
		fillTypeList();
	}
	updateUi();
}

/**
	@brief ElementOptionsWidget::showLargeDrawings
	The drawings of the list shown at listIconSize(), the list closed keeping
	the height of the other fields: the delegate of an item view takes the
	size of the icons of the view, not of the list.
	@param list
*/
void ElementOptionsWidget::showLargeDrawings(QComboBox *list)
{
	list->setItemDelegate(new DrawingDelegate(list));
	list->view()->setIconSize(listIconSize());
}

/**
	@brief ElementOptionsWidget::fitPopup
	See the declaration
*/
void ElementOptionsWidget::fitPopup(QComboBox *list)
{
	list->view()->setMinimumWidth(list->view()->sizeHintForColumn(0)
								  + 2 * list->view()->frameWidth() + 4);
}

/**
	@brief ElementOptionsWidget::drawingIcon
	The symbol at @p location drawn with @p choices, at its own size (sharp
	once scaled to a list or a menu), from the library as from the project;
	black ink made light on a dark palette, as in the collections.
	@param location
	@param choices : the options chosen; the others at their defaults
	@param palette : the palette of the list or menu which shows it
	@return the icon, null when the symbol cannot be drawn
*/
QIcon ElementOptionsWidget::drawingIcon(const ElementsLocation &location,
										const ElementOptions::Choices &choices,
										const QPalette &palette)
{
		//Only the options of the symbol draw something: the others (the
		//status of works, those of another symbol) would make as many
		//drawings of the same thing
	ElementOptions options;
	options.fromXml(location.xml());
	ElementOptions::Choices own;
	for (const ElementOptions::Option &option : options.options()) {
		if (choices.contains(option.name)) {
			own.insert(option.name, choices.value(option.name));
		}
	}
	const QPixmap pixmap = ElementPictureFactory::instance()->pixmap(location, own);
	if (pixmap.isNull()) {
		return QIcon();
	}
	return QIcon(QET::Palette::forPalette(pixmap, palette));
}

/**
	@brief ElementOptionsWidget::valueToolTip
	See the declaration
*/
QString ElementOptionsWidget::valueToolTip(const ElementOptions::Value &value, const QString &option,
										   const Element *element)
{
	QStringList lines;
	const QString description = value.descriptions.name(QString()).trimmed();
	if (!description.isEmpty()) {
		lines << description;
	}
	const QString effect = PidDataOptions::choiceEffect(element, option, value.name);
	if (!effect.isEmpty()) {
		lines << effect;
	}
	return lines.join(QLatin1Char('\n'));
}

/**
	@brief ElementOptionsWidget::choose
	Give each of @p elements whose symbol offers the value @p value of the
	option @p option that value, as the list of the option does: a default
	is no choice. One undo step for them all.
	@param elements
	@param option : the name of an option
	@param value : the name of one of its values
	@param refusal : set to the reason when one of them cannot take it
	(ChangeElementOptionsCommand::refusal()), with its label when there are
	several: then none changes
	@return the undo command, nullptr when no element changes
*/
QUndoCommand *ElementOptionsWidget::choose(const QList<Element *> &elements,
										   const QString &option, const QString &value, QString *refusal)
{
	if (refusal) {
		refusal->clear();
	}
	auto *undo = new QUndoCommand();
	int changed = 0;
	for (Element *element : elements)
	{
		if (!element) {
			continue;
		}
		const ElementOptions &options = element->elementData().m_options;
		const ElementOptions::Option *offered = options.option(option);
			//Not on a symbol whose other options hide it (step 10-g-ter)
		if (!offered || !offered->hasValue(value) || !options.isOffered(option, element->resolvedOptions())) {
			continue;
		}
		ElementOptions::Choices choices = element->optionChoices();
		if (value == offered->default_value) {
			choices.remove(option);
		} else {
			choices.insert(option, value);
		}
		const QString why = ChangeElementOptionsCommand::refusal(element, choices);
		if (!why.isEmpty()) {
			if (refusal) {
				const QString label = element->actualLabel();
				*refusal = elements.size() == 1 ? why
						: tr("%1: %2", "a symbol of the selection: why it refuses an option")
						  .arg(label.isEmpty() ? element->name() : label, why);
			}
			delete undo;
			return nullptr;
		}
			//The data which follow the options with them (step 9a-bis)
		if (choices != element->optionChoices()) {
			PidDataOptions::optionsCommand(element, choices, undo);
			++changed;
		}
	}
	if (!changed) {
		delete undo;
		return nullptr;
	}
	undo->setText(tr("Change an option of %n element(s)", "undo text", changed));
	return undo;
}

/**
	@brief ElementOptionsWidget::sharedOptions
	See the declaration. Shared by the "Options" menu of the folio and the
	P&ID tab of several symbols (PidSelectionOptionsWidget).
	@param elements
	@return those options, none when @p elements is empty
*/
QList<ElementOptions::Option> ElementOptionsWidget::sharedOptions(const QList<Element *> &elements)
{
	QList<ElementOptions::Option> shared;
	if (elements.isEmpty()) {
		return shared;
	}
	QList<ElementOptions::Choices> resolved;
	for (const Element *element : elements) {
		resolved << element->resolvedOptions();
	}
	for (ElementOptions::Option option : elements.first()->elementData().m_options.options())
	{
			//Only when every element offers it: none whose other options
			//hide it (step 10-g-ter)
		bool offered = true;
		for (int i = 0 ; offered && i < elements.size() ; ++i) {
			offered = elements.at(i)->elementData().m_options.isOffered(option.name, resolved.at(i));
		}
		if (!offered) {
			continue;
		}
		const QString name = option.name;
		option.values.erase(std::remove_if(option.values.begin(), option.values.end(),
			[&elements, &name](const ElementOptions::Value &value) {
				return !std::all_of(elements.cbegin(), elements.cend(),
					[&name, &value](const Element *element) {
						const ElementOptions::Option *own = element->elementData().m_options.option(name);
						return own && own->hasValue(value.name);
					});
			}), option.values.end());
		if (option.values.size() >= 2) {
			shared << option;
		}
	}
	return shared;
}

/**
	@brief ElementOptionsWidget::typePicked
	Swap the symbol of the element for the type picked, with undo; the
	symbol being placed is swapped by its tool, without
	(DiagramEventAddElement::changeType(), step 9b-2e). This section is
	rebuilt with the new symbol: the swap waits for the list to be left.
	@param index : the line of the list
*/
void ElementOptionsWidget::typePicked(int index)
{
	if (!m_element || index < 0 || index >= m_types.size()) {
		return;
	}
	const ElementsLocation location = m_types.at(index);
	const ElementsLocation current = m_element->location();
		//The list shows the type the element has, until it has another
	{
		const QSignalBlocker blocker(m_type);
		m_type->setCurrentIndex(int(m_types.indexOf(current)));
	}
	if (location == current) {
		return;
	}
		//The tool outlives this section, which the panel makes again
	if (DiagramEventAddElement *tool = DiagramEventAddElement::placing(m_element)) {
		QPointer<DiagramEventAddElement> placing = tool;
		QTimer::singleShot(0, tool, [placing, location]() {
			if (placing) {
				placing->changeType(location);
			}
		});
		return;
	}
	QPointer<Element> element = m_element;
	QTimer::singleShot(0, element.data(), [element, location]() {
		if (element) {
			Element::changeType({element.data()}, location);
		}
	});
}

/**
	@brief ElementOptionsWidget::eventFilter
	The wheel never changes the type nor the size: the dock scrolls first
	when the field is not being edited (PropertiesEditorDockWidget), and the
	wheel stops here when it is.
*/
bool ElementOptionsWidget::eventFilter(QObject *watched, QEvent *event)
{
	if (event->type() == QEvent::Wheel && watched
		&& (watched == m_type || watched == m_width || watched == m_height)) {
		return true;
	}
	return AbstractElementPropertiesEditorWidget::eventFilter(watched, event);
}

/**
	@brief ElementOptionsWidget::updateUi
	Show in each list the value of its option for the element
*/
void ElementOptionsWidget::updateUi()
{
	if (!m_element) {
		return;
	}
	updateSizeBoxes();
	const ElementOptions::Choices resolved = m_element->resolvedOptions();
	const ElementsLocation location = m_element->location();
	for (const auto &pair : std::as_const(m_lists))
	{
			//An option the others hide is not offered (step 10-g-ter)
		m_layout->setRowVisible(pair.second,
								m_element->elementData().m_options.isOffered(pair.first, resolved));
		const QSignalBlocker blocker(pair.second);
		pair.second->setCurrentIndex(pair.second->findData(resolved.value(pair.first)));
			//Each value drawn with the other options as they are chosen,
			//with what it means and what choosing it does (step 9a-quinquies)
		const ElementOptions::Option *option = m_element->elementData().m_options.option(pair.first);
		for (int i = 0 ; i < pair.second->count() ; ++i) {
			const QString value = pair.second->itemData(i).toString();
			ElementOptions::Choices choices = resolved;
			choices.insert(pair.first, value);
			pair.second->setItemIcon(i, drawingIcon(location, choices, pair.second->palette()));
			QString tool_tip;
			for (const ElementOptions::Value &known : option ? option->values : QList<ElementOptions::Value>()) {
				if (known.name == value) {
					tool_tip = PidToolTip::wrapped(valueToolTip(known, pair.first, m_element.data()));
				}
			}
			pair.second->setItemData(i, tool_tip.isEmpty() ? QVariant() : QVariant(tool_tip), Qt::ToolTipRole);
				//The list closed: what the value it shows means
			if (i == pair.second->currentIndex()) {
				pair.second->setToolTip(tool_tip);
			}
		}
		fitPopup(pair.second);
	}
		//Each type drawn with the options of the element, as it would be
	if (m_type)
	{
		for (int i = 0 ; i < m_type->count() && i < m_types.size() ; ++i) {
			m_type->setItemIcon(i, drawingIcon(m_types.at(i), resolved, m_type->palette()));
		}
		fitPopup(m_type);
	}
	if (m_status)
	{
		const QSignalBlocker blocker(m_status);
		const QString status = m_element->optionChoices().value(PidStatus::option());
		for (int i = 0 ; i < m_status->count() ; ++i) {
			if (m_status->itemData(i).toString() == status) {
				m_status->setCurrentIndex(i);
			}
		}
	}
}

/**
	@brief ElementOptionsWidget::chosen
	@return the choices of the element with those of the lists: a value
	that is the default of its option is no choice
*/
ElementOptions::Choices ElementOptionsWidget::chosen() const
{
	if (!m_element) {
		return {};
	}
	ElementOptions::Choices choices = m_element->optionChoices();
	const ElementOptions &options = m_element->elementData().m_options;
	for (const auto &pair : m_lists)
	{
		const QString value = pair.second->currentData().toString();
		const ElementOptions::Option *option = options.option(pair.first);
		if (!option || value.isEmpty() || value == option->default_value) {
			choices.remove(pair.first);
		} else {
			choices.insert(pair.first, value);
		}
	}
	if (m_status)
	{
		const QString status = m_status->currentData().toString();
		if (status.isEmpty()) {
			choices.remove(PidStatus::option());
		} else {
			choices.insert(PidStatus::option(), status);
		}
	}
	return choices;
}

/**
	@brief ElementOptionsWidget::comboFor
	@param name : the name of an option
	@return its list, or nullptr
*/
QComboBox *ElementOptionsWidget::comboFor(const QString &name) const
{
	for (const auto &pair : m_lists) {
		if (pair.first == name) return pair.second;
	}
	return nullptr;
}

/**
	@brief ElementOptionsWidget::associatedUndo
	@return the undo command giving the element the choices of the lists, or
	nullptr when they are those it has, or are refused
*/
QUndoCommand *ElementOptionsWidget::associatedUndo() const
{
	if (!m_element || !ChangeElementOptionsCommand::refusal(m_element, chosen()).isEmpty()) {
		return nullptr;
	}
		//The data which follow the options with them, one undo step
		//(step 9a-bis)
	return PidDataOptions::optionsCommand(m_element, chosen());
}

/**
	@brief ElementOptionsWidget::apply
	Give the element the choices of the lists, with undo
*/
void ElementOptionsWidget::apply()
{
	if (!m_element || !m_element->diagram()) {
		return;
	}
		//The symbol being placed: set as it is, for every copy, no undo
		//(step 9b-2e)
	if (DiagramEventAddElement *tool = DiagramEventAddElement::placing(m_element)) {
		tool->tuneOptions(chosen());
		return;
	}
	const QString refusal = ChangeElementOptionsCommand::refusal(m_element, chosen());
	if (!refusal.isEmpty())
	{
			//The bubble under the list which was changed, showing again what
			//the element has
		QComboBox *changed = nullptr;
		const ElementOptions::Choices resolved = m_element->resolvedOptions();
		for (const auto &pair : std::as_const(m_lists)) {
			if (pair.second->currentData().toString() != resolved.value(pair.first)) {
				changed = pair.second;
			}
		}
		updateUi();
		showRefusal(changed, refusal);
		return;
	}
	if (QUndoCommand *undo = associatedUndo()) {
		m_element->diagram()->undoStack().push(undo);
	}
}

/**
	@brief ElementOptionsWidget::setLiveEdit
	A value picked is applied at once (apply()), live or not
	@param live_edit
	@return true: this tab can be live
*/
bool ElementOptionsWidget::setLiveEdit(bool live_edit)
{
	m_live_edit = live_edit;
	if (m_size_button) {
		m_size_button->setVisible(live_edit);
	}
	return true;
}

/**
	@brief ElementOptionsWidget::title
	@return the title of the tab
*/
QString ElementOptionsWidget::title() const
{
	return tr("Type and options");
}

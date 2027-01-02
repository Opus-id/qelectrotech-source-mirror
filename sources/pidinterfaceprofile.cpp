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
#include "pidinterfaceprofile.h"

#include "qetinformation.h"

#include <QSettings>

PidInterfaceProfile &PidInterfaceProfile::instance()
{
	static PidInterfaceProfile profile;
	return profile;
}

QString PidInterfaceProfile::settingsKey()
{
	return QStringLiteral("diagrameditor/interface_profile");
}

QString PidInterfaceProfile::word(Profile profile)
{
	switch (profile) {
		case Pid: return QStringLiteral("pid");
		case All: return QStringLiteral("all");
		case Electric: break;
	}
	return QStringLiteral("electric");
}

PidInterfaceProfile::Profile PidInterfaceProfile::fromWord(const QString &word)
{
	if (word == QLatin1String("pid")) return Pid;
	if (word == QLatin1String("all")) return All;
	return Electric;
}

PidInterfaceProfile::Profile &PidInterfaceProfile::cached()
{
	static Profile profile = Electric;
	return profile;
}

bool &PidInterfaceProfile::read()
{
	static bool done = false;
	return done;
}

PidInterfaceProfile::Profile PidInterfaceProfile::current()
{
	if (!read()) {
		cached() = fromWord(QSettings().value(settingsKey()).toString());
		read() = true;
	}
	return cached();
}

void PidInterfaceProfile::setCurrent(Profile profile)
{
	const Profile before = current();
	QSettings settings;
		//The default is not written: a computer which never chose a
		//profile has no key
	if (profile == Electric) {
		settings.remove(settingsKey());
	} else {
		settings.setValue(settingsKey(), word(profile));
	}
	cached() = profile;
	read() = true;
	if (profile != before) {
		emit instance().changed();
	}
}

void PidInterfaceProfile::reload()
{
	const Profile before = current();
	read() = false;
	if (current() != before) {
		emit instance().changed();
	}
}

QStringList PidInterfaceProfile::pidToolbars()
{
		//The "P&ID data" toolbar, pid_data, stays hidden: the panel of the
		//selection shows the next pipe (step 9b-2e)
	return {QStringLiteral("pid")};
}

QString PidInterfaceProfile::pidToolbarsShownKey()
{
		//Ends with "/state": kept on this computer with the state of the
		//window it goes with, out of a configuration file
		//(ConfigProfile::isLocalKey())
	return QStringLiteral("diagrameditor/pid_toolbars/state");
}

bool PidInterfaceProfile::showPidToolbarsOnce()
{
	if (!hidesElectric()) {
		return false;
	}
	QSettings settings;
	if (settings.value(pidToolbarsShownKey(), false).toBool()) {
		return false;
	}
	settings.setValue(pidToolbarsShownKey(), true);
	return true;
}

QList<PidInterfaceProfile::Family> PidInterfaceProfile::families()
{
	return {TerminalStrips, Cables, Devices, Wires, Relays, Designation,
			CabinetLayout, ElectricImports, ElectricLists};
}

QStringList PidInterfaceProfile::commandsOf(Family family)
{
	switch (family) {
		case TerminalStrips:
				//Edit menu: terminal plans and bridges; Project menu: the
				//labels and bridges shown on the strips, bridges joining the
				//potential, terminals of one label joined, joined terminals
				//as one circuit; Numbering and Lists menus
			return {QStringLiteral("diagrameditor.add_terminal_strip"),
					QStringLiteral("diagrameditor.add_bridge"),
					QStringLiteral("diagrameditor.terminal_strip_labels"),
					QStringLiteral("diagrameditor.terminal_strip_bridges"),
					QStringLiteral("diagrameditor.bridges_join_potential"),
					QStringLiteral("diagrameditor.terminals_join_by_label"),
					QStringLiteral("diagrameditor.joined_terminals_one_circuit"),
					QStringLiteral("diagrameditor.join_terminal"),
					QStringLiteral("diagrameditor.terminal_numbering"),
					QStringLiteral("diagrameditor.terminal_strip_dialog"),
					QStringLiteral("diagrameditor.terminal_strip_plugin")};
		case Cables:
			return {QStringLiteral("diagrameditor.add_cable"),
					QStringLiteral("diagrameditor.add_shield"),
					QStringLiteral("export_cable_list"),
					QStringLiteral("cable_numbering"),
					QStringLiteral("add_cable_list")};
		case Devices:
				//The Parts panel too: it places a part by its device type
			return {QStringLiteral("diagrameditor.add_generic_device"),
					QStringLiteral("diagrameditor.device_types"),
					QStringLiteral("diagrameditor.check_device_types"),
					QStringLiteral("diagrameditor.part_types"),
					QStringLiteral("parts_panel_dock_view")};
		case Wires:
				//A junction drawn as a dot (a P&ID has its tee symbol), the
				//Connections toolbar (corners and tees of wires), the colour
				//of a wire in one click (the colours of a P&ID are those of
				//its project), the conductor line of the automatic numbering
				//panel and the conductor tab of the project's numbering; the
				//commands of the Align toolbar for the wires that branch off
				//one another or lie on one another, the potential type of the
				//next wires
			return {QStringLiteral("diagrameditor.show_as_dot"),
					QStringLiteral("diagrameditor.straighten_branches"),
					QStringLiteral("diagrameditor.spread_branches"),
					QStringLiteral("diagrameditor.separate_wires"),
					QStringLiteral("diagrameditor.check_potential_types"),
					QStringLiteral("diagrameditor.check_open_wire_ends"),
					QStringLiteral("diagrameditor.export_conductor_names"),
					QStringLiteral("diagrameditor.wire_number_pattern"),
					QStringLiteral("connections"),
					QStringLiteral("widget:conductor_color"),
					QStringLiteral("widget:potential_type"),
					QStringLiteral("autonum_conductor")};
		case Relays:
			return {QStringLiteral("diagrameditor.contact_display")};
		case Designation:
			return {};
		case CabinetLayout:
			return {QStringLiteral("cabinet_layout_menu"),
					QStringLiteral("cabinet_layout_dock_view"),
					QStringLiteral("diagrameditor.place_on_cabinet_layout")};
		case ElectricImports:
				//File > Import, whose entries are all of them, the import of
				//manufacturer parts also in the collections
			return {QStringLiteral("import_splan"),
					QStringLiteral("import_wscad"),
					QStringLiteral("import_eplan_project"),
					QStringLiteral("import_fluidsim"),
					QStringLiteral("import_part"),
					QStringLiteral("import_macro_package"),
					QStringLiteral("import_menu"),
					QStringLiteral("import_edz")};
		case ElectricLists:
			return {QStringLiteral("add_plc_list"),
					QStringLiteral("add_device_list"),
					QStringLiteral("add_wiring_table"),
					QStringLiteral("add_signal_list"),
					QStringLiteral("diagrameditor.add_pin_table"),
					QStringLiteral("diagrameditor.export_label_lists"),
					QStringLiteral("diagrameditor.export_wiring_list"),
					QStringLiteral("diagrameditor.wiring_list_view")};
	}
	return {};
}

QStringList PidInterfaceProfile::hiddenCommands()
{
	QStringList commands;
	for (Family family : families())
		commands << commandsOf(family);
	return commands;
}

bool PidInterfaceProfile::shows(const QString &name)
{
	for (Family family : families())
		if (commandsOf(family).contains(name))
			return showsFamily(family);
	return true;
}

QStringList PidInterfaceProfile::checksOf(Family family)
{
	switch (family) {
		case TerminalStrips:
			return {QStringLiteral("TerminalBranches"),
					QStringLiteral("LooseTerminals"),
					QStringLiteral("ClampingPoints"),
					QStringLiteral("unwired_skip_strip_terminals")};
		case Cables:
			return {QStringLiteral("WireInTwoCables"),
					QStringLiteral("CableTargets"),
					QStringLiteral("CableCoreColors")};
		case Devices:
			return {QStringLiteral("DeviceTypes"),
					QStringLiteral("UnlabelledDevices"),
					QStringLiteral("PlcChannels"),
					QStringLiteral("PlcAddressTwice")};
		case Wires:
			return {QStringLiteral("PotentialTypes"),
					QStringLiteral("OpenWireEnds"),
					QStringLiteral("WiresPerTerminal"),
					QStringLiteral("SeveralNumbers"),
					QStringLiteral("ControlCircuit"),
					QStringLiteral("WireProtection"),
					QStringLiteral("ResidualCurrent"),
					QStringLiteral("MotorCircuits"),
					QStringLiteral("duplicates_signals_by_plant")};
		case Relays:
			return {QStringLiteral("unwired_skip_contacts"),
					QStringLiteral("part_number_skip_contacts"),
					QStringLiteral("UnlinkedContacts")};
		case Designation:
			return {QStringLiteral("duplicates_by_designation")};
		case CabinetLayout:
		case ElectricImports:
		case ElectricLists:
			break;
	}
	return {};
}

bool PidInterfaceProfile::showsCheck(const QString &id)
{
	for (Family family : families())
		for (const QString &check : checksOf(family))
			if (id == check || id.endsWith(QLatin1Char('_') + check) || id.endsWith(QLatin1Char('/') + check))
				return showsFamily(family);
	return true;
}

QStringList PidInterfaceProfile::electricInfoKeys()
{
	return {QETInformation::ELMT_TERMINAL_NUMBER,
			QETInformation::ELMT_DEVICE_TYPE,
			QETInformation::ELMT_VOLTAGE_RATING,
			QETInformation::ELMT_CURRENT_RATING,
			QETInformation::ELMT_RAIL_AXIS};
}

PidInterfaceProfile::Family PidInterfaceProfile::familyOfInfo(const QString &key)
{
	return key == QETInformation::ELMT_TERMINAL_NUMBER ? TerminalStrips : Devices;
}

bool PidInterfaceProfile::showsInfo(const QString &key, const QString &value)
{
	return !electricInfoKeys().contains(key)
			|| showsSetting(familyOfInfo(key), value.trimmed().isEmpty());
}

PidInterfaceProfile::Vocabulary PidInterfaceProfile::vocabulary()
{
	switch (current()) {
		case Pid: return PidWords;
		case All: return BothWords;
		case Electric: break;
	}
	return ElectricWords;
}

QString PidInterfaceProfile::text(const QString &electric, const QString &pid, const QString &all)
{
	switch (vocabulary()) {
		case PidWords: return pid;
		case BothWords: return all;
		case ElectricWords: break;
	}
	return electric;
}

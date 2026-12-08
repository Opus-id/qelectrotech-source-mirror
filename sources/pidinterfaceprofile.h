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
#ifndef PIDINTERFACEPROFILE_H
#define PIDINTERFACEPROFILE_H

#include <QObject>
#include <QString>
#include <QStringList>

/**
	@brief The PidInterfaceProfile class
	What the windows of QElectroTech show, chosen in Configure QElectroTech >
	General (step 9b-1 of the P&ID fork):
	- Electric, the default: everything, with the words of QElectroTech, as
	  it always was;
	- Pid: the commands which serve only the electrical diagrams are hidden,
	  never removed (terminal strips, cables, device types, PLC lists,
	  imports of electrical software...), and the labels which stand for the
	  wires speak of pipes and lines;
	- All: everything, the labels speaking of lines and conductors.
	A hidden command is hidden everywhere: in the menus, on every toolbar,
	those the user made too, in the command search, and its key does
	nothing. What a project holds is never changed by the profile, but for
	the texts of turned symbols of a new project (newProjectUprightTexts()).

	What serves only the electrical diagrams is sorted in families (terminal
	strips, cables, devices, wires and potentials...): the commands of each,
	commandsOf(), by the id they have in the shortcuts (ShortcutManager) or
	by their object name; the settings, tabs and fields of each ask
	showsFamily() or showsSetting() where they are made. A profile shows or
	hides whole families, and speaks one vocabulary().
*/
class PidInterfaceProfile : public QObject
{
		Q_OBJECT
	public:
		enum Profile { Electric, Pid, All };
			/// What serves only the electrical diagrams, family by family
		enum Family {
			TerminalStrips, ///< terminal strips, their bridges and plans, terminal numbers
			Cables,         ///< cables, their lists, numbering and texts
			Devices,        ///< device types, generic devices, parts, ratings
			Wires,          ///< wire defaults, potentials, wire ends, wire numbers, junctions
			Relays,         ///< contacts of a relay and the cross-references
			Designation,    ///< reference designation (IEC 81346), drawing standard
			CabinetLayout,  ///< the cabinet layout
			ElectricImports,///< imports of electrical and fluid power software, parts
			ElectricLists   ///< PLC, device, wiring and signal lists, labels
		};
			/// The words of the labels which stand for the wires
		enum Vocabulary { ElectricWords, PidWords, BothWords };

			/// The one object which says when the profile changes
		static PidInterfaceProfile &instance();

			/// The key of the settings which keeps the profile; no key for
			/// Electric. Out of the prefixes of ConfigProfile::partOf(), it is
			/// one of the "other settings" a configuration file carries
		static QString settingsKey();
			/// The word written in the settings for @p profile, and back
		static QString word(Profile profile);
		static Profile fromWord(const QString &word);

			/// The profile chosen, read from the settings the first time
		static Profile current();
			/// Choose @p profile: written in the settings, and changed() is
			/// emitted when it is another one
		static void setCurrent(Profile profile);
			/// Forget the profile read, so that the next current() reads the
			/// settings again (after a configuration file is loaded, in tests)
		static void reload();

			/// True when the profile hides the commands of the electrical
			/// diagrams: the P&ID profile
		static bool hidesElectric() { return current() == Pid; }

			/// Every family, in the order a page lists them
		static QList<Family> families();
			/// True when the profile shows the family @p family: every one
			/// but in the P&ID profile, which hides them all
		static bool showsFamily(Family family) { Q_UNUSED(family) return !hidesElectric(); }
			/// A setting of the family @p family shows when the family does,
			/// or when it is not at its default (@p at_default false): a
			/// setting which acts is never hidden, to be read and undone
		static bool showsSetting(Family family, bool at_default)
		{ return showsFamily(family) || !at_default; }

			/// The commands of the family @p family: ids of ShortcutManager
			/// ("diagrameditor.terminal_numbering"), object names of an action,
			/// a menu or a toolbar ("part_import_menu", "connections"), or
			/// ids of the toolbar widgets ("widget:conductor_color")
		static QStringList commandsOf(Family family);
			/// The commands of every family: those the P&ID profile hides
		static QStringList hiddenCommands();
			/// False when the profile hides the family of the command @p name;
			/// a command of no family always shows
		static bool shows(const QString &name);

			/// The checks of the family @p family: ids of ProjectCheck::id()
			/// ("PotentialTypes"), or the end of the key of a check option of
			/// CheckSettings::key() ("duplicates_by_designation")
		static QStringList checksOf(Family family);
			/// False when the profile hides the family of the check or check
			/// option @p id (a ProjectCheck::id() or a CheckSettings::key())
		static bool showsCheck(const QString &id);

			/// The information of an element which only an electrical
			/// diagram fills: the P&ID profile hides their rows while empty
		static QStringList electricInfoKeys();
			/// The family of the information @p key of electricInfoKeys()
		static Family familyOfInfo(const QString &key);
			/// False when the row of the information @p key holding @p value
			/// is hidden by the profile: an electrical one, empty, in the P&ID
			/// profile. A row which holds a value always shows, to be read
			/// and cleared
		static bool showsInfo(const QString &key, const QString &value);

			/// The words of the profile: those of QElectroTech in the Electric
			/// profile, pipes and lines in the P&ID one, lines and conductors
			/// in the All one
		static Vocabulary vocabulary();
			/// The text of a label which stands for the wires: @p electric
			/// (that of QElectroTech), @p pid or @p all, after vocabulary()
		static QString text(const QString &electric, const QString &pid, const QString &all);

			/// Whether a new project keeps the texts of its turned symbols
			/// horizontal: not in the P&ID profile, where an arrow or an
			/// off-page connector turned on a vertical frame keeps its text in
			/// the frame (decision of 24/11/2026); yes otherwise, as before
		static bool newProjectUprightTexts() { return current() != Pid; }
			/// Whether a new project takes the defaults of a process diagram:
			/// in the P&ID profile, the thinner line gives way at a crossing
			/// with a gap, a text moved away from its line has a leader with
			/// an arrow from 5 mm, and the time spent is not tracked (decision
			/// of 02/12/2026); otherwise as before
		static bool newProjectProcessDefaults() { return current() == Pid; }

			/// The object names of the toolbars of the P&ID the profile
			/// shows (step 9b-2a): the "P&ID" one; "P&ID data" stays hidden,
			/// shown by the user if wanted (step 9b-2e)
		static QStringList pidToolbars();
			/// Whether the toolbars of the P&ID, born hidden, are to be shown
			/// now: in the P&ID profile, the first time only. Answering true
			/// writes it in the settings: from then on each is shown or hidden
			/// by the user, as any toolbar (QMainWindow::saveState())
		static bool showPidToolbarsOnce();
			/// The key of the settings which says showPidToolbarsOnce() was
			/// done: kept on this computer, as the state of the window
		static QString pidToolbarsShownKey();

	signals:
			/// The profile has changed: the windows show and name their
			/// commands again
		void changed();

	private:
		PidInterfaceProfile() = default;
		static Profile &cached();
		static bool &read();
};

#endif // PIDINTERFACEPROFILE_H

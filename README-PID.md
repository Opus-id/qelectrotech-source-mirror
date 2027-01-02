# QElectroTech for P&ID drawings (experimental fork)

This branch, `pipe-medium`, is a **personal and experimental fork** of
[QElectroTech](https://qelectrotech.org) that adds what is needed to draw
**P&IDs** (piping and instrumentation diagrams), for example for water
treatment plants.

**It is not official.** Nothing here has been reviewed or accepted by the
QElectroTech maintainers. The idea is discussed in
[Discussion #1475](https://github.com/qelectrotech/qelectrotech-source-mirror/discussions/1475).
This branch is a proof of concept; no pull request is proposed for now.

## The approach

Following the suggestion made in #1475, a pipe is **not a new kind of
object**: it is an ordinary QElectroTech conductor that carries a
**medium**. Terminals and conductors carry the same medium:

- `electrical` -- the default, not written in the files: every existing
  symbol and project is read and saved exactly as before;
- `pipe` -- the nozzles of process symbols and the pipes between them;
- `signal` -- the signal terminals of instruments and actuators and the
  signal lines between them.

There is no medium for a drive shaft: a motor is drawn in its symbol, and
a mechanical link would be a type of signal line.

So a pipe gets, for free, what a wire already has: drawing, routing,
selection, undo, copy and paste, saving in `.qet`, `.qetz` and `.qetdb`
files, the project database. What only makes sense for a wire is left out
of a pipe (see below).

The earlier attempt, with a separate pipe class, is kept frozen under the
tag `pipe-connector-freeze-2026-11-03`.

## A first look

These pictures show C01, the reference P&ID of the DEXPI test cases
([DEXPI TrainingTestCases](https://gitlab.com/dexpi/TrainingTestCases),
CC BY 4.0), redrawn with this branch. The symbols were drawn for the fork,
*inspired by* ISO 10628-2, and are not published yet; the tags and codes
are those of the test case.

![C01 redrawn in QElectroTech](docs/pid/c01-folio.png)

*The folio: pipes colored after their fluid and drawn after their kind of
line, designations written from the data of the line, nozzles with their
names and sizes, instrument bubbles and their signal lines.*

![A detail of C01](docs/pid/c01-detail.png)

*A detail: a tank, a pump, a heat exchanger, valves with their fail
position, a reducer that writes its two sizes, a spec break, flow arrows,
insulated lines.*

![The window with nothing selected](docs/pid/ui-toolbars.png)

*The "P&ID" toolbar (pipe, designation, match and apply, linked bubble,
line end, a button for each folder of symbols) and, with nothing selected,
what the next pipe and the next symbol will be.*

![A pipe selected and its page in the properties panel](docs/pid/ui-pipe.png)

*A pipe selected: its designation, its data, its drawing, and the direction
of flow found from the symbols.*

![A tank selected and its P&ID tab](docs/pid/ui-symbol.png)

*A tank selected: the P&ID tab, with its type, its tag made of fields and
its nozzles.*

![The Select by criteria window](docs/pid/ui-select-by-criteria.png)

*Select by criteria: symbols by family, pipes by size, fluid, kind of
line.*

## In short

- **A pipe is a conductor** carrying the medium `pipe`; a signal line, the
  medium `signal`. An electrical project is read and saved byte for byte
  as before.
- **The data live on the pipe**: size (DN or outside diameter), fluid,
  material, piping class, pressure, line number, kind of line, insulation,
  double containment. They follow the line through valves and fittings, up
  to a reducer, a spec break or equipment.
- **A codification per project** (fluids, materials and their sizes, piping
  classes, functional units) and its presentation (colors, widths of lines,
  sizes of texts), imported from CSV files the company keeps; nothing is
  written in the code.
- **Symbols carry data**: type and options, a tag made of fields (unit,
  identifier, train, order), nozzles with a size and a connection,
  instruments that write their letters as ISA-5.1 does.
- **Drawing helps**: a pipe tool from and to empty places, a tee placed by
  a click on a pipe, magnets that put a valve on its line, symbols kept
  upright by one rule, the direction of flow found from the symbols.
- **Nothing is blocked, everything is signalled**: a size that differs, a
  line through a symbol, a flow in disagreement get an orange mark and a
  *Correct* menu.
- **Lists**: line list and equipment list made from the drawing, exported
  to a spreadsheet with the uuid of each symbol as its key.
- **A P&ID interface profile** with two P&ID toolbars; the menus of
  electrical work can be hidden.
- **Scale**: a P&ID at a module M of 2.0 mm, symbols counted in steps of
  the grid.

Every function, and what the files carry:
**[docs/pid/details.md](docs/pid/details.md)**.

## What is missing

- The direction of flow as data (a property of the line, checked against
  the symbols); the kind of a heat tracing (electrical, steam...).
- Off-page connectors of signal lines; the tag on the other side found by
  itself; *Copy to the other side*.
- A signal line ending in an empty place, or taken from a pipe where it
  has no symbol (an instrument tap, a junction, is placed on the pipe for
  now); equipment data tables.
- In the lists: the rank of the symbols of a line from upstream to
  downstream (each end says its side, no more); numbering the lines; data
  read back from a spreadsheet by QElectroTech itself (the lists go out,
  nothing comes in); a machine with several motors, each with its data.
- Piping classes beyond material, pressure and range of DN (wall
  thickness, connection, gasket, allowed valves), the pressure rating (PN)
  of the nozzles.
- Equipment that stretches beyond its width and height: nozzles added by
  hand, symbols set over a tank that follow it.
- Keeping the tags of an issued drawing set: once issued, a deleted tag
  should never be given again.
- Declaring options and conditions in the element editor (they are written
  by hand or by script for now, and kept by the editor).
- A page to choose, per profile, the families and commands shown, and
  profiles of a company read from a shared folder; a command hidden by
  the profile can still be run by a mouse gesture the user set.
- A library of P&ID symbols (symbols are drawn *inspired by* ISO 10628-2,
  never copied from it; none is published here).

## Read this before using it on real work

- The file format of these additions may change.
- The official QElectroTech opens a project of this fork, but shows a pipe
  as a wire and drops what it does not know when it saves it.

## Trying it

Build the branch as QElectroTech itself, following [INSTALL.md](INSTALL.md).
On Debian with Qt 6 and the KDE Frameworks of the system:

```bash
git clone https://github.com/Opus-id/qelectrotech-source-mirror.git
cd qelectrotech-source-mirror
git checkout pipe-medium
git submodule update --init --recursive
mkdir build && cd build
cmake .. -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_WITH_KF=ON -DBUILD_KF=OFF
cmake --build . --parallel
./qelectrotech
```

Then make a test symbol with two nozzles: in the element editor, add two
terminals and set their *Medium* to *Pipe (nozzle)*. Place two of them on a
folio and drag from a nozzle to the other.

## Licence

Same as QElectroTech: GNU GPL, version 2 or later (see `LICENSE`).

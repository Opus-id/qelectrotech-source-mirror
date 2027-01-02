# P&ID fork of QElectroTech: what it does, in detail

The reference of the `pipe-medium` branch: every function, then what the
files carry. The overview, the pictures and how to try it are in
[README-PID.md](../../README-PID.md).

## Contents

- [What works today](#what-works-today)
  - [Terminals](#terminals)
  - [Pipes](#pipes)
  - [Signal lines](#signal-lines)
  - [Sizes: the size lives on the pipe](#sizes-the-size-lives-on-the-pipe)
  - [Connections of the nozzles](#connections-of-the-nozzles)
  - [Symbols](#symbols)
  - [Scale and paper sizes](#scale-and-paper-sizes)
  - [What is reported](#what-is-reported)
  - [Interface profile](#interface-profile)
  - [The P&ID toolbars](#the-pid-toolbars)
  - [Windows of settings (not P&ID only)](#windows-of-settings-not-pid-only)
  - [Revision clouds and review notes (not P&ID only)](#revision-clouds-and-review-notes-not-pid-only)
- [What the files carry](#what-the-files-carry)

## What works today

### Terminals
- A terminal of a symbol may connect the `pipe` or `signal`
  medium (attribute `medium` of `<terminal>` in the `.elmt`, written only
  when it is not electrical).
- Element editor: a *Medium* list in the terminal properties. The stem of a
  terminal takes the color of its medium; *Type* and *Potential* are
  hidden for a non-electrical terminal; its name follows its medium (N1,
  N2… for nozzles, S1… for signals).
- A line joins two terminals of the **same medium**: any other is refused,
  by hand (red terminal, a tooltip says why), by the lasso, by automatic
  wiring and by a script. The one exception is the process connection,
  between an instrument and a free nozzle. A line of an older file which
  joins two media is kept as it is, and its terminal is marked.
- A nozzle takes **one** pipe: a branch is made with a tee symbol.
- **A junction** (a tee, a cross, an injection point, the tap of an
  instrument on a pipe: `pid_role` = `junction`) draws none of its lines. The folio draws one from the origin
  of the symbol to each nozzle, as the pipe of that nozzle: its width, its
  dashes, its colour. A nozzle without a pipe is drawn as the first pipe of
  the junction, else as a main line: a tee without its branch is printed
  too. The arrow head of an injection point, the only thing its symbol
  draws, takes the colour of the reagent line. In the collection, the
  thumbnail of a junction shows its lines.

### Pipes
- Drawn by dragging from a nozzle, as a wire; released near a free nozzle
  of the same medium (20 pixels of the screen), the pipe is caught by it.
- **Draw a pipe** tool (key `P`, *Edit > Add*, the *P&ID* toolbar, the
  context menu of the folio): a click near a free nozzle starts a pipe, a
  second click or the release of a drag near another one ends it. A click
  never picks nor moves a symbol, the free nozzles are marked, the tool
  stays on after each pipe; right click or Esc cancels, then quits. The
  context menu of a symbol offers *Draw a pipe from here*: the pipe starts
  at its free nozzle nearest to the click. Lasso (Ctrl + drag) around two
  nozzles: one pipe between them.
- **From or to an empty place**: when the project names a symbol of free
  end (*P&ID* page, *Connections* tab), a click of the tool in an empty
  place starts or ends the pipe there, with that symbol at its end. The
  preview is the route the pipe will take; an end within 10° of an axis of
  the start is set on it (Ctrl: no snap), and Space switches between a
  route in L and in S when an end is free. From an empty place to an
  empty place, Space goes round four routes (an L along the longer way
  first, an L the other way, an S, an S the other way); the status bar
  names the one shown. A pipe started or ended on a
  free end takes that line up: one pipe, its route and data kept. A drag
  from a free end does the same as the tool, ending on a nozzle or on
  another free end.
- **A tee placed by the tool**: when the project names a tee symbol, a
  click of the tool on a pipe, or a drag from a free nozzle released on
  it, places the tee there (on the grid, 2.5 mm at least from a nozzle),
  cuts that pipe and joins the branch, in one undo step. While the tool
  hovers a pipe, a circle shows where the tee will go, before the first
  click as while drawing.
- A conductor takes the medium
  of the terminal it starts from; other properties applied to it never
  change its medium. A file is read as it is: a conductor saved without a
  medium stays electrical.
- **No potential**: nothing goes from a pipe to the pipes or wires
  connected to it through the potential (numbering, shared properties,
  cables, bridges, search and replace…). What a line passes on has rules
  of its own (*Data that follow the line*, below).
- **No wire fields**: no wire number, no single-line symbols, definition
  mark, cable, wire color or section, voltage, bus or function.
- **Data of a pipe**: nominal diameter, fluid, material, flow, line
  number, piping class, nominal pressure, kind of line, spool, external
  finish, saved as `pid_…` attributes of the conductor, only those set.
  They go through `.qet`, `.qetz` and `.qetdb` files with no code of their
  own (checked by a round trip through a `.qetdb` file).
- **A page of its own** in the properties panel, and in the dialog a double
  click opens, in place of the page of a wire, in three sections
  (*Designation*, *Drawing*, *Other data*). Several pipes can be edited
  at once: only the field changed reaches them, in one undo step. The
  *Color* row tells where the color comes from (set by hand, status of
  works, automatic) and gives the automatic one back.
- **Data that follow the line**: a value set on the page of a pipe reaches
  its line in one undo step, and a message tells what was changed.
  Material, piping class and nominal pressure go through valves, tees and
  reducers, and stop at a **spec break** (a symbol of `pid_role` =
  `spec_break`) and at equipment. The fluid also goes through spec breaks;
  it stops at equipment and at a nozzle out of the run of a symbol (an
  injection point). The line number and the kind of line (main,
  secondary, auxiliary) go as the fluid, but through a tee or a cross only
  straight on, never into or out of the branch. The flow stops at every
  junction: a tee, a cross, an injection point. The insulation goes as the
  fluid, but stops at an insulation limit too. A new pipe takes what the
  line it joins has; the branch of a tee starts as a main line.
- **A piping class gives the line its material and its pressure**: the
  *Piping class* list of the page, before the material, offers the classes
  of the project (*Codification*, *Piping classes*). Choosing one gives the
  whole spec of the line, up to the spec breaks, its code, its material
  (the DN stays, the outside diameter follows, the usual questions) and its
  nominal pressure, in one undo step; they stay written on the pipes. A
  class with a range of DN offers the sizes of its range only; a size typed
  out of it takes the nearest one of the range. A pipe which goes against
  its class (material, pressure, a field left empty, a DN out of the range)
  gets the orange band, its tool tip and the panel say why, and *Correct*
  offers *Apply the class again*. The material and the pressure a class
  gives are shown greyed, their tool tip naming the class: to change them,
  change the class or remove it. On a mixed selection (the page, the
  toolbar, *Apply*), the pipes whose class fixes the value keep it, the
  others change, and it is said; the next pipe follows the same rule, and
  a DN its new class does not allow is removed from it, as the status bar
  says. A class changed in the settings changes
  no pipe already drawn: choosing it again puts them right. A class the
  project has not is free text, nothing is said; a project without classes
  types the class as before. Nothing new in the file.
- **A codification per project**: *Project > Import a P&ID codification*
  reads the codes of the fluids and materials from a CSV file the company
  keeps (lines `kind;code;name;family`); none is shipped. The page of a pipe
  offers them ("W01 – Raw water"), a pipe keeps the code, free text stays
  possible; what is typed is looked for anywhere in the code and the name
  ("water" offers "W01 – Raw water"). Saved in a `<pid_codification>` block, written only when there
  is one, in `.qet`, `.qetz` and `.qetdb` files.
  It is also edited in the *Codification* tab of the *P&ID* page of the
  project properties: fluids, materials and functional units in tables, a
  line added or removed, a CSV file imported or exported (codes, then
  colors and texts, for another project). A name changed touches no pipe; a
  code changed reaches the pipes and symbols bearing it in the same undo
  step; a code removed stays on them as free text, after a question; a code
  is unique in its list. The codes are kept in their natural order (W2
  before W10).
- **Colors set for the project**, in a *P&ID* page of the project properties
  or imported from the same CSV file (`fluid_color;family;#rrggbb`,
  `object_color;pipe;#rrggbb`). A pipe takes the color set on it, else that
  of the family of its fluid, else that of the pipes; a symbol takes that
  of its family of objects (`pid_family` attribute of the `.elmt`: only its
  ink changes, not the white that masks). The code knows no color of its
  own, what has none stays black, and a folio drawn without colors stays
  black too.
- **Valves and instruments take the color of their line** (box of the
  *Colors* tab, ticked by default; `symbols_follow_pipes="false"` written
  only when unticked): a symbol of the `valve` or `instrument` family with
  a pipe on a nozzle takes the color of its pipes when they all agree,
  else (or with no pipe) that of its family; a status of works comes
  first. Equipment never does; tees and ends of lines already did.
- **Defaults for new projects**: two buttons of the *P&ID* page,
  *Save as default codification* (codes of the fluids, materials and
  functional units, sizes of the materials, equal DN) and *Save as default
  presentation* (colors, texts, connections drawn, models of tags), saved
  apart. A new project starts from both; projects that already exist do
  not change.
- **A status of works** on pipes, signal lines and P&ID symbols: to be
  built, the default,
  existing and kept, to be demolished. Its color, set for the project,
  comes before any other. Chosen on the page of the object, or for a whole
  selection in its context menu, in one undo step. On a symbol it is kept
  with the options, in `.qet`, `.qetz` and `.qetdb` files.
- **Drawn after its kind of line** (ISO 10628-1): main line 1 mm,
  secondary 0.5 mm, auxiliary 0.5 mm dashed, in mm on paper at any module
  (with symbols at M = 2.0, 0.7 / 0.35 mm read better). **The kinds are a
  list of the project** (*Lines* tab of the *P&ID* page): a code, a name,
  a width in mm and a pattern among solid, dashes, short dashes and
  dash-dot, with a preview and *Back to the values of ISO 10628-1*; the
  three kinds of ISO are always there, other kinds can be added (CSV line
  `line_kind;L4;Buried;0.7;dash_dot`). A kind removed stays on its pipes,
  drawn as a main line and named *(not in the project)*. The lines of tees
  and crosses follow the width set; the thumbnails of the collection keep
  the values of ISO.
- A P&ID symbol placed or moved on a pipe always cuts it, whatever the
  button of automatic break of conductors says (wires and signal lines
  follow the button); a tee takes the pipe through its run and keeps its
  branch free.
- **Magnet of the nozzles**: a symbol placed or dragged with the mouse is
  caught (20 pixels of the screen; Ctrl: no magnet) by a free nozzle
  facing one of its own, by the free end of a pipe, which it takes, or by
  a connected nozzle when its own nozzle lies on that pipe. Two nozzles
  that touch get no pipe between them. Ctrl places freely: no magnet, and
  no grid when moving (QElectroTech keeps its grid when placing).
- **Magnet of the line**: a symbol of the line (a valve, a check valve, a
  reducer, a limit, a spec break, a flow arrow; a tee or a cross by its
  run), placed or dragged alone near a straight segment of a pipe (the
  same distance), comes onto its axis, both nozzles on the pipe, and the
  segment is lit green; it turns a quarter by itself if the segment goes
  the other way, and takes back its own way when moved off. On the line,
  Space turns it end for end. The whole run must fit on the segment and
  both its nozzles be free; the magnet of the nozzles comes first, Ctrl
  stops both, and equipment is never caught.
- **The top of a symbol up, or on the left**: a P&ID symbol has a top (the
  motor of a pump, the actuator of a valve). Lying, its top is up;
  standing, on the left, as a vertical text read from the bottom. While
  placing, Space makes it lie or stand; M reverses its direction of flow,
  the top staying where it is; F puts the top on the other side (a tee
  pointing down, an actuator short of room). On a line, Space reverses the
  direction too. The same keys do the same on a placed symbol, and
  *Rotate* follows the rule (*Rotate the group* does not); the status bar
  says what was done. The setting of QElectroTech that moves a
  designation to the left or above when placing leaves P&ID symbols
  alone.
- **Deleting an in-line symbol** joins its two pipes into one again, with
  the data of the pipe on its N1 side; the branch of a deleted tee goes
  with it. A pump, a blower or any symbol with two nozzles only, face to
  face, is joined again the same way, though no change of size goes
  through it; a size that differs at the far end is then marked, as
  anywhere else. An equipment with more nozzles (a tank, a heat exchanger)
  leaves each of its pipes on the free end of the project, where its
  nozzle was, route and data kept (without a free end set, its pipes go
  with it). A pipe picked along with the symbol goes as asked. A free end
  left alone by a deletion is removed too. An end of a line (an arrow, a
  vent, an off-page connector, a battery limit) deleted alone leaves its
  pipe on the free end of the project. One undo step.
- A pipe is picked over its drawn width, a little more when hovered.
- **Crossings**: the hops of the project (off by default) may let the
  thinner of two crossing lines give way (`hop="thinner"`; the vertical
  one when they are as thick), with an arc or a gap of 1 mm
  (`shape="gap"`), for wires, pipes and signal lines alike. The marks of a
  signal line are moved off a crossing, and a dashed line is drawn solid
  on either side of a gap (ISO 128-20). The hops of QElectroTech are
  unchanged.
- **The route is kept**: a symbol dropped on a pipe or a signal line cuts
  it where it lies, each piece keeping the route it had; deleting the
  symbol joins them again on that route. Wires are routed as before.
- **Dragging a segment** of a pipe stops 7.5 mm from the nozzle it leaves
  (a message in the status bar says so), and a line folded back on itself
  is routed anew; a detour drawn by hand stays on its side when a symbol
  moves. Dragged towards a long end segment, the segment shortens it
  instead of running back over it (wires keep their short exits).
- **A line through a symbol is signalled**: the part of a pipe or a signal
  line that enters a symbol and leaves it again is painted orange, and its
  tool tip names the symbol. Its ends, where it meets its own nozzles, do
  not count. *Correct* > *Redraw the line* (context menu of the line, or
  of the symbol: *Redraw the N lines*) gives it back its default route,
  as *Reset conductors* does, offered only when that route crosses no
  symbol any more.
- **Insulation and heat tracing** (the *Insulation* row of the page of a
  pipe): none, insulation, heat tracing, or both, with a free text
  (`Q 80`) the designation writes by `{insulation}`, and a box *Hatched
  mark in the middle*. Chosen on a pipe, they go to the whole line, in
  one undo step: through valves, reducers, tees (branch included), spec
  breaks and flow arrows, up to an insulation limit or equipment; a
  message tells how many other pipes changed. A new pipe (a branch drawn
  from a tee) takes the insulation of its line, as its fluid. A short
  stub is drawn where the insulated part of the line begins and ends: at
  equipment, a free end, an insulation limit (from its line across the
  pipe), or a valve or tee beyond which the pipe is not insulated the same
  way; nothing at a valve or a tee between two pipes alike. Insulation:
  two lines either side of the pipe, hatched; heat tracing: a dashed line
  beside it, always on the same side of the sheet, below a horizontal pipe
  and right of a vertical one; both: the dashed line in the hatched band. The length of the stubs (8 mm) and their
  colours (none: that of the pipe) are settings of the project (*P&ID*
  page, *Colors* tab; CSV lines `text_option;insulation_stub;8`,
  `object_color;insulation;#rrggbb`, `object_color;tracing;#rrggbb`).
  The mark in the middle goes on the longest segment, after the
  designation as it reads, its text on the other side of the pipe. An
  insulation limit (a symbol of `pid_role` = `insulation_limit`, a short
  line across the pipe) cuts a line where its insulation stops; the data
  of the line go through it, each side keeps its own insulation. Deleted,
  it no longer stops it: the insulated side gives its insulation to the
  whole line joined again (that of its N1 side when both are insulated,
  and a message says so). On the
  screen, on paper and in a PDF. *Select by criteria* finds the pipes by
  insulation and by its text.
- **Double containment pipe** (the *Jacket* rows of the page of a pipe,
  step 8r-1): the pipe runs in a jacket, "PTFE 4x6 in PVC Ø 63". The
  jacket has a material of the project and a size picked in the series of
  that material (an outside diameter for a material named by it, its DN
  kept with it). It goes to the whole line as the insulation does, up to a
  jacket limit (`pid_role` = `jacket_limit`, two short lines across the
  pipe) or equipment; a new pipe takes it; *(None)* takes it away. Two
  lines either side of the pipe, 1.5 mm from its axis, with the pattern of
  its kind of line and half its width, are drawn where the jacket begins
  and ends, as long as the stubs of an insulation, or along the whole pipe
  (box *Jacket along the whole pipe*, this pipe only). Insulated too: the
  hatched band goes around the jacket, 3 mm from the axis, a heat tracing
  between them. Their colour: `object_color;jacket;#rrggbb` (*Colors*
  tab), that of the pipe without one, that of a status of works first.
  The designation writes `{jacket}` (code of the material and size,
  `M05 Ø 63`) and `{jacket_name}` (its name, `PVC Ø 63`); a word after a
  colon comes first, `{jacket_name:in}` gives `in PVC Ø 63`; nothing
  without a jacket. The page says a jacket which is not larger than its
  pipe. A deleted jacket limit, off-page connectors and *Select by
  criteria* treat the jacket as the insulation.
- **Flow arrow** (a symbol of `pid_role` = `flow_arrow`, an open chevron):
  placed on a pipe as a valve, it is a mark on the line; the pipe is drawn
  through it and nothing stops there. A mark on the line (flow arrow,
  slope, spec break, insulation or jacket limit) takes the colour of the
  line marks (*Colors* tab), black without one, never that of its pipe.
- **Slope** (a symbol of `pid_role` = `slope`, a right triangle of 4 × 1
  steps of the grid, half a step above the line so that it is not
  read as a direction of flow): a mark on the line as the flow arrow, never
  a source of direction. Its *Slope* section takes the slope as free text
  (`5 mm/m`); filled the first time, it is written above the triangle,
  centred, at the size of the texts of the pipes; nothing when empty.
- **Direction of flow, found from the symbols**, never typed nor saved: the
  nozzles of flow arrows, check valves, pumps (and compressors) and the
  arrows of arrival and departure say where the fluid comes in and goes
  out (`pid_flow_role`). The direction goes through valves, reducers and
  symbols that touch, and through a chamber of two nozzles of an equipment
  (a side of a heat exchanger, `pid_chamber`), never through a vessel; it
  stops at other equipment. At a tee or a cross: when all the other
  nozzles come in, the last one goes out, and the reverse. An arrow of both
  ways (`both`) is for a line used both ways in turn (a closed sand filter
  washed backwards). The page of the pipe and its tool tip tell it: *from
  PC-01 (N2) to VC-03 (N1)*, *both ways*, *unknown*, or *disagreement
  (FL-01, CV-02)*. Pipes only.
- **Disagreement**: when two sources of a line do not go the same way (an
  arrow against a check valve, a tee where everything comes in), each
  symbol in cause gets an orange disc of 4 mm at its centre (on paper: see
  *What is reported*), and its tool tip names the sources against it.
- **Reverse the direction of the line** (context menu of a pipe or of a
  flow arrow): the flow arrows of the line are mirrored at once, each on
  the axis of its pipes, in one undo step; check valves, pumps and the
  arrow of both ways are never turned, and the command is offered only
  when the arrows then agree with them. On a line in disagreement it goes
  into a **Correct** submenu, with *Align the arrows of the line on this
  one* and *Reverse this arrow* on a flow arrow. *Correct* holds the
  proposals for what is signalled: nothing is ever done unasked, one undo
  step each. It also corrects sizes and reducers (*Sizes*, below), a line
  through a symbol (above) and a line on a hidden terminal (*Symbols*).
- **Arrival and departure arrows** mark the limits of the drawing for the
  main fluids (raw water coming in, treated water going out): an arrow
  with a tail, pointing the way of the flow, the pipe leaving its point
  for an arrival, ending at its tail for a departure. They give the
  direction of their line, as a pump, and are never turned by *Reverse*
  or *Correct*. A text of origin or destination is written under the arrow
  (the *Comment* section, below). They are not folio references.
- **Off-page connectors of a pipe**: a line going on another folio ends on
  a folio report of QElectroTech (`next_report` / `previous_report`) whose
  terminal is a nozzle, drawn as a cartouche pointing the way of the flow,
  its text inside: the service (`%{comment}`), *to* or *from* and the tag
  on the other side (`%{notes}`, typed), and the place of its twin, written
  by the formula of folio references of the project (`(folio %f)` for a
  P&ID). They are linked, and jump to each other, as any folio report. A
  line coming from or going to another supply (the client, another lot)
  ends on a **battery limit** instead: the same cartouche, a plain symbol
  with no twin. Linking two of them asks nothing of the potential: a
  pipe has none.
- **Each side of an off-page connector keeps the data of its own pipe**;
  nothing goes through it. They are compared: when they differ (size,
  material, piping class, nominal pressure, fluid, line number, kind of
  line, insulation, flow, status of works; filled on one side and empty on
  the other counts), or when the connector has no twin, an orange veil
  covers its cartouche, and its tool tip says why. The
  pipe of the twin is read from the project database when its folio is not
  built: nothing is built to compare. A battery limit is never marked.
- **Copy from the other side** (context menu of an off-page connector in
  disagreement, *Correct*): the pipe of the connector, on this folio, takes
  the data of the other side which are filled there and differ here, each
  as far as when typed on the page of the pipe (the material up to a spec
  break, the size up to a reducer, the status on this pipe only), in one
  undo step; what is filled here is never emptied, and a size which is not
  one of the material of the pipe is not copied. The status bar tells what
  was copied. The folio of the twin is not built.
- **Select by criteria…** (*Edit* menu, context menu of the folio): a
  window that stays open beside the folio, with a tree of boxes: symbols
  by family, symbol, functional unit or status; pipes by size, fluid,
  material, line number, piping class…; signal lines by type of signal or
  status. A branch appears only when an
  object bears the data, and has a *No size*, *No fluid*… box: the pipes
  without a size are found there. The search runs in the selection or in
  the whole folio and replaces, extends or reduces the selection;
  rectangles drawn on the folio while the window is open follow the same
  action.
- **Words**: a pipe and a signal line are never called conductors. The
  status bar names what the mouse points at (`Pipe W01-L · DN 100`,
  `Signal line: Pneumatic`), the undo captions count pipes and signal
  lines apart, and the labels that stand for wires, pipes and signal
  lines together say *lines and conductors* (selection filter,
  *Display > Show*, contexts of the shortcut bar). A wire is called a
  conductor as before.

### Signal lines
- A conductor drawn between two signal terminals is a **signal line**. It
  is not a pipe (no size, fluid nor material) and not a wire (no number, no
  potential, no wire fields), even when the signal is an electrical one.
- **Type of signal**: undefined (the default), pneumatic, electrical,
  hydraulic, capillary, guided electromagnetic, data link
  (`pid_signal_type`, written only when chosen). It stays on its line: it
  is never passed on to the lines connected to it.
- **Drawn after its type**: a thin line (0.25 mm on paper, or the width the
  project sets) in the color the
  project gives the signal lines (`object_color;signal;#rrggbb`), with the
  mark of its type repeated every 12 mm along each straight run, read from
  the bottom or from the right. The catalogue of eleven marks is fixed in
  the code (plain line, dashes, one to three oblique bars, the letter-like
  marks of the pneumatic, electrical and hydraulic signals, cross, wave,
  circle). **Which mark each type takes is set for the project** (*Signal
  lines* tab of the *P&ID* page, CSV line `signal_mark;type;mark`); by
  default the mark ISO 14617 gives the type, else that of ANSI/ISA-5.1.
- **Drawn with the tool of the pipes** (key `P`): a click near a signal
  terminal starts a signal line, a click near a signal terminal of another
  symbol ends it, with the same magnet. `T` (Shift + `T` backwards) turns
  the type of signal of the lines drawn; the preview shows its mark. The
  context menu of a symbol offers *Draw a signal line from here*. But for
  a process connection (below), a signal line ends at a signal terminal,
  and a signal terminal takes several lines (that of a closure, one).
- **Process connection** (the line from the process to an instrument
  bubble), drawn in one gesture with the same tool: from a signal terminal
  while the type is *Process connection*, to a free nozzle or a free end;
  or from a free nozzle or a free end to a signal terminal, whatever the
  type. On a free nozzle (equipment, valve, tee...) the line ends on the
  nozzle itself, which takes no pipe any more. A free end (the line ends on
  nothing) is closed by the **blind flange** set for the project (*P&ID*
  page, *Connections*, CSV line `tool_symbol;blind_flange;…`), placed where
  the free end was, and the line leaves from its signal terminal; the
  status bar says so when the line did not end with a flange. A blind
  flange placed this way goes with the pipe it closes; one placed by hand
  stays. One undo step.
- **Closures** (blind flange, dished end, cap: `pid_role="closure"`): the
  signal terminal of a closure takes one line, a process connection,
  whatever the type the tool draws or a drag gives; another type is
  refused there. A closure deleted alone leaves its line open again: the
  free end of the project where it was, the pipe and its data kept, its
  process connection gone with it (without a free end set, the pipe goes
  too, as before).
- **An end of a line turns by itself**: a symbol of the pipe family with
  one free nozzle (free end, arrow, vent, closure...) dropped or moved
  with its nozzle on a free end turns the same way and takes the line on;
  on a free nozzle of another symbol, it turns to face it, the two
  touching. Another symbol facing away from a free end is only placed:
  the line is never lost.
- **A page of its own** in the properties panel, and in the dialog a double
  click opens: type of signal and status of works, for one signal line or
  several, in one undo step.
- **Status of works** as on a pipe (`pid_status`): its color comes before
  that of the signal lines.
- A tee is never placed on a signal line: the tool says why.

### Sizes: the size lives on the pipe
- The way of working: draw, connect, place the fittings, **size at the
  end**. The size belongs to the pipe; the valves and fittings on it follow.
- The **DN is the size of the line**, on every pipe (`pid_dn`). A material
  named by its outside diameter, as a plastic, also gives the pipe its
  outside diameter to the tenth (`pid_od`, Ø 110, Ø 88,9); the material
  chooses what is written on the drawing. Files always write a point; the
  project chooses the decimal separator shown (*P&ID* page, *Texts* tab),
  whatever the computer.
- Each material of the codification has its **list of sizes** (*Materials*
  tab, CSV line `size;M04;125;100`): an outside diameter and the DN of the
  flange it fits for a plastic, a DN (and an outside diameter if wanted)
  for a metal. When a DN has several outside diameters, one may be the
  default. **Equal DN** are set for the project (`dn_equal;60;65`): a cast
  iron DN 60 and a steel DN 65 are the same size; without a material, such
  a size is written `DN 60/65`.
- The page of a pipe has one size field: a DN or an outside diameter is
  typed, the other is found in the list of its material, with a question
  when there are several (its answer can be kept as the default). When the
  material changes, the DN is kept and the outside diameter found again. A
  size out of the list of its material is marked by an orange band under
  the pipe.
- **Inline symbols have no size of their own**: the nozzles of a valve
  (`pid_inline`, its two nozzles) or of a tee (`pid_run="N1 N2 N3"`)
  follow their pipe; their size field is greyed, in
  the *Nozzles* section of the *P&ID* tab as in the element editor. A
  change made on the page of a pipe goes through them, and through
  nozzles that touch with no pipe between them, in one undo step, each
  material taking it as it has it (DN 60 for a cast iron). It stops at
  equipment and at reducers.
- **The branch of a tee has a size of its own**: the size goes through a
  tee or a cross straight on only, as the line number. A reducing tee is
  one tee, DN 25 on a DN 50 line, with no reducer and no mark; a change of
  DN on the line leaves its branches as they are. A pipe drawn from the
  branch starts with the size of the line (an equal tee until told
  otherwise), unless the nozzle at its other end has a size.
- Equipment, instruments and **reducers** have sizes of their own: given in
  the symbol (the element editor chooses DN or Ø beside the field) and
  changed on a placed symbol in the *Nozzles* section of its *P&ID* tab
  (`<pid_nozzles>` block of `<element>`, written only when set; undoable).
  A reducer (`pid_role` = `reducer`) is where the size of the line
  changes: a size typed on one of its sides resizes that line in the same
  undo step. A `.qetdb` file keeps a size given on a placed symbol, as
  it keeps the options.
- A size fills what is empty and never replaces a value: a new pipe
  without a size takes that of its nozzle, once. A size typed on a nozzle
  of an equipment, or brought by *Change type*, fills the pipes without a
  size of its line, up to a reducer, an equipment or a sized pipe, in one
  undo step. So does a new pipe which takes the size of its nozzle,
  however it is made (the tool, a drag, a free end taken up or closed,
  automatic connection), in the undo step of its gesture, without a
  question; opening, pasting or cutting never does.
- A difference is marked without being blocked: an orange diamond in front
  of the pipe, and a tooltip (a reducer with the same size
  on both sides too). No reducer is ever inserted unasked.
- **Correct a size** (context menu of the pipe or of the symbol, *Correct*,
  one undo step each): on a nozzle with a size of its own, *Give DN 80 to
  the line* (as far as when typed on the page of the pipe; not offered
  when the size is not one of the material of the line) and *Give DN 100
  to the nozzle N1*; on a valve between two sizes, or under an orange band
  of a size out of the series, *Change the line to DN …* for the two sizes
  around it. The end nearest the click is the one corrected.
- **Insert a reducer here** (*Correct*, on a diamond between exactly two
  sizes): when the project names a reducer symbol (*Connections* tab,
  CSV line `tool_symbol;reducer;…`), it is placed 10 mm from the nozzle
  (nearer, down to one step of the grid, on a short segment), its large
  side towards the large size (mirrored if needed), the pipe cut, route
  and data kept, in one undo step. Without such a symbol, no entry.
- A reducer may name its large side (`pid_large`, *Large side* list of the
  element editor): laid the wrong way, its two nozzles are marked and the
  tooltip says so; nothing is turned nor blocked unasked: *Correct* >
  *Reverse the reducer* mirrors it on the axis of its pipes, which go over
  to the nozzle in front, its own sizes swapped, in one undo step.
- **A reducer writes its two sizes** where its label goes, when it has no
  label of its own: `100×80`, `Ø 125×110` (the sign once), `Ø 110×DN 80`
  when they differ, joined by the separator of the project as typed,
  without a space (`×` by default; `80/50`, `80x50`; *Between the two
  sizes of a reducer*, tab *Texts*), in the order of the drawing (left first, or
  the way the vertical texts read), kept up to date; nothing while a side
  has no size. On screen and on paper only: the file keeps an empty label,
  and a label typed takes its place. Box *Write the sizes of the reducers*
  of the *Texts* tab, ticked by default (`reducer_sizes="false"` written
  only when unticked; CSV line `text_option;reducer_sizes;false`); their
  size is that of the fittings (CSV line `text_size;pipe;…`).
- The size of a nozzle is shown with its name, when terminal names are
  shown and the project shows the sizes; the word `DN` can be left out
  (*Texts* tab). Both are written 1 mm from the end of the nozzle, along its
  pipe and clear of the mark of its connection: the name above and the
  size below a horizontal pipe, their letters 3 mm from its axis; beside
  a vertical one, upright or turned
  as the project keeps the texts of rotated elements horizontal or not.
  Turned, they read as the texts of the symbol: from the bottom, or from
  the top on a symbol turned a quarter clockwise unless the vertical texts
  of the symbols read from the bottom (setting of the computer, or of the
  project: see the labels).

### Connections of the nozzles
- Each nozzle has a kind of connection: flange (the default, not written),
  plain end, socket (to glue, to weld or with a gasket: the material of the
  pipe tells them apart), pipe thread, butt weld, grooved or quick coupling
  (`pid_connection` attribute of `<terminal>` in the
  `.elmt`, changed on a placed symbol in the *Nozzles* section of its
  *P&ID* tab, in the same undo step as its size). The list is fixed in the
  code.
- A nozzle may also say that its connection is **not specified**
  (`unspecified`, first in the lists): that of a symbol which is no piece
  of its own (a tee, a reducer, a mark on the line, the arrow at the end
  of a line, an off-page connector), or of a piece whose connection is not
  known yet. It is never drawn, whatever the project draws and whatever
  its placed symbol asks; the pipe brings nothing there; it takes any
  size; it has no box in the *Connections* tab. The flange stays the
  default. To draw flanges on a placed tee, give its nozzles *Flange* in
  its *Nozzles* section. A project made before keeps its copy of the
  symbols until *Project* > *Update symbols* > *Update elements from the collections*.
- In that section the nozzles are listed by name (N10 after N9), and a
  chain button above each column (connection, size, drawing of the
  connection) keeps the nozzles of the symbol alike: the first one gives
  its value. A link is undone only by a click, and stays
  undone (`same_connection`, `same_size`, `same_mark` = `false` on
  `<pid_nozzles>`).
- The connection limits the kind of size: a flange or a quick coupling
  takes a DN, a pipe thread inches, the others a DN or an outside diameter
  (not specified: any of the three).
  When the connection changes, a size it allows is kept, else it is
  converted when there is one answer, else it is removed and said.
- A pipe thread is sized in inches (`pid_thread="1 1/2"`), shown `G 1"1/2`,
  and typed as `G 1"1/2`, `1"1/2`, `3/4"` or `1-1/2`. A fixed table (the
  usual one of EN 10255, 1/8" = DN 6 to 6" = DN 150, shown in two rows,
  *Thread* and *DN*, in the *Connections* tab of the *P&ID* page) joins
  inches to DN:
  for the orange diamond, and for a new pipe, which takes the DN of its
  threaded nozzle (a pipe is never sized in inches).
- The folio shows the size (`DN 100`, `Ø 110`, `G 1"1/2`) and draws the
  connection at the end of the nozzle (flange, socket…), for the kinds of
  connections and the families of symbols the project chooses
  (*Connections* tab); the connection is also named in the tooltip of the
  nozzle.
- How it is drawn: a flange is a line across the pipe, 1 mm from the side
  of a valve or at the end of the nozzle of an equipment. The pipe brings
  its own part, in its own color: its flange 1 mm further (the
  counter-flange), its socket around a plain end (drawn with the
  sockets), its grooved end in the collar, the other half of a quick
  coupling. A butt weld is a dot. Two symbols joined nozzle to nozzle
  draw nothing between them. A spec break is transparent: the pipe draws
  the part that answers the symbol on the other side. A pipe begins at
  its nozzle: the square end of a thick line never shows behind it, in
  the symbol. The element editor draws the mark of the connection chosen
  on the nozzle, in the colour of the nozzle.

### Symbols
- **A *P&ID* tab** in the properties panel of a placed P&ID symbol, first
  and open by default, in sections: *Type and options*, *Tag*, *Line*,
  *Nozzles*, each shown when it applies. An electrical symbol has no such
  tab.
- **The *Line* section** of a symbol of the line (a valve, an inline
  instrument, a spec break, a reducer) with a pipe on it: line number,
  fluid, piping class, material, DN, PN, written on the pipes on both
  sides, with the rules, messages and reach of the page of a pipe, in one
  undo step. The symbol keeps nothing. Read only: the two sizes of a
  reducer (`DN 100 / DN 80`, the large side first), the class, material
  and PN on each side of a spec break. The *Nozzles* section of a reducer
  that names its large side says *Large side* and *Small side*.
- **Change type**: right-click a placed symbol, *Change type* lists the
  symbols of the same collection folder that have the same size, hotspot
  and terminals (name, place, direction and medium: two terminals may
  share a place when they face apart), and through which the lines go
  the same way: the same run, a reducer for a reducer, a spec break for a
  spec break, a closure for a closure. A tee, whose branch is of the line, is never offered for an
  injection point, whose reagent is not. The symbol is swapped in place,
  keeping its position, information and connections; undoable. A generic
  symbol (a valve, a pump) can be placed first and made precise later. A
  P&ID symbol keeps its texts (its tag) and takes the identifier of the new
  symbol. The *Type* list of the *P&ID* tab does the same; both show a
  thumbnail of each symbol.
- **Symbols that play a role for the lines** (`pid_role`, chosen in the
  *Piping* block of the element editor, with the family, the run and the
  large side): a reducer, a free end, a spec break, a junction, a closure
  (blind flange, dished end, cap: its signal terminal takes the process
  connection). Any symbol of the `pipe` family with one nozzle takes the
  free end of a line and follows its size.
- **Tags made of fields**: a P&ID symbol may give the identifier of its
  type (`prefix` attribute of `<definition>`, e.g. `PC`). A placed
  equipment or valve has a *Tag* section in its *P&ID* tab: functional
  unit (picked in the list of the project, or typed: "lift" offers
  "U01 – Lifting", what is typed being looked for anywhere in the code and
  the name, as for the letters of an instrument), train and order,
  saved as information of the element. The model of its family in the
  project, for instance `{unit} {id} {train}{order:2}`, makes its label
  (`U01 PC 105`); `\n`
  starts a new line. A text after the colon of a field is written before
  it only when it is filled: `{unit} {id} {order:2}{train:-}` writes
  `U01 PC 05-A`, and `U01 PC 05` without a train. The trains are numbers
  or letters, as the *Models* section of the *Texts* tab says (*Trains*).
  In numbers, a model showing `{train}` writes 0 for a tag without train,
  so that all tags have as many digits; `{train:-}` never does. In
  letters, the train is one letter, put in capitals (`a` and `A` are the
  same train), and a 0 written before reads as no train. The label
  follows a change of model or of type, and a label held twice in the
  project is told (the same fields and the same text: two families whose
  models write them differently never clash). Equipments and instruments
  are counted apart (a pump `PC`, a controller `PC`): a new order skips
  one whose tag another family already writes. Without a model, the label
  is typed by hand as before.
  The functional unit is the plant of QElectroTech (the `=` of IEC 81346,
  the *Plant* field of the *Informations* tab), the one the symbol holds
  itself: a symbol placed has none, it is given afterwards, to one symbol
  or to a selection (*Plant* in the panel of several symbols), and it does
  not change when the symbol is moved. The plant of the structure box
  around the symbol, else of its folio, is only offered first in the list
  of the *Tag* section, never taken by itself; so is the unit of its
  nearest neighbour along the pipes (through valves and symbols that
  touch, up to equipment; for a bubble, by its process connection), its
  tool tip saying whose it is. However the plant changes
  (the *Tag* section, the *Informations* tab, the panel of several
  symbols, renaming or copying a plant in *Plants and locations*, a
  script, an undo), the label follows; opening a file never changes one.
  A code of unit changed in the codification renames the plant the same
  way, title blocks and structure boxes included, in one undo step
  (renaming a plant in *Plants and locations* leaves the list of the
  codification as it is: rename a unit there). A valve has its unit, as
  any symbol. In a project showing the reference designation (short or
  full), a symbol whose model writes `{unit}` shows its label alone
  (`U01 PC 101`, never `=U01-U01 PC 101`).
  The label of a turned symbol follows the project: when it keeps the
  texts of rotated elements horizontal, the label stays level, beside an
  upright line rather than across it (its near edge as far from the line
  as under the symbol upright), its middle on its place when the symbol
  is turned half a turn; else it turns with the symbol. It is never upside
  down, and reads from the bottom if the vertical texts of the symbols do:
  a setting of each computer, which the *Texts* tab of the *P&ID* page may
  set for the project instead, so that it looks the same everywhere (*Read
  from the bottom* or *Read as the symbol is turned*; `vertical_texts` in
  the block, CSV line `text_option;vertical_texts;from_bottom`). The file
  is the same either way.
  The identifier is a code of the project: a list of its codification
  gives each P&ID symbol its own, by the name of its file (*Identifiers*
  tab of the codes, CSV line `identifier;pump_centrifugal;PC`), so that
  one library serves several codifications. A symbol the list has not
  takes the identifier of its symbol file (`prefix`), else of its folder,
  as before; an electrical symbol never takes one from the list. A symbol
  takes it when it is placed or its type changed; a list changed later
  changes no tag by itself: select the symbols, then *Apply the
  identifiers* in the *P&ID tag* of the selection (one undo step).
  The functional units come with the codification of the project (CSV line
  `unit;U01;Lifting`), the models with its presentation (CSV line
  `tag_model;equipment;...`) or are typed in the *Models* section of the
  *Texts* tab of the *P&ID* page, where *Insert a field* lists the fields
  of each family and an example shows what the model makes.
- **Tags of valves** (step 10-f): besides the model of the valves, one for
  the manual valves, the controlled valves (a driven actuator: motor,
  general actuator — an empty circle, when the energy is not told —,
  diaphragm, piston, solenoid; a key box is manual) and the safety valves, each empty one being that of the valves. A valve writes
  its item code (`{component}`) and the DN of its pipes (`{dn}`):
  `{component}-{dn}` gives `66KL21-80`, which several valves hold: a tag
  whose model has no order is never a duplicate. A controlled valve joined
  by a signal line to one bubble takes its first letter and V, its unit,
  train and order (`PICSA 4712.02` gives `PV 4712.02`) and follows it;
  letters typed on the valve stop that, a valve whose line goes keeps its
  tag, and opening a file changes none.
- **Tags of a selection**: when several symbols are selected, those whose
  family has a model get a *P&ID tag* frame above the panel of
  QElectroTech, in the properties panel and in *Edit the selected item*:
  the functional unit (their plant), the train, and *Number*, which gives
  the symbols without a number the next numbers of the project, folio by
  folio, then from left to right and from top to bottom. *Number again the
  symbols which already have a number* frees theirs first; the instruments
  of one loop keep a number in common. Giving the unit numbers nothing;
  each change is one undo step. In a mixed selection the frame says how
  many symbols it reaches. *Apply the identifiers* is there too (above).
- **Tags held twice** are reported, never refused: a tag is held once in
  the whole project, the folios not built included (read from the project
  database, not built for it). Two tags are the same when their unit,
  identifier, train and order are (`05` is 5) and their text is; the
  instruments of one loop share their number (`PT 105`, `PIC 105`), a
  symbol without a number is never compared, nor an off-page connector,
  and a label typed by hand is compared by its text. Each symbol in cause
  gets an orange veil behind the text of its tag (on its drawing when it
  shows none), and its tool tip says where the others are. *Correct* >
  *Give the next number (U01 PC 106)* puts it right, in one undo step.
  *Project* > *Check* > *Find duplicate signals and components...* lists them too,
  over the whole project.
- **Letters of an instrument**: an instrument bubble may be any instrument,
  so its *Tag* section asks its letters of identification (`PT`, `LIC`),
  typed in capitals, instead of the identifier of its symbol; they take the
  place of `{id}` in the model. The letters the project uses are offered
  while they are typed: a list of the codification, *Instrument letters*
  (CSV line `letters;PT;Pressure transmitter`), a help only.
  The bubble writes its tag in two texts, as ANSI/ISA-5.1 (annex B.3.1)
  does: the letters in its upper half, the rest of the tag (the model
  without `{id}`) in its lower half. `U01 LIT 102` stays one label, in the
  order of the bill of materials, and is drawn `LIT` above `U01 102`.
  Two information a text field can show, never saved, do it (*Tag,
  identifier (letters)* and *Tag, without its identifier*); without a
  model, the first line of the label typed by hand goes above. Both texts
  are parts of the label: they take its colour and the size of its
  category.
  Turned or mirrored, a bubble turns its two texts with it, even in a
  project keeping the texts of rotated elements horizontal (no level place
  fits in a turned oval): never upside down, read from the bottom when the
  vertical texts are, the letters always first. Draw its signal lines from the
  terminal on the side wanted instead.
- **Tags numbered automatically**: the order is one more than the highest
  held by the same functional unit, identifier and train in the project
  (a number freed below it is not given again; no counter is saved, the
  project is read each time). The *Tag* section fills an empty order as soon
  as the unit is there, and *Next number* gives it on demand; an order
  typed is never changed. When the model shows the train, a numbered tag
  always has one (0 for none). A pasted copy whose tag is taken gets the
  next order (a cut and paste keeps its own).
  Instruments are numbered by loop, as ANSI/ISA-5.1 (annex A) does: in
  series by default, one sequence for all of them whatever their letters
  (PT 105 and PIC 105 are the loop 105); in parallel when the presentation
  says so (`tag_option;instrument_numbering;parallel`), one sequence for
  each measured variable, their first letter. A loop copied whole gets one
  new number. Equipment and valves keep a sequence of their own.
- **Data of a symbol, declared by the project**: QElectroTech knows no
  field such as the power of a pump. The codification of the project
  declares them by class of symbol (`pid_class`), one line of its file for
  each: `data;pump blower;power;Rated power;kW;number`, then for a list
  its values, `data;pump;starter;Starter;;list;direct|soft starter|drive`
  (kinds: `text`, `number`, `list`, `yes_no`; a last field may keep the
  name DEXPI gives it). A *Data* section of the *P&ID* tab then has one
  line for each, named in clear, with its unit. Nothing new is stored: a
  value is an information of the placed symbol named `pid_` then the name
  (`pid_power`), exactly as a custom property of QElectroTech, written only
  when filled, which a text of the symbol can show (`%{pid_power}`) and
  *Change type* keeps. The *Informations* tab no longer shows the `pid_`
  rows of a P&ID symbol (an electrical element keeps them all); a filled
  one the project does not declare is shown in *Data* under its key, never
  hidden. One datum is known by its name, as papers given to others hang
  on it: the standby, `pid_standby`. A symbol is no standby (nothing
  written), an installed standby (`installed`: connected, in the list of
  motors, out of the power in service) or a spare kept in its crate
  (`spare`: drawn, not connected, out of the list of motors, in the
  quantity to buy). The project says which classes have it and how it is
  named (`data;pump blower;standby;Standby`); its values are fixed, shown
  in clear in a list, never typed. A symbol said a spare kept in its
  crate gets a text saying so, placed under it in the same change (one
  undo takes both back): a text of the element as any other, which is
  moved or deleted; it shows nothing when the symbol is a spare no more,
  and is there again when it is one again. What it writes is a setting of
  the presentation (`text_option;spare_text;IN CRATE`; none: the name of
  the value in the language of QElectroTech). An installed standby writes
  nothing. The text shows an information which is never stored,
  `pid_standby_text`, which the texts of a symbol may use too
  (`%{pid_standby_text}`). No editor of these declarations yet:
  they come from the file of codes.
- **Two speeds**: no standard has a sign for a motor with two speeds, so
  the option `speed` of a drive at `two_speeds` draws nothing; the symbol
  writes it instead, as a spare does: a text placed right of the drive
  (the motor, or the gearbox on the axis), level with its middle, in the
  same change as the option, or at once for a symbol placed with two
  speeds. It shows `pid_speed_text`, never stored, empty while the speed
  is fixed or variable. What it writes is a setting of the presentation
  (`text_option;two_speeds_text;2V`; none: `2S`, translated).
- **Safety valves and fail positions** (step 10-f-2): the set pressure of
  a safety valve, typed in its *Tag* section, places under its tag one
  text of two lines, `P = 6 barg` and `DN = 25/50` (the DN of its
  nozzles, inlet then outlet), which follows the pipes. A controlled
  valve shows where it goes on loss of energy as the project says: the
  arrow on its stem (the default), its text right of the stem (`F.C.`,
  `F.O.`, `F.L.`), both, or nothing; every valve follows at once. The
  text is placed as soon as a fail position is chosen, empty while the
  project draws the arrow alone. The words are settings of the
  presentation (page *P&ID*, *Texts* tab).
- **Line designation**: the model of the lines in the presentation of the
  project (CSV line `tag_model;line;{fluid} {size} {material}`, or the
  *Models* section of the *Texts* tab) puts the
  data of a pipe together: `{fluid}`, `{line_number}`, `{material}`,
  `{piping_class}`, `{pn}`, `{flow}`, `{size}` as drawn (`DN 100`,
  `Ø 110`, `DN ?` when it has none) and `{dn}`, the number alone;
  `{fluid_name}` and `{material_name}` write the names the codification
  gives the codes (the code when it has none). A pipe
  shows it when *Show the designation on the folio* is ticked in its page
  (none by default): above a horizontal pipe, on the left of a vertical one
  read from the bottom, in the middle of its longest segment; it can be
  moved by hand, not typed, and follows any change of the data or of the
  model. It is saved as the text of the conductor. Its size is set in the
  *Texts* tab (*Designations of the lines*). A symbol dropped on the pipe
  leaves it written once: on the longest piece, or where it was if it was
  moved.
- **Colour of the labels and of the designations**: two rows of the
  *Texts* tab, each with the colour of its object (the symbol, the pipe)
  or a fixed colour, black by default (`label_ink` and `designation_ink`
  in the block, `object` or a colour, written only when not the default;
  CSV lines `text_option;label_ink;object`). The former `colored_labels`
  is read for both. A folio drawn in black keeps black labels.
- **Texts moved away from their line** (wires and pipes alike): the main
  page of the project properties may tie a text moved by hand further
  than a distance (5 mm proposed) to its line by a thin leader line of
  its colour, drawn to where the text stands unmoved (the middle of the
  longest segment), with a plain end or an arrow (both stopped 0.5 mm
  short of the line) or a dot (`<text_leaders
  distance="5" end="dot"/>`, written only when on: none by default, a
  dot being a junction on an electrical diagram). *Put the texts back in
  their place* (context menu) gives the texts of the selected
  lines the place their line gives them, path left as it is; undoable.
  A Ctrl+click on the text of a line adds it to the selection, or takes
  it out, as on the other texts (a Ctrl+drag still places it off the
  grid).
- **A *Comment* section** in the *P&ID* tab of a symbol which shows its
  comment (an arrow of arrival or departure, an off-page connector): a
  field of several lines (Enter starts a new line, Tab goes on), applied
  when it is left, the same as *Comment* in the *Information* tab; an
  off-page connector adds *Tag on the other side*. One undo step. QElectroTech
  now replaces `%{notes}` and the other fields added lately to the
  information of an element in a composed text. *Change type* adds to
  the symbol the texts of the new one it lacks.
- **Thumbnails**: in the collection, the thumbnail of a P&ID symbol is
  square and framed on its drawing; the ends of a line show a short pipe
  at their nozzle, which tells an arrival from a departure.
- The entries the fork adds to the context menu have icons, following the
  rules of QElectroTech (`ico/README.md`).
- **Create similar**: right-click a placed symbol, *Create similar* starts
  the usual placement mode with the same symbol, options, status of works
  and rotation. Device information is not copied; a P&ID tag takes the
  same functional unit and train, and the next order at each drop.
  Automatic connections apply as usual.
- **Mirror**: a P&ID symbol (one with a nozzle or a signal terminal) is
  mirrored on its folio about its hotspot, on the axis of its line, as it
  is rotated: a valve with a handwheel turned upside down stays on its
  line and its pipes stay straight. An electrical symbol keeps its centre
  where it was, as before.
- **Pipes follow a turned or mirrored symbol**: a valve, a flow arrow, the
  run of a tee or a cross, or a symbol with two nozzles only face to face
  (a pump), mirrored or turned by a half (two quarter turns), would leave
  its pipes running back through it: in each pair of opposite nozzles,
  the pipes go over to the other nozzles when fewer of them then run back
  through the symbol, in the same undo step; as many either way, they
  stay (a valve at the top of a U turned by a quarter). The route drawn
  is kept when the new nozzle stands where the first one stood. A quarter
  turn of a straight line changes nothing; a line in L that now leaves
  behind the symbol is taken by the other nozzle. The
  branch of a tee keeps its pipe, even when it then runs back through the
  tee, as does any nozzle of an equipment with more than two; a pair drawn
  the wrong way round before the turn, or a pipe which turns with both its
  ends, stays. Pipes only: wires and signal lines stay where they are.
- **Ends and corners of lines**: the element editor can draw the ends of a
  line round or flat and its corners round, mitred or bevelled (`line-cap`
  and `line-join` in the style of a part; nothing written for the default).
- **Letters drawn with lines stay readable**: a line, a polygon, an arc, an
  ellipse or a rectangle of a symbol may carry `readable="x,y"`, a pivot in
  the coordinates of the symbol (the M of a motor: the centre of its
  circle). An element that mirrors or turns its symbol never mirrors these
  parts, and draws them as a vertical text is, about the pivot, which goes
  where the symbol puts it: level when the symbol lies or is upside down,
  read from bottom to top when it stands. Always, whatever the project
  does with the texts of turned symbols. The parts of one pivot make one
  letter; the shape that carries it and the arrow of a variation are not
  marked, they follow the symbol. The DXF export writes them as
  drawn (such a symbol, once turned or mirrored, is written in full, not as
  a block); the element editor keeps the attribute and draws the part as
  it is. Lines, unlike a text, come out the same in every export and on
  every computer. A QElectroTech that does not know the attribute draws the
  part with its symbol.
- **Symbols with options**: a symbol may declare options (an `<options>`
  block, each option with named values and a default) and draw some parts
  only for some values (`show_if` attribute). Example: one pump symbol
  with a *speed* option (fixed, variable, two speeds) instead of three
  symbols; with it, the driven machines of the library the fork is tried
  with (pumps, compressors, blowers, conveyors) have a `motor` option
  (electric, combustion engine), a `gear` option (none, gearbox, variable
  gearbox) and a `reversible` one, their drawings inspired by ISO 10628-2
  and ISO 14617. Conditions separated by ";" must all hold; lists of them
  separated by "|" are alternatives (`show_if="command=motor|limit_switches=true"`:
  the signal terminal of a valve, shown with an automatic actuator or with
  limit switches). An option may carry `show_if` too: it is offered only
  when the other options say so (a handwheel, a positioner, a fail
  position on an automatic actuator only). While they do not, its list is
  hidden in the *Type and options* section, the *Options* submenu offers it
  only when every symbol selected does, *Correct* never proposes it, and it
  draws as its default; the choice made for it is forgotten with the
  change that hides it, in the same undo step (also by *Change type*), so
  that it comes back at its default. The text it had placed (the fail
  position of a valve) goes in the same step, put back where it was by
  the undo; *None* chosen while the option is offered keeps it, empty. The element editor shows such a symbol case by case: its
  bar *Options preview* has a list of the values of each option (none for
  an option the values picked hide), and
  hides the parts of the other cases (only on screen; the file keeps
  them all). A terminal may depend on the options too: the signal
  terminal of a valve is shown, and takes a signal line, for an automatic
  actuator only; it stays a terminal of the symbol (*Change type* keeps
  it). A choice which would hide a terminal with a line is **refused**,
  with the reason in a bubble, in the section, in the submenu and for
  several symbols at once (none changes if one refuses); *Correct* and
  *Change type* do not offer it. Not when the terminal shown in its place
  replaces it (`replaces` attribute of `<terminal>`, either way): the line
  then moves to that one, routed as when the symbol moves, in the same
  undo step (an oval bubble takes the lines of the round one), never when
  a file is opened. A file from before opens as it is: a hidden terminal
  a line still holds is marked, an orange stem with an orange disc of
  3 mm, and a line in its tool tip. *Correct*, on the
  symbol or on that line, offers *Set Actuator to Motor* (one entry per
  value of a single option which shows the terminal again without hiding
  another one that holds a line) and *Delete the line of the hidden
  terminal*.
  A placed symbol saves its choices in its `<element>`
  block, only when it has some; they are chosen in the *Type and options*
  section of its *P&ID* tab or in the *Options* submenu of its context
  menu (undoable) and kept by *Change type*. A `.qetdb` file
  keeps them too (rows of the project database, see below). A project may give an option of a family of P&ID symbols
  a value of its own (the oval bubbles of a plant: *instrument*, *shape*,
  *oval*), in the *Symbols* tab of its *P&ID* page or from a placed symbol
  (*Options*, *Make these choices the defaults of the project*): a symbol
  placed new from the collection or by a tool takes it, written in its own
  choices, so that a symbol placed before, a copy and *Change type* keep
  theirs.
- **Another width and height for a placed symbol**: a symbol with a
  `<stretch>` block (a tank, a basin, a vessel with dished heads) has the
  boxes *Width* and *Height* in its *Type and options* section, in mm on
  paper; its axis and its bottom stay in place, the width goes by two grid
  steps and the height by one. *Change the size*, in its context menu and
  beside these boxes, shows eight handles on the folio: the side opposite
  to the one dragged stays in place. The nozzles keep their relative place,
  on the grid and on the outline, and their pipes follow; dished heads keep
  their height, a nozzle and a manhole their size, and no text is
  stretched. A size at which two nozzles would meet is refused, and so is
  an option which would show two of them again in one place. What is set
  over the symbol (an agitator) does not follow.
  The project keeps a copy of the symbol at each size used, so the official
  QElectroTech draws it as it is. *Update elements from the collections*,
  the element editor and an import make the copies again from the symbol
  they come from, each at its size; *Clean project* keeps that symbol as
  long as a copy is used. A symbol stretched has no other type to change
  to.
- **Patterns repeated by a symbol which stretches**: the plates of a lamella
  pack, the diffusers of an aeration ramp, the nozzles of a filter floor. A
  longer symbol has more of them, at the same step and the same size, what
  is left of the length shared between both ends; a shorter one has fewer.
  A body which leans, as the lamella pack, keeps its slope at any height.

### Scale and paper sizes
- A P&ID project is in millimetres, with the **module M** of QElectroTech
  (project properties): what one grid step of 10 drawing units is on paper.
  **2.0 mm suits a P&ID.** The symbols of the P&ID collection are counted in
  grid steps, every terminal on the grid and on the outline of its symbol:
  a valve, a check valve, a tee 2 × 1 steps (4 × 2 mm at M = 2.0); a pump or
  another rotating machine a circle of 4 steps (8 mm) with a neck of one
  step to each nozzle; an instrument bubble 4 steps high, 4 (round) or 6
  (oval) wide. They are right at any module.
- What is set in mm keeps its size on paper whatever the module: the widths
  of the kinds of line, of the signal lines and of the lines of the symbols
  (*Normal*, *Strong*), the stubs of insulation, the leader lines. What
  belongs to the drawing (marks of connection, magnets, the free ends)
  follows the module, as the symbols. Changing the module redraws the folios.
- Text sizes are in points of the drawing: at M = 2.0 a size of 7.5 points
  comes out as 6 points would at the old 4 units per mm (multiply by
  2.5 / M). For instance, at M = 2.0: 7.5 points for the nozzles, 8.75 for
  the fittings, the lines and the instruments, 10 for the valves, 12.5 for
  the equipment (CSV lines `text_size;nozzle;7.5`...).
- The default of a new folio is set in the project properties, *New sheet*.
- The *P&ID* page of the project properties sets the size of the tags of
  equipment, valves, instruments and fittings (*Labels of fittings*, the
  `pipe` family: reducers, tees...), of the names and diameters of the
  nozzles (none set: the size of the symbol) and of the line designations, and whether those of the
  nozzles are printed and exported.

### What is reported
- The fork reports and never refuses: a size which differs, a line drawn
  over a symbol, directions of flow which disagree, a tag held twice, a
  line on a hidden terminal, an off-page connector whose pipes differ.
  Each is an orange mark with a tool tip which says why, and most have an
  entry under *Correct* in the context menu.
- These marks are always drawn on the screen. On paper, in a PDF and in an
  image they are drawn only when *Draw what is reported* is ticked in the
  print or the export window (unticked by default, remembered); never in
  a DXF, from the command line nor by the script server. The rings of the
  free nozzles go with *Draw terminals*, as before.

### Interface profile
- *Configure QElectroTech*, *General*, at the top: *Interface profile*,
  a setting of the computer, applied when the window is closed with OK,
  without a restart, and carried by *Save the configuration as...* (part
  *Other settings*). *Electrical* (the default) shows QElectroTech as it
  has always been; *P&ID* hides what serves electrical diagrams only;
  *Show everything* hides nothing.
- What is hidden is never removed: menus, toolbars (also those the user
  made), *Search a command*, keyboard shortcuts, project checks, pages and
  tabs of the windows of settings (terminal strip page, cable numbering,
  *Conductor*, *Cross references* and *Potential types* of *New sheet*,
  the conductor frame of a folio...), electrical fields of a symbol. These
  are sorted in families (terminal strips, cables, devices, wires, relays,
  designation, cabinet layout, electrical imports, electrical lists); a
  test fails when a command of the program is in no family, so that a new
  command of QElectroTech is sorted when it comes.
- A setting or a field which acts stays shown, to be read or set back: an
  IEC 81346 designation, a drawing standard, a rated voltage typed in.
- Words follow the profile: *P&ID* says pipes and lines (*Line crossings*,
  the *Terminals* tab of a symbol titled *Connections*), *Electrical* keeps
  the words of QElectroTech, *Show everything* names both.
- A project created under the *P&ID* profile starts from process
  settings: texts of rotated symbols turn with them, a line crossing is a
  gap in the thinner line, a leader line starts at 5 mm and ends in an
  arrow, time spent is not tracked. A project already saved keeps its own.

### The P&ID toolbars
- **The "P&ID" toolbar**, shown in the *P&ID* profile: *Draw a pipe*,
  *Designation*, *Select by criteria*, *Match*, *Apply*, *Linked bubble*,
  *Line end*, then a button for each folder of symbols. The *Add* toolbar
  is that of QElectroTech again. A second toolbar, *P&ID data* (hidden by
  default), holds the lists of the next pipe.
- **What comes next**: with nothing selected, the *Selection properties*
  panel shows the *Next pipe* (a preview of the line as the folio will
  draw it; fluid, piping class, material, diameter, nominal pressure,
  kind of line) and the *Next symbol* (its functional unit). Kept for the
  open project during the session, never written in the file. A pipe
  drawn takes the next pipe; a symbol placed takes the unit, without a
  number. A tool comes before the selection: while a symbol is being
  placed, the panel shows the *Symbol to place* (type and options, tag,
  nozzles), carried to each copy of the series, and its *Type* list
  changes the symbol being placed.
- **Which value wins**: the line a new pipe joins, then the size of its
  nozzle, then the next pipe, then the size of an equal tee. A difference
  is told, never changed: a bubble for a pipe drawn or a tee dropped
  (*Fluid of the line: EU; next pipe: EB.*), the status bar for a pipe
  joined automatically.
- **The lists also act on a selection**: the title says what is selected
  (*Selection: 3 pipes, 1 symbol*), a list shows the common value or
  stays empty when they differ, a choice reaches them all in one undo
  step; a list that does not apply is greyed (the DN of a reducer).
- **Match** (also Alt + click with *Draw a pipe* or *Apply*): a click on a
  pipe, or on a symbol of its line, copies its six data, and the unit of a
  tagged symbol, into the next pipe; on a reducer or a spec break, the
  side nearest the click. **Apply**: a click on a pipe or a symbol gives
  it the next pipe (class, material, PN, DN, fluid, kind of line; its unit
  to a symbol), each as far as when typed on the page of a pipe, in one
  undo step; the DN of a reducer and the spec of a spec break are left.
- **A button for each folder of symbols**: the context menu of a folder of
  the *Collections* panel, *Buttons of the P&ID toolbar: this folder*,
  gives a button to each of its subfolders holding a symbol. A click places
  the last symbol placed from that folder (else the first), its arrow
  lists the symbols. A button is hidden by its context menu (*Hide "…"*)
  or in the window *Families shown…*; the folders hidden are kept on the
  computer, and a folder added later is shown.
- **Designation**: a click on a pipe writes its designation where clicked
  (above it or on its left, kept in its segment); a click on a pipe
  showing it, or on the designation, removes it. One undo step per click;
  the other pipes of the line are left as they are.
- **Linked bubble**: a click on a target, then one where the bubble goes:
  the bubble of the project (*Connections* tab) is placed and joined. On
  a pipe, an instrument tap is placed where clicked and the process
  connection drawn from it; on a free tap or a free end, a process
  connection; on a free signal terminal (an actuator, an inline
  instrument, a motor), a signal line. Space between the two clicks makes
  the bubble stand or lie.
- **Line end**: a button with an arrow. A click on a free end of a pipe
  places the last kind used (the arrow offers an arrow, an off-page
  connector, a battery limit), as an arrival or a departure after the
  direction of flow when it is known, else after the way the pipe was
  drawn (its end is a departure). The six symbols are set in the *Line
  ends* group of the *Connections* tab. An off-page connector placed this
  way is not linked yet.

### Windows of settings (not P&ID only)
- In *Project properties* and *Configure QElectroTech*, each page scrolls
  by itself, the list on the left staying still: a short page no longer
  scrolls because a long one is in the same window. The tabs of *General*,
  *New project* / *New folio* and of the *P&ID* page scroll each on its
  own, the buttons under them always in sight. The icons of the list are
  48 pixels.
- *Ask for a backup copy when a project is opened* (*Configure
  QElectroTech*, *General*, *Projects* tab, ticked by default): the
  question asked at each opening can be turned off, there or by its box
  *Do not ask again*. The progress window no longer stays behind it.
- Seven pages of these windows have a new icon, drawn in the style of the
  keyboard page (general settings, printing, shortcut bar, mouse gestures,
  toolbars and their contents, 3D mouse).
- *Delay before a tool tip shows* (*Configure QElectroTech*, *General*,
  *Appearance*: short, 0.7 s as before; long, 1.5 s; very long, 3 s), a
  setting of the computer: read at once by a beginner, the tool tips no
  longer hide the drawing from someone who goes by quickly. The tool tips
  the fork writes are cut into lines of 70 characters at most.
- The mouse wheel over a list, a number field or a slider of these
  windows scrolls the page, as in the *Selection properties* panel; after
  a click in the field, it changes the value.

### Revision clouds and review notes (not P&ID only)
- Two tools of the *Add* bar draw a cloud of arcs around what changed: a
  rectangle in two clicks, or, with `Space` after the first click, a free
  outline closed by a double click. A *revision cloud* takes the index of
  the last revision of the project (*Project properties*, *Revisions*),
  written in a small triangle beside it; another index is chosen in its
  properties, or typed. The title block is never changed by it. A *review
  note* asks for its comment as soon as it is drawn (cancelled: nothing
  is placed) and takes the name of the user of the computer and the date
  of the day, in the short format of the system as a title block writes
  it (so does a revision added to the project's list); its comment is written beside it, the reply of the drafter
  under it after an arrow, its author, date and state in its tool tip. A
  note marked *Done* stays in place, greyed out, until it is deleted.
- Each cloud is a shape: moved, copied, rotated, grouped, deleted as one;
  its text moves alone, in one undo step. An older QElectroTech reads it as
  a plain rectangle or polygon (and loses its data if it saves it).
- Revision clouds are always printed and exported. Review notes are drawn
  on the screen, on paper and in an export only when *Draw the review notes*
  is ticked (print and export windows, unticked by default).
- New clouds take a colour per kind (*Configure QElectroTech*, *General*:
  black for revisions, red for review notes, by default); each cloud keeps
  its own, which its properties change.
- *Project > Reports* has two lists of them, to CSV or PDF, read without
  building the folios: *Revision clouds* (index, date and description of
  that revision in the project's list, sheet, title of the sheet; by
  revision, the latest first, an index the list does not hold last) and
  *Review notes* (sheet, comment, author, date, state, reply; those to do
  first, then by sheet and date, a date read when written `2026-11-28` or
  `28/11/2026`). A double click on a row does not open the folio.
- *Project properties*, *Revisions*: *Move up* and *Move down* change the
  order of the revisions, the latest last.

**Checks**: every step has its tests, and the example projects of
QElectroTech are saved byte for byte as by master.

## What the files carry

Every P&ID addition is written only when it is set, so a file without one
is saved as by master. A name added for the P&ID starts with `pid_`; what
is inside a `pid_` block keeps short names. `medium` keeps its name, and
the additions that are not P&ID-only keep plain names (`prefix`,
`<options>`, `show_if`, `replaces`, `readable`, `line-cap` / `line-join`,
`<text_leaders>`, the `thinner` and `gap` of `<wire_crossings>`, the
attributes of a cloud on its `<shape>`). Booleans are `true` /
`false`.

| Where | Name | Values | Default | Written when |
|---|---|---|---|---|
| `.elmt`, `<definition>` | `pid_family` | `equipment`, `valve`, `instrument`, `pipe` | none: not a P&ID symbol | the symbol has a family |
| `.elmt`, `<definition>` | `pid_class` | one word, free (`pump`, `tank`, `valve`) | none | the symbol says what kind of object it is, whatever its file is called (line *Class* of the *Piping* block of the element editor); the equipment list gives it |
| `.elmt`, `<definition>` | `pid_inline` | `true` | a line does not run through it | a line runs through its two nozzles (valve) |
| `.elmt`, `<definition>` | `pid_run` | names of nozzles, space separated (`N1 N2 N3`) | the two nozzles of a `pid_inline` symbol | a tee or a three-way valve |
| `.elmt`, `<definition>` | `pid_role` | `reducer`, `free_end`, `spec_break`, `junction`, `closure`, `insulation_limit`, `jacket_limit`, `flow_arrow`, `slope` | none | the symbol plays that role for the lines |
| `.elmt`, `<definition>` | `pid_large` | name of a nozzle (`N1`) | none: the way of the reducer is not checked | a reducer names its large side; a large side smaller than the other one is marked |
| `.elmt`, `<definition>` | `prefix` | identifier of the tag (`PC`) | that of the collection folder | the symbol gives one; for a P&ID symbol, the project may give another (`<symbol_identifier>`) |
| `.elmt`, `<definition>` | `<options>` block | options, each with named values and a default | no option | the symbol declares options |
| `.elmt`, `<options>`, a `<value>` | `<descriptions><description lang/></descriptions>` | what the value means, one sentence by language, beside its `<names>` | none: no tool tip | the library says what the value means (tool tip of the *Type and options* list and of the *Options* submenu) |
| `.elmt`, `<definition>` | `<stretch>` block | `<x from to min beyond/>` (left and right lines), `<y from to min beyond/>` (top and bottom lines), in units of the symbol; `min` = the least distance between the two lines; `beyond` = the length of the body past them (the heads of a vessel), counted in the size shown; `origin`, on the block = in the copy of a symbol at another size, the path of that symbol in the collection of the project; `slant`, on the block = how far the sides of the body go to the right for one unit down | a direction left out does not stretch; `min` = two grid steps; `beyond` = 0; `origin` = not a copy; `slant` = 0, upright | the symbol may be given another width or height (boxes of the P&ID tab; or *Change the size*, in the context menu and beside these boxes: handles on the folio, the side opposite to the one dragged stays in place): the project takes a copy at that size, the same file name in a folder named after the size (`ElementStretch`, `StretchElementCommand`, `ElementSizeHandles`) |
| `.elmt`, parts of the drawing | `repeat` | `x:20` or `y:20`, with a name if need be (`x:20:nozzles`) = this part belongs to a pattern drawn every 20 units across or down; every copy of the pattern drawn in the file has it | not in a pattern | a symbol given another size (`<stretch>`) has as many patterns as its length holds, each as it was drawn; the official QElectroTech draws those of the file |
| `.elmt`, a part | `show_if` | `option=value,value`, conditions separated by `;` | always drawn | the part belongs to some values |
| `.elmt`, `<options>`, an `<option>` | `show_if` | as for a part, on the other options | always offered | the option is offered only with some values of the others (a handwheel with an automatic actuator) |
| `.elmt`, a part | `line-cap`, `line-join` in `style` | `round`, `flat` / `miter`, `round`, `bevel` | square ends, default corners | not the default |
| `.elmt`, a part (line, polygon, arc, ellipse, rectangle) | `readable` | `x,y`: a pivot, in the coordinates of the symbol | the part follows its symbol | the part is a stroke of a letter: about the pivot, it is never mirrored, and it is drawn level when the symbol lies or is upside down, read from bottom to top when it stands |
| `.elmt`, `<dynamic_text>` | `<info_name>` `pid_tag_id`, `pid_tag_rest` | the identifier of the tag; the tag without it (read when drawn, never saved) | — | a text of the symbol shows a part of its tag (instrument bubble) |
| `.elmt`, `<terminal>` | `medium` | `pipe`, `signal` | `electrical` | not electrical |
| `.elmt`, `<terminal>` | `show_if` | as for a part | always shown, takes lines | the terminal belongs to some values |
| `.elmt`, `<terminal>` | `replaces` | name of another terminal of the symbol (`S3`) | none: a line stays on its terminal | an option shows this terminal and hides that one, or the reverse: the lines move to the terminal shown |
| `.elmt`, `<terminal>` | `pid_dn`, `pid_od`, `pid_thread` | DN; outside diameter to the tenth; inches (`1 1/2`) | the size of its pipe | a nozzle with a size of its own |
| `.elmt`, `<terminal>` | `pid_connection` | `plain_end`, `socket`, `thread`, `butt_weld`, `grooved`, `quick_coupling`, `unspecified` (never drawn) | `flange` | not a flange |
| `.elmt`, `<terminal>` | `pid_flow_role` | `in`, `out`, `both` | none: the flow goes through the nozzle either way | the fluid comes in or goes out there (check valve, pump, flow arrow), or goes both ways in turn (`both`, the arrow of both ways); the direction of flow of the pipes is found from it, never written |
| `.elmt`, `<terminal>` | `pid_chamber` | a name (`1`, `2`) | none | the nozzle belongs to that chamber of its equipment (a side of a heat exchanger); the direction of flow goes through a chamber of two nozzles, never through one of three or more (a vessel) |
| `.qet`, `<element>` | `<options>` block | `<option name="…" value="…"/>`, among them `pid_status` (`existing`, `demolished`) | the default of each option; to be built | a value is chosen |
| `.qet`, `<element>` | `<pid_nozzles>` block | `<nozzle name dn od thread connection mark/>`, `mark` = `always`, `never`; on the block, `same_connection`, `same_size`, `same_mark` = `false` | those of the symbol and the project; nozzles linked | a nozzle of the placed symbol is changed, or a link undone |
| `.qet`, `<element>` | information `pid_train`, `pid_order` (the functional unit is QElectroTech's `plant`) | text | empty | the *Tag* section is filled |
| `.qet`, `<element>` | information `pid_letters` | letters of identification of an instrument (`PT`) or of a controlled valve (`HV`) | the identifier of its symbol | the letters of an instrument or of a controlled valve are typed |
| `.qet`, `<element>` | information `pid_loop_letters` | the letters a controlled valve takes from the bubble a signal line joins it to: its first letter and V (`PV`); the valve also takes its `plant`, `pid_train` and `pid_order` | none | a controlled valve follows a bubble; worked out again when the bubble or the line changes, never when a file is read |
| `.qet`, `<element>` | information `pid_component` | the item code of a valve (`66KL21`), written by `{component}` in a model | none | the *Tag* section of a valve has it |
| `.qet`, `<pid_codification>`; presentation CSV | `<tag_model family="manual_valve">` (`controlled_valve`, `safety_valve`); CSV `tag_model;manual_valve;{component}-{dn}` | the model of the tags of one kind of valve; `{component}` and `{dn}` (DN of its pipes, `25/50` when they differ) for any valve | the model of the valves (`valve`) | a model of that kind is typed |
| `.qet`, `<element>` | information `pid_limits_high`, `pid_limits_low` | the limits of the measurement on each side of the centre line of the bubble, in capitals, separated by one space from the nearest to the line outwards (`AH SHH`); written beside the bubble one by line | none | the *Tag* section of an instrument has them |
| `.qet`, `<element>` | information `pid_analysis` | what an analyser measures, a code of the codification or free text, several separated by a comma (`pH, T°`) | none | the *Tag* section of an instrument has it |
| `.qet`, `<element>`, a `<dynamic_elmt_text>` | `<info_name>pid_limits_high</info_name>` (`pid_limits_low`, `pid_analysis`) | a text of the element as QElectroTech writes them, aligned on its bottom left for the high limits, its top left for the others | none | the *Tag* section placed it, the first time the value was filled; another QElectroTech shows the limits on one line |
| `.qet`, `<element>` | information `pid_<name>` (`pid_power`, `pid_starter`) | the value alone, without its unit: text, number with a point, a value of a list, `true` | empty | a line of the *Data* section is filled; stored as a custom property of QElectroTech is |
| `.qet`, `<element>` | information `pid_standby` | `installed`, `spare` (kept in its crate) | none: no standby | the symbol is a standby (a line of the *Data* section, for the classes the project says) |
| `.qet`, `<element>` | information `pid_slope` | the slope of the line, as typed (`5 mm/m`, `0.5 %`) | none | the *Slope* section of a slope symbol (`pid_role="slope"`) is filled; the first time, a `<dynamic_elmt_text>` of `<info_name>pid_slope</info_name>` is placed above the triangle, centred (another QElectroTech shows it empty) |
| `.qet`, `<pid_codification>`; presentation CSV | `<color group="object" key="process_connection" value="#rrggbb"/>`; CSV `object_color;process_connection;#008000` | the colour of the process connections (signal lines of type `process_connection`) | that of the instruments, else that of the signal lines; a status of works first | the project has a colour of its own (page *P&ID*, *Colors*, *Process connections*) |
| `.qet`, `<pid_codification>`; presentation CSV | `<color group="object" key="line_mark" value="#rrggbb"/>`; CSV `object_color;line_mark;#000000` | the colour of the marks on the lines (flow arrows, slopes, spec breaks, insulation and jacket limits) | black, never that of their pipe; a status of works first | the project has a colour of its own (page *P&ID*, *Colors*, *Line marks*) |
| `.qet`, `<element>` | `pid_tool_placed` | `true` | `false`: placed by the user | a blind flange the pipe tool placed on a free end; it goes with the pipe it closes |
| `.qet`, `<conductor>` | `medium` | `pipe`, `signal` | `electrical` | not electrical |
| `.qet`, `<conductor>` | `pid_dn`, `pid_od` | DN; outside diameter to the tenth | none | set |
| `.qet`, `<conductor>` | `pid_fluid`, `pid_material`, `pid_flow`, `pid_line_number`, `pid_piping_class`, `pid_nominal_pressure`, `pid_spool`, `pid_external_finish` | text (a code of the codification, or free) | empty | set |
| `.qet`, `<conductor>` | `pid_line_kind` | `secondary`, `auxiliary`, or the code of a kind the project adds (`<line_kind>`); a code it does not know is kept, drawn as a main line | `main` | not main |
| `.qet`, `<conductor>` | `pid_insulation_kind` | `insulation`, `tracing`, `insulation_tracing` | none | the pipe is insulated, heat traced or both |
| `.qet`, `<conductor>` | `pid_insulation` | text (`Q 80`) | empty | set |
| `.qet`, `<conductor>` | `pid_insulation_mark` | `true` | `false` | a hatched mark is drawn in the middle of the pipe |
| `.qet`, `<conductor>` | `pid_jacket_material` | text (a code of the codification, or free) | empty: no jacket | the pipe runs in a jacket (double containment) |
| `.qet`, `<conductor>` | `pid_jacket_dn`, `pid_jacket_od` | DN; outside diameter to the tenth | none | the jacket has a size |
| `.qet`, `<conductor>` | `pid_jacket_full` | `true` | `false`: stubs where the jacket begins and ends | the jacket is drawn along the whole pipe |
| `.qet`, `<conductor>` | `pid_color` | `#rrggbb` | the color of the codification | set by hand |
| `.qet`, `<conductor>` | `pid_status` | `existing`, `demolished` | to be built | a pipe or a signal line not to be built |
| `.qet`, `<conductor>` | `pid_signal_type` | `pneumatic`, `electrical`, `hydraulic`, `capillary`, `guided_electromagnetic`, `data_link`, `process_connection` | undefined | a signal line whose type is chosen |
| `.qet`, `<project>` | `<text_leaders distance end/>` | `distance` in mm (`5`); `end` = `dot`, `arrow` | none: no leader line; a plain end | the leader lines of the texts are on |
| `.qet`, `<project>` | `<pid_codification>` block | fluids, materials and their sizes, functional units, instrument letters (`<instrument_letters code name/>`), analysed parameters (`<analysis_parameter code name/>`; CSV line `analysis;pH;Hydrogen potential`), piping classes, identifiers of the symbols, equal DN, tag models, colors, text sizes, text options | none | the project has a codification |
| `.qet`, `<pid_codification>` | `<piping_class code name material pn dn_min dn_max/>` | `code` (`A10`); `name`; `material` = a code of the materials (kept when the project has not it); `pn` as typed on a pipe (`10`); `dn_min`, `dn_max` = whole DN; each but `code` written only when set | none: a pipe bears its class as free text | the project has piping classes (page *P&ID*, *Codification*, *Piping classes*; CSV line `piping_class;A10;Steel PN 10;M01;10;10;50`) |
| `.qet`, `<project>` | `<wire_crossings hop shape/>` | `hop` = `thinner` (QElectroTech: `horizontal`, `vertical`); `shape` = `gap` | no hop; an arc | the thinner line gives way; a gap instead of an arc |
| `.qet`, `<pid_codification>` | `<data_field name classes label unit kind values dexpi show_if/>` | `name` in small letters (`power`); `classes` = the `pid_class` of the symbols which have it, separated by spaces; `kind` = `number`, `list`, `yes_no`; `values` of a list separated by bars, each one may end with a condition on the options of the symbol between brackets (`drive[speed=variable]`, words of `show_if`); `show_if` = the condition the whole datum wants (in the CSV: brackets after its name, `bypass[speed=variable]`) | no data field; `kind` = text; no condition | the project declares data for its symbols; a value or a datum goes with some options only |
| `.qet`, `<data_field>` | `description` | what the datum is, one sentence, shown in the tool tip of its line before its key (in the CSV: the last field of its `data` line, after the name DEXPI gives it; it may hold `;`) | none: the tool tip gives the key only | the project says what the datum is |
| `.qet`, `<data_field>` | `<value value label description/>` | `value` = a value of the list (its code, `star_delta`); `label` = what the user reads (`Star-delta`); `description` = what it means, one sentence (in the CSV: a line `data_value;<datum>;<code>;<label>;<description>`, the description may hold `;`) | none: the list shows the code, no tool tip | the project names a value, or says what it means; the element, the reports and the exchange file keep the code |
| `.qet`, `<pid_codification>` | `spare_text` | what a spare kept in its crate writes on the folio | the name of the value, translated | the project has a text of its own |
| `.qet`, `<element>`, a `<dynamic_elmt_text>` | `<info_name>pid_standby_text</info_name>` | a text of the element as QElectroTech writes them | none | the *Data* section placed the text of a spare; another QElectroTech shows it empty |
| `.qet`, `<pid_codification>` | `two_speeds_text` | what a motor with two speeds writes on the folio | `2S`, translated (`2V` in French) | the project has a text of its own |
| `.qet`, `<element>`, a `<dynamic_elmt_text>` | `<info_name>pid_speed_text</info_name>` | a text of the element as QElectroTech writes them | none | the option `speed` of the symbol came to `two_speeds`; another QElectroTech shows it empty |
| `.qet`, `<element>` | information `pid_set_pressure` | the set pressure of a safety valve, as typed (`6 barg`) | none | the *Tag* section of a safety valve has it |
| `.qet`, `<element>`, a `<dynamic_elmt_text>` | `<info_name>pid_safety_text</info_name>` (`pid_fail_text`) | a text of the element as QElectroTech writes them: two lines under a safety valve (`P = 6 barg`, `DN = 25/50`), the fail position right of the stem of a controlled valve (`F.C.`) | none | the set pressure was first filled; a fail position was chosen (empty while the project draws the arrow alone); another QElectroTech shows them empty |
| `.qet`, `<pid_codification>`; presentation CSV | `set_pressure_text`, `safety_size_text`, `fail_closed_text`, `fail_open_text`, `fail_locked_text`; CSV `text_option;fail_closed_text;NF` | what a valve writes before its set pressure and its DN, and for each fail position | `P =`, `DN =`, `F.C.`, `F.O.`, `F.L.` | the project has a text of its own |
| `.qet`, `<pid_codification>`; presentation CSV | `reducer_separator_text`; CSV `text_option;reducer_separator_text;/` | what a reducer writes between its two sizes, as typed, without a space (`80/50`, `80x50`) | `×` (`80×50`) | the project has a separator of its own |
| `.qet`, `<pid_codification>`; presentation CSV | `fail_position_mark` = `text`, `both`, `none`; CSV `text_option;fail_position_mark;text` | how a controlled valve shows its fail position: its text, the arrow and the text, nothing | `arrow` | another way |
| `.elmt`, a part | `show_if="…;__fail_mark=arrow,both"` | a choice the program gives, no option of the symbol: the arrow of a fail position is hidden when the project writes the text alone or nothing | not given: the condition is left aside, the part drawn (as by another QElectroTech) | the arrow of a fail position |
| `.qet`, `<pid_codification>` | `insulation_stub` | length of the insulation stubs in mm | `8` | another length |
| `.qet`, `<pid_codification>` | `<line_kind code name width pattern/>` | `code` = `main`, `secondary`, `auxiliary` or a code the project adds; `name` (an added kind only); `width` in mm; `pattern` = `solid`, `dashes`, `short_dashes`, `dash_dot` | the three kinds of ISO 10628-1: 1 mm; 0.5 mm; 0.5 mm in dashes | a kind of ISO changed, or a kind added (page *P&ID*, *Lines*) |
| `.qet`, `<pid_codification>` | `<line_weight kind width/>` | `kind` = `normal`, `strong` (the line weights Normal and Strong of the P&ID symbols, `line-weight:normal` and `line-weight:hight` of their files) or `signal` (the signal lines); `width` in mm on paper, 0.1 to 2; CSV `line_weight;normal;0.25` (or `epaisseur_trait`) | none: 1 and 2 units of drawing, 0.25 mm for the signal lines; a symbol of no family is never touched | the weight is set (page *P&ID*, *Symbols* or *Signal lines*) |
| `.qet`, `<pid_codification>` | `symbols_follow_pipes` | `false` | `true`: valves and instruments on a line take the color their pipes agree on | they keep the color of their family |
| `.qet`, `<pid_codification>` | `reducer_sizes` | `false` | `true`: a reducer without a label writes its two sizes | they are not written |
| `.qet`, `<pid_codification>` | `instrument_numbering` | `parallel` | in series | the loops of the instruments are numbered in parallel |
| `.qet`, `<pid_codification>` | `train_numbering` | `letters`; CSV `tag_option;train_numbering;letters` (or `lettres`; `digits` / `chiffres` for the default) | numbers | the trains are written in letters |
| `.qet`, `<pid_codification>` | `<tool_symbol role location/>` | `role` = `free_end`, `tee`, `blind_flange`, `reducer`, `bubble`, `instrument_tap`, or a line end: `arrow_inlet`, `arrow_outlet`, `off_page_inlet`, `off_page_outlet`, `limit_inlet`, `limit_outlet`; `location` a symbol of a collection (`custom://…`) | none: the pipe tool needs a nozzle, a click on a pipe places no tee, a process connection is not drawn to a free end, *Correct* inserts no reducer, the tool *Linked bubble* places no bubble and puts no instrument tap on a pipe, the tool *Line end* does not offer a kind whose two symbols are not both set | a symbol is chosen for the role |
| `.qet`, `<pid_codification>` | `<symbol_identifier symbol identifier/>` | `symbol` = the name of the file of a P&ID symbol without `.elmt` (`pump_centrifugal`); `identifier` = the identifier of its tags (`PC`) | none: the identifier of the symbol file, else of its folder | the project gives a symbol an identifier (page *P&ID*, *Codification*, *Identifiers*; CSV line `identifier;pump_centrifugal;PC`); taken when the symbol is placed or its type changed, or by *Apply the identifiers* on a selection |
| `.qet`, `<pid_codification>` | `<option_default family option value/>` | `family` = a `pid_family`; `option`, `value` = names of the `<options>` block of its symbols (`instrument`, `shape`, `oval`) | none: a symbol placed new takes the defaults of its own file | the project gives an option of a family a value (page *P&ID*, *Symbols*; right click, *Options*); only a symbol placed new takes it, written in its own `<options>` |
| `.qet`, `<shape>` | `cloud` | `revision`, `review` | none: a plain shape | the shape is a revision cloud or a review note |
| `.qet`, `<shape>` of a cloud | `revision` | the index, text (`B`) | none: no triangle | the cloud has an index |
| `.qet`, `<shape>` of a cloud | `comment`, `author`, `date`, `reply` | text; `date` as given (when drawn: today in the short format of the system, `28/11/2026`) | empty | set (a review note) |
| `.qet`, `<shape>` of a cloud | `done` | `true` | `false`: to do | a review note is done |
| `.qet`, `<shape>` of a cloud | `label_x`, `label_y` | offset of its text from the cloud, to the tenth | at the top right corner | the text was moved |
| `.qet`, `<shape>` of a cloud | `label_size`, `arc` | size of the text in points; length of an arc in drawing units | `8`; `20` (5 mm) | not the default |
| `.qet`, `<pid_codification>` | `<signal_mark type mark/>` | `type` = a type of signal (`undefined` and those of `pid_signal_type`); `mark` = `none`, `dashes`, `bar1`, `bar2`, `bar3`, `a_mark`, `e_mark`, `l_mark`, `cross`, `wave`, `circle` | the mark of ISO 14617 for the type, else that of ANSI/ISA-5.1 | the project gives the type another mark than the default one |

A `medium` this version does not know is read as electrical and said in the
log.

**In the project database** (and so in a `.qetdb` file) no table changes:
what a placed symbol carries is rows of `element_value` (symbol, section,
rank, name, value), written only when set. The `<options>` and
`<pid_nozzles>` blocks are there as any other block (sections
`options/option`, `pid_nozzles`, `pid_nozzles/nozzle`); the family, the
class and the role of the symbol's definition are rows of the section
`pid_symbol` (`family`, `class`, `role`), for lists to tell a pump from a
valve. These are never written in a `.qet` file: they are the definition's.

**Lists.** *Project > Reports* has one list more, *P&ID equipment list*: the
placed symbols of the families `equipment`, `valve` and `instrument` that
have a tag, one row each, sorted by unit, train and tag, then one column
for each value they hold (their `pid_` information, their options), to CSV
or PDF. It is an exchange file for a spreadsheet or another program: its
columns keep their names in every language, and its key is `uuid`, the
placed symbol's, never the tag. The same rows are read from outside, from a
`.qet`, a `.qetz` or a `.qetdb`, without building the folios:
`qelectrotech --query "SELECT * FROM qet_pid_equipment" project.qet`.

Three lists more give the lines: *P&ID line list*, one row per line number
(the pipes without one together, last, as *(no number)*), each datum of its
pipes (the values found joined by " / ": `150 / 100` where a reducer
changes the size, the flow as typed) and the symbols where it ends;
*P&ID elements by line*, the symbols each numbered line touches, `on_line`
where two of its ends meet or more (a valve, the run of a tee, a reducer),
`end` where one does (equipment, the branch of a tee, a page reference);
*P&ID pipes*, one row per pipe drawn, its two ends as drawn, then one
column per other datum. Signal lines are in none of them. A valve or an
instrument gets in the equipment list what the pipes on its nozzles say of
it: its size (that of a nozzle given one, else the pipe's), its PN, class,
material and line number.

The three lists end with the direction of flow, "from ... to ...". It is
never written in the file: it is worked out on the folios each time a list
is read. The line list says where each line comes from and where it goes
(`flow_from`, `flow_to`): an end is written by its tag; a tee or a cross
without one, by the number of the other line which ends on it (`102`,
`110 / 112`); else by the name of its symbol (a tank not tagged yet is
never written by another line). Two off-page connectors linked to each
other, with the same line number on both sides, are no end: the line goes
on. When the drawing does not give a direction, the list gives none:
`flow_from` and `flow_to` stay empty and `flow_state` says why (`unknown`,
`both` for a line used both ways in turn, `conflict`; a line known in part
keeps the ends which are known, with `unknown`). The elements by line say
on which side each end is (`flow_side`: `from`, `to`), the pipes their
`direction` (`forward`: from the first end drawn to the last, `backward`,
`both`, `conflict`, `unknown`) and their two ends along the flow
(`flow_from_...`, `flow_to_...`, swapped for a pipe drawn against it). The
columns the lists had stay as they were: `from_...`, `to_...` and `ends`
are those of the drawing.

Twelve objects, made when a query names one and never saved in a file (a
`.qetdb` holding a view another QElectroTech does not know would be
refused by it); a column is only ever added, at the end. The first eight
are read from the project database without building a folio. The last
four hold the direction of flow, which only the built folios know: a query
that names one has every folio built first, as a read of the drawing
tables has, and `--query` opens a `.qetdb` as a project instead of reading
it itself. Each of the three views has the columns of the list it is made
of, then its own; a script chooses the plain list (no folio built) or the
one with the direction. The pipes, their ends and the symbols of each line
are kept in tables filled at each read, with indexes: as views, read again
for each line, they made the line list take the square of the size of the
project:

| Name | One row per | Columns |
|---|---|---|
| `qet_pid_equipment` | placed symbol with a tag | `uuid`, `label`, `unit`, `unit_name` (from the codification), `train`, `identifier` (letters of an instrument, else the prefix of the symbol), `number`, `family`, `role`, `type` (name of the symbol's file), `description`, `folio_number`, `folio`, `position`, `folio_uuid`, `class` (the `pid_class` of the symbol), then for a valve or an instrument only `dn`, `nominal_pressure`, `piping_class`, `material`, `line_number` (of the pipes on its nozzles, joined by " / ") |
| `qet_pid_equipment_data` | value such a symbol holds | `uuid`, `name` (`pid_power`, `option_motor`), `value` |
| `qet_pid_codes` | code of the codification | `list` (`unit`, `fluid`, `material`, `letters`, `analysis`), `code`, `name` |
| `qet_pid_pipes` | pipe | `uuid`, `line_number`, `dn`, `od`, `fluid`, `fluid_name`, `material`, `material_name`, `piping_class`, `nominal_pressure`, `flow`, `line_kind`, `status`, `insulation_kind`, `insulation`, then for each end (`from_`, `to_`) `uuid`, `label`, `type`, `nozzle`, then `folio_number`, `folio`, `folio_uuid` |
| `qet_pid_pipe_data` | other datum a pipe holds | `uuid`, `name` (`pid_spool`, `pid_jacket_material`), `value` |
| `qet_pid_pipe_ends` | end of a pipe | `pipe_uuid`, `line_number`, `element_uuid`, `nozzle`, `dn` |
| `qet_pid_line_elements` | numbered line and symbol it touches | `line_number`, `uuid`, `label`, `type`, `family`, `place` (`on_line`, `end`), `dn`, `folio_number`, `folio`, `position` |
| `qet_pid_lines` | line number (`''` for none) | `line_number`, the data of `qet_pid_pipes` from `dn` to `insulation`, `ends` (label, else type), `end_uuids`, `pipes`, `folios` |
| `qet_pid_flow_directions` | pipe whose direction is known | `pipe_uuid`, `direction` (`forward`, `backward`, `both`, `conflict`) |
| `qet_pid_pipe_flow` | pipe | those of `qet_pid_pipes`, then `direction` (`unknown` too), then for each end along the flow (`flow_from_`, `flow_to_`) `uuid`, `label`, `type`, `nozzle` |
| `qet_pid_line_element_flow` | numbered line and symbol it touches | those of `qet_pid_line_elements`, then `flow_side` (`from`, `to`, empty) |
| `qet_pid_line_flow` | line number (`''` for none) | those of `qet_pid_lines`, then `flow_from`, `flow_to`, `flow_state` (empty, or `unknown`, `both`, `conflict` joined by " / "), `flow_from_uuids`, `flow_to_uuids` |

The electrical lists leave the P&ID out. Pipes and signal lines are in no
list of wires: the wiring list (window, `--export-wiring`), the list of
`--export-cables`, the wire numbers (`--export-wires`), the nets of
`--export-nets`, the *Wire list* of *Reports* and the wiring table placed on
a folio. The symbols of a P&ID (those with a `pid_family`) are in no
electrical nomenclature: the window, `--export-bom`, a nomenclature table,
the *Parts list* of *Reports* and the device table placed on a folio. A
command says how many it left out ("2 line(s) of another medium (pipes,
signal lines) left out.", "2 P&ID symbol(s) left out."); it says nothing
for an electrical project. The public views keep every row: `qet_wires`
has one column more, last, `medium` (`pipe`, `signal`; empty for a wire),
for a script to choose; `qet_devices` and `qet_device_list` list the P&ID
symbols too.


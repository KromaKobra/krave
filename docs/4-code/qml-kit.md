# 4 · The QML kit — Quilt, the theme, and what Krave adds

**Sources:** `cmake/Quilt.cmake`, `gui/CMakeLists.txt`, `gui/theme/*`, `gui/graph/NodeTypes.qml`, `gui/graph/GraphLayout.qml`, `gui/graph/GraphSettings.qml`, `gui/controls/*.qml` (6), `gui/shell/*.qml` (7), `gui/inspectors/*Row.qml`, `gui/inspectors/DriveRows.qml`, `gui/inspectors/SourceMenu.qml`

Every control in the editor is [Quilt](https://github.com/KromaKobra/quilt)'s: buttons,
fields, menus, tooltips, scroll bars, the inspector, the docking, the title bar. Krave has
a **theme** for it, a handful of parts Quilt has no equivalent of, and nothing that
duplicates one it does. → [ADR-0023](../decisions/0023-the-editor-is-built-on-quilt.md)

Quilt's own documentation is the reference for its controls. This page is what is
particular to Krave.

---

## Where to look first

| You want | Use |
|---|---|
| A button, field, menu, tooltip, list, scroll bar | `import Quilt.Controls` |
| A colour, a size, a duration | `Theme.palette`, `Theme.metrics`, `Theme.motion` from `Quilt.Style` |
| A piece of text | `Label { textStyle: "…" }` — not `Text`, which knows no theme |
| A colour only Krave has (stage, port kinds, the line round an element) | `Appearance.colors` |
| Something drawn over the canvas about a node | `gui/stage/`, and `ElementCopy` for its element → [editor-ui](../3-components/editor-ui.md#the-canvas-stage) |
| A new thing the user can *do* | a `Command` in `shell/Commands.qml` |
| A row that edits a node property | one of the seven rows below |
| A dialog | `AppDialog`, or `NoteDialog` if it only says something |
| A drag that edits the project | `history.begin(item)` on press, `history.end(item)` on release **and** on cancel |

---

## The theme — `gui/theme/`

| File | What it holds |
|---|---|
| `KraveTheme.qml` | "Nocturne", a Quilt `ThemeSpec`: the palette, type and metrics. Dark only |
| `KraveColors.qml` | Quilt's palette roles plus Krave's own: `stage`, `borderStrong`, the checkerboard, `veil`, `outline`, `portVisual`, `portAudio`, `portMask`, and **`portColor(kind)`, the one switch on a kind string in the whole QML tree** |
| `KraveLook.qml` | How parts are drawn: Quilt's own `QuiltLook` with two parts changed (`field`, `fieldLevel`), five added (`playButton`, `dialog`, `notice`, `nodeCard`, `tag`) and four text styles added (`mono`, `monoSmall`, `heading`, `hint`) |
| `Glyphs.js` | The icons Quilt does not have, as 24×24 path data |
| `Appearance.qml`, `Fonts.qml` | Singletons, below |

`Main.qml` hands the theme to Quilt once, for every window. **To retune the app, edit
`KraveTheme.qml`**; nothing downstream holds a hex value.

> **The graph never uses an accent *fill*.** Selection is a ring, because `accent`
> (`#9184d9`) sits right next to `portVisual` (`#b07cff`) and a flood would read as a port
> colour.

---

## The five singletons

| Singleton | Purpose |
|---|---|
| **`Appearance`** (`theme/`) | Owns the theme. A singleton because the theme has to outlive every popped-out window |
| **`Fonts`** (`theme/`) | `sans` and `mono`: the best of each installed on this machine |
| **`NodeTypes`** (`graph/`) | `{typeId, title, label, icon, hint}` for the thirteen types. **Presentation only** |
| **`GraphLayout`** (`graph/`) | All node-editor geometry, as plain arithmetic |
| **`GraphSettings`** (`graph/`) | How somebody likes their graph, kept on this computer, and the look of each project → [ADR-0029](../decisions/0029-the-look-belongs-to-the-computer.md) |

They are **QML files**, not C++ types, registered by listing them in `gui_singletons`
in `gui/CMakeLists.txt` *and* writing `pragma Singleton` at the top. Both halves are
required.

**`NodeTypes`: ports, creatability and drawability are NOT here** — they live in the C++
port table, because the flatten, cycle detection, the deletion cascade and link validation
all read them and all must run headless.
→ [ADR-0003](../decisions/0003-port-table-in-cpp.md)

Add a node type and forget this file, and `tst_ui::everyPropertyHasARow` says so.

It also has `settingLabel(setting)`, the on-screen name of every setting that can be linked to
audio, for the label on a dashed line. Those names are the inspector rows' written a second
time; `tst_ui::everyDrivableSettingOffersALink` keeps the two alike.

**`GraphLayout`** exists because `mapToItem` is not binding-reactive
→ [qt-quirks](qt-quirks.md). It answers in **layout space**, pixels at 100% zoom for one entry of
`looks` → [3 · editor-ui](../3-components/editor-ui.md#three-kinds-of-coordinates). Its functions, all
of which take that `look` last:

| Function | Returns |
|---|---|
| `nodePos(node)` / `toSaved(x, y)` | A card's corner, and the `graphX`/`graphY` that puts one there |
| `toSavedDistance(dx, dy)` | What to add to `graphX`/`graphY` to move that far |
| `inputPos(node, i, n)` | Inputs spread across the **top** edge at even fractions, so two ports sit at ⅓ and ⅔ rather than at the corners |
| `outputPos(node)` | The single output, centred on the **bottom** edge; downstream is down |
| `pipePath(p1, p2, squared)` | The way of a pipe, as SVG path data |
| `driveEnds(from, to)` | Where a dashed line meets two cards: the **sides** that face each other, or both right sides for cards one above the other |
| `driveControl(ends, end)` / `driveMid(ends)` | Its control points, straight out sideways, and the point halfway along |
| `driveLabel(from, to, w, h)` | Where its label goes: halfway, or under both cards when one of them would cover it |
| `hitTestInput(graph, x, y, outKind, excludeId, look, reach)` | The nearest **accepting** input within `reach`, as `{nodeId, port, pos}` |

---

## Property rows — `inspectors/*Row.qml`

One row edits one named property:

```qml
NumberRow {
    node: root.node; name: "gamma"
    label: qsTr("Gamma"); info: qsTr("One line: what it fixes.")
    from: 0.2; to: 4
}
```

| Row | For | Its own properties |
|---|---|---|
| `NumberRow` | numbers: drag, step or type | `from`, `to`, `step`, `decimals`, `integer`, `unit`, `logarithmic`, `minimum`, `maximum` |
| `CheckRow` | a yes/no detail | — |
| `SwitchRow` | turning a whole feature on, usually with rows that depend on it | — |
| `ChoiceRow` | 2–3 options, all in view | `options: [{text, value}]` |
| `ComboRow` | more options than fit | `options` |
| `ColorRow` | a colour | — |
| `TextRow` | free text, applied as it is typed | `placeholder` |
| `TextAreaRow` | text of several lines, under its label and as wide as the panel | `placeholder`, `minimumLines`, `maximumLines` |

`NodeRow` is the base of all eight and holds everything they share. Four things come free
from it:

- **One edit is one undo.** Its own base, `EditRow`, passes on the start and end that every Quilt
  control announces → [graph-rules § Undo](graph-rules.md#undo).
- **Edits land the same frame.** Node properties are `MEMBER … NOTIFY changed`, so there is
  no apply step.
- **The modified dot and Reset to Default.** The default is asked of C++
  (`nodeGraph.defaultValue`), which reads it off an untouched node. There is no second list
  of defaults in the QML to fall out of step.
- **Help.** `info` is the label's tooltip. `details` is the long version, for the few
  settings that need one; it is reached from the row's right-click menu.

`from` and `to` are the range a drag covers, not a limit — a typed value may pass them. The few
settings that have a limit give it as `minimum` and `maximum`.

`InspectorNote` is a line of explanation between rows.

**Rows that belong together** and are in more than one inspector are a file of their own, which takes
the `node`:

| File | Rows |
|---|---|
| `FontRows` | Font, weight and italic, and the note for a font that is not installed. For any node with `fontFamily`, `fontWeight` and `italic` |
| `LayerSection`, `PlacementSection`, `WiggleSection` | What every drawn node has. `LayerInspector` is these three |
| `LyricsMotionSection` | One of the two ways of a line of lyrics: `way` is `"in"` or `"out"` |

### A linked number

A `NumberRow` whose setting can follow audio has a link button beside its field. C++ decides
which those are (`nodeGraph.isDrivable`); the inspector files say nothing about it.

| File | What it is |
|---|---|
| `NumberRow` | A `Column` of the row and, when `drive` is not null, the link's own rows. A `PropertyRow` is one line high, so they cannot go inside it |
| `SourceMenu` | The track and every Separator, each with the range it hears, since names repeat |
| `DriveRows` | Source, "At loudest", volume range, rise and fall. **`EditRow`s**: a `NumberRow` is by definition a property of the node, and `tst_ui` holds it to that |

→ [graph-rules § Drives](graph-rules.md#drives)

---

## Krave's own controls — `gui/controls/`

| Control | What it is |
|---|---|
| **`AppDialog`** | A modal box with a title, content and `actions`. Quilt has no dialog; this is Qt's template on Quilt's parts |
| **`NoteDialog`** | An `AppDialog` that only says something: errors, and `details` |
| **`NoticeBar`** | Dismissable strip under the title bar; carries `sessionWarning` |
| **`StyleButtons`** | Buttons that each set many settings of a node in one undo. The one that is lit is worked out from those settings, never stored |
| **`RemixStyles`** | `StyleButtons` for the sound: Nightcore, Slowed and so on, all eight settings of the Audio node |
| **`LyricsStyles`** | `StyleButtons` for how a line of lyrics comes on or goes off |
| **`ParticleStyles`** | `StyleButtons` for a kind of particles: Dust, Snow, Petals and so on. All that makes the kind, and never the colours |
| **`Tag`** | Small pill for read-only metadata (canvas size, fps, node type) |
| **`VolumeRange`** | A live volume meter with two handles, for what a link counts as quiet and as loud. Quilt has no two-handled control |
| **`WaveformStrip`** | `Canvas` drawing a min/max peak envelope. Repaints when the sound changes, only |

> **`WaveformStrip` is worth copying as a pattern.** Playback progress is not a repaint —
> the timeline draws the strip twice and clips the second copy at the playhead, so
> advancing the cursor costs nothing.

---

## Commands — `gui/shell/`

`Commands.qml` lists everything the user can tell the editor to do, once: its text, its
keys and when it is available. Menus (`CommandItem`), the title bar's buttons and the
keyboard (`CommandShortcuts`) all go through it, so they cannot drift apart.

To add one: declare the `Command`, **add it to `all` if it has keys**, and put a
`CommandItem` in `EditorTitleBar.qml`. `tst_ui::everyCommandWithKeysHasItsShortcut` fails if
it is left out of `all`, or if its keys are already taken.

`CommandShortcuts` goes in every window, the popped-out ones included. Set `typable: true`
on a command whose key means something to a text field (Space, Delete, R). Undo and redo are not:
a text cursor takes those keys before a shortcut sees them, and gives them up on Return.

A command that replaces or closes the project goes through `leaveRequested`, or unsaved changes
are lost without a word. `UnsavedDialog` is what asks.

---

## See also

- [qt-quirks](qt-quirks.md) — the patterns these follow and why
- [3 · editor-ui](../3-components/editor-ui.md) — how the panels assemble them
- [guides/build-and-run](../guides/build-and-run.md#where-quilt-comes-from) — building against a Quilt checkout

# 4 · The QML kit — Quilt, the theme, and what Krave adds

**Sources:** `cmake/Quilt.cmake`, `gui/CMakeLists.txt`, `gui/theme/*`, `gui/graph/NodeTypes.qml`, `gui/graph/GraphLayout.qml`, `gui/controls/*.qml` (5), `gui/shell/*.qml` (6), `gui/inspectors/*Row.qml`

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
| A colour only Krave has (stage, port kinds) | `Appearance.colors` |
| A new thing the user can *do* | a `Command` in `shell/Commands.qml` |
| A row that edits a node property | one of the seven rows below |
| A dialog | `AppDialog`, or `NoteDialog` if it only says something |

---

## The theme — `gui/theme/`

| File | What it holds |
|---|---|
| `KraveTheme.qml` | "Nocturne", a Quilt `ThemeSpec`: the palette, type and metrics. Dark only |
| `KraveColors.qml` | Quilt's palette roles plus Krave's own: `stage`, `borderStrong`, `portVisual`, `portAudio`, `portMask`, and **`portColor(kind)`, the one switch on a kind string in the whole QML tree** |
| `KraveLook.qml` | How parts are drawn: Quilt's own `QuiltLook` with two parts changed (`field`, `fieldLevel`), five added (`playButton`, `dialog`, `notice`, `nodeCard`, `tag`) and five text styles added (`mono`, `monoSmall`, `kicker`, `heading`, `hint`) |
| `Glyphs.js` | The icons Quilt does not have, as 24×24 path data |
| `Appearance.qml`, `Fonts.qml` | Singletons, below |

`Main.qml` hands the theme to Quilt once, for every window. **To retune the app, edit
`KraveTheme.qml`**; nothing downstream holds a hex value.

> **The graph never uses an accent *fill*.** Selection is a ring, because `accent`
> (`#9184d9`) sits right next to `portVisual` (`#b07cff`) and a flood would read as a port
> colour.

---

## The four singletons

| Singleton | Purpose |
|---|---|
| **`Appearance`** (`theme/`) | Owns the theme. A singleton because the theme has to outlive every popped-out window |
| **`Fonts`** (`theme/`) | `sans` and `mono`: the best of each installed on this machine |
| **`NodeTypes`** (`graph/`) | `{typeId, title, label, icon, hint}` for the ten types. **Presentation only** |
| **`GraphLayout`** (`graph/`) | All node-editor geometry, as plain arithmetic |

They are **QML files**, not C++ types, registered by listing them in `gui_singletons`
in `gui/CMakeLists.txt` *and* writing `pragma Singleton` at the top. Both halves are
required.

**`NodeTypes`: ports, creatability and drawability are NOT here** — they live in the C++
port table, because the flatten, cycle detection, the deletion cascade and link validation
all read them and all must run headless.
→ [ADR-0003](../decisions/0003-port-table-in-cpp.md)

Add a node type and forget this file, and `tst_ui::everyPropertyHasARow` says so.

**`GraphLayout`** exists because `mapToItem` is not binding-reactive
→ [qt-quirks](qt-quirks.md). Its functions:

| Function | Returns |
|---|---|
| `inputPos(node, i, n)` | Inputs spread across the **top** edge at even fractions, so two ports sit at ⅓ and ⅔ rather than at the corners |
| `outputPos(node)` | The single output, centred on the **bottom** edge; downstream is down |
| `curveBow(p1, p2)` | `max(28, abs(Δy) × 0.4)` — with a floor, so a zero-length edge is still a curve |
| `hitTestInput(graph, gx, gy, outKind, excludeId)` | The nearest **accepting** input within `snapRadius`, as `{nodeId, port, pos}` |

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
| `NumberRow` | numbers: drag, step or type | `from`, `to`, `step`, `integer`, `unit` |
| `CheckRow` | a yes/no detail | — |
| `SwitchRow` | turning a whole feature on, usually with rows that depend on it | — |
| `ChoiceRow` | 2–3 options, all in view | `options: [{text, value}]` |
| `ComboRow` | more options than fit | `options` |
| `ColorRow` | a colour | — |
| `TextRow` | free text, applied as it is typed | `placeholder` |

`NodeRow` is the base of all seven and holds everything they share. Three things come free
from it:

- **Edits land the same frame.** Node properties are `MEMBER … NOTIFY changed`, so there is
  no apply step.
- **The modified dot and Reset to Default.** The default is asked of C++
  (`nodeGraph.defaultValue`), which reads it off an untouched node. There is no second list
  of defaults in the QML to fall out of step.
- **Help.** `info` is the label's tooltip. `details` is the long version, for the few
  settings that need one; it is reached from the row's right-click menu.

`from` and `to` are the range a drag covers, not a limit — a typed value may pass them.

`InspectorNote` is a line of explanation between rows.

---

## Krave's own controls — `gui/controls/`

| Control | What it is |
|---|---|
| **`AppDialog`** | A modal box with a title, content and `actions`. Quilt has no dialog; this is Qt's template on Quilt's parts |
| **`NoteDialog`** | An `AppDialog` that only says something: errors, and `details` |
| **`NoticeBar`** | Dismissable strip under the title bar; carries `sessionWarning` |
| **`Tag`** | Small pill for read-only metadata (canvas size, fps, node type) |
| **`WaveformStrip`** | `Canvas` drawing a min/max peak envelope. Repaints on track change only |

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
on a command whose key means something to a text field (Space, Delete).

---

## See also

- [qt-quirks](qt-quirks.md) — the patterns these follow and why
- [3 · editor-ui](../3-components/editor-ui.md) — how the panels assemble them
- [guides/build-and-run](../guides/build-and-run.md#where-quilt-comes-from) — building against a Quilt checkout

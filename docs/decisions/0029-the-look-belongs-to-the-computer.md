# ADR-0029 — How the graph looks belongs to the computer, not the project

**Status:** Accepted · **Source:** `gui/graph/GraphSettings.qml`, `gui/graph/GraphLayout.qml` · **Pinned by:** `looksAndZoomLeaveTheProjectAlone`, `theLookIsKeptPerProject`, `graphSettingsAreRemembered`

## Context

Nodes can be drawn three ways: only names, small pictures beside them, or big ones above. Which
works depends on the project, so each should open in the one it was left in. Snapping, squared
pipes and the overview map are a matter of taste.

All of it has to be kept somewhere, and the three looks have cards of different sizes.

## Decision

**In `QSettings`, on this computer.** The look by project file, the rest for every project. A
`.mvproj` is a template to give away
([ADR-0017](0017-no-audio-path-in-project.md)), and none of this changes a picture.

**A project has one set of positions**, `graphX` and `graphY`, from when there was one look. Each
look draws them closer together or further apart, and never writes one back
→ [editor-ui § coordinates](../3-components/editor-ui.md#three-kinds-of-coordinates).

### What was turned down

**The look in the project file.** Switching looks would then be an unsaved change, and whoever opens
a shared template would get somebody else's taste.

**Positions for each look.** Three layouts to keep in step, of which two are always out of date.

**The view, where it is and how far in.** It is kept nowhere: a project opens with all of it in
sight.

## Consequences

Looking at a project never changes it: nothing to save, nothing to undo.

A project that is moved or renamed outside Krave opens in Small pictures again. Save As takes the
look along. The last 200 projects are remembered.

Nodes snap to the grid of the look they are moved in, half a column to the side and one row down. Big
pictures have half a row as well, and a node put on one of those is between two lines in the other looks.

## Revisiting it

If a team wants one look for a shared project, it could go in the file as a suggestion for a
computer that has no choice of its own yet, without making a switch an edit.

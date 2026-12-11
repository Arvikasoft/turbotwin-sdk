# Edit History & Undo

As people (and AI assistants) move twins, rotate them, create and delete
them, and edit properties, TurboTwin records each change as it happens —
who did it, when, and a plain-language summary of what changed. You can
review that history at any time, and undo recent edits without digging
through backups.

## What's journaled

These edits are journaled **and can be undone**:

- **Twin moved**: a twin's location changed
- **Twin rotated**: a twin's orientation changed
- **Twin created** (undo deletes the twin)
- **Twin deleted** (undo brings the whole twin back, see below)
- **Property changed**: both edits made through the interactive property
  editor and property updates sent as JSON, which is the path AI assistants
  and integrations normally use. Undo restores the earlier value, whether
  it was a plain number, text or true/false value, or a structured one
- **Telemetry link changed** on a twin: a DoF binding or DoF link, a
  telemetry link, or the stream that drives a twin's dynamic location
- **Relationship changed** on a twin: linking, unlinking or retargeting a
  relationship (undoing an unlink brings the relationship back with its
  property values)
- **Asset binding changed** on a twin: the twin's asset, its Unreal class,
  its mesh section, or one of its geometry bindings

These edits are journaled so they show up in the history, but **cannot be
undone** from it yet:

- Geometry drawn, model changed
- Telemetry link and asset binding changes made on a model (they apply to
  every twin of that model)
- Cascade rules, edits to a relationship's own properties, and deleting all
  of a twin's relationships at once
- Bulk import, project setting changed, maintenance operation

!!! tip "Recovering what undo can't"
    For an edit that can't be undone, a temporal
    [`AS OF` query](../typescript/temporal-queries.md) still has the earlier
    state, as long as the project's data-retention setting keeps that
    history.

## Viewing history

Open a project and click **History** in the sidebar. Every project member
can see it, including Readers — and everyone sees the full history, not
just their own edits. That's intentional: the history is shared team
context, not a private log, so don't put anything in a property value or
twin name you wouldn't want a teammate to see attributed to you later.

Each row shows who changed it (**Changed by**), a timestamp, the kind of
edit, the affected twin, and a summary (for example, "Moved twin
'truck-03'"). To narrow a long list:

- **Changed by**: one person (default "Anyone").
- **Kind**: one or more edit kinds.
- **When**: Any time, Last hour, Last 24 hours, Last 7 days or Last 30 days.
- **Selected twin**: only edits to the twin currently selected in the 3D
  viewer, map, graph or twin list. The list follows the selection.

Click a row to select its twin; the 3D viewer, map and graph follow.
Expand a row to see exactly what changed: each field with its before and
after value (read by the core module's `edit_diff` procedure, see
[Temporal Queries](../typescript/temporal-queries.md#editdiff)).

The list merges the twin edits (core module) and the telemetry edits
(streams, computed channels, alert rules, REST endpoints), newest first; an
icon on each row says which. Telemetry rows have no field diff yet. A
project whose telemetry module does not record history yet shows twin edits
only.

The same list is available as the **Edit History** dashboard widget.

## Undoing an edit

Undo your own edits from the row button on the History page, or press
**Ctrl+Z** (**Cmd+Z** on Mac) anywhere in the 3D viewer to undo your most
recent edit in the project. **Ctrl+Shift+Z** / **Cmd+Shift+Z** redoes. The
hotkey only ever undoes your own edits, twin or telemetry, whichever is newest.

When one of your edits can't be undone, its undo button is shown disabled,
and its tooltip says why (for example, the kind can't be undone yet). When an undo is refused, the History page shows
the server's reason.

Two rules govern what can be undone:

- **Who may undo.** On the server, any project **Writer** may undo any
  edit; a Reader cannot. In the webclient, everyone undoes their own edits,
  and **project and org admins** also see a **Revert** button on other
  people's edits. Revert asks for confirmation first, and the revert is
  recorded in the history under the admin's name. SDK and MCP callers with
  the Writer role can undo anyone's edit.
- **An edit is undoable only while it's the latest live change touching its
  targets.** If the same twin has been changed again since, by you or
  anyone else, undo refuses with a conflict message naming the newer edit.
  Undo that one first, then work backward.

The Undo entry is always journaled under the person who undid it, and the
original row is marked as undone by them.

Redo is just undo applied to an undo: undoing an "Undo" entry re-applies
the original change.

Under the hood, undo reads the pre-edit state **server-side**: the core
module's `undo_before_state` procedure looks up the state just before the
edit in temporal history and hands it to the `undo_edit` reducer. Your
client never needs temporal query access of its own — a Writer role on the
project is enough.

Some kinds get special handling:

- **Undoing a twin deletion brings the whole twin back** under the same
  twin id: its model, location, properties, components, relationships in
  both directions with their property values, telemetry and DoF links, and
  its asset, Unreal class, mesh section and geometry bindings. It happens in
  one step on the server: either everything comes back or nothing changes.
  Redoing it deletes the twin again.
- **Undoing a twin creation deletes the twin**, with no extra confirmation
  beyond the normal undo action — treat it like any other destructive
  action.
- **Redoing a twin creation brings the twin back** the same way as undoing
  a deletion.
- **Some restored items get a new id.** Undoing an unlink or a deleted
  telemetry link creates the relationship or link again under a new id, and
  a restored twin keeps its own id but its properties, components,
  relationships and links get new ones, so a script or integration that
  kept an old id has to look it up again.

A deleted twin can't be brought back, and nothing is changed, when:

- a twin with the same id exists again (live or orphaned);
- a newer edit touched the twin or the whole project since;
- the history from just before the deletion is older than the project's
  data-retention setting keeps;
- the twin is very large (more than 500 property values or 200
  relationships): restore it by re-importing instead;
- its model, or a component its model used to declare, is gone;
- a twin at the other end of one of its relationships no longer exists (the
  message names that twin).

## Agent-performed edits

When an AI assistant makes a change on your behalf, the edit is still
recorded under **your** identity — the assistant acts with your own
permissions, it isn't a separate actor for undo or permission purposes.
The row also carries provenance saying which assistant made it, shown in
the History page as **"{Assistant} · on behalf of {your name}"**.

That provenance is declared by the writing client itself; it isn't
independently verified. Treat it as helpful attribution for understanding
what happened, not a cryptographic guarantee of who did what.

## Using it from an AI assistant or the MCP server

The [MCP server](../mcp-server/setup.md) exposes two tools over the same
journal:

- **`list_edits`** — read the history, optionally filtered by actor.
- **`undo_edit`** — reverse a specific edit by its id.

AI chat assistants built on the [Agent SDK](../typescript/agent-sdk.md) can
call `list_edits` to explain what changed, and can undo edits **made in
that same chat** (`agentUndo`). They can't undo your own or other people's
edits; that you do yourself, from the History page or the hotkey.

## Operational history, not an audit log

This is operational history for your team — a convenient, generally
complete record of who did what — not a guaranteed audit trail. Writing a
history row never blocks the edit it describes: if the journal write
itself fails, the edit still goes through, and in that rare case the row
just won't appear. Don't rely on it as a compliance-grade or tamper-proof
record.

## Related

- [Core Concepts](../concepts.md) — roles and permissions
- [MCP Server Setup](../mcp-server/setup.md) — `list_edits` / `undo_edit`
  tool reference

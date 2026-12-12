# Edit history and undo

Open **History** in your project's sidebar to find out who changed a twin,
compare values before and after an edit, or [undo a change](#undoing-an-edit).
The **Edit History** dashboard widget shows the same list.

Every project member, including Readers, can see the team's history.
Keep this in mind when entering twin names or property values.

## What's journaled

| You can undo | What undo does |
|---|---|
| Moving or rotating a twin | Restores its previous location or orientation. |
| Creating or deleting a twin | Deletes the new twin or [restores the deleted twin](#restoring-a-deleted-twin). |
| Changing a property | Restores the previous scalar or structured value, including updates from the property editor, integrations and AI assistants using JSON. |
| Changing a telemetry link on a twin | Restores a degree of freedom (DoF) binding or link, a telemetry link or the stream driving dynamic location. |
| Linking, unlinking or retargeting a relationship | Reverses the change. Restoring a relationship also restores its property values. |
| Changing an asset binding on a twin | Restores the asset, Unreal class, mesh section or geometry binding. |

History also records these changes **without an undo action**.

- Drawing geometry or changing a model, including its telemetry links and asset bindings.
- Changing cascade rules, editing a relationship's properties or removing all of a twin's relationships at once.
- Bulk imports, project settings and maintenance operations.

!!! tip "Recovering what undo can't"
    For an edit that can't be undone, a temporal
    [`AS OF` query](../typescript/temporal-queries.md) still has the earlier
    state, as long as the project's data-retention setting keeps that
    history.

## Viewing history

Each row shows the author, timestamp, edit type, affected twin and a
summary such as “Moved twin 'truck-03'.” Filter a long list by **Changed by**
(one person or Anyone), **Kind** (one or more edit types) or **When**
(any time, last hour, 24 hours, 7 days or 30 days). Turn on **Selected twin**
to follow the current selection in the viewer, map, graph or twin list.

Click a row to select its twin across views. Expand it to compare each
field's previous and current values. The Core module supplies this
comparison through [`edit_diff`](../typescript/temporal-queries.md#editdiff).

Icons distinguish Core and Telemetry changes in the combined list, newest
first. Telemetry history covers streams, computed channels, alert rules and
REST endpoints. It has no field comparisons. Projects with an older
Telemetry module may show only Core edits.

## Undoing an edit

Choose **Undo** on one of your rows. In the 3D viewer, **Ctrl+Z**
(**Cmd+Z** on Mac) reverses your latest twin or telemetry edit in the
project. Use **Ctrl+Shift+Z** or **Cmd+Shift+Z** to redo it.

!!! warning "Undoing a creation deletes the twin immediately"
    There's no extra confirmation. Redo restores the twin under the same
    conditions as undoing a deletion.

### Who can undo?

Readers can inspect edits. In the web client, Writers can undo their own
edits. Project and organization administrators can also choose **Revert**
on another person's edit and confirm. Through the SDK or MCP, any Writer
can undo another person's edit.

Each undo creates a new entry under the person who performed it and
marks the original row as undone. Undo that new entry to redo the change.

### Why is undo unavailable?

Hover over a disabled button for the reason. If the server refuses a
request, **History** shows its explanation. You can only undo the latest
active edit affecting the same targets. If someone moved a twin after
you rotated it, for example, undo the move first. Work backward from
the newer edit named in the conflict message.

The server retrieves the earlier state for you. The Core
module's `undo_before_state` procedure looks up the state just before the
edit in temporal history and hands it to the `undo_edit` reducer. Your
client never needs temporal query access of its own — a Writer role on the
project is enough.

### Restoring a deleted twin

The server restores the original twin ID, model, location, properties,
components, incoming and outgoing relationships with their property
values, telemetry and DoF links, asset, Unreal class, mesh section and
geometry bindings. Either everything returns or nothing changes.
Redoing the deletion removes the twin again.

**Look up related IDs again.** Restored properties, components,
relationships and links get new IDs. This also applies when you undo
an unlink or telemetry link deletion.

Restoration fails if any of the following apply.

- A live or orphaned twin already uses that ID.
- A newer edit affected that twin or the whole project.
- The project's retention period no longer covers the moment before deletion.
- The twin had more than 500 property values or 200 relationships. Re-import it instead.
- The model or one of its original component declarations is gone.
- A related twin is missing. The error names that twin.

## Agent-performed edits

An assistant acting on your behalf uses your permissions. Its edits count
as yours for undo. **History** displays **{Assistant} · on behalf of
{your name}**. The client supplies the assistant name, so that part of
the attribution is unverified.

## Using it from an AI assistant or the MCP server

The [MCP server](../mcp-server/setup.md) exposes two tools over the same
journal:

- **`list_edits`** — read the history, optionally filtered by actor.
- **`undo_edit`** — reverse a specific edit by its id.

AI chat assistants built on the [Agent SDK](../typescript/agent-sdk.md) can
call `list_edits` to explain what changed, and can undo edits **made in
that same chat** (`agentUndo`). They can't undo your own or other people's
edits. Use **History** or the keyboard shortcut for your own edits.

## Limits of edit history

A change can succeed even if writing its history entry fails. Use history
for day-to-day troubleshooting. It cannot guarantee a complete or
tamper-proof audit trail.

## Related

- [Core Concepts](../concepts.md) — roles and permissions
- [MCP Server Setup](../mcp-server/setup.md) — `list_edits` / `undo_edit`
  tool reference

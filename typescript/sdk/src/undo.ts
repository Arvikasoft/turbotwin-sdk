/**
 * Client-side undo orchestration (the pre-edit state is read server-side).
 *
 * The pre-edit state is read SERVER-SIDE by the core module's
 * `undo_before_state` procedure (Writer-gated, `AS OF edit.at − 1µs` derived
 * from the journal row — never caller-supplied), which returns the typed
 * `UndoPayload` the `undo_edit` reducer expects. The client's only job is to
 * chain the two calls. One exception: bringing a deleted twin back (undoing a
 * deletion, or redoing a creation-undo) answers the `TwinRestore` marker, and
 * the `undo_twin_deletion` procedure then restores the whole twin in one
 * server-side transaction instead of `undo_edit`. A row of an edit group (one
 * call that journaled several rows, `editGroup` = `g:<first edit id>`) goes to
 * the `undo_edit_group` procedure instead, which undoes the whole group in one
 * transaction: `undo_edit` refuses a grouped row. The server owns everything
 * trust-relevant (Writer gate, the conflict check, payload↔kind validation,
 * target addressing).
 *
 * Shared by the web client (History panel + Ctrl+Z) and the MCP `undo_edit`
 * tool — one implementation, or the two would drift on the undo rules.
 *
 * Several modules keep a journal: core, telemetry, the
 * simulator and the connector, each in its own database with its own edit ids
 * and conflict rule. A row is undone by the module that wrote it. The undo of
 * every module but core is one procedure, `undo_edit(edit_id)`, that reads its
 * before-state itself; their edit groups (an agent turn) go to their own
 * `undo_edit_group`, as in core.
 */
import type { EditJournal, UndoPayload } from './generated/core/types';

/** The modules that keep an edit journal. */
export type JournalModule = 'core' | 'telemetry' | 'simulator' | 'connector';

/** A journal row and the module that wrote it. */
export type ModuleEdit<R = EditJournal> = R & { module: JournalModule };

/** What a module without a journal answers. */
export const NO_HISTORY_YET = 'This module does not record history yet.';

/** The telemetry, simulator and connector undo entry points (procedures; they read their
 *  own before-state). `undoEditGroup` is missing from bindings older than
 *  their edit groups. */
export interface TelemetryUndoConnection {
  procedures: {
    undoEdit(args: { editId: bigint }): Promise<bigint | undefined>;
    undoEditGroup?(args: { groupId: string }): Promise<string>;
  };
}

/** The journals of several modules as one list, newest first (by `at`, then
 *  edit id), each row tagged with its module. */
export function mergeJournals<R extends Pick<EditJournal, 'at' | 'editId'>>(
  journals: Partial<Record<JournalModule, readonly R[]>>,
): ModuleEdit<R>[] {
  const rows = (Object.entries(journals) as [JournalModule, readonly R[] | undefined][]).flatMap(([module, rs]) =>
    (rs ?? []).map((r) => ({ ...r, module })),
  );
  const at = (r: R) => r.at.microsSinceUnixEpoch;
  return rows.sort((a, b) => (at(a) !== at(b) ? (at(a) > at(b) ? -1 : 1) : asId(a.editId) > asId(b.editId) ? -1 : 1));
}

/** A row id that stays unique across modules (edit ids are per module). */
export const editRowId = (e: Pick<ModuleEdit, 'module' | 'editId'>): string => `${e.module}:${e.editId}`;

/** Structural — both the webclient's core connection and the MCP server's
 *  SDK connection satisfy this at runtime. */
export interface UndoCapableConnection {
  procedures: {
    undoBeforeState(args: { editId: bigint }): Promise<UndoPayload>;
    undoTwinDeletion(args: { editId: bigint }): Promise<bigint | undefined>;
    undoEditGroup(args: { groupId: string }): Promise<string>;
  };
  reducers: {
    undoEdit(args: { editId: bigint; before: UndoPayload }): Promise<void>;
  };
}

const asId = (v: unknown): bigint => BigInt(String(v));

/** Undo `edit` in `module`, the module that journaled it: for core, read the
 *  before-state server-side and call the reducer; for any other module, call
 *  its `undo_edit` procedure. A grouped row goes to
 *  the module's `undo_edit_group`. A module without one rejects with
 *  `NO_HISTORY_YET`. Otherwise rejects with the
 *  server's message on failure — the procedure's messages are user-facing
 *  ("cannot undo automatically", temporal-unavailable, …) and
 *  `EditConflict: …` strings name the conflicting edit/actor. */
export async function undoJournalEdit(
  conn: UndoCapableConnection | TelemetryUndoConnection,
  edit: EditJournal,
  module: JournalModule = 'core',
): Promise<void> {
  if (module !== 'core') {
    const t = conn as Partial<TelemetryUndoConnection>;
    if (edit.editGroup) {
      if (typeof t.procedures?.undoEditGroup !== 'function') throw new Error(NO_HISTORY_YET);
      await t.procedures.undoEditGroup({ groupId: edit.editGroup }).catch(asError);
      return;
    }
    if (typeof t.procedures?.undoEdit !== 'function') throw new Error(NO_HISTORY_YET);
    await t.procedures.undoEdit({ editId: asId(edit.editId) }).catch(asError);
    return;
  }
  const c = conn as Partial<UndoCapableConnection>;
  if (typeof c.reducers?.undoEdit !== 'function' || !c.procedures) throw new Error(NO_HISTORY_YET);
  if (edit.editGroup) {
    await c.procedures.undoEditGroup({ groupId: edit.editGroup }).catch(asError);
    return;
  }
  const editId = asId(edit.editId);
  const before = await c.procedures.undoBeforeState({ editId }).catch(asError);
  if (before.tag === 'TwinRestore') {
    await c.procedures.undoTwinDeletion({ editId }).catch(asError);
    return;
  }
  await c.reducers.undoEdit({ editId, before });
}

// The Spacetime SDK rejects a failed procedure call with the bare server string,
// not an Error, so callers that read `err.message` lost the reason. A module
// published before its journal has no such procedure.
const asError = (err: unknown): never => {
  const e = err instanceof Error ? err : new Error(String(err));
  throw /no such procedure/i.test(e.message) ? new Error(NO_HISTORY_YET) : e;
};

/** Kinds the server's `undo_before_state` can currently produce a payload
 *  for (mirrors its match arms). Some rows of these kinds are still refused:
 *  ask `undoRowRefusal` too. */
export function isUndoableKind(tag: string): boolean {
  return (
    tag === 'TwinMoved' ||
    tag === 'TwinRotated' ||
    tag === 'TwinCreated' ||
    tag === 'TwinDeleted' ||
    tag === 'PropertyChanged' ||
    tag === 'TelemetryLinkChanged' ||
    tag === 'RelationshipChanged' ||
    tag === 'AssetBindingChanged' ||
    tag === 'StreamChanged' ||
    tag === 'ChannelChanged' ||
    tag === 'AlertRuleChanged' ||
    tag === 'IntegrationChanged' ||
    tag === 'SimConfigChanged' ||
    tag === 'SimUnitChanged' ||
    tag === 'SimTuningChanged' ||
    tag === 'ConnectorChanged' ||
    tag === 'Undo'
  );
}

type RefusalRow = Pick<EditJournal, 'kind' | 'targetKind' | 'targetIds' | 'targetDetail' | 'summary'>;

/** Why the server refuses to undo this row before reading anything, or `null`.
 *  Mirrors the core module's `undo_refusal` plus its twin-level-only wiring
 *  arm, and telemetry's `undo_refusal` (its kinds are telemetry's only), with
 *  the same messages, and the connector's credential refusal. The simulator
 *  refuses only maintenance rows, which `isUndoableKind` already rules out. An `Undo` row is never refused here: it only exists
 *  because its original was undoable. */
export function undoRowRefusal(e: RefusalRow): string | null {
  const tag = e.kind.tag;
  if (tag === 'IntegrationChanged' && e.targetKind === 'rest_credential')
    return 'Credential values are secret and never kept, so a credential change cannot be undone: set the credentials again.';
  if (tag === 'ConnectorChanged' && e.targetKind === 'connector_secret')
    return 'Credential values are never written to the edit history, so a credential change cannot be undone on its own: set the credentials again.';
  if (tag === 'IntegrationChanged' && e.targetKind === 'rest_api_spec')
    return 'An OpenAPI spec change regenerates its endpoints and cannot be undone: upload, replace or delete the spec again.';
  if (tag === 'TelemetryLinkChanged' && e.targetKind !== 'twin')
    return 'Model-level DoF bindings apply to every twin of the model; undoing them is not supported yet.';
  if (tag === 'AssetBindingChanged' && e.targetKind !== 'twin')
    return 'Model-level asset bindings apply to every twin of the model; undoing them is not supported yet.';
  if (tag !== 'RelationshipChanged') return null;
  if (e.targetKind !== 'twin')
    return 'Cascade-rule edits are project-wide and cannot be undone; change or delete the rule instead.';
  if (e.targetIds.length === 1)
    return e.targetDetail != null
      ? 'Relationship property edits cannot be undone yet: the journal row does not say which relationship instance changed.'
      : "Deleting all of a twin's relationships cannot be undone (it restores many rows at once).";
  if (e.targetIds.length === 2 && /^(?:Undo of #\d+: )*Retargeted '/.test(e.summary))
    return 'This retarget was journaled without its previous target and cannot be undone; retarget it back by hand.';
  return null;
}

type JournalRow = Pick<EditJournal, 'editId' | 'kind' | 'targetKind' | 'targetIds' | 'targetDetail' | 'undoneBy' | 'editGroup'>;

/** The rows of `e`'s edit group in `rows`, oldest first; `[e]` for an ungrouped row. */
export function editGroupMembers<R extends JournalRow>(rows: readonly R[], e: R): R[] {
  if (!e.editGroup) return [e];
  return rows.filter((r) => r.editGroup === e.editGroup).sort((a, b) => (asId(a.editId) < asId(b.editId) ? -1 : 1));
}

/** Why the server refuses undoing `e`'s group as a whole, or `null`: the
 *  journal cap or prune took its first edit, so the live rows are only part of
 *  it (mirrors `group_members` in the core module). */
export function undoGroupRefusal(rows: readonly JournalRow[], e: JournalRow): string | null {
  const first = e.editGroup?.startsWith('g:') ? e.editGroup.slice(2) : null;
  if (first == null || rows.some((r) => String(r.editId) === first)) return null;
  return 'Part of this edit is older than the edit history this project keeps, so it can no longer be undone.';
}

/** The later live row that makes the server refuse undoing `e` with
 *  `EditConflict`, or `null`. Mirrors the core module's `undo_conflict`
 *  (`blocks_undo`, `separate_parts`, `undoes_a_later_edit`); `rows` is the
 *  live journal of the module that wrote `e` (the rule is per database;
 *  telemetry's has no parts, and `part` finds none in its rows). A grouped row is checked as its whole group, member by
 *  member, with the group's own rows never blocking (`undo_edit_group`).
 *  Only a hint for greying out a button: the server decides. */
export function undoBlocker<R extends JournalRow>(rows: readonly R[], e: JournalRow): R | null {
  if (!e.editGroup) return blockerOf(rows, e, null);
  for (const m of editGroupMembers(rows, e as R)) {
    const b = blockerOf(rows, m, e.editGroup);
    if (b) return b;
  }
  return null;
}

function blockerOf<R extends JournalRow>(rows: readonly R[], e: JournalRow, group: string | null): R | null {
  const id = asId(e.editId);
  return (
    rows.find((r) => {
      if (asId(r.editId) <= id || r.undoneBy != null) return false;
      if (group != null && r.editGroup === group) return false;
      // An import's receipt (`run:` mark) is no write: its chunks carry their own rows.
      const projectWide = r.targetKind === 'project' && !(r.kind.tag === 'BulkImport' && r.targetDetail?.startsWith('run:'));
      if (!projectWide && !r.targetIds.some((t) => e.targetIds.includes(t))) return false;
      if (separateParts(rows, e, r)) return false;
      // An undo (odd depth) of an edit that also came after `e` nets out.
      const o = r.kind.tag === 'Undo' ? originalAndDepth(rows, r) : null;
      return !(o != null && o.depth % 2 === 1 && asId(o.row.editId) > id);
    }) ?? null
  );
}

/** The edit an `Undo` row ultimately reverts and the hops walked, or `null`
 *  when the chain is broken (pruned) or loops. */
function originalAndDepth(rows: readonly JournalRow[], row: JournalRow): { row: JournalRow; depth: number } | null {
  let cur = row;
  let depth = 0;
  while (cur.kind.tag === 'Undo') {
    const curId = asId(cur.editId);
    const prev = rows.find((r) => r.undoneBy != null && asId(r.undoneBy) === curId);
    if (!prev || ++depth > rows.length) return null;
    cur = prev;
  }
  return { row: cur, depth };
}

/** Prefix of the part the core module records in the `targetDetail` of an
 *  `Undo` row whose original left the live journal (`RECORDED_PART`). */
const RECORDED_PART = 'part:';

/** The part of its twin a row changed, `null` for the whole target. An
 *  `Undo` row whose original left the live journal says it itself. */
function part(rows: readonly JournalRow[], row: JournalRow): string | null {
  let o = row;
  for (let hops = 0; o.kind.tag === 'Undo'; hops++) {
    const id = asId(o.editId);
    const prev = rows.find((r) => r.undoneBy != null && asId(r.undoneBy) === id);
    if (!prev) {
      const d = o.targetKind === 'twin' ? o.targetDetail : undefined;
      return d?.startsWith(RECORDED_PART) ? d.slice(RECORDED_PART.length) : null;
    }
    if (hops > rows.length) return null;
    o = prev;
  }
  if (o.targetKind !== 'twin') return null;
  if (o.targetDetail == null && o.kind.tag === 'TwinMoved') return 'location';
  if (o.targetDetail == null && o.kind.tag === 'TwinRotated') return 'orientation';
  if (o.targetDetail != null && o.kind.tag === 'PropertyChanged') return `property:${o.targetDetail}`;
  return null;
}

const nested = (x: string, y: string) => x.startsWith(y) && (x[y.length] === '.' || x[y.length] === '#');

function separateParts(rows: readonly JournalRow[], e: JournalRow, r: JournalRow): boolean {
  const a = part(rows, e);
  const b = part(rows, r);
  return a != null && b != null && a !== b && !nested(a, b) && !nested(b, a);
}

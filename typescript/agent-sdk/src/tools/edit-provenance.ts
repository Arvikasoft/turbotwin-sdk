import type { SpacetimeConnections } from '@turbotwin/sdk';
import { getCurrentAgentContext, type AgentCallContext } from '../base-agent.js';
import { awaitReducer, type CallerConnectionResolver } from './reducer-helpers.js';

/**
 * Last provenance string successfully declared on each project connection, so
 * an unchanged session doesn't re-send the reducer on every tool call. Keyed on
 * the connection object itself: the caller pool reuses one connection per
 * user across chat sessions, and a rebuilt connection (new object) naturally
 * starts undeclared again — matching the server, which drops the
 * `edit_provenance` row on disconnect.
 */
const declaredProvenance = new WeakMap<object, string>();

/**
 * The project modules an agent turn may write that keep an edit journal, each
 * its own database (EDIT-HISTORY-UNDO 2f): the turn declares its provenance
 * and opens its edit group on every one of them that is connected.
 */
export const TURN_MODULES = ['core', 'telemetry', 'simulator', 'connector'] as const;
export type TurnModule = (typeof TURN_MODULES)[number];

/**
 * The `edit_journal.session_id` an agent's caller-plane write carries. Chat
 * session only: NEVER add a turn id — HistoryPage and `list_edits` parse it
 * with a strict regex (`AGENT_SESSION_RE`).
 */
export function agentEditProvenance(agentName: string, sessionId: bigint | string): string {
  return `agent:${agentName}:${sessionId}`;
}

/**
 * One module's watermark: the highest `edit_id` in that module's journal when
 * the turn first resolved its write connections, plus that row's `at` (µs) as
 * a fingerprint of WHICH project database it was read on. Edit ids are per
 * database; a fingerprint instead of the connection object lets undo survive a
 * pool eviction, a reconnect or a project round-trip, and holds no client cache.
 *
 * An empty journal (watermark 0) has no row to fingerprint and matches any
 * project. Only a chat whose first writes went to an empty project and that
 * later wrote in another project can mis-scope its undo, a rare path.
 */
interface ModuleMark {
  watermark: bigint;
  at: string | null;
}

/** A turn's watermarks: one per module whose journal it could read. */
type TurnMark = Partial<Record<TurnModule, ModuleMark>>;

type JournalRow = { editId: unknown; at?: unknown; sessionId?: unknown; kind?: { tag?: string } };
type ModuleLike = { db: unknown } | undefined;
/** The project connections a turn writes through (a `SpacetimeConnections` slice). */
export type TurnConnections = Partial<Record<TurnModule, ModuleLike>>;

function journalRows(conn: ModuleLike): JournalRow[] | null {
  const table = (conn?.db as { edit_journal?: { iter(): Iterable<JournalRow> } } | undefined)?.edit_journal;
  return table?.iter ? Array.from(table.iter()) : null;
}

const micros = (at: unknown): string =>
  String((at as { microsSinceUnixEpoch?: bigint } | undefined)?.microsSinceUnixEpoch ?? at);

/** The watermarks of `mark` whose module's journal `conns` can read now, with its rows. */
function readable(mark: TurnMark, conns: TurnConnections): [ModuleMark, JournalRow[]][] {
  return (Object.keys(mark) as TurnModule[]).flatMap((m): [ModuleMark, JournalRow[]][] => {
    const rows = journalRows(conns[m]);
    return rows ? [[mark[m]!, rows]] : [];
  });
}

/**
 * True when `mark` was read on the databases `conns` reach. Each module keeps
 * only its newest journal rows live, so a mark whose row was trimmed since
 * reads as another database too: undo then refuses rather than guess. A
 * module not readable now is left out (undo reports it as not checked).
 */
function sameDatabase(mark: TurnMark, conns: TurnConnections): boolean {
  return readable(mark, conns).every(([m, rows]) => {
    if (m.watermark === 0n) return true;
    const row = rows.find((e) => BigInt(String(e.editId)) === m.watermark);
    return row != null && micros(row.at) === m.at;
  });
}

/** This chat journaled a non-Undo row above `mark` in some module (i.e. that turn changed something). */
function wroteAbove(mark: TurnMark, conns: TurnConnections, provenance: string): boolean {
  return readable(mark, conns).some(([m, rows]) =>
    rows.some((e) => e.sessionId === provenance && e.kind?.tag !== 'Undo' && BigInt(String(e.editId)) > m.watermark),
  );
}

/**
 * Per chat (keyed by its provenance string):
 * `latest` = the most recent turn that resolved a write connection,
 * `prev` = the most recent turn before it that actually journaled a row.
 * Taken lazily at the first write-resolver call rather than at turn start:
 * this chat's turns are serialized, so nothing of its own lands in between,
 * and it is read on the project connections the turn writes to (org-wide
 * Turbot follows the user between projects), one watermark per module. A
 * turn that resolves but journals nothing (server-rejected reducer, cancelled
 * confirm, stashed delete) is common, hence `prev`: undo falls back to it
 * when `latest` has no rows of this chat above it in any module.
 *
 * In-process, one map per runner (keyed by the turn's `agentConnections`, so
 * two orgs with the same agent name and session id stay apart), each capped at
 * MAX_WATERMARKS chats (oldest dropped); a restart forgets it and
 * undo_last_turn then says so.
 */
const turnWatermarks = new Map<object, Map<string, { latest: TurnMark; prev?: TurnMark }>>();
/**
 * Owner key for a context without `agentConnections` (a consumer's own runInAgentContext).
 * Every such context in the process shares it, so a process that runs several runners
 * must set agentConnections on each context it enters (AgentRunner does).
 */
const NO_OWNER = {};
const MAX_WATERMARKS = 1000;

function ownWatermarks(): Map<string, { latest: TurnMark; prev?: TurnMark }> {
  const owner = getCurrentAgentContext()?.agentConnections ?? NO_OWNER;
  let marks = turnWatermarks.get(owner);
  if (!marks) turnWatermarks.set(owner, (marks = new Map()));
  return marks;
}

/** Forget a stopped runner's watermarks (AgentRunner.stop). Internal, not re-exported. */
export function forgetTurnWatermarks(connections: SpacetimeConnections): void {
  turnWatermarks.delete(connections);
}
/** Turns (one AgentCallContext per streamChatReply) whose watermark is taken or must not be. */
const markedTurns = new WeakSet<AgentCallContext>();

function recordTurnWatermark(provenance: string, conns: TurnConnections): void {
  const latest: TurnMark = {};
  for (const m of TURN_MODULES) {
    const rows = journalRows(conns[m]);
    if (!rows) continue;
    let mark: ModuleMark = { watermark: 0n, at: null };
    for (const e of rows) {
      const id = BigInt(String(e.editId));
      if (id > mark.watermark) mark = { watermark: id, at: micros(e.at) };
    }
    latest[m] = mark;
  }
  if (Object.keys(latest).length === 0) return;
  const marks = ownWatermarks();
  const old = marks.get(provenance);
  // A mark read on another database may have written there: keep it as prev
  // (undo then refuses with "different project" rather than undo the wrong turn).
  const prev =
    old && (!sameDatabase(old.latest, conns) || wroteAbove(old.latest, conns, provenance)) ? old.latest : old?.prev;
  marks.delete(provenance); // re-insert = newest in Map order
  marks.set(provenance, { latest, prev });
  if (marks.size > MAX_WATERMARKS) {
    marks.delete(marks.keys().next().value!);
  }
}

/**
 * The watermarks `undo_last_turn` should use for this chat, one per module
 * the turn could read (`latest` if that turn wrote anywhere, else `prev`), so
 * every module undoes the same turn. `'elsewhere'` = the mark was read on
 * another project database; `undefined` = this process saw no writing turn.
 */
export function lastTurnWatermark(
  provenance: string,
  conns: TurnConnections,
): Partial<Record<TurnModule, bigint>> | 'elsewhere' | undefined {
  const entry = ownWatermarks().get(provenance);
  if (!entry || readable(entry.latest, conns).length === 0) return undefined;
  const mark =
    !entry.prev || (sameDatabase(entry.latest, conns) && wroteAbove(entry.latest, conns, provenance))
      ? entry.latest
      : entry.prev;
  if (!sameDatabase(mark, conns)) return 'elsewhere';
  return Object.fromEntries(Object.entries(mark).map(([m, k]) => [m, k.watermark]));
}

/** Turns whose next write resolution is an undo tool's own. */
const undoResolutions = new WeakSet<AgentCallContext>();

/**
 * The undo tools call this just before they resolve the write connections:
 * that resolution takes no watermark and opens no group, so undoing the last
 * turn does not make itself the last turn (a retry after a blocked row would
 * otherwise find nothing). The turn's next write resolution then counts as a
 * first one: it takes a new watermark and opens a fresh group on each module,
 * so a write after the undo never joins the group the undo just took back.
 */
export function skipTurnWatermark(): void {
  const ctx = getCurrentAgentContext();
  if (!ctx) return;
  markedTurns.delete(ctx);
  undoResolutions.add(ctx);
}

/** Connections whose module has no `set_edit_group` (an older module, or bindings without it): asked once. */
const noEditGroup = new WeakSet<object>();
/** Connections whose module has no `set_edit_provenance`: asked once. */
const noProvenance = new WeakSet<object>();

type JournalReducers = {
  reducers?: {
    setEditGroup?(args: { open: boolean }): Promise<void>;
    setEditProvenance?(args: { provenance: string }): Promise<void>;
  };
};

/**
 * Start a new edit group on `conn` for this turn: every edit the turn makes
 * through it that can be undone together joins one group, which History
 * shows as one row and one undo takes back (`undo_last_turn` undoes the whole
 * group through any member). Each module names its own group at its first
 * row, so a module the turn never writes keeps none. Fail-soft like the
 * provenance: without it the turn's edits there stay single rows.
 *
 * The caller pool shares one connection per user, so two chats of one person
 * that write at the same moment can land in each other's group, as their
 * provenance can. One person rarely runs two writing chats at once.
 */
async function openTurnGroup(conn: JournalReducers, module: TurnModule): Promise<void> {
  const reducers = conn.reducers;
  if (noEditGroup.has(conn)) return;
  if (typeof reducers?.setEditGroup !== 'function') return void noEditGroup.add(conn);
  try {
    await awaitReducer(() => reducers.setEditGroup!({ open: true }), 'setEditGroup', 5_000);
  } catch (err) {
    if (/no such reducer/i.test(String(err))) noEditGroup.add(conn);
    else console.warn(`[agent-sdk] ${module} setEditGroup failed (this turn's edits there stay single rows): ${err}`);
  }
}

/** Declare `provenance` on `conn`, once per connection (fail-soft). */
async function declareProvenance(conn: JournalReducers, module: TurnModule, provenance: string): Promise<void> {
  const reducers = conn.reducers;
  if (declaredProvenance.get(conn) === provenance || noProvenance.has(conn)) return;
  if (typeof reducers?.setEditProvenance !== 'function') return void noProvenance.add(conn);
  try {
    await awaitReducer(() => reducers.setEditProvenance!({ provenance }), 'setEditProvenance', 5_000);
    declaredProvenance.set(conn, provenance);
  } catch (err) {
    if (/no such reducer/i.test(String(err))) noProvenance.add(conn);
    else console.warn(`[agent-sdk] ${module} setEditProvenance failed (edits there will journal as direct): ${err}`);
  }
}

/**
 * Wrap a {@link CallerConnectionResolver} so every resolved caller-plane
 * project connection (core, plus telemetry, the simulator and the connector when connected)
 * has declared `agent:{agentName}:{chatSessionId}` via that module's
 * `set_edit_provenance` reducer before any write runs on it, and has opened
 * this turn's edit group there (`set_edit_group`) at the turn's first
 * resolution.
 *
 * Why here: caller-plane writes are authed as the asking HUMAN, so a journal
 * row for an agent-performed edit is otherwise byte-identical to the human
 * doing it themselves. The declaration is connection-scoped server-side —
 * `journal()` records it in `EditJournal.session_id` — so no authoring
 * reducer signature changes and the human stays the accountable `actor`.
 *
 * Fail-soft by design: provenance is self-declared metadata, not
 * authorization. If the declaration fails (a module without the reducer,
 * timeout), the write must still go through: it just journals as direct,
 * which is exactly the pre-provenance behaviour.
 */
export function withEditProvenance(resolver: CallerConnectionResolver, agentName: string): CallerConnectionResolver {
  return async (): Promise<SpacetimeConnections | string | null> => {
    const conns = await resolver();
    if (typeof conns === 'string' || !conns?.core) return conns;

    const ctx = getCurrentAgentContext();
    const sessionId = ctx?.sessionId;
    if (ctx == null || sessionId == null) return conns;

    const provenance = agentEditProvenance(agentName, sessionId);
    const firstOfTurn = !undoResolutions.delete(ctx) && !markedTurns.has(ctx);
    if (firstOfTurn) {
      markedTurns.add(ctx);
      recordTurnWatermark(provenance, conns);
    }
    // Separate databases: each module in parallel, each one group then provenance.
    await Promise.all(
      TURN_MODULES.filter((m) => conns[m]).map(async (m) => {
        const conn = conns[m] as JournalReducers;
        if (firstOfTurn) await openTurnGroup(conn, m);
        await declareProvenance(conn, m, provenance);
      }),
    );
    return conns;
  };
}

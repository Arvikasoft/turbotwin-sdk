/**
 * Edits older than the live journal, read from temporal history.
 *
 * The core module's live `edit_journal` keeps the newest 2000 edits; the
 * `journal_history` procedure (Reader-gated) reads the trimmed ones from
 * temporal history back to the database's retention floor. It pages by
 * `editId` ascending, so the newest edits of a window are its last page.
 * Shared by the `list_edits` tool and the webclient History page.
 */
import { Timestamp, type Identity } from 'spacetimedb';
import type { EditJournal, JournalHistoryPage } from './generated/core/types';

/** The most rows one `journal_history` page returns. */
export const JOURNAL_HISTORY_MAX_LIMIT = 500;

export interface JournalHistoryConnection {
  procedures: {
    journalHistory(args: {
      from: Timestamp;
      to: Timestamp;
      actor: Identity | undefined;
      limit: number;
      offset: number;
    }): Promise<JournalHistoryPage>;
  };
}

/** True when `conn` can call `journal_history` (a core module from before it cannot). */
export function hasJournalHistory(conn: unknown): conn is JournalHistoryConnection {
  const procs = (conn as { procedures?: Record<string, unknown> } | null | undefined)?.procedures;
  return typeof procs?.journalHistory === 'function';
}

/**
 * The newest `limit` (1..=500) edits made in `[from, to]` (by `actor` when
 * given), `editId` ascending, with the window's total and the history floor.
 * One call when the window fits one page, else a second for its last page.
 */
export async function newestJournalEdits(
  conn: JournalHistoryConnection,
  args: { from: Timestamp; to: Timestamp; actor?: Identity; limit: number },
): Promise<{ edits: EditJournal[]; total: number; historyFloor?: Timestamp }> {
  const limit = Math.min(Math.max(Math.floor(args.limit), 1), JOURNAL_HISTORY_MAX_LIMIT);
  const call = (offset: number) =>
    conn.procedures.journalHistory({ from: args.from, to: args.to, actor: args.actor, limit, offset });
  let page = await call(0);
  if (page.nextOffset != null) page = await call(page.total - limit);
  return { edits: page.rows, total: page.total, historyFloor: page.historyFloor };
}

/** How far back one older read looks first. */
export const OLDER_WINDOW_MICROS = 86_400_000_000n; // one day

/**
 * The newest `limit` edits of the day just older than `oldest` (the oldest
 * edit the caller shows; none = now), and whether older ones remain. The
 * window ends AT `oldest.at`, so an older edit of the same transaction is
 * kept. A window with no edits doubles and moves further back, until it finds
 * edits or reaches the history floor. The read never starts at 0, because a
 * `journal_history` call takes longer the more history its window covers
 * (about 60 s for 0..now on a project with 70k edits).
 * Edit ids count up from 1, so an oldest id above 1 means older edits exist.
 */
export async function editsBefore(
  conn: JournalHistoryConnection,
  oldest: EditJournal | undefined,
  limit: number,
): Promise<{ edits: EditJournal[]; more: boolean; historyFloor?: Timestamp }> {
  let to = (oldest?.at ?? Timestamp.now()).microsSinceUnixEpoch;
  for (let span = OLDER_WINDOW_MICROS; ; span *= 2n) {
    const from = to > span ? to - span : 0n;
    const page = await newestJournalEdits(conn, { from: new Timestamp(from), to: new Timestamp(to), limit });
    const edits = oldest ? page.edits.filter((e) => e.editId < oldest.editId) : page.edits;
    const floor = page.historyFloor?.microsSinceUnixEpoch ?? 0n;
    const minId = edits[0]?.editId ?? oldest?.editId;
    const more = (minId === undefined || minId > 1n) && from > floor;
    if (page.total > page.edits.length) return { edits, more: true, historyFloor: page.historyFloor };
    if (edits.length || !more) return { edits, more, historyFloor: page.historyFloor };
    to = from - 1n;
  }
}

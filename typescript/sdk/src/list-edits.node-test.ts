/**
 * `list_edits` reads the live journal, or with `from`/`to` the core module's
 * `journal_history` procedure (the rows the live journal trimmed). Pins the
 * routing, the newest-first last page, the identity filter and the refusals.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { Identity, Timestamp } from 'spacetimedb';
import { listEdits, type TwinCoreConnectionLike } from './tool-handlers/twin';
import { editsBefore } from './journal-history';

const HEX = 'c2'.repeat(32);
const edit = (id: number) => ({
  editId: BigInt(id),
  actorLabel: HEX,
  at: new Timestamp(BigInt(id) * 1_000_000n),
  kind: { tag: 'TwinMoved' },
  summary: `edit ${id}`,
});

function conn(history: number[] | null, calls: unknown[] = []): TwinCoreConnectionLike {
  const base = {
    db: {
      digital_twin: { iter: () => [], twinId: { find: () => undefined } },
      twin_property: { iter: () => [] },
      dtdl_interface: { dtmi: { find: () => undefined } },
      edit_journal: { iter: () => [edit(9), edit(10)] },
    },
    reducers: { updateTwinPropertiesFromJson: async () => {} },
  };
  if (!history) return base;
  return {
    ...base,
    procedures: {
      // The procedure pages by editId ascending.
      async journalHistory(args: { limit: number; offset: number }) {
        calls.push(args);
        const rows = history.slice(args.offset, args.offset + args.limit).map(edit);
        const end = args.offset + rows.length;
        return { rows, total: history.length, nextOffset: end < history.length ? end : undefined };
      },
    },
  };
}

test('without from/to the live journal answers', async () => {
  const out = JSON.parse(await listEdits(conn([1, 2]), {}));
  assert.deepEqual(
    out.edits.map((e: { editId: string }) => e.editId),
    ['10', '9'],
  );
  assert.equal(out.source, undefined);
});

test('from/to read the newest edits of the window from history, newest first', async () => {
  const calls: Array<{ limit: number; offset: number }> = [];
  const out = JSON.parse(
    await listEdits(conn([1, 2, 3, 4, 5], calls), { from: '2026-01-01T00:00:00Z', to: '2026-02-01T00:00:00Z', limit: 2 }),
  );
  assert.equal(out.source, 'history');
  assert.equal(out.totalCount, 5);
  assert.deepEqual(
    out.edits.map((e: { editId: string }) => e.editId),
    ['5', '4'],
  );
  // The window is larger than one page: a second call reads its last page.
  assert.deepEqual(
    calls.map((c) => c.offset),
    [0, 3],
  );
});

test('editsBefore ends the window at the oldest shown edit and keeps only older ids', async () => {
  const calls: Array<{ to: Timestamp }> = [];
  // Edits 3 and 4 share the oldest shown edit's (4) timestamp.
  const history = [1, 2, 3, 4].map((id) => ({ ...edit(id), at: new Timestamp(id >= 3 ? 3n : BigInt(id)) }));
  const c = {
    procedures: {
      async journalHistory(args: { to: Timestamp; limit: number; offset: number }) {
        calls.push(args);
        const inWindow = history.filter((e) => e.at.microsSinceUnixEpoch <= args.to.microsSinceUnixEpoch);
        const rows = inWindow.slice(args.offset, args.offset + args.limit);
        const end = args.offset + rows.length;
        return { rows, total: inWindow.length, nextOffset: end < inWindow.length ? end : undefined } as never;
      },
    },
  };
  const out = await editsBefore(c, history[3] as never, 2);
  assert.equal(calls[0].to.microsSinceUnixEpoch, 3n);
  assert.deepEqual(
    out.edits.map((e) => e.editId),
    [3n],
  );
  assert.equal(out.more, true);
  const rest = await editsBefore(c, history[2] as never, 10);
  assert.deepEqual(
    rest.edits.map((e) => e.editId),
    [1n, 2n],
  );
  assert.equal(rest.more, false);
});

test('a full actor identity goes to the procedure; a bad time or an old module is refused', async () => {
  const calls: Array<{ actor?: Identity }> = [];
  await listEdits(conn([1], calls), { to: '2026-02-01T00:00:00Z', actor: `0x${HEX}` });
  assert.ok(calls[0].actor?.isEqual(Identity.fromString(HEX)));
  assert.match(await listEdits(conn([1]), { from: 'last tuesday' }), /Invalid time "last tuesday"/);
  assert.match(await listEdits(conn(null), { from: '2026-01-01' }), /predates journal_history/);
});

const DAY = 86_400_000_000n;
const at = (id: number, micros: bigint) => ({ ...edit(id), at: new Timestamp(micros) });
function windowed(history: ReturnType<typeof at>[], calls: Array<{ from: Timestamp; to: Timestamp }>) {
  return {
    procedures: {
      async journalHistory(args: { from: Timestamp; to: Timestamp; limit: number; offset: number }) {
        calls.push(args);
        const t = (e: { at: Timestamp }) => e.at.microsSinceUnixEpoch;
        const inWindow = history.filter((e) => t(e) >= args.from.microsSinceUnixEpoch && t(e) <= args.to.microsSinceUnixEpoch);
        const rows = inWindow.slice(args.offset, args.offset + args.limit);
        const end = args.offset + rows.length;
        return { rows, total: inWindow.length, nextOffset: end < inWindow.length ? end : undefined } as never;
      },
    },
  };
}

test('editsBefore reads one day back, doubles the window over a quiet gap and never starts at 0', async () => {
  const calls: Array<{ from: Timestamp; to: Timestamp }> = [];
  const history = [at(1, 10n * DAY), at(2, 10n * DAY + 1n), at(3, 40n * DAY)];
  const out = await editsBefore(windowed(history, calls), history[2] as never, 50);
  assert.equal(calls[0].from.microsSinceUnixEpoch, 39n * DAY);
  assert.equal(calls[0].to.microsSinceUnixEpoch, 40n * DAY);
  assert.deepEqual(
    calls.map((c) => (c.to.microsSinceUnixEpoch - c.from.microsSinceUnixEpoch + 1n) / DAY),
    [1n, 2n, 4n, 8n, 16n],
  );
  assert.ok(calls.every((c) => c.from.microsSinceUnixEpoch > 0n));
  assert.deepEqual(
    out.edits.map((e) => e.editId),
    [1n, 2n],
  );
  // Edit ids count up from 1: with edit 1 loaded, nothing older exists.
  assert.equal(out.more, false);
});

test('editsBefore says more while the oldest loaded id is above 1, and stops at an empty history', async () => {
  const history = [at(7, 5n * DAY), at(8, 5n * DAY + 1n)];
  const out = await editsBefore(windowed(history, []), history[1] as never, 50);
  assert.deepEqual(
    out.edits.map((e) => e.editId),
    [7n],
  );
  assert.equal(out.more, true);
  const calls: Array<{ from: Timestamp; to: Timestamp }> = [];
  const none = await editsBefore(windowed(history, calls), history[0] as never, 50);
  assert.deepEqual(none.edits, []);
  assert.equal(none.more, false);
  assert.equal(calls.at(-1)?.from.microsSinceUnixEpoch, 0n);
});

test('list_edits with only `to` reads the day before it', async () => {
  const calls: Array<{ from: Timestamp; to: Timestamp }> = [];
  await listEdits(conn([1], calls), { to: '2026-02-01T00:00:00Z' });
  assert.equal(calls[0].to.microsSinceUnixEpoch - calls[0].from.microsSinceUnixEpoch, DAY);
});

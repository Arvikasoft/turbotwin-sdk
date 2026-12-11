/**
 * Five MCP tools need `player_focus`, `session`, `session_participant`
 * (multiplayer) and `project` (org). Those tables are private and exist in the
 * generated bindings only as per-user views (`my_player_focuses`,
 * `my_sessions`, `my_session_participants`, `my_projects`). A read of the
 * private table would come back empty through optional chaining, so the tool
 * would always answer "not found".
 *
 * The fake db below exposes ONLY the generated bindings' table accessors
 * (camelCase + snake aliases) and throws on anything else, so a read of a
 * table that no longer exists fails the test instead of yielding [].
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { tables as mpTables } from '../../packages/turbotwin-sdk/src/generated/multiplayer/index.ts';
import { tables as orgTables } from '../../packages/turbotwin-sdk/src/generated/org/index.ts';
import { createMultiplayerTools } from '../src/tools/multiplayer-tools.ts';
import { createSessionTools } from '../src/tools/session-tools.ts';
import { createConnectionTools } from '../src/tools/connection-tools.ts';

function strictDb(tables, rows) {
  const known = new Set(Object.keys(tables));
  return new Proxy(
    {},
    {
      get(_t, key) {
        if (typeof key !== 'string') return undefined;
        if (!known.has(key)) throw new Error(`db.${key} is not a table in the generated bindings`);
        return { iter: () => rows[key] ?? [] };
      },
    },
  );
}

const presenceRows = [{ presenceId: 1n, projectId: 'p1', isConnected: true, displayName: 'Ann', userIdentity: { toHexString: () => 'aa' } }];
const mpDb = strictDb(mpTables, {
  presence_state: presenceRows,
  my_player_focuses: [{ presenceId: 1n, projectId: 'p1', focusedTwinId: 'twin-1' }],
  discoverable_sessions: [{ sessionId: 7n, scope: 'p1', sessionType: { tag: 'Default' }, title: 'Room', status: { tag: 'Active' } }],
  my_session_participants: [{ sessionId: 7n, role: { tag: 'Member' }, isActive: true }],
  my_sessions: [{ sessionId: 7n, role: { tag: 'Member' }, isActive: true }],
});
const orgDb = strictDb(orgTables, {
  my_projects: [{ projectName: 'proj-a', displayName: 'Project A', status: { tag: 'Active' }, createdAt: '2026-01-01' }],
});

const ctx = {
  // presence_state is a plain table: the presence tools read it one-off.
  connections: { multiplayer: { db: mpDb, identity: null, sql: async () => ({ tables: [{ rows: presenceRows }] }) }, org: { db: orgDb } },
  orgInfo: { projectName: 'p1', orgName: 'org-a' },
};

const byName = Object.fromEntries([...createMultiplayerTools(ctx), ...createSessionTools(ctx), ...createConnectionTools(ctx)].map((t) => [t.name, t]));
const run = async (name, args = {}) => (await byName[name].handler(args)).content[0].text;

test('get_player_context / get_focused_twins read my_player_focuses', async () => {
  assert.match(await run('get_player_context'), /twin-1/);
  assert.match(await run('get_focused_twins'), /twin-1/);
});

test('get_session_info / list_my_sessions read discoverable_sessions + my_* views', async () => {
  const info = JSON.parse(await run('get_session_info', { sessionId: '7' }));
  assert.equal(info.participantCount, 1);
  const mine = JSON.parse(await run('list_my_sessions'));
  assert.equal(mine.sessions.length, 1);
  assert.equal(mine.sessions[0].title, 'Room');
});

test('list_projects reads my_projects', async () => {
  const out = JSON.parse(await run('list_projects'));
  assert.equal(out.projects[0].name, 'proj-a');
});

// An org admin/viewer holds no ProjectUser row on most projects, so `my_projects`
// (members + public only) hid every project they can open but did not join —
// "mineone" was missing for an org admin although the webclient listed it.
const envelope = (data) => JSON.stringify({ success: true, data });
const listWith = async (adminListProjects) => {
  const adminCtx = {
    connections: { org: { db: orgDb, procedures: { adminListProjects } } },
    orgInfo: { orgName: 'org-a' },
  };
  const tool = createConnectionTools(adminCtx).find((t) => t.name === 'list_projects');
  return (await tool.handler({})).content[0].text;
};

test('list_projects: an org admin gets every project from admin_list_projects', async () => {
  const out = JSON.parse(
    await listWith(async () =>
      envelope({
        projects: [
          { project_name: 'proj-a', display_name: 'Project A', status: 'Active', created_at: 1_767_225_600_000_000 },
          { project_name: 'mineone', display_name: 'Mine One', status: 'Active', created_at: 1_767_225_600_000_000 },
        ],
      }),
    ),
  );
  assert.deepEqual(
    out.projects.map((p) => p.name),
    ['proj-a', 'mineone'],
  );
  assert.equal(out.projects[1].status, 'Active');
  assert.equal(out.projects[1].createdAt, '2026-01-01T00:00:00.000Z');
  assert.equal(out.note, undefined);
});

test('list_projects: a member (role refused) falls back to my_projects silently', async () => {
  const out = JSON.parse(await listWith(async () => JSON.stringify({ success: false, error: 'Org admin (or viewer) role required' })));
  assert.deepEqual(
    out.projects.map((p) => p.name),
    ['proj-a'],
  );
  assert.equal(out.note, undefined);
});

test('list_projects: a failed admin call says the list may be partial', async () => {
  const out = JSON.parse(
    await listWith(async () => {
      throw new Error('HTTP 402 energy');
    }),
  );
  assert.deepEqual(
    out.projects.map((p) => p.name),
    ['proj-a'],
  );
  assert.match(out.note, /admin_list_projects failed.*402/);
});

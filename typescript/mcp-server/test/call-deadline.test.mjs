/**
 * A reducer or procedure call in flight when its connection closes (a server restart, a deploy)
 * never settles: the SDK drops the pending call and the reply never comes. Without a deadline,
 * list_projects hung for 30 minutes across a dev deploy, and the client gave up on the MCP.
 * boundCalls() gives every reducer and procedure call on ctx.connections CALL_TIMEOUT_MS,
 * including a connection the manager writes into the record later, on a reconnect.
 *
 * Run: npm test
 */
import { test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';

const { createConnectionTools } = await import('../src/tools/connection-tools.ts');
const { createChatTools } = await import('../src/tools/chat-tools.ts');
const { createAlertTools } = await import('../src/tools/alert-tools.ts');
const { CALL_TIMEOUT_MS, boundCalls } = await import('../src/tools/types.ts');

const never = () => new Promise(() => {});

/** Start `run` with fake timers, move the clock past the deadline, and return what it settles to. */
async function afterDeadline(run) {
  vi.useFakeTimers({ toFake: ['setTimeout', 'clearTimeout'] });
  try {
    const settled = run().then(
      (v) => v,
      (e) => e,
    );
    await new Promise((r) => setImmediate(r)); // let it reach its call
    vi.advanceTimersByTime(CALL_TIMEOUT_MS);
    return await settled;
  } finally {
    vi.useRealTimers();
  }
}
const text =
  (tool, args = {}) =>
  () =>
    tool.handler(args).then((r) => r.content[0].text);

test('list_projects answers when admin_list_projects never replies', async () => {
  const org = { procedures: { adminListProjects: never }, db: { my_projects: { iter: () => [][Symbol.iterator]() } } };
  const tool = createConnectionTools({ orgInfo: { orgName: 'acme' }, connections: boundCalls({ org }) }).find((t) => t.name === 'list_projects');
  assert.match(await afterDeadline(text(tool)), /admin_list_projects failed \(adminListProjects timed out/);
});

test('query_chat_history answers when chat_history never replies', async () => {
  const multiplayer = { procedures: { chatHistory: never } };
  const tool = createChatTools({ connections: boundCalls({ multiplayer }) }).find((t) => t.name === 'query_chat_history');
  assert.match(await afterDeadline(text(tool, { timeRange: 'last 24 hours' })), /chatHistory timed out/);
});

test('a write tool answers when its reducer never replies, and says the write may still land', async () => {
  const telemetry = { reducers: { acknowledgeAlertEvent: never } };
  const tool = createAlertTools({ connections: boundCalls({ telemetry }) }).find((t) => t.name === 'acknowledge_alert_event');
  assert.match(await afterDeadline(text(tool, { eventId: '7' })), /acknowledgeAlertEvent timed out after 30 s.*check before you retry/);
});

test('a connection the manager writes into the record later (a reconnect) is bounded too', async () => {
  const record = {};
  const connections = boundCalls(record);
  record.core = { reducers: { addModels: never } };
  const err = await afterDeadline(() => connections.core.reducers.addModels({ models: [] }));
  assert.match(String(err), /addModels timed out/);
});

test('a call that answers in time keeps its value and its error', async () => {
  const conn = {
    reducers: {
      ok: async (a) => a.n + 1,
      bad: async () => {
        throw new Error('twin not found');
      },
    },
  };
  const { core } = boundCalls({ core: conn });
  assert.equal(await core.reducers.ok({ n: 1 }), 2);
  await assert.rejects(core.reducers.bad(), /twin not found/);
  assert.equal(boundCalls({ core: conn }).core.reducers, core.reducers, 'a connection is wrapped once');
});

test('every place the MCP sets ctx.connections bounds it', () => {
  const src = join(import.meta.dirname, '../src');
  const files = readdirSync(src, { recursive: true })
    .filter((f) => f.endsWith('.ts'))
    .map((f) => join(src, f));
  const sets = files.flatMap((f) =>
    readFileSync(f, 'utf8')
      .split('\n')
      .filter((l) => /\bctx\.connections\s*=[^=]|^\s*connections(,|: (?!SpacetimeConnections))/.test(l))
      .map((l) => `${f}: ${l.trim()}`),
  );
  assert.ok(sets.length >= 2, `found ${sets.length}`);
  assert.deepEqual(
    sets.filter((l) => !l.includes('boundCalls(')),
    [],
  );
});

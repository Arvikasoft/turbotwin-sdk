/**
 * agent_memory: the logged-in person's view of the org agents' /memories tree.
 * They read the org notes and read and change their own user notes; project
 * notes are not readable here (they come with a handoff bundle), and the scope
 * always comes from the connection's identity, never from the arguments.
 *
 * Run: npm test
 */
import { test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createMemoryTools } from '../src/tools/memory-tools.ts';

const ALICE = 'a'.repeat(64);
const BOB = 'b'.repeat(64);

function memoryConn(files, { subscribeFails = false } = {}) {
  const rows = new Map(files.map(([scope, path, content]) => [`${scope}|${path}`, { scope, path, content }]));
  const writes = [];
  return {
    writes,
    identity: { toHexString: () => ALICE },
    db: { my_memory_files: { iter: () => rows.values() } },
    subscriptionBuilder() {
      const cb = {};
      const b = {
        onApplied: (f) => ((cb.applied = f), b),
        onError: (f) => ((cb.error = f), b),
        // Applied a moment later, as on a real connection.
        subscribe: () => setTimeout(() => (subscribeFails ? cb.error?.({}, new Error('no such table')) : cb.applied?.()), 5),
      };
      return b;
    },
    reducers: {
      writeMemoryFile: async (a) => {
        writes.push(a);
        rows.set(`${a.scope}|${a.path}`, { ...a });
      },
      deleteMemoryFile: async (a) => {
        writes.push(a);
        rows.delete(`${a.scope}|${a.path}`);
      },
    },
  };
}

function tool(conn) {
  const t = createMemoryTools({ connections: { memory: conn } }).find((d) => d.name === 'agent_memory');
  return async (args) => (await t.handler(args)).content[0].text;
}

test('the first call waits for its own subscription and lists org notes, own notes and the closed project directory', async () => {
  const run = tool(
    memoryConn([
      ['org', 'glossary.md', 'pit = open mine'],
      [`user:${ALICE}`, 'prefs.md', 'metric'],
    ]),
  );
  assert.equal(
    await run({ command: 'view', path: '/memories' }),
    "Here're the files and directories up to 2 levels deep in /memories, excluding hidden items and node_modules:\n" +
      '21B\t/memories\n' +
      '15B\t/memories/org\n' +
      '15B\t/memories/org/glossary.md\n' +
      '-\t/memories/project (comes with a handoff bundle)\n' +
      '6B\t/memories/user\n' +
      '6B\t/memories/user/prefs.md',
  );
});

test("writes go to the person's own user scope only", async () => {
  const conn = memoryConn([[`user:${BOB}`, 'prefs.md', 'BOB']]);
  const run = tool(conn);
  const path = '/memories/user/prefs.md';
  assert.equal(await run({ command: 'create', path, file_text: 'units: metric\nanswers: short' }), `File created successfully at: ${path}`);
  assert.deepEqual(conn.writes, [{ scope: `user:${ALICE}`, path: 'prefs.md', content: 'units: metric\nanswers: short' }]);
  assert.match(await run({ command: 'str_replace', path, old_str: 'short', new_str: 'long' }), /has been edited/);
  assert.equal(await run({ command: 'view', path }), `Here's the content of ${path} with line numbers:\n     1\tunits: metric\n     2\tanswers: long`);
  assert.equal(await run({ command: 'delete', path }), `Successfully deleted ${path}`);
  assert.equal(conn.writes.length, 3);
  assert.ok(conn.writes.every((w) => w.scope === `user:${ALICE}`));
});

test('org notes are read-only and project notes point at the handoff bundle', async () => {
  const conn = memoryConn([['org', 'glossary.md', 'pit = open mine']]);
  const run = tool(conn);
  assert.match(await run({ command: 'view', path: '/memories/org/glossary.md' }), /1\tpit = open mine/);
  assert.equal(
    await run({ command: 'create', path: '/memories/org/glossary.md', file_text: 'x' }),
    'Org notes are read-only here: org admins change them through Turbot.',
  );
  assert.match(await run({ command: 'delete', path: '/memories/org/glossary.md' }), /read-only here/);
  for (const args of [
    { command: 'view', path: '/memories/project' },
    { command: 'create', path: '/memories/project/a.md', file_text: 'x' },
  ]) {
    assert.match(await run(args), /^Project notes come with a handoff bundle/);
  }
  assert.match(await run({ command: 'create', path: '/memories/user/../org/x.md', file_text: 'x' }), /^Error: /);
  assert.deepEqual(conn.writes, []);
});

test('a database without my_memory_files says so', async () => {
  vi.spyOn(console, 'warn').mockImplementation(() => {});
  const run = tool(memoryConn([], { subscribeFails: true }));
  assert.equal(await run({ command: 'view' }), 'Agent memory is not available on this server yet.');
});

test("the description says it is the agents' memory, not Claude's own", () => {
  const def = createMemoryTools({ connections: {} }).find((d) => d.name === 'agent_memory');
  assert.match(def.description, /NOT your own memory/);
  assert.match(def.description, /never copy your own memory files/);
});

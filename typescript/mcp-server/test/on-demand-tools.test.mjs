/**
 * The multiplayer, chat, session and list_projects tools answer from an EMPTY
 * cache: views through McpToolDef.needs (subscribed before the handler runs),
 * plain tables (presence_state) through one-off reads. With a full cache they
 * give the same answer as with an empty one. A view that does not load puts a
 * "not loaded" note on the answer, never a bare "no rows".
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { onDemandTables } from '@turbotwin/sdk';
import { createMultiplayerTools } from '../src/tools/multiplayer-tools.ts';
import { createChatTools } from '../src/tools/chat-tools.ts';
import { createSessionTools } from '../src/tools/session-tools.ts';
import { createConnectionTools } from '../src/tools/connection-tools.ts';
import { createTwinTools } from '../src/tools/twin-tools.ts';
import { runTool, textResult } from '../src/tools/types.ts';
import { fakeConn, hexId } from './fake-conn.mjs';

const ME = hexId('aa');
const BOB = hexId('bb');

const mpServer = {
  presence_state: [
    {
      presenceId: 1n,
      projectId: 'p1',
      isConnected: true,
      displayName: 'Ann',
      userIdentity: ME,
      activeSessionId: 7n,
      actorType: { tag: 'Player' },
      status: { tag: 'Online' },
    },
    { presenceId: 2n, projectId: 'p1', isConnected: true, displayName: 'Bob', userIdentity: BOB, actorType: { tag: 'Player' }, status: { tag: 'Away' } },
    {
      presenceId: 3n,
      projectId: 'p2',
      isConnected: true,
      displayName: 'Cy',
      userIdentity: hexId('cc'),
      actorType: { tag: 'Agent' },
      status: { tag: 'Online' },
    },
  ],
  my_player_focuses: [
    { presenceId: 1n, projectId: 'p1', focusedTwinId: 'twin-1', currentTab: 'graph' },
    { presenceId: 2n, projectId: 'p1', focusedTwinId: 'twin-1', currentTab: '3d' },
  ],
  my_chat_messages: [
    { sessionId: 7n, content: 'pump 3 is hot', senderName: 'Ann', senderActorType: { tag: 'Player' }, createdAt: 2n },
    { sessionId: 7n, content: 'checking', senderName: 'Bot', senderActorType: { tag: 'Agent' }, createdAt: 1n },
  ],
  discoverable_sessions: [{ sessionId: 7n, scope: 'p1', sessionType: { tag: 'Default' }, title: 'Room', status: { tag: 'Active' } }],
  my_session_participants: [{ sessionId: 7n, role: { tag: 'Member' }, isActive: true }],
  my_sessions: [{ sessionId: 7n, role: { tag: 'Member' }, isActive: true }],
  my_session_camera_poses: [],
};
const orgServer = {
  my_projects: [{ projectName: 'proj-a', displayName: 'Project A', status: { tag: 'Active' }, createdAt: '2026-01-01' }],
};

/** A ctx over fake connections; `cached` fills the cache (every table subscribed), else it starts empty (the small standing set). */
function makeCtx({ cached, mp = {}, org = {} } = {}) {
  const ctx = {
    connections: {
      multiplayer: fakeConn({ identity: ME, server: mpServer, cached, ...mp }),
      org: fakeConn({ identity: ME, server: orgServer, cached, ...org }),
    },
    orgInfo: { projectName: 'p1', orgName: 'org-a' },
    // With a full cache the standing subscription holds every table, else none.
    connectionManager: { getModuleNames: () => ({ core: '' }), isTableCached: () => !!cached },
    config: {},
    presenceId: 1n,
  };
  ctx.onDemand = onDemandTables((m) => ctx.connections[m], { applyTimeoutMs: 100, warn: () => {} });
  const tools = [...createMultiplayerTools(ctx), ...createChatTools(ctx), ...createSessionTools(ctx), ...createConnectionTools(ctx), ...createTwinTools(ctx)];
  const byName = Object.fromEntries(tools.map((t) => [t.name, t]));
  const run = async (name, args = {}) => (await runTool(ctx, byName[name], args)).content.map((c) => c.text);
  return { ctx, run };
}

/** The tool's answer with an empty cache, asserted equal to the answer with a full one. */
async function sameAnswer(name, args) {
  const [full] = await makeCtx({ cached: true }).run(name, args);
  const out = await makeCtx({ cached: false }).run(name, args);
  assert.equal(out.length, 1, `no note expected: ${out[0]}`);
  assert.equal(out[0], full);
  return out[0];
}

test('get_recent_messages / search_chat_history read my_chat_messages with an empty cache', async () => {
  assert.match(await sameAnswer('get_recent_messages', {}), /Bot \[Agent\]: checking\n.*Ann: pump 3 is hot/);
  assert.match(await sameAnswer('search_chat_history', { query: 'pump' }), /Found 1 messages matching "pump"/);
});

test('get_session_info / list_my_sessions read their views with an empty cache', async () => {
  assert.equal(JSON.parse(await sameAnswer('get_session_info', { sessionId: '7' })).participantCount, 1);
  assert.equal(JSON.parse(await sameAnswer('list_my_sessions')).sessions[0].title, 'Room');
});

test('presence tools read presence_state one-off and my_player_focuses on demand', async () => {
  const online = JSON.parse(await sameAnswer('list_online_players', {}));
  assert.deepEqual(
    online.players.map((p) => p.displayName),
    ['Ann', 'Bob'],
  );
  const context = JSON.parse(await sameAnswer('get_player_context', {}));
  assert.equal(context.summary.onlineCount, 2);
  assert.equal(context.players[0].focusedTwinId, 'twin-1');
  const focused = JSON.parse(await sameAnswer('get_focused_twins', {}));
  assert.equal(focused.focusedTwins[0].viewers.length, 2);

  const { ctx, run } = makeCtx({ cached: false });
  await run('list_online_players');
  assert.deepEqual(ctx.connections.multiplayer.queries, ['SELECT * FROM presence_state']);
  assert.deepEqual(ctx.connections.multiplayer.subscribed, [], 'a plain table is never subscribed');
});

test('a camera command finds the session from the own presence row: cache first, else one one-off read', async () => {
  for (const cached of [true, false]) {
    const { ctx } = makeCtx({ cached });
    const calls = [];
    ctx.connections.multiplayer.reducers = { cmdStopCamera: async (a) => calls.push(a) };
    const tool = createMultiplayerTools(ctx).find((t) => t.name === 'stop_camera');
    await runTool(ctx, tool, {});
    assert.equal(calls[0]?.sessionId, 7n, `cached=${cached}`);
    assert.deepEqual(ctx.connections.multiplayer.queries, cached ? [] : ['SELECT * FROM presence_state WHERE user_identity = :sender']);
  }
});

test('list_projects: the my_projects fallback reads with an empty cache', async () => {
  const out = JSON.parse(await sameAnswer('list_projects'));
  assert.equal(out.projects[0].name, 'proj-a');
});

test('list_projects: a my_projects that does not load is a note, not "no projects"', async () => {
  const { run } = makeCtx({ cached: false, org: { refuse: ['my_projects'] } });
  const [text] = await run('list_projects');
  assert.match(text, /No projects found in org "org-a"\. Note: not loaded: org my_projects \(could not be subscribed\)/);
});

test('a view that times out puts a "not loaded" note before the answer', async () => {
  const { run } = makeCtx({ cached: false, mp: { hang: ['my_chat_messages'] } });
  const [note, answer] = await run('get_recent_messages');
  assert.match(note, /^Note: not loaded: multiplayer my_chat_messages \(still loading\)\. .*does not mean there are none/);
  assert.equal(answer, 'No messages found.');
});

test('whats_in_my_view finds the own presence with an empty cache and subscribes the camera poses', async () => {
  const { ctx, run } = makeCtx({ cached: false });
  const [text] = await run('whats_in_my_view', {});
  assert.doesNotMatch(text, /no connected presence/);
  assert.match(text, /No camera pose for you yet/);
  assert.deepEqual(ctx.connections.multiplayer.subscribed, ['my_session_camera_poses']);
});

test('a view the standing subscription holds is read from the cache, not subscribed again', async () => {
  const { ctx, run } = makeCtx({ cached: true });
  await run('get_recent_messages', {});
  assert.deepEqual(ctx.connections.multiplayer.subscribed, [], 'no second subscription of my_chat_messages');
  assert.deepEqual(ctx.onDemand.active(), []);
});

test('get_session_info of a session the user cannot see says so, not "local cache"', async () => {
  assert.deepEqual(await makeCtx().run('get_session_info', { sessionId: '99' }), ['Session 99 not found among the sessions you can see']);
});

test('a handler that throws after a view did not load keeps the note in its error', async () => {
  const { ctx } = makeCtx({ mp: { refuse: ['my_chat_messages'] } });
  const tool = {
    name: 't',
    needs: { multiplayer: ['my_chat_messages'] },
    handler: async () => {
      throw new Error('session 7 not visible');
    },
  };
  await assert.rejects(runTool(ctx, tool, {}), /^Error: Note: not loaded: multiplayer my_chat_messages \(could not be subscribed\).* session 7 not visible$/);
});

test('a reconnect while the handler runs puts the note before its answer', async () => {
  const { ctx } = makeCtx();
  const tool = {
    name: 't',
    needs: { multiplayer: ['my_chat_messages'] },
    handler: async () => {
      // The manager reconnects: the new connection's cache holds no view yet.
      ctx.connections.multiplayer = fakeConn({ identity: ME, server: mpServer });
      return textResult('No messages found.');
    },
  };
  const out = (await runTool(ctx, tool, {})).content.map((c) => c.text);
  assert.match(out[0], /^Note: not loaded: multiplayer my_chat_messages \(the connection changed while the tool ran\)/);
  assert.equal(out[1], 'No messages found.');
});

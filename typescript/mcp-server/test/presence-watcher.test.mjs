/**
 * The presence watcher follows a reconnect: the manager puts a new multiplayer
 * connection into the record, and the watcher's listeners move to its table.
 * Before the fix they stayed on the first connection's db, so ctx.presenceId
 * never saw the user's presence row again after a server restart.
 *
 * Run: npm test
 */
import { test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';

delete process.env.TT_MCP_AGENT_MODE;
const { joinMultiplayer, leaveMultiplayer, getPresenceId } = await import('../src/multiplayer.ts');

const me = { toHexString: () => 'aa' };

function fakeMp() {
  const rows = [];
  const cbs = { insert: new Set(), update: new Set(), delete: new Set() };
  const presence_state = {
    iter: () => rows[Symbol.iterator](),
    onInsert: (cb) => cbs.insert.add(cb),
    onUpdate: (cb) => cbs.update.add(cb),
    onDelete: (cb) => cbs.delete.add(cb),
    removeOnInsert: (cb) => cbs.insert.delete(cb),
    removeOnUpdate: (cb) => cbs.update.delete(cb),
    removeOnDelete: (cb) => cbs.delete.delete(cb),
  };
  const insert = (row) => {
    rows.push(row);
    for (const cb of cbs.insert) cb({}, row);
  };
  return { conn: { identity: me, db: { presence_state } }, insert, listeners: () => cbs.insert.size + cbs.update.size + cbs.delete.size };
}

test('the presence watcher re-binds to the new multiplayer connection after a reconnect', async () => {
  const a = fakeMp();
  const connections = { multiplayer: a.conn };
  const reconnects = [];
  const manager = { onReconnect: (cb) => reconnects.push(cb), getConnections: () => connections };

  await joinMultiplayer(connections, { connectionManager: manager });
  a.insert({ presenceId: 1n, isConnected: true, userIdentity: me });
  assert.equal(getPresenceId(), 1n);

  // The server restarts: the manager reconnects and puts a new connection in the record.
  const b = fakeMp();
  connections.multiplayer = b.conn;
  for (const cb of reconnects) cb('multiplayer');
  b.insert({ presenceId: 2n, isConnected: true, userIdentity: me });

  assert.equal(getPresenceId(), 2n, 'the watcher must see the presence row on the new connection');
  assert.equal(a.listeners(), 0, 'the old connection keeps no listener');
  assert.equal(b.listeners(), 3);

  // A second join (the next sync) does not stack listeners or reconnect callbacks.
  await joinMultiplayer(connections, { connectionManager: manager });
  assert.equal(b.listeners(), 3);
  assert.equal(reconnects.length, 1);
});

test('in agent mode the heartbeat beats on the new multiplayer connection after a reconnect', async () => {
  process.env.TT_MCP_AGENT_MODE = '1';
  vi.useFakeTimers();
  try {
    const beats = [];
    const agentMp = (name) => {
      const mp = fakeMp();
      mp.conn.reducers = {
        registerPresence: async () => mp.insert({ presenceId: 7n, isConnected: true, userIdentity: me }),
        heartbeat: async (args) => beats.push([name, args.presenceId]),
      };
      return mp;
    };
    const a = agentMp('a');
    const connections = { multiplayer: a.conn };
    const reconnects = [];
    const manager = { onReconnect: (cb) => reconnects.push(cb), getConnections: () => connections };

    assert.equal(await joinMultiplayer(connections, { connectionManager: manager }), 7n);
    await vi.advanceTimersByTimeAsync(15_000);
    assert.deepEqual(beats, [['a', 7n]]);

    connections.multiplayer = agentMp('b').conn;
    for (const cb of reconnects) cb('multiplayer');
    await vi.advanceTimersByTimeAsync(15_000);
    assert.deepEqual(beats.at(-1), ['b', 7n], 'the beat after the reconnect goes to the new connection');
    connections.multiplayer.reducers.leaveSession = async () => {};
    await leaveMultiplayer(connections);
  } finally {
    vi.useRealTimers();
    delete process.env.TT_MCP_AGENT_MODE;
  }
});

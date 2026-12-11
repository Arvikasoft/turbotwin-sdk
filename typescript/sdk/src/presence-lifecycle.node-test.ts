/**
 * Presence lifecycle shared by mcp-server and the agent-SDK (they each had
 * their own copy). Pins the two bits with actual logic in them: picking OUR
 * live presence row out of a public table everyone appears in, and a heartbeat
 * that reads the id per tick and stops when told to.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';

import {
  findOwnPresenceId,
  registerAgentPresence,
  startPresenceHeartbeat,
  type PresenceLifecycleConnectionLike,
} from './tool-handlers/multiplayer.js';

const hex = (s: string) => ({ toHexString: () => s });

function fakeConn(
  rows: Array<{ presenceId: bigint; identity: string; isConnected: boolean }>,
  myHex = 'aa',
): PresenceLifecycleConnectionLike & { calls: Array<[string, unknown]> } {
  const calls: Array<[string, unknown]> = [];
  return {
    calls,
    identity: hex(myHex),
    db: {
      presence_state: {
        iter: () =>
          rows.map((r) => ({
            presenceId: r.presenceId,
            userIdentity: hex(r.identity),
            isConnected: r.isConnected,
          })),
      },
    },
    reducers: {
      registerPresence: (a: unknown) => calls.push(['registerPresence', a]),
      heartbeat: (a: unknown) => calls.push(['heartbeat', a]),
      leaveSession: (a: unknown) => calls.push(['leaveSession', a]),
    },
  };
}

test('findOwnPresenceId returns only our own CONNECTED row', () => {
  assert.equal(findOwnPresenceId(fakeConn([])), null);
  // Someone else's row, and our own stale (disconnected) one, are both ignored.
  assert.equal(
    findOwnPresenceId(
      fakeConn([
        { presenceId: 1n, identity: 'bb', isConnected: true },
        { presenceId: 2n, identity: 'aa', isConnected: false },
      ]),
    ),
    null,
  );
  assert.equal(
    findOwnPresenceId(
      fakeConn([
        { presenceId: 1n, identity: 'bb', isConnected: true },
        { presenceId: 7n, identity: 'aa', isConnected: true },
      ]),
    ),
    7n,
  );
});

test('registerAgentPresence sends the Agent/AgentProcess payload', async () => {
  const conn = fakeConn([]);
  await registerAgentPresence(conn, {
    displayName: 'Turbot',
    avatarColor: '#6366F1',
    agentType: 'turbot',
  });
  assert.deepEqual(conn.calls[0], [
    'registerPresence',
    {
      displayName: 'Turbot',
      avatarColor: '#6366F1',
      clientType: { tag: 'AgentProcess' },
      clientVersion: '1.0.0',
      actorType: { tag: 'Agent' },
      agentType: 'turbot',
      associatedTwinId: undefined,
    },
  ]);
});

test('heartbeat reads the id per tick, skips null, and stops', async () => {
  const conn = fakeConn([]);
  let id: bigint | null = null;
  const stop = startPresenceHeartbeat(conn, () => id, { intervalMs: 1 });
  const tick = () => new Promise((r) => setTimeout(r, 10));

  await tick();
  assert.deepEqual(conn.calls, [], 'no presence id yet — nothing sent');

  id = 42n;
  await tick();
  assert.ok(conn.calls.length > 0);
  assert.deepEqual(conn.calls[0], ['heartbeat', { presenceId: 42n }]);

  stop();
  const after = conn.calls.length;
  await tick();
  assert.equal(conn.calls.length, after, 'stopped heartbeat sends nothing more');
});

test('a heartbeat refused for an unregistered connection registers again, once at a time', async () => {
  // Wait on a condition, not a fixed sleep: Windows timers fire every ~15 ms.
  const until = async (cond: () => boolean) => {
    for (let i = 0; i < 400 && !cond(); i++) await new Promise((r) => setTimeout(r, 5));
    assert.ok(cond(), 'condition not reached');
  };
  const conn = fakeConn([]);
  const refused = new Error('This connection is not registered: call register_presence again');
  conn.reducers.heartbeat = () => Promise.reject(refused);
  let registers = 0;
  let release: () => void = () => {};
  const errors: unknown[] = [];
  const stop = startPresenceHeartbeat(conn, () => 7n, {
    intervalMs: 1,
    onError: (e) => errors.push(e),
    reregister: () => {
      registers += 1;
      return new Promise<void>((r) => (release = r));
    },
  });

  // Several refused beats while one register is in flight: one register, every error reported.
  await until(() => errors.length >= 3);
  assert.equal(registers, 1);
  assert.ok(errors.every((e) => e === refused));
  release();
  await until(() => registers >= 2);
  stop();

  // Any other refusal is only reported.
  let registered = false;
  const others: unknown[] = [];
  conn.reducers.heartbeat = () => Promise.reject(new Error('Presence not found'));
  const stop2 = startPresenceHeartbeat(conn, () => 7n, {
    intervalMs: 1,
    onError: (e) => others.push(e),
    reregister: async () => void (registered = true),
  });
  await until(() => others.length >= 2);
  stop2();
  assert.equal(registered, false);
});

test('a beat that is refused after stop() does not register again', async () => {
  const conn = fakeConn([]);
  let refuse: ((e: Error) => void) | null = null;
  conn.reducers.heartbeat = () => new Promise((_resolve, reject) => (refuse = reject));
  let registers = 0;
  const stop = startPresenceHeartbeat(conn, () => 7n, { intervalMs: 1, reregister: async () => void registers++ });
  for (let i = 0; i < 400 && !refuse; i++) await new Promise((r) => setTimeout(r, 5));
  assert.ok(refuse, 'a beat is in flight');

  stop();
  refuse!(new Error('This connection is not registered: call register_presence again'));
  await new Promise((r) => setTimeout(r, 20));
  assert.equal(registers, 0);
});

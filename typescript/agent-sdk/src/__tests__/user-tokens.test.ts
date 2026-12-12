/**
 * Unit tests for UserTokenManager (cache, TTL eviction, waiter resolution)
 * against a fake multiplayer connection — no server needed.
 */
import { describe, it, expect, beforeEach, afterEach } from 'vite-plus/test';
import { UserTokenManager, type IdentityLike } from '../user-tokens.js';

function fakeIdentity(hex: string): IdentityLike {
  return {
    toHexString: () => hex,
    isEqual: (other: IdentityLike) => other?.toHexString?.() === hex,
  };
}

const AGENT = fakeIdentity('aa'.repeat(32));
const USER = fakeIdentity('bb'.repeat(32));

interface FakeConn {
  conn: any;
  emitGrant: (row: Record<string, unknown>) => void;
  emitGrantUpdate: (oldRow: Record<string, unknown>, newRow: Record<string, unknown>) => void;
  requestCalls: any[];
}

function makeFakeConn(): FakeConn {
  const insertHandlers = new Set<(ctx: unknown, row: any) => void>();
  const updateHandlers = new Set<(ctx: unknown, oldRow: any, newRow: any) => void>();
  const requestCalls: any[] = [];
  const conn = {
    identity: AGENT,
    db: {
      my_user_token_grants: {
        onInsert: (h: any) => insertHandlers.add(h),
        removeOnInsert: (h: any) => insertHandlers.delete(h),
        onUpdate: (h: any) => updateHandlers.add(h),
        removeOnUpdate: (h: any) => updateHandlers.delete(h),
      },
    },
    reducers: {
      requestUserToken: async (args: any) => {
        requestCalls.push(args);
      },
    },
    subscriptionBuilder: () => ({
      onError: function () {
        return this;
      },
      subscribe: () => ({ unsubscribe: () => {} }),
    }),
  };
  return {
    conn,
    emitGrant: (row) => {
      for (const h of insertHandlers) h(undefined, row);
    },
    emitGrantUpdate: (oldRow, newRow) => {
      for (const h of updateHandlers) h(undefined, oldRow, newRow);
    },
    requestCalls,
  };
}

function grantRow(overrides: Record<string, unknown> = {}): Record<string, unknown> {
  return {
    requestId: 1n,
    userIdentity: USER,
    agentIdentity: AGENT,
    audience: 'databricks',
    accessToken: 'tok-1',
    expiresAtMs: BigInt(Date.now() + 300_000),
    ...overrides,
  };
}

describe('UserTokenManager', () => {
  let fake: FakeConn;
  let mgr: UserTokenManager;

  beforeEach(() => {
    fake = makeFakeConn();
    mgr = new UserTokenManager({ multiplayer: fake.conn } as any);
  });

  afterEach(() => {
    mgr.stop();
  });

  it('caches grants and serves them by (user, audience)', () => {
    fake.emitGrant(grantRow());
    expect(mgr.getUserToken(USER, 'databricks')).toBe('tok-1');
    expect(mgr.getUserToken(USER, 'other-audience')).toBeNull();
    expect(mgr.getUserToken(AGENT, 'databricks')).toBeNull();
  });

  it('ignores grants addressed to another agent', () => {
    fake.emitGrant(grantRow({ agentIdentity: fakeIdentity('cc'.repeat(32)) }));
    expect(mgr.getUserToken(USER, 'databricks')).toBeNull();
  });

  it('keeps the freshest expiry when multiple clients answer', () => {
    fake.emitGrant(grantRow({ accessToken: 'older', expiresAtMs: BigInt(Date.now() + 100_000) }));
    fake.emitGrant(grantRow({ accessToken: 'fresher', expiresAtMs: BigInt(Date.now() + 200_000) }));
    fake.emitGrant(grantRow({ accessToken: 'stale', expiresAtMs: BigInt(Date.now() + 50_000) }));
    expect(mgr.getUserToken(USER, 'databricks')).toBe('fresher');
  });

  it('takes a replaced grant row delivered as an update', () => {
    const first = grantRow({ accessToken: 'tok-1', expiresAtMs: BigInt(Date.now() + 100_000) });
    fake.emitGrant(first);
    fake.emitGrantUpdate(first, grantRow({ accessToken: 'tok-2', expiresAtMs: BigInt(Date.now() + 200_000) }));
    expect(mgr.getUserToken(USER, 'databricks')).toBe('tok-2');
  });

  it('does not serve tokens within the expiry skew window', () => {
    fake.emitGrant(grantRow({ expiresAtMs: BigInt(Date.now() + 5_000) })); // < 10s skew
    expect(mgr.getUserToken(USER, 'databricks')).toBeNull();
  });

  it('resolves a pending request when the grant arrives', async () => {
    const p = mgr.requestUserToken(USER, 7n, 'databricks', 5_000, 42n);
    // The reducer was invoked with object params
    expect(fake.requestCalls).toHaveLength(1);
    expect(fake.requestCalls[0]).toMatchObject({
      presenceId: 42n,
      sessionId: 7n,
      audience: 'databricks',
    });
    fake.emitGrant(grantRow({ accessToken: 'tok-rt' }));
    await expect(p).resolves.toBe('tok-rt');
    // ...and the grant is now cached
    expect(mgr.getUserToken(USER, 'databricks')).toBe('tok-rt');
  });

  it('does not resolve a pending request with a replayed expired grant', async () => {
    const p = mgr.requestUserToken(USER, 7n, 'databricks', 50, 42n);
    // A subscription replay delivers a leftover grant from a previous session.
    fake.emitGrant(grantRow({ accessToken: 'stale', expiresAtMs: BigInt(Date.now() - 1_000) }));
    await expect(p).resolves.toBeNull();
  });

  it('times out when no client answers', async () => {
    const p = mgr.requestUserToken(USER, 7n, 'databricks', 50, 42n);
    await expect(p).resolves.toBeNull();
  });

  it('times out even when the request reducer never settles (socket died mid-call)', async () => {
    // The Spacetime SDK neither answers nor rejects a reducer call whose socket
    // closes. Awaiting it hung the chat turn past this timeout, and the turn
    // held Turbot's per-session queue, so every later chat in that session
    // was silently dropped until a replica restart.
    fake.conn.reducers.requestUserToken = () => new Promise<void>(() => {});
    const p = mgr.requestUserToken(USER, 7n, 'turbot:project', 50, 42n);
    await expect(p).resolves.toBeNull();
  });

  it('getOrRequestUserToken serves from cache without a round trip', async () => {
    fake.emitGrant(grantRow({ accessToken: 'cached' }));
    const token = await mgr.getOrRequestUserToken(USER, 7n, 'databricks', 50, 42n);
    expect(token).toBe('cached');
    expect(fake.requestCalls).toHaveLength(0);
  });

  // A new instance waits for its predecessor before joinMultiplayer, but its
  // listeners (Import Studio mapping) already run. Our identity's presence row
  // exists then, shared with the old instance, and the relay accepts it.
  it('requests through our own presence row before joinMultiplayer', async () => {
    fake.conn.db.presence_state = {
      iter: () => [
        { presenceId: 9n, userIdentity: USER, isConnected: true },
        { presenceId: 5n, userIdentity: AGENT, isConnected: true },
      ],
    };
    const p = mgr.getOrRequestUserToken(USER, 7n, 'turbot:project', 5_000);
    expect(fake.requestCalls).toHaveLength(1);
    expect(fake.requestCalls[0]).toMatchObject({ presenceId: 5n, sessionId: 7n });
    fake.emitGrant(grantRow({ accessToken: 'tok-early', audience: 'turbot:project' }));
    await expect(p).resolves.toBe('tok-early');
  });
});

/**
 * LIVE verification of the user-token relay against a local SpacetimeDB
 * server (ws://localhost:3000, database `test-mp`).
 *
 * Skipped unless STDB_LIVE=1 (needs a running local server). Publishing seats
 * the publisher as the database's admin, so publish with an identity whose
 * token the test gets; it configures the org and mints the user and agent
 * tokens (a seated database admits only tokens its admin minted). Run manually:
 *   cd stdb && cargo build --release -p spacetimedb-standalone -p spacetimedb-cli
 *   target/release/spacetimedb-standalone start --data-dir ... &
 *   export STDB_PUBLISH_TOKEN=$(curl -s -X POST localhost:3000/v1/identity \
 *     -H 'Content-Type: application/json' -d '{}' | jq -r .token)
 *   target/release/spacetimedb-cli --config-path /tmp/test-mp-cli.toml login --token "$STDB_PUBLISH_TOKEN"
 *   target/release/spacetimedb-cli --config-path /tmp/test-mp-cli.toml publish -s local test-mp \
 *     -b <path to turbotwin_multiplayer_module.wasm>
 *   STDB_LIVE=1 npx vp test run src/__tests__/user-token-relay.live.test.ts
 */
import { describe, it, expect, beforeAll, afterAll } from 'vite-plus/test';

const LIVE = process.env.STDB_LIVE === '1';
// Via the package entry, NOT a relative deep import into ../turbotwin-sdk/src.
// A relative import pulls that whole generated tree in as PROJECT source, which
// is outside this package's rootDir — 131 TS6059/TS2883 errors, none of them in
// our own code. Through the package name it resolves as an external library and
// tsc leaves it alone.
import { MultiplayerDbConnection as DbConnection } from '@turbotwin/sdk';

const URI = 'ws://localhost:3000';
const DB = 'test-mp';
const PUBLISHER = process.env.STDB_PUBLISH_TOKEN ?? '';

/** A token the publisher (the admin) mints: the server records the publisher as its `created_by`. */
async function mint(): Promise<string> {
  const resp = await fetch(`${URI.replace(/^ws/, 'http')}/v1/identity`, {
    method: 'POST',
    headers: { Authorization: `Bearer ${PUBLISHER}`, 'Content-Type': 'application/json' },
    body: JSON.stringify({ claims: {} }),
  });
  if (!resp.ok) throw new Error(`mint -> HTTP ${resp.status}: ${await resp.text()}`);
  return ((await resp.json()) as { token: string }).token;
}

function connect(token: string): Promise<{ conn: any; identity: any }> {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error('connect timeout')), 10_000);
    (DbConnection as any)
      .builder()
      .withUri(URI)
      .withDatabaseName(DB)
      .withToken(token)
      .onConnect((c: any, identity: any) => {
        clearTimeout(timer);
        resolve({ conn: c, identity });
      })
      .onConnectError((_c: any, e: any) => {
        clearTimeout(timer);
        reject(e);
      })
      .build();
  });
}

function subscribe(conn: any, queries: string[]): Promise<void> {
  return new Promise((resolve, reject) => {
    const timer = setTimeout(() => reject(new Error(`subscribe timeout: ${queries}`)), 10_000);
    conn
      .subscriptionBuilder()
      .onApplied(() => {
        clearTimeout(timer);
        resolve();
      })
      .onError((ctx: any) => {
        clearTimeout(timer);
        reject(ctx?.event ?? new Error('subscription error'));
      })
      .subscribe(queries);
  });
}

async function registerPresence(conn: any, name: string, actor: 'Player' | 'Agent'): Promise<bigint> {
  await conn.reducers.registerPresence({
    displayName: name,
    avatarColor: null,
    clientType: { tag: actor === 'Agent' ? 'AgentProcess' : 'Webclient' },
    clientVersion: '0.0.0-test',
    actorType: { tag: actor },
    agentType: actor === 'Agent' ? 'test' : null,
    associatedTwinId: null,
  });
  // Presence row arrives via subscription
  const deadline = Date.now() + 10_000;
  while (Date.now() < deadline) {
    const rows = Array.from(conn.db.presence_state.iter()) as any[];
    const mine = rows.find((p) => p.userIdentity?.isEqual?.(conn.identity) && p.isConnected);
    if (mine) return mine.presenceId;
    await new Promise((r) => setTimeout(r, 100));
  }
  throw new Error(`presence for ${name} never appeared`);
}

let adminConn: any, userConn: any, agentConn: any;
let userIdentity: any, agentIdentity: any;
let userPresenceId: bigint, agentPresenceId: bigint;
let defaultSessionId: bigint;

describe.runIf(LIVE)('user token relay (live)', () => {
  beforeAll(async () => {
    if (!PUBLISHER) throw new Error('STDB_PUBLISH_TOKEN (the token test-mp was published with) is required');
    let adminIdentity: any;
    ({ conn: adminConn, identity: adminIdentity } = await connect(PUBLISHER));
    // First run on a fresh database configures the org; a re-run finds it done.
    await adminConn.reducers
      .setWorkosOrgId({ workosOrgId: 'org_test', expectedCallerHex: adminIdentity.toHexString() })
      .catch((e: unknown) => {
        if (!/already configured/.test(String(e))) throw e;
      });
    ({ conn: userConn, identity: userIdentity } = await connect(await mint()));
    ({ conn: agentConn, identity: agentIdentity } = await connect(await mint()));
    expect(userIdentity.isEqual(agentIdentity)).toBe(false);

    await subscribe(userConn, [
      'SELECT * FROM presence_state',
      'SELECT * FROM discoverable_sessions',
      `SELECT * FROM user_token_request_event WHERE user_identity = x'${userIdentity.toHexString()}'`,
    ]);
    await subscribe(agentConn, ['SELECT * FROM presence_state', 'SELECT * FROM my_user_token_grants']);

    // An Agent presence needs a Writer row set by the module's admin service
    // (`register_presence` refuses a self-declared Agent).
    await adminConn.reducers.setOrgModuleUserRole({ targetIdentity: agentIdentity, role: { tag: 'Writer' } });

    userPresenceId = await registerPresence(userConn, 'Test User', 'Player');
    agentPresenceId = await registerPresence(agentConn, 'Test Agent', 'Agent');

    const sessions = Array.from(userConn.db.discoverable_sessions.iter()) as any[];
    // Org-wide Default only: every project has a Default session too.
    const def = sessions.find((s) => s.sessionType?.tag === 'Default' && !s.scope);
    if (!def) throw new Error('Default session not found');
    defaultSessionId = def.sessionId;
  }, 30_000);

  afterAll(() => {
    try {
      adminConn?.disconnect();
    } catch {
      /* noop */
    }
    try {
      userConn?.disconnect();
    } catch {
      /* noop */
    }
    try {
      agentConn?.disconnect();
    } catch {
      /* noop */
    }
  });

  it('rejects request_user_token from a non-agent caller', async () => {
    await expect(
      userConn.reducers.requestUserToken({
        presenceId: userPresenceId,
        sessionId: defaultSessionId,
        userIdentity: userIdentity,
        audience: 'databricks',
      }),
    ).rejects.toThrow(/Only agents/i);
  });

  it('rejects requests targeting a user who is not a session participant', async () => {
    // The agent itself never joins the Default session.
    await expect(
      agentConn.reducers.requestUserToken({
        presenceId: agentPresenceId,
        sessionId: defaultSessionId,
        userIdentity: agentIdentity,
        audience: 'databricks',
      }),
    ).rejects.toThrow(/not a participant/i);
  });

  it('rejects grants with a past expiry', async () => {
    await expect(
      userConn.reducers.grantUserToken({
        agentIdentity,
        audience: 'databricks',
        accessToken: 'fake.jwt.value',
        expiresAtMs: BigInt(Date.now() - 60_000),
        requestId: 0n,
      }),
    ).rejects.toThrow(/past/i);
  });

  it('rejects grants exceeding the 8 KiB token cap', async () => {
    await expect(
      userConn.reducers.grantUserToken({
        agentIdentity,
        audience: 'databricks',
        accessToken: 'x'.repeat(8 * 1024 + 1),
        expiresAtMs: BigInt(Date.now() + 300_000),
        requestId: 0n,
      }),
    ).rejects.toThrow(/exceeds/i);
  });

  it('rejects grants addressed to a non-agent identity', async () => {
    await expect(
      userConn.reducers.grantUserToken({
        agentIdentity: userIdentity, // a Player, not an Agent
        audience: 'databricks',
        accessToken: 'fake.jwt.value',
        expiresAtMs: BigInt(Date.now() + 300_000),
        requestId: 0n,
      }),
    ).rejects.toThrow(/not a registered agent/i);
  });

  it('round-trips request → auto-grant → agent receipt in < 2s', async () => {
    const FAKE_JWT = 'header.payload.signature-test-token';
    const expiresAtMs = BigInt(Date.now() + 300_000);

    // Webclient-responder stand-in: answer requests addressed to this user.
    const requestSeen: any[] = [];
    const onRequest = (_ctx: unknown, row: any) => {
      if (!row.userIdentity?.isEqual?.(userIdentity)) return;
      requestSeen.push(row);
      userConn.reducers
        .grantUserToken({
          agentIdentity: row.agentIdentity,
          audience: row.audience,
          accessToken: FAKE_JWT,
          expiresAtMs,
          requestId: row.requestId,
        })
        .catch((e: unknown) => console.error('grant failed', e));
    };
    userConn.db.user_token_request_event.onInsert(onRequest);

    const grantPromise = new Promise<any>((resolve, reject) => {
      const timer = setTimeout(() => reject(new Error('grant not received within 5s')), 5_000);
      const onGrant = (_ctx: unknown, row: any) => {
        if (!row.agentIdentity?.isEqual?.(agentIdentity)) return;
        clearTimeout(timer);
        agentConn.db.my_user_token_grants.removeOnInsert(onGrant);
        resolve(row);
      };
      agentConn.db.my_user_token_grants.onInsert(onGrant);
    });

    const t0 = Date.now();
    await agentConn.reducers.requestUserToken({
      presenceId: agentPresenceId,
      sessionId: defaultSessionId,
      userIdentity: userIdentity,
      audience: 'databricks',
    });

    const grant = await grantPromise;
    const elapsed = Date.now() - t0;
    userConn.db.user_token_request_event.removeOnInsert(onRequest);

    expect(requestSeen.length).toBeGreaterThan(0);
    expect(requestSeen[0].audience).toBe('databricks');
    expect(requestSeen[0].agentIdentity.isEqual(agentIdentity)).toBe(true);

    expect(grant.accessToken).toBe(FAKE_JWT);
    expect(grant.audience).toBe('databricks');
    // user_identity comes from ctx.sender() server-side — unforgeable
    expect(grant.userIdentity.isEqual(userIdentity)).toBe(true);
    expect(grant.requestId).toBe(requestSeen[0].requestId);
    expect(Number(grant.expiresAtMs)).toBe(Number(expiresAtMs));

    console.log(`round trip: ${elapsed}ms`);
    expect(elapsed).toBeLessThan(2_000);
  }, 15_000);
});

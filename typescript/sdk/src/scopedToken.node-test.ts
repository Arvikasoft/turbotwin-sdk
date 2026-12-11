/**
 * Scoped-token bearer on the HTTP `/sql` lane.
 *
 * Pins the things that can silently regress: the temporal `/sql` request
 * bears the MINTED token (not `stdbToken`), a 401/403 costs exactly one re-mint
 * plus one retry — not zero (the retry never fires) and not a loop — and
 * `mintViaHttp` mints as the given bearer and fails closed.
 */
import { test, beforeEach } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { executeTemporalSql } from './temporal';
import { mintViaHttp, mintViaOrg, resetScopedTokenCache } from './scopedToken';
import type { SdkConfig } from './connection';

/** A token that decodes as already-expired, so the cache never serves it twice. */
function jwt(exp: number): string {
  const b64 = (o: unknown) => Buffer.from(JSON.stringify(o)).toString('base64url');
  return `${b64({ alg: 'none' })}.${b64({ exp })}.sig`;
}

function config(getScopedToken?: SdkConfig['getScopedToken']): SdkConfig {
  return {
    stdbUri: 'wss://example.invalid',
    stdbCoreModule: 'acme-p-core',
    stdbTelemetryModule: 'acme-p-telemetry',
    stdbMemoryModule: 'acme-p-memory',
    stdbMultiplayerModule: 'acme-p-mp',
    stdbToken: 'user-jwt',
    getScopedToken,
  };
}

/** Replace global fetch with a recorder returning `statuses` in order (JSON body `json`). */
function stubFetch(statuses: number[], json: unknown = []) {
  const seen: { url: string; auth?: string; method?: string; body?: unknown }[] = [];
  const original = globalThis.fetch;
  let i = 0;
  globalThis.fetch = (async (url: string, init: RequestInit) => {
    const headers = (init.headers ?? {}) as Record<string, string>;
    seen.push({ url: String(url), auth: headers['Authorization'], method: init.method, body: init.body });
    const status = statuses[Math.min(i++, statuses.length - 1)];
    return {
      ok: status < 400,
      status,
      text: async () => 'denied',
      json: async () => JSON.parse(JSON.stringify(json)),
    };
  }) as unknown as typeof fetch;
  return {
    seen,
    restore: () => {
      globalThis.fetch = original;
    },
  };
}

beforeEach(() => resetScopedTokenCache());

test('temporal /sql bears the minted scoped token, not stdbToken', async () => {
  const minted: [string, string][] = [];
  const cfg = config(async (db, scope) => {
    minted.push([db, scope]);
    return jwt(0); // expired ⇒ never cached
  });
  const { seen, restore } = stubFetch([200]);
  try {
    await executeTemporalSql(cfg, 'acme-p-telemetry', 'SELECT 1');
  } finally {
    restore();
  }
  assert.deepEqual(minted, [['acme-p-telemetry', 'temporal:read']]);
  assert.equal(seen.length, 1);
  assert.equal(seen[0].auth, `Bearer ${jwt(0)}`);
  assert.ok(seen[0].url.endsWith('/v1/database/acme-p-telemetry/sql'));
});

test('403 costs exactly one re-mint and one retry', async () => {
  let mints = 0;
  const cfg = config(async () => {
    mints++;
    return jwt(0);
  });
  const { seen, restore } = stubFetch([403, 200]);
  let result;
  try {
    result = await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 1');
  } finally {
    restore();
  }
  assert.equal(mints, 2, 'one initial mint + exactly one re-mint');
  assert.equal(seen.length, 2, 'exactly one retry');
  assert.equal(result.error, undefined);
});

test('401 costs exactly one re-mint and one retry', async () => {
  let mints = 0;
  const cfg = config(async () => {
    mints++;
    return jwt(0);
  });
  const { seen, restore } = stubFetch([401, 200]);
  let result;
  try {
    result = await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 1');
  } finally {
    restore();
  }
  assert.equal(mints, 2, 'one initial mint + exactly one re-mint');
  assert.equal(seen.length, 2, 'exactly one retry');
  assert.equal(result.error, undefined);
});

test('a second 403 falls back to one stdbToken request, no loop', async () => {
  let mints = 0;
  const cfg = config(async () => {
    mints++;
    return jwt(0);
  });
  const { seen, restore } = stubFetch([403, 403, 200]);
  let result;
  try {
    result = await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 1');
  } finally {
    restore();
  }
  assert.equal(mints, 2, 'one initial mint + exactly one re-mint');
  assert.equal(seen.length, 3, 'retry, then one fallback request');
  assert.equal(seen[2].auth, 'Bearer user-jwt', 'fallback bears stdbToken');
  assert.equal(result.error, undefined);
});

test('a 403 on the fallback request surfaces the error', async () => {
  const cfg = config(async () => jwt(0));
  const { seen, restore } = stubFetch([403, 403, 403]);
  let result;
  try {
    result = await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 1');
  } finally {
    restore();
  }
  assert.equal(seen.length, 3);
  assert.match(result.error ?? '', /^HTTP 403/);
});

test('a throwing mint falls back to one stdbToken request', async () => {
  const cfg = config(async () => {
    throw new Error('no org connection');
  });
  const { seen, restore } = stubFetch([200]);
  let result;
  try {
    result = await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 1');
  } finally {
    restore();
  }
  assert.equal(seen.length, 1);
  assert.equal(seen[0].auth, 'Bearer user-jwt');
  assert.equal(result.error, undefined);
});

test('no getScopedToken ⇒ unchanged legacy behaviour (stdbToken bearer, no retry)', async () => {
  const { seen, restore } = stubFetch([403]);
  try {
    await executeTemporalSql(config(), 'acme-p-core', 'SELECT 1');
  } finally {
    restore();
  }
  assert.equal(seen.length, 1);
  assert.equal(seen[0].auth, 'Bearer user-jwt');
});

test('mintViaOrg parses the envelope: success ⇒ token, error ⇒ throw, no conn ⇒ throw', async () => {
  const calls: unknown[] = [];
  let reply = JSON.stringify({ success: true, data: { token: 'minted-tok' } });
  const conn = {
    procedures: {
      mintDbToken: async (args: unknown) => {
        calls.push(args);
        return reply;
      },
    },
  };
  const fn = mintViaOrg(() => conn);
  assert.equal(await fn('acme-p-core', 'temporal:read'), 'minted-tok');
  assert.deepEqual(calls, [{ dbName: 'acme-p-core', scope: 'temporal:read' }]);
  reply = JSON.stringify({ success: false, error: 'not authorized for acme-p-core' });
  await assert.rejects(() => fn('acme-p-core', 'read'), /not authorized/);
  await assert.rejects(() => mintViaOrg(() => null)('acme-p-core', 'read'), /no org connection/);
});

test('mintViaHttp mints over /call as the given bearer', async () => {
  // Wire body = JSON.stringify(JSON.stringify(envelope)): the procedure's String return, JSON-encoded.
  const { seen, restore } = stubFetch([200], JSON.stringify({ success: true, data: { token: 'minted-tok' } }));
  let token;
  try {
    token = await mintViaHttp('wss://example.invalid', 'acme-org', async () => 'user-jwt')('acme-p-core', 'temporal:read');
  } finally {
    restore();
  }
  assert.equal(token, 'minted-tok');
  assert.equal(seen.length, 1);
  assert.equal(seen[0].method, 'POST');
  assert.equal(seen[0].url, 'https://example.invalid/v1/database/acme-org/call/mint_db_token');
  assert.equal(seen[0].auth, 'Bearer user-jwt');
  assert.equal(seen[0].body, JSON.stringify(['acme-p-core', 'temporal:read']));
});

test('mintViaHttp fails closed: error envelope, HTTP error, no caller token', async () => {
  const mint = (bearer: string | null) =>
    mintViaHttp('wss://example.invalid', 'acme-org', async () => bearer)('acme-p-core', 'temporal:read');

  let stub = stubFetch([200], JSON.stringify({ success: false, error: 'not authorized for acme-p-core' }));
  try {
    await assert.rejects(() => mint('user-jwt'), /not authorized/);
  } finally {
    stub.restore();
  }

  stub = stubFetch([401]);
  try {
    await assert.rejects(() => mint('user-jwt'), /HTTP 401/);
  } finally {
    stub.restore();
  }

  stub = stubFetch([200]);
  try {
    await assert.rejects(() => mint(null), /no caller token/);
    assert.equal(stub.seen.length, 0, 'no request without a caller token');
  } finally {
    stub.restore();
  }
});

test('a live token is cached per (db, scope), so a second call does not re-mint', async () => {
  let mints = 0;
  const live = jwt(Math.floor(Date.now() / 1000) + 900);
  const cfg = config(async () => {
    mints++;
    return live;
  });
  const { restore } = stubFetch([200]);
  try {
    await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 1');
    await executeTemporalSql(cfg, 'acme-p-core', 'SELECT 2');
  } finally {
    restore();
  }
  assert.equal(mints, 1);
});

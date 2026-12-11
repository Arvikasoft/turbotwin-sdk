/**
 * createCallerTemporalConfigResolver: history is minted AS THE ASKING USER over
 * HTTP /call, and the returned config carries only that minted token. Fake org
 * connections (as in project-plane.test.ts) and a stubbed fetch; no server.
 */
import { describe, it, expect, vi, afterEach } from 'vite-plus/test';
import type { SdkConfig, SpacetimeConnections } from '@turbotwin/sdk';
import { createCallerTemporalConfigResolver, type CallerTemporalDeps } from './project-resolver.js';
import { runInAgentContext } from './base-agent.js';

const USER = 'aa'.repeat(32);
const OTHER = 'bb'.repeat(32);
const base = { stdbUri: 'wss://h', stdbToken: 'agent-token' } as SdkConfig;

function orgConnections(route: string | null, telemetryStatus = 'Active'): SpacetimeConnections {
  return {
    multiplayer: {
      db: {
        presence_state: {
          iter: () => [
            { userIdentity: { toHexString: () => USER }, presenceId: 1n },
            { userIdentity: { toHexString: () => OTHER }, presenceId: 2n },
          ],
        },
        my_player_focuses: {
          iter: () =>
            route
              ? [
                  { presenceId: 1n, currentRoute: route },
                  { presenceId: 2n, currentRoute: route },
                ]
              : [],
        },
      },
    },
    org: {
      db: {
        service_projects: { iter: () => [{ id: 7n, projectName: 'p' }] },
        my_projects: { iter: () => [] },
        module_deployment: {
          iter: () => [
            {
              projectId: 7,
              moduleType: { tag: 'Telemetry' },
              status: { tag: telemetryStatus },
              databaseName: 'o-p-telemetry',
            },
          ],
        },
      },
    },
  } as unknown as SpacetimeConnections;
}

const envelope = (env: unknown) => new Response(JSON.stringify(JSON.stringify(env)), { status: 200 });

/** A JWT-shaped token whose `exp` is `ttlS` seconds from (possibly fake) now. */
const jwt = (ttlS: number, tag = 'x') => `h.${btoa(JSON.stringify({ exp: Math.floor(Date.now() / 1000) + ttlS, tag }))}.s`;

function setup(
  opts: {
    route?: string | null;
    reply?: () => Response;
    callerToken?: string | null;
    telemetryStatus?: string;
  } & Partial<CallerTemporalDeps> = {},
) {
  const fetchSpy = vi.fn(async () => opts.reply?.() ?? envelope({ success: true, data: { token: 'minted-tok' } }));
  vi.stubGlobal('fetch', fetchSpy);
  const resolve = createCallerTemporalConfigResolver({
    base,
    org: 'o',
    orgConnections: orgConnections(opts.route === undefined ? '/project/7' : opts.route, opts.telemetryStatus),
    getCallerToken: async () => (opts.callerToken === undefined ? 'user-jwt' : opts.callerToken),
    staticModules: opts.staticModules,
  });
  const as =
    (hex: string) =>
    <T>(fn: () => Promise<T>) =>
      runInAgentContext({ sessionId: 1n, presenceId: null, senderIdentity: { toHexString: () => hex } as never }, fn);
  return { fetchSpy, resolve, asUser: as(USER), asOther: as(OTHER) };
}

afterEach(() => {
  vi.unstubAllGlobals();
  vi.useRealTimers();
});

describe('createCallerTemporalConfigResolver', () => {
  it('refuses outside an agent context, with no request', async () => {
    const { fetchSpy, resolve } = setup();
    expect(typeof (await resolve('telemetry'))).toBe('string');
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it("mints on the org db with the user's bearer; the minted token is the only bearer", async () => {
    const { fetchSpy, resolve, asUser } = setup();
    const result = (await asUser(() => resolve('telemetry'))) as SdkConfig;
    expect(fetchSpy).toHaveBeenCalledOnce();
    const [url, init] = fetchSpy.mock.calls[0] as unknown as [string, RequestInit];
    expect(url).toBe('https://h/v1/database/o-org/call/mint_db_token');
    expect(init.method).toBe('POST');
    expect((init.headers as Record<string, string>).Authorization).toBe('Bearer user-jwt');
    expect(init.body).toBe(JSON.stringify(['o-p-telemetry', 'temporal:read']));
    expect(result.stdbToken).toBe('minted-tok');
    expect(result.getScopedToken).toBeUndefined();
    expect(result.stdbTelemetryModule).toBe('o-p-telemetry');
    expect(JSON.stringify(result)).not.toContain('agent-token');
  });

  it('turns an error envelope into a refusal', async () => {
    const { resolve, asUser } = setup({ reply: () => envelope({ success: false, error: 'not authorized for o-p-core' }) });
    const out = await asUser(() => resolve('core'));
    expect(typeof out).toBe('string');
    expect(out).toContain('not authorized');
    expect(out).toContain('o-p-core');
  });

  it('refuses with no request when the caller has no relayed token', async () => {
    const { fetchSpy, resolve, asUser } = setup({ callerToken: null });
    expect(typeof (await asUser(() => resolve('telemetry')))).toBe('string');
    expect(fetchSpy).not.toHaveBeenCalled();
  });

  it('falls back to staticModules when the user is on no project route', async () => {
    const { fetchSpy, resolve, asUser } = setup({ route: null, staticModules: { core: 's-core', telemetry: 's-tel' } });
    const result = (await asUser(() => resolve('core'))) as SdkConfig;
    expect((fetchSpy.mock.calls[0] as unknown as [string, RequestInit])[1].body).toBe(
      JSON.stringify(['s-core', 'temporal:read']),
    );
    expect(result.stdbCoreModule).toBe('s-core');
  });

  it('telemetry history in a project without an Active Telemetry module: says so, with no mint', async () => {
    const { fetchSpy, resolve, asUser } = setup({ telemetryStatus: 'Failed' });
    expect(await asUser(() => resolve('telemetry'))).toBe('This project has no active Telemetry deployment.');
    expect(fetchSpy).not.toHaveBeenCalled();
    // Core history of the same project still mints.
    expect(((await asUser(() => resolve('core'))) as SdkConfig).stdbCoreModule).toBe('o-p-core');
  });

  it('refuses when there is neither a project route nor staticModules', async () => {
    const { fetchSpy, resolve, asUser } = setup({ route: null });
    expect(await asUser(() => resolve('core'))).toMatch(/cannot tell which project/);
    expect(fetchSpy).not.toHaveBeenCalled();
  });
});

describe('createCallerTemporalConfigResolver token cache', () => {
  const ok = (token: string) => () => envelope({ success: true, data: { token } });

  it('the same user and db twice mint once; another db mints again', async () => {
    const { fetchSpy, resolve, asUser } = setup({ reply: ok(jwt(900)) });
    const a = (await asUser(() => resolve('telemetry'))) as SdkConfig;
    const b = (await asUser(() => resolve('telemetry'))) as SdkConfig;
    expect(fetchSpy).toHaveBeenCalledOnce();
    expect(b.stdbToken).toBe(a.stdbToken);
    await asUser(() => resolve('core'));
    expect(fetchSpy).toHaveBeenCalledTimes(2);
  });

  it('concurrent calls for the same user and db share one mint; a shared failure is not cached', async () => {
    let fail = true;
    const { fetchSpy, resolve, asUser } = setup({
      reply: () => (fail ? envelope({ success: false, error: 'rate limited' }) : ok(jwt(900))()),
    });
    const failed = await Promise.all([1, 2, 3].map(() => asUser(() => resolve('telemetry'))));
    expect(fetchSpy).toHaveBeenCalledOnce();
    expect(failed.every((r) => typeof r === 'string')).toBe(true);
    fail = false;
    const ok3 = await Promise.all([1, 2, 3].map(() => asUser(() => resolve('telemetry'))));
    expect(fetchSpy).toHaveBeenCalledTimes(2);
    expect(ok3.every((r) => typeof r === 'object')).toBe(true);
  });

  it('another user mints separately and gets their own token', async () => {
    let n = 0;
    const { fetchSpy, resolve, asUser, asOther } = setup({ reply: () => ok(jwt(900, `t${++n}`))() });
    const mine = (await asUser(() => resolve('telemetry'))) as SdkConfig;
    const theirs = (await asOther(() => resolve('telemetry'))) as SdkConfig;
    expect(fetchSpy).toHaveBeenCalledTimes(2);
    expect(theirs.stdbToken).not.toBe(mine.stdbToken);
  });

  it('a failed mint is not cached', async () => {
    let fail = true;
    const { fetchSpy, resolve, asUser } = setup({
      reply: () => (fail ? envelope({ success: false, error: 'rate limited' }) : ok(jwt(900))()),
    });
    expect(typeof (await asUser(() => resolve('telemetry')))).toBe('string');
    fail = false;
    expect(typeof (await asUser(() => resolve('telemetry')))).toBe('object');
    expect(fetchSpy).toHaveBeenCalledTimes(2);
  });

  it('reuses for at most 120 s, and never past exp - 60 s', async () => {
    vi.useFakeTimers();
    const long = setup({ reply: () => ok(jwt(900))() });
    await long.asUser(() => long.resolve('telemetry'));
    vi.advanceTimersByTime(119_000);
    await long.asUser(() => long.resolve('telemetry'));
    expect(long.fetchSpy).toHaveBeenCalledOnce();
    vi.advanceTimersByTime(2_000);
    await long.asUser(() => long.resolve('telemetry'));
    expect(long.fetchSpy).toHaveBeenCalledTimes(2);

    // exp 100 s out: usable until exp - 60 s = 40 s, below the 120 s cap.
    const short = setup({ reply: () => ok(jwt(100))() });
    await short.asUser(() => short.resolve('telemetry'));
    vi.advanceTimersByTime(41_000);
    await short.asUser(() => short.resolve('telemetry'));
    expect(short.fetchSpy).toHaveBeenCalledTimes(2);
  });

  it('an unreadable token (no exp) is never cached', async () => {
    const { fetchSpy, resolve, asUser } = setup();
    await asUser(() => resolve('telemetry'));
    await asUser(() => resolve('telemetry'));
    expect(fetchSpy).toHaveBeenCalledTimes(2);
  });
});

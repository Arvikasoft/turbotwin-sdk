/**
 * Fake WorkOS POST /user_management/authenticate on 127.0.0.1, strict about
 * refresh tokens the way WorkOS is: single use, rotated on every exchange, and a
 * 30 s replay grace (a replay inside it returns the SAME pair; after it, and for
 * any token it never issued, 400 invalid_grant). A refresh without
 * organization_id keeps the session's most recent org. Tests never call
 * api.workos.com.
 */
import { createServer } from 'node:http';

export const jwt = (claims) => `h.${Buffer.from(JSON.stringify(claims)).toString('base64url')}.s`;
export const claims = (token) => JSON.parse(Buffer.from(token.split('.')[1], 'base64url').toString());
const now = () => Math.floor(Date.now() / 1000);

/** A fake instance webclient: serves `config` (its RuntimeConfig) at /config.json on 127.0.0.1. */
export async function serveConfig(config) {
  const server = createServer((req, res) => {
    res.writeHead(req.url === '/config.json' ? 200 : 404, { 'Content-Type': 'application/json' });
    res.end(req.url === '/config.json' ? JSON.stringify(config) : '{}');
  });
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  return { origin: `http://127.0.0.1:${server.address().port}`, close: () => new Promise((r) => server.close(r)) };
}

export async function fakeWorkOS() {
  const live = new Map(); // redeemable refresh token -> the org its session is on
  const spent = new Map(); // refresh token -> { at, pair }
  // mode: ok | down (503) | skew (token clock 1 h ahead); latencyMs per request; graceMs = WorkOS's replay grace
  const state = { mode: 'ok', latencyMs: 150, graceMs: 30_000, calls: 0, replays: 0, n: 0, sub: 'user_1' };
  const server = createServer((req, res) => {
    let body = '';
    req.on('data', (c) => {
      body += c;
    });
    req.on('end', () =>
      setTimeout(() => {
        const send = (status, obj) => {
          res.writeHead(status, { 'Content-Type': 'application/json' });
          res.end(JSON.stringify(obj));
        };
        if (req.method !== 'POST' || req.url !== '/user_management/authenticate') return send(404, {});
        state.calls++;
        if (state.mode === 'down') return send(503, {});
        const { refresh_token: rt, organization_id: org } = JSON.parse(body);
        const used = spent.get(rt);
        if (used && Date.now() - used.at < state.graceMs) {
          state.replays++;
          return send(200, used.pair);
        }
        if (!live.has(rt)) return send(400, { error: 'invalid_grant' });
        const sessionOrg = org ?? live.get(rt);
        live.delete(rt);
        const t = now();
        const [iat, exp] = state.mode === 'skew' ? [t + 3600, t + 4500] : [t, t + 900];
        const pair = { access_token: jwt({ iat, exp, org_id: sessionOrg, sub: state.sub, n: ++state.n }), refresh_token: `rt-${state.n}` };
        live.set(pair.refresh_token, sessionOrg);
        spent.set(rt, { at: Date.now(), pair });
        send(200, pair);
      }, state.latencyMs),
    );
  });
  await new Promise((r) => server.listen(0, '127.0.0.1', r));
  return {
    origin: `http://127.0.0.1:${server.address().port}`,
    state,
    /** Hand out a refresh token the fake accepts once (what a login returns). */
    issue: (rt, org = 'org_x') => {
      live.set(rt, org);
      return rt;
    },
    isLive: (rt) => live.has(rt),
    /** The chain died (session revoked / inactivity timeout). */
    kill: (rt) => {
      live.delete(rt);
    },
    close: () => new Promise((r) => server.close(r)),
  };
}

/**
 * Interactive WorkOS logins for the `tt-login` CLI (login.ts). Nothing in the
 * MCP server calls this — the server never opens a browser.
 *
 *   performDeviceAuth   device authorization grant (default): prints a code,
 *                       opens the confirmation page, polls for the tokens.
 *   performBrowserAuth  loopback PKCE (fallback, `--browser`): needs a
 *                       127.0.0.1:9876/9877 redirect registered on the client.
 *
 * Both return Credentials; the caller (login.ts) persists them via auth.ts.
 */

import { createServer, type Server } from 'node:http';
import { spawn } from 'node:child_process';
import { readFileSync } from 'node:fs';
import {
  generateCodeVerifier,
  generateCodeChallenge,
  generateState,
  decodeJwtOrgId,
  localExpiry,
  WORKOS_API_BASE,
  REGISTERED_CALLBACK_PORTS,
  redirectUriForPort,
  type Credentials,
} from './auth.js';

const CALLBACK_TIMEOUT_MS = 120_000;

/**
 * Try to bind a callback server on the first available registered port.
 * Falls back through `REGISTERED_CALLBACK_PORTS` so a tool already bound to
 * the primary port (e.g., Blender MCP on 9876) doesn't block login. Each
 * port listed there must also be registered as a redirect_uri in WorkOS.
 */
async function bindCallbackServer(): Promise<{ server: Server; port: number }> {
  for (const port of REGISTERED_CALLBACK_PORTS) {
    const server = createServer();
    try {
      await new Promise<void>((resolve, reject) => {
        const onError = (err: NodeJS.ErrnoException): void => {
          server.off('listening', onListen);
          reject(err);
        };
        const onListen = (): void => {
          server.off('error', onError);
          resolve();
        };
        server.once('error', onError);
        server.once('listening', onListen);
        server.listen(port, '127.0.0.1');
      });
      return { server, port };
    } catch (err) {
      if ((err as NodeJS.ErrnoException).code !== 'EADDRINUSE') throw err;
      server.close();
    }
  }
  throw new Error(
    `All registered callback ports in use: ${REGISTERED_CALLBACK_PORTS.join(', ')}. ` +
      `Close the conflicting process (e.g., Blender MCP server on 9876) and retry.`,
  );
}

/** Detect WSL2 environment. */
function isWSL(): boolean {
  try {
    const version = readFileSync('/proc/version', 'utf-8');
    return version.toLowerCase().includes('microsoft');
  } catch {
    return false;
  }
}

/**
 * The command that opens a WorkOS sign-in page in the default browser, or null
 * when the URL is only printed. The URL can come from a remote response (device
 * flow), so only an https WorkOS/AuthKit URL is opened, and no shell ever parses
 * it. `BROWSER=none` (the create-react-app and Vite convention) prints every URL:
 * the test suite sets it, so no test opens a sign-in page on a developer's machine.
 */
export function browserCommandFor(url: string, env: NodeJS.ProcessEnv = process.env): [string, string[]] | null {
  if (env.BROWSER === 'none') return null;
  let u: URL;
  try {
    u = new URL(url);
  } catch {
    return null;
  }
  // Only WorkOS and AuthKit hosts open automatically: a sign-in page on a custom AuthKit domain is printed, not opened.
  if (u.protocol !== 'https:' || !/(^|\.)(workos\.com|authkit\.app)$/.test(u.hostname)) return null;
  return process.platform === 'win32' || isWSL()
    ? ['rundll32.exe', ['url.dll,FileProtocolHandler', u.href]] // no cmd.exe: nothing re-parses the URL
    : [process.platform === 'darwin' ? 'open' : 'xdg-open', [u.href]];
}

/** Open a sign-in URL with {@link browserCommandFor}, or ask the user to open it. */
function openBrowser(url: string): void {
  const command = browserCommandFor(url);
  if (!command) {
    console.log('Open the Sign-in URL above in your browser.');
    return;
  }
  const [cmd, args] = command;
  const child = spawn(cmd, args, { stdio: 'ignore', detached: true });
  child.on('error', () => console.log('Could not open a browser — open the Sign-in URL above.'));
  child.unref();
}

/** HTML page shown in browser after successful login. */
const SUCCESS_HTML = `<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <title>TurboTwin - Login Successful</title>
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif; display: flex; justify-content: center; align-items: center; min-height: 100vh; margin: 0; background: #f5f5f5; }
    .card { background: white; border-radius: 12px; padding: 48px; text-align: center; box-shadow: 0 2px 8px rgba(0,0,0,0.1); max-width: 400px; }
    h1 { color: #1a1a1a; margin: 0 0 16px; font-size: 24px; }
    p { color: #666; margin: 0; line-height: 1.5; }
    .check { font-size: 48px; margin-bottom: 16px; }
  </style>
</head>
<body>
  <div class="card">
    <div class="check">&#10003;</div>
    <h1>Login Successful</h1>
    <p>You can close this tab and return to your terminal.<br>TurboTwin credentials have been saved.</p>
  </div>
  <script>setTimeout(() => window.close(), 500);</script>
</body>
</html>`;

/** HTML page shown in browser on login error. The message can come from the callback's query string: escaped. */
export function errorHtml(message: string): string {
  const safe = message.replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
  return `<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <title>TurboTwin - Login Failed</title>
  <style>
    body { font-family: -apple-system, BlinkMacSystemFont, 'Segoe UI', sans-serif; display: flex; justify-content: center; align-items: center; min-height: 100vh; margin: 0; background: #f5f5f5; }
    .card { background: white; border-radius: 12px; padding: 48px; text-align: center; box-shadow: 0 2px 8px rgba(0,0,0,0.1); max-width: 400px; }
    h1 { color: #c62828; margin: 0 0 16px; font-size: 24px; }
    p { color: #666; margin: 0; line-height: 1.5; }
    .icon { font-size: 48px; margin-bottom: 16px; }
  </style>
</head>
<body>
  <div class="card">
    <div class="icon">&#10007;</div>
    <h1>Login Failed</h1>
    <p>${safe}</p>
  </div>
</body>
</html>`;
}

export interface BrowserAuthOptions {
  /** WorkOS organization_id to pre-select during auth. */
  organizationId?: string;
  /** WorkOS client id for the login profile's instance (there is no default). */
  workosClientId: string;
}

/**
 * Perform a full browser-based PKCE auth flow.
 *
 * 1. Generates PKCE params
 * 2. Builds WorkOS authorize URL (with optional organization_id)
 * 3. Starts temp HTTP server on port 9876
 * 4. Opens browser
 * 5. Waits for callback (120s timeout)
 * 6. Exchanges code for tokens and returns them (the caller persists them)
 */
export async function performBrowserAuth(options: BrowserAuthOptions): Promise<Credentials> {
  const clientId = options.workosClientId;
  const codeVerifier = generateCodeVerifier();
  const codeChallenge = generateCodeChallenge(codeVerifier);
  const state = generateState();

  // Bind the callback server first so we know the actual port (and thus
  // the redirect_uri) before opening the browser. WorkOS rejects any
  // redirect_uri that doesn't exactly match a registered URI, so the
  // value sent in `authParams` must match the bound port.
  const { server, port } = await bindCallbackServer();
  const redirectUri = redirectUriForPort(port);

  // Build authorization URL
  const authParams = new URLSearchParams({
    client_id: clientId,
    redirect_uri: redirectUri,
    response_type: 'code',
    provider: 'authkit',
    code_challenge: codeChallenge,
    code_challenge_method: 'S256',
    state,
  });

  if (options.organizationId) {
    authParams.set('organization_id', options.organizationId);
  }

  const authUrl = `${WORKOS_API_BASE}/user_management/authorize?${authParams.toString()}`;

  // Wait for the callback on the already-bound server.
  const result = await new Promise<{ code: string } | { error: string }>((resolve) => {
    const finish = (outcome: { code: string } | { error: string }): void => {
      clearTimeout(timeout);
      server.close();
      resolve(outcome);
    };

    const timeout = setTimeout(() => {
      finish({
        error:
          `Timed out after 120 s waiting for ${redirectUri}. If another program on Windows listens on port ${port} ` +
          "(for example the Blender MCP add-on), the browser's redirect went there — run /tt-login without --browser to use a device code.",
      });
    }, CALLBACK_TIMEOUT_MS);

    server.on('request', (req, res) => {
      const url = new URL(req.url ?? '/', `http://localhost:${port}`);

      if (url.pathname !== '/callback') {
        res.writeHead(404);
        res.end('Not found');
        return;
      }

      const callbackError = url.searchParams.get('error');
      if (callbackError) {
        const desc = url.searchParams.get('error_description') ?? callbackError;
        res.writeHead(200, { 'Content-Type': 'text/html' });
        res.end(errorHtml(desc));
        finish({ error: desc });
        return;
      }

      const callbackState = url.searchParams.get('state');
      if (callbackState !== state) {
        res.writeHead(200, { 'Content-Type': 'text/html' });
        res.end(errorHtml('Invalid state parameter. Possible CSRF attack.'));
        finish({ error: 'State mismatch' });
        return;
      }

      const code = url.searchParams.get('code');
      if (!code) {
        res.writeHead(200, { 'Content-Type': 'text/html' });
        res.end(errorHtml('No authorization code received.'));
        finish({ error: 'No code in callback' });
        return;
      }

      res.writeHead(200, { 'Content-Type': 'text/html' });
      res.end(SUCCESS_HTML);
      finish({ code });
    });

    server.on('error', (err: NodeJS.ErrnoException) => {
      finish({ error: `Server error: ${err.message}` });
    });

    console.log('Opening browser for authentication...');
    console.log(`Waiting for callback on ${redirectUri}...`);
    if (port !== REGISTERED_CALLBACK_PORTS[0]) {
      console.log(`(Primary port ${REGISTERED_CALLBACK_PORTS[0]} was in use; using fallback ${port}.)`);
    }
    console.log('');
    console.log(`Sign-in URL: ${authUrl}`);
    console.log('');
    openBrowser(authUrl);
  });

  if ('error' in result) {
    throw new Error(result.error);
  }

  // Exchange authorization code for tokens
  const tokenUrl = `${WORKOS_API_BASE}/user_management/authenticate`;
  const tokenResponse = await fetch(tokenUrl, {
    method: 'POST',
    headers: {
      'Content-Type': 'application/json',
      Accept: 'application/json',
    },
    body: JSON.stringify({
      code: result.code,
      client_id: clientId,
      grant_type: 'authorization_code',
      code_verifier: codeVerifier,
    }),
  });

  if (!tokenResponse.ok) {
    const errorText = await tokenResponse.text();
    throw new Error(`Token exchange failed (${tokenResponse.status}): ${errorText}`);
  }

  const tokenData = (await tokenResponse.json()) as Record<string, string>;
  const at = tokenData.access_token;
  return {
    access_token: at,
    refresh_token: tokenData.refresh_token,
    expires_at: localExpiry(at),
    token_type: 'Bearer',
    api_base: WORKOS_API_BASE,
    client_id: clientId,
    redirect_uri: redirectUri,
    created_at: Math.floor(Date.now() / 1000),
    org_id: decodeJwtOrgId(at) ?? options.organizationId,
  };
}

/** The client has no device grant (fall back to the loopback browser flow). */
export class DeviceAuthUnavailable extends Error {}

const NO_DEVICE_GRANT = new Set(['invalid_client', 'unauthorized_client', 'unsupported_grant_type']);

async function post(path: string, fields: Record<string, string>, form = false) {
  const res = await fetch(`${WORKOS_API_BASE}${path}`, {
    method: 'POST',
    headers: { 'Content-Type': form ? 'application/x-www-form-urlencoded' : 'application/json', Accept: 'application/json' },
    body: form ? new URLSearchParams(fields) : JSON.stringify(fields),
    signal: AbortSignal.timeout(10_000),
  });
  return { status: res.status, body: (await res.json().catch(() => ({}))) as Record<string, unknown> };
}

const str = (v: unknown): string | undefined => (typeof v === 'string' ? v : undefined);

/**
 * WorkOS device authorization grant. Prints the sign-in URL and code (never
 * the device_code), opens the browser, and polls until confirmed or expired.
 * Throws DeviceAuthUnavailable when the client has no device grant.
 */
export async function performDeviceAuth(clientId: string): Promise<Credentials> {
  // The WorkOS API reference says JSON and its CLI Auth guide shows a form body: try JSON, retry once as a form.
  let form = false;
  let r = await post('/user_management/authorize/device', { client_id: clientId });
  if (r.status === 415 || (r.status === 400 && r.body.error === 'invalid_request')) {
    form = true;
    r = await post('/user_management/authorize/device', { client_id: clientId }, true);
  }
  const err0 = str(r.body.error) ?? '';
  if (r.status === 404 || NO_DEVICE_GRANT.has(err0)) {
    throw new DeviceAuthUnavailable(`device login is not available for this client (HTTP ${r.status} ${err0})`);
  }
  if (r.status < 200 || r.status >= 300) throw new Error(`WorkOS device login failed (HTTP ${r.status} ${err0}) — retry in a minute`);

  const deviceCode = str(r.body.device_code) ?? '';
  const userCode = str(r.body.user_code) ?? '';
  const url = str(r.body.verification_uri_complete) ?? str(r.body.verification_uri) ?? '';
  const ttl = typeof r.body.expires_in === 'number' ? r.body.expires_in : 300;
  let interval = typeof r.body.interval === 'number' ? r.body.interval : 5;

  console.log(`Sign-in URL: ${url}`);
  console.log(`  Code: ${userCode} — confirm it in the browser (expires in ${Math.round(ttl / 60)} min)`);
  console.log('');
  openBrowser(url);

  const deadline = Date.now() + ttl * 1000;
  while (Date.now() < deadline) {
    await new Promise((res) => setTimeout(res, interval * 1000));
    let p: { status: number; body: Record<string, unknown> };
    try {
      p = await post(
        '/user_management/authenticate',
        {
          grant_type: 'urn:ietf:params:oauth:grant-type:device_code',
          device_code: deviceCode,
          client_id: clientId,
        },
        form,
      );
    } catch {
      continue;
    } // network blip: keep polling
    const at = str(p.body.access_token);
    if (p.status >= 200 && p.status < 300 && at) {
      return {
        access_token: at,
        refresh_token: str(p.body.refresh_token),
        expires_at: localExpiry(at),
        token_type: 'Bearer',
        api_base: WORKOS_API_BASE,
        client_id: clientId,
        created_at: Math.floor(Date.now() / 1000),
        org_id: decodeJwtOrgId(at) ?? str(p.body.organization_id),
      };
    }
    const e = str(p.body.error) ?? '';
    if (e === 'authorization_pending' || p.status >= 500 || p.status === 429) continue;
    if (e === 'slow_down') {
      interval += 5;
      continue;
    }
    if (e === 'expired_token') break;
    if (e === 'access_denied') throw new Error('Login was denied in the browser.');
    if (e === 'invalid_grant') throw new Error('The login code is no longer valid. Run /tt-login again.');
    if (NO_DEVICE_GRANT.has(e)) throw new DeviceAuthUnavailable(`device login is not available for this client (HTTP ${p.status} ${e})`);
    throw new Error(`Login failed (HTTP ${p.status} ${e})`);
  }
  throw new Error(`The login code expired after ${Math.round(ttl / 60)} min without confirmation. Run /tt-login again.`);
}

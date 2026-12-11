import { afterEach, describe, expect, it, vi } from 'vitest';

import { openWebSocket, type WebSocketArgs } from '../src/sdk/ws';

const args: WebSocketArgs = {
  url: new URL('wss://example.test'),
  wsProtocol: ['v1.bsatn.spacetimedb'],
  nameOrAddress: 'db',
  authToken: 'jwt',
  compression: 'none',
  lightMode: false,
};

function stubFetch(status: number, statusText: string, body = ''): void {
  // Only the token POST is reached — the throw happens before the socket opens.
  vi.stubGlobal('WebSocket', class {});
  vi.stubGlobal(
    'fetch',
    vi.fn().mockResolvedValue({
      ok: false,
      status,
      statusText,
      text: () => Promise.resolve(body),
    })
  );
}

describe('websocket-token failure messages', () => {
  afterEach(() => vi.unstubAllGlobals());

  // HTTP/2 has no reason phrase, so `statusText` is empty for every browser
  // client behind an HTTP/2 edge. The numeric status is then the only signal
  // separating "re-authenticate" (401) from "back off and retry" (429/5xx).
  it('reports the numeric status when statusText is empty', async () => {
    stubFetch(503, '');
    await expect(openWebSocket({ ...args })).rejects.toThrow(
      'Failed to verify token: 503'
    );
  });

  it('keeps statusText when the server sends one', async () => {
    stubFetch(401, 'Unauthorized');
    await expect(openWebSocket({ ...args })).rejects.toThrow(
      'Failed to verify token: 401 Unauthorized'
    );
  });

  // The server puts the concrete reason in the 401 body — the difference between
  // "the JWT expired" and "we are being rate limited".
  it('includes the response body when the server sends one', async () => {
    stubFetch(401, '', 'Invalid token: ExpiredSignature\n');
    await expect(openWebSocket({ ...args })).rejects.toThrow(
      'Failed to verify token: 401 Invalid token: ExpiredSignature'
    );
  });

  it('falls back to the status when the body cannot be read', async () => {
    vi.stubGlobal('WebSocket', class {});
    vi.stubGlobal(
      'fetch',
      vi.fn().mockResolvedValue({
        ok: false,
        status: 429,
        statusText: '',
        text: () => Promise.reject(new Error('body already consumed')),
      })
    );
    await expect(openWebSocket({ ...args })).rejects.toThrow(
      'Failed to verify token: 429'
    );
  });
});

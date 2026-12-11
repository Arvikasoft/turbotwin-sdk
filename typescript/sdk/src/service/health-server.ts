/**
 * Health Server — lightweight HTTP server for container health probes.
 *
 * Bind this BEFORE any slow initialization: orchestrators (Azure Container Apps
 * and friends) probe the target port immediately, and a container with nothing
 * listening is killed before it ever finishes connecting.
 *
 * Serves `/health` and `/` with whatever `getStatus()` returns. Extra routes can
 * be supplied by the caller. Public probes should receive only liveness data.
 */

import { createServer, type Server, type ServerResponse } from 'http';

/** Extra route handlers, keyed by pathname (e.g. `{ '/agents': () => ({ agents }) }`). */
export type HealthRoutes = Record<string, () => unknown>;

export interface HealthServerOptions {
  /**
   * Map a status payload to an HTTP code. Defaults to {@link defaultHealthCode}.
   * Override when "unhealthy" isn't expressible as the conventional field.
   */
  statusCode?: (payload: unknown) => number;
}

/**
 * Default payload → HTTP code.
 *
 * The code used to be hardcoded 200, so a consumer could compute an honest status
 * and have it appear only in the BODY — which no container probe reads. A service
 * that was alive but doing nothing looked identical to a healthy one, and nothing
 * a consumer could express was able to fail the probe.
 *
 * This matters because of the schema-drift disconnect: a row that no longer
 * decodes against the bindings closes the connection, which leaves the process alive and deliberately not
 * reconnecting, so without this the container idles silently forever AND the
 * crash-loop rescue never arms, because rescue only fires for a container that
 * actually fails.
 *
 * Conservative by construction: only an explicit `status: 'unhealthy'` or
 * `healthy: false` fails. `'healthy'`, `'ok'`, `'starting'` — every value any
 * consumer emitted before this existed — still answer 200, so adopting it is
 * opt-in per consumer and no existing probe changes behaviour.
 */
export function defaultHealthCode(payload: unknown): number {
  if (!payload || typeof payload !== 'object') return 200;
  const p = payload as { status?: unknown; healthy?: unknown };
  if (p.healthy === false) return 503;
  return p.status === 'unhealthy' ? 503 : 200;
}

export class HealthServer {
  private server: Server | null = null;
  private getStatus: () => unknown;
  private routes: HealthRoutes;
  private statusCode: (payload: unknown) => number;

  constructor(getStatus: () => unknown, routes: HealthRoutes = {}, options: HealthServerOptions = {}) {
    this.getStatus = getStatus;
    this.routes = routes;
    this.statusCode = options.statusCode ?? defaultHealthCode;
  }

  start(port: number): void {
    // Already listening — skip to avoid EADDRINUSE on retry
    if (this.server) return;

    this.server = createServer((req, res) => {
      const url = new URL(req.url ?? '/', `http://localhost:${port}`);

      if (url.pathname === '/health' || url.pathname === '/') {
        const payload = this.getStatus();
        this.sendJson(res, this.statusCode(payload), payload);
        return;
      }

      const route = this.routes[url.pathname];
      if (route) {
        const payload = route();
        this.sendJson(res, this.statusCode(payload), payload);
        return;
      }

      this.sendJson(res, 404, { error: 'Not found' });
    });

    this.server.listen(port, () => {
      console.log(`[turbotwin-sdk] Health server listening on port ${port}`);
    });
  }

  async stop(): Promise<void> {
    return new Promise((resolve) => {
      if (!this.server) {
        resolve();
        return;
      }
      this.server.close(() => resolve());
    });
  }

  private sendJson(res: ServerResponse, status: number, data: unknown): void {
    res.writeHead(status, { 'Content-Type': 'application/json' });
    res.end(JSON.stringify(data, null, 2));
  }
}

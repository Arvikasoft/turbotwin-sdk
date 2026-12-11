import { expect, test } from 'vite-plus/test';
import type { Server } from 'node:http';
import { AgentRunner } from '../agent-runner.js';
import type { HealthStatus } from '../health-server.js';

test.each([
  [false, false, 0, 'starting', 200],
  [true, false, 0, 'healthy', 200],
  [true, true, 0, 'unhealthy', 503],
  [true, false, 4 * 60_000, 'healthy', 200],
  // The org connection carries the heartbeat: down 5 min, the probe restarts the container.
  [true, false, 5 * 60_000, 'unhealthy', 503],
] as const)('public health stays minimal (initialized=%s, fatal=%s, %i)', async (initialized, fatal, down, status, code) => {
  const runner = new AgentRunner(
    {
      stdbUri: 'ws://localhost:3000',
      stdbToken: 'test',
      openaiApiKey: '',
      serviceName: 'Private service',
      projectId: 'private-project',
      modules: { core: 'core', telemetry: 'telemetry', org: 'org' },
      healthPort: 0,
      logLevel: 'error',
    },
    {
      connectionManager: {
        connect: async () => {
          throw new Error('stop before database initialization');
        },
        hasFatalError: () => fatal,
        downForMs: (moduleName: string) => (moduleName === 'org' ? down : 0),
        getStatus: () => ({ core: { isConnected: false, fatalError: fatal ? 'private failure details' : null } }),
      } as never,
    },
  );
  const internals = runner as unknown as {
    initialized: boolean;
    healthServer: { server: Server; stop(): Promise<void> };
    runtime: { captureLogs(): void; opts: { getHealth(): HealthStatus } };
  };
  // This test exercises HTTP startup, without installing process-wide log capture.
  internals.runtime.captureLogs = () => {};
  await expect(runner.start()).rejects.toThrow('stop before database initialization');
  internals.initialized = initialized;
  const address = internals.healthServer.server.address();
  if (!address || typeof address === 'string') throw new Error('health server has no TCP port');
  const base = `http://127.0.0.1:${address.port}`;
  try {
    for (const path of ['/health', '/']) {
      const response = await fetch(base + path);
      expect(response.status).toBe(code);
      expect(await response.json()).toEqual({ status, timestamp: expect.any(String) });
    }
    expect((await fetch(base + '/agents')).status).toBe(404);
    // Admin > Services still receives the detailed payload through the heartbeat.
    const heartbeat = internals.runtime.opts.getHealth();
    expect(heartbeat.service.name).toBe('Private service');
    expect(heartbeat.service.projectId).toBe('private-project');
    expect(heartbeat.connections.core).toBe(fatal ? 'failed: private failure details' : 'disconnected');
    expect(heartbeat.agents).toEqual([]);
  } finally {
    await internals.healthServer.stop();
  }
});

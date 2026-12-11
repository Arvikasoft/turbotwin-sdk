/**
 * @turbotwin/sdk/service — the platform's container contract, without an AI stack.
 *
 * OPTIONAL and Node-only. A user-facing client (webclient, browser app) imports
 * `@turbotwin/sdk` and never touches this entry: nothing here is reachable from
 * the main index, and importing this module has no side effects until you call
 * something (log capture patches stdout/stderr only when `captureLogs()` runs).
 *
 * Use it when you are building a *service container* the platform deploys — a
 * simulator, connector, or worker:
 *
 *   import { ConnectionManager } from '@turbotwin/sdk';
 *   import { loadServiceConfig, resolveServiceConfig, ServiceRuntime, HealthServer }
 *     from '@turbotwin/sdk/service';
 *
 *   const cfg = resolveServiceConfig(loadServiceConfig());
 *   const runtime = new ServiceRuntime({
 *     serviceId: cfg.serviceId,
 *     getReducers: () => connections.org?.reducers,
 *     // 2 heartbeats without a reply on a socket the manager thinks is up
 *     reconnect: () => cm.isModuleConnected('org') && cm.manualReconnect('org'),
 *     getHealth: () => ({ status: 'healthy' }),
 *   });
 *   runtime.captureLogs();                       // before anything slow
 *   new HealthServer(() => ({ status: 'ok' })).start(cfg.healthPort);
 *   const cm = new ConnectionManager(cfg.sdkConfig);
 *   const connections = await cm.connect();
 *   runtime.start();                             // heartbeat + log shipping
 *
 * Guide: https://app.dev.turbotwin.cloud/docs/guides/service-containers/
 */

export { ServiceRuntime, type ServiceRuntimeOptions, type ServiceReducersLike } from './runtime.js';

export {
  ServiceConfigSchema,
  type ServiceConfig,
  type ResolvedServiceConfig,
  loadServiceConfig,
  resolveServiceConfig,
  readServiceConfigJson,
  normalizeServiceConfig,
  deriveModuleNames,
} from './config.js';

export { HealthServer, type HealthRoutes } from './health-server.js';

export { watchDriverConfig, type WatchDriverConfigOptions, type ConfigTableLike } from './driver-config.js';

export { initLogCapture, stopLogCapture, getLogDelta, getLogSnapshot, getLogLines, type LogLine } from './log-capture.js';

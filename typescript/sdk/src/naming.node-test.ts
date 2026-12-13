/**
 * Database naming: every per-org and per-project name, the names the
 * service config derives from them, and that the helpers never re-slug the org.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { deployedOptionalModules, orgModuleNames, projectIdOfDatabase, projectModuleNames } from './naming';
import { deriveModuleNames, normalizeServiceConfig, resolveServiceConfig, ServiceConfigSchema } from './service/config';
import type { SpacetimeConnections } from './types';

test('org databases, memory and asset included (org-scoped)', () => {
  assert.deepEqual(orgModuleNames('acme'), {
    org: 'acme-org',
    multiplayer: 'acme-mp',
    asset: 'acme-assets',
    memory: 'acme-agents',
  });
});

test('project databases', () => {
  assert.deepEqual(projectModuleNames('acme', 'site-a'), {
    core: 'acme-site-a-core',
    telemetry: 'acme-site-a-telemetry',
    simulator: 'acme-site-a-simulator',
    connector: 'acme-site-a-connector',
  });
});

test('the org is the platform org_name verbatim: no slugging, no -org stripping', () => {
  // The platform formats `{org_name}-agents` etc. from the registry slug as-is,
  // so a grandfathered name must not be "fixed" here (callers slug display
  // names at their own boundary).
  assert.equal(orgModuleNames('acme_co').memory, 'acme_co-agents');
  assert.equal(projectModuleNames('acme_co', 'p').core, 'acme_co-p-core');
  assert.equal(orgModuleNames('acme-org').org, 'acme-org-org');
});

test('a service with a module map opens only its targets and Org', () => {
  assert.deepEqual(deriveModuleNames('acme', 'site-a'), {
    ...orgModuleNames('acme'),
    ...projectModuleNames('acme', 'site-a'),
  });
  const m = deriveModuleNames('acme', 'site-a', { core: 'custom-core', memory: 'shared-agents' });
  assert.equal(m.core, 'custom-core');
  assert.equal(m.memory, 'shared-agents');
  assert.equal(m.telemetry, '');
  assert.equal(m.multiplayer, '');
  assert.equal(m.org, 'acme-org');
  assert.equal(deriveModuleNames('acme', 'site-a', { telemetry: 'readings' }).core, '');
});

test('Core-only service configs do not dial untargeted databases', () => {
  const connection = { uri: 'ws://localhost', projects: ['site-a'] };
  const common = { service: { name: 'worker', token: 't' }, org: 'acme' };
  const base = { version: 2, ...common };
  const modules = { core: 'acme-site-a-core' };
  const cases = [
    { ...base, connection },
    { ...base, connection: { ...connection, modules: { ...modules, org: 'acme-org' } } },
    { ...common, version: 1, connection: { ...connection, modules } },
    { version: 2, org_name: 'acme', token: 't', connection_uri: connection.uri, target_modules: { Core: modules.core } },
  ];
  for (const raw of cases) {
    const { sdkConfig } = resolveServiceConfig(ServiceConfigSchema.parse(normalizeServiceConfig(raw)));
    assert.equal(sdkConfig.stdbCoreModule, modules.core);
    assert.equal(sdkConfig.stdbOrgModule, 'acme-org');
    assert.equal(sdkConfig.stdbTelemetryModule, '');
    assert.equal(sdkConfig.stdbMemoryModule, '');
    assert.equal(sdkConfig.stdbMultiplayerModule, '');
  }
  const enabled = resolveServiceConfig(
    ServiceConfigSchema.parse({
      ...base,
      connection: { ...connection, modules: { ...modules, telemetry: 'readings', multiplayer: 'chat', org: '' } },
    }),
  ).sdkConfig;
  assert.equal(enabled.stdbTelemetryModule, 'readings');
  assert.equal(enabled.stdbMultiplayerModule, 'chat');
  assert.equal(enabled.stdbOrgModule, '');
});

test('which databases a project has: its Active rows in the org module_deployment, its id from any row of its own', () => {
  // A module_deployment row as the generated org bindings give it.
  const row = (projectId: number, tag: string, status: string, databaseName: string) => ({
    projectId,
    moduleType: { tag },
    status: { tag: status },
    databaseName,
  });
  const rows = [
    row(7, 'Core', 'Active', 'acme-p-core'),
    row(7, 'Telemetry', 'Deploying', 'acme-p-telemetry'),
    row(7, 'Simulator', 'Active', 'acme-p-simulator'),
    row(8, 'Core', 'Failed', 'acme-q-core'),
    row(8, 'Connector', 'Active', 'acme-q-connector'),
  ];
  const org = { org: { db: { module_deployment: { iter: () => rows } } } } as unknown as SpacetimeConnections;
  assert.deepEqual(deployedOptionalModules(org, '7'), { simulator: 'acme-p-simulator' });
  assert.deepEqual(deployedOptionalModules(org, '9'), {});
  assert.equal(projectIdOfDatabase(org, 'acme-p-core'), '7');
  assert.equal(projectIdOfDatabase(org, 'acme-q-core'), '8'); // a row in any status
  assert.equal(projectIdOfDatabase(org, 'acme-r-core'), null);
  // No org connection: nothing is listed.
  assert.equal(projectIdOfDatabase({} as SpacetimeConnections, 'acme-p-core'), null);
  assert.deepEqual(deployedOptionalModules({} as SpacetimeConnections, '7'), {});
});

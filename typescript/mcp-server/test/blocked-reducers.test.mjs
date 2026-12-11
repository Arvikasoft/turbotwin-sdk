/**
 * The MCP server lets an org admin's agent deploy the modules of a project it
 * made, and keeps every other block of the SDK default.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { DEFAULT_BLOCKED_REDUCERS, ReducerRegistry } from '@turbotwin/sdk';

const { MCP_BLOCKED_REDUCERS } = await import('../src/tools/reducer-tools.ts');

test('only DeployProjectWithOptions leaves the SDK block list', () => {
  assert.deepEqual(
    [...DEFAULT_BLOCKED_REDUCERS].filter((name) => !MCP_BLOCKED_REDUCERS.has(name)),
    ['DeployProjectWithOptions'],
  );
  const reg = new ReducerRegistry({ blockedReducers: MCP_BLOCKED_REDUCERS });
  const deploy = reg.getDetails('deploy_project_with_options');
  assert.equal(deploy?.module, 'org');
  assert.deepEqual(deploy.params, ['projectId', 'deployCore', 'deployTelemetry', 'deploySimulator', 'deployConnector']);
  assert.equal(reg.getDetails('DeployProject'), null);
  assert.equal(new ReducerRegistry().getDetails('DeployProjectWithOptions'), null);
});

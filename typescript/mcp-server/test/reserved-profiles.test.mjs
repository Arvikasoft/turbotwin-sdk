/**
 * A login profile one of this server's own tools keeps for itself (query_logs reads with a stored
 * login of the admin org) is reported by get_connection_status, so the target selector can leave it
 * out: it is a credential for that tool, not a place to work. None by default (a plugin install).
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { tempHome } from './temp-home.mjs';

tempHome('tt-reserved-');
for (const k of ['TT_PROFILE', 'STDB_TOKEN', 'TT_LOGS_PROFILE', 'TT_LOGS_TOOL']) delete process.env[k];
const { createConnectionTools } = await import('../src/tools/connection-tools.ts');
const { logsProfile } = await import('../src/tools/log-tools.ts');

const cm = { getStatus: () => ({}), getModuleNames: () => ({}), isFullyConnected: () => true };
const status = async (extra) => {
  const tool = createConnectionTools({ connectionManager: cm, connections: {}, config: { stdbToken: '' }, ...extra }).find(
    (t) => t.name === 'get_connection_status',
  );
  return JSON.parse((await tool.handler({})).content[0].text);
};

test('get_connection_status names the login profiles this server keeps for its own tools; none by default', async () => {
  assert.deepEqual((await status({})).reservedProfiles, []);
  assert.deepEqual((await status({ reservedProfiles: ['admin'] })).reservedProfiles, ['admin']);
});

test('query_logs keeps the login profile TT_LOGS_PROFILE, admin by default', () => {
  assert.equal(logsProfile(), 'admin');
  process.env.TT_LOGS_PROFILE = 'ops';
  try {
    assert.equal(logsProfile(), 'ops');
  } finally {
    delete process.env.TT_LOGS_PROFILE;
  }
});

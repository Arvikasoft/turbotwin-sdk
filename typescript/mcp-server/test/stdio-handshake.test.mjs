/**
 * The real server, started over stdio with no login, answers initialize +
 * tools/list with every connection tool. Offline: scripts/handshake.mjs gives
 * it a throwaway HOME. On MCP SDK 1.31 a plain JSON-schema inputSchema made
 * server.tool() throw, so the process died before the handshake.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { fileURLToPath } from 'node:url';
import { handshake, CONNECTION_TOOLS } from '../scripts/handshake.mjs';

const { READ_ONLY_TOOLS } = await import('../src/tools/index.ts');

const MCP = fileURLToPath(new URL('..', import.meta.url));

test('the server starts over stdio and lists the connection tools', async () => {
  const { tools, statusText, instructions, guides } = await handshake(process.execPath, ['--import', 'tsx', 'src/index.ts'], MCP);
  for (const name of CONNECTION_TOOLS) {
    const tool = tools.find((t) => t.name === name);
    assert.ok(tool, `${name} is missing from tools/list`);
    assert.deepEqual(Object.keys(tool.inputSchema.properties ?? {}), [], `${name} takes no arguments`);
  }
  // The source checkout loads operator-tools.ts (the bundle cannot: scripts/handshake.mjs checks that side).
  assert.ok(
    tools.some((t) => t.name === 'list_available_orgs'),
    'list_available_orgs is missing from the source run',
  );

  // Not a Claude Code session (setup-home.mjs), so the login hint is the CLI alone: an agent repeats the first command it reads.
  assert.match(
    JSON.parse(statusText).auth,
    /^TurboTwin has no login yet\. Ask the user to run: in mcp-server\/ of a TurboTwin checkout: npx tsx src\/login\.ts --url /,
  );
  assert.doesNotMatch(statusText, /\/tt-login/);

  // Claude Code cuts the instructions at 2048 characters, and they send an agent with no skills to read_guide
  // (handshake() reads each guide).
  assert.ok(instructions.length <= 2048, `the instructions are ${instructions.length} characters`);
  assert.match(instructions, /read_guide/);
  assert.ok(instructions.includes('https://www.turbotwin.cloud/docs/'));
  assert.ok(guides.includes('build-app') && guides.includes('telemetry-patterns'), `guides: ${guides}`);

  // A client decides "run or ask" from readOnlyHint (Codex runs a hinted tool unasked), so each tool states it.
  for (const t of tools) assert.equal(typeof t.annotations?.readOnlyHint, 'boolean', `${t.name} states no readOnlyHint`);
  const hinted = tools.filter((t) => t.annotations.readOnlyHint).map((t) => t.name);
  // query_logs loads only with TT_LOGS_TOOL=1. Every other name of the set is a tool: no typo, no removed tool.
  assert.deepEqual(hinted.toSorted(), [...READ_ONLY_TOOLS].filter((n) => n !== 'query_logs').toSorted());
  for (const write of ['call_reducer', 'update_twin_property', 'switch_org', 'switch_login_profile', 'download_asset', 'fly_to_twin', 'agent_memory']) {
    assert.ok(!READ_ONLY_TOOLS.has(write), `${write} changes something: it must ask`);
  }
});

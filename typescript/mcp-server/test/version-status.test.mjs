/**
 * The MCP reports which build it is and whether it is stale: `--version`, and
 * get_connection_status's version / update / actions (read by /tt-status).
 *
 * The installed-plugin branch runs a copy of src/plugin-health.ts inside a fake
 * plugin layout (<root>/server next to <root>/.claude-plugin), against a temp
 * CLAUDE_CONFIG_DIR holding a fake known_marketplaces.json and marketplace clone.
 * Never touches the real ~/.claude or ~/.turbotwin.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { copyFileSync, mkdirSync, mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { pathToFileURL } from 'node:url';
import { useHome } from './temp-home.mjs';

const TMP = mkdtempSync(join(tmpdir(), 'tt-version-'));
useHome(join(TMP, 'home'));
process.env.TT_MCP_VERSION = '0.3.0';
process.env.TT_MCP_COMMIT = 'abcdef1234';
delete process.env.DISABLE_AUTOUPDATER;
delete process.env.FORCE_AUTOUPDATE_PLUGINS;
mkdirSync(process.env.HOME);

const SRC = new URL('../src/', import.meta.url);
const writeJson = (path, value) => {
  mkdirSync(join(path, '..'), { recursive: true });
  writeFileSync(path, JSON.stringify(value));
};
const daysAgo = (n) => new Date(Date.now() - n * 86_400_000).toISOString();

// Fake installed plugin: server/plugin-health.ts beside .claude-plugin/plugin.json.
const PLUGIN = join(TMP, 'plugin');
writeJson(join(PLUGIN, '.claude-plugin', 'plugin.json'), { name: 'turbotwin', version: '0.3.0' });
mkdirSync(join(PLUGIN, 'server'));
copyFileSync(new URL('plugin-health.ts', SRC), join(PLUGIN, 'server', 'plugin-health.ts'));
const { versionStatus } = await import(pathToFileURL(join(PLUGIN, 'server', 'plugin-health.ts')).href);

const CFG = join(TMP, 'claude');
process.env.CLAUDE_CONFIG_DIR = CFG;
/** Marketplace entry + a clone whose plugin.json says `latest`. */
function marketplace({ autoUpdate, lastUpdated, latest, installLocation = true }) {
  rmSync(CFG, { recursive: true, force: true });
  const clone = installLocation ? join(TMP, 'clone') : join(CFG, 'plugins', 'marketplaces', 'turbotwin');
  rmSync(join(TMP, 'clone'), { recursive: true, force: true });
  writeJson(join(clone, 'claude-plugin', '.claude-plugin', 'plugin.json'), { name: 'turbotwin', version: latest });
  writeJson(join(CFG, 'plugins', 'known_marketplaces.json'), {
    other: { autoUpdate: false },
    turbotwin: { lastUpdated, autoUpdate, ...(installLocation && { installLocation: clone }) },
  });
}

test('--version prints the stamped version and exits 0 before any network', () => {
  // A preload that makes any fetch or socket throw: --version must not reach one.
  const noNet =
    'data:text/javascript,globalThis.fetch=()=>{throw new Error("network")};' +
    'import net from "node:net";net.Socket.prototype.connect=()=>{throw new Error("network")};';
  const out = execFileSync(process.execPath, ['--import', 'tsx', '--import', noNet, new URL('index.ts', SRC).pathname, '--version'], {
    env: { ...process.env, TT_MCP_VERSION: '9.8.7', TT_MCP_COMMIT: '0123456789', STDB_TOKEN: '' },
    encoding: 'utf8',
    timeout: 60_000,
  });
  assert.equal(out, '@turbotwin/mcp-server 9.8.7 (0123456789)\n');
});

test('a current plugin with auto-update on needs no action', () => {
  marketplace({ autoUpdate: true, lastUpdated: daysAgo(1), latest: '0.3.0' });
  const s = versionStatus([]);
  assert.equal(s.version, '0.3.0');
  assert.equal(s.commit, 'abcdef1234');
  assert.deepEqual(s.update, { autoUpdate: true, catalogUpdated: s.update.catalogUpdated, latest: '0.3.0' });
  assert.deepEqual(s.actions, []);
});

test('each stale condition gives its one action', () => {
  marketplace({ autoUpdate: false, lastUpdated: daysAgo(30), latest: '0.10.0' });
  const [off, refresh, newer, drift] = versionStatus(['core', 'telemetry']).actions;
  assert.equal(off, 'Plugin auto-update is off: /plugin > Marketplaces > turbotwin > Enable auto-update.');
  assert.match(refresh, /^The turbotwin marketplace was last refreshed 30 days ago: run `claude plugin marketplace update turbotwin`/);
  assert.equal(newer, 'TurboTwin plugin 0.10.0 is available (running 0.3.0): run `claude plugin update turbotwin@turbotwin`, then /reload-plugins.');
  assert.equal(
    drift,
    'This TurboTwin plugin (0.3.0) does not match the core, telemetry database(s) on this instance: the update to 0.10.0 above should fix it.',
  );
});

test('drift on the newest plugin says a release is needed, not "update"', () => {
  marketplace({ autoUpdate: true, lastUpdated: daysAgo(1), latest: '0.3.0' });
  const [drift, ...rest] = versionStatus(['org']).actions;
  assert.deepEqual(rest, []);
  assert.match(drift, /^This TurboTwin plugin \(0\.3\.0\) does not match the org database\(s\) on this instance and is the newest release: /);
  assert.match(drift, /a new plugin release is needed and there is nothing to do locally/);
  assert.doesNotMatch(drift, /claude plugin update/);
});

test('drift with a stale catalog says refresh first, never "newest release"', () => {
  marketplace({ autoUpdate: true, lastUpdated: daysAgo(30), latest: '0.3.0' });
  const [refresh, drift] = versionStatus(['org']).actions;
  assert.match(refresh, /^The turbotwin marketplace was last refreshed 30 days ago/);
  assert.match(
    drift,
    /: refresh the marketplace \(above\)\. If a newer release appears, run `claude plugin update turbotwin@turbotwin`, then \/reload-plugins\.$/,
  );
  assert.doesNotMatch(drift, /newest release|nothing to do locally/);
});

test('DISABLE_AUTOUPDATER turns auto-update off unless FORCE_AUTOUPDATE_PLUGINS', ({ onTestFinished }) => {
  marketplace({ autoUpdate: true, lastUpdated: daysAgo(1), latest: '0.2.9', installLocation: false });
  onTestFinished(() => {
    delete process.env.DISABLE_AUTOUPDATER;
    delete process.env.FORCE_AUTOUPDATE_PLUGINS;
  });
  process.env.DISABLE_AUTOUPDATER = '1';
  assert.equal(versionStatus([]).update.autoUpdate, false);
  process.env.FORCE_AUTOUPDATE_PLUGINS = '1';
  const s = versionStatus([]);
  assert.equal(s.update.autoUpdate, true);
  assert.equal(s.update.latest, '0.2.9', 'default clone path under <config>/plugins/marketplaces');
  assert.deepEqual(s.actions, [], 'an older latest is not an update');
});

test('missing or unreadable marketplace files give update: null', () => {
  rmSync(CFG, { recursive: true, force: true });
  assert.equal(versionStatus([]).update, null);
  marketplace({ autoUpdate: true, lastUpdated: daysAgo(1), latest: '0.3.0' });
  rmSync(join(TMP, 'clone'), { recursive: true, force: true });
  const s = versionStatus(['core']);
  assert.equal(s.update, null);
  assert.equal(s.actions.length, 1, 'drift still reported');
  assert.match(s.actions[0], /its update state cannot be read: run `claude plugin update turbotwin@turbotwin`/);
  assert.doesNotMatch(s.actions[0], /nothing to do locally/);
});

test('get_connection_status from a source run: version, server, drift, no update block', async () => {
  const { createConnectionTools } = await import(new URL('tools/connection-tools.ts', SRC).href);
  const ctx = {
    serverUri: 'https://instance.example',
    platformDb: 'example-platform',
    profile: 'default',
    connections: {},
    connectionManager: {
      getStatus: () => ({
        core: { isConnected: true, reconnectAttempts: 0, currentBackoffMs: 1000, schemaDrift: { missingOnServer: ['twin'], differs: [] } },
        org: { isConnected: true, reconnectAttempts: 0, currentBackoffMs: 1000 },
      }),
      getModuleNames: () => ({ core: 'o-p-core', org: 'o-org' }),
      isFullyConnected: () => true,
    },
  };
  const tool = createConnectionTools(ctx).find((t) => t.name === 'get_connection_status');
  const out = JSON.parse((await tool.handler({})).content[0].text);
  assert.equal(out.version, '0.3.0');
  assert.equal(out.commit, 'abcdef1234');
  assert.equal(out.server, 'https://instance.example');
  assert.equal(out.platformDb, 'example-platform');
  assert.ok(!('update' in out), 'no update block outside an installed plugin');
  assert.deepEqual(out.modules.core.schemaDrift, { missingOnServer: ['twin'], differs: [] });
  assert.ok(!('schemaDrift' in out.modules.org));
  assert.equal(out.actions.length, 1);
  assert.equal(
    out.actions[0],
    'This source checkout (abcdef1234) has bindings that differ from the core database(s) on this instance: update it to origin/main, then reconnect the MCP (/mcp).',
  );
});

/**
 * Which build this MCP is, and whether it is stale (get_connection_status → /tt-status).
 *
 * VERSION/COMMIT: the bundle replaces these two process.env expressions at build
 * time (esbuild define); start.sh sets them for source runs. Keep them verbatim.
 */
import { existsSync, readFileSync } from 'node:fs';
import { homedir } from 'node:os';
import { join } from 'node:path';

export const VERSION = process.env.TT_MCP_VERSION ?? 'dev';
export const COMMIT = process.env.TT_MCP_COMMIT ?? '';

const UPDATE_CMD = '`claude plugin update turbotwin@turbotwin`, then /reload-plugins';

export interface PluginUpdate {
  autoUpdate: boolean;
  catalogUpdated: string;
  latest: string;
}

/** Installed plugin (the bundle's server/ sits next to .claude-plugin/) → its update state, null if unreadable.
 *  Source runs → undefined. Reads installLocation, lastUpdated and autoUpdate of the turbotwin entry in Claude Code's
 *  known_marketplaces.json; any other shape reads as null. */
function pluginUpdate(): PluginUpdate | null | undefined {
  if (!existsSync(new URL('../.claude-plugin/plugin.json', import.meta.url))) return undefined;
  try {
    const pluginsDir = join(process.env.CLAUDE_CONFIG_DIR || join(homedir(), '.claude'), 'plugins');
    const entry = JSON.parse(readFileSync(join(pluginsDir, 'known_marketplaces.json'), 'utf8')).turbotwin;
    const clone = entry.installLocation || join(pluginsDir, 'marketplaces', 'turbotwin');
    const latest = JSON.parse(readFileSync(join(clone, 'claude-plugin', '.claude-plugin', 'plugin.json'), 'utf8')).version;
    if (typeof entry.lastUpdated !== 'string' || typeof latest !== 'string') return null;
    return {
      autoUpdate: entry.autoUpdate === true && (!process.env.DISABLE_AUTOUPDATER || !!process.env.FORCE_AUTOUPDATE_PLUGINS),
      catalogUpdated: entry.lastUpdated,
      latest,
    };
  } catch {
    return null;
  }
}

/** a > b for x.y.z versions; false when either is not one (e.g. 'dev'). */
function newer(a: string, b: string): boolean {
  const parse = (v: string) => /^(\d+)\.(\d+)\.(\d+)/.exec(v)?.slice(1).map(Number);
  const x = parse(a),
    y = parse(b);
  if (!x || !y) return false;
  const i = x.findIndex((n, k) => n !== y[k]);
  return i >= 0 && x[i] > y[i];
}

/** version fields + one-sentence fixes for get_connection_status. `drifted` = modules whose live schema differs. */
export function versionStatus(drifted: string[]): { version: string; commit: string | null; update?: PluginUpdate | null; actions: string[] } {
  const update = pluginUpdate();
  const actions: string[] = [];
  const days = update ? Math.floor((Date.now() - Date.parse(update.catalogUpdated)) / 86_400_000) : 0;
  if (update) {
    if (!update.autoUpdate) actions.push('Plugin auto-update is off: /plugin > Marketplaces > turbotwin > Enable auto-update.');
    if (days > 7) {
      actions.push(
        `The turbotwin marketplace was last refreshed ${days} days ago: run \`claude plugin marketplace update turbotwin\` (if that fails, check your GitHub credentials).`,
      );
    }
    if (newer(update.latest, VERSION)) actions.push(`TurboTwin plugin ${update.latest} is available (running ${VERSION}): run ${UPDATE_CMD}.`);
  }
  if (drifted.length) {
    // Modules publish on every merge, the plugin only on a release: a drifted, current
    // plugin almost always means the instance is newer, not older.
    const dbs = `the ${drifted.join(', ')} database(s) on this instance`;
    if (update === undefined) {
      actions.push(
        `This source checkout (${COMMIT || 'unknown commit'}) has bindings that differ from ${dbs}: update it to origin/main, then reconnect the MCP (/mcp).`,
      );
    } else if (update && newer(update.latest, VERSION)) {
      actions.push(`This TurboTwin plugin (${VERSION}) does not match ${dbs}: the update to ${update.latest} above should fix it.`);
    } else if (update && days > 7) {
      // A stale catalog cannot tell that this is the newest release.
      actions.push(`This TurboTwin plugin (${VERSION}) does not match ${dbs}: refresh the marketplace (above). If a newer release appears, run ${UPDATE_CMD}.`);
    } else {
      const admin = 'If your platform admin holds module updates, the instance can be older instead: ask them to apply the pending update.';
      actions.push(
        update
          ? `This TurboTwin plugin (${VERSION}) does not match ${dbs} and is the newest release: the modules on your instance changed after this release, so a new plugin release is needed and there is nothing to do locally. ${admin}`
          : `This TurboTwin plugin (${VERSION}) does not match ${dbs}, and its update state cannot be read: run ${UPDATE_CMD}. If it still differs, a new plugin release is needed. ${admin}`,
      );
    }
  }
  return { version: VERSION, commit: COMMIT || null, ...(update !== undefined && { update }), actions };
}

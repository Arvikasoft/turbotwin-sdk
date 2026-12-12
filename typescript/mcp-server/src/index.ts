#!/usr/bin/env node
/**
 * TurboTwin MCP Server
 *
 * Gives Claude Code full access to TurboTwin's Spacetime databases via its meta-tools.
 * Connects to the org's modules (org, memory, multiplayer, asset), the selected
 * project's core, and the telemetry, simulator and connector the project has
 * deployed (optionally launcher, by env). Exposes reducer registry,
 * table registry, temporal queries, multiplayer presence, memory, chat, and more.
 *
 * Auth: STDB_TOKEN env var, else one login profile from ~/.turbotwin/profiles.json
 *       (written by `tt-login`): TT_PROFILE, else its Claude session's profile,
 *       else the active profile at start (at first connect when none is saved
 *       yet). The server stays bound to
 *       that profile (switch_login_profile moves it), records it for its Claude
 *       session's scripts (~/.turbotwin/sessions/, read by tt-token), refreshes
 *       it under the shared lock, and follows its token updates from any
 *       process. It never opens a browser: without a login, tools answer "Ask
 *       the user to run: /tt-login <profile>".
 *
 * Startup: the stdio handshake completes first with an empty connection
 *          manager; session.ts sync() then resolves the token and connects, on
 *          the same serialized chain the profiles.json watcher and switch_org use.
 *
 * Org Discovery: If JWT contains org_id, auto-resolves org name and module names.
 *                With STDB_TOKEN, STDB_ORG (+ STDB_PROJECT) names them instead.
 *                Env var overrides (STDB_CORE_MODULE etc.) take precedence when set.
 *
 * Usage:
 *   tt-login                              # device-code login (one per profile)
 *   tt-login <profile> --url <instance>   # another platform account
 *   npx tsx mcp-server/src/index.ts       # uses the saved login profile
 *
 *   # Or with a service token (the Admin > Services .env block), or explicit module names:
 *   STDB_TOKEN=<token> STDB_URI=wss://... STDB_ORG=<org> STDB_PROJECT=<project> npx tsx mcp-server/src/index.ts
 *   STDB_TOKEN=<token> STDB_URI=wss://... STDB_CORE_MODULE=... npx tsx mcp-server/src/index.ts
 *
 * Environment comes only from the MCP config (.mcp.json, start.sh): never a
 * project .env, whose STDB_TOKEN/STDB_URI would swap this server's identity.
 */

import { watchFile } from 'node:fs';
import { ConnectionManager, ReducerRegistry, TableRegistry, mintViaOrg, onDemandTables, orgModuleNames, type SdkConfig } from '@turbotwin/sdk';
import { McpServer } from '@modelcontextprotocol/sdk/server/mcp.js';
import { StdioServerTransport } from '@modelcontextprotocol/sdk/server/stdio.js';
import { MappingSpecSchema } from '@turbotwin/import-core';
import { z } from 'zod';
import { createAllTools, READ_ONLY_TOOLS, type McpToolDef, type ToolContext } from './tools/index.js';
import { boundCalls, runTool } from './tools/types.js';
import { mcpSdkConfig } from './tools/connection-tools.js';
import { MCP_BLOCKED_REDUCERS } from './tools/reducer-tools.js';
import {
  profilesPath,
  keepWarm,
  drainLocks,
  decodeJwtOrgId,
  resolveOrgInfo,
  loadCredentials,
  wsToHttpUri,
  resolveEndpoint,
  stopProactiveTokenRefresh,
  profileName,
  readStore,
  PLATFORM_DB,
  ttLogin,
} from './auth.js';
import { createSession } from './session.js';
import type { OrgInfo } from './org-resolver.js';
import { joinMultiplayer, leaveMultiplayer, getPresenceId, subscribeToPresenceChanges } from './multiplayer.js';
import { VERSION, COMMIT } from './plugin-health.js';

if (process.argv.includes('--version')) {
  process.stdout.write(`@turbotwin/mcp-server ${VERSION}${COMMIT ? ` (${COMMIT})` : ''}\n`);
  process.exit(0);
}

// The domain briefing of each MCP client, whatever the agent: it names tools, and a Claude Code plugin command or
// skill only as an extra (Claude Code truncates at 2048 chars).
const INSTRUCTIONS = `TurboTwin is a digital-twin platform on the Spacetime database. These tools read and change one org's twins, telemetry and models.

Databases: core (twins, models, relationships; every project), telemetry, simulator and connector (when the project has them deployed); org-wide: org (projects, members), multiplayer (presence, chat, sessions), asset (3D models, files), memory (agent memory); bugReport (file a bug report or feedback).

Before any write, discover: search_reducers, then get_reducer_info, then call_reducer with object params {params:{...}}. Never guess reducer or table names.
Reads: list_tables, get_table_info, query_table, search_tables. History: query_temporal (AS OF, BETWEEN).
Guides: read_guide gives the how-to of a task: DTDL models, twins, telemetry and live data, history, import, 3D models, an app or script on the SDKs and its token. Read the guide before the first write of a task; with no topic it lists them.
Table names are snake_case. BigInt fields come back as strings.

Login: when a tool says TurboTwin needs a login for a saved profile, or switch_org says a fresh login with --org fixes it, you may start that login yourself, once: the tool's message gives the command, it runs in the background, you show the user the Sign-in URL and Code, and they confirm in the browser (Claude Code plugin: the tt-auth skill). A first login to an instance (--url <instance URL>, or a profile that is not saved) only for an instance the user named in this conversation; otherwise ask the user to run it. It is a WorkOS device code saved as a login profile. Never read ~/.turbotwin/*.json.
switch_org changes the org of this session's login profile without a browser (every session on that profile follows it only through switch_login_profile, a restarted one refuses until then); list_my_orgs lists the user's own orgs for switch_org; switch_login_profile moves the session to another saved profile; switch_project picks a project.
get_connection_status shows the version and update state (Claude Code plugin: /tt-status).`;

// ONE shared bug-report db, never a per-instance copy: platform accounts opt in
// to it (deployments/README.md § bug_report), and the webclient uses the same
// name. Set it empty to disable on instances that cannot reach it.
const BUG_REPORT_DB = process.env.STDB_BUG_REPORT_MODULE ?? 'turbotwin-bug-report';

// Redirect all console output to stderr so it doesn't interfere with MCP stdio protocol
console.log = (...args) => process.stderr.write(args.join(' ') + '\n');
console.warn = (...args) => process.stderr.write('[WARN] ' + args.join(' ') + '\n');
console.error = (...args) => process.stderr.write('[ERROR] ' + args.join(' ') + '\n');

// Async errors from the Spacetime SDK's WS message handlers (e.g. a decode
// failure on a table the generated bindings don't know yet) surface as
// unhandled rejections. Node kills the process on those by default — log and
// keep serving instead; the connection manager's reconnect logic recovers.
process.on('unhandledRejection', (reason) => {
  const detail = reason instanceof Error ? (reason.stack ?? reason.message) : String(reason);
  console.error(`Unhandled promise rejection (continuing): ${detail}`);
});

const sdkLogger = {
  info: (msg: string, data?: unknown) => console.log(`[SDK] ${msg}`, data ?? ''),
  warn: (msg: string, data?: unknown) => console.warn(`[SDK] ${msg}`, data ?? ''),
  error: (msg: string, data?: unknown) => console.error(`[SDK] ${msg}`, data ?? ''),
};

/**
 * Resolve SDK config from either env vars (explicit) or JWT org auto-discovery.
 * Env vars take precedence for backward compatibility.
 */
async function resolveSdkConfig(
  token: string,
  serverUri: string,
  platformDb: string = PLATFORM_DB,
  profile?: string,
): Promise<{ config: SdkConfig; orgInfo: OrgInfo | null; project?: string }> {
  let orgInfo: OrgInfo | null = null;

  // Check if all required env vars are set (explicit mode)
  const hasExplicitModules = process.env.STDB_CORE_MODULE && process.env.STDB_TELEMETRY_MODULE;

  if (hasExplicitModules) {
    // Explicit mode: use env vars (backward compatible). They name databases of the env's instance only.
    if (platformDb !== PLATFORM_DB) {
      throw new Error(
        `STDB_CORE_MODULE/STDB_TELEMETRY_MODULE name databases of ${PLATFORM_DB}, but login profile '${profile}' ` +
          `is for ${platformDb}. Unset them, or pin this server to a profile of that platform account (TT_PROFILE).`,
      );
    }
    const config: SdkConfig = {
      stdbUri: serverUri,
      stdbCoreModule: process.env.STDB_CORE_MODULE!,
      stdbTelemetryModule: process.env.STDB_TELEMETRY_MODULE!,
      stdbMemoryModule: process.env.STDB_MEMORY_MODULE ?? '',
      stdbMultiplayerModule: process.env.STDB_MULTIPLAYER_MODULE ?? '',
      stdbToken: token,
      ...(process.env.STDB_ORG_MODULE && { stdbOrgModule: process.env.STDB_ORG_MODULE }),
      ...(process.env.STDB_SIMULATOR_MODULE && { stdbSimulatorModule: process.env.STDB_SIMULATOR_MODULE }),
      ...(process.env.STDB_CONNECTOR_MODULE && { stdbConnectorModule: process.env.STDB_CONNECTOR_MODULE }),
      ...(process.env.STDB_LAUNCHER_MODULE && { stdbLauncherModule: process.env.STDB_LAUNCHER_MODULE }),
      stdbBugReportModule: BUG_REPORT_DB,
    };

    // Try to extract org info from JWT even in explicit mode
    // Only a login profile's own store: an STDB_TOKEN run must not borrow the org/project
    // name of whatever login is active on this machine.
    const orgId = decodeJwtOrgId(token);
    if (orgId && profile) {
      let creds: ReturnType<typeof loadCredentials> = null;
      try {
        creds = loadCredentials(profile);
      } catch {
        /* no store */
      }
      if (creds?.org_name) {
        orgInfo = { orgId, orgName: creds.org_name, projectName: creds.project_name };
      }
    }

    return { config, orgInfo };
  }

  // Auto-discovery mode. An STDB_TOKEN's STDB_ORG (the Admin > Services .env block: the org's
  // database prefix) names the org directly; otherwise the platform resolves the JWT's org_id.
  // A login profile's org is its token's, so STDB_ORG never overrides it.
  const orgId = decodeJwtOrgId(token) ?? '';
  const envOrg = profile ? undefined : process.env.STDB_ORG;
  let orgResult: { orgName: string; orgDbName: string } | null;
  if (envOrg) {
    orgResult = { orgName: envOrg, orgDbName: envOrg };
  } else if (!orgId) {
    throw new Error(
      `No org_id in JWT and no STDB_CORE_MODULE env var set. Either run: ${ttLogin('<profile> --org <org_id>')}, ` +
        'or set STDB_ORG and STDB_PROJECT (the Admin > Services .env block), or the module names: STDB_CORE_MODULE, STDB_TELEMETRY_MODULE, etc.',
    );
  } else {
    console.log(`JWT org_id: ${orgId}, resolving org info...`);
    let why = 'no answer';
    orgResult = await resolveOrgInfo(serverUri, token, orgId, platformDb, (reason) => {
      why = reason;
    });
    if (!orgResult) {
      throw new Error(
        `Could not resolve org info for org_id: ${orgId} (${why}). ` +
          (profile
            ? `Try the switch again; if it keeps failing, run ${ttLogin(profile)}.`
            : 'The platform answers this lookup only for a WorkOS login, so a service token cannot look up its org. ' +
              'Set STDB_ORG and STDB_PROJECT (the Admin > Services .env block).'),
      );
    }
  }

  console.log(`Org resolved: ${orgResult.orgName} (${orgResult.orgDbName})`);

  // Platform-admin org has no per-org databases (no -org/-mp/-agents); only
  // the instance's global modules exist (-platform/-launcher/-bug-report).
  // Detect via the registered orgDbName so we don't try to connect to
  // non-existent per-org modules.
  const instanceOnlyOrg = orgResult.orgDbName === platformDb;
  if (instanceOnlyOrg) {
    console.log('This org has no org or project databases: connecting to the instance modules only.');
    orgInfo = { orgId, orgName: orgResult.orgName, projectName: undefined };
    const config: SdkConfig = {
      stdbUri: serverUri,
      stdbCoreModule: '',
      stdbTelemetryModule: '',
      stdbMemoryModule: '',
      stdbMultiplayerModule: '',
      stdbToken: token,
      stdbBugReportModule: BUG_REPORT_DB,
    };
    return { config, orgInfo };
  }

  // Check for project name: env var, the login profile's last project, or auto-discover later.
  // An STDB_TOKEN (no profile) never reads the store: an empty STDB_PROJECT means org modules only,
  // not whatever project the machine's active login last used.
  let projectName = process.env.STDB_PROJECT;
  if (!projectName && profile) {
    try {
      projectName = loadCredentials(profile)?.project_name ?? undefined;
    } catch {
      /* no store */
    }
  }

  // The org's databases only. A project's databases open once the org database is
  // up (session.ts, openProject): its module_deployment rows list the ones the
  // project has, and a new project has core only. orgInfo names no project until
  // openProject has opened it, so a project that fails to open is not reported.
  // Without a project, the user calls list_projects / switch_project.
  orgInfo = { orgId, orgName: orgResult.orgName };
  console.log(projectName ? `Project: ${projectName}` : 'No project specified. Connect to org module first, use list_projects/switch_project.');
  const org = orgModuleNames(orgResult.orgName);
  const config: SdkConfig = {
    stdbUri: serverUri,
    stdbCoreModule: '',
    stdbTelemetryModule: '',
    stdbMemoryModule: org.memory,
    stdbMultiplayerModule: org.multiplayer,
    stdbToken: token,
    stdbOrgModule: org.org,
    stdbAssetModule: org.asset,
    stdbBugReportModule: BUG_REPORT_DB,
  };
  return { config, orgInfo, project: projectName };
}

const sleep = (ms: number) => new Promise<void>((r) => setTimeout(r, ms));

/** The profile this server starts on (profileName: TT_PROFILE, its Claude session's, the active one) when it is saved. */
function startProfile(): string | undefined {
  try {
    const name = profileName();
    return readStore().profiles[name] ? name : undefined;
  } catch {
    return undefined; // the session's servers disagree, or a corrupt store: follow the first login
  }
}

async function main() {
  // Nothing here does network I/O before the stdio handshake, and nothing
  // anywhere in the server opens a browser: without a login, tools answer with
  // the one-line /tt-login hint instead.
  const envToken = !!process.env.STDB_TOKEN;
  // A placeholder endpoint: nothing is dialed with it. sync() sets the bound profile's own.
  const { serverUri, platformDb } = resolveEndpoint(null);

  const sdkConfig = mcpSdkConfig(serverUri);
  const connectionManager = new ConnectionManager(sdkConfig, sdkLogger);
  const connections = await connectionManager.connect();

  const reducerRegistry = new ReducerRegistry({ blockedReducers: MCP_BLOCKED_REDUCERS });
  const tableRegistry = new TableRegistry(connections);
  console.log(`Reducer registry: ${reducerRegistry.count} reducers loaded`);

  const ctx: ToolContext = {
    connections: boundCalls(connections),
    connectionManager,
    reducerRegistry,
    tableRegistry,
    config: sdkConfig,
    presenceId: null,
    orgInfo: null,
    serverUri: wsToHttpUri(serverUri),
    platformDb,
    authError: 'TurboTwin is still connecting — retry in a few seconds.',
    // Frozen at start (the bound profile only moves by switch_login_profile): a server whose first connect fails
    // must not follow a profile another session activates later, and a restarted or resumed server starts on its
    // session's profile, not the active one. With no saved profile it follows the first login.
    profile: process.env.TT_PROFILE || (envToken ? undefined : startProfile()),
  };

  // Scoped-token lane for HTTP /sql + /schema: mint per-(db,
  // scope) tokens over the live org WS connection. Lazy through ctx so it
  // follows reconnects and org switches; fetchScoped falls back to stdbToken
  // when the mint fails or the server claims gate is still off.
  ctx.config.getScopedToken = mintViaOrg(() => ctx.connections.org);
  // The views tools name in `needs`. Read through ctx at each call, so a reconnect or an
  // org/project switch (a new connection object) re-subscribes on the new connection.
  ctx.onDemand = onDemandTables((module) => (ctx.connections as unknown as Record<string, unknown>)[module]);

  // Keep ctx.presenceId in sync with the live presence row. The watcher
  // installed by joinMultiplayer fires this whenever our presence row
  // appears, disappears, or its is_connected flag flips — so tools that
  // read ctx.presenceId always see the current state, even if the user
  // opened the webclient/UE *after* the MCP server started.
  subscribeToPresenceChanges((id) => {
    ctx.presenceId = id;
  });

  // One serialized connect chain (sync, switch_org, switch_login_profile), so a
  // watcher-triggered sync never interleaves with a tool that is moving the session.
  const session = createSession(ctx, {
    envToken,
    resolveSdkConfig,
    logger: sdkLogger,
    onConnected: () => {
      ctx.presenceId = getPresenceId();
      // (re)installs the presence watcher on the multiplayer db this session now uses
      void joinMultiplayer(ctx.connections, { projectId: ctx.orgInfo?.projectName, connectionManager: ctx.connectionManager })
        .then((id) => {
          if (id !== null) ctx.presenceId = id;
        })
        .catch((err) => console.warn('Could not join multiplayer:', err));
    },
  });
  ctx.serialize = session.serialize;
  ctx.resync = session.resync;

  // Create MCP server
  const server = new McpServer({ name: 'turbotwin', version: COMMIT ? `${VERSION}+${COMMIT}` : VERSION }, { instructions: INSTRUCTIONS });

  // Tools wait (bounded) for a running sync — re-syncing first when the token is
  // gone or stale — then answer with the auth reason instead of failing
  // obscurely when there is no live token.
  // list_my_orgs, find_my_viewers (and query_logs, below): per-profile tokens, so they answer while this session's own login is broken.
  // read_guide reads files of this package: it needs no login at all.
  const UNGATED = new Set(['get_connection_status', 'switch_login_profile', 'list_my_orgs', 'find_my_viewers', 'read_guide']);
  const tools = createAllTools(ctx);
  // Internal only: the bundle has neither operator-tools.js nor log-tools.js, and
  // scripts/bundle.mjs defines TT_MCP_BUNDLE as '1', so both branches drop out of it.
  if (process.env.TT_MCP_BUNDLE !== '1') {
    const operatorTools = './tools/operator-tools.js';
    try {
      const ops = (await import(operatorTools)) as typeof import('./tools/operator-tools.js');
      tools.push(...ops.createOperatorTools(ctx));
      ctx.orgIdByName = (orgName) => ops.orgIdByName(ctx, orgName);
    } catch (e) {
      if ((e as NodeJS.ErrnoException).code !== 'ERR_MODULE_NOT_FOUND') console.error(`operator tools not loaded: ${(e as Error).message}`);
    }
  }
  if (process.env.TT_MCP_BUNDLE !== '1' && process.env.TT_LOGS_TOOL === '1') {
    UNGATED.add('query_logs');
    // Internal only: log-tools.ts is not published, and a specifier that is not a string literal keeps it out of the bundle.
    const logTools = './tools/log-tools.js';
    try {
      const logs = (await import(logTools)) as { createLogTools: () => McpToolDef[]; logsProfile: () => string };
      tools.push(...logs.createLogTools());
      // Its stored admin-org login is the tool's own: the target selector does not offer it.
      ctx.reservedProfiles = [logs.logsProfile()];
    } catch (e) {
      console.error(`TT_LOGS_TOOL=1 but query_logs is not available: ${(e as Error).message}`);
    }
  }
  for (const toolDef of tools) {
    // MCP SDK accepts zod shapes (via .shape) or plain objects
    const schema = toolDef.inputSchema?.shape ?? toolDef.inputSchema ?? {};
    // Stated for each tool, so a client never has to guess: only READ_ONLY_TOOLS run unasked.
    const annotations = { readOnlyHint: READ_ONLY_TOOLS.has(toolDef.name) };
    server.tool(toolDef.name, toolDef.description, schema, annotations, async (args: Record<string, unknown>) => {
      try {
        if (!UNGATED.has(toolDef.name)) {
          const blocked = await session.beforeTool();
          if (blocked) return { content: [{ type: 'text' as const, text: blocked }], isError: true };
        }
        return await runTool(ctx, toolDef, args);
      } catch (error) {
        return {
          content: [{ type: 'text' as const, text: JSON.stringify({ error: String(error) }) }],
          isError: true,
        };
      }
    });
  }

  console.log(`Registered ${tools.length} MCP tools`);

  // The MappingSpec v1 JSON Schema — lets any MCP client author import
  // mappings for the import_* tools.
  server.resource(
    'mapping-spec-v1',
    'turbotwin://schemas/mapping-spec-v1',
    { description: 'JSON Schema of the MappingSpec v1 accepted by import_validate/import_apply', mimeType: 'application/json' },
    async (uri) => ({
      contents: [
        {
          uri: uri.href,
          mimeType: 'application/json',
          text: JSON.stringify(z.toJSONSchema(MappingSpecSchema, { io: 'input' }), null, 2),
        },
      ],
    }),
  );

  await server.connect(new StdioServerTransport());
  console.log('MCP server running on stdio');

  void ctx.resync();

  // STDB_TOKEN (Dockerized agents, service tokens) has no profile store: no
  // watcher, no refresh loop, no keep-warm.
  if (!envToken) {
    // watchFile polls by path: it survives the atomic rename and works before the file exists.
    let t: ReturnType<typeof setTimeout> | undefined;
    watchFile(profilesPath(), { interval: 1000 }, () => {
      clearTimeout(t);
      t = setTimeout(() => void ctx.resync!(), 500);
    });
    // keeps the active profile (the credentials.json mirror) fresh, and idle profiles alive
    setInterval(() => void keepWarm(sdkLogger), 60_000).unref();
  }

  // Handle shutdown — leave multiplayer cleanly
  let stopping = false;
  const shutdown = async () => {
    if (stopping) return;
    stopping = true;
    stopProactiveTokenRefresh();
    // a refresh WorkOS already rotated must reach profiles.json first (SDK close: stdin EOF → 2 s → SIGTERM → 2 s → SIGKILL)
    await Promise.race([drainLocks(), sleep(3000)]);
    try {
      await leaveMultiplayer(ctx.connections);
    } catch {
      /* best effort */
    }
    ctx.connectionManager.disconnect();
    process.exit(0);
  };
  process.on('SIGINT', () => void shutdown());
  process.on('SIGTERM', () => void shutdown());
  process.stdin.on('end', () => void shutdown());
}

main().catch((error) => {
  console.error('Fatal error:', error);
  process.exit(1);
});

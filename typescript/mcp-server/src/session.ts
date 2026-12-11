/**
 * How the MCP session follows its login profile. sync() is the only code that
 * connects the session or moves it to another profile, org or instance. It runs
 * on one serialized chain with switch_org and the profiles.json watcher.
 *
 * A move is atomic. Everything that can fail (token, instance, org lookup) is
 * resolved before the session is touched, so a failed switch leaves it exactly
 * where it was; a failure while re-dialing disconnects everything. One
 * profile's token never reaches another profile's databases.
 */

import { resetScopedTokenCache, type ModuleKey, type SdkConfig, type SdkLogger } from '@turbotwin/sdk';
import type { OrgInfo, ToolContext } from './tools/types.js';
import { boundCalls } from './tools/types.js';
import { openProject } from './tools/connection-tools.js';
import {
  decodeJwtClaims,
  decodeJwtExp,
  decodeJwtOrgId,
  ensureMigrated,
  loadCredentials,
  loginHint,
  profileName,
  refreshProfile,
  resolveEndpoint,
  resolveToken,
  sessionOrg,
  startProactiveTokenRefresh,
  stopProactiveTokenRefresh,
  writeSessionBinding,
  wsToHttpUri,
} from './auth.js';

export interface SessionDeps {
  /** STDB_TOKEN mode: no profile store, nothing to switch. */
  envToken: boolean;
  /**
   * `project`: a project to open after the config's databases (openProject): the org database lists which of its
   * databases exist. `orgInfo` then names no project: openProject sets it once the project is open.
   */
  resolveSdkConfig(
    token: string,
    serverUri: string,
    platformDb: string,
    profile?: string,
  ): Promise<{ config: SdkConfig; orgInfo: OrgInfo | null; project?: string }>;
  /** Called once the session is dialed to a new set of databases (first connect or a move). */
  onConnected(): void;
  logger: SdkLogger;
}

const sleep = (ms: number) =>
  new Promise<void>((r) => {
    setTimeout(r, ms).unref?.();
  });

/** The databases a config names (empty ones left out). */
function databases(c: SdkConfig): Partial<Record<ModuleKey, string>> {
  const all: Partial<Record<ModuleKey, string | undefined>> = {
    core: c.stdbCoreModule,
    telemetry: c.stdbTelemetryModule,
    memory: c.stdbMemoryModule,
    multiplayer: c.stdbMultiplayerModule,
    org: c.stdbOrgModule,
    asset: c.stdbAssetModule,
    simulator: c.stdbSimulatorModule,
    connector: c.stdbConnectorModule,
    launcher: c.stdbLauncherModule,
    bugReport: c.stdbBugReportModule,
  };
  return Object.fromEntries(Object.entries(all).filter(([, db]) => db));
}

export function createSession(ctx: ToolContext, deps: SessionDeps) {
  let chain: Promise<unknown> = Promise.resolve();
  const serialize = <T>(fn: () => Promise<T>): Promise<T> => {
    const run = chain.then(fn, fn);
    chain = run.catch(() => {});
    return run;
  };
  const resync = (profile?: string): Promise<string | undefined> => serialize(() => sync(profile));

  /** Bind this session to a profile: the MCP's own connection, and the scripts its Claude session runs (tt-token). */
  const bind = (name: string, org?: string | null): void => {
    ctx.profile = name;
    try {
      writeSessionBinding(name, org);
    } catch (e) {
      deps.logger.warn(`Session binding not written (scripts of this session get no profile from it): ${(e as Error).message}`);
    }
  };
  if (!deps.envToken && ctx.profile) bind(ctx.profile); // the profile it starts on, before the first connect

  // What the live connection belongs to: profile + client/instance/user. Another session's /tt-login never changes it.
  let bound: { profile: string; key: string } | undefined;
  let retry: ReturnType<typeof setTimeout> | undefined;
  let failures = 0;
  const retryLater = (): void => {
    clearTimeout(retry); // one timer, never a stack of them
    retry = setTimeout(() => void resync(), [30, 60, 120, 300][Math.min(failures++, 3)] * 1000);
    retry.unref?.();
  };
  const cm = () => ctx.connectionManager;
  const setConnections = (): void => {
    const conns = cm().getConnections();
    if (conns) {
      ctx.connections = boundCalls(conns);
      ctx.tableRegistry.setConnections(conns);
    }
  };
  // The scoped /sql tokens minted over those sockets go with them: the SDK caches them per db, not per login.
  const tearDownAll = () =>
    cm()
      .switchModules(Object.fromEntries(Object.keys(cm().getModuleNames()).map((m) => [m, ''])))
      .finally(resetScopedTokenCache);

  /**
   * Bring the session in line with its login profile. `target` (switch_login_profile) is an explicit (re-)bind:
   * it adopts the profile's current org and instance, and a failure before anything moved leaves the session as
   * it was and only returns the reason. Background syncs report failures on ctx.authError. Returns the failure.
   */
  async function sync(target?: string): Promise<string | undefined> {
    const explicit = target !== undefined;
    const name = deps.envToken ? 'STDB_TOKEN' : (target ?? ctx.profile ?? profileName());
    const connected = !!ctx.config.stdbToken;
    const mc = cm().getConfig();
    let tornDown = false;
    const fail = (msg: string, retryable: boolean): string => {
      if (!explicit || tornDown) {
        ctx.authError = msg;
        if (retryable) retryLater();
      }
      return msg;
    };
    try {
      if (!deps.envToken) await ensureMigrated();
      // A move (first connect, another profile, an explicit re-bind) first refreshes a token in its last 150 s
      // (refreshProfile is a no-op above that). Only the bound profile gets the proactive refresh, so another
      // profile's cached token can be in its last minute, and the platform already refused one such token's
      // org lookup while this side still counted it valid.
      const isMove = explicit || !connected || bound?.profile !== name;
      if (isMove && !deps.envToken) await refreshProfile(name).catch(() => undefined);
      const r = await resolveToken(name);
      if (r.token === null) {
        return r.terminal ? fail(loginHint(name, r.reason), false) : fail(`TurboTwin cannot reach WorkOS right now (${r.reason}); it retries by itself.`, true);
      }
      const creds = r.source === 'env' ? null : loadCredentials(name);
      const ep = resolveEndpoint(creds);
      if (!ep.serverUri) return fail("STDB_TOKEN needs STDB_URI (your instance's server, wss://...)", false); // never dial a guess
      const key = [creds?.client_id, ep.serverUri, ep.platformDb, decodeJwtClaims(r.token).sub].join(' ');

      if (connected && !explicit && bound?.profile === name) {
        // Same profile: follow its token refreshes, never a move another session made to it.
        if (key !== bound.key) {
          return fail(
            `Login profile '${name}' was logged in again as another user or platform account (by another session). ` +
              `This session keeps its current login until that token expires; call switch_login_profile with '${name}' to move it.`,
            false,
          );
        }
        const tokenOrg = decodeJwtOrgId(r.token);
        if (ctx.orgInfo && tokenOrg && tokenOrg !== ctx.orgInfo.orgId) {
          return fail(
            `Login profile '${name}' was switched to org ${tokenOrg} by another session. This session stays on ${ctx.orgInfo.orgName} ` +
              `until its token expires. Call switch_login_profile with '${name}' to follow, or keep one login profile per org (/tt-login <name> --org <org_id>).`,
            false,
          );
        }
        if (r.token !== ctx.config.stdbToken) {
          deps.logger.info('Login token refreshed; open connections stay open.');
          ctx.config.stdbToken = r.token;
          await cm().updateToken(r.token);
          setConnections();
          if (tokenOrg && creds?.org_name) {
            // The project this session opened, never the profile's saved one: that one may not be open.
            ctx.orgInfo = { orgId: tokenOrg, orgName: creds.org_name, projectName: ctx.orgInfo?.projectName };
          }
        }
        return ok();
      }

      // A move: first connect, another profile, or an explicit re-bind (adopts the profile's current org).
      // A server that connects again for a session (restart, resume) never silently takes an org another
      // session switched the profile to meanwhile: the session's binding names the org it was on.
      const tokenOrg = decodeJwtOrgId(r.token);
      const wasOrg = explicit || deps.envToken ? undefined : sessionOrg(name);
      if (wasOrg && tokenOrg && tokenOrg !== wasOrg) {
        const now = creds?.org_name ? `${creds.org_name} (${tokenOrg})` : tokenOrg;
        return fail(
          `Login profile '${name}' was switched to org ${now} by another session; this session was on ${wasOrg}. It did not connect. ` +
            `Call switch_login_profile with '${name}' to follow the new org, or run /tt-login ${name} --org ${wasOrg} to put the profile ` +
            `back on ${wasOrg} (that moves it for every session on it). To work in two orgs at once, keep one login profile per org ` +
            `(/tt-login <name> --org <org_id>).`,
          false,
        );
      }
      if (connected && ep.serverUri !== mc.stdbUri) {
        return fail(`Login profile '${name}' is on another cluster (${ep.serverUri}); restart the TurboTwin MCP server (/mcp) to switch.`, false);
      }
      const { config, orgInfo, project } = await deps.resolveSdkConfig(r.token, ep.serverUri, ep.platformDb, r.source === 'env' ? undefined : name);
      // Nothing so far touched the session. From here on a failure disconnects everything (fail closed).
      try {
        tornDown = connected;
        stopProactiveTokenRefresh();
        if (connected) await tearDownAll(); // every socket re-dials with the new token, even a database both logins share
        mc.stdbUri = ep.serverUri;
        mc.stdbToken = r.token;
        await cm().switchModules(databases(config));
      } catch (e) {
        tornDown = true;
        bound = undefined;
        mc.stdbToken = '';
        ctx.config.stdbToken = '';
        await tearDownAll().catch(() => {});
        throw e;
      }
      config.getScopedToken = ctx.config.getScopedToken;
      ctx.config = config;
      ctx.orgInfo = orgInfo;
      ctx.platformDb = ep.platformDb;
      ctx.serverUri = wsToHttpUri(ep.serverUri);
      setConnections();
      if (r.source !== 'env') bind(name, tokenOrg ?? null);
      bound = { profile: name, key };
      // The org database is up now: open only the project databases its module_deployment rows list. A project
      // that fails to open leaves the session on the org's databases, with no project named.
      if (project) await openProject(ctx, project).catch((e) => deps.logger.warn(`Project ${project} not opened: ${(e as Error).message}`));
      deps.logger.info(`Connected: profile ${name}, ${ep.platformDb}, org ${orgInfo?.orgName ?? '-'}`);
      deps.onConnected();
      return ok();
    } catch (err) {
      const msg = `TurboTwin could not connect (profile '${name}'): ${err instanceof Error ? err.message : String(err)}`;
      deps.logger.error(msg);
      return fail(msg, !ctx.config.stdbToken);
    }
  }

  function ok(): undefined {
    ctx.authError = undefined;
    failures = 0;
    clearTimeout(retry);
    if (!deps.envToken)
      startProactiveTokenRefresh(
        () => ctx.profile!,
        deps.logger,
        (m) => {
          ctx.authError = m;
        },
      );
    return undefined;
  }

  /**
   * Gate for every tool but get_connection_status/switch_login_profile: settle the connect chain, re-syncing first
   * when there is no live token (not connected yet, or a laptop/WSL suspend froze the refresh timer past expiry),
   * then return why tools cannot run, if they cannot.
   */
  async function beforeTool(): Promise<string | undefined> {
    const exp = decodeJwtExp(ctx.config.stdbToken);
    const stale = !ctx.config.stdbToken || (exp !== undefined && exp - 30 <= Date.now() / 1000);
    await Promise.race([stale ? resync() : chain, sleep(20_000)]);
    const live = !!ctx.config.stdbToken && (decodeJwtExp(ctx.config.stdbToken) ?? Infinity) > Date.now() / 1000;
    return ctx.authError && !live ? ctx.authError : undefined;
  }

  return { serialize, resync, beforeTool };
}

/**
 * Platform-operator tools: list_available_orgs and switch_org's orgName lookup. Internal only, like
 * log-tools.ts: index.ts imports this file with a specifier that is not a string literal, so the plugin
 * bundle and `vp pack` leave it out and a customer install never lists these tools. Both need the platform
 * bindings, which exist only in the TurboTwin source checkout, and a platform operator's token.
 */
import { z } from 'zod';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, safeJson } from './types.js';
import { decodeJwtExp } from '../auth.js';

/**
 * List the platform's orgs via the `list_orgs` procedure.
 *
 * `org_registry` is a PRIVATE table — any authenticated identity from any
 * customer org can connect to the instance's platform db, so the raw table would hand
 * every customer the roster of every other customer (plus, since the module is
 * temporal, its full history). `list_orgs` returns the full list when THIS
 * call's token is a platform operator's, and nothing to everyone else.
 *
 * So this returns [] for a non-operator token — that is the intended, secure
 * outcome, not a bug. `switch_org` still works for any user via an explicit
 * `orgId` (token refresh); only *enumerating* other orgs is gone.
 */
async function queryPlatformOrgRegistry(ctx: ToolContext): Promise<any[]> {
  // Platform bindings exist only in the TurboTwin source checkout: the published SDK strips them.
  let platform: any;
  try {
    // @ts-ignore - platform bindings may not be in dist but are in source
    platform = await import('@turbotwin/sdk/src/generated/platform/index.js');
  } catch {
    return [];
  }

  return new Promise<any[]>((resolve, reject) => {
    const timeout = setTimeout(() => {
      reject(new Error('Timeout connecting to platform'));
    }, 10000);
    const wsUri = ctx.serverUri.replace(/^https:/, 'wss:').replace(/^http:/, 'ws:');

    const conn = platform.DbConnection.builder()
      .withUri(wsUri)
      .withDatabaseName(ctx.platformDb)
      // Provider: resolved per attempt, so a refreshed `ctx.config.stdbToken`
      // is picked up by reconnects instead of being frozen at build time.
      // Refusing throws the attempt away LOCALLY — no socket, no POST to
      // /v1/identity/websocket-token — instead of posting a credential the
      // server is certain to reject. The SDK retries on its own cadence, so a
      // refreshed token is picked up without any latch to clear.
      .withTokenProvider(() => {
        const token = ctx.config.stdbToken;
        const exp = token ? decodeJwtExp(token) : undefined;
        if (!token || (exp !== undefined && Date.now() / 1000 >= exp)) {
          throw new Error('Auth token unavailable or expired — attempt skipped');
        }
        return token;
      })
      .onConnect((c: any) => {
        c.procedures.listOrgs({}).then(
          (rows: any[] | undefined) => {
            clearTimeout(timeout);
            conn.disconnect();
            resolve(rows ?? []);
          },
          (err: unknown) => {
            clearTimeout(timeout);
            conn.disconnect();
            reject(err instanceof Error ? err : new Error(String(err)));
          },
        );
      })
      .onConnectError(() => {
        clearTimeout(timeout);
        reject(new Error('Could not connect to platform module'));
      })
      .build();
  });
}

/**
 * The registry row whose slug (`orgName`) is exactly `orgName`. The slug
 * is unique in the registry. A display name is not, and one org's display name
 * can be another org's slug, so it is never matched.
 */
export function findOrg(orgs: any[], orgName: string): any {
  return orgs.find((o: any) => o.orgName === orgName);
}

/** switch_org's orgName lookup: the org's WorkOS id, or the text switch_org answers with. */
export async function orgIdByName(ctx: ToolContext, orgName: string): Promise<{ orgId: string } | { text: string }> {
  try {
    const orgs = await queryPlatformOrgRegistry(ctx);
    const match = findOrg(orgs, orgName);
    if (match) return { orgId: match.workosOrgId };
    const available = orgs
      .filter((o: any) => o.status?.tag === 'Active')
      .map((o: any) => o.orgName)
      .join(', ');
    return { text: `Org "${orgName}" not found. Available: ${available}` };
  } catch {
    return { text: `Could not resolve org name "${orgName}". Use list_my_orgs to find the WorkOS org ID, then pass it as orgId.` };
  }
}

export function createOperatorTools(ctx: ToolContext): McpToolDef[] {
  return [
    {
      name: 'list_available_orgs',
      description:
        "List organizations from the platform registry. Returns org names, WorkOS IDs, and database names. Use the WorkOS org ID with switch_org. Platform operators only — a non-operator token gets an empty list (the registry is the full customer roster); switch_org still works with an explicit orgId. For the user's own orgs use list_my_orgs.",
      inputSchema: z.object({}),
      handler: async () => {
        try {
          const orgs = await queryPlatformOrgRegistry(ctx);

          // Optional cosmetic filter: the deployment's own platform-admin org is
          // not a customer org, so operators usually don't want it in the list.
          // Unset (the default) simply lists it like any other org.
          const PLATFORM_ORG_ID = process.env.TT_PLATFORM_ORG_ID;
          const activeOrgs = orgs
            .filter((o: any) => o.workosOrgId && o.workosOrgId !== PLATFORM_ORG_ID && o.status?.tag === 'Active')
            .map((o: any) => ({
              displayName: o.displayName,
              orgName: o.orgName,
              workosOrgId: o.workosOrgId,
              databaseName: o.stdbDatabaseName,
            }));

          if (activeOrgs.length === 0) {
            return textResult(
              'No orgs visible. Org listing is operator-only. ' +
                'Use switch_org with an explicit orgId (WorkOS org ID) instead; it works for any org you are a member of.',
            );
          }

          return textResult(safeJson({ orgs: activeOrgs, count: activeOrgs.length }));
        } catch (err) {
          const msg = err instanceof Error ? err.message : String(err);
          return textResult(`Failed to list orgs: ${msg}`);
        }
      },
    },
  ];
}

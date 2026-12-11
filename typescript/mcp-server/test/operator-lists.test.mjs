/**
 * The org list is the list_orgs procedure, which judges this call's own
 * token. A view keyed by identity would not do: one person has one identity
 * for every org, so it would answer for whichever of their tabs connected last.
 *
 * The lookup opens a platform WebSocket, so the platform bindings are a fake
 * whose connection answers list_orgs.
 *
 * Run: npm test
 */
import { expect, test, vi } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { orgIdByName } from '../src/tools/operator-tools.ts';

const listOrgs = vi.hoisted(() => vi.fn());

vi.mock('@turbotwin/sdk/src/generated/platform/index.js', () => {
  listOrgs.mockResolvedValue([{ orgName: 'acme', workosOrgId: 'org_1', status: { tag: 'Active' } }]);
  const builder = {
    withUri: () => builder,
    withDatabaseName: () => builder,
    withTokenProvider: () => builder,
    onConnect: (cb) => ((builder.connect = cb), builder),
    onConnectError: () => builder,
    build: () => {
      const conn = { disconnect: () => {}, procedures: { listOrgs } };
      queueMicrotask(() => builder.connect(conn));
      return conn;
    },
  };
  return { DbConnection: { builder: () => builder } };
});

const SRC = fileURLToPath(new URL('../src', import.meta.url));

test('no MCP source reads the dropped operator views', () => {
  const VIEW = /\ball_(platform_users|orgs|provision_logs|workos_user_mappings)\b/;
  const hits = readdirSync(SRC, { recursive: true })
    .filter((f) => f.endsWith('.ts'))
    .flatMap((f) =>
      readFileSync(join(SRC, f), 'utf8')
        .split('\n')
        .filter((l) => VIEW.test(l))
        .map((l) => `${f}: ${l.trim()}`),
    );
  assert.deepEqual(hits, []);
});

test('the org list is the list_orgs procedure on this token', async () => {
  const ctx = { serverUri: 'https://tt.example', platformDb: 'turbotwin-platform', config: { stdbToken: 'tok' } };
  assert.deepEqual(await orgIdByName(ctx, 'acme'), { orgId: 'org_1' });
  expect(listOrgs).toHaveBeenCalledWith({});
});

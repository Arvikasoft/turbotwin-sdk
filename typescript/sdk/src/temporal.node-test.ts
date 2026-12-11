/**
 * sanitizeSqlString: the value goes inside '...', so doubling ' keeps it there.
 * ';' and '--' inside a literal are data and must reach the server unchanged.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { executeTemporalSql, sanitizeSqlString } from './temporal';

test("sanitizeSqlString keeps ';' and '--' and doubles quotes", () => {
  assert.equal(sanitizeSqlString('dtmi:import:DrillHole;1'), 'dtmi:import:DrillHole;1');
  assert.equal(sanitizeSqlString('pump--a'), 'pump--a');
  assert.equal(sanitizeSqlString("it's; x"), "it''s; x");
});

test("executeTemporalSql drops one trailing ';' (the server reads `ALL;` as an alias)", async () => {
  const sent: unknown[] = [];
  const original = globalThis.fetch;
  globalThis.fetch = (async (_url: string, init: RequestInit) => {
    sent.push(init.body);
    return new Response('[]', { status: 200 });
  }) as typeof fetch;
  try {
    const config = { stdbUri: 'http://x', stdbToken: 't' } as never;
    for (const q of ['SELECT * FROM t ALL ; ', "SELECT * FROM t WHERE d = 'a;1';", "SELECT * FROM t WHERE d = 'a;1'"]) {
      await executeTemporalSql(config, 'db', q);
    }
  } finally {
    globalThis.fetch = original;
  }
  assert.deepEqual(sent, ['SELECT * FROM t ALL', "SELECT * FROM t WHERE d = 'a;1'", "SELECT * FROM t WHERE d = 'a;1'"]);
});

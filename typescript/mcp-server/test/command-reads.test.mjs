// The plugin's commands, skills and agents, and the repo's own commands, read the databases as the
// signed-in user. The server answers /sql only for the database's owner (or a token the owner minted
// for that database), so a member's login gets 403 there; and a private table has no accessor in the
// generated bindings, so query_table and get_table_info cannot read it either. This test checks the
// reads that these files teach, in the forms it knows: no SQL endpoint at all; a table named as a
// `tableName` argument, or as "`query_table` on `x`" (get_table_info too, and a list of names), is a
// public table or view of a module those tools search; a procedure call (a /call/<name> URL, or the
// `call "$DB" <name>` helper of /tt-users) names a procedure or reducer that a module declares. A table
// named only in free prose ("querying `x`", "(e.g., `x`)") is not checked: teach a read in a checked form.
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { readFileSync, readdirSync } from 'node:fs';
import { join } from 'node:path';

const repo = execFileSync('git', ['rev-parse', '--show-toplevel'], { encoding: 'utf8' }).trim();

// The modules that query_table and get_table_info search (the SDK's ALL_MODULE_NAMES, which has no
// platform) and the tables they refuse (HIDDEN_TABLES: names without separators, in lower case), from
// the SDK's source.
const sdkList = (file, name) => {
  const src = readFileSync(join(repo, 'packages/turbotwin-sdk/src', file), 'utf8');
  const list = src.match(new RegExp(`\\b${name} = (?:new Set\\()?\\[([^\\]]*)\\]`));
  return new Set(list ? [...list[1].matchAll(/'([A-Za-z0-9_]+)'/g)].map((m) => m[1]) : []);
};
const searched = sdkList('types.ts', 'ALL_MODULE_NAMES');
const refused = sdkList('table-registry.ts', 'HIDDEN_TABLES');

// From the generated TypeScript bindings: the public tables and views (a private table emits no
// accessor) of the modules those tools search, and the procedures and reducers of every module
// (/tt-users calls the platform's).
const generated = join(repo, 'packages/turbotwin-sdk/src/generated');
const tables = new Set();
const calls = new Set();
for (const entry of readdirSync(generated, { withFileTypes: true })) {
  if (!entry.isDirectory()) continue;
  const src = readFileSync(join(generated, entry.name, 'index.ts'), 'utf8');
  if (searched.has(entry.name)) {
    for (const m of src.matchAll(/__table\(\{\s*name: '([a-z0-9_]+)'/g)) if (!refused.has(m[1].replaceAll('_', ''))) tables.add(m[1]);
  }
  for (const m of src.matchAll(/__(?:procedure|reducer)Schema\(\s*"([a-z0-9_]+)"/g)) calls.add(m[1]);
}

const ROOTS = [
  'packages/turbotwin-claude-plugin/commands',
  'packages/turbotwin-claude-plugin/skills',
  'packages/turbotwin-claude-plugin/agents',
  '.claude/commands',
];
const docs = ROOTS.flatMap((root) =>
  readdirSync(join(repo, root), { recursive: true })
    .filter((f) => f.endsWith('.md'))
    .map((f) => ({
      file: `${root}/${f.replaceAll('\\', '/')}`,
      // A shell line continued with a backslash is one command.
      text: readFileSync(join(repo, root, f), 'utf8').replace(/\\\r?\n/g, ' '),
    })),
);
const find = (pattern) => docs.flatMap(({ file, text }) => [...text.matchAll(pattern)].map((m) => ({ file, name: m[1], line: m[0] })));

test('the SDK source, the generated bindings and the command files are where this test reads them', () => {
  assert.ok(searched.has('core') && searched.has('org') && !searched.has('platform'), `modules query_table searches: ${[...searched].join(', ')}`);
  assert.ok(tables.size > 100, `${tables.size} tables and views in the generated bindings`);
  assert.ok(calls.size > 100, `${calls.size} procedures and reducers in the generated bindings`);
  const empty = ROOTS.filter((root) => !docs.some((d) => d.file.startsWith(`${root}/`)));
  assert.deepEqual(empty, [], 'No markdown under these folders');
});

test('no command sends SQL to the server', () => {
  const sql = find(/^.*\/v1\/database\/\S*\/sql\b.*$/gm).map((r) => `${r.file}: ${r.line.trim().slice(0, 160)}`);
  assert.deepEqual(sql, [], 'The server answers /sql only for the database owner: read through a procedure, a view or the MCP tools');
});

test('query_table and get_table_info read a public table or view of a module they search', () => {
  const reads = [
    // { tableName: "x" }, "tableName": "x", `tableName`: `"x"`
    ...find(/tableName`?["']?\s*:\s*`?["']([A-Za-z0-9_]+)["']/g),
    // `query_table` on `x`; `get_table_info` on `x`, `y` and `z`
    ...find(/`(?:query_table|get_table_info)`\s+on\s+((?:`[a-z0-9_]+`(?:\s*,\s*|,?\s+and\s+)?)+)/g).flatMap((r) =>
      [...r.name.matchAll(/`([a-z0-9_]+)`/g)].map((m) => ({ ...r, name: m[1] })),
    ),
  ];
  assert.ok(reads.length >= 20, `found ${reads.length} table reads: did their form change?`);
  const unknown = reads.filter((r) => !tables.has(r.name)).map((r) => `${r.file}: ${r.name}`);
  assert.deepEqual(unknown, [], 'Not a public table or view of a module that query_table searches: a member cannot read it');
});

test('a procedure call names a procedure or reducer of a module', () => {
  // A /call/<name> URL, or the `call <database> <name> <args>` shell helper of /tt-users.
  const named = [...find(/\/call\/([a-z0-9_]+)/g), ...find(/\bcall "\$\w+" ([a-z0-9_]+)\b/g)];
  assert.ok(named.length > 0, 'found no procedure call: did their form change? (if no command calls one any more, drop this test)');
  const unknown = named.filter((r) => !calls.has(r.name)).map((r) => `${r.file}: ${r.name}`);
  assert.deepEqual(unknown, [], 'No module declares this procedure or reducer');
});

/**
 * import_validate and import_apply never report a plain "valid" or "applied" while a
 * link has no target twin: the result says how many, and that they are not created.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { createImportTools } from '../src/tools/import-tools.ts';
import { withSql } from './fake-conn.mjs';

const table = (rows, extra = {}) => ({ iter: () => rows, ...extra });
const emptyProject = () =>
  withSql({
    db: {
      dtdl_interface: table([]),
      dtdl_property: table([]),
      dtdl_relationship: table([]),
      dtdl_inheritance_chain: table([]),
      dtdl_telemetry: table([]),
      dtdl_component: table([]),
      digital_twin: table([], { twinId: { find: () => undefined } }),
      import_warning: { onInsert() {}, removeOnInsert() {} },
    },
    reducers: { importDtdlGraphFromJsonWithStringModes: async () => {} },
  });

// P-1 hangs under a site that is in the file, P-2 under one that is nowhere
const args = {
  name: 'pumps.csv',
  content: 'Tag,Site\nsite-a,\nP-1,site-a\nP-2,site-b\n',
  spec: {
    version: 1,
    entities: [
      {
        sheet: 'pumps',
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Pump;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'Tag' },
        relationships: [{ name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Site' } }],
      },
    ],
  },
};
const run = async (tool, connections, input = args) => {
  const res = await createImportTools({ connections, connectionManager: { isTableCached: () => false } })
    .find((t) => t.name === tool)
    .handler(input);
  return JSON.parse(res.content[0].text);
};
// a project that already holds site-b, so every link of the file has its target
const withSiteB = () => {
  const project = emptyProject();
  project.db.digital_twin = table([{ twinId: 'site-b', dtmi: 'dtmi:x;1' }], { twinId: { find: () => undefined } });
  return project;
};

test('import_validate says how many links have no target twin, next to ok', async () => {
  const out = await run('import_validate', { core: emptyProject() });
  assert.equal(out.ok, true);
  assert.equal(out.verdict, 'valid, but 1 link has no target twin and will not be created');
  assert.equal(out.counts.relationships, 1);
  assert.equal(out.counts.unresolvedLinks, 1);
});

test('import_validate with no project connection reports the link as not checked, not as a relationship', async () => {
  const out = await run('import_validate', {});
  assert.equal(out.ok, true);
  assert.match(out.verdict, /^valid, but 1 link has a target twin that is not in the file, and the project was not checked/);
  assert.equal(out.counts.relationships, 1);
  assert.equal(out.counts.unverifiedLinks, 1);
});

test('import_validate on a file whose links all resolve is plain valid', async () => {
  const out = await run('import_validate', { core: withSiteB() });
  assert.equal(out.verdict, 'valid');
  assert.equal(out.counts.relationships, 2);
});

test('import_validate on a spec with errors is never valid', async () => {
  const spec = { ...args.spec, entities: [{ ...args.spec.entities[0], twinId: { from: 'NoSuchColumn' } }] };
  const out = await run('import_validate', { core: emptyProject() }, { ...args, spec });
  assert.equal(out.ok, false);
  assert.match(out.verdict, /^invalid/);
});

test('import_apply repeats the links that were not created in its receipt', async () => {
  const out = await run('import_apply', { core: emptyProject() });
  assert.equal(out.applied, true);
  assert.equal(out.linkWarning, '1 link has no target twin and will not be created');
});

test('import_apply on a file whose links all resolve has no link warning', async () => {
  const out = await run('import_apply', { core: withSiteB() });
  assert.equal(out.applied, true);
  assert.equal('linkWarning' in out, false);
});

test('import_validate on a core whose read fails says the project was not checked, next to the links left out', async () => {
  const core = emptyProject();
  core.db.dtdl_inheritance_chain = {
    iter() {
      throw new Error('read failed');
    },
  };
  const draft = (name) => ({ ...args.spec.entities[0].target.draft, '@id': `dtmi:import:${name};1` });
  const input = {
    name: 'plant.json',
    // P-1 names a site key with no row (left out) and an area outside the file (sent unchecked)
    content: JSON.stringify({ sites: [{ Code: 'S1' }], pumps: [{ Tag: 'P-1', SiteCode: 'S9', Area: 'area-x' }] }),
    spec: {
      version: 1,
      entities: [
        { sheet: 'sites', target: { mode: 'proposeNew', draft: draft('Site') }, twinId: { from: 'Code' } },
        {
          sheet: 'pumps',
          target: { mode: 'proposeNew', draft: draft('Pump') },
          twinId: { from: 'Tag' },
          relationships: [
            {
              name: 'contains',
              direction: 'in',
              otherEnd: { fromColumn: 'SiteCode', crossSheet: { sheet: 'sites', keyColumn: 'Code' } },
            },
            { name: 'contains', direction: 'in', otherEnd: { fromColumn: 'Area' } },
          ],
        },
      ],
    },
  };
  const out = await run('import_validate', { core }, input);
  assert.equal(out.ok, true);
  assert.deepEqual([out.counts.relationships, out.counts.unresolvedLinks, out.counts.unverifiedLinks], [0, 1, 1]);
  // both kinds in the one sentence a model reads, not only the first
  assert.equal(
    out.verdict,
    'valid, but 1 link has no target twin and will not be created, and 1 link has a target twin that is not in the file, and the project was not checked: the server creates a link only when its target twin exists',
  );
});

/**
 * "Map to twins" from any converted asset: the extracted hierarchy blob of a
 * non-IFC asset (USD/FBX/glTF) becomes one "Nodes" sheet whose ParentPath tree
 * resolves end-to-end into `contains` relationships.
 */
import assert from 'node:assert/strict';
import { test } from 'vite-plus/test';

import { hierarchySourceFromExtracted, isMappableHierarchy } from './hierarchy';
import { ensureIfcHierarchy } from './ifc';
import { MappingSpecSchema } from './spec';
import { transformSource } from './transform';

// Converter hierarchy shape for a USD plant: area → pump with user attributes.
const node = (path: string, parent: string | null, properties?: Record<string, unknown>) => ({
  path,
  name: path.split('/').pop(),
  parent_path: parent,
  node_type: properties ? 'mesh' : 'empty',
  translate: [0, 0, 0],
  rotate: [0, 0, 0, 1],
  scale: [1, 1, 1],
  mesh_triangle_count: 0,
  ...(properties ? { properties } : {}),
});
const USD_BLOB = JSON.stringify({
  nodes: [
    node('/Area_100', null),
    node('/Area_100/PU_101', '/Area_100', {
      'Item.Weight': 316.5,
      Status: 'Working',
      Path: 'user attribute named like an identity column',
      nested: { a: 1 },
    }),
  ],
  units: 'meters',
});

test('hierarchySourceFromExtracted: non-IFC blob → one Nodes sheet with attributes', () => {
  const src = hierarchySourceFromExtracted(USD_BLOB, null, 'process_area');
  assert.equal(src.kind, 'scene');
  assert.equal(src.name, 'process_area');
  assert.equal(src.sheets.length, 1);
  const [sheet] = src.sheets;
  assert.equal(sheet.name, 'Nodes');
  assert.deepEqual(sheet.columns.slice(0, 5), ['Path', 'Name', 'NodeType', 'ParentPath', 'ParentName']);
  assert.ok(sheet.columns.includes('Item.Weight') && sheet.columns.includes('Status'));
  const pump = sheet.rows[1];
  assert.equal(pump.Path, '/Area_100/PU_101', 'a user attribute never shadows the identity column');
  assert.equal(pump.ParentName, 'Area_100');
  assert.equal(pump['Item.Weight'], 316.5);
  assert.equal(pump.nested, '{"a":1}');
  assert.equal(sheet.rows[0].ParentPath, null);
});

test('hierarchySourceFromExtracted: IFC blob keeps the Spatial/Elements sheets', () => {
  const blob = JSON.stringify({
    nodes: [
      node('/b', null),
      { ...node('/b/Site', '/b'), properties: { globalId: '0TestSite0Guid00000002', ifcClass: 'IfcSite' } },
    ],
  });
  const src = hierarchySourceFromExtracted(blob, null, 'building');
  assert.equal(src.kind, 'ifc');
  assert.equal(src.name, 'building.ifc');
  assert.equal(src.sheets[0].name, 'Spatial');
});

test('isMappableHierarchy: any tree of 2+ nodes, never throws', () => {
  assert.equal(isMappableHierarchy(USD_BLOB), true);
  assert.equal(isMappableHierarchy(JSON.stringify({ nodes: [node('/only', null)] })), false);
  assert.equal(isMappableHierarchy(undefined), false);
  assert.equal(isMappableHierarchy('not json'), false);
  assert.equal(isMappableHierarchy('{"nodes":"nope"}'), false);
});

test('scene source: ensureIfcHierarchy adds the ParentPath tree and it resolves to slugified twin ids', () => {
  const source = hierarchySourceFromExtracted(USD_BLOB, null, 'process_area');
  const proposed = MappingSpecSchema.parse({
    version: 1,
    entities: [
      {
        sheet: 'Nodes',
        target: {
          mode: 'proposeNew',
          draft: { '@id': 'dtmi:import:Node;1', '@type': 'Interface', '@context': 'dtmi:dtdl:context;3' },
        },
        twinId: { from: 'Path' },
        properties: [],
        relationships: [], // the proposal forgot the tree
      },
    ],
  });
  const spec = ensureIfcHierarchy(proposed, source);
  const parents = spec.entities[0].relationships.filter((r) => r.direction === 'in');
  assert.deepEqual(
    parents.map((r) => [r.name, r.otherEnd.fromColumn]),
    [['contains', 'ParentPath']],
  );

  const t = transformSource(MappingSpecSchema.parse(spec), source);
  const rels = t.relationshipChunks.flatMap((c) => JSON.parse(c).digitalTwinsGraph.relationships);
  assert.deepEqual(
    rels.map((r: { $sourceId: string; $targetId: string }) => [r.$sourceId, r.$targetId]),
    [['area_100', 'area_100-pu_101']],
  );
});

/**
 * IFC adapter test — synthetic minimal IFC4 (project→site→building→storey→wall
 * with one Pset), no fixture files. Mirrors the cloud converter's own
 * self-test fixture so both sides agree on the same synthetic building.
 */
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'vite-plus/test';

import { parseSource, parseSourceAsync } from './adapters';
import { profileSource } from './profile';

const WALL_GUID = '0TestWall0Guid0000000A';

const HELLO_WALL_IFC = `ISO-10303-21;
HEADER;
FILE_DESCRIPTION((''),'2;1');
FILE_NAME('test.ifc','2026-07-02T00:00:00',(''),(''),'','','');
FILE_SCHEMA(('IFC4'));
ENDSEC;
DATA;
#1=IFCPROJECT('0TestProj0Guid00000001',$,'TestProject',$,$,$,$,(#20),#10);
#10=IFCUNITASSIGNMENT((#11));
#11=IFCSIUNIT(*,.LENGTHUNIT.,$,.METRE.);
#20=IFCGEOMETRICREPRESENTATIONCONTEXT($,'Model',3,1.E-05,#21,$);
#21=IFCAXIS2PLACEMENT3D(#22,$,$);
#22=IFCCARTESIANPOINT((0.,0.,0.));
#30=IFCSITE('0TestSite0Guid00000002',$,'TestSite',$,$,#31,$,$,.ELEMENT.,$,$,0.,$,$);
#31=IFCLOCALPLACEMENT($,#21);
#40=IFCBUILDING('0TestBldg0Guid00000003',$,'TestBuilding',$,$,#41,$,$,.ELEMENT.,$,$,$);
#41=IFCLOCALPLACEMENT(#31,#21);
#50=IFCBUILDINGSTOREY('0TestStor0Guid00000004',$,'Level1',$,$,#51,$,$,.ELEMENT.,0.);
#51=IFCLOCALPLACEMENT(#41,#21);
#60=IFCWALL('${WALL_GUID}',$,'TestWall',$,$,#61,#70,$,$);
#61=IFCLOCALPLACEMENT(#51,#21);
#70=IFCPRODUCTDEFINITIONSHAPE($,$,(#71));
#71=IFCSHAPEREPRESENTATION(#20,'Body','SweptSolid',(#72));
#72=IFCEXTRUDEDAREASOLID(#73,#21,#75,3.);
#73=IFCRECTANGLEPROFILEDEF(.AREA.,$,#74,4.,0.3);
#74=IFCAXIS2PLACEMENT2D(#76,$);
#76=IFCCARTESIANPOINT((0.,0.));
#75=IFCDIRECTION((0.,0.,1.));
#80=IFCRELAGGREGATES('0RelAggr0Guid000000005',$,$,$,#1,(#30));
#81=IFCRELAGGREGATES('0RelAggr1Guid000000006',$,$,$,#30,(#40));
#82=IFCRELAGGREGATES('0RelAggr2Guid000000007',$,$,$,#40,(#50));
#83=IFCRELCONTAINEDINSPATIALSTRUCTURE('0RelCont0Guid00000008',$,$,$,(#60),#50);
#90=IFCPROPERTYSET('0PsetWall0Guid00000009',$,'Pset_WallCommon',$,(#91));
#91=IFCPROPERTYSINGLEVALUE('IsExternal',$,IFCBOOLEAN(.T.),$);
#92=IFCRELDEFINESBYPROPERTIES('0RelDefP00Guid0000000B',$,$,$,(#60),#90);
ENDSEC;
END-ISO-10303-21;
`;

test('parseIfc projects spatial structure + psets into sheets', async () => {
  const data = new TextEncoder().encode(HELLO_WALL_IFC);
  const source = await parseSourceAsync({ name: 'test.ifc', data });

  assert.equal(source.kind, 'ifc');
  assert.equal(source.sheets.length, 2);

  const spatial = source.sheets.find((s) => s.name === 'Spatial')!;
  const elements = source.sheets.find((s) => s.name === 'Elements')!;

  // Project→Site→Building→Storey chained by ParentGlobalId
  assert.equal(spatial.rows.length, 4);
  const storey = spatial.rows.find((r) => r.Name === 'Level1')!;
  const building = spatial.rows.find((r) => r.Name === 'TestBuilding')!;
  assert.equal(storey.IfcClass, 'IfcBuildingStorey');
  assert.equal(storey.ParentGlobalId, building.GlobalId);

  // The wall: identity + storey ancestry + flattened pset column
  assert.equal(elements.rows.length, 1);
  const wall = elements.rows[0];
  assert.equal(wall.GlobalId, WALL_GUID);
  assert.equal(wall.IfcClass, 'IfcWall');
  assert.equal(wall.StoreyGlobalId, storey.GlobalId);
  assert.equal(wall.StoreyName, 'Level1');
  assert.equal(wall['Pset_WallCommon.IsExternal'], true);
  assert.ok(elements.columns.includes('Pset_WallCommon.IsExternal'));

  // Rides the generic profiler unchanged (what the Turbot mapping RPC sees).
  const profile = await profileSource(source);
  assert.equal(profile.kind, 'ifc');
  assert.equal(profile.sheets.length, 2);
});

test('sync parseSource refuses ifc with a pointer to parseSourceAsync', () => {
  assert.throws(() => parseSource({ name: 'x.ifc', data: new Uint8Array() }), /parseSourceAsync/);
});

// GlobalId with mixed case — slugifying it (lowercasing) would collide entities
// and break click-to-element, so the parser must preserve it byte-for-byte.
const IFC4X3_WALL_GUID = '1A2b3C4d5E6f7G8h9I0jKL';

test('parseIfc handles IFC4x3 infra (bridge) — spatial types, GlobalId case-preserved', async () => {
  // Real committed IFC4x3 sample (provenance: src/fixtures/README.md).
  const data = readFileSync(new URL('./fixtures/minimal-ifc4x3.ifc', import.meta.url));
  const source = await parseSourceAsync({ name: 'minimal-ifc4x3.ifc', data });

  assert.equal(source.kind, 'ifc');
  const spatial = source.sheets.find((s) => s.name === 'Spatial')!;
  const elements = source.sheets.find((s) => s.name === 'Elements')!;

  // IfcBridge (a subtype of IfcFacility, new in IFC4x3) must be classified as a
  // SPATIAL container, not an element — the coverage SPATIAL_TYPES adds over IFC4.
  const bridge = spatial.rows.find((r) => r.IfcClass === 'IfcBridge');
  assert.ok(bridge, `IfcBridge not classified as spatial: ${JSON.stringify(spatial.rows.map((r) => r.IfcClass))}`);
  assert.equal(bridge!.Name, 'TestBridge');
  const site = spatial.rows.find((r) => r.IfcClass === 'IfcSite')!;
  assert.equal(bridge!.ParentGlobalId, site.GlobalId, 'bridge not chained under the site');

  // The wall element under the bridge: identity + parent chain + pset.
  assert.equal(elements.rows.length, 1);
  const wall = elements.rows[0];
  assert.equal(wall.IfcClass, 'IfcWall');
  assert.equal(wall.ParentGlobalId, bridge!.GlobalId, 'wall not contained in the bridge');
  assert.equal(wall['Pset_BridgeCommon.IsLoadBearing'], true);

  // Hard invariant: GlobalId never slugified/lowercased.
  assert.notEqual(IFC4X3_WALL_GUID, IFC4X3_WALL_GUID.toLowerCase()); // fixture genuinely mixed-case
  assert.equal(wall.GlobalId, IFC4X3_WALL_GUID, 'GlobalId was mangled (slugified?)');
  assert.equal(bridge!.GlobalId, '0Test4x3Bridge0000003');
});

test('ifcSourceFromExtracted matches parseIfc sheet-for-sheet', async () => {
  const { ifcSourceFromExtracted } = await import('./ifc');
  const fromFile = await parseSourceAsync({
    name: 'test.ifc',
    data: new TextEncoder().encode(HELLO_WALL_IFC),
  });

  // The cloud converter's hierarchy blob + elements sidecar for the same
  // building (shapes must match what the converter emits).
  const gid = {
    proj: '0TestProj0Guid00000001',
    site: '0TestSite0Guid00000002',
    bldg: '0TestBldg0Guid00000003',
    storey: '0TestStor0Guid00000004',
  };
  const node = (
    path: string,
    name: string,
    parent: string | null,
    cls: string | null,
    g: string | null,
    type = 'empty',
  ) => ({
    path,
    name,
    parent_path: parent,
    node_type: type,
    mesh_triangle_count: 0,
    properties: g ? { globalId: g, ifcClass: cls, expressId: 1 } : {},
  });
  const blob = JSON.stringify({
    nodes: [
      node('/test', 'test', null, null, null),
      node('/test/TestProject', 'TestProject', '/test', 'IfcProject', gid.proj),
      node('/test/TestProject/TestSite', 'TestSite', '/test/TestProject', 'IfcSite', gid.site),
      node(
        '/test/TestProject/TestSite/TestBuilding',
        'TestBuilding',
        '/test/TestProject/TestSite',
        'IfcBuilding',
        gid.bldg,
      ),
      node(
        '/test/TestProject/TestSite/TestBuilding/Level1',
        'Level1',
        '/test/TestProject/TestSite/TestBuilding',
        'IfcBuildingStorey',
        gid.storey,
      ),
      node(
        `/test/TestProject/TestSite/TestBuilding/Level1/IfcWall:${WALL_GUID}`,
        'TestWall',
        '/test/TestProject/TestSite/TestBuilding/Level1',
        'IfcWall',
        WALL_GUID,
        'mesh',
      ),
    ],
    units: 'meters',
    source: 'web-ifc',
  });
  const sidecar = JSON.stringify({
    source: 'web-ifc',
    schema: 'IFC4',
    elements: [
      {
        globalId: WALL_GUID,
        name: 'TestWall',
        ifcClass: 'IfcWall',
        path: `/test/TestProject/TestSite/TestBuilding/Level1/IfcWall:${WALL_GUID}`,
        properties: { 'Pset_WallCommon.IsExternal': true },
      },
    ],
  });

  const fromExtracted = ifcSourceFromExtracted(blob, sidecar, 'test.ifc');
  assert.deepEqual(fromExtracted.sheets, fromFile.sheets);
  assert.equal(fromExtracted.kind, 'ifc');
});

test('ensureIfcHierarchy: one ParentGlobalId contains per sheet, deterministic', async () => {
  const { ensureIfcHierarchy } = await import('./ifc');
  const source = {
    kind: 'ifc' as const,
    sheets: [
      { name: 'Spatial', columns: ['GlobalId', 'Name', 'ParentGlobalId'], rows: [] },
      { name: 'Elements', columns: ['GlobalId', 'Name', 'ParentGlobalId', 'StoreyGlobalId'], rows: [] },
    ],
  };
  const spec = {
    entities: [
      // LLM forgot the Spatial parent mapping entirely (observed variance)
      { sheet: 'Spatial', relationships: [] },
      // LLM mapped a second parent via StoreyGlobalId (the double-parent tangle)
      {
        sheet: 'Elements',
        relationships: [
          { name: 'contains', direction: 'in' as const, otherEnd: { fromColumn: 'StoreyGlobalId' } },
          { name: 'feeds', direction: 'out' as const, otherEnd: { fromColumn: 'GlobalId' } },
        ],
      },
    ],
  };
  const out = ensureIfcHierarchy(spec, source);
  for (const e of out.entities) {
    const parents = e.relationships.filter((r) => r.direction === 'in');
    assert.equal(parents.length, 1, `${e.sheet}: exactly one parent`);
    assert.equal(parents[0].otherEnd.fromColumn, 'ParentGlobalId');
    assert.equal(parents[0].name, 'contains');
  }
  // unrelated out-relationships survive
  assert.ok(out.entities[1].relationships.some((r) => r.name === 'feeds'));
  // non-IFC sources pass through untouched
  const csv = { kind: 'csv' as const, sheets: source.sheets };
  assert.equal(ensureIfcHierarchy(spec, csv), spec);
});

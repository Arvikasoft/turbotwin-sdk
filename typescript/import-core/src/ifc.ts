/**
 * IFC source adapter (web-ifc): projects the IFC spatial structure + element
 * property sets into ParsedSource sheets so BIM files ride the same mapping
 * canvas / Turbot proposal / validate / apply path as CSV/XLSX.
 *
 * Two sheets:
 *   "Spatial"  — one row per spatial container (Project/Site/Building/Storey/
 *                Space/…): GlobalId, Name, IfcClass, ParentGlobalId, ParentName.
 *   "Elements" — one row per product in the spatial tree: identity + nearest
 *                spatial ancestors + flattened "Pset.Property" columns.
 *
 * GlobalId doubles as the twin-id source AND the element identity the cloud
 * geometry converter bakes into GLB node names / 3D Tiles feature tables —
 * mapping twins by GlobalId here is what makes click-to-element resolve to
 * the imported twins.
 *
 * Geometry is deliberately NOT parsed here (plan: never render-parse IFC
 * client-side) — this adapter reads structure + properties only.
 *
 * web-ifc is loaded lazily so consumers that never touch IFC don't pay for
 * (or need) the wasm — in browsers pass `wasmUrl` (e.g. vite's `?url` import).
 */
import type { ParsedSheet, ParsedSource } from './adapters';

/** web-ifc parses in wasm memory — cap input like XLSX (conversion-hint sized). */
export const IFC_MAX_BYTES = 64 * 1024 * 1024;

// Pset extraction is one async round-trip per element. Above this many
// elements only the identity and hierarchy columns are kept, and no pset
// columns are read.
export const IFC_PSET_ELEMENT_CAP = 5000;
/** Most-frequent pset columns kept; the long tail would swamp the canvas. */
export const IFC_PSET_COLUMN_CAP = 120;

const SPATIAL_TYPES = new Set([
  'IFCPROJECT',
  'IFCSITE',
  'IFCBUILDING',
  'IFCBUILDINGSTOREY',
  'IFCSPACE',
  'IFCFACILITY',
  'IFCFACILITYPART',
  'IFCBRIDGE',
  'IFCROAD',
  'IFCRAILWAY',
  'IFCMARINEFACILITY',
]);

export interface ParseIfcOptions {
  /** Browser bundlers: URL of web-ifc.wasm (vite: `import u from 'web-ifc/web-ifc.wasm?url'`). Node resolves its own. */
  wasmUrl?: string;
}

interface TreeNode {
  expressID: number;
  type?: string;
  children?: TreeNode[];
}

export async function parseIfc(
  name: string,
  data: ArrayBuffer | Uint8Array,
  opts?: ParseIfcOptions,
): Promise<ParsedSource> {
  const bytes = data instanceof Uint8Array ? data : new Uint8Array(data);
  if (bytes.byteLength > IFC_MAX_BYTES) {
    throw new Error(
      `IFC file is ${(bytes.byteLength / 1024 / 1024).toFixed(0)} MB (max ${IFC_MAX_BYTES / 1024 / 1024} MB here) — upload it as a 3D asset instead; the cloud converter extracts the same hierarchy.`,
    );
  }

  const WebIFC = await import('web-ifc');
  const api = new WebIFC.IfcAPI();
  // forceSingleThread=true (2nd arg): web-ifc's Init auto-loads its pthread
  // (multi-threaded) build whenever the page is cross-origin isolated — the
  // webclient sets COOP/COEP — but we only ship/locate the single-thread
  // web-ifc.wasm, and a module worker can't host emscripten's pthread
  // sub-workers. Left to auto-select, the MT glue feeds our ST wasm the wrong
  // import object ("Import #0 env: module is not an object") and spawns
  // em-pthread workers ("Cannot use import statement outside a module"). This
  // is a structure-only parse already off the main thread, so MT buys nothing.
  await api.Init(
    opts?.wasmUrl
      ? (path: string, prefix: string) => (path.endsWith('.wasm') ? opts.wasmUrl! : prefix + path)
      : undefined,
    true,
  );
  const modelID = api.OpenModel(bytes);

  try {
    const info = (expressID: number) => {
      try {
        const line = api.GetLine(modelID, expressID);
        return {
          globalId: (line?.GlobalId?.value as string | undefined) ?? String(expressID),
          name: (line?.Name?.value as string | undefined) ?? null,
          ifcClass: api.GetNameFromTypeCode(line?.type) || 'IfcProduct',
        };
      } catch {
        return { globalId: String(expressID), name: null, ifcClass: 'IfcProduct' };
      }
    };

    const spatialRows: Record<string, unknown>[] = [];
    const elementRows: Record<string, unknown>[] = [];
    const elementIds: number[] = [];

    const tree = (await api.properties.getSpatialStructure(modelID, false)) as TreeNode;
    const walk = (
      node: TreeNode,
      parent: { globalId: string; name: string | null } | null,
      storey: { globalId: string; name: string | null } | null,
    ) => {
      const type = String(node.type ?? '').toUpperCase();
      const me = info(node.expressID);
      if (SPATIAL_TYPES.has(type)) {
        spatialRows.push({
          GlobalId: me.globalId,
          Name: me.name,
          IfcClass: me.ifcClass,
          ParentGlobalId: parent?.globalId ?? null,
          ParentName: parent?.name ?? null,
        });
        const asStorey = type === 'IFCBUILDINGSTOREY' ? { globalId: me.globalId, name: me.name } : storey;
        for (const c of node.children ?? []) walk(c, { globalId: me.globalId, name: me.name }, asStorey);
      } else {
        elementRows.push({
          GlobalId: me.globalId,
          Name: me.name,
          IfcClass: me.ifcClass,
          ParentGlobalId: parent?.globalId ?? null,
          StoreyGlobalId: storey?.globalId ?? null,
          StoreyName: storey?.name ?? null,
        });
        elementIds.push(node.expressID);
        for (const c of node.children ?? []) walk(c, { globalId: me.globalId, name: me.name }, storey);
      }
    };
    walk(tree, null, null);

    // Flatten psets into "Pset.Property" columns, frequency-capped.
    const colFreq = new Map<string, number>();
    if (elementIds.length <= IFC_PSET_ELEMENT_CAP) {
      for (let i = 0; i < elementIds.length; i++) {
        let psets: any[];
        try {
          psets = await api.properties.getPropertySets(modelID, elementIds[i], true);
        } catch {
          continue;
        }
        const row = elementRows[i];
        for (const ps of psets ?? []) {
          const psName = ps?.Name?.value;
          if (!psName || !Array.isArray(ps.HasProperties)) continue;
          for (const p of ps.HasProperties) {
            const pName = p?.Name?.value;
            const value = p?.NominalValue?.value;
            if (pName == null || value == null) continue;
            const col = `${psName}.${pName}`;
            row[col] = value;
            colFreq.set(col, (colFreq.get(col) ?? 0) + 1);
          }
        }
      }
    }
    const keptPsetCols = [...colFreq.entries()]
      .sort((a, b) => b[1] - a[1])
      .slice(0, IFC_PSET_COLUMN_CAP)
      .map(([col]) => col);
    const dropped = new Set([...colFreq.keys()].filter((c) => !keptPsetCols.includes(c)));
    if (dropped.size) {
      for (const row of elementRows) for (const col of dropped) delete row[col];
    }

    const sheets: ParsedSheet[] = [
      {
        name: 'Spatial',
        columns: ['GlobalId', 'Name', 'IfcClass', 'ParentGlobalId', 'ParentName'],
        rows: spatialRows,
      },
    ];
    if (elementRows.length) {
      sheets.push({
        name: 'Elements',
        columns: ['GlobalId', 'Name', 'IfcClass', 'ParentGlobalId', 'StoreyGlobalId', 'StoreyName', ...keptPsetCols],
        rows: elementRows,
      });
    }
    return { kind: 'ifc', name, sheets };
  } finally {
    api.CloseModel(modelID);
  }
}

// ── Sheets from already-extracted asset data (no re-parse) ──────────────────

/** One node of the AssetMetadata `hierarchy` blob (web-ifc converter shape). */
interface ExtractedHierarchyNode {
  path: string;
  name: string;
  parent_path: string | null;
  node_type: string;
  properties?: { globalId?: string | null; ifcClass?: string | null };
}

/** One entry of the `ifc_elements.json` sidecar. */
interface ExtractedElement {
  globalId?: string | null;
  path: string;
  properties: Record<string, unknown>;
}

/**
 * Build the SAME Spatial/Elements sheets `parseIfc` produces — but from an
 * already-imported asset's extracted data (the `hierarchy` AssetMetadata blob
 * + the `ifc_elements.json` sidecar) instead of re-parsing the raw IFC. This
 * is the "Map to twins" path from an asset page: no second file drop, no
 * browser wasm parse, no size cap — the cloud converter already did the work.
 *
 * Shape parity with `parseIfc` matters: the profile, Turbot proposal,
 * validation and template fingerprint all key off sheet/column names.
 * `elementsJson` may be null (pre-sidecar assets) — psets are then absent and
 * the sheets carry identity/hierarchy only.
 */
export function ifcSourceFromExtracted(
  hierarchyJson: string,
  elementsJson: string | null,
  sourceName: string,
): ParsedSource {
  const nodes = (JSON.parse(hierarchyJson) as { nodes?: ExtractedHierarchyNode[] }).nodes ?? [];
  const byPath = new Map(nodes.map((n) => [n.path, n]));
  const psetsByPath = new Map<string, Record<string, unknown>>();
  if (elementsJson) {
    const parsed = JSON.parse(elementsJson) as { elements?: ExtractedElement[] };
    for (const e of parsed.elements ?? []) psetsByPath.set(e.path, e.properties ?? {});
  }

  const clsOf = (n: ExtractedHierarchyNode) => n.properties?.ifcClass ?? null;
  const gidOf = (n: ExtractedHierarchyNode) => n.properties?.globalId ?? null;
  const isSpatial = (n: ExtractedHierarchyNode) => SPATIAL_TYPES.has(String(clsOf(n) ?? '').toUpperCase());
  // The converter falls back to the identity label when IFC carries no Name —
  // surface that as null, like parseIfc does.
  const nameOf = (n: ExtractedHierarchyNode) => (n.name && n.name !== `${clsOf(n)}:${gidOf(n)}` ? n.name : null);
  const storeyOf = (n: ExtractedHierarchyNode): ExtractedHierarchyNode | null => {
    for (
      let p = n.parent_path ? byPath.get(n.parent_path) : undefined, guard = 0;
      p && guard < 64;
      p = p.parent_path ? byPath.get(p.parent_path) : undefined, guard++
    ) {
      if (String(clsOf(p) ?? '').toUpperCase() === 'IFCBUILDINGSTOREY') return p;
    }
    return null;
  };

  const spatialRows: Record<string, unknown>[] = [];
  const elementRows: Record<string, unknown>[] = [];
  const colFreq = new Map<string, number>();

  for (const n of nodes) {
    const globalId = gidOf(n);
    if (!globalId) continue; // the source-file root node carries no identity
    let parent = n.parent_path ? byPath.get(n.parent_path) : undefined;
    // The blob's root is the source FILE node (no GlobalId) — not an IFC
    // parent; parseIfc reports the project as parentless.
    if (parent && !gidOf(parent)) parent = undefined;
    if (isSpatial(n)) {
      spatialRows.push({
        GlobalId: globalId,
        Name: nameOf(n),
        IfcClass: clsOf(n),
        ParentGlobalId: parent ? gidOf(parent) : null,
        ParentName: parent ? nameOf(parent) : null,
      });
    } else {
      const storey = storeyOf(n);
      const row: Record<string, unknown> = {
        GlobalId: globalId,
        Name: nameOf(n),
        IfcClass: clsOf(n),
        ParentGlobalId: parent ? gidOf(parent) : null,
        StoreyGlobalId: storey ? gidOf(storey) : null,
        StoreyName: storey ? nameOf(storey) : null,
      };
      for (const [key, value] of Object.entries(psetsByPath.get(n.path) ?? {})) {
        row[key] = value;
        colFreq.set(key, (colFreq.get(key) ?? 0) + 1);
      }
      elementRows.push(row);
    }
  }

  if (spatialRows.length + elementRows.length === 0) {
    // Old-format (nested) hierarchy blobs and non-BIM assets parse to zero
    // identity nodes — fail loudly instead of yielding an empty canvas.
    throw new Error(
      "No BIM identity found in this asset's extracted data — re-run the asset's conversion (conversions from before the current format carry an incompatible hierarchy).",
    );
  }

  const keptPsetCols = [...colFreq.entries()]
    .sort((a, b) => b[1] - a[1])
    .slice(0, IFC_PSET_COLUMN_CAP)
    .map(([col]) => col);
  const dropped = new Set([...colFreq.keys()].filter((c) => !keptPsetCols.includes(c)));
  if (dropped.size) {
    for (const row of elementRows) for (const col of dropped) delete row[col];
  }

  const sheets: ParsedSheet[] = [
    {
      name: 'Spatial',
      columns: ['GlobalId', 'Name', 'IfcClass', 'ParentGlobalId', 'ParentName'],
      rows: spatialRows,
    },
  ];
  if (elementRows.length) {
    sheets.push({
      name: 'Elements',
      columns: ['GlobalId', 'Name', 'IfcClass', 'ParentGlobalId', 'StoreyGlobalId', 'StoreyName', ...keptPsetCols],
      rows: elementRows,
    });
  }
  return { kind: 'ifc', name: sourceName, sheets };
}

/** The column that names each row's parent, per source kind with a built-in tree. */
const HIERARCHY_PARENT_COLUMN: Record<string, string | undefined> = { ifc: 'ParentGlobalId', scene: 'ParentPath' };

/**
 * Deterministic top-down-tree guarantee for IFC specs (product rule: every
 * import forms ONE rooted hierarchy). LLM proposals vary — one run maps the
 * spatial self-contains, the next forgets it — so after a proposal is
 * accepted, normalize it: every entity whose sheet carries `ParentGlobalId`
 * gets EXACTLY ONE `contains` (direction 'in') from that column, replacing
 * any other parent mapping (e.g. a stray StoreyGlobalId second parent).
 * GlobalId values ARE twin ids (`transform: 'none'`), so no crossSheet — the
 * parent may live in either sheet. A converted-asset hierarchy (`scene`,
 * hierarchy.ts) gets the same guarantee from its `ParentPath` column. Other
 * sources pass through untouched.
 */
export function ensureIfcHierarchy<
  S extends {
    entities: Array<{
      sheet: string;
      relationships: Array<{ name: string; direction: 'in' | 'out'; otherEnd: { fromColumn: string } }>;
    }>;
  },
>(spec: S, source: Pick<ParsedSource, 'kind' | 'sheets'>): S {
  const parentColumn = HIERARCHY_PARENT_COLUMN[source.kind];
  if (!parentColumn) return spec;
  const columnsBySheet = new Map(source.sheets.map((s) => [s.name, new Set(s.columns)]));
  return {
    ...spec,
    entities: spec.entities.map((e) => {
      if (!columnsBySheet.get(e.sheet)?.has(parentColumn)) return e;
      const keep = (e.relationships ?? []).filter(
        (r) =>
          !(
            r.direction === 'in' &&
            (r.name === 'contains' ||
              r.otherEnd.fromColumn.endsWith('GlobalId') ||
              r.otherEnd.fromColumn === parentColumn)
          ),
      );
      return {
        ...e,
        relationships: [
          ...keep,
          {
            name: 'contains',
            direction: 'in' as const,
            otherEnd: { fromColumn: parentColumn },
            provenance: 'ai' as const,
            confidence: 1,
            rationale: source.kind === 'ifc' ? 'IFC spatial tree (deterministic)' : 'Asset hierarchy (deterministic)',
          },
        ],
      };
    }),
  };
}

/**
 * "Map to twins" for ANY converted 3D asset: turns the AssetMetadata
 * `hierarchy` blob the cloud converter writes for every format (USD, FBX,
 * glTF, OBJ, IFC…) into ParsedSource sheets for the mapping canvas.
 *
 * IFC hierarchies (some node carries a `globalId`) keep the dedicated
 * Spatial/Elements sheets of `ifcSourceFromExtracted`. Every other hierarchy
 * becomes one "Nodes" sheet: Path (unique, the twin-id source), Name,
 * NodeType, ParentPath/ParentName (the `contains` tree) and the node's custom
 * properties (USD/FBX user attributes the converter kept) as columns.
 */
import type { ParsedSheet, ParsedSource } from './adapters';
import { IFC_PSET_COLUMN_CAP, ifcSourceFromExtracted } from './ifc';

/** One node of the AssetMetadata `hierarchy` blob (cloud converter shape). */
interface HierarchyNode {
  path: string;
  name: string;
  parent_path: string | null;
  node_type?: string;
  properties?: Record<string, unknown>;
}

function nodesOf(hierarchyJson: string): HierarchyNode[] {
  const nodes = (JSON.parse(hierarchyJson) as { nodes?: unknown })?.nodes;
  return Array.isArray(nodes) ? (nodes as HierarchyNode[]) : [];
}

/** True when the blob holds a tree worth mapping (more than one node). */
export function isMappableHierarchy(hierarchyJson: string | null | undefined): boolean {
  if (!hierarchyJson) return false;
  try {
    return nodesOf(hierarchyJson).length > 1;
  } catch {
    return false;
  }
}

/**
 * Sheets from an already-converted asset's hierarchy. `elementsJson` is the
 * IFC `ifc_elements.json` sidecar (null for other formats). `assetName` has
 * no extension; IFC keeps its `.ifc` source name so saved templates still match.
 */
export function hierarchySourceFromExtracted(
  hierarchyJson: string,
  elementsJson: string | null,
  assetName: string,
): ParsedSource {
  const nodes = nodesOf(hierarchyJson);
  if (nodes.some((n) => n?.properties?.globalId)) {
    return ifcSourceFromExtracted(hierarchyJson, elementsJson, `${assetName}.ifc`);
  }
  if (nodes.length === 0) {
    throw new Error("This asset's extracted hierarchy is empty — re-run its conversion.");
  }

  const nameByPath = new Map(nodes.map((n) => [n.path, n.name]));
  const colFreq = new Map<string, number>();
  const rows = nodes.map((n) => {
    const row: Record<string, unknown> = {
      Path: n.path,
      Name: n.name,
      NodeType: n.node_type ?? null,
      ParentPath: n.parent_path ?? null,
      ParentName: n.parent_path ? (nameByPath.get(n.parent_path) ?? null) : null,
    };
    for (const [key, value] of Object.entries(n.properties ?? {})) {
      if (key in row) continue; // a user attribute never shadows identity columns
      row[key] = value !== null && typeof value === 'object' ? JSON.stringify(value) : value;
      colFreq.set(key, (colFreq.get(key) ?? 0) + 1);
    }
    return row;
  });

  // Same long-tail cap as IFC psets: the canvas needs columns, not thousands.
  const kept = [...colFreq.entries()]
    .sort((a, b) => b[1] - a[1])
    .slice(0, IFC_PSET_COLUMN_CAP)
    .map(([col]) => col);
  const keptSet = new Set(kept);
  for (const row of rows) {
    for (const col of colFreq.keys()) if (!keptSet.has(col)) delete row[col];
  }

  const sheet: ParsedSheet = {
    name: 'Nodes',
    columns: ['Path', 'Name', 'NodeType', 'ParentPath', 'ParentName', ...kept],
    rows,
  };
  return { kind: 'scene', name: assetName, sheets: [sheet] };
}

/**
 * Shared types + helpers for the background-layers widget (BACKGROUND-LAYERS
 * plan, L1/L2).
 *
 * The catalog is two-tier (platform `global_background_layer` + org
 * `org_background_layer`); a project's selection lives in
 * `core.project_background_layer` with the **resolved spec denormalized into
 * the row** at enable-time (L-D2). This module owns the merge, the
 * denormalization, and the stale-vs-catalog comparison.
 *
 * The provider `api_key` is NOT on either public row: it sits
 * on a private per-tier table and reaches members through the views
 * `org.my_org_background_layer_keys` (by `layer_id`) and
 * `core.my_project_background_layer_keys` (by `selection_id`). The caller
 * joins it and passes it in — an unauthorized reader simply sees `''`.
 */

import type {
  BackgroundLayerKind,
  ProjectBackgroundLayer,
} from '@turbotwin/sdk/src/generated/core/types';

/** The TS-normalized kind tags (Rust `Tiles3d`/`GoogleP3dt` → `Tiles3D`/`GoogleP3Dt`). */
export type LayerKindTag = 'Imagery' | 'Terrain' | 'Tiles3D' | 'GoogleP3Dt';

/** One browsable catalog entry, merged from either tier. */
export interface CatalogEntry {
  source: 'platform' | 'org';
  layerId: string;
  name: string;
  description: string;
  kind: LayerKindTag;
  sourceUrl: string;
  attribution: string;
  licenseNote: string;
  requiresApiKey: boolean;
  defaultEnabled: boolean;
  maxZoom: number;
  /** Org entries only — joined from `my_org_background_layer_keys` by the
   *  caller; `''` when the reader cannot see the key table. */
  apiKey: string;
  /** Org entries only — 0 = provider default. */
  dailyRequestCap: number;
  /** This layer draws its own ground surface; with imagery on, two grounds overlap. */
  coversGround?: boolean;
}

/** Construct the generated tagged-union value for a kind tag. */
export const kindValue = (tag: LayerKindTag): BackgroundLayerKind =>
  ({ tag }) as BackgroundLayerKind;

/** `catalog_ref` provenance string for a catalog entry. */
export const catalogRefFor = (entry: CatalogEntry): string => `${entry.source}:${entry.layerId}`;

/**
 * The two layers the bevy client renders when a project has no selection
 * rows (L-D8). Field-for-field copies of the `BasemapConfig` defaults in
 * `bevy-client/src/plugins/basemap/mod.rs` and of the platform module's
 * `seed_global_background_layers` — shown as virtual "(default)" entries so
 * toggling them just denormalizes the same spec into a real row.
 */
export const DEFAULT_LAYERS: CatalogEntry[] = [
  {
    source: 'platform',
    layerId: 'esri-imagery',
    name: 'Esri World Imagery',
    description: 'Global satellite/aerial imagery (keyless XYZ endpoint)',
    kind: 'Imagery',
    sourceUrl:
      'https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}',
    attribution: 'Imagery © Esri, Maxar, Earthstar Geographics',
    licenseNote: 'Esri World Imagery terms — attribution required',
    requiresApiKey: false,
    defaultEnabled: true,
    maxZoom: 17,
    apiKey: '',
    dailyRequestCap: 0,
  },
  {
    source: 'platform',
    layerId: 'terrarium-dem',
    name: 'Terrarium global elevation',
    description: 'Terrarium-encoded global DEM (Mapzen / AWS Open Data)',
    kind: 'Terrain',
    sourceUrl: 'https://s3.amazonaws.com/elevation-tiles-prod/terrarium/{z}/{x}/{y}.png',
    attribution: 'Elevation: Terrarium (Mapzen / AWS Open Data)',
    licenseNote: 'AWS Open Data Terrain Tiles — attribution required',
    requiresApiKey: false,
    defaultEnabled: true,
    maxZoom: 15,
    apiKey: '',
    dailyRequestCap: 0,
  },
];

/**
 * The platform tier of the catalogue that ships with the client: every host
 * lists these under "Add layer", with or without a platform catalogue table.
 */
export const SHIPPED_LAYERS: CatalogEntry[] = [
  ...DEFAULT_LAYERS,
  {
    source: 'platform',
    layerId: 'turbotwin-world-terrain',
    name: 'TurboTwin world terrain',
    description:
      'Global terrain from Copernicus DEM GLO-90 with NASA Blue Marble imagery baked in. ' +
      'Coarse: for a whole-world view, not for site detail',
    kind: 'Tiles3D',
    sourceUrl: 'https://assetsturbotwin.blob.core.windows.net/downloads/basemap/v1/tileset.json',
    // The terrain credit is the notice the COP-DEM-GLO-90-F licence prescribes
    // for adapted data (Article 6(b)); the last sentence of the licence note
    // is the one its Article 6(c) asks a distributor to add.
    attribution:
      'Imagery: NASA Blue Marble (GIBS); Terrain: produced using Copernicus WorldDEM-90 ' +
      '© DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under ' +
      'COPERNICUS by the European Union and ESA; all rights reserved',
    licenseNote:
      'NASA Blue Marble: public domain. Copernicus WorldDEM-90: free under the licence for ' +
      'COP-DEM-GLO-90-F, with the credit notice. The organisations in charge of the Copernicus ' +
      'programme by law or by delegation do not incur any liability for any use of the ' +
      'Copernicus WorldDEM-90',
    requiresApiKey: false,
    defaultEnabled: false,
    maxZoom: 0,
    apiKey: '',
    dailyRequestCap: 0,
    coversGround: true,
  },
];

/**
 * The catalogue the panel lists: the table entries plus every shipped entry
 * no table row has. A platform table row wins over the shipped entry with the
 * same ref (existing selection rows were denormalized from it) and takes that
 * entry's `coversGround`, which no table column carries.
 */
export function withShippedLayers(tableEntries: CatalogEntry[]): CatalogEntry[] {
  const entries = [...tableEntries];
  for (const shipped of SHIPPED_LAYERS) {
    const i = entries.findIndex((e) => catalogRefFor(e) === catalogRefFor(shipped));
    if (i < 0) entries.push(shipped);
    else if (shipped.coversGround) entries[i] = { ...entries[i], coversGround: true };
  }
  return entries;
}

/** A selection row as this viewer sees it: `shown` is the viewer's own toggle
 *  over the row default. */
export interface ShownLayer {
  kind: LayerKindTag;
  catalogRef: string;
  shown: boolean;
}

/**
 * Whether this view draws two or more grounds on top of each other. A ground
 * is each shown layer that draws its own (Google P3DT, or a `coversGround`
 * catalogue entry), plus imagery. Imagery is on when an Imagery row is shown,
 * or when the project has no Imagery row and the built-in default imagery
 * renders (`defaultImageryShown`, the viewer's toggle of that default slot).
 */
export function twoGroundLayersOn(
  layers: ShownLayer[],
  catalogByRef: ReadonlyMap<string, CatalogEntry>,
  defaultImageryShown = true,
): boolean {
  const shown = layers.filter((l) => l.shown);
  const ownGrounds = shown.filter(
    (l) => l.kind === 'GoogleP3Dt' || catalogByRef.get(l.catalogRef)?.coversGround === true,
  ).length;
  const imageryOn = layers.some((l) => l.kind === 'Imagery')
    ? shown.some((l) => l.kind === 'Imagery')
    : defaultImageryShown;
  return ownGrounds + (imageryOn ? 1 : 0) >= 2;
}

/**
 * Whether a row points at a catalogue entry that no longer exists. Only for
 * the `platform:` and `org:` tiers (an `asset:` or `url:` row has no entry),
 * and for `org:` only when the caller knows that tier's entries.
 */
export function notInCatalogue(
  catalogRef: string,
  catalogByRef: ReadonlyMap<string, CatalogEntry>,
  orgCatalogKnown: boolean,
): boolean {
  if (catalogByRef.has(catalogRef)) return false;
  return catalogRef.startsWith('platform:') || (orgCatalogKnown && catalogRef.startsWith('org:'));
}

/** Loose row shape of both catalog tables (they share the core fields). */
export interface CatalogRowLike {
  layerId: string;
  name: string;
  description: string;
  kind: { tag: string };
  sourceUrl: string;
  attribution: string;
  licenseNote: string;
  requiresApiKey: boolean;
  defaultEnabled: boolean;
  maxZoom: number;
  dailyRequestCap?: number;
}

/** Normalize a platform/org table row into a `CatalogEntry`. `apiKey` comes
 *  from the tier's key view (org only), joined on `layer_id` by the caller. */
export function entryFromRow(
  source: 'platform' | 'org',
  row: CatalogRowLike,
  apiKey = '',
): CatalogEntry {
  return {
    source,
    layerId: row.layerId,
    name: row.name,
    description: row.description,
    kind: row.kind.tag as LayerKindTag,
    sourceUrl: row.sourceUrl,
    attribution: row.attribution,
    licenseNote: row.licenseNote,
    requiresApiKey: row.requiresApiKey,
    defaultEnabled: row.defaultEnabled,
    maxZoom: row.maxZoom,
    apiKey,
    dailyRequestCap: row.dailyRequestCap ?? 0,
  };
}

/** Reducer args denormalizing `entry` into a selection row (L-D2). */
export function reducerArgsFromEntry(
  entry: CatalogEntry,
  opts: { enabled: boolean; opacity?: number; layerOrder?: number },
) {
  return {
    catalogRef: catalogRefFor(entry),
    kind: kindValue(entry.kind),
    name: entry.name,
    sourceUrl: entry.sourceUrl,
    attribution: entry.attribution,
    apiKey: entry.apiKey,
    dailyRequestCap: entry.dailyRequestCap,
    maxZoom: entry.maxZoom,
    enabled: opts.enabled,
    opacity: opts.opacity ?? 1.0,
    layerOrder: opts.layerOrder ?? 0,
  };
}

/**
 * Whether a selection row's denormalized spec drifted from its catalog entry
 * (key rotation, URL move, attribution edit). Drives the "update available"
 * indicator + one-click re-sync (L-D2's accepted trade-off). `rowApiKey` is
 * the row's key from `my_project_background_layer_keys`.
 */
export function isRowStale(
  row: ProjectBackgroundLayer,
  entry: CatalogEntry,
  rowApiKey = '',
): boolean {
  return (
    row.sourceUrl !== entry.sourceUrl ||
    row.attribution !== entry.attribution ||
    rowApiKey !== entry.apiKey ||
    row.dailyRequestCap !== entry.dailyRequestCap ||
    row.maxZoom !== entry.maxZoom ||
    row.name !== entry.name
  );
}

/** Human label per kind tag. */
export const KIND_LABELS: Record<LayerKindTag, string> = {
  Imagery: 'Imagery',
  Terrain: 'Terrain',
  Tiles3D: '3D Tiles',
  GoogleP3Dt: 'Google P3DT',
};

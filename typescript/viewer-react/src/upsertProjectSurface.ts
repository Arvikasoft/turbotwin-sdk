import type { DbConnection as CoreDbConnection } from '@turbotwin/sdk/src/generated/core';
import type { ProjectSurface } from '@turbotwin/sdk/src/generated/core/types';

/** What a caller says about a surface. `geo` and `footprintGeojson` are always
 *  sent; every other field left out keeps the stored row's value. */
export interface ProjectSurfaceInput {
  assetId: bigint;
  /** The asset's scope from its `my_asset` row. Given, core refuses an asset
   *  of another project's scope (`add_project_surface_scoped`); left out, the
   *  unscoped reducer runs (callers that only re-send a stored row). */
  assetScope?: string;
  name?: string;
  layerOrder?: number;
  enabled?: boolean;
  isGround?: boolean;
  clipsGround?: boolean;
  geo: { lon: number; lat: number; alt: number; headingDeg: number };
  footprintGeojson: string;
}

/**
 * The one writer of `add_project_surface` / `add_project_surface_scoped`. The
 * reducer is an UPSERT keyed on the asset that overwrites the WHOLE row (it
 * keeps only `twin_id`), so a re-send that rebuilt the row from defaults would
 * silently reset its order, visibility and clip flag. Here every field the
 * caller leaves out comes from `existing`.
 *
 * A new row goes on top of `allRows`, never below order 1: the background
 * layers (basemap, Google P3DT) own order 0, and a surface only cuts what it
 * strictly outranks. It starts enabled, not ground and not clipping (clipping
 * needs a footprint, which the reducer checks). Only a new row reads
 * `allRows`, so a re-send of a stored row passes `[]`.
 */
export function upsertProjectSurface(
  coreConn: {
    reducers: Pick<CoreDbConnection['reducers'], 'addProjectSurface' | 'addProjectSurfaceScoped'>;
  },
  existing: ProjectSurface | undefined,
  input: ProjectSurfaceInput,
  allRows: readonly ProjectSurface[],
): Promise<void> {
  const args = {
    assetId: input.assetId,
    name: input.name ?? existing?.name ?? '',
    layerOrder:
      input.layerOrder ??
      existing?.layerOrder ??
      Math.max(1, ...allRows.map((s) => s.layerOrder + 1)),
    enabled: input.enabled ?? existing?.enabled ?? true,
    isGround: input.isGround ?? existing?.isGround ?? false,
    clipsGround: input.clipsGround ?? existing?.clipsGround ?? false,
    geoOriginLon: input.geo.lon,
    geoOriginLat: input.geo.lat,
    geoOriginAlt: input.geo.alt,
    geoHeadingDeg: input.geo.headingDeg,
    footprintGeojson: input.footprintGeojson,
  };
  return input.assetScope === undefined
    ? coreConn.reducers.addProjectSurface(args)
    : coreConn.reducers.addProjectSurfaceScoped({ ...args, assetScope: input.assetScope });
}

/**
 * What the embedding app hands the viewer UI.
 *
 * One context object rather than twenty props: every panel needs some slice of
 * it (connections, display names, write access) and the alternative was
 * prop-drilling all of it through the tool rail and its flyouts. Everything
 * here is data the HOST owns — connections it pooled, identity it authenticated,
 * lookups it caches. The package never opens a connection or mints a token.
 *
 * Everything is optional except `coreConn`: a panel whose input is missing
 * degrades to empty, never throws. That is what lets a third-party host adopt
 * this incrementally (start with `coreConn`, add the asset catalogue later).
 */
import { createContext, useContext } from 'react';
import type { DbConnection as CoreDbConnection } from '@turbotwin/sdk/src/generated/core';
import type { DbConnection as AssetDbConnection } from '@turbotwin/sdk/src/generated/asset';
import type { CatalogRowLike } from './layerCatalog';

/** Anything the panels iterate. The catalogue tables live on modules the
 *  package deliberately does not type-depend on (platform / org), so they
 *  arrive structurally. */
export interface IterableTable<Row = unknown> {
  iter: () => Iterable<Row>;
}

export interface ViewerHostValue {
  /** The project's CORE module connection: twins, models, background layers,
   *  surfaces. The only required field. */
  coreConn: CoreDbConnection | null;
  /** The org's ASSET module connection — the 3D-tiles layer picker and the
   *  rendition-transform writes. Omit and those degrade to empty/disabled. */
  assetConn?: AssetDbConnection | null;
  /** Bumped by the host on any asset-module row event (the asset provider has
   *  no per-table events of its own). */
  assetDataVersion?: number;
  /** Wake a lazily-connected asset module. Called while the Add-layer dialog
   *  is mounted; a host with an always-on asset connection can omit it. */
  ensureAssetConnection?: () => void;
  /** Background-layer CATALOGUE tables, if the host has them. Merged with the
   *  package's built-in defaults, which are what a host without either sees. */
  catalogTables?: {
    /** `global_background_layer` on the platform module. */
    platform?: IterableTable<CatalogRowLike> | null;
    /** `org_background_layer` on the org module. Pass nothing for a host whose
     *  org connection IS the platform module — the same rows twice. */
    org?: IterableTable<CatalogRowLike> | null;
    /** `my_org_background_layer_keys` on the org module — the provider keys
     *  the public org row does not carry. Omit and keyed org
     *  layers show as key-less. */
    orgKeys?: IterableTable<{ layerId: string; apiKey: string }> | null;
  };
  /** Bumped by the host when either catalogue table changes. */
  catalogVersion?: number;
  /** Write access in the core module. Read-only hosts pass `false` and the
   *  panels render their controls disabled. Defaults to `false`. */
  canEdit?: boolean;
  /** May set what everyone sees by default (the Layers panel's Defaults
   *  dialog). The host decides who that is, typically org and project admins.
   *  UI only: the reducers behind it are Writer-gated. Defaults to `false`. */
  canSetDefaults?: boolean;
  /** Display name for a twin, falling back to the id. Defaults to the id. */
  nameOf?: (twinId: string) => string;
  /** Thumbnail URL for a model DTMI, if the host resolves them (the staging
   *  panel's rows). */
  thumbnailForDtmi?: (dtmi: string) => string | undefined;
  /** Thumbnail URL for one twin, if the host resolves them: the twin's own
   *  asset, else its model's. Wins over `thumbnailForDtmi` for placed twins. */
  thumbnailForTwin?: (twinId: string, dtmi: string) => string | undefined;
  /** Human label for an asset scope in the layer picker. Defaults to verbatim. */
  scopeLabel?: (scope: string) => string;
}

const ViewerHostContext = createContext<ViewerHostValue | null>(null);

export const ViewerHostProvider = ViewerHostContext.Provider;

/** Read the host bundle. Throws outside a provider — a panel with no host has
 *  nothing to render and a null-check at every call site would only push the
 *  same failure one frame later. */
export function useViewerHost(): ViewerHostValue {
  const value = useContext(ViewerHostContext);
  if (!value) {
    throw new Error('turbotwin-viewer-react: wrap the viewer in <ViewerHostProvider value={…}>');
  }
  return value;
}

/** `nameOf` with its default applied. */
export function useTwinName(): (twinId: string) => string {
  return useViewerHost().nameOf ?? ((twinId: string) => twinId);
}

/**
 * Layers widget — the viewer-toolbar panel for a project's world layer stack:
 * background layers AND terrain surfaces
 * UI lives in the embedding host, never
 * inside the bevy canvas.
 *
 * The two lists share one panel because they are one stack to the user: a
 * basemap, a surveyed ground, a pit shell and a haul road all compete for the
 * same pixels and are ordered against each other. Surfaces carry a clip
 * toggle (`clips_ground` — the higher-ordered surface
 * opens the ground beneath it).
 *
 * Lists the project's `core.project_background_layer` selection (plus
 * virtual "(default)" entries for the imagery/terrain slots while no row of
 * that kind exists — the L-D8 client fallback), with enable/order
 * controls, a stale-vs-catalog indicator with one-click re-sync, and the
 * "Add layer" dialog over the merged platform+org catalog.
 *
 * Every change is a core-module reducer call; all project members' viewers
 * update through their own subscriptions. The exception is the on/off
 * switches: each is THIS viewer's own toggle (sent to the viewer, never
 * written), layered over the defaults an org or project admin sets in the
 * "Defaults" dialog — a background layer's own `enabled` (only the web viewer
 * reads those rows),
 * and per-client surface defaults (`project_surface_client_state`, Web |
 * Unreal, since the web viewer and Unreal render different terrain).
 */

import React, { useCallback, useEffect, useMemo, useState } from 'react';
import {
  Alert,
  Box,
  Button,
  Dialog,
  DialogActions,
  DialogContent,
  DialogTitle,
  Divider,
  IconButton,
  Paper,
  Stack,
  Switch,
  Table,
  TableBody,
  TableCell,
  TableHead,
  TableRow,
  TextField,
  Tooltip,
  Typography,
} from '@mui/material';
import ContentCutIcon from '@mui/icons-material/ContentCut';
import CloseIcon from '@mui/icons-material/Close';
import KeyboardArrowUpIcon from '@mui/icons-material/KeyboardArrowUp';
import KeyboardArrowDownIcon from '@mui/icons-material/KeyboardArrowDown';
import SyncProblemIcon from '@mui/icons-material/SyncProblem';
import MyLocationIcon from '@mui/icons-material/MyLocation';
import PentagonIcon from '@mui/icons-material/PentagonOutlined';
import StraightenIcon from '@mui/icons-material/Straighten';
import AddIcon from '@mui/icons-material/Add';
import { useViewerHost } from '../host';
import type {
  ProjectBackgroundLayer,
  ProjectSurface,
  ProjectSurfaceClientState,
} from '@turbotwin/sdk/generated/core';
import { useOptionalSubscription } from '../useOptionalSubscription';
import { upsertProjectSurface } from '../upsertProjectSurface';
import AddLayerDialog, { type AddLayerArgs } from './AddLayerDialog';
import {
  DEFAULT_LAYERS,
  KIND_LABELS,
  catalogRefFor,
  entryFromRow,
  isRowStale,
  notInCatalogue,
  reducerArgsFromEntry,
  twoGroundLayersOn,
  withShippedLayers,
  type CatalogEntry,
  type LayerKindTag,
} from '../layerCatalog';
import { ActionIcon, ContentIcon } from '../contentIcons';
import type { DefaultSlotKind } from '../protocol';

/** Own subscription — see the note at its `useOptionalSubscription` call. */
const SURFACE_QUERIES = ['SELECT * FROM project_surface'] as const;
/** Separate again: a core module that has surfaces but predates per-client
 *  defaults must not lose its surface list with them. */
const SURFACE_DEFAULT_QUERIES = ['SELECT * FROM project_surface_client_state'] as const;

/** This viewer's kind in `project_surface_client_state`. */
const WEB = 'web';
/** The Defaults dialog's columns: the client kinds an admin sets defaults for
 *  (the same strings as `rendition_preference.client_type`). */
const CLIENT_KINDS = [
  { kind: 'web', label: 'Web' },
  { kind: 'unreal', label: 'Unreal' },
] as const;
/** Kinds with one enabled row at a time (`is_exclusive_kind` in the core
 *  reducer), mirrored for this viewer's own toggles. */
const EXCLUSIVE_KINDS = new Set<LayerKindTag>(['Imagery', 'Terrain', 'GoogleP3Dt']);

/** Local-toggle key of a built-in default slot (no row, so no id). */
const defaultKey = (kind: LayerKindTag) => `default:${kind}`;

/** This viewer's own toggles (id → shown): session-only, never written, and
 *  pushed to the viewer as hidden/shown lists on every change. `default:<Kind>`
 *  keys (built-in default slots, only ever switched off) go out as
 *  `hiddenDefaults`. */
function useLocalToggles(
  push?: (hidden: number[], shown: number[], hiddenDefaults: DefaultSlotKind[]) => void,
) {
  const [toggles, setToggles] = useState<Map<string, boolean>>(() => new Map());
  useEffect(() => {
    if (!push) return;
    const hidden: number[] = [];
    const shown: number[] = [];
    const hiddenDefaults: DefaultSlotKind[] = [];
    for (const [id, on] of toggles) {
      if (id.startsWith('default:')) {
        if (!on) hiddenDefaults.push(id.slice('default:'.length) as DefaultSlotKind);
      } else (on ? shown : hidden).push(Number(id));
    }
    push(hidden, shown, hiddenDefaults);
  }, [toggles, push]);
  return [toggles, setToggles] as const;
}

const LayersWidget: React.FC<{
  /** Rendered only while true (the page's tool rail owns the toggle). Stays
   *  mounted while hidden so the layer subscription doesn't churn. */
  open: boolean;
  onClose: () => void;
  /** Arm the viewer's polygon tool to draw this surface's footprint. The page
   *  owns the tool (one destination at a time) and writes the result. */
  onDrawFootprint?: (surfaceId: bigint) => void;
  /** Hovering a surface row: outline its footprint in the scene (`null` on leave). */
  onHoverFootprint?: (row: { footprintGeojson: string } | null) => void;
  /** Whether the viewer's alignment tool is armed, and the toggle for it. */
  aligning?: boolean;
  onToggleAlign?: () => void;
  /** Push this viewer's own surface toggles to the viewer
   *  (`TwinViewerHandle.setSurfaceVisibility`). Keep it referentially stable. */
  onSurfaceVisibility?: (hidden: number[], shown: number[]) => void;
  /** The same for background layers (`TwinViewerHandle.setLayerVisibility`),
   *  plus the built-in default slots this viewer hides. */
  onLayerVisibility?: (
    hidden: number[],
    shown: number[],
    hiddenDefaults: DefaultSlotKind[],
  ) => void;
}> = ({
  open,
  onClose,
  onDrawFootprint,
  onHoverFootprint,
  aligning,
  onToggleAlign,
  onSurfaceVisibility,
  onLayerVisibility,
}) => {
  const {
    coreConn,
    catalogTables,
    catalogVersion,
    canEdit = false,
    canSetDefaults = false,
  } = useViewerHost();
  const client = coreConn;
  const db = coreConn?.db;

  const [addOpen, setAddOpen] = useState(false);
  const [error, setError] = useState<string | null>(null);

  // ── data ────────────────────────────────────────────────────────────────
  // No provider-level dataVersion for core tables — bump locally on row
  // events (named handlers + removeOn*, the SDK teardown contract).
  const [rowsVersion, setRowsVersion] = useState(0);
  useEffect(() => {
    // The selection rows plus their provider keys, which live on a private
    // table behind `my_project_background_layer_keys` — a key
    // rotation is exactly what the stale indicator is for, so watch both.
    const tables = [db?.project_background_layer, db?.my_project_background_layer_keys].filter(
      (t): t is NonNullable<typeof t> => Boolean(t),
    );
    if (tables.length === 0) return;
    const bump = () => setRowsVersion((v) => v + 1);
    for (const table of tables) {
      table.onInsert(bump);
      table.onUpdate(bump);
      table.onDelete(bump);
    }
    return () => {
      try {
        for (const table of tables) {
          table.removeOnInsert(bump);
          table.removeOnUpdate(bump);
          table.removeOnDelete(bump);
        }
      } catch {
        /* connection already torn down */
      }
    };
  }, [db]);

  // `project_surface` is NOT in the core subscription groups: an org core
  // module that predates project surfaces has no such table, and a failing
  // query in the core set bricks the whole set (deploy-skew rule, see
  // set). Its own error-isolated subscription degrades to an
  // empty list instead.
  // eslint-disable-next-line @typescript-eslint/no-explicit-any -- SDK connection type
  useOptionalSubscription(client as any, SURFACE_QUERIES, 'SurfacesWS');

  const [surfacesVersion, setSurfacesVersion] = useState(0);
  useEffect(() => {
    const table = db?.project_surface;
    if (!table) return;
    const bump = () => setSurfacesVersion((v) => v + 1);
    table.onInsert(bump);
    table.onUpdate(bump);
    table.onDelete(bump);
    return () => {
      try {
        table.removeOnInsert(bump);
        table.removeOnUpdate(bump);
        table.removeOnDelete(bump);
      } catch {
        /* connection already torn down */
      }
    };
  }, [db]);

  // Per-client defaults — its own isolated subscription, see the constant.
  // eslint-disable-next-line @typescript-eslint/no-explicit-any -- SDK connection type
  useOptionalSubscription(client as any, SURFACE_DEFAULT_QUERIES, 'SurfaceDefaultsWS');

  const [defaultsVersion, setDefaultsVersion] = useState(0);
  useEffect(() => {
    const table = db?.project_surface_client_state;
    if (!table) return;
    const bump = () => setDefaultsVersion((v) => v + 1);
    table.onInsert(bump);
    table.onUpdate(bump);
    table.onDelete(bump);
    return () => {
      try {
        table.removeOnInsert(bump);
        table.removeOnUpdate(bump);
        table.removeOnDelete(bump);
      } catch {
        /* connection already torn down */
      }
    };
  }, [db]);

  /** `"{surfaceId}:{clientType}"` (the row's own key) → default enabled. */
  const clientDefaults = useMemo(() => {
    const map = new Map<string, boolean>();
    const table = db?.project_surface_client_state;
    if (!table) return map;
    try {
      for (const r of Array.from(table.iter()) as ProjectSurfaceClientState[]) {
        map.set(r.key, r.enabled);
      }
    } catch {
      /* core module predates the table */
    }
    return map;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, defaultsVersion]);

  /** What a client kind shows when nobody has toggled anything locally. */
  const defaultFor = (row: ProjectSurface, kind: string) =>
    clientDefaults.get(`${row.surfaceId}:${kind}`) ?? row.enabled;

  // surfaceId / selectionId → shown. A toggle back to the default is dropped,
  // so later default changes apply again.
  const [localShown, setLocalShown] = useLocalToggles(onSurfaceVisibility);
  const [localLayers, setLocalLayers] = useLocalToggles(onLayerVisibility);

  /** Surfaces, ordered exactly as the renderer stacks them. */
  const surfaces: ProjectSurface[] = useMemo(() => {
    const table = db?.project_surface;
    if (!table) return [];
    try {
      const all: ProjectSurface[] = Array.from(table.iter());
      return all.sort((a, b) => a.layerOrder - b.layerOrder || Number(a.surfaceId - b.surfaceId));
    } catch {
      return [];
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, surfacesVersion]);

  const rows: ProjectBackgroundLayer[] = useMemo(() => {
    const table = db?.project_background_layer;
    if (!table) return [];
    try {
      const all: ProjectBackgroundLayer[] = Array.from(table.iter());
      return all.sort(
        (a, b) => a.layerOrder - b.layerOrder || Number(a.selectionId - b.selectionId),
      );
    } catch {
      return [];
    }
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, rowsVersion]);

  const catalog: CatalogEntry[] = useMemo(() => {
    const entries: CatalogEntry[] = [];
    try {
      const table = catalogTables?.platform;
      if (table) {
        for (const row of Array.from(table.iter())) {
          entries.push(entryFromRow('platform', row));
        }
      }
    } catch {
      /* platform module predates the catalog table */
    }
    // The org tier's provider keys live on a private table behind
    // `my_org_background_layer_keys` — join them by layer id.
    const orgKeyByLayerId = new Map<string, string>();
    try {
      const table = catalogTables?.orgKeys;
      if (table) {
        for (const k of Array.from(table.iter())) orgKeyByLayerId.set(k.layerId, k.apiKey);
      }
    } catch {
      /* not visible to this reader */
    }
    try {
      const table = catalogTables?.org;
      if (table) {
        for (const row of Array.from(table.iter())) {
          entries.push(entryFromRow('org', row, orgKeyByLayerId.get(row.layerId) ?? ''));
        }
      }
    } catch {
      /* org module predates the catalog table */
    }
    // The shipped platform tier is listed for every host. By kind (the order
    // of KIND_LABELS), then name.
    const kinds = Object.keys(KIND_LABELS);
    return withShippedLayers(entries).sort(
      (a, b) => kinds.indexOf(a.kind) - kinds.indexOf(b.kind) || a.name.localeCompare(b.name),
    );
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [catalogTables?.platform, catalogTables?.org, catalogTables?.orgKeys, catalogVersion]);

  const catalogByRef = useMemo(() => {
    const map = new Map<string, CatalogEntry>();
    for (const entry of catalog) map.set(catalogRefFor(entry), entry);
    return map;
  }, [catalog]);
  // The org tier counts as known only once it lists an entry. The host's
  // tables carry no "subscription applied" signal, so an empty org table reads
  // the same as one not loaded. So a row whose entry was the org's last gets
  // no "Not in the catalog" mark; the row itself still shows and works.
  const orgCatalogKnown = catalog.some((e) => e.source === 'org');

  // Selection-row provider keys — private, read through the core
  // view. Empty for a reader with no `module_user` row (public viewers).
  const rowKeyBySelectionId = useMemo(() => {
    const map = new Map<string, string>();
    const table = db?.my_project_background_layer_keys;
    if (!table) return map;
    try {
      for (const k of table.iter()) map.set(k.selectionId.toString(), k.apiKey);
    } catch {
      /* view not subscribed / not visible */
    }
    return map;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, rowsVersion]);

  const existingRefs = useMemo(() => new Set(rows.map((r) => r.catalogRef)), [rows]);
  const nextOrder = rows.length === 0 ? 0 : Math.max(...rows.map((r) => r.layerOrder)) + 1;

  /** Virtual "(default)" entries for kind slots with no row (L-D8). */
  const virtualDefaults = useMemo(
    () =>
      DEFAULT_LAYERS.filter(
        (entry) => !rows.some((r) => (r.kind.tag as LayerKindTag) === entry.kind),
      ),
    [rows],
  );

  // ── reducer plumbing ────────────────────────────────────────────────────
  const reducers = client?.reducers;

  /** Run a reducer call, surfacing failures in the panel's error strip. */
  const guard = useCallback(
    async (action: (r: NonNullable<typeof reducers>) => Promise<void>) => {
      setError(null);
      try {
        if (!reducers) throw new Error('Not connected');
        await action(reducers);
      } catch (e) {
        setError(e instanceof Error ? e.message : String(e));
      }
    },
    [reducers],
  );

  const addLayer = useCallback(
    async (args: AddLayerArgs) => {
      if (!reducers) throw new Error('Not connected');
      await reducers.setProjectBackgroundLayer(args);
    },
    [reducers],
  );

  /** The project default (writers, Defaults dialog): the row's own `enabled`.
   *  Only the web viewer reads background layers, so no per-client split. */
  const setLayerDefault = (row: ProjectBackgroundLayer, enabled: boolean) =>
    guard((r) =>
      r.setProjectBackgroundLayerState({
        selectionId: row.selectionId,
        enabled,
        opacity: row.opacity,
      }),
    );

  const layerShownHere = (row: ProjectBackgroundLayer) =>
    localLayers.get(row.selectionId.toString()) ?? row.enabled;

  /** This viewer's own toggle. Showing a row of an exclusive kind hides the
   *  other rows of that kind locally, as the reducer does for the default. */
  const toggleRow = (row: ProjectBackgroundLayer, shown: boolean) =>
    setLocalLayers((prev) => {
      const next = new Map(prev);
      const put = (r: ProjectBackgroundLayer, on: boolean) => {
        const id = r.selectionId.toString();
        if (on === r.enabled) next.delete(id);
        else next.set(id, on);
      };
      put(row, shown);
      if (shown && EXCLUSIVE_KINDS.has(row.kind.tag as LayerKindTag)) {
        for (const other of rows) {
          if (other.selectionId !== row.selectionId && other.kind.tag === row.kind.tag) {
            put(other, false);
          }
        }
      }
      return next;
    });

  const removeRow = (row: ProjectBackgroundLayer) =>
    guard((r) => r.removeProjectBackgroundLayer({ selectionId: row.selectionId }));

  const moveRow = (row: ProjectBackgroundLayer, delta: -1 | 1) => {
    const ids = rows.map((r) => r.selectionId);
    const idx = ids.indexOf(row.selectionId);
    const to = idx + delta;
    if (to < 0 || to >= ids.length) return;
    [ids[idx], ids[to]] = [ids[to], ids[idx]];
    void guard((r) => r.reorderProjectBackgroundLayers({ selectionIds: ids }));
  };

  const resyncRow = (row: ProjectBackgroundLayer, entry: CatalogEntry) =>
    guard((r) =>
      r.setProjectBackgroundLayer(
        reducerArgsFromEntry(entry, {
          enabled: row.enabled,
          opacity: row.opacity,
          layerOrder: row.layerOrder,
        }),
      ),
    );

  const shownHere = (row: ProjectSurface) =>
    localShown.get(row.surfaceId.toString()) ?? defaultFor(row, WEB);

  const toggleSurface = (row: ProjectSurface, shown: boolean) =>
    setLocalShown((prev) => {
      const next = new Map(prev);
      const id = row.surfaceId.toString();
      if (shown === defaultFor(row, WEB)) next.delete(id);
      else next.set(id, shown);
      return next;
    });

  const setClientDefault = (row: ProjectSurface, clientType: string, enabled: boolean) =>
    guard((r) => r.setProjectSurfaceClientState({ surfaceId: row.surfaceId, clientType, enabled }));
  const [defaultsOpen, setDefaultsOpen] = useState(false);

  const toggleSurfaceClip = (row: ProjectSurface, clipsGround: boolean) =>
    guard((r) =>
      r.setProjectSurfaceState({
        surfaceId: row.surfaceId,
        enabled: row.enabled,
        clipsGround,
      }),
    );

  /**
   * Swap a surface with its neighbour. `reorder_project_surfaces` takes
   * explicit orders (not a bare sequence like the background reducer), so
   * send the whole stack renumbered 0..n — the renderer only reads relative
   * order, and renumbering keeps ties impossible.
   */
  const moveSurface = (row: ProjectSurface, delta: -1 | 1) => {
    const ids = surfaces.map((s) => s.surfaceId);
    const idx = ids.indexOf(row.surfaceId);
    const to = idx + delta;
    if (to < 0 || to >= ids.length) return;
    [ids[idx], ids[to]] = [ids[to], ids[idx]];
    void guard((r) =>
      r.reorderProjectSurfaces({
        surfaceIds: ids,
        // 1-based, NOT 0. Background layers (basemap, Google P3DT) are
        // implicitly order 0, and the render rule is that a ground fragment
        // discards only under a STRICTLY higher order — so a surface renumbered
        // to 0 can never clip anything, however its clip toggle looks. Reordering
        // used to renumber from 0 and silently disarmed whichever surface landed
        // at the bottom.
        layerOrders: ids.map((_, i) => i + 1),
      }),
    );
  };

  const removeSurface = (row: ProjectSurface) =>
    guard((r) => r.removeProjectSurface({ surfaceId: row.surfaceId }));

  // ── Move a surface (georeference edit) ───────────────────────────────────
  // `project_surface` carries its OWN copy of the georeference — core cannot
  // join into `{org}-assets`, so the coordinates are denormalized at add time
  // and editing the rendition's `geo_origin_*` does NOT move a surface already
  // in the stack.
  //
  // There is no `set_project_surface_georeference` reducer: `add_project_surface`
  // is an idempotent upsert keyed on `asset_ref` (it updates in place and keeps
  // `twin_id`). Re-sending the row with new coordinates is the move.
  const [moveFor, setMoveFor] = useState<ProjectSurface | null>(null);
  const [geo, setGeo] = useState({ lon: '', lat: '', alt: '', headingDeg: '' });
  // The row carries its OWN footprint, denormalized from the rendition at add
  // time — so setting one on the asset does NOT reach a surface already in the
  // stack. This is the only place an existing surface can get one, and without
  // it `clips_ground` is refused and the surface overlaps the ground instead of
  // replacing it.
  const [footprint, setFootprint] = useState('');
  const [movingSurface, setMovingSurface] = useState(false);

  const openMove = (row: ProjectSurface) => {
    setMoveFor(row);
    setGeo({
      lon: String(row.geoOriginLon),
      lat: String(row.geoOriginLat),
      alt: String(row.geoOriginAlt),
      headingDeg: String(row.geoHeadingDeg),
    });
    setFootprint(row.footprintGeojson ?? '');
  };

  // Blank is legal — it clears, and a non-clipping surface needs no outline.
  const footprintValid = useMemo(() => {
    if (!footprint.trim()) return true;
    try {
      JSON.parse(footprint);
      return true;
    } catch {
      return false;
    }
  }, [footprint]);

  const geoValid = useMemo(
    () => Object.values(geo).every((v) => v.trim() !== '' && Number.isFinite(Number(v))),
    [geo],
  );

  const saveMove = async () => {
    if (!moveFor || !geoValid || !footprintValid) return;
    setMovingSurface(true);
    await guard((r) =>
      upsertProjectSurface(
        { reducers: r },
        moveFor,
        {
          assetId: moveFor.assetId,
          // Repairs a legacy 0 on save. Order 0 is reserved for the background
          // layers and a surface there can never clip; every surface promoted
          // before this was born at 0, and saving is the only control that can
          // lift it (the reorder arrows are both disabled for a lone surface).
          layerOrder: Math.max(1, moveFor.layerOrder),
          geo: {
            lon: Number(geo.lon),
            lat: Number(geo.lat),
            alt: Number(geo.alt),
            headingDeg: Number(geo.headingDeg),
          },
          footprintGeojson: footprint.trim(),
        },
        [],
      ),
    );
    setMovingSurface(false);
    setMoveFor(null);
  };

  /**
   * Why this surface's clip toggle is on but doing nothing, or `null` when it
   * should be working.
   *
   * Both conditions are silent otherwise, and both have cost real debugging time:
   * a clipping surface needs an outline to clip WITH, and it needs to outrank what
   * it is cutting. Background layers — the basemap and Google P3DT — are
   * implicitly order 0, and the render rule discards only under a STRICTLY higher
   * order, so a surface at 0 cuts nothing no matter how it is configured.
   */
  const clipBlockedReason = (row: ProjectSurface): string | null => {
    if (!row.footprintGeojson?.trim()) {
      return (
        'Clipping is ON but this surface has NO FOOTPRINT, so it cuts nothing. ' +
        'Set one from the georeference dialog.'
      );
    }
    if (row.layerOrder <= 0) {
      return (
        `Clipping is ON but this surface is at order ${row.layerOrder}. ` +
        'The basemap and Google tiles are order 0 and a surface only cuts what it ' +
        'strictly outranks — move it up so its order is 1 or more.'
      );
    }
    return null;
  };

  /** Toggling a virtual default materializes the row (off = explicit off). */
  const toggleDefault = (entry: CatalogEntry, enabled: boolean) =>
    guard((r) =>
      r.setProjectBackgroundLayer(reducerArgsFromEntry(entry, { enabled, layerOrder: nextOrder })),
    );

  // ── render ──────────────────────────────────────────────────────────────
  if (!open) return null;

  const twoGrounds = twoGroundLayersOn(
    rows.map((r) => ({
      kind: r.kind.tag as LayerKindTag,
      catalogRef: r.catalogRef,
      shown: layerShownHere(r),
    })),
    catalogByRef,
    localLayers.get(defaultKey('Imagery')) ?? true,
  );

  return (
    <Paper
      elevation={4}
      sx={{
        width: 340,
        maxHeight: '100%',
        overflow: 'auto',
        p: 1.5,
      }}
    >
      {/* No title: the lit rail icon says which tool this is. The actions take
          its place on the left (the first one's text lines up with the rows). */}
      <Box sx={{ display: 'flex', alignItems: 'center', mt: -0.5, mb: 0.5, ml: -0.75 }}>
        {canEdit && (
          <Tooltip title="Add a background layer from the catalog">
            <Button size="small" startIcon={<AddIcon />} onClick={() => setAddOpen(true)}>
              Add layer
            </Button>
          </Tooltip>
        )}
        {canSetDefaults && (
          <Tooltip title="What everyone sees when they open this project. The switches in this panel only change your own view.">
            <Button size="small" onClick={() => setDefaultsOpen(true)}>
              Defaults
            </Button>
          </Tooltip>
        )}
        <Tooltip title="Close">
          <IconButton
            size="small"
            onClick={onClose}
            aria-label="Close"
            sx={{ ml: 'auto', mr: -0.75 }}
          >
            <CloseIcon fontSize="small" />
          </IconButton>
        </Tooltip>
      </Box>
      {error && (
        <Alert severity="error" sx={{ mb: 1 }} onClose={() => setError(null)}>
          {error}
        </Alert>
      )}
      {!canEdit && (
        <Typography variant="caption" color="text.secondary">
          Your switches change only your view. Writer role required to change the project.
        </Typography>
      )}

      {rows.map((row, idx) => {
        const entry = catalogByRef.get(row.catalogRef);
        const stale = entry
          ? isRowStale(row, entry, rowKeyBySelectionId.get(row.selectionId.toString()) ?? '')
          : false;
        return (
          <Box key={row.selectionId.toString()} sx={{ py: 0.5 }}>
            <Box sx={{ display: 'flex', alignItems: 'center', gap: 0.5 }}>
              <Tooltip title="Show or hide in your view only">
                <Switch
                  size="small"
                  checked={layerShownHere(row)}
                  onChange={(_, v) => toggleRow(row, v)}
                />
              </Tooltip>
              <Tooltip title={row.attribution}>
                <Typography variant="body2" sx={{ flex: 1 }} noWrap>
                  {row.name}
                </Typography>
              </Tooltip>
              <Typography variant="caption" color="text.secondary">
                {KIND_LABELS[row.kind.tag as LayerKindTag] ?? row.kind.tag}
              </Typography>
              {stale && entry && (
                <Tooltip title="Catalog entry changed — click to update this project's copy">
                  <IconButton
                    size="small"
                    color="warning"
                    disabled={!canEdit}
                    onClick={() => resyncRow(row, entry)}
                    aria-label="Update from catalog"
                  >
                    <SyncProblemIcon fontSize="inherit" />
                  </IconButton>
                </Tooltip>
              )}
              {canEdit && (
                <>
                  <Tooltip title="Move up in the list">
                    <span>
                      <IconButton
                        size="small"
                        disabled={idx === 0}
                        onClick={() => moveRow(row, -1)}
                        aria-label="Move up"
                      >
                        <KeyboardArrowUpIcon fontSize="inherit" />
                      </IconButton>
                    </span>
                  </Tooltip>
                  <Tooltip title="Move down in the list">
                    <span>
                      <IconButton
                        size="small"
                        disabled={idx === rows.length - 1}
                        onClick={() => moveRow(row, 1)}
                        aria-label="Move down"
                      >
                        <KeyboardArrowDownIcon fontSize="inherit" />
                      </IconButton>
                    </span>
                  </Tooltip>
                  <Tooltip title="Remove this layer from the project">
                    <IconButton
                      size="small"
                      onClick={() => removeRow(row)}
                      aria-label="Remove layer"
                    >
                      <ActionIcon.delete fontSize="inherit" color="error" />
                    </IconButton>
                  </Tooltip>
                </>
              )}
            </Box>
            {notInCatalogue(row.catalogRef, catalogByRef, orgCatalogKnown) && (
              <Typography variant="caption" color="text.secondary" sx={{ display: 'block' }}>
                Not in the catalog
              </Typography>
            )}
          </Box>
        );
      })}

      {virtualDefaults.length > 0 && (
        <>
          {rows.length > 0 && <Divider sx={{ my: 1 }} />}
          {virtualDefaults.map((entry) => (
            <Box
              key={catalogRefFor(entry)}
              sx={{ display: 'flex', alignItems: 'center', gap: 0.5, py: 0.5 }}
            >
              {/* Local only: turning a built-in default off for everyone CREATES
                  a project row, so that lives in the Defaults dialog. */}
              <Tooltip title="Show or hide in your view only. Admins change it for everyone in Defaults">
                <Switch
                  size="small"
                  checked={localLayers.get(defaultKey(entry.kind)) ?? true}
                  onChange={(_, v) =>
                    setLocalLayers((prev) => {
                      const next = new Map(prev);
                      if (v) next.delete(defaultKey(entry.kind));
                      else next.set(defaultKey(entry.kind), false);
                      return next;
                    })
                  }
                />
              </Tooltip>
              <Tooltip title={entry.attribution}>
                <Typography variant="body2" sx={{ flex: 1 }} noWrap>
                  {entry.name}
                </Typography>
              </Tooltip>
              <Typography variant="caption" color="text.secondary">
                {KIND_LABELS[entry.kind]} · default
              </Typography>
            </Box>
          ))}
        </>
      )}

      {twoGrounds && (
        <Typography variant="caption" color="warning.main" sx={{ display: 'block' }}>
          Two ground layers are on. Imagery and 3D tiles that cover the ground overlap: show only
          one of them to see a single ground.
        </Typography>
      )}

      {surfaces.length > 0 && (
        <>
          <Divider sx={{ my: 1 }} />
          <Box sx={{ display: 'flex', alignItems: 'center', gap: 0.5, mb: 0.5 }}>
            <ContentIcon.terrain fontSize="small" color="action" />
            <Typography variant="subtitle2" sx={{ flex: 1 }}>
              Terrain &amp; surfaces
            </Typography>
          </Box>
          {onToggleAlign && (
            <Box sx={{ display: 'flex', alignItems: 'center', gap: 0.5, py: 0.5 }}>
              <Tooltip title="Pick a surface in the viewport and drag it into place on the terrain. Enter applies, Esc cancels">
                <span style={{ display: 'flex', flex: 1 }}>
                  <Button
                    size="small"
                    variant={aligning ? 'contained' : 'outlined'}
                    startIcon={<StraightenIcon fontSize="inherit" />}
                    onClick={onToggleAlign}
                    disabled={!canEdit}
                    sx={{ flex: 1, textTransform: 'none' }}
                  >
                    {aligning ? 'Aligning — Enter applies, H hides' : 'Align a surface (or F4)'}
                  </Button>
                </span>
              </Tooltip>
            </Box>
          )}
          {surfaces.map((row, idx) => (
            <Box
              key={row.surfaceId.toString()}
              sx={{ display: 'flex', alignItems: 'center', gap: 0.5, py: 0.5 }}
              onMouseEnter={() => row.footprintGeojson.trim() && onHoverFootprint?.(row)}
              onMouseLeave={() => onHoverFootprint?.(null)}
            >
              <Tooltip title="Show or hide in your view only">
                <Switch
                  size="small"
                  checked={shownHere(row)}
                  onChange={(_, v) => toggleSurface(row, v)}
                />
              </Tooltip>
              <Tooltip title={`${row.assetRef} · order ${row.layerOrder}`}>
                <Typography variant="body2" sx={{ flex: 1 }} noWrap>
                  {row.name || row.assetRef}
                </Typography>
              </Tooltip>
              <Tooltip
                title={
                  row.clipsGround
                    ? (clipBlockedReason(row) ?? 'Clipping: opens the ground under this surface')
                    : 'Not clipping: renders on top of the ground'
                }
              >
                <span>
                  <IconButton
                    size="small"
                    color={
                      row.clipsGround ? (clipBlockedReason(row) ? 'warning' : 'primary') : 'default'
                    }
                    // On = tinted chip, off = dimmed: the colour alone did not
                    // read as a state on the dark theme.
                    sx={row.clipsGround ? { bgcolor: 'action.selected' } : { opacity: 0.4 }}
                    disabled={!canEdit}
                    onClick={() => toggleSurfaceClip(row, !row.clipsGround)}
                    aria-label="Toggle ground clipping"
                  >
                    <ContentCutIcon fontSize="inherit" />
                  </IconButton>
                </span>
              </Tooltip>
              {canEdit && (
                <>
                  <Tooltip title="Georeference: where this surface sits on the planet">
                    <IconButton
                      size="small"
                      onClick={() => openMove(row)}
                      aria-label="Edit surface georeference"
                    >
                      <MyLocationIcon fontSize="inherit" />
                    </IconButton>
                  </Tooltip>
                  {onDrawFootprint && (
                    <Tooltip title="Draw the footprint: click the outline on the ground, Finish or Enter to save. Hover the row to see the current one">
                      <IconButton
                        size="small"
                        onClick={() => onDrawFootprint(row.surfaceId)}
                        aria-label="Draw surface footprint"
                      >
                        <PentagonIcon fontSize="inherit" />
                      </IconButton>
                    </Tooltip>
                  )}
                  <Tooltip title="Move up: a higher surface wins where surfaces overlap">
                    <span>
                      <IconButton
                        size="small"
                        disabled={idx === 0}
                        onClick={() => moveSurface(row, -1)}
                        aria-label="Move surface up"
                      >
                        <KeyboardArrowUpIcon fontSize="inherit" />
                      </IconButton>
                    </span>
                  </Tooltip>
                  <Tooltip title="Move down: a lower surface yields where surfaces overlap">
                    <span>
                      <IconButton
                        size="small"
                        disabled={idx === surfaces.length - 1}
                        onClick={() => moveSurface(row, 1)}
                        aria-label="Move surface down"
                      >
                        <KeyboardArrowDownIcon fontSize="inherit" />
                      </IconButton>
                    </span>
                  </Tooltip>
                  <Tooltip title="Remove this surface from the project">
                    <IconButton
                      size="small"
                      onClick={() => removeSurface(row)}
                      aria-label="Remove surface"
                    >
                      <ActionIcon.delete fontSize="inherit" color="error" />
                    </IconButton>
                  </Tooltip>
                </>
              )}
            </Box>
          ))}
        </>
      )}

      <Dialog open={defaultsOpen} onClose={() => setDefaultsOpen(false)} maxWidth="xs" fullWidth>
        <DialogTitle>Layer defaults</DialogTitle>
        <DialogContent>
          <Typography variant="body2" color="text.secondary" sx={{ mb: 1 }}>
            What everyone sees when they open this project. Anyone can still show or hide a layer or
            surface in their own view; that never changes these.
          </Typography>
          {error && (
            <Alert severity="error" sx={{ mb: 1 }} onClose={() => setError(null)}>
              {error}
            </Alert>
          )}
          {(rows.length > 0 || virtualDefaults.length > 0) && (
            <>
              <Typography variant="subtitle2" sx={{ mt: 1 }}>
                Background layers
              </Typography>
              <Typography variant="caption" color="text.secondary" component="div">
                Shown in the web viewer and in Unreal clients (Unreal shows no terrain layers).
                Imagery, terrain and Google tiles show one at a time, so turning one on turns the
                others of its kind off.
              </Typography>
              <Table size="small" sx={{ mb: 2 }}>
                <TableHead>
                  <TableRow>
                    <TableCell>Layer</TableCell>
                    <TableCell align="center">Web</TableCell>
                  </TableRow>
                </TableHead>
                <TableBody>
                  {rows.map((row) => (
                    <TableRow key={row.selectionId.toString()}>
                      <TableCell sx={{ maxWidth: 160 }}>
                        <Typography variant="body2" noWrap>
                          {row.name}
                        </Typography>
                      </TableCell>
                      <TableCell align="center">
                        <Switch
                          size="small"
                          checked={row.enabled}
                          onChange={(_, v) => void setLayerDefault(row, v)}
                          inputProps={{ 'aria-label': `Web default for ${row.name}` }}
                        />
                      </TableCell>
                    </TableRow>
                  ))}
                  {virtualDefaults.map((entry) => (
                    <TableRow key={catalogRefFor(entry)}>
                      <TableCell sx={{ maxWidth: 160 }}>
                        <Typography variant="body2" noWrap>
                          {entry.name} (built-in)
                        </Typography>
                      </TableCell>
                      <TableCell align="center">
                        <Switch
                          size="small"
                          checked
                          onChange={(_, v) => void toggleDefault(entry, v)}
                          inputProps={{ 'aria-label': `Web default for ${entry.name}` }}
                        />
                      </TableCell>
                    </TableRow>
                  ))}
                </TableBody>
              </Table>
            </>
          )}
          {surfaces.length > 0 && (
            <>
              <Typography variant="subtitle2">Terrain &amp; surfaces</Typography>
              <Typography variant="caption" color="text.secondary" component="div">
                The web viewer and Unreal often use different terrain, so set them separately.
              </Typography>
              <Table size="small">
                <TableHead>
                  <TableRow>
                    <TableCell>Surface</TableCell>
                    {CLIENT_KINDS.map((c) => (
                      <TableCell key={c.kind} align="center">
                        {c.label}
                      </TableCell>
                    ))}
                  </TableRow>
                </TableHead>
                <TableBody>
                  {surfaces.map((row) => (
                    <TableRow key={row.surfaceId.toString()}>
                      <TableCell sx={{ maxWidth: 160 }}>
                        <Typography variant="body2" noWrap>
                          {row.name || row.assetRef}
                        </Typography>
                      </TableCell>
                      {CLIENT_KINDS.map((c) => (
                        <TableCell key={c.kind} align="center">
                          <Switch
                            size="small"
                            checked={defaultFor(row, c.kind)}
                            onChange={(_, v) => void setClientDefault(row, c.kind, v)}
                            inputProps={{
                              'aria-label': `${c.label} default for ${row.name || row.assetRef}`,
                            }}
                          />
                        </TableCell>
                      ))}
                    </TableRow>
                  ))}
                </TableBody>
              </Table>
            </>
          )}
        </DialogContent>
        <DialogActions>
          <Button onClick={() => setDefaultsOpen(false)}>Done</Button>
        </DialogActions>
      </Dialog>

      <AddLayerDialog
        open={addOpen}
        onClose={() => setAddOpen(false)}
        catalog={catalog}
        existingRefs={existingRefs}
        nextOrder={nextOrder}
        onAdd={addLayer}
      />

      <Dialog
        open={moveFor != null}
        onClose={() => !movingSurface && setMoveFor(null)}
        maxWidth="sm"
        fullWidth
      >
        <DialogTitle>Georeference — {moveFor?.name || moveFor?.assetRef}</DialogTitle>
        <DialogContent>
          <Typography variant="body2" color="text.secondary" sx={{ mb: 2 }}>
            Where this surface sits on the planet (WGS84). Heading is degrees clockwise from true
            north. This is the surface&apos;s own copy — the renderer places it from these numbers
            alone, so editing the asset&apos;s georeference in the asset inspector does not move it.
            <strong> Scale is not here</strong>: it lives on the asset rendition (asset inspector →
            Alignment), shared by everything using that asset.
          </Typography>
          <Stack direction="row" spacing={1}>
            {(
              [
                ['lon', 'Longitude'],
                ['lat', 'Latitude'],
                ['alt', 'Altitude (m)'],
                ['headingDeg', 'Heading (°)'],
              ] as const
            ).map(([k, label]) => (
              <TextField
                key={k}
                label={label}
                value={geo[k]}
                onChange={(e) => setGeo((s) => ({ ...s, [k]: e.target.value }))}
                type="number"
                size="small"
                fullWidth
                disabled={movingSurface}
              />
            ))}
          </Stack>
          <Box sx={{ mt: 2 }}>
            <Typography variant="subtitle2" gutterBottom>
              Footprint (GeoJSON, WGS84)
            </Typography>
            <Typography variant="caption" color="text.secondary" component="div" sx={{ mb: 1 }}>
              The outline this surface <strong>cuts</strong> the ground with — a{' '}
              <code>Polygon</code> or <code>MultiPolygon</code> in lon/lat (lon first). Without one,
              clipping is refused and the surface renders on top of the terrain and basemap instead
              of replacing them. Pull the outline slightly inside the geometry so the rim overlaps
              rather than leaving a gap.
            </Typography>
            <TextField
              value={footprint}
              onChange={(e) => setFootprint(e.target.value)}
              placeholder='{"type":"Polygon","coordinates":[[[lon,lat],…]]}'
              size="small"
              fullWidth
              multiline
              minRows={2}
              maxRows={6}
              disabled={movingSurface}
              error={!footprintValid}
              helperText={footprintValid ? undefined : 'not valid JSON'}
              InputProps={{ sx: { fontFamily: 'monospace', fontSize: 12 } }}
            />
          </Box>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => setMoveFor(null)} disabled={movingSurface}>
            Cancel
          </Button>
          <Button
            onClick={saveMove}
            variant="contained"
            disabled={!geoValid || !footprintValid || movingSurface}
          >
            {movingSurface ? 'Moving…' : 'Move surface'}
          </Button>
        </DialogActions>
      </Dialog>
    </Paper>
  );
};

export default LayersWidget;

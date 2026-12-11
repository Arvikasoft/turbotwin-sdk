import {
  useCallback,
  useEffect,
  useImperativeHandle,
  useMemo,
  useRef,
  useState,
  forwardRef,
} from 'react';
import {
  Box,
  CircularProgress,
  IconButton,
  LinearProgress,
  Tooltip,
  Typography,
} from '@mui/material';

import type {
  ActiveLodMessage,
  CaptureScreenshotMessage,
  CorrelatedInboundMessage,
  DrawPathMessage,
  FlyAlongPathMessage,
  FlyToGeoMessage,
  FollowTwinMessage,
  GizmoPolicy,
  InboundMessage,
  LookAtGeoMessage,
  CameraMotionEndedMessage,
  MeasureChangedMessage,
  MeasureMessage,
  PathProgressMessage,
  SetPathPlaybackMessage,
  SightlineChangedMessage,
  SightlineMessage,
  OrbitTwinMessage,
  ModeMessage,
  OutboundMessage,
  ContextMenuMessage,
  RelationshipClickedMessage,
  RelationshipContextMenuMessage,
  GeoContextMenuMessage,
  PathSegmentContextMenuMessage,
  SetGeoHighlightMessage,
  GroundPickedMessage,
  PendingTwinPlacedMessage,
  PendingTwinPoint,
  PointPickedMessage,
  PathDrawnMessage,
  PathChangedMessage,
  OverlayCoord,
  PathCaptureSource,
  PathDrawMode,
  PathKind,
  RenditionTransformMessage,
  ReplayClockMessage,
  ReplayMessage,
  RequestDoneMessage,
  DefaultSlotKind,
  SetLayerVisibilityMessage,
  SetSurfaceVisibilityMessage,
  SurfaceAlignedMessage,
  TerrainStyle,
  TrailMessage,
  TwinOrientationMessage,
  TwinTransformMessage,
  TagOcclusionMode,
  UnitSystem,
} from './protocol';
import { CameraControl } from './panels/CameraControl';
import {
  encodeParams,
  loadCameraValues,
  saveCameraValues,
  type CameraModeKey,
  type CameraModeValues,
} from './cameraModes';
import { geoHighlightMessage, pathKey, toOverlayCoords, type GeoHighlight } from './geoShape';
import { ActionIcon } from './contentIcons';

/** A trajectory trail config (everything but the message `type` tag). */
export type TrailConfig = Omit<TrailMessage, 'type'>;

/** A replay transport command (everything but the message `type` tag). */
export type ReplayCommand = Omit<ReplayMessage, 'type'>;

export interface TwinViewerHandle {
  /** `fullScene`: capture the basemap/sky/grid too instead
   *  of the thumbnail-style cut-out. `width`/`height` are rounded to integers
   *  — the bridge rejects floats (see protocol.ts). */
  captureScreenshot: (opts?: { width?: number; height?: number; fullScene?: boolean }) => void;
  /** Drive the replay time machine (enter/exit/play/pause/seek/setSpeed). */
  replay: (cmd: ReplayCommand) => void;
  /** Set the scene clock (UTC millis) — drives the sun + star field. */
  setTime: (unixMillis: number) => void;
  /** Fly the camera to a twin/placeholder by id (draft localId or real twin id). */
  focusTwin: (twinId: string) => void;
  /** Select a twin in the viewport (highlight + `selected` event round-trip).
   *  The camera flies to it, unless `reveal`: then it stays put and only turns
   *  in place to face a twin that is out of view (protocol 26; an older viewer
   *  selects without moving the camera at all). */
  select: (twinId: string, opts?: { reveal?: boolean }) => void;
  /** Set the current draft-twin placeholder set (opaque ids). Empty clears them.
   *  `at` places drafts whose position the host already has (protocol 25). */
  setPendingTwins: (ids: string[], at?: PendingTwinPoint[]) => void;
  /** Drop-to-place: raycast a staged draft at canvas coords (`x`/`y` in CSS px,
   *  top-left origin) so its placeholder lands under the cursor. The viewer
   *  replies via `onPendingTwinPlaced`. */
  placePendingTwin: (id: string, x: number, y: number) => void;
  /** Reset the camera to frame the whole scene (all real twins). */
  frameScene: () => void;
  /** Highlight + fly to a preview node by its rooted glTF node-name path
   *  (Asset/Model preview mode). Empty string clears the selection. */
  highlightNode: (path: string) => void;
  /** Drive a rig DoF clip of the asset/model preview.
   *  `valueMilli` is integer thousandths: position = normalized 0..1000,
   *  velocity = clip loops per second × 1000. */
  setDof: (clip: string, kind: 'position' | 'velocity', valueMilli: number) => void;
  /** Show or hide a twin's relationship lines (per-twin toggle from the context
   *  menu). Relationships are not shown automatically on selection. */
  setTwinRelationships: (twinId: string, shown: boolean) => void;
  /** Per-twin show/hide. REPLACES the hidden set — pass `[]` to show everything.
   *  A hidden twin stops rendering and stops picking (3D-Tiles renditions
   *  included, by index-filtering the hidden features' triangles), and its tag
   *  marker goes with it. Not `setTwinGhosting`, which keeps the twin visible
   *  but translucent. */
  setHiddenTwins: (twinIds: string[]) => void;
  /** This viewer's own terrain-surface toggles (protocol level 21): `hidden`
   *  and `shown` surface ids override the project defaults, any other id
   *  follows them. REPLACES both sets. Writes nothing to the database. */
  setSurfaceVisibility: (hidden: number[], shown: number[]) => void;
  /** The same for background layers (protocol level 23): `selectionId`s,
   *  layered over each row's `enabled`, plus the built-in default slots to
   *  hide (`hiddenDefaults`, for a kind with no row). REPLACES all sets.
   *  Writes nothing. */
  setLayerVisibility: (
    hidden: number[],
    shown: number[],
    hiddenDefaults?: DefaultSlotKind[],
  ) => void;
  /** Mark twins with a pulsing locator (protocol level 12). REPLACES the set —
   *  pass `[]` to clear. Ids not spawned yet light up when they spawn, markers
   *  follow moving twins, and nothing fades on its own. Selection is untouched. */
  setHighlightedTwins: (twinIds: string[]) => void;
  /** Start a continuous orbit around a twin — runs until `stopCamera` (or any
   *  other camera command). Wire units (integer milli fields, see protocol);
   *  `rotateSpeedMilli: 0` is a parked framing hold, not "no rotation". */
  orbitTwin: (twinId: string, opts?: Omit<OrbitTwinMessage, 'type' | 'twinId'>) => void;
  /** Keep the camera trained on a (moving) twin until `stopCamera`. */
  followTwin: (twinId: string, opts?: Omit<FollowTwinMessage, 'type' | 'twinId'>) => void;
  /** Stop any continuous orbit/follow camera motion (no-op when none). */
  stopCamera: () => void;
  /** Fly the orbit camera to a geodetic point (integer wire units: degrees
   *  × 1e7, millimetres — see protocol `flyToGeo`). */
  flyToGeo: (opts: Omit<FlyToGeoMessage, 'type'>) => void;
  /** Fly the camera along a spline through a list of geodetic points (a guided
   *  tour), over `durationMillis` (absent = derived from length). See protocol
   *  `flyAlongPath`. */
  flyAlongPath: (opts: Omit<FlyAlongPathMessage, 'type'>) => void;
  /** Pause, resume, reverse or seek the running `flyAlongPath` (level 35).
   *  Fire and forget: ignored when no path flight runs; the flight's own
   *  completion still settles its `request`. */
  setPathPlayback: (opts: Omit<SetPathPlaybackMessage, 'type'>) => void;
  /** Rotate the camera in place to face a geodetic point (same wire units). */
  lookAtGeo: (opts: Omit<LookAtGeoMessage, 'type'>) => void;
  /** Send any inbound message and await its completion (protocol level 14).
   *
   *  Adds a fresh `requestId`, posts, and resolves with the `requestDone`
   *  the viewer answers it with — `outcome` being `'completed'`, `'failed'`,
   *  `'interrupted'` or `'unsupported'`. It RESOLVES on every outcome; only a
   *  lost viewer rejects (unmount, or a reload that forgot the request).
   *
   *  **`'completed'` means the viewer finished the UI action, not that anything
   *  was saved.** This bridge carries intent, never data: a write goes viewer
   *  intent → host reducer → row → subscription, and none of that is visible
   *  here.
   *
   *  Against a viewer below level 14 (which acks nothing) it resolves
   *  `'completed'` as soon as the message is posted — the message really was
   *  delivered; only its completion is unknowable there. */
  request: (msg: InboundMessage) => Promise<RequestDoneMessage>;
  /** Drop a twin onto whatever is under it (level 16). The viewer moves the
   *  twin and posts the same `twinTransform` a gizmo drag posts, so the host's
   *  `onTwinTransform` persists it. Resolves like `request`: `'unsupported'`
   *  for a twin the gizmo cannot attach to, `'failed'` when nothing is under
   *  it. Against a viewer below 16 the message is dropped unanswered, so treat
   *  the promise as advisory (toast a bad outcome, never await it to proceed). */
  snapToGround: (twinId: string) => Promise<RequestDoneMessage>;
  /** The height of whatever is under each point (level 40, `sampleGround`):
   *  metres in the project datum, one per point in order, null where nothing
   *  is under it. `excludeTwinId`'s own meshes are not ground. Rejects when
   *  the viewer answers without heights (no project origin, a newer request
   *  superseded it) or goes away; gate on `supports(40)`, an older viewer
   *  never answers. */
  sampleGround: (
    points: readonly { lat: number; lon: number }[],
    excludeTwinId?: string,
  ) => Promise<(number | null)[]>;
  /** Whether the loaded viewer speaks protocol `level` (the `protocolVersion`
   *  its `ready` announced); false until it is ready. A feature gate, such as
   *  `drawPath` edit mode (13) or `finishDrawPath` (21): `dist/` is built per
   *  host, so a stale cached bundle is the usual reason it says no. */
  supports: (level: number) => boolean;
}

/**
 * Host-page query params copied into the Bevy iframe's URL.
 *
 * Bevy reads `url_param` off its OWN document, so a param set on the viewer
 * page is invisible to it unless it appears here. **Adding a `url_param` in
 * bevy-client is only half the change** — omit this half and the flag looks
 * like it does nothing, which reads as a broken feature rather than a missing
 * forward.
 *
 * What each param does, its default, and which are currently forwarded:
 * the viewer's own "URL parameters" reference — the canonical table. Do not
 * restate it here; a per-param list in two files is a list that disagrees with
 * itself. Every param below is read ONCE at bevy startup, so changing one needs
 * a reload, not a re-render.
 */
const BEVY_FORWARDED_PARAMS = [
  'decodeWorker',
  'tilesWorker',
  'tilesCpuMesh',
  'cascades',
  'shadowDist',
  'msaa',
  'tilesPool',
  'terrainStyle',
  'drapeTiles',
  'groundSse',
  'sse',
  'shadowMinSize',
  'groundCast',
  // Read by bevy but never forwarded until 2026-07-31 — so they silently did
  // nothing in the embedded viewer, which is the ONLY production surface.
  // `dpr` matters most: it is the escape hatch for the 0.19 resolution change.
  'dpr',
  'shadowBias',
  'shadowNormalBias',
  'clearCache',
  'persist',
  // F8 frame breakdown (bevy debug_overlay): registers the per-pass GPU timers.
  'profile',
  // `0` = winit stays reactive while the view animates (bevy reactive_loop).
  'rafLoop',
  // `each` = wake the loop on every WebSocket message (bevy reactive_loop).
  'wsWake',
  // `cpu` = back to the CPU raycast for marker occlusion (marker_occlusion_gpu).
  'markerOcclusion',
  // Placeholder-cube strip distance in metres, `0` = never strip (A/B knob).
  'placeholderRange',
  // Textured 3D tiles off the main thread (`bitmap|cpu|off`) and where missing
  // tile normals are computed (`main` = back on the main thread).
  'tilesTex',
  'tilesNormals',
  // `0` = tile picks walk every triangle again (the pick-run A/B arm).
  'tilesPickChunks',
  // `0` = tile pick bounds are built by the first ray again (the warm A/B arm).
  'tilesPickWarm',
  // `keep` = unplaced twins keep their hidden cube components (kill switch).
  'unplacedCubes',
  // `frame` = re-filter the atmosphere IBL every frame (bevy sky gate off).
  'ibl',
  // Extra log filter, e.g. `bevy_client::plugins::asset_loader=debug` for the
  // per-GLB load/spawn/bind lines.
  'log',
  // `all` = the tag-marker pass touches classList and disk styles as before.
  'markerWrites',
  // GLB scenes spawned per frame, `0` = no cap (kill switch).
  'spawnCap',
  // `0` = the geo overlay re-projects and redraws its strips every frame (kill switch).
  'geoCache',
] as const;

/** `?bevy=http://localhost:5174/index.html` on the host page swaps in a locally
 *  served bevy build — a profiling or unreleased build against a real
 *  deployment, no deploy needed. Loopback origins ONLY: the host posts the
 *  credential-bearing 'auth' message to the iframe's origin, so anything else
 *  here would be a token-exfil link. Silently ignored otherwise. */
function localBevyOverride(): string | null {
  const raw = new URLSearchParams(window.location.search).get('bevy');
  if (!raw) return null;
  try {
    const u = new URL(raw, window.location.href);
    const loopback = u.hostname === 'localhost' || u.hostname === '127.0.0.1';
    return loopback && (u.protocol === 'http:' || u.protocol === 'https:') ? u.href : null;
  } catch {
    return null;
  }
}

const fmtMB = (n: number): string => `${(n / 1048576).toFixed(1)} MB`;

const bootLabel = (phase: string | null): string => {
  switch (phase) {
    case 'download':
      return 'Downloading viewer…';
    case 'compile':
      return 'Compiling…';
    case 'engine':
      return 'Starting engine…';
    case 'assets':
      return 'Loading assets…';
    default:
      return 'Loading 3D viewer…';
  }
};

export interface TwinViewerHostProps {
  token: string;
  orgId: string;
  projectId: string;
  mode?: ModeMessage['mode'];
  assetId?: number;
  /** Asset mode only: preview a specific LOD level (D6). Omit = primary. */
  lodLevel?: number;
  /** Asset mode only: pin which rendition to preview ("3dtiles"/"glb").
   *  Omit = the viewer's best-format priority. */
  format?: string;
  dtmi?: string;
  twinId?: string;
  onSelected?: (twinId: string) => void;
  /** Asset/Model preview — a node was picked in 3D; `path` is its rooted glTF
   *  node-name path, for highlighting the matching outliner row. */
  onNodeSelected?: (path: string) => void;
  onError?: (message: string) => void;
  onScreenshotCaptured?: (dataUrl: string) => void;
  /** The viewer announced `ready` and has been sent its auth: it takes
   *  messages from now on (the imperative handle drops what is sent before).
   *  Called once per mount with the protocol level the viewer reported. */
  onReady?: (protocolVersion: number) => void;
  /** Enable the transform gizmo: the whole-asset correction gizmo in Asset
   *  preview mode, or the twin rotate gizmo in Project/Twin mode (the viewer
   *  only shows the latter for the selected model-based twin — GLB/CAD, not
   *  3D-tiles, and not telemetry-driven Dynamic twins). */
  editTransform?: boolean;
  /** Fired when the user finishes dragging the correction gizmo. */
  onRenditionTransform?: (msg: RenditionTransformMessage) => void;
  /** How untextured ground renders (Google-Maps-style map-type toggle):
   *  `plain` | `terrain` (hypsometric shading) | `satellite` (runtime imagery
   *  drape). Re-sent on viewer reload; viewer default is `satellite`. */
  terrainStyle?: TerrainStyle;
  /** Metric ground grid. Undefined leaves the viewer on its default (on). */
  gridVisible?: boolean;
  /** Display units for every length the viewer prints and for the camera
   *  speed sliders (`setUnits`, protocol 32). Undefined leaves the viewer on
   *  metric. Re-sent on viewer reload. */
  units?: UnitSystem;
  /** Tag markers (billboards over located twins). Undefined leaves the viewer
   *  on its default (on). */
  tagMarkersVisible?: boolean;
  /** Twins' DTDL geospatial properties (roads, areas, points). Undefined
   *  leaves the viewer on its default (on). */
  geoPropertiesVisible?: boolean;
  /** Level 29: a twin's geospatial property, or one Multi* part of it, drawn
   *  in the hover colour (`setGeoHighlight`), e.g. while a Geospatial menu
   *  row is hovered; null clears. Sent on change only (compared as JSON, so
   *  an equal object from a re-render sends nothing). Undefined never sends.
   *  The viewer's own cursor hover is never reported back. */
  geoHighlight?: GeoHighlight | null;
  tagOcclusion?: TagOcclusionMode;
  /** Tag marker label pills (icons stay). Undefined leaves the viewer on its
   *  default (on). Level 17. */
  tagMarkerLabelsVisible?: boolean;
  /** Multiplier on the tag markers' Far/Close distance bands, 0.1..5, 1 =
   *  default. Sent as an integer percent. Level 17. */
  tagMarkerDistanceScale?: number;
  /** Draw ALL relationship edges (graph harmonization). Undefined leaves the
   *  viewer on its default (off). */
  relationshipLinesVisible?: boolean;
  /** Relationship type names whose lines are enabled by the Visibility filter
   *  (the "by type" filters). Replaces the set each change. Undefined leaves the
   *  viewer's current filter untouched; `[]` clears it. Independent of the
   *  per-twin `setRelationships` context-menu filters and the global toggle. */
  relationshipTypeFilter?: string[];
  /** Fired when the user finishes rotating a twin with the rotate gizmo
   *  (Project/Twin mode). Persist via `update_twin_static_orientation`. */
  onTwinOrientation?: (msg: TwinOrientationMessage) => void;
  /** Enable authoring mode: the translate+rotate gizmo on the selected twin
   *  (Project/Twin mode). Independent of `editTransform` — that one is the asset
   *  inspector's correction gizmo. Same eligibility rules apply (the viewer only
   *  shows handles for model-based, non-`Dynamic` twins). */
  authorMode?: boolean;
  /** Which handles authoring mode offers (viewer protocol level 13). Undefined
   *  = `'full'`, the pre-level-13 behaviour.
   *  - `'yaw-elevate'`: rotate about the VERTICAL axis + move ALONG it only —
   *    place, turn, lift. No horizontal move, no tilt, no scale, so a stray
   *    drag can't shift a machine off its surveyed lat/lon or stretch its asset.
   *  - `'full'`: translate/rotate on all three axes, plus scale when the twin's
   *    rendition can carry one.
   *  `onTwinTransform` reports the whole pose either way. */
  authorGizmo?: GizmoPolicy;
  /** Fired when the user finishes moving/rotating a twin in authoring mode.
   *  Persist via `update_twin_static_location` + `update_twin_static_orientation`. */
  onTwinTransform?: (msg: TwinTransformMessage) => void;
  /** Fired on an authoring-mode click that hit the ground instead of a twin —
   *  the placement primitive. Only ever fires while `authorMode` is on, and only
   *  when the ray actually hit terrain (a click on the sky sends nothing). */
  onGroundPicked?: (msg: GroundPickedMessage) => void;
  /** Reply to `placePendingTwin`: the coordinate a dropped draft's placeholder
   *  was placed at (a ground hit, or the air fallback in a terrain-less scene).
   *  Always fires once per `placePendingTwin`. */
  onPendingTwinPlaced?: (msg: PendingTwinPlacedMessage) => void;
  /** Reply to the armed `pickPoint` tool: the snapped coordinate a click landed on. */
  onPointPicked?: (msg: PointPickedMessage) => void;
  /** Arm the path/area draw tool: authoring ground clicks become vertices of a
   *  live polyline instead of `onGroundPicked` calls. Needs `authorMode` too.
   *  Arming is host state — the viewer never clears it, so keep this `true`
   *  until you want the tool put away. */
  drawPath?: {
    kind: PathKind;
    enabled: boolean;
    /** Level 13: `'edit'` edits `coords` in place instead of drawing a new
     *  path. Omitted = `'new'`. */
    mode?: PathDrawMode;
    /** Level 13, `mode: 'edit'` only — the path's current vertices, integer
     *  encoded. A closed polygon ring (what `onPathDrawn` handed you) is fine;
     *  the viewer de-duplicates it. Finishing replies with one `onPathDrawn`
     *  carrying the whole edited list, so persist it exactly as you persist a
     *  freshly drawn one. */
    coords?: OverlayCoord[];
    /** `'camera'` drops each vertex at the viewer camera's own world position
     *  (for authoring underground drift paths) instead of the ground hit under
     *  the cursor. Omitted = `'ground'`, the classic surface draw. */
    capture?: PathCaptureSource;
  };
  /** Arm the surface alignment tool (the `F4` state). */
  alignSurface?: boolean;
  /** Arm the pick-point tool (protocol 6): each left click replies via
   *  `onPointPicked` instead of selecting a twin. Host-owned, never self-clears. */
  pickPoint?: boolean;
  /** Level 33: arm the viewer's measure tool. Host-owned like `pickPoint`:
   *  sent after `ready` and on every change. A second Escape disarms it in
   *  the viewer, reported as `measureChanged` with `armed: false`; drop
   *  `enabled` then so the button follows. Removing the prop after it was
   *  sent disarms the tool. Dropped below level 33. Its labels
   *  follow `units` (`setUnits`). */
  measure?: Omit<MeasureMessage, 'type'>;
  /** Level 33: the armed measure tool's measurement changed (metres). */
  onMeasureChanged?: (msg: MeasureChangedMessage) => void;
  /** Level 35: arm the viewer's Sightline start picker, host-owned like
   *  `measure`: sent after `ready` and on every change, removing the prop
   *  after it was sent disarms it. Dropped below level 35; `lockAlongMilli`
   *  (level 36) moves the locked start and is ignored by a level-35 viewer. */
  sightline?: Omit<SightlineMessage, 'type'>;
  /** Level 35: the Sightline picker's hover or locked start changed. */
  onSightlineChanged?: (msg: SightlineChangedMessage) => void;
  /** Level 35: a running `flyAlongPath`'s position, about 10 times a second. */
  onPathProgress?: (msg: PathProgressMessage) => void;
  /** Fired when the user finishes a drawn path (double-click or Enter).
   *  Persist via `update_property_complex` onto a geospatial property. */
  onPathDrawn?: (msg: PathDrawnMessage) => void;
  /** Level 27: fired after every completed gesture of the armed draw tool (a
   *  drag end, a removal; in new mode each click once the path is valid), in
   *  the `onPathDrawn` shape, the tool still armed. Write it the same way for
   *  an edit every client follows live. A `drawPath` whose path equals the
   *  one reported here is not re-sent: the viewer already shows it. */
  onPathChanged?: (msg: PathChangedMessage) => void;
  /** Fired when the user right-clicks a twin — the host pops a context menu at
   *  (`x`, `y`) with per-twin actions. */
  onContextMenu?: (msg: ContextMenuMessage) => void;
  /** Fired when the user left-clicks a relationship line — open the
   *  relationship's properties window (the scoped relationship view the graph
   *  section shows on an edge tap: the source twin's details, filtered to the
   *  `relationshipId` instance). Clicking a line does not also select the twin
   *  behind it. */
  onRelationshipClick?: (msg: RelationshipClickedMessage) => void;
  /** Fired when the user right-clicks a relationship line — pop the
   *  relationship menu at `x`/`y` (CSS px relative to the canvas). The twin
   *  behind the line gets no `onContextMenu` for that click. */
  onRelationshipContextMenu?: (msg: RelationshipContextMenuMessage) => void;
  /** Fired when the user right-clicks a drawn geospatial shape (level 28):
   *  pop that property's menu at `x`/`y` (CSS px relative to the canvas).
   *  The twin behind it gets no `onContextMenu` for that click. */
  onGeoContextMenu?: (msg: GeoContextMenuMessage) => void;
  /** Fired when the user right-clicks a midpoint or vertex handle while the draw
   *  tool edits a closed line (level 31): offer "Open here" at `x`/`y` (CSS
   *  px relative to the canvas). */
  onPathSegmentContextMenu?: (msg: PathSegmentContextMenuMessage) => void;
  /** Fired when the user applies the in-viewer pin-pair alignment tool (F4) to a
   *  terrain surface. Persist the georeference with
   *  `upsertProjectSurface(coreConn, row, { assetId, geo, footprintGeojson: row.footprintGeojson }, [])`
   *  and, when `renditionCorrection` is present,
   *  the ASSET-GLOBAL scale with `set_rendition_transform`. Both halves arrive
   *  in this one message — dropping it drops both, which is the only safe
   *  partial. */
  onSurfaceAligned?: (msg: SurfaceAlignedMessage) => void;
  /** Fired when a continuous camera motion the host started (`followTwin` /
   *  `orbitTwin`) ended on its own in the viewer — the user panned off a followed
   *  twin or grabbed the camera during an orbit (level 34). Clear any "following
   *  this twin" state keyed off `twinId` so the menu stops offering "Stop
   *  following / Stop orbiting" for a twin the camera no longer tracks (#1356). */
  onCameraMotionEnded?: (msg: CameraMotionEndedMessage) => void;
  /** Asset/Model preview — fired when the displayed LOD level changes (D6). */
  onActiveLod?: (msg: ActiveLodMessage) => void;
  /** Replay playhead tick from the viewer (for the time-machine transport). */
  onReplayClock?: (msg: ReplayClockMessage) => void;
  /**
   * Temporal trajectory trails to render (Stage 1). Each entry is sent as a
   * `trail` message; trails that disappear from the list are cleared. Only
   * changed entries re-send, so re-querying is avoided when unrelated state
   * updates. Keyed by `trailId`.
   */
  trails?: TrailConfig[];
  /**
   * Per-twin thumbnail URLs. The viewer shows a twin's thumbnail inside its
   * twin marker (a cluster badge keeps its count). Only `http(s)://` and
   * `data:image/` URLs reach a marker. Sent as a `thumbnails` message (CSV)
   * when the set changes.
   */
  thumbnails?: { twinId: string; url: string }[];
  /** Pre-import ghost markers: CSV `lat_e7,lon_e7,elev_milli` per line
   *  (degrees × 1e7 / mm in the project datum). Empty/omitted clears; each
   *  change replaces the whole set. No DB writes anywhere. */
  ghostMarkers?: string;
  /** Fly the camera to a geodetic point on ready (and whenever the target
   *  changes). Integer wire units per `flyToGeo` — degrees × 1e7,
   *  millimetres, thousandths. Project/Twin mode only. */
  flyTo?: Omit<FlyToGeoMessage, 'type'>;
  /** Select + frame this twin on ready (and whenever it changes). Declarative
   *  on purpose: a cross-route "Show in 3D" handoff arrives before the iframe
   *  boots, and the imperative `select()`/`focusTwin()` handle drops anything
   *  sent that early. Project mode only. */
  selectTwin?: string;
  /** Override the bevy-client WASM URL. Defaults to same-origin /bevy/ */
  bevyUrl?: string;
  /** Hide the built-in top-right reset-camera button — for hosts that render
   *  their own control cluster over the canvas (it collides at top-right). */
  hideResetButton?: boolean;
  /** Hide the built-in camera-controls button (3-mode switcher + tuning). Shown
   *  by default on every embed; opt out for a host that provides its own. */
  hideCameraControl?: boolean;
  /** CONTROLLED camera rig. Pass `cameraMode` (with the paired callbacks) to own
   *  the 3-mode switcher yourself — e.g. render it in a tool rail. When set, the
   *  built-in floating button is suppressed and the viewer is still driven from
   *  these values. Omit for the default UNCONTROLLED behaviour (internal state +
   *  floating button). */
  cameraMode?: CameraModeKey;
  onCameraModeChange?: (mode: CameraModeKey) => void;
  cameraValues?: CameraModeValues;
  onCameraValuesChange?: (values: CameraModeValues) => void;
  /** Which platform account's control plane the viewer resolves the org
   *  against. Forwarded as the viewer's `stamp` URL parameter. Omit only on a
   *  single-account deployment, where the viewer's default is correct. */
  platformAccountId?: string;
  /** Which TurboTwin cluster the viewer opens its sockets against, e.g.
   *  your instance URL. Forwarded as the viewer's `server` URL
   *  parameter. Omit to use the viewer bundle's own default — correct only
   *  when the host runs on that same cluster. */
  serverUrl?: string;
  /** Twin id -> display name, for the relationship-line hover tooltip.
   *  Defaults to the id. */
  nameOf?: (twinId: string) => string;
}

/**
 * Embeds the bevy-client WASM viewer in an iframe and communicates
 * via postMessage. The webclient owns auth, navigation, and UI panels;
 * Bevy owns the 3D canvas.
 */
const TwinViewerHost = forwardRef<TwinViewerHandle, TwinViewerHostProps>(
  (
    {
      token,
      orgId,
      projectId,
      mode = 'project',
      assetId,
      lodLevel,
      format,
      dtmi,
      twinId,
      onSelected,
      onNodeSelected,
      onError,
      onScreenshotCaptured,
      onReady,
      editTransform = false,
      onRenditionTransform,
      terrainStyle,
      gridVisible,
      units,
      tagMarkersVisible,
      geoPropertiesVisible,
      geoHighlight,
      tagOcclusion,
      tagMarkerLabelsVisible,
      tagMarkerDistanceScale,
      relationshipLinesVisible,
      relationshipTypeFilter,
      onTwinOrientation,
      authorMode = false,
      authorGizmo,
      onTwinTransform,
      onGroundPicked,
      onPendingTwinPlaced,
      onPointPicked,
      drawPath,
      alignSurface = false,
      pickPoint = false,
      measure,
      onMeasureChanged,
      sightline,
      onSightlineChanged,
      onPathProgress,
      onPathDrawn,
      onPathChanged,
      onContextMenu,
      onRelationshipClick,
      onRelationshipContextMenu,
      onGeoContextMenu,
      onPathSegmentContextMenu,
      onSurfaceAligned,
      onCameraMotionEnded,
      onActiveLod,
      onReplayClock,
      trails,
      thumbnails,
      ghostMarkers,
      flyTo,
      selectTwin,
      bevyUrl,
      hideResetButton = false,
      hideCameraControl = false,
      cameraMode: cameraModeProp,
      onCameraModeChange,
      cameraValues: cameraValuesProp,
      onCameraValuesChange,
      platformAccountId,
      serverUrl,
      nameOf = (twinId: string) => twinId,
    },
    ref,
  ) => {
    const iframeRef = useRef<HTMLIFrameElement>(null);
    // Hosts pass these as inline arrows / state-dependent useCallbacks, so they
    // change identity on every host render. Dispatch through a ref so the window
    // 'message' listener below is not re-registered — and the 30s boot timeout not
    // restarted (which made the timeout never fire during a busy import) — each time.
    const cbRef = useRef({
      onSelected,
      onNodeSelected,
      onError,
      onScreenshotCaptured,
      onReady,
      onRenditionTransform,
      onTwinOrientation,
      onTwinTransform,
      onGroundPicked,
      onPendingTwinPlaced,
      onPointPicked,
      onMeasureChanged,
      onSightlineChanged,
      onPathProgress,
      onPathDrawn,
      onPathChanged,
      onContextMenu,
      onRelationshipClick,
      onRelationshipContextMenu,
      onGeoContextMenu,
      onPathSegmentContextMenu,
      onSurfaceAligned,
      onCameraMotionEnded,
      onActiveLod,
      onReplayClock,
    });
    cbRef.current = {
      onSelected,
      onNodeSelected,
      onError,
      onScreenshotCaptured,
      onReady,
      onRenditionTransform,
      onTwinOrientation,
      onTwinTransform,
      onGroundPicked,
      onPendingTwinPlaced,
      onPointPicked,
      onMeasureChanged,
      onSightlineChanged,
      onPathProgress,
      onPathDrawn,
      onPathChanged,
      onContextMenu,
      onRelationshipClick,
      onRelationshipContextMenu,
      onGeoContextMenu,
      onPathSegmentContextMenu,
      onSurfaceAligned,
      onCameraMotionEnded,
      onActiveLod,
      onReplayClock,
    };
    const [ready, setReady] = useState(false);
    const [loading, setLoading] = useState(true);
    // `pathKey` of the path the viewer reported with its last `pathChanged`, the
    // path it shows; null once a `drawPath` or a finish replaced it.
    const viewerPathRef = useRef<string | null>(null);
    // --- level 14: correlated requests ---
    // requestId → the promise awaiting its `requestDone`. The entry is DELETED to
    // settle it, so a duplicate reply finds nothing — the same exactly-once shape
    // the viewer's own registry has. Refs, not state: nothing here renders.
    const pendingRequests = useRef(
      new Map<
        string,
        {
          resolve: (done: RequestDoneMessage) => void;
          reject: (err: Error) => void;
        }
      >(),
    );
    const requestSeq = useRef(0);
    // Level 40: requestId -> the `groundSampled` heights, posted just before
    // that request's `requestDone`, which `sampleGround` reads them at.
    const sampledGround = useRef(new Map<string, (number | null)[]>());
    // What the viewer reported in `ready`. 0 until then, which is also what a
    // pre-versioning viewer effectively reports.
    const viewerProtocol = useRef(0);
    // Camera rig: the 3-mode switcher (Free Look / Free Orbit / Walk) + per-mode
    // tuning. CONTROLLED when the host passes `cameraMode` (it renders the control
    // itself, e.g. in a tool rail); otherwise UNCONTROLLED — internal state,
    // localStorage-persisted, with a floating button over the canvas. Free Orbit
    // is the default rig. Either way the viewer is driven via `setCameraMode`
    // (see the effect below).
    const camControlled = cameraModeProp !== undefined;
    const [internalMode, setInternalMode] = useState<CameraModeKey>('freeOrbit');
    const [internalValues, setInternalValues] = useState<CameraModeValues>(() =>
      loadCameraValues(),
    );
    const cameraMode = cameraModeProp ?? internalMode;
    const cameraValues = cameraValuesProp ?? internalValues;
    const setCameraMode = useCallback(
      (m: CameraModeKey) => (onCameraModeChange ? onCameraModeChange(m) : setInternalMode(m)),
      [onCameraModeChange],
    );
    const setCameraValues = useCallback(
      (v: CameraModeValues) => {
        if (onCameraValuesChange) onCameraValuesChange(v);
        else {
          setInternalValues(v);
          saveCameraValues(v);
        }
      },
      [onCameraValuesChange],
    );
    // Startup progress, fed by the iframe's `boot` messages. `phase` drives the
    // label; `current`/`total` (bytes) give a determinate bar during download.
    const [bootPhase, setBootPhase] = useState<string | null>(null);
    const [bootCurrent, setBootCurrent] = useState(0);
    const [bootTotal, setBootTotal] = useState(0);
    // Relationship-line hover tooltip, driven by the viewer's `relationshipHover`
    // / `relationshipHoverEnd` messages. `x`/`y` are cursor CSS px within the
    // canvas; we anchor the tooltip there (the iframe fills this component's box).
    const [relHover, setRelHover] = useState<{
      sourceTwinId: string;
      targetTwinId: string;
      name: string;
      count: number;
      x: number;
      y: number;
    } | null>(null);

    const src = useMemo(() => {
      const base = bevyUrl || localBevyOverride() || '/bevy/index.html';
      const params: string[] = [];
      // Which platform account's control plane the viewer asks about the
      // signed-in org: bevy calls `get_org_info` on that account's platform
      // module. Accounts are co-hosted, so neither `serverUrl` nor the iframe's
      // own hostname can disambiguate them. Get this wrong and the viewer is told
      // "Organization not found" and silently falls back to a grid world with no
      // spatial origin — so a multi-account host must always pass it.
      if (platformAccountId) params.push(`stamp=${encodeURIComponent(platformAccountId)}`);
      // Same reasoning for the cluster: the iframe's hostname is this page's, so
      // without this the viewer falls back to its compiled default and a host on
      // another cluster silently reads a different database.
      if (serverUrl) params.push(`server=${encodeURIComponent(serverUrl)}`);
      // Forward bevy's debug/escape-hatch params. Its `url_param` reads the
      // IFRAME's own URL, so anything on the host page never reaches it unless
      // copied here — a param that isn't on this list silently does nothing when
      // set on the viewer URL, which looks exactly like the feature being broken.
      //
      // An ALLOWLIST, not a blanket copy: the host URL also carries routing and
      // (potentially) auth-adjacent params that have no business crossing into
      // the iframe.
      //
      // The string "0" is truthy in JS, so `?cascades=0` / `?msaa=0` forward
      // correctly; only a bare `?flag` with no value, which means nothing to
      // bevy, is dropped.
      // A cross-origin bevy build trusts only its own origin for postMessage
      // unless told ours: without `host=` it rejects our 'auth' and posts its
      // 'ready' to itself (bridge/mod.rs `trusted_parent_origin`).
      const bevyOrigin = new URL(base, window.location.href).origin;
      if (bevyOrigin !== window.location.origin)
        params.push(`host=${encodeURIComponent(window.location.origin)}`);
      const hostParams = new URLSearchParams(window.location.search);
      for (const key of BEVY_FORWARDED_PARAMS) {
        const v = hostParams.get(key);
        if (v) params.push(`${key}=${encodeURIComponent(v)}`);
      }
      if (params.length === 0) return base;
      const sep = base.includes('?') ? '&' : '?';
      return `${base}${sep}${params.join('&')}`;
    }, [bevyUrl, platformAccountId, serverUrl]);

    // Pin postMessage to the iframe's exact origin so a credential-bearing
    // 'auth' message is never delivered cross-origin, and so inbound messages
    // from any other window are rejected. Defaults to the webclient's own
    // origin for the same-origin /bevy/index.html.
    const expectedOrigin = new URL(src, window.location.href).origin;

    // Forward undo/redo chords from inside the viewer iframe to the host
    // window. Keyboard events never cross an iframe boundary, and after any
    // click in the 3D scene the focus lives in the iframe — so the host's
    // Ctrl+Z listener (useUndoHotkey) is unreachable exactly when the user is
    // editing. This forwards the raw KEY, not an undo message: the bridge
    // stays undo-free (Locked decision 8) and the host decides what the chord
    // means. A cross-origin viewer (bevyUrl override) throws on contentWindow
    // access — skip silently; undo stays reachable via the History panel.
    const forwardViewerKeys = useCallback(() => {
      const win = iframeRef.current?.contentWindow;
      if (!win) return;
      try {
        win.addEventListener('keydown', (ev: KeyboardEvent) => {
          if (!(ev.ctrlKey || ev.metaKey) || ev.key.toLowerCase() !== 'z') return;
          ev.preventDefault();
          window.dispatchEvent(
            new KeyboardEvent('keydown', {
              key: ev.key,
              ctrlKey: ev.ctrlKey,
              metaKey: ev.metaKey,
              shiftKey: ev.shiftKey,
            }),
          );
        });
      } catch {
        /* cross-origin viewer — no key forwarding */
      }
    }, []);

    const sendMessage = useCallback(
      (msg: CorrelatedInboundMessage) => {
        const iframe = iframeRef.current;
        if (!iframe?.contentWindow) return;
        iframe.contentWindow.postMessage(msg, expectedOrigin);
      },
      [expectedOrigin],
    );

    // Listen for messages from the iframe
    useEffect(() => {
      // Level 14: a viewer that went away can never answer, so every in-flight
      // request settles here rather than hanging its caller forever.
      const failPending = (why: string) => {
        const waiting = [...pendingRequests.current.values()];
        pendingRequests.current.clear();
        for (const { reject } of waiting) reject(new Error(`[Viewer3D] ${why}`));
      };
      const handler = (event: MessageEvent) => {
        // Only accept messages from the embedded viewer iframe.
        if (event.origin !== expectedOrigin) return;
        if (event.source !== iframeRef.current?.contentWindow) return;
        if (!event.data || typeof event.data !== 'object') return;
        const msg = event.data as OutboundMessage;

        switch (msg.type) {
          case 'ready':
            // A (re)loaded viewer has forgotten everything that was in flight.
            failPending('the viewer reloaded');
            viewerPathRef.current = null;
            viewerProtocol.current = msg.protocolVersion ?? 0;
            setReady(true);
            setLoading(false);
            break;
          case 'boot': {
            setBootPhase(msg.phase);
            const cur = msg.current ?? msg.loaded;
            if (typeof cur === 'number') setBootCurrent(cur);
            if (typeof msg.total === 'number') setBootTotal(msg.total);
            if (msg.phase === 'ready') setLoading(false);
            break;
          }
          case 'selected':
            cbRef.current.onSelected?.(msg.twinId);
            break;
          case 'nodeSelected':
            cbRef.current.onNodeSelected?.(msg.path);
            break;
          case 'screenshotCaptured':
            cbRef.current.onScreenshotCaptured?.(msg.dataUrl);
            break;
          case 'renditionTransform':
            cbRef.current.onRenditionTransform?.(msg);
            break;
          case 'twinOrientation':
            cbRef.current.onTwinOrientation?.(msg);
            break;
          case 'twinTransform':
            cbRef.current.onTwinTransform?.(msg);
            break;
          case 'groundPicked':
            cbRef.current.onGroundPicked?.(msg);
            break;
          case 'pointPicked':
            cbRef.current.onPointPicked?.(msg);
            break;
          case 'measureChanged':
            cbRef.current.onMeasureChanged?.(msg);
            break;
          case 'sightlineChanged':
            cbRef.current.onSightlineChanged?.(msg);
            break;
          case 'pathProgress':
            cbRef.current.onPathProgress?.(msg);
            break;
          case 'pendingTwinPlaced':
            cbRef.current.onPendingTwinPlaced?.(msg);
            break;
          case 'pathDrawn':
            // A finish clears the viewer's vertices: it shows no path any more.
            viewerPathRef.current = null;
            cbRef.current.onPathDrawn?.(msg);
            break;
          case 'pathChanged':
            viewerPathRef.current = pathKey(msg.kind, toOverlayCoords(msg.coords));
            cbRef.current.onPathChanged?.(msg);
            break;
          case 'contextMenu':
            cbRef.current.onContextMenu?.(msg);
            break;
          case 'surfaceAligned':
            cbRef.current.onSurfaceAligned?.(msg);
            break;
          case 'activeLod':
            cbRef.current.onActiveLod?.(msg);
            break;
          case 'replayClock':
            cbRef.current.onReplayClock?.(msg);
            break;
          case 'relationshipHover':
            setRelHover({
              sourceTwinId: msg.sourceTwinId,
              targetTwinId: msg.targetTwinId,
              name: msg.name,
              count: msg.count ?? 1,
              x: msg.x,
              y: msg.y,
            });
            break;
          case 'relationshipHoverEnd':
            setRelHover(null);
            break;
          case 'relationshipClicked':
            // Clear the hover tooltip — the properties window supersedes it — and
            // hand the click to the consumer to open the scoped relationship view.
            setRelHover(null);
            cbRef.current.onRelationshipClick?.(msg);
            break;
          case 'relationshipContextMenu':
            setRelHover(null);
            cbRef.current.onRelationshipContextMenu?.(msg);
            break;
          case 'geoContextMenu':
            cbRef.current.onGeoContextMenu?.(msg);
            break;
          case 'pathSegmentContextMenu':
            cbRef.current.onPathSegmentContextMenu?.(msg);
            break;
          case 'error':
            cbRef.current.onError?.(msg.message);
            break;
          // A continuous follow/orbit the host started ended on its own in the
          // viewer (the user took the camera). Route it so the host can clear its
          // "Stop following / Stop orbiting" state (#1356, level 34).
          case 'cameraMotionEnded':
            cbRef.current.onCameraMotionEnded?.(msg);
            break;
          // The protocol-defined REPLY to `getCameraPose`. Nothing in this repo
          // asks for a pose today, but SDK hosts embedding the same viewer do —
          // and warning about a message the contract defines inverts the point of
          // the `default` branch below.
          case 'cameraPose':
            break;
          // The protocol-11 completion ack for a camera verb the host tagged with
          // a `requestId`. Nothing here tags one yet — this host drives the camera
          // fire-and-forget — but SDK hosts running guided tours do, and the same
          // reasoning as `cameraPose` applies: warning about a message the
          // contract defines inverts the point of the `default` branch.
          case 'cameraVerbDone':
            break;
          // --- level 12: world→screen projection ---
          // The reply to `projectTwins`. Nothing in this host asks for screen
          // positions — it draws no overlay of its own — but SDK hosts that draw
          // their own labels do, and the same reasoning as `cameraPose` applies:
          // warning about a message the contract defines inverts the point of the
          // `default` branch below.
          case 'twinsProjected':
            break;
          // --- end level 12 ---
          // --- level 13: multi-select ---
          // The whole selection, posted whenever it changes. This host exposes a
          // single-twin `onSelected` (still fed by `selected`, still the primary),
          // so there is nothing to route it to yet — but it is contract-defined
          // and warning about it would invert the point of the `default` branch,
          // same as `cameraPose`. Add an `onSelectionChanged` callback here when a
          // consumer of this component actually needs the set.
          case 'selectionChanged':
            break;
          // --- end level 13 ---
          // --- level 14: request correlation ---
          // The completion of whatever `request()` posted with this id. Settling
          // by DELETING the entry is what makes a duplicate reply a no-op.
          case 'requestDone': {
            const waiter = pendingRequests.current.get(msg.requestId);
            if (waiter) {
              pendingRequests.current.delete(msg.requestId);
              waiter.resolve(msg);
            }
            break;
          }
          // --- end level 14 ---
          // Level 40: the heights a `sampleGround` asked for; its `requestDone`
          // follows and settles `sampleGround`. A superseded request was
          // already settled ('interrupted'), so its late heights are dropped.
          case 'groundSampled':
            if (msg.requestId && pendingRequests.current.has(msg.requestId)) {
              sampledGround.current.set(msg.requestId, msg.elevs);
            }
            break;
          // A message this build doesn't know is a VIEWER AHEAD OF THE HOST, not
          // noise: `surfaceAligned` was unroutable here for its whole first life
          // and every apply was silently discarded while the viewer logged
          // success. Say so instead of swallowing it.
          default:
            console.warn('[Viewer3D] unhandled viewer message', (msg as { type?: string }).type);
            break;
        }
      };

      window.addEventListener('message', handler);
      return () => {
        window.removeEventListener('message', handler);
        failPending('the viewer went away');
      };
    }, [expectedOrigin]);

    /** Post any inbound message with a fresh `requestId` and await its
     *  `requestDone`. See `TwinViewerHandle.request` for the contract. */
    const request = useCallback(
      (msg: InboundMessage): Promise<RequestDoneMessage> => {
        requestSeq.current += 1;
        const requestId = `req-${Date.now().toString(36)}-${requestSeq.current}`;
        sendMessage({ ...msg, requestId });
        if (viewerProtocol.current < 14) {
          // Pre-14 viewers ack nothing; waiting would hang the caller forever.
          return Promise.resolve({
            type: 'requestDone',
            requestId,
            requestType: msg.type,
            outcome: 'completed',
          });
        }
        return new Promise<RequestDoneMessage>((resolve, reject) => {
          pendingRequests.current.set(requestId, { resolve, reject });
        });
      },
      [sendMessage],
    );

    const snapToGround = useCallback(
      (twinId: string) => request({ type: 'snapToGround', twinId }),
      [request],
    );

    const sampleGround = useCallback(
      async (points: readonly { lat: number; lon: number }[], excludeTwinId?: string) => {
        const done = await request({
          type: 'sampleGround',
          // Integer wire units: the bridge drops a message with a float.
          points: points.map((p) => ({
            latE7: Math.round(p.lat * 1e7),
            lonE7: Math.round(p.lon * 1e7),
          })),
          ...(excludeTwinId && { excludeTwinId }),
        });
        const elevs = sampledGround.current.get(done.requestId);
        sampledGround.current.delete(done.requestId);
        if (done.outcome !== 'completed' || !elevs) {
          throw new Error(done.reason ?? `the viewer answered ${done.outcome}`);
        }
        return elevs;
      },
      [request],
    );

    const captureScreenshot = useCallback(
      (opts?: { width?: number; height?: number; fullScene?: boolean }) => {
        const msg: CaptureScreenshotMessage = { type: 'captureScreenshot' };
        // Only include keys that are actually set — integers only for
        // width/height (the bridge rejects floats on inbound numerics).
        if (opts?.width != null) msg.width = Math.round(opts.width);
        if (opts?.height != null) msg.height = Math.round(opts.height);
        if (opts?.fullScene != null) msg.fullScene = opts.fullScene;
        sendMessage(msg);
      },
      [sendMessage],
    );

    const replay = useCallback(
      (cmd: ReplayCommand) => {
        sendMessage({ type: 'replay', ...cmd });
      },
      [sendMessage],
    );

    const setTime = useCallback(
      (unixMillis: number) => {
        sendMessage({ type: 'setTime', unixMillis });
      },
      [sendMessage],
    );

    const focusTwin = useCallback(
      (twinId: string) => {
        sendMessage({ type: 'focus', twinId });
      },
      [sendMessage],
    );

    const select = useCallback(
      (twinId: string, opts?: { reveal?: boolean }) => {
        if (!opts?.reveal) sendMessage({ type: 'select', twinId });
        else if (viewerProtocol.current >= 26)
          sendMessage({ type: 'select', twinId, reveal: true });
        // A pre-26 viewer would ignore `reveal` and fly: select without moving.
        else sendMessage({ type: 'setSelection', twinIds: [twinId] });
      },
      [sendMessage],
    );

    const setPendingTwins = useCallback(
      (ids: string[], at?: PendingTwinPoint[]) => {
        sendMessage(at?.length ? { type: 'pendingTwins', ids, at } : { type: 'pendingTwins', ids });
      },
      [sendMessage],
    );

    const placePendingTwin = useCallback(
      (id: string, x: number, y: number) => {
        sendMessage({ type: 'placePendingTwin', id, x, y });
      },
      [sendMessage],
    );

    const frameScene = useCallback(() => {
      sendMessage({ type: 'frameScene' });
    }, [sendMessage]);

    const highlightNode = useCallback(
      (path: string) => {
        sendMessage({ type: 'highlightNode', path });
      },
      [sendMessage],
    );

    const setDof = useCallback(
      (clip: string, kind: 'position' | 'velocity', valueMilli: number) => {
        // Integer thousandths — the guest rejects float wire values (see protocol).
        sendMessage({ type: 'setDof', clip, kind, valueMilli: Math.round(valueMilli) });
      },
      [sendMessage],
    );

    const setTwinRelationships = useCallback(
      (twinId: string, shown: boolean) => {
        sendMessage({ type: 'setRelationships', twinId, shown });
      },
      [sendMessage],
    );

    // The last hidden set, replayed on `ready` below. The Timeline computes one as
    // soon as the core rows arrive — usually before the viewer has booted — and a
    // post into a page that is not listening yet is dropped, so the twins never hid.
    const hiddenTwinsRef = useRef<string[]>([]);
    const setHiddenTwins = useCallback(
      (twinIds: string[]) => {
        hiddenTwinsRef.current = twinIds;
        sendMessage({ type: 'setHiddenTwins', twinIds });
      },
      [sendMessage],
    );

    // The last local surface/layer toggle sets, by message type — replayed on
    // `ready` for the same reason as the hidden-twin set.
    const localVisibilityRef = useRef(
      new Map<string, SetSurfaceVisibilityMessage | SetLayerVisibilityMessage>(),
    );
    const sendLocalVisibility = useCallback(
      (msg: SetSurfaceVisibilityMessage | SetLayerVisibilityMessage) => {
        localVisibilityRef.current.set(msg.type, msg);
        sendMessage(msg);
      },
      [sendMessage],
    );
    const setSurfaceVisibility = useCallback(
      (hidden: number[], shown: number[]) =>
        sendLocalVisibility({ type: 'setSurfaceVisibility', hidden, shown }),
      [sendLocalVisibility],
    );
    const setLayerVisibility = useCallback(
      (hidden: number[], shown: number[], hiddenDefaults: DefaultSlotKind[] = []) =>
        sendLocalVisibility({ type: 'setLayerVisibility', hidden, shown, hiddenDefaults }),
      [sendLocalVisibility],
    );

    const setHighlightedTwins = useCallback(
      (twinIds: string[]) => {
        sendMessage({ type: 'setHighlightedTwins', twinIds });
      },
      [sendMessage],
    );

    // Integer milli fields only — the bridge silently drops any inbound message
    // carrying a fractional float (see protocol.ts), hence the per-field rounds.
    const orbitTwin = useCallback(
      (twinId: string, opts?: Omit<OrbitTwinMessage, 'type' | 'twinId'>) => {
        const msg: OrbitTwinMessage = { type: 'orbitTwin', twinId };
        if (opts?.rotateSpeedMilli != null)
          msg.rotateSpeedMilli = Math.round(opts.rotateSpeedMilli);
        if (opts?.distanceMilli != null) msg.distanceMilli = Math.round(opts.distanceMilli);
        if (opts?.pitchMilli != null) msg.pitchMilli = Math.round(opts.pitchMilli);
        sendMessage(msg);
      },
      [sendMessage],
    );

    const followTwin = useCallback(
      (twinId: string, opts?: Omit<FollowTwinMessage, 'type' | 'twinId'>) => {
        const msg: FollowTwinMessage = { type: 'followTwin', twinId };
        if (opts?.distanceMilli != null) msg.distanceMilli = Math.round(opts.distanceMilli);
        if (opts?.pitchMilli != null) msg.pitchMilli = Math.round(opts.pitchMilli);
        sendMessage(msg);
      },
      [sendMessage],
    );

    const stopCamera = useCallback(() => {
      sendMessage({ type: 'stopCamera' });
    }, [sendMessage]);

    const flyToGeo = useCallback(
      (opts: Omit<FlyToGeoMessage, 'type'>) => {
        const msg: FlyToGeoMessage = {
          type: 'flyToGeo',
          latE7: Math.round(opts.latE7),
          lonE7: Math.round(opts.lonE7),
          elevMilli: Math.round(opts.elevMilli),
        };
        if (opts.headingMilli != null) msg.headingMilli = Math.round(opts.headingMilli);
        if (opts.pitchMilli != null) msg.pitchMilli = Math.round(opts.pitchMilli);
        if (opts.rangeMilli != null) msg.rangeMilli = Math.round(opts.rangeMilli);
        if (opts.durationMillis != null) msg.durationMillis = Math.round(opts.durationMillis);
        sendMessage(msg);
      },
      [sendMessage],
    );

    const flyAlongPath = useCallback(
      (opts: Omit<FlyAlongPathMessage, 'type'>) => {
        const msg: FlyAlongPathMessage = {
          type: 'flyAlongPath',
          points: opts.points.map((p) => ({
            latE7: Math.round(p.latE7),
            lonE7: Math.round(p.lonE7),
            elevMilli: Math.round(p.elevMilli),
          })),
        };
        if (opts.durationMillis != null) msg.durationMillis = Math.round(opts.durationMillis);
        if (opts.requestId != null) msg.requestId = opts.requestId;
        if (opts.lookAt) msg.lookAt = opts.lookAt;
        sendMessage(msg);
      },
      [sendMessage],
    );

    const setPathPlayback = useCallback(
      (opts: Omit<SetPathPlaybackMessage, 'type'>) => {
        const msg: SetPathPlaybackMessage = {
          type: 'setPathPlayback',
          playing: opts.playing,
          reverse: opts.reverse,
        };
        if (opts.positionMilli != null)
          msg.positionMilli = Math.max(0, Math.round(opts.positionMilli));
        sendMessage(msg);
      },
      [sendMessage],
    );

    const lookAtGeo = useCallback(
      (opts: Omit<LookAtGeoMessage, 'type'>) => {
        const msg: LookAtGeoMessage = {
          type: 'lookAtGeo',
          latE7: Math.round(opts.latE7),
          lonE7: Math.round(opts.lonE7),
          elevMilli: Math.round(opts.elevMilli),
        };
        if (opts.durationMillis != null) msg.durationMillis = Math.round(opts.durationMillis);
        sendMessage(msg);
      },
      [sendMessage],
    );

    const supports = useCallback((level: number) => viewerProtocol.current >= level, []);

    useImperativeHandle(
      ref,
      () => ({
        captureScreenshot,
        replay,
        setTime,
        focusTwin,
        select,
        setPendingTwins,
        placePendingTwin,
        frameScene,
        highlightNode,
        setDof,
        setTwinRelationships,
        setHiddenTwins,
        setSurfaceVisibility,
        setLayerVisibility,
        setHighlightedTwins,
        orbitTwin,
        followTwin,
        stopCamera,
        flyToGeo,
        flyAlongPath,
        setPathPlayback,
        lookAtGeo,
        request,
        snapToGround,
        sampleGround,
        supports,
      }),
      [
        captureScreenshot,
        replay,
        setTime,
        focusTwin,
        select,
        setPendingTwins,
        placePendingTwin,
        frameScene,
        highlightNode,
        setDof,
        setTwinRelationships,
        setHiddenTwins,
        setSurfaceVisibility,
        setLayerVisibility,
        setHighlightedTwins,
        orbitTwin,
        followTwin,
        stopCamera,
        flyToGeo,
        flyAlongPath,
        setPathPlayback,
        lookAtGeo,
        request,
        snapToGround,
        sampleGround,
        supports,
      ],
    );

    // Send auth once ready
    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'auth', token, orgId, projectId });
    }, [ready, token, orgId, projectId, sendMessage]);

    // After the auth send above (effects run in order), so what a host posts
    // from onReady reaches a viewer that already has the project.
    useEffect(() => {
      if (ready) cbRef.current.onReady?.(viewerProtocol.current);
    }, [ready]);

    useEffect(() => {
      if (!ready || hiddenTwinsRef.current.length === 0) return;
      sendMessage({ type: 'setHiddenTwins', twinIds: hiddenTwinsRef.current });
    }, [ready, sendMessage]);

    useEffect(() => {
      if (!ready) return;
      for (const msg of localVisibilityRef.current.values()) sendMessage(msg);
    }, [ready, sendMessage]);

    // Send mode whenever it changes (after auth)
    useEffect(() => {
      if (!ready) return;
      const msg: ModeMessage = { type: 'mode', mode };
      if (mode === 'asset' && assetId != null) {
        msg.assetId = assetId;
        if (lodLevel != null) msg.lodLevel = lodLevel;
        if (format != null) msg.format = format;
      }
      if (mode === 'model' && dtmi) msg.dtmi = dtmi;
      if (mode === 'twin' && twinId) msg.twinId = twinId;
      sendMessage(msg);
    }, [ready, mode, assetId, lodLevel, format, dtmi, twinId, sendMessage]);

    // Push the gizmo edit toggle to the iframe whenever it changes.
    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'editTransform', enabled: editTransform });
    }, [ready, editTransform, sendMessage]);

    // Authoring mode (translate+rotate twin gizmo) — a separate toggle from the
    // asset-correction one above; the viewer keeps their targets disjoint.
    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'authorMode', enabled: authorMode, gizmo: authorGizmo });
    }, [ready, authorMode, authorGizmo, sendMessage]);

    // Terrain style (plain/terrain/satellite). Undefined = leave the viewer on
    // its own default rather than forcing one.
    useEffect(() => {
      if (!ready || !terrainStyle) return;
      sendMessage({ type: 'setTerrainStyle', style: terrainStyle });
    }, [ready, terrainStyle, sendMessage]);

    // Ground grid. Same rule as the style above: undefined leaves the viewer on
    // its own default (on), so a host that never sends this gets the grid.
    useEffect(() => {
      if (!ready || gridVisible === undefined) return;
      sendMessage({ type: 'setGridVisible', visible: gridVisible });
    }, [ready, gridVisible, sendMessage]);

    // Display units. Undefined leaves the viewer on metric; a pre-32 viewer drops it.
    useEffect(() => {
      if (!ready || !units) return;
      sendMessage({ type: 'setUnits', system: units });
    }, [ready, units, sendMessage]);

    // Tag markers. Same rule: undefined leaves the viewer on its default (on).
    useEffect(() => {
      if (!ready || tagMarkersVisible === undefined) return;
      sendMessage({ type: 'setTagMarkersVisible', visible: tagMarkersVisible });
    }, [ready, tagMarkersVisible, sendMessage]);

    // Geospatial properties. Same rule: undefined leaves the viewer on its default (on).
    useEffect(() => {
      if (!ready || geoPropertiesVisible === undefined) return;
      sendMessage({ type: 'setGeoPropertiesVisible', visible: geoPropertiesVisible });
    }, [ready, geoPropertiesVisible, sendMessage]);

    // Level 29: the host's geo highlight, one message per change.
    const geoHighlightJson =
      geoHighlight === undefined ? undefined : JSON.stringify(geoHighlightMessage(geoHighlight));
    useEffect(() => {
      if (!ready || geoHighlightJson === undefined) return;
      sendMessage(JSON.parse(geoHighlightJson) as SetGeoHighlightMessage);
    }, [ready, geoHighlightJson, sendMessage]);

    // Camera rig: drive the viewer with the selected mode + encoded params on
    // ready and whenever the mode/tuning changes. Runs whenever a control is
    // active — the host's (controlled) OR our floating one — and is skipped only
    // when the rig is fully unmanaged (host hid our panel and provides no
    // controlled values). The viewer applies params even when the mode is
    // unchanged, so a slider tweak re-sends and takes effect immediately.
    useEffect(() => {
      if (!ready || (!camControlled && hideCameraControl)) return;
      sendMessage({
        type: 'setCameraMode',
        mode: cameraMode,
        params: encodeParams(cameraMode, cameraValues),
      });
    }, [ready, camControlled, hideCameraControl, cameraMode, cameraValues, sendMessage]);

    useEffect(() => {
      if (!ready || tagOcclusion === undefined) return;
      sendMessage({ type: 'setTagMarkerOcclusion', mode: tagOcclusion });
    }, [ready, tagOcclusion, sendMessage]);

    // Level 17: marker labels + distance scale (the Unreal marker panel's other
    // two controls). Undefined leaves the viewer on its defaults (on, 1.0).
    useEffect(() => {
      if (!ready || tagMarkerLabelsVisible === undefined) return;
      sendMessage({ type: 'setTagMarkerLabelsVisible', visible: tagMarkerLabelsVisible });
    }, [ready, tagMarkerLabelsVisible, sendMessage]);

    useEffect(() => {
      if (!ready || tagMarkerDistanceScale === undefined) return;
      sendMessage({
        type: 'setTagMarkerDistanceScale',
        percent: Math.round(tagMarkerDistanceScale * 100),
      });
    }, [ready, tagMarkerDistanceScale, sendMessage]);

    // All-relationship lines. Undefined leaves the viewer on its default (off).
    useEffect(() => {
      if (!ready || relationshipLinesVisible === undefined) return;
      sendMessage({ type: 'setRelationshipLinesVisible', visible: relationshipLinesVisible });
    }, [ready, relationshipLinesVisible, sendMessage]);

    // Relationship lines by type (the Visibility "by type" filters). Keyed on the
    // sorted-joined set so a re-ordered same set doesn't resend. Undefined leaves
    // the viewer's filter untouched.
    const relTypeKey =
      relationshipTypeFilter === undefined
        ? undefined
        : [...relationshipTypeFilter].sort().join('\0');
    useEffect(() => {
      if (!ready || relationshipTypeFilter === undefined) return;
      sendMessage({ type: 'setRelationshipTypeFilter', types: relationshipTypeFilter });
      // eslint-disable-next-line react-hooks/exhaustive-deps
    }, [ready, relTypeKey, sendMessage]);

    // Path/area draw tool. JSON-keyed like `flyTo` below, so an identical object
    // literal from a re-render doesn't re-arm the tool — re-arming discards a
    // half-drawn path, and in edit mode reloads the original over the user's
    // moves. `enabled: false` is the deliberate way to discard.
    const drawPathJson = JSON.stringify({
      kind: drawPath?.kind ?? 'line',
      enabled: drawPath?.enabled ?? false,
      ...(drawPath?.mode === 'edit'
        ? { mode: 'edit' as const, coords: drawPath.coords ?? [] }
        : {}),
      ...(drawPath?.capture === 'camera' ? { capture: 'camera' as const } : {}),
    });
    // An edit of the very path the viewer last reported (`pathChanged`: the
    // host wrote it and passes it back) is not sent either: the viewer shows it
    // already, and re-arming would turn a new draw into an edit.
    useEffect(() => {
      if (!ready) return;
      const msg = JSON.parse(drawPathJson) as Omit<DrawPathMessage, 'type'>;
      const shown = viewerPathRef.current;
      if (
        shown &&
        msg.enabled &&
        msg.mode === 'edit' &&
        shown === pathKey(msg.kind, msg.coords ?? [])
      )
        return;
      viewerPathRef.current = null;
      sendMessage({ type: 'drawPath', ...msg });
    }, [ready, drawPathJson, sendMessage]);

    // Surface alignment tool — the viewer's `F4` state, driven from the host so a
    // panel button and the hotkey stay one switch.
    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'alignSurface', enabled: alignSurface });
    }, [ready, alignSurface, sendMessage]);

    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'pickPoint', enabled: pickPoint });
    }, [ready, pickPoint, sendMessage]);

    // Measure tool (level 33). JSON-keyed so an identical object literal from
    // a re-render is not sent again.
    // Nothing is sent until the host passes `measure`, nor to an older viewer;
    // dropping the prop after a send disarms.
    const measureJson = measure ? JSON.stringify(measure) : null;
    const measureSent = useRef(false);
    useEffect(() => {
      if (!ready || viewerProtocol.current < 33) return;
      if (!measureJson) {
        if (measureSent.current) sendMessage({ type: 'measure', enabled: false });
        measureSent.current = false;
        return;
      }
      measureSent.current = true;
      sendMessage({
        type: 'measure',
        ...(JSON.parse(measureJson) as Omit<MeasureMessage, 'type'>),
      });
    }, [ready, measureJson, sendMessage]);

    // Sightline picker (level 35), keyed and disarmed like `measure` above.
    const sightlineJson = sightline ? JSON.stringify(sightline) : null;
    const sightlineSent = useRef(false);
    useEffect(() => {
      if (!ready || viewerProtocol.current < 35) return;
      if (!sightlineJson) {
        if (sightlineSent.current)
          sendMessage({ type: 'sightline', enabled: false, reverse: false });
        sightlineSent.current = false;
        return;
      }
      sightlineSent.current = true;
      sendMessage({
        type: 'sightline',
        ...(JSON.parse(sightlineJson) as Omit<SightlineMessage, 'type'>),
      });
    }, [ready, sightlineJson, sendMessage]);

    // Per-twin thumbnail URLs (CSV) — re-sent only when the set actually changes.
    const thumbnailsCsv = useMemo(
      () => (thumbnails ?? []).map((t) => `${t.twinId},${t.url}`).join('\n'),
      [thumbnails],
    );
    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'thumbnails', data: thumbnailsCsv });
    }, [ready, thumbnailsCsv, sendMessage]);

    // Pre-import ghost markers — same declarative shape as thumbnails: sent on
    // the ready transition and on every change; each message replaces the set.
    useEffect(() => {
      if (!ready) return;
      sendMessage({ type: 'ghostMarkers', data: ghostMarkers ?? '' });
    }, [ready, ghostMarkers, sendMessage]);

    // Camera fly-to — fires on ready and when the target changes. JSON-keyed so
    // an identical object literal from a re-render doesn't re-yank the camera.
    const flyToJson = flyTo ? JSON.stringify(flyTo) : null;
    useEffect(() => {
      if (!ready || !flyToJson) return;
      sendMessage({
        type: 'flyToGeo',
        ...(JSON.parse(flyToJson) as Omit<FlyToGeoMessage, 'type'>),
      });
    }, [ready, flyToJson, sendMessage]);

    // Cross-route twin handoff — same ready-gated shape as `flyTo` above.
    //
    // `ready` is only the message-DELIVERY gate (before it, the iframe drops
    // what we post); it is emphatically not "the twins exist". The viewer sends
    // `Ready` from a bevy Startup system, i.e. before it has our auth token, so
    // at this moment its twin index is always empty. Getting the twin is the
    // viewer's job: `select` latches there until the entity spawns, and emits
    // the camera focus itself once it does — so no separate `focus` send here,
    // which would only arm the viewer's much shorter focus retry against an
    // index that cannot answer yet.
    useEffect(() => {
      if (!ready || !selectTwin) return;
      sendMessage({ type: 'select', twinId: selectTwin });
    }, [ready, selectTwin, sendMessage]);

    // Stage 1 — push trajectory trails. Only send changed entries (compare JSON)
    // so toggling one trail doesn't re-query the others; clear trails that left
    // the list. On the ready transition the prev-map is empty, so all current
    // trails (re)send after the iframe boots.
    const prevTrails = useRef<Map<string, string>>(new Map());
    useEffect(() => {
      if (!ready) return;
      const next = new Map<string, string>();
      for (const t of trails ?? []) {
        const json = JSON.stringify(t);
        next.set(t.trailId, json);
        if (prevTrails.current.get(t.trailId) !== json) {
          sendMessage({ type: 'trail', ...t });
        }
      }
      for (const id of prevTrails.current.keys()) {
        if (!next.has(id)) {
          sendMessage({
            type: 'trail',
            trailId: id,
            streamName: '', // empty = clear
            rangeMinutes: 0,
            intervalSec: 0,
            colorRgb: [0, 0, 0],
            nonce: 0,
          });
        }
      }
      prevTrails.current = next;
    }, [ready, trails, sendMessage]);

    // Timeout fallback — if the iframe sends neither `ready` nor any boot progress
    // for 30s. Each boot message (download bytes, compile, engine) restarts the
    // clock, so a slow download (9+ MB of wasm on a slow link) is not reported as
    // a failed init while it is still making progress.
    useEffect(() => {
      const timer = setTimeout(() => {
        if (!ready) {
          setLoading(false);
          cbRef.current.onError?.('Bevy viewer failed to initialize (timeout)');
        }
      }, 30000);
      return () => clearTimeout(timer);
    }, [ready, bootPhase, bootCurrent]);

    return (
      <Box sx={{ position: 'relative', width: '100%', height: '100%' }}>
        {loading && (
          <Box
            sx={{
              position: 'absolute',
              inset: 0,
              display: 'flex',
              flexDirection: 'column',
              alignItems: 'center',
              justifyContent: 'center',
              bgcolor: 'background.default',
              zIndex: 1,
            }}
          >
            {bootPhase === 'download' && bootTotal > 0 ? (
              <Box sx={{ width: 260, maxWidth: '70%' }}>
                <LinearProgress
                  variant="determinate"
                  value={Math.min(100, (bootCurrent / bootTotal) * 100)}
                />
              </Box>
            ) : (
              <CircularProgress size={48} />
            )}
            <Typography variant="body2" sx={{ mt: 2, color: 'text.secondary' }}>
              {bootLabel(bootPhase)}
            </Typography>
            {bootPhase === 'download' && bootTotal > 0 && (
              <Typography
                variant="caption"
                sx={{ mt: 0.5, color: 'text.disabled', fontFamily: 'monospace' }}
              >
                {fmtMB(bootCurrent)} / {fmtMB(bootTotal)}
              </Typography>
            )}
          </Box>
        )}
        <iframe
          ref={iframeRef}
          src={src}
          onLoad={forwardViewerKeys}
          title="TurboTwin 3D Viewer"
          style={{
            width: '100%',
            height: '100%',
            border: 'none',
            display: loading ? 'none' : 'block',
          }}
          // clipboard-write: the F3 panel's copy button. A same-origin viewer has
          // it by default; a cross-origin one (`bevyUrl`, `?bevy=`) only if
          // delegated here, else writeText is refused by the permissions policy.
          allow="cross-origin-isolated; clipboard-write"
        />
        {!loading && relHover && (
          <Box
            sx={{
              position: 'absolute',
              left: relHover.x + 14,
              top: relHover.y + 14,
              zIndex: 2,
              pointerEvents: 'none',
              maxWidth: 280,
              px: 1,
              py: 0.5,
              borderRadius: 1,
              bgcolor: 'rgba(20,20,24,0.92)',
              border: '1px solid',
              borderColor: 'rgba(255,255,255,0.15)',
              boxShadow: 3,
            }}
          >
            {relHover.count > 1 && (
              <Typography
                variant="caption"
                sx={{ display: 'block', color: 'grey.400', lineHeight: 1.3 }}
              >
                {relHover.count} relationships
              </Typography>
            )}
            <Typography
              variant="caption"
              sx={{ display: 'block', color: 'primary.light', fontWeight: 600, lineHeight: 1.3 }}
            >
              {/* A merged line names its representative relationship; "+N more"
                signals the others live behind a click. */}
              {relHover.name}
              {relHover.count > 1 ? ` · +${relHover.count - 1} more` : ''}
            </Typography>
            <Typography
              variant="caption"
              sx={{ display: 'block', color: 'grey.100', fontFamily: 'monospace', lineHeight: 1.3 }}
              title={`${relHover.sourceTwinId} → ${relHover.targetTwinId}`}
            >
              {nameOf(relHover.sourceTwinId)} → {nameOf(relHover.targetTwinId)}
            </Typography>
          </Box>
        )}
        {!loading && !camControlled && !hideCameraControl && (
          <Box
            sx={{
              position: 'absolute',
              top: 8,
              // Top-CENTER: the top-right corner is a crowded control cluster in
              // several embeds (dialog close, reset, per-view actions), so the
              // camera button lives centered to avoid overlapping them. A host that
              // controls the rig (`cameraMode` prop) renders its own control and
              // this floating one is suppressed.
              left: '50%',
              transform: 'translateX(-50%)',
              zIndex: 1,
            }}
          >
            <CameraControl
              mode={cameraMode}
              values={cameraValues}
              onModeChange={setCameraMode}
              onValuesChange={setCameraValues}
              units={units}
            />
          </Box>
        )}
        {!loading && !hideResetButton && (
          <Tooltip title="Fit to view" placement="left">
            <IconButton
              size="small"
              onClick={frameScene}
              sx={{
                position: 'absolute',
                top: 8,
                right: 8,
                zIndex: 1,
                bgcolor: 'background.paper',
                opacity: 0.85,
                '&:hover': { bgcolor: 'background.paper', opacity: 1 },
              }}
            >
              <ActionIcon.fitView fontSize="small" />
            </IconButton>
          </Tooltip>
        )}
      </Box>
    );
  },
);

TwinViewerHost.displayName = 'TwinViewerHost';

export default TwinViewerHost;
export { TwinViewerHost };

import React, { useCallback, useEffect, useMemo, useReducer, useRef, useState } from 'react';
import {
  Alert,
  Badge,
  Box,
  Button,
  Dialog,
  DialogActions,
  DialogContent,
  DialogContentText,
  DialogTitle,
  Divider,
  IconButton,
  ListItemIcon,
  ListItemText,
  Menu,
  MenuItem,
  Snackbar,
  TextField,
  ToggleButton,
  ToggleButtonGroup,
  Tooltip,
  Typography,
} from '@mui/material';
import ChevronRightIcon from '@mui/icons-material/ChevronRight';
import MapIcon from '@mui/icons-material/Map';
import VideocamIcon from '@mui/icons-material/Videocam';
import TwinViewerHost from './TwinViewerHost';
import { modelDisplayName } from './map/modelLabel';
import type { TrailConfig, TwinViewerHandle } from './TwinViewerHost';
import TerrainStyleToggle from './panels/TerrainStyleToggle';
import ViewerVisibilityPanel from './panels/ViewerVisibilityPanel';
import type { DisplayOpenSections } from './panels/DisplaySection';
import type { DefaultSlotKind, TerrainStyle, TagOcclusionMode } from './protocol';
import { ToolRail, ToolRailButton } from './ToolRail';
import { ActionIcon, ViewIcon } from './contentIcons';
import { useViewerHost } from './host';
import {
  GeoPropertyMenu,
  MenuHeader,
  MenuSubmenu,
  twinMenuItems,
  type MenuAction,
  type TwinMenuActions,
} from './TwinMenu';
import { useSnapMissDialog } from './SnapMissDialog';
import RelCreationPanel, { type RelCreationModeState } from './RelCreationPanel';
import DropHintOverlay from './DropHintOverlay';
import { relWizardOptions, wizardClick } from './relationshipTargets';
import { editTwinIdOf } from './editTwin';
import {
  closedCcwRing,
  driveVertices,
  geoMenuRows,
  geoShapeOf,
  groundSamplePoints,
  storedGeoValue,
  toOverlayCoords,
  snappedIfUnchanged,
  snappedCount,
  withoutPart,
  type GeoHighlight,
  type GeoProperty,
  type GeoValue,
  type GeoVertex,
  type SnapMissMode,
  type SnapRequest,
  type SnapTarget,
  batchSnapTargets,
  MAX_SNAP_BATCH_SHAPES,
  resolveSnapMisses,
  snappedPartsIfUnchanged,
} from './geoShape';
import {
  changeDraw,
  drawBarOf,
  drawLabel,
  drawOf,
  drawPathOf,
  pathWrite,
  rowDraw,
  writesPath,
  type GeoDraw,
} from './geoDraw';
import {
  DEFAULT_EYE_HEIGHT_M,
  cumulativeM,
  driveDurationMillis,
  lineOfSightPath,
} from './lineOfSight';
import { initSightline, loadSightlinePrefs, sightlineReducer } from './sightline';
import SightlinePanel from './SightlinePanel';
import { upsertProjectSurface } from './upsertProjectSurface';
import { useOptionalSubscription } from './useOptionalSubscription';

const TERRAIN_STYLE_STORAGE_KEY = 'tt-terrain-style';
// The Create relationship wizard's model tables. The webclient route already
// subscribes them; other hosts may not, so the wizard asks while it is open.
const REL_SCHEMA_QUERIES = [
  'SELECT * FROM dtdl_relationship',
  'SELECT * FROM dtdl_inheritance_chain',
];

function loadTerrainStyle(): TerrainStyle {
  const v = localStorage.getItem(TERRAIN_STYLE_STORAGE_KEY);
  return v === 'plain' || v === 'terrain' || v === 'satellite' ? v : 'satellite';
}

const TAG_MARKERS_STORAGE_KEY = 'tt-tag-markers';

function loadTagMarkersVisible(): boolean {
  return localStorage.getItem(TAG_MARKERS_STORAGE_KEY) !== 'off';
}

const GEO_PROPERTIES_STORAGE_KEY = 'tt-geo-properties';

function loadGeoPropertiesVisible(): boolean {
  return localStorage.getItem(GEO_PROPERTIES_STORAGE_KEY) !== 'off';
}

// Occlusion policy for those markers. Default 'terrain': on a mine site a
// marker floating over the hillside above its twin reads as a twin on the
// surface, and the same in reverse from a drift below.
const TAG_OCCLUSION_STORAGE_KEY = 'tt-tag-occlusion';

function loadTagOcclusion(): TagOcclusionMode {
  const v = localStorage.getItem(TAG_OCCLUSION_STORAGE_KEY);
  return v === 'none' || v === 'all' || v === 'terrain' ? v : 'terrain';
}

// The Unreal marker panel's other two controls (level 17). Labels default ON;
// distance scale 1.0 = the viewer's Far/Close bands as configured.
const TAG_LABELS_STORAGE_KEY = 'tt-tag-labels';
const TAG_DISTANCE_SCALE_STORAGE_KEY = 'tt-tag-distance-scale';

function loadTagMarkerLabelsVisible(): boolean {
  return localStorage.getItem(TAG_LABELS_STORAGE_KEY) !== 'off';
}

function loadTagMarkerDistanceScale(): number {
  const v = Number(localStorage.getItem(TAG_DISTANCE_SCALE_STORAGE_KEY));
  return v >= 0.1 && v <= 5 ? v : 1;
}

// The measure tool's prefs (polyline level 33, snap level 34). Read and written
// in try/catch: storage can throw (blocked site data, some private windows) and
// the page must not.
const MEASURE_POLYLINE_STORAGE_KEY = 'tt-measure-polyline';
const MEASURE_SNAP_STORAGE_KEY = 'tt-measure-snap';

function loadPref(key: string): string | null {
  try {
    return localStorage.getItem(key);
  } catch {
    return null;
  }
}

function savePref(key: string, value: string) {
  try {
    localStorage.setItem(key, value);
  } catch {
    // Not persisted; the choice still holds for this page.
  }
}

const MEASURE_TOOLTIP =
  'Measure: click two points for a distance. With multi-segment on, click to add points, ' +
  'the last point again to finish, the first to close an area. ' +
  'Shift inverts snapping while held, Delete removes the last point, Esc clears, a second Esc exits';

/** Marks a `placePendingTwin` round trip as "place an EXISTING twin" rather
 *  than "position a staged draft". The viewer echoes the id back verbatim in
 *  `pendingTwinPlaced`, so the prefix is how the reply is routed. Draft ids are
 *  `draft-N` (see `usePendingTwins`), so the two namespaces cannot collide. */
const PLACE_EXISTING_PREFIX = 'place:';

import type {
  GroundPickedMessage,
  PendingTwinPlacedMessage,
  PointPickedMessage,
  MeasureChangedMessage,
  PathDrawnMessage,
  PathChangedMessage,
  PathDrawMode,
  PathKind,
  RenditionTransformMessage,
  RelationshipClickedMessage,
  RelationshipContextMenuMessage,
  GeoContextMenuMessage,
  PathSegmentContextMenuMessage,
  RelationshipClickedMember,
  ReplayClockMessage,
  SurfaceAlignedMessage,
  TwinOrientationMessage,
  TwinTransformMessage,
  UnitSystem,
} from './protocol';
import { fmtArea, fmtElevation, fmtLength } from './units';
import { measureHint, sizeReadout, type MeasureMode } from './measureStrip';
import LayersWidget from './panels/LayersWidget';
import { CAMERA_MODE_ICON, CameraPanel } from './panels/CameraControl';
import {
  CAMERA_MODE_LABEL,
  loadCameraValues,
  saveCameraValues,
  type CameraModeKey,
  type CameraModeValues,
} from './cameraModes';
import TrajectoryPanel from './panels/TrajectoryPanel';
import { useDynamicTwins } from './trajectoryData';
import TimeMachineBar from './panels/TimeMachineBar';
import TimelinePanel from './panels/TimelinePanel';
import { usePlannedTwins, useTimeline } from './plannedTwins';
import { fmtDay } from './timelineHidden';
import PendingTwinsPanel from './panels/PendingTwinsPanel';
import { usePendingTwins, type PendingTwinsController } from './usePendingTwins';
import { pendingTwinPoints } from './pendingTwinPoints';
import { DbConnection as CoreDbConnection } from '@turbotwin/sdk/generated/core';
import type { ProjectSurface } from '@turbotwin/sdk/generated/core';

/** A built-in tool the host can hide from the rail. */
/** Host overlay id for the hovered surface footprint (one at a time). */
const FOOTPRINT_HOVER_OVERLAY = 'surface-footprint-hover';

export type ViewerBuiltInPanel =
  | 'layers'
  | 'trajectories'
  | 'ground'
  /** The Display panel (markers, geospatial shapes, relationships, grid). */
  | 'visibility'
  | 'timeline'
  | 'camera'
  | 'measure'
  | 'sightline';

/** An extra entry in the twin right-click menu. */
export interface ViewerContextMenuItem {
  /** Stable key; also the React key. */
  id: string;
  label: React.ReactNode;
  icon?: React.ReactNode;
  /** Shown greyed out. */
  disabled?: boolean;
  /** Return false to keep the entry out of the menu for this twin. */
  visible?: (twinId: string) => boolean;
  /** The menu closes itself first, then calls this. */
  onSelect: (twinId: string) => void;
}

export interface ViewerPageProps {
  /** Auth token for the viewer iframe. The host mints and refreshes it. */
  token: string;
  /** Org the viewer resolves the scene against. */
  orgId: string;
  /** Project the viewer loads. */
  projectId: string;
  /** Which platform account's control plane resolves the org — see
   *  `TwinViewerHost`. Omit on a single-account deployment. */
  platformAccountId?: string;
  /** Override the viewer WASM URL. Defaults to same-origin `/bevy/`. */
  bevyUrl?: string;
  /** The user's display units. Sent to the viewer as `setUnits` once it is up
   *  and on every change, and used by the camera sliders and save toasts.
   *  Values on the wire and in tables stay metric. Omit for metric. */
  units?: UnitSystem;
  /** Flip the host's units preference: shows an m / ft switch in the measure
   *  readout (it shows `units`). Omit and the switch is hidden. */
  onUnitsChange?: (u: UnitSystem) => void;

  // ── extension slots ────────────────────────────────────────────────────
  /** The HOST's own tool rail: a second rail directly below the built-in one,
   *  separated by a divider, that the embedding app fills with its own tools.
   *  Build the buttons with the exported `ToolRailButton` and they match the
   *  built-ins exactly. Omit and the rail is the built-ins alone. */
  hostRail?: React.ReactNode;
  /** Small caption above the host rail, e.g. your product's name. Only shown
   *  when `hostRail` is set. */
  hostRailLabel?: string;
  /** Extra panels in the flyout column, alongside the built-in ones. Render
   *  them the way the built-ins do — mounted always, visible on your own
   *  state — so their subscriptions survive a close/reopen. */
  sidePanels?: React.ReactNode;
  /** Anything absolutely positioned over the canvas (floating buttons, your own
   *  dialogs). Rendered inside the viewport box, which is `position: relative`. */
  overlays?: React.ReactNode;
  /** Extra entries appended to the twin right-click menu. */
  contextMenuItems?: ViewerContextMenuItem[];
  /** Offer "Duplicate" in the twin menu (writers only); the host runs its own
   *  duplicate flow (new-id dialog, reducer). Omit to leave the entry out. */
  onDuplicateTwin?: (twinId: string) => void;
  /** Built-in rail tools to leave out entirely. */
  hidePanels?: ViewerBuiltInPanel[];
  /** Render the host's own twin-details surface for the selected twin. Omit and
   *  selecting a twin only highlights it.
   *
   *  `scopedRelationshipId` is set (as the row's 64-bit id) when the surface was
   *  opened by clicking a relationship LINE in the 3D view rather than by
   *  selecting a twin — the host should render the details scoped to that
   *  relationship instance (the same scoped view the graph shows on an edge tap).
   *  `onScopedRelationshipIdChange` lets the surface clear or change that scope
   *  (e.g. the user switches tabs). Both are absent on an ordinary twin
   *  selection. */
  renderTwinDetails?: (args: {
    twinId: string;
    open: boolean;
    onClose: () => void;
    scopedRelationshipId: bigint | null;
    onScopedRelationshipIdChange: (id: bigint | null) => void;
  }) => React.ReactNode;

  // ── host wiring ────────────────────────────────────────────────────────
  /** The viewer handle, for hosts that drive the camera from outside (agent
   *  commands, a screenshot dialog). Same object the page uses. */
  viewerRef?: React.MutableRefObject<TwinViewerHandle | null>;
  /** Fires on every selection change (viewer click or context menu). */
  onTwinSelected?: (twinId: string) => void;
  /** Select + fly to this twin once, as soon as the viewer is up. For a
   *  cross-route "show me this in 3D" hand-off: the iframe drops messages sent
   *  before it boots, so this goes in as a prop, not an imperative call. */
  selectTwinId?: string | null;
  /** Latest `screenshotCaptured` frame, relayed for a host render/export flow. */
  onScreenshotCaptured?: (dataUrl: string) => void;
  /** Passed to `TwinViewerHost`: the viewer announced `ready`. */
  onReady?: (protocolVersion: number) => void;
  /** dataTransfer MIME types the viewport accepts as drops. Omit and
   *  drag-to-place is off — the *sources* are the host's own widgets, so only
   *  the host knows what it writes. `model` stages a draft twin from
   *  `{ dtmi, name }`; `twinId` places an existing twin from `{ twinId }`. */
  dragMimes?: { model: string; twinId: string };
  /** What the in-flight drop does, shown after "Drop" on the drag overlay.
   *  Only the host knows what its payload means (a model stages a draft; an
   *  existing twin moves, gets its first location or its rest pose by its
   *  location mode). Omit for the model wording. */
  dragHint?: React.ReactNode;
  /** Every geospatial property of the twin's model (all six kinds), each with
   *  its vertex count (null = not set). What the context menu's geospatial
   *  entry offers. Omit and that entry is never offered. */
  geoPropertiesFor?: (twinId: string) => GeoProperty[];
  /** A Point row of the Geospatial submenu: the host arms its own location
   *  pick for that property (typically `pickPoint`, answered in `onPointPicked`)
   *  and writes it. Omit and Point rows are listed disabled, as before. */
  onPickGeoPoint?: (twinId: string, prop: GeoProperty) => void;
  /** "Remove part N" of a Multi* property, in the Geospatial submenu (a part
   *  row's delete button) and the shape menu: the host removes it (e.g. a
   *  write that first moves its own armed edit or pick of a later part). Omit
   *  and the page writes the value without that part itself. */
  onRemoveGeoPart?: (twinId: string, prop: GeoProperty, part: number) => void;
  /** "Delete value" of a set single-shape or Point property, in the
   *  Geospatial submenu and the shape menu: the host deletes the value
   *  (e.g. the `delete_twin_property` reducer). Omit and neither menu offers it. */
  onDeleteGeoValue?: (twinId: string, prop: GeoProperty) => void;
  /** A batch "Snap to ground" an agent asked for (`SnapRequest`). A new `id`
   *  runs once, when the viewer can sample the ground (level 40): the user
   *  confirms, every shape is sampled in turn, one miss question covers the
   *  batch, and each property is written through the user's own connection.
   *  A summary toast reports it. */
  snapRequest?: SnapRequest | null;
  /** The pointer entered (`on`) or left a row of the Geospatial submenu: a
   *  property row stands for the property (`part` null), a nested part row
   *  for that part (`GeoMenuRemoves.onHover`). A host lights it in its other
   *  views. Optional. */
  onGeoHover?: (twinId: string, propertyName: string, part: number | null, on: boolean) => void;
  /** Controlled: the geospatial property or part the viewer lights in the
   *  hover colour (`setGeoHighlight`, level 29), e.g. the host's
   *  `onGeoHover` target from any of its views; null = none. Omit and the
   *  page lights its own Geospatial menu row's target. */
  geoHighlight?: GeoHighlight | null;
  /** Surface a message to the user. Defaults to the page's own snackbar. */
  onNotify?: (message: string, severity: 'success' | 'error') => void;
  /** Arm the pick-point tool: while true, a left click answers `onPointPicked`
   *  with the snapped WGS84 coordinate instead of selecting a twin. */
  pickPoint?: boolean;
  onPointPicked?: (msg: PointPickedMessage) => void;
  /** Fires with the twins whose relationship lines are shown (the Display
   *  panel's custom list) whenever it changes, so a host surface such as a
   *  twin list can offer "Hide relationships" for the ones already shown. */
  onRelationshipTwinsChange?: (twinIds: ReadonlySet<string>) => void;
  /** A right-click on a relationship line, with `x`/`y` in VIEWPORT px (ready
   *  to anchor a body-portaled menu). The page has no relationship menu of its
   *  own: omit and the right-click does nothing. */
  onRelationshipContextMenu?: (msg: RelationshipContextMenuMessage) => void;
  /** A right-click on a drawn geospatial shape (level 28), with `x`/`y` in
   *  VIEWPORT px. When set the host owns that menu and the page renders
   *  none. Omit and the page renders `GeoPropertyMenu` itself, from
   *  `geoPropertiesFor` (the Geospatial submenu's row for that shape, which
   *  arms exactly as the submenu does; a Multi* part's Edit edits that part,
   *  Remove part writes the value without it), and Properties opens the
   *  twin's details. Without `geoPropertiesFor` it shows nothing. */
  onGeoContextMenu?: (msg: GeoContextMenuMessage) => void;
  /** A right-click on a midpoint or vertex handle while the draw tool edits a
   *  closed line (level 31), with `x`/`y` in VIEWPORT px: the host offers
   *  "Open here" for that segment. Without it the click does nothing. */
  onPathSegmentContextMenu?: (msg: PathSegmentContextMenuMessage) => void;
  /** A "Create relationship" wizard the HOST runs, for a host that shares one
   *  wizard across several views (pick the target in whichever view shows it).
   *  When set, the page renders no wizard panel of its own: the twin menu's
   *  "Create relationship" calls `onStart`, the scene marks `mode`'s source and,
   *  while a target is picked, pulses `validTargets` and ghosts the rest, and a
   *  click on a valid target calls `onPick` instead of selecting it. In preview
   *  the source and the picked target are both outlined. Omit and the page runs
   *  its own wizard, as before. */
  relationshipWizard?: {
    mode: RelCreationModeState | null;
    validTargets: ReadonlySet<string>;
    onStart: (twinId: string) => void;
    onPick: (twinId: string) => void;
  };
  /** A Move & rotate edit twin the HOST owns, for a host that edits the same
   *  twin in several views (a map editor next to the viewer). When set, the
   *  gizmo's author mode follows `twinId` (null = not editing), and the twin
   *  menu's "Move & rotate" / "Stop editing" call `onChange` with the twin or
   *  null instead of toggling the page's own state. The host keeps the twin
   *  selected in the viewer (`viewerRef.select`), since the gizmo attaches to
   *  the viewer's selection; the menu entry selects it itself, as before. Omit
   *  and the page owns edit mode, as before. */
  editTwin?: {
    twinId: string | null;
    onChange: (twinId: string | null) => void;
  };
  /** The Display panel's relationship TYPE filter, owned by the HOST, for a
   *  host whose other views draw the same types (a map). Controlled when
   *  present: the panel shows `types` (the enabled relationship names, empty =
   *  none), and its All / None / type picks call `onChange` with the new set,
   *  only on those user picks. Omit and the page keeps the filter itself. */
  relationshipTypeFilter?: {
    types: ReadonlySet<string>;
    onChange: (types: ReadonlySet<string>) => void;
  };
  /** A draft-twin list the HOST owns, for a host whose other views take drops
   *  too (a map, a graph): pass the host's `usePendingTwins` result. When set,
   *  the viewer stages its drops there, shows every draft as a placeholder (at
   *  its position when it has one) and renders no draft panel of its own: the
   *  host renders `PendingTwinsPanel`, and moves the camera on its `onFocus`.
   *  Omit and the page keeps its own drafts and panel, as before. */
  pendingTwins?: PendingTwinsController;
  /** The draw tool's target, owned by the HOST, for a host that runs one geo
   *  edit across several views. Controlled when present (`null` = put away):
   *  the Geospatial submenu, the Cancel / Finish bar, the other tools that put
   *  it away and the disarm after a saved finish all call `onDrawChange`, and
   *  the page keeps no draw state of its own. Omit and the page owns it, as
   *  before (`onDrawChange` then only notifies). */
  draw?: GeoDraw | null;
  onDrawChange?: (draw: GeoDraw | null) => void;
  /** `false`: the HOST renders the draw tool's bar, for a host whose one geo
   *  edit shows in several views (one bar for all of them). With a level 27
   *  viewer each gesture is already written, so that bar's one button, Done,
   *  only puts the controlled `draw` away; against an older viewer its Finish
   *  sends `finishDrawPath` through `viewerRef` and its Cancel discards. A
   *  footprint draw keeps the page's own bar. Default `true`, as before. */
  drawBar?: boolean;
  /** Level 27: after every completed gesture of the draw tool (a drag end, a
   *  removal; in new mode each click once the path is valid). The page writes
   *  the property each time, exactly as on a finish but without putting the
   *  tool away, so every client follows the edit live; this notifies the host
   *  once that write is sent, `written` settling with it (a host that follows
   *  the property's row holds older echoes until then). A footprint draw is
   *  not written per gesture. */
  onPathChanged?: (msg: PathChangedMessage, written: Promise<void>) => void;
  /** Level 33: every `measureChanged` of the built-in Measure tool (metres). */
  onMeasureChanged?: (msg: MeasureChangedMessage) => void;
  /** Show the page's own measure readout strip (bottom centre). `false` for a
   *  host that renders its own from `onMeasureChanged`. Default `true`. */
  measureReadout?: boolean;
}

/** One twin in the context menu — the marker itself, or a cluster member. Its
 *  editability drives the "Move & rotate" / "Snap to ground" greying. Matches
 *  the viewer's `ContextMenuMember`. */
type CtxTwin = { twinId: string; editable: boolean; notEditableReason?: string };

/** A cluster's twins bucketed by model, so a big mixed cluster's menu lists a
 *  few model groups instead of every twin. Only used when the cluster spans more
 *  than one model (single-model clusters skip straight to the twin list). */
type ModelGroup = { dtmi: string; label: string; twins: CtxTwin[] };

const ViewerPage: React.FC<ViewerPageProps> = ({
  token,
  orgId,
  projectId,
  platformAccountId,
  bevyUrl,
  units,
  onUnitsChange,
  hostRail,
  hostRailLabel,
  sidePanels,
  overlays,
  contextMenuItems,
  onDuplicateTwin,
  hidePanels,
  renderTwinDetails,
  viewerRef: viewerRefProp,
  onTwinSelected,
  selectTwinId,
  onScreenshotCaptured,
  onReady: hostOnReady,
  dragMimes,
  dragHint,
  geoPropertiesFor,
  onPickGeoPoint,
  onRemoveGeoPart,
  onDeleteGeoValue,
  snapRequest,
  onGeoHover,
  geoHighlight: hostGeoHighlight,
  onNotify,
  pickPoint,
  onPointPicked,
  onRelationshipTwinsChange,
  onRelationshipContextMenu,
  onGeoContextMenu,
  onPathSegmentContextMenu,
  relationshipWizard,
  editTwin: hostEdit,
  relationshipTypeFilter: hostTypeFilter,
  pendingTwins: hostDrafts,
  draw: hostDraw,
  onDrawChange,
  drawBar = true,
  onPathChanged,
  onMeasureChanged,
  measureReadout = true,
}) => {
  const { coreConn, nameOf = (id: string) => id, assetConn, canEdit = false } = useViewerHost();
  const client = coreConn;
  const db = coreConn?.db;
  const hidden = useMemo(() => new Set(hidePanels ?? []), [hidePanels]);
  const labelWithId = useCallback(
    (twinId: string) => {
      const name = nameOf(twinId);
      return name === twinId ? twinId : `${name} (${twinId})`;
    },
    [nameOf],
  );

  const [selectedTwinId, setSelectedTwinId] = useState<string | null>(null);
  // The page's own Geospatial menu row under the pointer, lit when the host
  // does not control `geoHighlight`.
  const [ownGeoHighlight, setOwnGeoHighlight] = useState<GeoHighlight | null>(null);
  const geoHighlight = hostGeoHighlight !== undefined ? hostGeoHighlight : ownGeoHighlight;
  // When the details surface was opened by clicking a relationship LINE in the
  // 3D view (not by selecting a twin), this holds that relationship's 64-bit id
  // so `renderTwinDetails` can render scoped to the instance — the same scoped
  // view the graph shows on an edge tap. Null for an ordinary twin selection.
  const [scopedRelationshipId, setScopedRelationshipId] = useState<bigint | null>(null);
  // Camera rig state, owned here so its control can live in the left tool rail
  // (below) rather than floating over the canvas. Passed down to TwinViewer3D as
  // a CONTROLLED rig (which then suppresses its own floating button).
  const [cameraMode, setCameraMode] = useState<CameraModeKey>('freeOrbit');
  const [cameraValues, setCameraValues] = useState<CameraModeValues>(() => loadCameraValues());
  const onCameraValuesChange = useCallback((v: CameraModeValues) => {
    setCameraValues(v);
    saveCameraValues(v);
  }, []);

  const [drawerOpen, setDrawerOpen] = useState(false);
  // Left tool rail — which tool's flyout is open. Exclusive (one panel at a
  // time), all closed by default: the panels used to sit permanently stacked
  // in the top-left corner, on top of each other.
  const [activeTool, setActiveTool] = useState<
    'layers' | 'trajectories' | 'ground' | 'visibility' | 'timeline' | 'camera' | null
  >(null);
  const toggleTool = useCallback(
    (tool: 'layers' | 'trajectories' | 'ground' | 'visibility' | 'timeline' | 'camera') =>
      setActiveTool((cur) => (cur === tool ? null : tool)),
    [],
  );
  const closeTool = useCallback(() => setActiveTool(null), []);
  // Measure tool (level 33): the top-right toggle arms it, the strip shows the
  // viewer's `measureChanged`. The button waits for a viewer that speaks 33.
  const [viewerLevel, setViewerLevel] = useState(0);
  const [measuring, setMeasuring] = useState(false);
  const [measurement, setMeasurement] = useState<MeasureChangedMessage | null>(null);
  const [measurePolyline, setMeasurePolyline] = useState(
    () => loadPref(MEASURE_POLYLINE_STORAGE_KEY) === 'on',
  );
  // On unless turned off; a viewer below 34 ignores `snap` and keeps snapping.
  const [measureSnap, setMeasureSnap] = useState(
    () => loadPref(MEASURE_SNAP_STORAGE_KEY) !== 'off',
  );
  const canMeasure = !hidden.has('measure') && viewerLevel >= 33;
  // Points / Size tabs (level 35, plan MEASURE-SIZE-MODE Locked decision 6).
  // Below 35 the Size tab is hidden and the viewer stays in Points.
  const [measureModePick, setMeasureModePick] = useState<MeasureMode>('points');
  const measureMode: MeasureMode = viewerLevel >= 35 ? measureModePick : 'points';
  const sizeFields = measureMode === 'size' ? sizeReadout(measurement, units) : null;
  // Sightline (level 35): the stage button left of Measure arms the viewer's
  // start picker; the strip drives the path flight (SightlinePanel).
  const [sightline, sightlineDispatch] = useReducer(sightlineReducer, undefined, () =>
    initSightline(loadSightlinePrefs()),
  );
  const canSightline = !hidden.has('sightline') && viewerLevel >= 35;
  const sightlinePickingRef = useRef(false);
  sightlinePickingRef.current = sightline.armed && sightline.picking;
  const onReady = useCallback(
    (level: number) => {
      setViewerLevel(level);
      hostOnReady?.(level);
    },
    [hostOnReady],
  );
  // The rail's fold state, lifted so the camera mode indicator can open it.
  const [railOpen, setRailOpen] = useState(false);
  // Lifted from TrajectoryPanel: the rail also needs the count, to hide the
  // trajectories button on projects with no Dynamic twins.
  const movingTwins = useDynamicTwins();
  // Lifted for the same reason as movingTwins: the rail hides the Timeline
  // button on projects where nothing carries a plannedStart.
  const plannedTwins = usePlannedTwins();
  const timeline = useTimeline(plannedTwins, `${orgId}/${projectId}`);
  const [trails, setTrails] = useState<TrailConfig[]>([]);
  const [replayClock, setReplayClock] = useState<ReplayClockMessage | null>(null);
  // Shared temporal window — the trajectory trails and the replay time machine
  // use the SAME range so you set it once.
  const [rangeMinutes, setRangeMinutes] = useState(180);
  // Ground styling (plain/terrain/satellite) — per-browser preference.
  const [terrainStyle, setTerrainStyle] = useState<TerrainStyle>(loadTerrainStyle);
  // Default off. Not persisted: the grid is a
  // per-look-around choice, unlike the map type.
  const [gridVisible, setGridVisible] = useState(false);
  // Tag markers (billboards over located asset-less twins) — per-browser
  // preference like the map type; viewer default is on.
  const [tagMarkersVisible, setTagMarkersVisible] = useState<boolean>(loadTagMarkersVisible);
  const [geoPropertiesVisible, setGeoPropertiesVisible] =
    useState<boolean>(loadGeoPropertiesVisible);
  const [tagOcclusion, setTagOcclusion] = useState<TagOcclusionMode>(loadTagOcclusion);
  const [tagMarkerLabelsVisible, setTagMarkerLabelsVisible] = useState<boolean>(
    loadTagMarkerLabelsVisible,
  );
  const [tagMarkerDistanceScale, setTagMarkerDistanceScale] = useState<number>(
    loadTagMarkerDistanceScale,
  );
  // Display panel sections folded open. Kept here, not in the panel: the
  // flyout unmounts on every close. Not stored: folded on every page load.
  const [displayOpen, setDisplayOpen] = useState<DisplayOpenSections>({});
  // Display panel Reset: every section but Relationships (shared with the map
  // through the host's filter, with its own All / None) back to its default.
  const resetDisplay = useCallback(() => {
    for (const key of [
      TAG_MARKERS_STORAGE_KEY,
      TAG_OCCLUSION_STORAGE_KEY,
      TAG_LABELS_STORAGE_KEY,
      TAG_DISTANCE_SCALE_STORAGE_KEY,
      GEO_PROPERTIES_STORAGE_KEY,
    ])
      localStorage.removeItem(key);
    setGridVisible(false);
    setTagMarkersVisible(loadTagMarkersVisible());
    setGeoPropertiesVisible(loadGeoPropertiesVisible());
    setTagOcclusion(loadTagOcclusion());
    setTagMarkerLabelsVisible(loadTagMarkerLabelsVisible());
    setTagMarkerDistanceScale(loadTagMarkerDistanceScale());
  }, []);
  const viewerRef = useRef<TwinViewerHandle | null>(null);
  // Twins whose relationship lines are currently shown (per-twin toggle from the
  // menu) — the "custom" filters; the viewer holds the matching Bevy set.
  const [relationshipTwins, setRelationshipTwins] = useState<Set<string>>(() => new Set());
  // The ONE path that shows/hides a twin's relationship lines: it keeps the
  // Display panel's custom list and the viewer's set in step. The context
  // menu, the panel's remove button and the host's handle all go through here.
  const setTwinRelationshipsShown = useCallback((twinId: string, shown: boolean) => {
    setRelationshipTwins((prev) => {
      if (prev.has(twinId) === shown) return prev;
      const next = new Set(prev);
      if (shown) next.add(twinId);
      else next.delete(twinId);
      viewerRef.current?.setTwinRelationships(twinId, shown);
      return next;
    });
  }, []);
  useEffect(
    () => onRelationshipTwinsChange?.(relationshipTwins),
    [relationshipTwins, onRelationshipTwinsChange],
  );
  // The host may want the same handle (agent-driven camera, a screenshot
  // dialog). Published through a callback ref into the host's own ref object
  // rather than by USING the host's ref here: our `viewerRef` must stay one
  // stable object for the life of the page, or every callback that reads it
  // needs it as a dependency and goes stale the first time the prop changes.
  // The host's copy routes `setTwinRelationships` through the page state, so a
  // host-driven "Show relationships" (the twin list's context menu) lands in
  // the Display panel the same way the viewer's own menu does.
  const attachViewer = useCallback(
    (handle: TwinViewerHandle | null) => {
      viewerRef.current = handle;
      if (viewerRefProp) {
        viewerRefProp.current = handle && {
          ...handle,
          setTwinRelationships: setTwinRelationshipsShown,
        };
      }
    },
    [viewerRefProp, setTwinRelationshipsShown],
  );
  // Stable, so the Layers panel re-sends only when its toggles change.
  const setSurfaceVisibility = useCallback(
    (hidden: number[], shown: number[]) => viewerRef.current?.setSurfaceVisibility(hidden, shown),
    [],
  );
  const setLayerVisibility = useCallback(
    (hidden: number[], shown: number[], hiddenDefaults: DefaultSlotKind[]) =>
      viewerRef.current?.setLayerVisibility(hidden, shown, hiddenDefaults),
    [],
  );
  // The viewer container, for turning canvas-relative context-menu coordinates
  // into the viewport coordinates the portaled menu anchors on.
  const viewportRef = useRef<HTMLDivElement>(null);
  const [twinTick, setTwinTick] = useState(0);
  const { thumbnailForDtmi, thumbnailForTwin } = useViewerHost();

  // Drag-and-drop "create twin" (AllTwinsPanel → viewport). A drop stages a
  // *draft* (no DB write); confirming it calls addTwin, discarding drops it.
  const [dragActive, setDragActive] = useState(false);
  const [ownToast, setOwnToast] = useState<{
    message: string;
    severity: 'success' | 'error';
  } | null>(null);
  // The page's snackbar is the default; a host with its own notification system
  // takes them over with `onNotify` and no snackbar is rendered.
  const toast = onNotify ? null : ownToast;
  const setToast = useCallback(
    (t: { message: string; severity: 'success' | 'error' } | null) => {
      if (onNotify) {
        if (t) onNotify(t.message, t.severity);
      } else setOwnToast(t);
    },
    [onNotify],
  );
  // The camera follows the staging flow: a draft's placeholder, the twin a
  // Confirm created (Bevy retries until it spawns), or the whole scene.
  const focusPending = useCallback((id: string | null) => {
    if (id) viewerRef.current?.focusTwin(id);
    else viewerRef.current?.frameScene();
  }, []);
  const ownDrafts = usePendingTwins({ coreConn: client, notify: setToast, onFocus: focusPending });
  const {
    pending: pendingTwins,
    activeLocalId,
    stage: stageDraft,
    setAt: setDraftAt,
    focus: focusDraft,
    confirm: confirmPending,
  } = hostDrafts ?? ownDrafts;

  // Ctrl+Z / Cmd+Z undo moved to ProjectRouter (<ProjectUndoHotkey />) so it
  // works on every project tab — mounting it here too would double-fire.

  // Keep the viewer's placeholder set in sync with the pending list. Each draft
  // is a transparent placeholder in 3D keyed by its localId; the camera focuses
  // by that id. Driven off the list so every mutation (drop/discard/confirm)
  // reconciles automatically.
  useEffect(() => {
    viewerRef.current?.setPendingTwins(
      pendingTwins.map((p) => p.localId),
      pendingTwinPoints(pendingTwins),
    );
  }, [pendingTwins]);

  // Re-resolve thumbnails when twins appear/disappear.
  useEffect(() => {
    if (!db?.digital_twin) return;
    const bump = () => setTwinTick((t) => t + 1);
    db.digital_twin.onInsert?.(bump);
    db.digital_twin.onDelete?.(bump);
    return () => {
      db.digital_twin.removeOnInsert?.(bump);
      db.digital_twin.removeOnDelete?.(bump);
    };
  }, [db]);

  // A drawn or edited line enables the Sightline button.
  const [geoTick, setGeoTick] = useState(0);
  useEffect(() => {
    const table = db?.complex_property;
    if (!table) return;
    const bump = () => setGeoTick((t) => t + 1);
    table.onInsert(bump);
    table.onUpdate?.(bump);
    table.onDelete(bump);
    return () => {
      table.removeOnInsert(bump);
      table.removeOnUpdate?.(bump);
      table.removeOnDelete(bump);
    };
  }, [db]);
  const sightlineTwinIds = useMemo(
    () => (db?.digital_twin ? Array.from(db.digital_twin.iter(), (t) => t.twinId) : []),
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [db, twinTick],
  );
  // Reads every twin's geo properties on each twin or geo change. That cost
  // grows with the twin count; an index of the twins with lines removes it.
  const hasSightlineLines = useMemo(
    () =>
      !!geoPropertiesFor &&
      sightlineTwinIds.some((id) =>
        geoPropertiesFor(id).some(
          (p) =>
            (p.kind === 'LineString' && (p.vertices?.length ?? 0) >= 2) ||
            (p.kind === 'MultiLineString' && !!p.parts?.some((v) => (v?.length ?? 0) >= 2)),
        ),
      ),
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [geoPropertiesFor, sightlineTwinIds, geoTick],
  );
  const sightlineVertices = useMemo(() => {
    const l = sightline.line;
    if (!l || !geoPropertiesFor) return null;
    const shape = geoShapeOf(geoPropertiesFor(l.twinId), l.propertyName, l.part);
    return shape ? driveVertices(shape.property, shape.part) : null;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [sightline.line, geoPropertiesFor, geoTick]);
  const locateTwin = useCallback(
    (twinId: string) => {
      for (const p of db?.twin_position?.iter() ?? [])
        if (p.twinId === twinId) return { lat: p.latitude, lon: p.longitude, elev: p.elevation };
      return null;
    },
    [db],
  );

  // twinId → thumbnail URL (the twin's own asset, else its model's), for the
  // viewer's markers.
  const thumbnails = useMemo(() => {
    if (!db?.digital_twin) return [];
    const out: { twinId: string; url: string }[] = [];
    for (const twin of db.digital_twin.iter()) {
      const url = thumbnailForTwin
        ? thumbnailForTwin(twin.twinId, twin.dtmi)
        : twin.dtmi
          ? thumbnailForDtmi?.(twin.dtmi)
          : undefined;
      if (url) out.push({ twinId: twin.twinId, url });
    }
    return out;
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [db, thumbnailForDtmi, thumbnailForTwin, twinTick]);

  // --- In-viewer twin authoring (translate+rotate gizmo) -------------------
  // The gizmo lives in Bevy; the host owns the on/off toggle and persists the
  // result. The viewer only attaches the gizmo to model-based twins (GLB/CAD)
  // whose pose isn't live-driven — 3D-tiles twins render in world space and
  // don't follow the twin entity, and a Dynamic twin with stream data flowing
  // gets its transform from the stream (with no data yet it's editable: the
  // edit sets its seed pose). So flipping this on for an ineligible twin
  // simply shows no handles (Bevy is authoritative on eligibility).
  const [editTwin, setEditTwin] = useState(false);
  // The twin in edit mode: the host's when it owns it, else the selected twin while editing.
  const editTwinId = editTwinIdOf(hostEdit, editTwin, selectedTwinId);
  const hostEditRef = useRef(hostEdit);
  hostEditRef.current = hostEdit;
  const stopEditing = useCallback(() => {
    setEditTwin(false);
    if (hostEditRef.current?.twinId) hostEditRef.current.onChange(null);
  }, []);

  // Drop out of edit mode whenever the selection clears.
  useEffect(() => {
    if (!selectedTwinId) setEditTwin(false);
  }, [selectedTwinId]);

  const handleTwinTransform = useCallback(
    async (msg: TwinTransformMessage) => {
      if (!client) return;
      const conn = client as CoreDbConnection;
      try {
        // One call, one edit: the move and the rotation land in one
        // transaction and one edit group, so one undo restores the drag.
        //
        // Nothing is moved locally — the viewer keeps the twin where the drag
        // left it while the gizmo stays attached, and reconciles from the
        // metadata subscription (server-authoritative) once it detaches.
        const pose = {
          twinId: msg.twinId,
          latitude: msg.lat,
          longitude: msg.lon,
          elevation: msg.elev,
          yaw: msg.yawDeg,
          pitch: msg.pitchDeg,
          roll: msg.rollDeg,
        };
        await conn.reducers.updateTwinStaticPose(pose).catch(async (err: unknown) => {
          // A core module without the pose reducer (the host page can deploy
          // ahead of the org modules) saves as two calls, location first so a
          // first placement is Static before its angles land. This branch goes
          // once every core module has update_twin_static_pose.
          if (!/no such reducer/i.test(String(err instanceof Error ? err.message : err))) throw err;
          const { yaw, pitch, roll, ...location } = pose;
          await conn.reducers.updateTwinStaticLocation(location);
          await conn.reducers.updateTwinStaticOrientation({
            twinId: pose.twinId,
            yaw,
            pitch,
            roll,
          });
        });
        setToast({
          message: `Saved "${nameOf(msg.twinId)}": ${msg.lat.toFixed(6)}, ${msg.lon.toFixed(6)} @ ${fmtElevation(msg.elev, units)} · yaw ${msg.yawDeg.toFixed(1)}°`,
          severity: 'success',
        });
      } catch (err) {
        setToast({
          message: err instanceof Error ? err.message : 'Failed to save twin transform',
          severity: 'error',
        });
      }
    },
    [client, nameOf, setToast, units],
  );

  // Writes an asset-wide rendition correction (offset, rotation, scale) through
  // the asset connection, the same reducer the asset inspector's alignment
  // dialog calls. Scale has no `turbotwin_metadata` column; it lives on
  // `asset_rendition.correction_*`. The twin gizmo never offers scale handles
  // (shared by every twin using the asset, and outside every undo journal), so
  // in the scene only the pin-pair alignment tool below reaches this.
  //
  // Blast radius is deliberately called out in the toast: the correction is
  // shared by every twin rendering that asset.
  //
  // `lead` prefixes whatever toast this sets. The alignment path passes its
  // georeference confirmation there because this call lands LAST and always
  // toasts — a caller that sets its own toast first has it overwritten before
  // it can be read, and the surface write is precisely the half that used to
  // vanish silently.
  const handleRenditionTransform = useCallback(
    async (msg: RenditionTransformMessage, lead?: string) => {
      const conn = assetConn;
      const say = (message: string, severity: 'success' | 'error') =>
        setToast({ message: lead ? `${lead} ${message}` : message, severity });
      // A caller carrying a `lead` has already written half the change and this
      // is its only toast — it must not go silent here.
      if (!conn) {
        if (lead) say('Scale not saved: no asset connection.', 'error');
        return;
      }
      if (msg.renditionId === 0) {
        say('Scale not saved: this asset has no rendition row.', 'error');
        return;
      }
      try {
        await conn.reducers.setRenditionTransform({
          renditionId: BigInt(msg.renditionId),
          offsetX: msg.offset[0],
          offsetY: msg.offset[1],
          offsetZ: msg.offset[2],
          yawDeg: msg.eulerDeg[0],
          pitchDeg: msg.eulerDeg[1],
          rollDeg: msg.eulerDeg[2],
          scaleX: msg.scale[0],
          scaleY: msg.scale[1],
          scaleZ: msg.scale[2],
        });
        say(
          `Saved scale ${msg.scale.map((s) => s.toFixed(4)).join(' · ')} on asset #${msg.assetId} — applies everywhere this asset is used.`,
          'success',
        );
      } catch (err) {
        say(err instanceof Error ? err.message : 'Failed to save asset scale', 'error');
      }
    },
    [assetConn, setToast],
  );

  // The in-viewer pin-pair ALIGNMENT tool (F4, then Enter): two rows, one
  // message. The surface's georeference always, plus — only when the fit
  // measured a scale — the ASSET-GLOBAL rendition correction, which
  // `project_surface` has no column for. They used to be two messages with no
  // handler for this one, so the scale landed on the asset, the georeference
  // was dropped, and the viewer reported success.
  //
  // `upsertProjectSurface` keeps every field the viewer didn't solve from the
  // live row, the same as LayersWidget's "Move surface" dialog. Those rows come
  // from LayersWidget's own `project_surface` subscription, which stays mounted
  // for the life of this page.
  const handleSurfaceAligned = useCallback(
    async (msg: SurfaceAlignedMessage) => {
      let row: ProjectSurface | null = null;
      try {
        for (const s of db?.project_surface?.iter() ?? []) {
          if (s.surfaceId === BigInt(msg.surfaceId)) {
            row = s;
            break;
          }
        }
      } catch {
        /* an older core module has no such table */
      }
      if (!row || !client) {
        setToast({
          message: `Alignment not saved: surface #${msg.surfaceId} isn't in this project's layer list.`,
          severity: 'error',
        });
        return;
      }
      try {
        await upsertProjectSurface(
          client as CoreDbConnection,
          row,
          {
            assetId: row.assetId,
            geo: { lon: msg.lon, lat: msg.lat, alt: msg.alt, headingDeg: msg.headingDeg },
            footprintGeojson: row.footprintGeojson,
          },
          [],
        );
      } catch (err) {
        // Never write the asset-global half once the surface half has failed.
        setToast({
          message: err instanceof Error ? err.message : 'Failed to save surface alignment',
          severity: 'error',
        });
        return;
      }
      const aligned = `Aligned "${row.name}" from ${msg.pins} pin${msg.pins === 1 ? '' : 's'}: ${msg.lat.toFixed(7)}, ${msg.lon.toFixed(7)} @ ${fmtElevation(msg.alt, units)} · heading ${msg.headingDeg.toFixed(2)}°`;
      if (!msg.renditionCorrection) {
        setToast({ message: aligned, severity: 'success' });
        return;
      }
      // The asset-wide rendition write, with its blast-radius toast.
      // ONE toast for both halves: this call always sets one, so a separate
      // georeference toast above would be overwritten on exactly the
      // scale-bearing (feet→metres) alignment this tool exists for.
      await handleRenditionTransform(
        { type: 'renditionTransform', assetId: msg.assetId, ...msg.renditionCorrection },
        `${aligned}.`,
      );
    },
    [client, db, handleRenditionTransform, setToast, units],
  );

  // --- In-viewer path / area drawing --------------------------------------
  // Which twin+property the draw tool is currently filling, new or in place,
  // or null when it's put away: the host's when it passes `draw`, else ours.
  const [ownDraw, setOwnDraw] = useState<GeoDraw | null>(null);
  const draw = drawOf(hostDraw, ownDraw);
  const drawRef = useRef({ draw, controlled: hostDraw !== undefined, onDrawChange });
  drawRef.current = { draw, controlled: hostDraw !== undefined, onDrawChange };
  const setDraw = useCallback((next: GeoDraw | null) => {
    const { draw: current, controlled, onDrawChange: onChange } = drawRef.current;
    changeDraw(next, current, controlled, setOwnDraw, onChange);
  }, []);

  // The SAME polygon tool, pointed at a surface's footprint instead of a twin's
  // geospatial property. Drawing the outline beats pasting GeoJSON: the
  // footprint is the shape a surface CUTS with, so clicking it on the terrain
  // you can see is the only way to author it that shows you what you get.
  // Mutually exclusive with `draw` — one tool, one destination at a time.
  const [drawFootprintFor, setDrawFootprintFor] = useState<bigint | null>(null);

  // One click tool at a time, as in the viewer (plan Locked decision 4): a
  // draw, footprint draw or host point pick puts the Measure tool away.
  const otherToolArmed = !!draw || drawFootprintFor != null || !!pickPoint;
  useEffect(() => {
    if (otherToolArmed) {
      setMeasuring(false);
      setMeasurement(null);
      sightlineDispatch({ type: 'disarm' });
    }
  }, [otherToolArmed]);
  // Arming Sightline puts every other click tool away (the viewer does the same).
  const armSightline = useCallback(() => {
    setDraw(null);
    setDrawFootprintFor(null);
    setMeasuring(false);
    setMeasurement(null);
  }, [setDraw]);

  // The viewer's F4 alignment tool, driven from the Layers panel. Absolute
  // state, not a toggle — the viewer merges it with its own key press.
  const [aligning, setAligning] = useState(false);

  // The menu row that puts an armed draw away: Done against a level 27 viewer
  // (every gesture is written), Cancel below.
  const drawDoneLabel = (d: GeoDraw) =>
    `${viewerRef.current?.supports(27) ? 'Done' : 'Cancel'} ${d.mode === 'edit' ? 'editing' : 'drawing'} ${d.propertyName}`;

  // A Geospatial submenu row: arm the draw tool for THAT property, editing its
  // stored vertices in place or drawing it new. One authoring tool at a time,
  // so a footprint draw, alignment and Move & rotate are put away.
  const armDraw = (twinId: string, prop: GeoProperty, kind: PathKind, mode: PathDrawMode) => {
    setDrawFootprintFor(null);
    setAligning(false);
    stopEditing();
    // A Multi* row adds a part: the tool draws it as a single shape.
    const next = rowDraw(twinId, prop, kind, mode);
    setDraw(next);
    // A level 27 viewer reports each gesture and the page writes it at once.
    const live = viewerRef.current?.supports(27) ?? false;
    setToast({
      message:
        mode === 'edit'
          ? `${drawLabel(next)}: drag a vertex (hold Ctrl to raise or lower it), click a midpoint to insert, Shift-click to remove. ${live ? 'Each change is saved as you make it; Done ends.' : 'Enter or Finish saves, Esc cancels.'}`
          : `${drawLabel(next)}: click the ground for each vertex, ${live ? 'saved from the first valid shape on; double-click, Enter or Done ends.' : 'double-click or Enter to finish, Esc to cancel.'}`,
      severity: 'success',
    });
  };

  // Hovering a surface row in the Layers panel outlines its footprint on the
  // terrain (a host overlay, per-session), so the shape a surface cuts with is
  // visible after it was drawn, not only while drawing it.
  const hoverFootprint = useCallback((row: { footprintGeojson: string } | null) => {
    const viewer = viewerRef.current;
    if (!viewer) return;
    if (!row) {
      void viewer.request({ type: 'removeOverlay', id: FOOTPRINT_HOVER_OVERLAY }).catch(() => {});
      return;
    }
    let ring: number[][] = [];
    try {
      ring =
        (JSON.parse(row.footprintGeojson) as { coordinates?: number[][][] }).coordinates?.[0] ?? [];
    } catch {
      return; // malformed footprint: nothing to outline
    }
    const coords = toOverlayCoords(ring.map(([lon, lat]) => ({ lat, lon })));
    if (coords.length < 3) return;
    void viewer
      .request({
        type: 'setOverlay',
        id: FOOTPRINT_HOVER_OVERLAY,
        kind: 'polygon',
        coords,
        // Straight: the footprint cuts with these exact edges.
        style: { color: '#f5a623', widthPx: 3, fillOpacityMilli: 200, straight: true },
      })
      .catch(() => {});
  }, []);

  // The draw's write for a reported path (`pathWrite`), the one write of a
  // finish and of each gesture. The last one sent is remembered, so a finish
  // reporting the path its last gesture already wrote writes nothing (one Edit
  // History entry per change), while every gesture is written (`writesPath`);
  // a failed write is forgotten, so it can retry.
  const lastPathWrite = useRef<string | null>(null);
  const writePath = useCallback(
    async (msg: PathDrawnMessage | PathChangedMessage) => {
      // A part of a Multi* property is written into the value stored now.
      const stored =
        draw?.part != null
          ? storedGeoValue(db?.complex_property?.iter() ?? [], draw.twinId, draw.propertyName)
          : null;
      const write = pathWrite(msg, draw, stored);
      if (!write || !client) return;
      const key = JSON.stringify(write);
      if (!writesPath(msg.type, key, lastPathWrite.current)) return;
      lastPathWrite.current = key;
      try {
        await (client as CoreDbConnection).reducers.updatePropertyComplex({
          twinId: write.twinId,
          propertyName: write.propertyName,
          // The generated ComplexValue type is a deep tagged union the codegen
          // models structurally; the shape matches it (see
          // utils/complexValueBuilder.ts, which casts the same way).
          value: { tag: 'Geospatial', value: write.value } as unknown as Parameters<
            CoreDbConnection['reducers']['updatePropertyComplex']
          >[0]['value'],
        });
      } catch (err) {
        if (lastPathWrite.current === key) lastPathWrite.current = null;
        throw err;
      }
    },
    [client, db, draw],
  );

  const handlePathDrawn = useCallback(
    async (msg: PathDrawnMessage) => {
      // `!draw` means the tool was already put away — nothing to save, say
      // nothing. `!client` is different: the user drew a real path and we are
      // about to drop it (the connection rebuilds across a WS reconnect, which
      // this page is built to survive), so tell them and disarm rather than
      // leaving the viewer armed on work that silently vanished.
      // Footprint target wins — it is armed on its own and never together
      // with a twin-property draw.
      if (drawFootprintFor != null) {
        const surfaceId = drawFootprintFor;
        setDrawFootprintFor(null);
        if (!client) {
          setToast({ message: 'Not connected — drawn footprint discarded', severity: 'error' });
          return;
        }
        const conn = client as CoreDbConnection;
        let row: ProjectSurface | null = null;
        for (const s of conn.db.project_surface.iter()) {
          if (s.surfaceId === surfaceId) {
            row = s;
            break;
          }
        }
        if (!row) {
          setToast({ message: 'Surface is gone — footprint discarded', severity: 'error' });
          return;
        }
        // GeoJSON is [lon, lat], the exterior ring closed and counter-clockwise
        // (RFC 7946), the same ring rule a drawn polygon property gets.
        const ring = closedCcwRing(msg.coords).map((c) => [c.lon, c.lat]);
        try {
          await upsertProjectSurface(
            conn,
            row,
            {
              assetId: row.assetId,
              layerOrder: Math.max(1, row.layerOrder),
              geo: {
                lon: row.geoOriginLon,
                lat: row.geoOriginLat,
                alt: row.geoOriginAlt,
                headingDeg: row.geoHeadingDeg,
              },
              footprintGeojson: JSON.stringify({ type: 'Polygon', coordinates: [ring] }),
            },
            [],
          );
          setToast({
            message: `Footprint set from ${msg.coords.length} points — turn on clipping to cut with it.`,
            severity: 'success',
          });
        } catch (err) {
          setToast({
            message: err instanceof Error ? err.message : 'Failed to save footprint',
            severity: 'error',
          });
        }
        return;
      }
      if (!draw) return;
      if (!client) {
        setToast({ message: 'Not connected — drawn path discarded', severity: 'error' });
        setDraw(null);
        return;
      }
      try {
        await writePath(msg);
        setToast({
          message: `Saved ${msg.coords.length} points to "${nameOf(draw.twinId)}".${draw.propertyName}`,
          severity: 'success',
        });
      } catch (err) {
        setToast({
          message: err instanceof Error ? err.message : 'Failed to save drawn path',
          severity: 'error',
        });
      } finally {
        // One path per arming — the tool never self-disarms in the viewer, so
        // putting it away here is what keeps the two in step.
        setDraw(null);
      }
    },
    [client, draw, drawFootprintFor, nameOf, setDraw, setToast, writePath],
  );

  // Level 27: each completed gesture is written as a finish is, the tool left
  // up, so every client follows the edit live. A footprint is a surface's cut
  // shape and is written on finish only.
  const onPathChangedRef = useRef(onPathChanged);
  onPathChangedRef.current = onPathChanged;
  const handlePathChanged = useCallback(
    (msg: PathChangedMessage) => {
      if (drawFootprintFor != null || !draw || !client) return;
      const written = writePath(msg);
      written.catch((err: unknown) =>
        setToast({
          message: err instanceof Error ? err.message : 'Failed to save the change',
          severity: 'error',
        }),
      );
      onPathChangedRef.current?.(msg, written);
    },
    [client, draw, drawFootprintFor, setToast, writePath],
  );
  const liveDraw = drawFootprintFor == null && !!draw && (viewerRef.current?.supports(27) ?? false);

  // Rotation-only fallback: the viewer posts this instead of `twinTransform`
  // when it has no resolved project origin to un-project the position against
  // (a project whose twins carry no geo metadata at all). The
  // reducer ERRORS on an unplaced twin (orientation lives on `twin_position`,
  // which only exists once the twin has been placed) — the catch below is what
  // tells the user that instead of silently doing nothing.
  const handleTwinOrientation = useCallback(
    async (msg: TwinOrientationMessage) => {
      if (!client) return;
      try {
        await (client as CoreDbConnection).reducers.updateTwinStaticOrientation({
          twinId: msg.twinId,
          yaw: msg.yawDeg,
          pitch: msg.pitchDeg,
          roll: msg.rollDeg,
        });
        setToast({
          message: `Saved orientation for "${nameOf(msg.twinId)}": yaw ${msg.yawDeg.toFixed(1)}° · pitch ${msg.pitchDeg.toFixed(1)}° · roll ${msg.rollDeg.toFixed(1)}°`,
          severity: 'success',
        });
      } catch (err) {
        setToast({
          message: err instanceof Error ? err.message : 'Failed to save twin orientation',
          severity: 'error',
        });
      }
    },
    [client, nameOf, setToast],
  );

  // --- Right-click context menu ------------------------------------------
  // A right-clicked marker: the top-level twin plus, when the marker is a
  // CLUSTER, `members` (rep first) — each twin with its own editability. A
  // cluster menu lists the members and opens the full twin menu as each one's
  // submenu; a single marker shows that menu flat.
  const [ctxMenu, setCtxMenu] = useState<
    (CtxTwin & { x: number; y: number; members: CtxTwin[]; groups: ModelGroup[] }) | null
  >(null);
  // The model group whose twin list is open as a submenu (multi-model clusters).
  const [modelSubmenu, setModelSubmenu] = useState<{
    anchor: HTMLElement;
    group: ModelGroup;
  } | null>(null);
  // The member twin whose full action menu is open as a submenu.
  const [twinSubmenu, setTwinSubmenu] = useState<{ anchor: HTMLElement; twin: CtxTwin } | null>(
    null,
  );
  // A twin menu entry's own submenu (the Geospatial property list), opened
  // beside the entry in whichever menu shows it.
  const [actionSubmenu, setActionSubmenu] = useState<{
    anchor: HTMLElement;
    action: MenuAction;
  } | null>(null);
  // Filter text for a long cluster twin list (shown above ~8 twins).
  const [menuFilter, setMenuFilter] = useState('');
  // A clicked MERGED relationship line bundling several relationships: the picker
  // of them, at the click position. A lone line skips the picker and opens
  // properties directly.
  const [relMenu, setRelMenu] = useState<{
    x: number;
    y: number;
    members: RelationshipClickedMember[];
  } | null>(null);
  // A right-clicked geo shape (level 28), at viewport px: its property's menu.
  const [geoMenu, setGeoMenu] = useState<GeoContextMenuMessage | null>(null);
  // The twin the camera is currently following (continuous `followTwin`), or null.
  // Drives the Follow / Stop-following menu label. Cleared whenever another camera
  // action supersedes the follow (Focus, or any other camera command the viewer
  // treats as replacing the motion); a stale value at worst sends a no-op
  // stopCamera.
  const [followingTwinId, setFollowingTwinId] = useState<string | null>(null);
  // Distinct relationship TYPE names in the project (edge kinds), for the
  // Display panel "by type" filter list, derived live from the relationship table.
  const [relationshipTypes, setRelationshipTypes] = useState<string[]>([]);
  // Which types are ticked; drives the viewer's `setRelationshipTypeFilter`.
  // The host's when it passes `relationshipTypeFilter`, else the page's own.
  const [ownRelationshipTypes, setEnabledRelationshipTypes] = useState<ReadonlySet<string>>(
    () => new Set(),
  );
  const enabledRelationshipTypes = hostTypeFilter?.types ?? ownRelationshipTypes;
  const onHostTypeFilter = hostTypeFilter?.onChange;
  const writeRelationshipTypes = useCallback(
    (next: ReadonlySet<string>) => (onHostTypeFilter ?? setEnabledRelationshipTypes)(next),
    [onHostTypeFilter],
  );
  // Reusable confirmation dialog for the menu's destructive actions.
  const [confirm, setConfirm] = useState<{
    title: string;
    body: string;
    confirmLabel: string;
    onConfirm: () => void;
  } | null>(null);

  const closeCtxMenu = useCallback(() => {
    setCtxMenu(null);
    setModelSubmenu(null);
    setTwinSubmenu(null);
    setActionSubmenu(null);
  }, []);

  /**
   * Select a twin AND show its details. The context menu's Properties action
   * routes here too, so left-click and the menu are ONE path rather than two
   * that drift.
   *
   * What the old "context-menu only" rule was protecting is handled in the
   * viewer, not here: `selected` is only emitted through `completed_click`,
   * which requires press and release within 5 logical px
   * (`selection/systems.rs` CLICK_DRAG_TOLERANCE_PX), so an orbit or pan drag
   * never reaches this callback.
   *
   * An already-open drawer FOLLOWS the new selection. It did that before this
   * change too (it renders `selectedTwin`), and pinning it would leave the
   * drawer describing one twin while the viewer highlights another.
   */
  // "Create relationship" wizard, the graph's flow: the page's own, or the
  // host's (`relationshipWizard`). The ref mirrors the active mode and valid set
  // for `handleViewerSelected`, which picks the target on a click.
  const [relCreation, setRelCreation] = useState<RelCreationModeState | null>(null);
  const relCreationRef = useRef<{ mode: RelCreationModeState | null; valid: ReadonlySet<string> }>({
    mode: null,
    valid: new Set(),
  });
  const hostWizardRef = useRef(relationshipWizard);
  hostWizardRef.current = relationshipWizard;

  const handleSelected = useCallback(
    (twinId: string) => {
      setSelectedTwinId(twinId);
      // A plain twin selection is not relationship-scoped — drop any scope left
      // over from a previous relationship-line click so the drawer shows the whole
      // twin, not a filtered instance.
      setScopedRelationshipId(null);
      setDrawerOpen(true);
      onTwinSelected?.(twinId);
    },
    [onTwinSelected],
  );

  // A click in the scene. While the wizard is picking a target it is the pick:
  // a valid twin moves to preview, anything else is ignored. The valid-set check
  // stays although ghosted twins are pick-excluded, because that exclusion is
  // per-mesh and not verified for 3D Tiles renditions.
  const handleViewerSelected = useCallback(
    (twinId: string) => {
      // Sightline's pick-in-scene: this click names the look-at twin.
      if (sightlinePickingRef.current) {
        sightlineDispatch({ type: 'target', twinId });
        return;
      }
      const { mode, valid } = relCreationRef.current;
      const click = wizardClick(mode, valid, twinId, !!hostWizardRef.current);
      if (click === 'pick' && mode) {
        if (hostWizardRef.current) hostWizardRef.current.onPick(twinId);
        else setRelCreation({ ...mode, step: 'preview', targetTwinId: twinId });
      }
      if (!click) handleSelected(twinId);
    },
    [handleSelected],
  );

  /**
   * Clicking a relationship LINE in the 3D view opens the SOURCE twin's details
   * scoped to that relationship instance — the same window the graph section
   * pops on an edge tap. The viewer suppresses twin selection for this click, so
   * the line owns it. `relationshipId` arrives as a string (a 64-bit id past JS's
   * safe-integer range); parse it to a `bigint` for the scoped view, tolerating a
   * malformed id by falling back to the un-scoped twin drawer.
   */
  // Open one relationship's properties: select its source twin, scope the drawer
  // to the relationship instance, open it. Shared by a lone-line click and a
  // pick from the merged-line menu.
  const openRelationshipProperties = useCallback(
    (sourceTwinId: string, relationshipId: string) => {
      let relId: bigint | null = null;
      try {
        relId = BigInt(relationshipId);
      } catch {
        relId = null;
      }
      setSelectedTwinId(sourceTwinId);
      setScopedRelationshipId(relId);
      setDrawerOpen(true);
      onTwinSelected?.(sourceTwinId);
    },
    [onTwinSelected],
  );

  const handleRelationshipClick = useCallback(
    (msg: RelationshipClickedMessage) => {
      const members = msg.members ?? [];
      // A MERGED line bundling several relationships: pop a picker at the click, so
      // the author chooses which one's properties to open (the line's analogue of a
      // cluster marker's twin list). A lone line (0/1 members) skips straight to
      // properties, using the representative fields.
      if (members.length > 1) {
        const rect = viewportRef.current?.getBoundingClientRect();
        setRelMenu({ x: (rect?.left ?? 0) + msg.x, y: (rect?.top ?? 0) + msg.y, members });
        return;
      }
      const only = members[0];
      openRelationshipProperties(
        only?.sourceTwinId ?? msg.sourceTwinId,
        only?.relationshipId ?? msg.relationshipId,
      );
    },
    [openRelationshipProperties],
  );

  const ctxProperties = useCallback(
    (twinId: string) => {
      handleSelected(twinId);
      setCtxMenu(null);
    },
    [handleSelected],
  );

  // The follow the user last asked for, tracked through the fly-in so a Stop /
  // retarget during the flight cancels it before the follow starts. A ref (not
  // just state) because the async fly-in reads it after an await.
  const followIntentRef = useRef<string | null>(null);

  // Focus = fly to the twin and end facing it (terrain-following; tracks a moving
  // target during the approach). Drops any active follow. Shared by the menu's
  // "Focus camera" and the twin list.
  const focusTwinCamera = useCallback((twinId: string) => {
    followIntentRef.current = null;
    setFollowingTwinId(null);
    void viewerRef.current?.request({ type: 'flyToTwin', twinId })?.catch(() => {});
  }, []);

  // Follow = fly to the twin, THEN keep the camera trained on it (orbit-follow:
  // the user can orbit/zoom around the moving twin; ends on stopCamera / another
  // camera verb). Shared by the menu's "Follow" and the twin list.
  // Orbiting needs the Free Orbit rig, so a Free Look / Walk camera switches
  // first. Posted ahead of the fly: entering Free Orbit re-seats the rig, which
  // would wipe a flight already under way (the state update re-sends it with
  // the tuning params a moment later, same mode, so no second re-seat).
  const followTwinCamera = useCallback((twinId: string) => {
    followIntentRef.current = twinId;
    setFollowingTwinId(twinId);
    setCameraMode('freeOrbit');
    viewerRef.current?.request({ type: 'setCameraMode', mode: 'freeOrbit' })?.catch(() => {});
    const flying = viewerRef.current?.request({ type: 'flyToTwin', twinId });
    if (!flying) return;
    flying
      .then((done) => {
        // Only start following if the fly ARRIVED and this is still the intended
        // target (a Stop / a different Focus·Follow during the flight cancels it).
        if (done.outcome === 'completed' && followIntentRef.current === twinId) {
          viewerRef.current?.followTwin(twinId);
        }
      })
      .catch(() => {
        /* viewer went away — nothing to follow */
      });
  }, []);

  // Drive a drawn line at eye height, the line of sight check. A completed
  // drive is silent; one that ends early or fails says why. A level-35 viewer
  // drives it through the Sightline panel, locked at the chosen end.
  const driveLine = useCallback(
    (twinId: string, prop: GeoProperty, part: number | null, reverse: boolean) => {
      followIntentRef.current = null;
      setFollowingTwinId(null);
      try {
        const vertices = driveVertices(prop, part);
        if (!vertices) throw new Error('No elevation on this line');
        if (canSightline) {
          const totalM = cumulativeM(vertices)[vertices.length - 1];
          armSightline();
          sightlineDispatch({
            type: 'lock',
            line: {
              twinId,
              propertyName: prop.propertyName,
              part,
              totalM,
              elevationOk: true,
              fromViewer: false,
            },
            startM: reverse ? totalM : 0,
            reverse,
            autoplay: true,
          });
          return;
        }
        const { points, lengthM } = lineOfSightPath(vertices, {
          reverse,
          eyeHeightM: DEFAULT_EYE_HEIGHT_M,
        });
        viewerRef.current
          ?.request({ type: 'flyAlongPath', points, durationMillis: driveDurationMillis(lengthM) })
          .then((done) => {
            if (done.outcome !== 'completed') {
              setToast({
                message: `Drive ended: ${done.reason ?? done.outcome}`,
                severity: 'error',
              });
            }
          })
          .catch(() => {
            /* viewer went away - nothing to report */
          });
      } catch (e) {
        setToast({ message: (e as Error).message, severity: 'error' });
      }
    },
    [setToast, canSightline, armSightline],
  );

  const stopFollowing = useCallback(() => {
    followIntentRef.current = null;
    setFollowingTwinId(null);
    viewerRef.current?.stopCamera();
  }, []);

  const ctxFocus = useCallback(
    (twinId: string) => {
      focusTwinCamera(twinId);
      setCtxMenu(null);
    },
    [focusTwinCamera],
  );

  // Toggle: following this twin again (or the "Stop following" label) stops;
  // otherwise fly in and start following.
  // Same camera verb either way; the label says what the user will see. A
  // Dynamic twin moves, so the camera "follows" it; a Static one is "orbited".
  const followLabel = (twinId: string, active: boolean) => {
    const dynamic = db?.turbotwin_metadata?.twinId?.find(twinId)?.locationMode?.tag === 'Dynamic';
    if (dynamic) return active ? 'Stop following' : 'Follow';
    return active ? 'Stop orbiting' : 'Orbit';
  };

  const ctxFollow = useCallback(
    (twinId: string) => {
      if (followingTwinId === twinId) stopFollowing();
      else followTwinCamera(twinId);
      setCtxMenu(null);
    },
    [followingTwinId, followTwinCamera, stopFollowing],
  );

  const ctxToggleRelationships = useCallback(
    (twinId: string) => {
      setTwinRelationshipsShown(twinId, !relationshipTwins.has(twinId));
      setCtxMenu(null);
      setTwinSubmenu(null);
    },
    [relationshipTwins, setTwinRelationshipsShown],
  );

  const { settled: relSchemaSettled } = useOptionalSubscription(
    relCreation ? coreConn : null,
    relCreation ? REL_SCHEMA_QUERIES : null,
    'relationship schema',
  );
  const { relationships: relCreationOptions, targets: relCreationValid } = useMemo(
    () =>
      relCreation && db
        ? relWizardOptions(
            db.dtdl_relationship,
            db.dtdl_inheritance_chain,
            db.digital_twin,
            relCreation,
          )
        : { relationships: [], targets: new Set<string>() },
    // eslint-disable-next-line react-hooks/exhaustive-deps
    [relCreation, db, relSchemaSettled, twinTick],
  );
  // The wizard the scene follows: the host's when it runs one, else the page's.
  const wizardMode = relationshipWizard ? relationshipWizard.mode : relCreation;
  const wizardValid = relationshipWizard ? relationshipWizard.validTargets : relCreationValid;
  relCreationRef.current = { mode: wizardMode, valid: wizardValid };

  const enterRelCreation = useCallback(
    (twinId: string) => {
      if (hostWizardRef.current) {
        stopEditing();
        hostWizardRef.current.onStart(twinId);
        return;
      }
      let sourceDtmi: string | undefined;
      for (const t of db?.digital_twin.iter() ?? []) {
        if (t.twinId === twinId) {
          sourceDtmi = t.dtmi;
          break;
        }
      }
      if (!sourceDtmi) return;
      stopEditing();
      setRelCreation({
        step: 'selectTarget',
        sourceTwinId: twinId,
        sourceDtmi,
        selectedRelationship: null,
        targetTwinId: null,
      });
    },
    [db, stopEditing],
  );

  // Scene feedback: the source stays selected (a target click selects the
  // target in the viewer, so re-select on every step); while picking, invalid
  // twins are ghosted (translucent, unpickable) and valid ones pulse; in preview
  // only the chosen target pulses AND it joins the source in the selection
  // outline, so it reads as picked rather than as one more pulse among the
  // valid targets (source first: it stays the primary). An older viewer answers
  // `unsupported` and the wizard falls back to the dropdown.
  // The ghost set lists every twin that is not a valid target, sent on each
  // step, so its size grows with the project. The protocol has no "all
  // except these" form of ghosting.
  useEffect(() => {
    const v = viewerRef.current;
    if (!wizardMode || !v) return;
    const { sourceTwinId } = wizardMode;
    const target = wizardMode.step === 'preview' ? wizardMode.targetTwinId : null;
    if (target)
      void v.request({ type: 'setSelection', twinIds: [sourceTwinId, target] }).catch(() => {});
    else v.select(sourceTwinId);
    const ghost: string[] = [];
    for (const t of db?.digital_twin.iter() ?? []) {
      if (t.twinId !== sourceTwinId && !wizardValid.has(t.twinId)) ghost.push(t.twinId);
    }
    void v.request({ type: 'setTwinGhosting', twinIds: ghost }).catch(() => {});
    v.setHighlightedTwins(target ? [target] : [...wizardValid]);
    return () => {
      void v.request({ type: 'setTwinGhosting', twinIds: [] }).catch(() => {});
      v.setHighlightedTwins([]);
      // Drop the target from the outline; the next step (or none) re-selects.
      if (target) void v.request({ type: 'setSelection', twinIds: [sourceTwinId] }).catch(() => {});
    };
  }, [wizardMode, wizardValid, db]);

  useEffect(() => setRelCreation(null), [projectId]);

  const confirmRelCreation = useCallback(async () => {
    const rc = relCreation;
    if (!rc?.selectedRelationship || !rc.targetTwinId || !client) return;
    const { sourceTwinId, targetTwinId } = rc;
    const relationshipName = rc.selectedRelationship.name;
    setRelCreation(null);
    try {
      await client.reducers.addRelationship({
        sourceTwinId,
        targetTwinId,
        relationshipName,
        properties: [],
      });
      setToast({
        message: `Created ${relationshipName}: ${nameOf(sourceTwinId)} → ${nameOf(targetTwinId)}`,
        severity: 'success',
      });
      // Show the source's lines so the new one appears as soon as the row lands.
      if (!relationshipTwins.has(sourceTwinId)) ctxToggleRelationships(sourceTwinId);
    } catch (err) {
      setToast({
        message: err instanceof Error ? err.message : 'Failed to create relationship',
        severity: 'error',
      });
    }
  }, [relCreation, client, nameOf, setToast, relationshipTwins, ctxToggleRelationships]);

  // Keep the "by type" filter list current: the distinct relationship type names
  // (edge kinds) in the project, refreshed as rows stream in/out.
  useEffect(() => {
    const rel = db?.twin_relationship_instance;
    if (!rel?.iter) return;
    const recompute = () => {
      const set = new Set<string>();
      for (const r of Array.from(rel.iter()) as Array<{ name?: string }>) {
        if (r.name) set.add(r.name);
      }
      setRelationshipTypes((prev) => {
        const next = [...set].sort();
        return prev.length === next.length && prev.every((t, i) => t === next[i]) ? prev : next;
      });
    };
    recompute();
    rel.onInsert?.(recompute);
    rel.onDelete?.(recompute);
    rel.onUpdate?.(recompute);
    return () => {
      rel.removeOnInsert?.(recompute);
      rel.removeOnDelete?.(recompute);
      rel.removeOnUpdate?.(recompute);
    };
  }, [db]);

  // Prune ticked types that no longer exist in the project (the page's own
  // filter; a host's stays the host's, where a stale name filters nothing).
  useEffect(() => {
    setEnabledRelationshipTypes((prev) => {
      const avail = new Set(relationshipTypes);
      const kept = [...prev].filter((t) => avail.has(t));
      return kept.length === prev.size ? prev : new Set(kept);
    });
  }, [relationshipTypes]);

  // The multi-select dropdown reports its full selection each change.
  const setRelationshipTypesSelection = useCallback(
    (types: string[]) => writeRelationshipTypes(new Set(types)),
    [writeRelationshipTypes],
  );

  const setAllRelationshipTypes = useCallback(
    (enabled: boolean) => writeRelationshipTypes(enabled ? new Set(relationshipTypes) : new Set()),
    [relationshipTypes, writeRelationshipTypes],
  );

  // Stable array for the viewer prop (the host keys off its sorted contents).
  const relationshipTypeFilterArray = useMemo(
    () => [...enabledRelationshipTypes],
    [enabledRelationshipTypes],
  );

  // Bucket a cluster's twins by their model (dtmi), so a big mixed cluster's menu
  // lists a few model groups instead of every twin. One pass over the tables per
  // right-click (rare). Returns a single unlabeled group when the model tables
  // aren't available — the caller then shows the flat twin list.
  const groupClusterMembers = useCallback(
    (members: CtxTwin[]): ModelGroup[] => {
      if (!db?.digital_twin?.iter || !db?.dtdl_interface?.iter)
        return [{ dtmi: '', label: '', twins: members }];
      const ids = new Set(members.map((m) => m.twinId));
      const dtmiOf = new Map<string, string>();
      for (const t of Array.from(db.digital_twin.iter()) as Array<{
        twinId: string;
        dtmi: string;
      }>) {
        if (ids.has(t.twinId)) dtmiOf.set(t.twinId, t.dtmi);
      }
      const labelOf = new Map<string, string>();
      for (const m of Array.from(db.dtdl_interface.iter()) as Array<{
        dtmi: string;
        displayName?: { entries?: Array<{ value: string }> };
      }>) {
        labelOf.set(m.dtmi, modelDisplayName(m));
      }
      const byDtmi = new Map<string, CtxTwin[]>();
      for (const m of members) {
        const dtmi = dtmiOf.get(m.twinId) ?? '';
        const arr = byDtmi.get(dtmi);
        if (arr) arr.push(m);
        else byDtmi.set(dtmi, [m]);
      }
      return [...byDtmi.entries()]
        .map(([dtmi, twins]): ModelGroup => ({
          dtmi,
          label: labelOf.get(dtmi) ?? (dtmi ? modelDisplayName({ dtmi }) : 'Unknown'),
          twins,
        }))
        .sort((a, b) => a.label.localeCompare(b.label));
    },
    [db],
  );

  // Remove a custom (per-twin) relationship filter: turn it off in the viewer
  // and drop it from the list.
  const removeCustomRelationship = useCallback(
    (twinId: string) => setTwinRelationshipsShown(twinId, false),
    [setTwinRelationshipsShown],
  );

  const ctxEditTwin = useCallback(
    (twinId: string) => {
      // Select IN THE VIEWER, not just in host state. The gizmo attaches to the
      // viewer's own SelectedTwin, and a right-click does not select (see
      // `handle_context_menu_clicks` — it only emits the menu). Without this,
      // "Move & rotate" turned author mode on with no target and no gizmo ever
      // appeared unless the twin happened to be left-clicked first.
      viewerRef.current?.select(twinId);
      setSelectedTwinId(twinId);
      if (hostEditRef.current) hostEditRef.current.onChange(twinId);
      else setEditTwin(true);
      // One authoring tool at a time, this way round too: a draw or edit goes.
      setDraw(null);
      setDrawFootprintFor(null);
      setCtxMenu(null);
    },
    [setDraw],
  );

  // The viewer moves the twin and posts `twinTransform`, which
  // `handleTwinTransform` persists and toasts; only a bad outcome needs a
  // word here. A pre-16 viewer never answers, so the promise is advisory.
  const ctxSnapToGround = useCallback(
    (twinId: string) => {
      setCtxMenu(null);
      void viewerRef.current?.snapToGround(twinId).then((done) => {
        if (done.outcome === 'completed') return;
        setToast({
          message: `Could not snap "${nameOf(twinId)}" to ground${done.reason ? `: ${done.reason}` : ''}.`,
          severity: 'error',
        });
      });
    },
    [nameOf, setToast],
  );

  const ctxDeleteTwin = useCallback(
    (twinId: string) => {
      setCtxMenu(null);
      setConfirm({
        title: 'Delete twin',
        body: `Delete twin "${labelWithId(twinId)}"? This permanently removes it and cannot be undone.`,
        confirmLabel: 'Delete twin',
        onConfirm: async () => {
          setConfirm(null);
          if (!client) return;
          try {
            await (client as CoreDbConnection).reducers.deleteTwin({ twinId });
            setToast({ message: `Deleted twin "${labelWithId(twinId)}".`, severity: 'success' });
            setSelectedTwinId((cur) => (cur === twinId ? null : cur));
          } catch (err) {
            setToast({
              message: err instanceof Error ? err.message : 'Failed to delete twin',
              severity: 'error',
            });
          }
        },
      });
    },
    [client, labelWithId, setToast],
  );

  const handleClose = useCallback(() => {
    setDrawerOpen(false);
    // Drop any relationship scope so the next twin selection opens the whole
    // twin, not a stale filtered instance.
    setScopedRelationshipId(null);
  }, []);

  const dragHasTwin = useCallback(
    (e: React.DragEvent): boolean =>
      !!dragMimes &&
      (e.dataTransfer.types.includes(dragMimes.model) ||
        e.dataTransfer.types.includes(dragMimes.twinId)),
    [dragMimes],
  );

  // The drag *source* is the Models widget — a different dashboard dock panel,
  // not a descendant of this viewer — so we can't detect the drag via React
  // props here. Listen at the window instead: any dragstart carrying a twin
  // type flips on a full-viewport overlay (above the iframe) that captures the
  // drop. The embedded <iframe> otherwise swallows drag events over the 3D area.
  useEffect(() => {
    if (!dragMimes) return;
    const onWindowDragStart = (e: DragEvent) => {
      const types = e.dataTransfer?.types;
      if (!types?.includes(dragMimes.model) && !types?.includes(dragMimes.twinId)) return;
      // Defer: mutating the DOM (mounting the overlay) synchronously inside the
      // dragstart handler cancels the drag in Chrome. Let dragstart finish first.
      setTimeout(() => setDragActive(true), 0);
    };
    // dragend always fires on the source when the drag finishes (drop OR
    // cancel), so it reliably clears the overlay — it can't get stuck.
    const onWindowDragEnd = () => setDragActive(false);
    window.addEventListener('dragstart', onWindowDragStart);
    window.addEventListener('dragend', onWindowDragEnd);
    return () => {
      window.removeEventListener('dragstart', onWindowDragStart);
      window.removeEventListener('dragend', onWindowDragEnd);
    };
  }, [dragMimes]);

  const handleDragOver = useCallback(
    (e: React.DragEvent) => {
      if (!dragHasTwin(e)) return;
      e.preventDefault(); // allow drop
      e.dataTransfer.dropEffect = 'copy';
    },
    [dragHasTwin],
  );

  // Drop stages a draft twin — no DB write here. The unique id is computed
  // against both existing twins and other drafts so each draft is distinct.
  const handleDrop = useCallback(
    (e: React.DragEvent) => {
      if (!dragHasTwin(e)) return;
      e.preventDefault();
      setDragActive(false);

      // Drop point in canvas-relative CSS px — the canvas shares the viewport
      // origin (see onContextMenu, which maps the reverse direction). Both drop
      // kinds send these to the viewer's raycast.
      const rect = viewportRef.current?.getBoundingClientRect();
      const canvasX = e.clientX - (rect?.left ?? 0);
      const canvasY = e.clientY - (rect?.top ?? 0);

      // An EXISTING twin: nothing is staged and nothing is created — the drop
      // only resolves a coordinate and writes it. Reuses the SAME viewer
      // round-trip as the draft path (`placePendingTwin` is id-agnostic: it
      // raycasts, un-projects through the live project origin, and always
      // replies), with the id prefixed so `handlePendingTwinPlaced` can tell
      // the two drops apart. Draft ids are `draft-N`, so they cannot collide.
      const existingRaw = dragMimes ? e.dataTransfer.getData(dragMimes.twinId) : '';
      if (existingRaw) {
        let twinId: string | undefined;
        try {
          twinId = (JSON.parse(existingRaw) as { twinId?: string }).twinId;
        } catch {
          return;
        }
        if (!twinId) return;
        viewerRef.current?.placePendingTwin(`${PLACE_EXISTING_PREFIX}${twinId}`, canvasX, canvasY);
        return;
      }

      const raw = dragMimes ? e.dataTransfer.getData(dragMimes.model) : '';
      if (!raw) return;
      let payload: { dtmi?: string; name?: string };
      try {
        payload = JSON.parse(raw);
      } catch {
        return;
      }
      const dtmi = payload.dtmi;
      if (!dtmi) return;
      const name = payload.name || modelDisplayName({ dtmi }) || 'Twin';

      const localId = stageDraft(dtmi, name);

      // Drop-to-place: ask the viewer to raycast this draft at the drop point so
      // its placeholder lands under the cursor (a ground hit, or the air fallback
      // in a terrain-less scene like ISS). The viewer replies with
      // `pendingTwinPlaced`, which writes the coordinate onto the draft.
      viewerRef.current?.placePendingTwin(localId, canvasX, canvasY);

      // Fly to the placeholder now; the placed reply re-frames it at the resolved
      // point. Keeping this also covers an older viewer bundle that predates
      // `placePendingTwin` (no reply → placeholder stays, camera still moves).
      viewerRef.current?.focusTwin(localId);
    },
    [dragHasTwin, dragMimes, stageDraft],
  );

  // Reply to a drop-to-place: write the viewer's resolved coordinate onto the
  // draft so Confirm persists it (via add_twin_complete), then re-frame the
  // camera on the now-correctly-placed placeholder.
  const handlePendingTwinPlaced = useCallback(
    (msg: PendingTwinPlacedMessage) => {
      // Existing-twin drop: write the resolved coordinate straight through.
      // `update_twin_static_location` journals `TwinMoved`, so this is undoable
      // from History like any other move, and it is safe on a Dynamic twin —
      // it keeps Dynamic mode and updates only the seed pose, so a mis-drop
      // cannot stop a stream-following vehicle.
      if (msg.id.startsWith(PLACE_EXISTING_PREFIX)) {
        const twinId = msg.id.slice(PLACE_EXISTING_PREFIX.length);
        if (!client) return;
        void (async () => {
          try {
            await (client as CoreDbConnection).reducers.updateTwinStaticLocation({
              twinId,
              latitude: msg.lat,
              longitude: msg.lon,
              elevation: msg.elev,
            });
            setToast({
              message: `Placed "${nameOf(twinId)}": ${msg.lat.toFixed(6)}, ${msg.lon.toFixed(6)} @ ${fmtElevation(msg.elev, units)}`,
              severity: 'success',
            });
          } catch (err) {
            setToast({
              message: err instanceof Error ? err.message : `Failed to place "${nameOf(twinId)}"`,
              severity: 'error',
            });
          }
        })();
        return;
      }

      setDraftAt(msg.id, { lat: msg.lat, lon: msg.lon, elev: msg.elev });
      focusDraft(msg.id);
    },
    [client, nameOf, setToast, setDraftAt, focusDraft, units],
  );

  // Click-to-place: the viewer reports the ground coordinate under an authoring
  // click that hit no twin, and we commit the ACTIVE draft there. This is the
  // half of the drop flow that was missing — a dropped model used to land on an
  // arbitrary placeholder row near the scene centre with no location at all.
  //
  // No pending draft → ignore. Authoring mode is also on for the move/rotate
  // gizmo, and a ground click there is just a deselect; creating a twin out of
  // it would be a surprise write.
  //
  // The in-flight latch is a ref, not `busyIds`: two quick ground clicks would
  // both pass `confirmPending`'s validation (its only collision test is a scan
  // of `db.digital_twin`, which can't see a row that hasn't round-tripped yet)
  // and the second `add_twin_complete` would come back as a spurious
  // "already exists" error on a flow the user saw succeed. A ref also keeps the
  // callback identity stable — re-creating it re-registers the viewer's message
  // listener.
  const placingRef = useRef<string | null>(null);
  const handleGroundPicked = useCallback(
    (msg: GroundPickedMessage) => {
      const target = pendingTwins.find((p) => p.localId === activeLocalId) ?? pendingTwins[0];
      if (!target || placingRef.current === target.localId) return;
      placingRef.current = target.localId;
      void confirmPending(target.localId, { lat: msg.lat, lon: msg.lon, elev: msg.elev }).finally(
        () => {
          placingRef.current = null;
        },
      );
    },
    [pendingTwins, activeLocalId, confirmPending],
  );

  // One compact twin row — opens the twin's action menu on CLICK (hover would
  // make a long list unscrollable). Shared by the flat cluster list, each model
  // group's submenu, and a single-twin model group (which shows as a twin row).
  const renderTwinRow = (m: CtxTwin): React.ReactNode => (
    <MenuItem
      key={m.twinId}
      dense
      selected={twinSubmenu?.twin.twinId === m.twinId}
      onClick={(e) => setTwinSubmenu({ anchor: e.currentTarget, twin: m })}
      sx={{ py: 0.25, minHeight: 0 }}
    >
      <ListItemText
        primary={nameOf(m.twinId)}
        primaryTypographyProps={{ variant: 'body2', noWrap: true, fontSize: 13 }}
        title={m.twinId}
      />
      <ChevronRightIcon fontSize="small" sx={{ ml: 1, opacity: 0.6 }} />
    </MenuItem>
  );

  // A cluster list (twins OR model groups) always gets a filter box so it's
  // searchable at any length.
  const twinMatches = (m: CtxTwin, q: string): boolean =>
    nameOf(m.twinId).toLowerCase().includes(q) || m.twinId.toLowerCase().includes(q);
  const renderFilterBox = (placeholder: string): React.ReactNode => (
    <Box sx={{ px: 1, py: 0.5 }}>
      <TextField
        size="small"
        fullWidth
        autoFocus
        placeholder={placeholder}
        value={menuFilter}
        onChange={(e) => setMenuFilter(e.target.value)}
        // Let letters/arrows reach the input (not the menu's type-ahead),
        // but keep Escape closing the menu.
        onKeyDown={(e) => {
          if (e.key !== 'Escape') e.stopPropagation();
        }}
        inputProps={{ 'aria-label': placeholder }}
      />
    </Box>
  );
  const noMatchRow = (
    <MenuItem dense disabled>
      <ListItemText
        primary="No match"
        primaryTypographyProps={{ variant: 'body2', fontSize: 13 }}
      />
    </MenuItem>
  );

  // A cluster twin list (flat single-model list, or a model group's submenu).
  const renderTwinList = (twins: CtxTwin[]): React.ReactNode => {
    const q = menuFilter.trim().toLowerCase();
    const shown = q ? twins.filter((m) => twinMatches(m, q)) : twins;
    return (
      <>
        {renderFilterBox('Filter twins…')}
        {shown.length > 0 ? shown.map(renderTwinRow) : noMatchRow}
      </>
    );
  };

  // The top level of a multi-model cluster: one row per model group (or a direct
  // twin row for a single-twin model). Filters by model name OR twin name.
  const renderGroupList = (groups: ModelGroup[]): React.ReactNode => {
    const q = menuFilter.trim().toLowerCase();
    const shown = q
      ? groups.filter(
          (g) =>
            (g.label || '').toLowerCase().includes(q) || g.twins.some((m) => twinMatches(m, q)),
        )
      : groups;
    return (
      <>
        {renderFilterBox('Filter…')}
        {shown.length > 0
          ? shown.map((g) =>
              // A group of ONE twin has no list to open — render it as a direct
              // twin row (opens its action menu), no submenu, no "— 1".
              g.twins.length === 1 ? (
                renderTwinRow(g.twins[0])
              ) : (
                <MenuItem
                  key={g.dtmi}
                  dense
                  // Click, not hover, so the group list stays scrollable.
                  selected={modelSubmenu?.group.dtmi === g.dtmi}
                  onClick={(e) => {
                    setModelSubmenu({ anchor: e.currentTarget, group: g });
                    setTwinSubmenu(null);
                    setMenuFilter('');
                  }}
                  sx={{ py: 0.25, minHeight: 0 }}
                >
                  <ListItemText
                    primary={`${g.label || 'Other'} — ${g.twins.length}`}
                    primaryTypographyProps={{
                      variant: 'body2',
                      noWrap: true,
                      fontSize: 13,
                      fontWeight: 500,
                    }}
                  />
                  <ChevronRightIcon fontSize="small" sx={{ ml: 1, opacity: 0.6 }} />
                </MenuItem>
              ),
            )
          : noMatchRow}
      </>
    );
  };

  // Remove part `part` of a Multi* property (both geo menus): the host's
  // removal, else one write of the value without it. The page's own write
  // moves no edit (both menus offer it only while none is armed). A host that
  // arms its own picks of a part passes `onRemoveGeoPart`, so it can shift the
  // index of a pick on a later part.
  const removeGeoPart = (twinId: string, prop: GeoProperty, part: number) => {
    if (onRemoveGeoPart) return onRemoveGeoPart(twinId, prop, part);
    if (!client) return;
    const { propertyName } = prop;
    const stored = storedGeoValue(db?.complex_property?.iter() ?? [], twinId, propertyName);
    (client as CoreDbConnection).reducers
      .updatePropertyComplex({
        twinId,
        propertyName,
        value: {
          tag: 'Geospatial',
          value: withoutPart(stored, prop.kind, part),
        } as unknown as Parameters<
          CoreDbConnection['reducers']['updatePropertyComplex']
        >[0]['value'],
      })
      .catch((err: unknown) =>
        setToast({
          message: err instanceof Error ? err.message : 'Failed to remove the part',
          severity: 'error',
        }),
      );
  };

  // Snap a right-clicked shape (a single shape, or one part of a Multi*
  // property) to the ground under it: sample every vertex in the viewer, the
  // twin's own meshes excluded, and write the value once. When some vertices
  // find nothing under them, `snapMiss` asks what to do with those.
  const snapMiss = useSnapMissDialog();
  // One geospatial value written through the user's own connection.
  const writeGeospatial = (twinId: string, propertyName: string, value: GeoValue) =>
    (client as CoreDbConnection).reducers.updatePropertyComplex({
      twinId,
      propertyName,
      value: {
        tag: 'Geospatial',
        value,
      } as unknown as Parameters<CoreDbConnection['reducers']['updatePropertyComplex']>[0]['value'],
    });
  const snapGeoShape = async (twinId: string, prop: GeoProperty, part: number | null) => {
    const { propertyName, kind } = prop;
    const stored = storedGeoValue(db?.complex_property?.iter() ?? [], twinId, propertyName);
    const points = groundSamplePoints(stored, kind, part);
    const viewer = viewerRef.current;
    if (!client || !viewer || !points?.length) return;
    const fail = (err: unknown) =>
      setToast({
        message: err instanceof Error ? err.message : 'Failed to snap to the ground',
        severity: 'error',
      });
    let elevs: (number | null)[];
    try {
      elevs = await viewer.sampleGround(points, twinId);
    } catch (err) {
      return fail(err);
    }
    const heights = await snapMiss.heights(stored, kind, part, elevs);
    if (heights == null) return;
    if (typeof heights === 'string') return setToast({ message: heights, severity: 'error' });
    const value = snappedIfUnchanged(
      storedGeoValue(db?.complex_property?.iter() ?? [], twinId, propertyName),
      kind,
      part,
      points,
      heights,
    );
    if (!value) {
      return setToast({
        message: 'The shape changed while snapping, try again',
        severity: 'error',
      });
    }
    const what = part != null ? `${propertyName} part ${part + 1}` : propertyName;
    try {
      await writeGeospatial(twinId, propertyName, value);
      setToast({
        message: `Snapped ${snappedCount(elevs)} points of ${what} to the ground`,
        severity: 'success',
      });
    } catch (err) {
      fail(err);
    }
  };

  // An agent's batch snap (`snapRequest`): confirm, sample every shape in
  // turn (a newer sampleGround interrupts an older one, so never in
  // parallel), one miss question for the batch, then one write per property.
  const runSnapBatch = async (req: SnapRequest) => {
    const viewer = viewerRef.current;
    const toastError = (message: string) => setToast({ message, severity: 'error' });
    if (!viewer || !client) return;
    if (!canEdit) {
      return toastError(
        "Turbot asked to snap shapes to the ground, but you can't edit this project",
      );
    }
    const rows = () => db?.complex_property?.iter() ?? [];
    const targets = batchSnapTargets(rows(), req.twinIds, req.propertyName);
    const shapes = targets.reduce((n, t) => n + t.parts.length, 0);
    if (!shapes)
      return toastError('Turbot asked to snap shapes to the ground, but those twins have none');
    if (shapes > MAX_SNAP_BATCH_SHAPES) {
      return toastError(
        `Turbot asked to snap ${shapes} shapes, more than ${MAX_SNAP_BATCH_SHAPES} at once: ask for fewer twins`,
      );
    }
    const twins = new Set(targets.map((t) => t.twinId)).size;
    const ok = await snapMiss.confirm(
      `Snap ${shapes} ${shapes === 1 ? 'shape' : 'shapes'} to the ground?`,
      `Turbot asked to give every vertex of ${shapes} ${shapes === 1 ? 'shape' : 'shapes'} on ` +
        `${twins} ${twins === 1 ? 'twin' : 'twins'} the height of the ground under it. ` +
        'Each property is one change you can undo from Edit History.',
    );
    if (!ok) return;

    type Sampled = {
      target: SnapTarget;
      part: number | null;
      stored: GeoValue | null;
      points: GeoVertex[];
      elevs: (number | null)[];
    };
    const sampled: Sampled[] = [];
    for (const target of targets) {
      const stored = storedGeoValue(rows(), target.twinId, target.propertyName);
      for (const part of target.parts) {
        const points = groundSamplePoints(stored, target.kind, part);
        if (!points?.length) continue;
        try {
          const elevs = await viewer.sampleGround(points, target.twinId);
          sampled.push({ target, part, stored, points, elevs });
        } catch (err) {
          return toastError(err instanceof Error ? err.message : 'Failed to snap to the ground');
        }
      }
    }

    const partial = sampled.filter(
      (s) => s.elevs.some((e) => e == null) && s.elevs.some((e) => e != null),
    );
    let mode: SnapMissMode | null = req.misses && req.misses !== 'ask' ? req.misses : null;
    if (partial.length && !mode) {
      const missed = partial.reduce((n, s) => n + s.elevs.filter((e) => e == null).length, 0);
      const total = partial.reduce((n, s) => n + s.elevs.length, 0);
      const can = (m: SnapMissMode) =>
        partial.some((s) => resolveSnapMisses(s.stored, s.target.kind, s.part, s.elevs, m));
      mode = await snapMiss.ask(missed, total, can('fill'), can('keep'));
      if (!mode) return;
    }
    const heightsOf = (s: Sampled): (number | null)[] | null =>
      s.elevs.every((e) => e != null)
        ? (s.elevs as number[])
        : mode && s.elevs.some((e) => e != null)
          ? resolveSnapMisses(s.stored, s.target.kind, s.part, s.elevs, mode)
          : null;

    let snapped = 0;
    let skipped = shapes - sampled.length;
    let moved = 0;
    let failed = 0;
    for (const target of targets) {
      const done = sampled
        .filter((s) => s.target === target)
        .map((s) => ({ part: s.part, sampled: s.points, heights: heightsOf(s) }));
      const ready = done.filter(
        (d): d is typeof d & { heights: (number | null)[] } => d.heights != null,
      );
      skipped += done.length - ready.length;
      if (!ready.length) continue;
      const fresh = storedGeoValue(rows(), target.twinId, target.propertyName);
      const value = snappedPartsIfUnchanged(fresh, target.kind, ready);
      if (!value) {
        moved += ready.length;
        continue;
      }
      try {
        await writeGeospatial(target.twinId, target.propertyName, value);
        snapped += ready.length;
      } catch {
        failed += ready.length;
      }
    }
    const notes = [
      skipped && `${skipped} skipped, not enough ground under them`,
      moved && `${moved} changed while snapping`,
      failed && `${failed} failed to save`,
    ].filter(Boolean);
    setToast({
      message: `Snapped ${snapped} of ${shapes} shapes to the ground${notes.length ? `; ${notes.join(', ')}` : ''}`,
      severity: snapped ? 'success' : 'error',
    });
  };
  const ranSnapRequest = useRef<string | null>(null);
  useEffect(() => {
    if (!snapRequest || ranSnapRequest.current === snapRequest.id) return;
    if (viewerLevel < 40 || !db || !client) return;
    ranSnapRequest.current = snapRequest.id;
    void runSnapBatch(snapRequest);
    // runSnapBatch reads this render's state; the request id gates the run.
    // eslint-disable-next-line react-hooks/exhaustive-deps
  }, [snapRequest, viewerLevel, db, client]);

  // The full per-twin action list — the body of the single-marker menu AND of
  // each member's submenu in a cluster menu. Labels, icons and order come from
  // the shared TwinMenu; this only says which actions the viewer offers.
  const renderTwinActions = (twin: CtxTwin): React.ReactNode => {
    const id = twin.twinId;
    const editing = editTwinId === id;
    const geoProps = canEdit && !draw ? (geoPropertiesFor?.(id) ?? []) : [];
    const notMovable = {
      disabled: !twin.editable,
      reason: twin.notEditableReason ?? 'This twin cannot be moved in the viewer',
    };
    const actions: TwinMenuActions = {
      properties: { run: () => ctxProperties(id) },
      focus: { run: () => ctxFocus(id) },
      follow: {
        run: () => ctxFollow(id),
        label: followLabel(id, followingTwinId === id),
        description: followingTwinId === id ? 'Release the camera from this twin' : undefined,
      },
      relationships: {
        run: () => ctxToggleRelationships(id),
        label: relationshipTwins.has(id) ? 'Hide relationships' : undefined,
        description: relationshipTwins.has(id)
          ? "Remove this twin's relationship lines from every view"
          : undefined,
      },
      ...(canEdit && {
        moveRotate: {
          ...notMovable,
          label: editing ? 'Stop editing' : undefined,
          description: editing ? 'Leave Move & rotate' : undefined,
          run: () => (editing ? stopEditing() : ctxEditTwin(id)),
        },
        snapToGround: { ...notMovable, run: () => ctxSnapToGround(id) },
        ...(onDuplicateTwin && { duplicate: { run: () => onDuplicateTwin(id) } }),
        createRelationship: {
          run: () => enterRelCreation(id),
          disabled: !!draw,
          reason: 'Finish or cancel drawing first',
        },
        deleteTwin: { run: () => ctxDeleteTwin(id) },
      }),
      // One entry for every geospatial property, a submenu row each; while a
      // draw is up the entry is its Cancel instead.
      ...(canEdit &&
        draw && {
          draw: {
            label: drawDoneLabel(draw),
            description: 'Close the geospatial drawing tool',
            run: () => setDraw(null),
          },
        }),
      ...(geoProps.length > 0 && {
        draw: {
          caption: `Geospatial properties · ${geoProps.length}`,
          // Edit in place needs a level 13 viewer; an older bundle redraws.
          items: geoMenuRows(
            geoProps,
            (p, kind, mode) => armDraw(id, p, kind, mode),
            viewerRef.current?.supports(13) ?? false,
            onPickGeoPoint && ((p) => onPickGeoPoint(id, p)),
            {
              onRemovePart: (p, part) => removeGeoPart(id, p, part),
              onDeleteValue: onDeleteGeoValue && ((p) => onDeleteGeoValue(id, p)),
              onHover: (p, part, on) => {
                onGeoHover?.(id, p.propertyName, part, on);
                if (hostGeoHighlight === undefined) {
                  setOwnGeoHighlight(
                    on ? { twinId: id, propertyName: p.propertyName, part } : null,
                  );
                }
              },
            },
          ),
        },
      }),
    };
    const extra = (contextMenuItems ?? []).filter((item) => item.visible?.(id) !== false);
    return [
      ...twinMenuItems(actions, closeCtxMenu, (anchor, action) =>
        setActionSubmenu({ anchor, action }),
      ),
      extra.length > 0 && <Divider key="host-divider" />,
      ...extra.map((item) => (
        <MenuItem
          key={item.id}
          disabled={item.disabled}
          onClick={() => {
            closeCtxMenu();
            item.onSelect(id);
          }}
        >
          {item.icon && <ListItemIcon>{item.icon}</ListItemIcon>}
          <ListItemText>{item.label}</ListItemText>
        </MenuItem>
      )),
    ];
  };

  // A right-clicked geo shape's menu (level 28): the Geospatial submenu's row
  // for that shape (`geoShapeMenuRows`), arming exactly as the submenu does.
  const renderGeoMenu = (at: GeoContextMenuMessage): React.ReactNode => {
    const { twinId, propertyName } = at;
    const shape = geoShapeOf(geoPropertiesFor?.(twinId) ?? [], propertyName, at.part);
    return (
      <GeoPropertyMenu
        anchor={at}
        twinId={twinId}
        name={nameOf(twinId)}
        property={shape?.property ?? null}
        part={shape?.part ?? null}
        onClose={() => setGeoMenu(null)}
        {...(canEdit && {
          onDraw: (p: GeoProperty, kind: PathKind, mode: PathDrawMode) =>
            armDraw(twinId, p, kind, mode),
          onPick: onPickGeoPoint && ((p: GeoProperty) => onPickGeoPoint(twinId, p)),
          editInPlace: viewerRef.current?.supports(13) ?? false,
          onRemovePart: () => {
            if (shape?.part != null) removeGeoPart(twinId, shape.property, shape.part);
          },
          ...(onDeleteGeoValue &&
            shape && { onDeleteValue: () => onDeleteGeoValue(twinId, shape.property) }),
          ...(shape &&
            viewerRef.current?.supports(40) && {
              onSnapToGround: () => void snapGeoShape(twinId, shape.property, shape.part),
            }),
          armed: draw && { label: drawDoneLabel(draw), run: () => setDraw(null) },
        })}
        onProperties={() => ctxProperties(twinId)}
        {...(viewerRef.current?.supports(7) && {
          onDrive: (p: GeoProperty, part: number | null, reverse: boolean) =>
            driveLine(twinId, p, part, reverse),
        })}
      />
    );
  };

  const CameraModeIcon = CAMERA_MODE_ICON[cameraMode];
  if (!token || !orgId || !projectId) return null;

  return (
    <Box sx={{ display: 'flex', width: '100%', height: '100%', minHeight: 0 }}>
      <Box ref={viewportRef} sx={{ flex: 1, minWidth: 0, position: 'relative' }}>
        {/* Left tool rail — one small button per tool; its flyout opens in the
            container below. The bevy F3 overlay starts at left:64px to clear
            this (debug_overlay/mod.rs). The host's own rail hangs off the
            bottom of the SAME container: one surface, so the two rails line up
            by construction rather than by two sets of matching styles. */}
        <ToolRail
          collapsible
          open={railOpen}
          spotlightId={hidden.has('layers') ? undefined : 'viewer-layers'}
          onToggle={(open) => {
            setRailOpen(open);
            if (!open) closeTool();
          }}
          sx={{ position: 'absolute', top: 12, left: 12, zIndex: 3 }}
        >
          {!hidden.has('layers') && (
            <ToolRailButton
              title="Background layers"
              icon={<ActionIcon.layers fontSize="small" />}
              // A folded rail hides this button: the rail's burger carries the id then.
              spotlightId={railOpen ? 'viewer-layers' : undefined}
              onClick={() => toggleTool('layers')}
              active={activeTool === 'layers'}
            />
          )}
          {!hidden.has('trajectories') && movingTwins.length > 0 && (
            <ToolRailButton
              title="History (trails & replay)"
              ariaLabel="History"
              icon={<ViewIcon.history fontSize="small" />}
              onClick={() => toggleTool('trajectories')}
              active={activeTool === 'trajectories'}
            />
          )}
          {!hidden.has('timeline') && plannedTwins.length > 0 && (
            <ToolRailButton
              title={
                timeline.date != null && timeline.hidden.length > 0
                  ? `Timeline (development schedule): ${fmtDay(timeline.date)}, ${timeline.hidden.length} hidden`
                  : 'Timeline (development schedule)'
              }
              ariaLabel="Timeline"
              icon={
                // The dot says the timeline is hiding twins — it does by default
                // now (today), with the flyout closed.
                <Badge variant="dot" color="primary" invisible={timeline.hidden.length === 0}>
                  <ActionIcon.timeline fontSize="small" />
                </Badge>
              }
              onClick={() => toggleTool('timeline')}
              active={activeTool === 'timeline'}
            />
          )}
          {!hidden.has('ground') && (
            <ToolRailButton
              title="Map type"
              icon={<MapIcon fontSize="small" />}
              onClick={() => toggleTool('ground')}
              active={activeTool === 'ground'}
            />
          )}
          {!hidden.has('visibility') && (
            <ToolRailButton
              title="Display"
              ariaLabel="Display settings"
              icon={<ActionIcon.show fontSize="small" />}
              onClick={() => toggleTool('visibility')}
              active={activeTool === 'visibility'}
            />
          )}
          {/* Camera rig — mode switcher + tuning, below the other tools. Its
              panel opens in the same flyout as every other tool; the viewer is
              driven from this state (controlled rig on TwinViewer3D). */}
          {!hidden.has('camera') && (
            <ToolRailButton
              title={`Camera controls: ${CAMERA_MODE_LABEL[cameraMode]}`}
              ariaLabel="Camera controls"
              icon={<VideocamIcon fontSize="small" />}
              onClick={() => toggleTool('camera')}
              active={activeTool === 'camera'}
            />
          )}
          {hostRail && (
            <>
              <Divider />
              {hostRailLabel && (
                <Typography
                  variant="caption"
                  sx={{
                    px: 0.5,
                    pt: 0.5,
                    textAlign: 'center',
                    color: 'text.secondary',
                    fontSize: 10,
                    lineHeight: 1.4,
                  }}
                >
                  {hostRailLabel}
                </Typography>
              )}
              {hostRail}
            </>
          )}
        </ToolRail>
        {/* Camera mode indicator beside the burger: always on screen, faint so
            it stays out of the scene, and a shortcut into the camera panel.
            The rail button keeps the camera icon so the tool stays findable.
            Below the flyout (zIndex 2), which covers it while a tool is open. */}
        {!hidden.has('camera') && (
          <Tooltip
            title={`Camera: ${CAMERA_MODE_LABEL[cameraMode]}. Open camera controls`}
            placement="right"
          >
            <IconButton
              size="small"
              aria-label={`Camera mode: ${CAMERA_MODE_LABEL[cameraMode]}`}
              onClick={() => {
                setRailOpen(true);
                setActiveTool('camera');
              }}
              sx={{
                position: 'absolute',
                top: 12,
                left: 60,
                zIndex: 2,
                bgcolor: 'background.paper',
                opacity: 0.4,
                '&:hover': { bgcolor: 'background.paper', opacity: 1 },
              }}
            >
              <CameraModeIcon fontSize="small" />
            </IconButton>
          </Tooltip>
        )}
        {/* Measure: a standalone button on the stage edge, not in the rail, so
            it is reached the same way in every client (Unreal has it top right,
            left of its menu). Left of the viewer's Fit to view button (top:8,
            right:8); a host's top-right overlay (the webclient's project
            location) stacks under that one, so this row stays clear. */}
        {canMeasure && (
          <Tooltip title={MEASURE_TOOLTIP} placement="left">
            <IconButton
              size="small"
              aria-label="Measure"
              aria-pressed={measuring}
              onClick={() => {
                // Arming measure ends a draw in the viewer; end it here too.
                if (!measuring) {
                  setDraw(null);
                  setDrawFootprintFor(null);
                  sightlineDispatch({ type: 'disarm' });
                }
                setMeasuring(!measuring);
                setMeasurement(null);
              }}
              sx={{
                position: 'absolute',
                top: 5,
                right: 52,
                zIndex: 3,
                width: 36,
                height: 36,
                ...(measuring
                  ? {
                      color: 'primary.contrastText',
                      bgcolor: 'primary.main',
                      '&:hover': { bgcolor: 'primary.main' },
                    }
                  : {
                      bgcolor: 'background.paper',
                      opacity: 0.4,
                      '&:hover': { bgcolor: 'background.paper', opacity: 1 },
                    }),
              }}
            >
              <ActionIcon.measure fontSize="small" />
            </IconButton>
          </Tooltip>
        )}
        {/* Sightline: left of Measure, same pattern. */}
        {canSightline && (
          <Tooltip
            title={
              hasSightlineLines
                ? 'Sightline: drive a line at eye height, looking along the road or at a twin'
                : 'No line properties in view. Draw one in the 3D viewer or import one'
            }
            placement="left"
          >
            <Box
              component="span"
              sx={{ position: 'absolute', top: 5, right: canMeasure ? 96 : 52, zIndex: 3 }}
            >
              <IconButton
                size="small"
                aria-label="Sightline"
                aria-pressed={sightline.armed}
                disabled={!hasSightlineLines && !sightline.armed}
                onClick={() => {
                  if (!sightline.armed) armSightline();
                  sightlineDispatch({ type: sightline.armed ? 'disarm' : 'arm' });
                }}
                sx={{
                  width: 36,
                  height: 36,
                  ...(sightline.armed
                    ? {
                        color: 'primary.contrastText',
                        bgcolor: 'primary.main',
                        '&:hover': { bgcolor: 'primary.main' },
                      }
                    : {
                        bgcolor: 'background.paper',
                        opacity: 0.4,
                        '&:hover': { bgcolor: 'background.paper', opacity: 1 },
                      }),
                }}
              >
                <ActionIcon.sightline fontSize="small" />
              </IconButton>
            </Box>
          </Tooltip>
        )}
        {/* Flyout container — the open tool's panel, to the right of the rail.
            The panels stay mounted while hidden (they gate on `open`
            themselves): TrajectoryPanel's enabled-trail state and
            LayersWidget's subscription must survive close/reopen. */}
        <Box
          sx={{
            position: 'absolute',
            top: 12,
            left: 60,
            bottom: 12,
            zIndex: 3,
            display: 'flex',
            alignItems: 'flex-start',
            pointerEvents: 'none',
            '& > *': { pointerEvents: 'auto' },
          }}
        >
          {!hidden.has('layers') && (
            <LayersWidget
              // Local surface toggles are keyed by surface id, which is
              // per-project: a project switch must start them afresh.
              key={projectId}
              open={activeTool === 'layers'}
              onClose={closeTool}
              onSurfaceVisibility={setSurfaceVisibility}
              onLayerVisibility={setLayerVisibility}
              aligning={aligning}
              onToggleAlign={() => {
                // Outside a state updater: putting a draw away may call the host.
                const next = !aligning;
                if (next) {
                  setDraw(null);
                  setDrawFootprintFor(null);
                }
                setAligning(next);
                setToast(
                  next
                    ? {
                        message:
                          'Alignment armed — click the misplaced geometry, then where it belongs. Enter applies, H hides.',
                        severity: 'success',
                      }
                    : { message: 'Alignment off.', severity: 'success' },
                );
              }}
              onHoverFootprint={hoverFootprint}
              onDrawFootprint={(surfaceId) => {
                // One tool, one destination: putting away a twin-property draw
                // here is what keeps the viewer's armed state and ours in step.
                setDraw(null);
                setAligning(false);
                setDrawFootprintFor(surfaceId);
                setToast({
                  message:
                    'Click the footprint outline on the ground — Enter to finish, Esc to cancel.',
                  severity: 'success',
                });
              }}
            />
          )}
          {!hidden.has('trajectories') && (
            <TrajectoryPanel
              open={activeTool === 'trajectories'}
              onClose={closeTool}
              movingTwins={movingTwins}
              onTrailsChange={setTrails}
              rangeMinutes={rangeMinutes}
              onRangeChange={setRangeMinutes}
              selectedTwinId={selectedTwinId}
            />
          )}
          {!hidden.has('timeline') && (
            <TimelinePanel
              open={activeTool === 'timeline'}
              twins={plannedTwins}
              timeline={timeline}
              viewerRef={viewerRef}
            />
          )}
          {!hidden.has('ground') && activeTool === 'ground' && (
            <TerrainStyleToggle
              value={terrainStyle}
              onChange={(style) => {
                localStorage.setItem(TERRAIN_STYLE_STORAGE_KEY, style);
                setTerrainStyle(style);
              }}
            />
          )}
          {!hidden.has('visibility') && activeTool === 'visibility' && (
            <ViewerVisibilityPanel
              gridVisible={gridVisible}
              onGridChange={setGridVisible}
              tagMarkersVisible={tagMarkersVisible}
              onTagMarkersChange={(visible) => {
                localStorage.setItem(TAG_MARKERS_STORAGE_KEY, visible ? 'on' : 'off');
                setTagMarkersVisible(visible);
              }}
              geoPropertiesVisible={geoPropertiesVisible}
              onGeoPropertiesChange={(visible) => {
                localStorage.setItem(GEO_PROPERTIES_STORAGE_KEY, visible ? 'on' : 'off');
                setGeoPropertiesVisible(visible);
              }}
              tagOcclusion={tagOcclusion}
              onTagOcclusionChange={(mode) => {
                localStorage.setItem(TAG_OCCLUSION_STORAGE_KEY, mode);
                setTagOcclusion(mode);
              }}
              tagMarkerLabelsVisible={tagMarkerLabelsVisible}
              onTagMarkerLabelsChange={(visible) => {
                localStorage.setItem(TAG_LABELS_STORAGE_KEY, visible ? 'on' : 'off');
                setTagMarkerLabelsVisible(visible);
              }}
              tagMarkerDistanceScale={tagMarkerDistanceScale}
              onTagMarkerDistanceScaleChange={(scale) => {
                localStorage.setItem(TAG_DISTANCE_SCALE_STORAGE_KEY, String(scale));
                setTagMarkerDistanceScale(scale);
              }}
              relationshipTypes={relationshipTypes}
              enabledRelationshipTypes={enabledRelationshipTypes}
              onSetRelationshipTypes={setRelationshipTypesSelection}
              onSetAllRelationshipTypes={setAllRelationshipTypes}
              customRelationshipTwins={[...relationshipTwins]}
              onRemoveCustomRelationship={removeCustomRelationship}
              nameOf={nameOf}
              onReset={resetDisplay}
              openSections={displayOpen}
              onOpenSectionsChange={setDisplayOpen}
            />
          )}
          {!hidden.has('camera') && activeTool === 'camera' && (
            <CameraPanel
              mode={cameraMode}
              values={cameraValues}
              onModeChange={setCameraMode}
              onValuesChange={onCameraValuesChange}
              units={units}
            />
          )}
          {sidePanels}
        </Box>
        {/* Draw tool bar: the mouse-only way to end a footprint or path draw.
            A live property draw (level 27) has one button, Done, which puts
            the tool away (`drawPath { enabled: false }`); a footprint or an
            older viewer keeps Cancel plus Finish, which commits exactly as
            Enter does (level 21). A host with `drawBar` false renders the
            property draw's bar itself. */}
        {drawBarOf(draw, drawFootprintFor != null, drawBar) && (
          <Box
            sx={{
              position: 'absolute',
              top: 12,
              left: '50%',
              transform: 'translateX(-50%)',
              zIndex: 3,
              display: 'flex',
              alignItems: 'center',
              gap: 1,
              p: 0.75,
              borderRadius: 2,
              bgcolor: 'background.paper',
              boxShadow: 3,
            }}
          >
            {draw && drawFootprintFor == null && (
              <Typography variant="body2" noWrap sx={{ px: 1, maxWidth: 320 }}>
                {drawLabel(draw)}
              </Typography>
            )}
            {/* A property draw on a level 27 viewer is saved per gesture:
                nothing to discard and nothing left to save, so its bar has
                the one button, Done (undo is the host's history). A footprint,
                or a draw on an older viewer, is saved on Finish only and
                keeps Cancel beside it. */}
            <Tooltip
              title={
                liveDraw
                  ? 'Put the tool away; each change is already saved (Enter or Esc)'
                  : draw?.mode === 'edit'
                    ? 'Discard the changes and put the tool away (Esc)'
                    : 'Discard the outline and put the tool away (Esc)'
              }
            >
              <Button
                size="small"
                variant={liveDraw ? 'contained' : 'text'}
                onClick={() => {
                  setDraw(null);
                  setDrawFootprintFor(null);
                }}
              >
                {liveDraw ? 'Done' : 'Cancel'}
              </Button>
            </Tooltip>
            {!liveDraw && (
              <Tooltip title="Save the outline as drawn (Enter)">
                <Button
                  size="small"
                  variant="contained"
                  onClick={() => {
                    void viewerRef.current?.request({ type: 'finishDrawPath' })?.catch(() => {});
                  }}
                >
                  Finish
                </Button>
              </Tooltip>
            )}
          </Box>
        )}
        {!hidden.has('trajectories') && (
          <TimeMachineBar
            viewerRef={viewerRef}
            clock={replayClock}
            rangeMinutes={rangeMinutes}
            open={activeTool === 'trajectories'}
          />
        )}
        {!hostDrafts && <PendingTwinsPanel {...ownDrafts.panelProps} />}
        <TwinViewerHost
          ref={attachViewer}
          token={token}
          orgId={orgId}
          projectId={projectId}
          platformAccountId={platformAccountId}
          bevyUrl={bevyUrl}
          nameOf={nameOf}
          mode="project"
          cameraMode={cameraMode}
          cameraValues={cameraValues}
          onCameraModeChange={setCameraMode}
          onCameraValuesChange={onCameraValuesChange}
          trails={trails}
          thumbnails={thumbnails}
          terrainStyle={terrainStyle}
          gridVisible={gridVisible}
          units={units}
          tagMarkersVisible={tagMarkersVisible}
          geoPropertiesVisible={geoPropertiesVisible}
          geoHighlight={geoHighlight}
          tagOcclusion={tagOcclusion}
          tagMarkerLabelsVisible={tagMarkerLabelsVisible}
          tagMarkerDistanceScale={tagMarkerDistanceScale}
          relationshipTypeFilter={relationshipTypeFilterArray}
          selectTwin={selectTwinId ?? undefined}
          // Authoring mode is on for an explicit twin edit AND whenever a draft
          // is staged — a draft needs ground picks to be placeable at all. The
          // draw tool needs it too: its vertices ARE ground picks.
          // The footprint draw needs authorMode for the same reason `draw` does:
          // the ground raycast that feeds the tool its vertices
          // (`handle_ground_picks`) early-returns when authoring is off, so an
          // armed tool without it swallows every click in silence.
          authorMode={
            editTwinId != null || pendingTwins.length > 0 || !!draw || drawFootprintFor != null
          }
          alignSurface={aligning}
          drawPath={drawPathOf(draw, drawFootprintFor != null)}
          onPathDrawn={handlePathDrawn}
          onPathChanged={handlePathChanged}
          onTwinTransform={handleTwinTransform}
          onRenditionTransform={handleRenditionTransform}
          onSurfaceAligned={handleSurfaceAligned}
          onGroundPicked={handleGroundPicked}
          onPendingTwinPlaced={handlePendingTwinPlaced}
          pickPoint={pickPoint}
          onPointPicked={onPointPicked}
          onTwinOrientation={handleTwinOrientation}
          // `?? true`: a stale cached viewer build predating `editable` omits
          // the field — degrade to enabled, not all-twins-greyed.
          // `msg.x/y` are CSS px relative to the bevy CANVAS; the menu is
          // portaled to the body, so anchor it in VIEWPORT coordinates.
          onContextMenu={(msg) => {
            const rect = viewportRef.current?.getBoundingClientRect();
            setModelSubmenu(null);
            setTwinSubmenu(null);
            setMenuFilter('');
            const members = msg.members ?? [];
            // Group a cluster by model up front; the menu uses the groups only
            // when the cluster spans more than one model.
            const groups = members.length > 1 ? groupClusterMembers(members) : [];
            setCtxMenu({
              twinId: msg.twinId,
              x: (rect?.left ?? 0) + msg.x,
              y: (rect?.top ?? 0) + msg.y,
              editable: msg.editable ?? true,
              notEditableReason: msg.notEditableReason,
              // Cluster members (rep first) when the badge holds several twins,
              // each with its own editability; empty on a single marker / a
              // pre-cluster viewer build.
              members,
              groups,
            });
          }}
          onReplayClock={setReplayClock}
          onSelected={handleViewerSelected}
          onRelationshipClick={handleRelationshipClick}
          onRelationshipContextMenu={
            onRelationshipContextMenu &&
            ((msg) => {
              const rect = viewportRef.current?.getBoundingClientRect();
              onRelationshipContextMenu({
                ...msg,
                x: (rect?.left ?? 0) + msg.x,
                y: (rect?.top ?? 0) + msg.y,
              });
            })
          }
          onPathSegmentContextMenu={
            onPathSegmentContextMenu &&
            ((msg) => {
              const rect = viewportRef.current?.getBoundingClientRect();
              onPathSegmentContextMenu({
                ...msg,
                x: (rect?.left ?? 0) + msg.x,
                y: (rect?.top ?? 0) + msg.y,
              });
            })
          }
          onGeoContextMenu={(msg) => {
            const rect = viewportRef.current?.getBoundingClientRect();
            const at = { ...msg, x: (rect?.left ?? 0) + msg.x, y: (rect?.top ?? 0) + msg.y };
            if (onGeoContextMenu) onGeoContextMenu(at);
            else setGeoMenu(at);
          }}
          onScreenshotCaptured={onScreenshotCaptured}
          onReady={onReady}
          measure={{
            enabled: measuring && canMeasure,
            polyline: measurePolyline,
            snap: measureSnap,
            mode: measureMode,
          }}
          onMeasureChanged={(msg) => {
            // A second Escape disarms the tool inside the viewer.
            if (!msg.armed) setMeasuring(false);
            // A Points report still in flight after a switch to Size would read
            // as "no 3D asset" until the viewer's clear lands; Size has no points.
            if (!(measureMode === 'size' && msg.points.length > 0)) setMeasurement(msg);
            onMeasureChanged?.(msg);
          }}
          {...(canSightline && {
            sightline: {
              enabled: sightline.armed,
              reverse: sightline.prefs.reverse,
              // The scrubber or station field moved the placed start (level 36).
              ...(sightline.line &&
                !sightline.flight && { lockAlongMilli: Math.round(sightline.startM * 1000) }),
            },
          })}
          onSightlineChanged={(msg) => sightlineDispatch({ type: 'changed', msg })}
          onPathProgress={(msg) => sightlineDispatch({ type: 'progress', msg })}
          onError={(message) => {
            console.error('[viewer] error:', message);
          }}
          onCameraMotionEnded={(msg) => {
            // The viewer gave the camera back on its own — the user panned off a
            // followed twin or grabbed the camera mid-orbit. Drop our follow state
            // so the menu stops offering "Stop following / Stop orbiting" for a
            // twin the camera no longer tracks. Only when it still matches,
            // so a follow started again in the meantime is left running.
            setFollowingTwinId((cur) => (cur === msg.twinId ? null : cur));
            if (followIntentRef.current === msg.twinId) followIntentRef.current = null;
          }}
        />
        {overlays}
        {canSightline && sightline.armed && (
          <SightlinePanel
            state={sightline}
            dispatch={sightlineDispatch}
            viewer={viewerRef}
            units={units}
            vertices={sightlineVertices}
            twinIds={sightlineTwinIds}
            nameOf={nameOf}
            locate={locateTwin}
            selectedTwinId={selectedTwinId}
            notify={(message) => setToast({ message, severity: 'error' })}
          />
        )}
        {measuring && canMeasure && measureReadout && (
          // Fixed at the bottom centre, where the History replay bar also sits.
          // With both open the readout covers the bar (it is drawn above it);
          // closing the measure tool uncovers the bar.
          <Box
            sx={{
              position: 'absolute',
              bottom: 16,
              left: '50%',
              transform: 'translateX(-50%)',
              zIndex: 3,
              maxWidth: 'calc(100% - 32px)',
              display: 'flex',
              alignItems: 'center',
              gap: 1.5,
              px: 1.5,
              py: 0.75,
              borderRadius: 2,
              bgcolor: 'background.paper',
              boxShadow: 3,
            }}
          >
            <ActionIcon.measure fontSize="small" color="primary" />
            {viewerLevel >= 35 && (
              <ToggleButtonGroup
                exclusive
                size="small"
                value={measureMode}
                aria-label="Measure mode"
                onChange={(_, m: MeasureMode | null) => {
                  if (!m || m === measureMode) return;
                  // The viewer drops the other mode's state on the switch.
                  setMeasureModePick(m);
                  setMeasurement(null);
                }}
              >
                <ToggleButton value="points" sx={{ py: 0.25, px: 1, textTransform: 'none' }}>
                  Points
                </ToggleButton>
                <ToggleButton value="size" sx={{ py: 0.25, px: 1, textTransform: 'none' }}>
                  Size
                </ToggleButton>
              </ToggleButtonGroup>
            )}
            <Box sx={{ minWidth: 0 }}>
              {sizeFields && (
                <Typography
                  variant="body2"
                  sx={{
                    display: 'flex',
                    flexWrap: 'wrap',
                    columnGap: 2.5,
                    fontVariantNumeric: 'tabular-nums',
                  }}
                >
                  {sizeFields.map((f) => (
                    <span key={f}>{f}</span>
                  ))}
                </Typography>
              )}
              {measureMode === 'points' && measurement && measurement.segmentsM.length > 0 && (
                <Typography
                  variant="body2"
                  sx={{
                    display: 'flex',
                    flexWrap: 'wrap',
                    columnGap: 2.5,
                    fontVariantNumeric: 'tabular-nums',
                  }}
                >
                  <span>
                    Length{' '}
                    {fmtLength(measurement.segmentsM[measurement.segmentsM.length - 1], units)}
                  </span>
                  <span>
                    Δh {measurement.riseM < 0 ? '-' : '+'}
                    {fmtLength(Math.abs(measurement.riseM), units)}
                  </span>
                  <span>Slope {measurement.slopeDeg.toFixed(1)}°</span>
                  {measurement.segmentsM.length > 1 && (
                    <span>Total {fmtLength(measurement.totalM, units)}</span>
                  )}
                  {measurement.closed && measurement.areaM2 != null && (
                    <span>Area {fmtArea(measurement.areaM2, units)}</span>
                  )}
                </Typography>
              )}
              <Typography variant="caption" color="text.secondary">
                {measureHint(
                  measurement,
                  measureMode,
                  measurePolyline,
                  measureSnap || viewerLevel < 34,
                )}
              </Typography>
            </Box>
            {measureMode === 'points' && (
              <Tooltip title="Multi-segment: add points until you finish or close an area">
                <ToggleButton
                  value="polyline"
                  size="small"
                  selected={measurePolyline}
                  aria-label="Multi-segment"
                  onChange={() => {
                    const on = !measurePolyline;
                    setMeasurePolyline(on);
                    savePref(MEASURE_POLYLINE_STORAGE_KEY, on ? 'on' : 'off');
                  }}
                  sx={{ py: 0.25, px: 0.75 }}
                >
                  <ActionIcon.polyline fontSize="small" />
                </ToggleButton>
              </Tooltip>
            )}
            {measureMode === 'points' && viewerLevel >= 34 && (
              <Tooltip title="Snap to corners and edges. Shift inverts it while held">
                <ToggleButton
                  value="snap"
                  size="small"
                  selected={measureSnap}
                  aria-label="Snap"
                  onChange={() => {
                    const on = !measureSnap;
                    setMeasureSnap(on);
                    savePref(MEASURE_SNAP_STORAGE_KEY, on ? 'on' : 'off');
                  }}
                  sx={{ py: 0.25, px: 0.75 }}
                >
                  <ActionIcon.snap fontSize="small" />
                </ToggleButton>
              </Tooltip>
            )}
            {onUnitsChange && (
              <ToggleButtonGroup
                exclusive
                size="small"
                value={units ?? 'metric'}
                aria-label="Distance unit"
                onChange={(_, u: UnitSystem | null) => {
                  if (u) onUnitsChange(u);
                }}
              >
                <ToggleButton value="metric" sx={{ py: 0.25, px: 1, textTransform: 'none' }}>
                  m
                </ToggleButton>
                <ToggleButton value="imperial" sx={{ py: 0.25, px: 1, textTransform: 'none' }}>
                  ft
                </ToggleButton>
              </ToggleButtonGroup>
            )}
          </Box>
        )}
        {relCreation && (
          // Escape here, not on window: after a scene click the iframe has focus
          // and the host never sees the key.
          <Box
            onKeyDown={(e) => {
              if (e.key === 'Escape') setRelCreation(null);
            }}
          >
            <RelCreationPanel
              mode={relCreation}
              nameOf={nameOf}
              availableRelationships={relCreationOptions}
              validTargets={relCreationValid}
              onSelectRelationship={(rel) =>
                setRelCreation((p) => p && { ...p, selectedRelationship: rel })
              }
              onSelectTarget={(targetTwinId) => {
                setRelCreation(
                  (p) =>
                    p && { ...p, step: targetTwinId ? 'preview' : 'selectTarget', targetTwinId },
                );
                // A dropdown pick can name a twin off screen: frame the pair. A
                // scene click needs no camera move, its target is already in view.
                if (targetTwinId)
                  void viewerRef.current
                    ?.request({
                      type: 'frameTwins',
                      twinIds: [relCreation.sourceTwinId, targetTwinId],
                    })
                    .catch(() => {});
              }}
              onCancel={() => setRelCreation(null)}
              onConfirm={() => void confirmRelCreation()}
            />
          </Box>
        )}
        {dragActive && (
          // Active catcher: sits above the iframe so dragover/drop fire here
          // (the iframe would otherwise swallow them over the 3D area).
          <DropHintOverlay
            hint={dragHint ?? 'to stage a new twin'}
            onDragOver={handleDragOver}
            onDrop={handleDrop}
          />
        )}
        {geoMenu && renderGeoMenu(geoMenu)}
        {ctxMenu && (
          <>
            {/* PORTALED to the body, deliberately. As an absolutely-positioned
                child of the viewer it overflowed the dashboard panel, whose
                frame is `overflow: 'auto'` (Dashboard/modular/projectWidgets
                PANEL_FRAME_SX) — so opening a menu near the right or bottom
                edge grew a scrollbar, the scrollbar took ~15px off the panel,
                the iframe (and its `fit_canvas_to_parent` canvas) resized, and
                bevy rebuilt its render target for a frame. That was the
                "right-click wiggles the viewport" report, and why it only
                happened sometimes. MUI's Menu portals out of the scroll
                container entirely and keeps itself inside the viewport, which
                also gets us click-away and Escape for free. */}
            <Menu
              open
              onClose={closeCtxMenu}
              anchorReference="anchorPosition"
              anchorPosition={{ top: ctxMenu.y, left: ctxMenu.x }}
              onContextMenu={(e) => {
                e.preventDefault();
                closeCtxMenu();
              }}
              slotProps={{ paper: { sx: { minWidth: 224, maxWidth: 264 } } }}
              MenuListProps={{ dense: true }}
            >
              {ctxMenu.members.length > 1 ? (
                // CLUSTER. When it spans several MODELS, list the model groups
                // (each opens the twins of that model); otherwise skip straight
                // to the flat twin list. Either way a twin opens its full menu.
                <>
                  <Box
                    sx={{ px: 1.5, py: 0.75, borderBottom: '1px solid', borderColor: 'divider' }}
                  >
                    <Typography variant="caption" color="text.secondary" noWrap display="block">
                      {ctxMenu.members.length} twins here
                    </Typography>
                  </Box>
                  {ctxMenu.groups.length > 1
                    ? renderGroupList(ctxMenu.groups)
                    : renderTwinList(ctxMenu.members)}
                </>
              ) : (
                // SINGLE marker: the flat twin menu.
                <>
                  <MenuHeader kind="Twin" id={ctxMenu.twinId} name={nameOf(ctxMenu.twinId)} />
                  {renderTwinActions(ctxMenu)}
                </>
              )}
            </Menu>
            {/* Multi-model cluster only: the hovered model group's twin list,
                opened beside its row; hovering a twin opens its action menu. */}
            {modelSubmenu && (
              <Menu
                anchorEl={modelSubmenu.anchor}
                open
                onClose={() => setModelSubmenu(null)}
                anchorOrigin={{ vertical: 'top', horizontal: 'right' }}
                transformOrigin={{ vertical: 'top', horizontal: 'left' }}
                slotProps={{ paper: { sx: { minWidth: 200, maxWidth: 264 } } }}
                MenuListProps={{ dense: true }}
              >
                <Box sx={{ px: 1.5, py: 0.5, borderBottom: '1px solid', borderColor: 'divider' }}>
                  <Typography variant="caption" color="text.secondary" noWrap display="block">
                    {modelSubmenu.group.label || 'Other'} — {modelSubmenu.group.twins.length}
                  </Typography>
                </Box>
                {renderTwinList(modelSubmenu.group.twins)}
              </Menu>
            )}
            {/* Cluster only: the hovered member's FULL twin menu, opened beside
                its row — the same menu a single marker shows. */}
            {twinSubmenu && (
              <Menu
                anchorEl={twinSubmenu.anchor}
                open
                onClose={() => setTwinSubmenu(null)}
                anchorOrigin={{ vertical: 'top', horizontal: 'right' }}
                transformOrigin={{ vertical: 'top', horizontal: 'left' }}
                slotProps={{ paper: { sx: { minWidth: 224, maxWidth: 264 } } }}
                MenuListProps={{ dense: true }}
              >
                <MenuHeader
                  kind="Twin"
                  id={twinSubmenu.twin.twinId}
                  name={nameOf(twinSubmenu.twin.twinId)}
                />
                {renderTwinActions(twinSubmenu.twin)}
              </Menu>
            )}
            {/* An entry's own submenu (Geospatial), beside it in either menu. */}
            {actionSubmenu && (
              <MenuSubmenu
                {...actionSubmenu}
                onDismiss={() => setActionSubmenu(null)}
                onClose={closeCtxMenu}
              />
            )}
          </>
        )}
        {/* A clicked MERGED relationship line: pick which of its bundled
            relationships to inspect. Each row opens that one's properties. */}
        {relMenu && (
          <Menu
            open
            onClose={() => setRelMenu(null)}
            anchorReference="anchorPosition"
            anchorPosition={{ top: relMenu.y, left: relMenu.x }}
            slotProps={{ paper: { sx: { minWidth: 248, maxWidth: 340, maxHeight: 420 } } }}
            MenuListProps={{ dense: true }}
          >
            <Box sx={{ px: 1.5, py: 0.75, borderBottom: '1px solid', borderColor: 'divider' }}>
              <Typography variant="caption" color="text.secondary" noWrap display="block">
                {relMenu.members.length} relationships
              </Typography>
            </Box>
            {relMenu.members.map((m) => (
              <MenuItem
                key={m.relationshipId}
                dense
                onClick={() => {
                  openRelationshipProperties(m.sourceTwinId, m.relationshipId);
                  setRelMenu(null);
                }}
                sx={{ py: 0.5, minHeight: 0 }}
              >
                <ListItemText
                  primary={m.name}
                  secondary={`${nameOf(m.sourceTwinId)} → ${nameOf(m.targetTwinId)}`}
                  primaryTypographyProps={{
                    variant: 'body2',
                    noWrap: true,
                    fontSize: 13,
                    fontWeight: 500,
                  }}
                  secondaryTypographyProps={{ variant: 'caption', noWrap: true }}
                />
              </MenuItem>
            ))}
          </Menu>
        )}
      </Box>
      {snapMiss.dialog}
      <Dialog open={!!confirm} onClose={() => setConfirm(null)} maxWidth="xs" fullWidth>
        <DialogTitle>{confirm?.title}</DialogTitle>
        <DialogContent>
          <DialogContentText>{confirm?.body}</DialogContentText>
        </DialogContent>
        <DialogActions>
          <Button onClick={() => setConfirm(null)}>Cancel</Button>
          <Button color="error" variant="contained" onClick={() => confirm?.onConfirm()}>
            {confirm?.confirmLabel ?? 'Confirm'}
          </Button>
        </DialogActions>
      </Dialog>
      {selectedTwinId &&
        renderTwinDetails?.({
          twinId: selectedTwinId,
          open: drawerOpen,
          onClose: handleClose,
          scopedRelationshipId,
          onScopedRelationshipIdChange: setScopedRelationshipId,
        })}
      <Snackbar
        open={!!toast}
        autoHideDuration={4000}
        onClose={() => setOwnToast(null)}
        anchorOrigin={{ vertical: 'bottom', horizontal: 'right' }}
      >
        {toast ? (
          <Alert severity={toast.severity} onClose={() => setOwnToast(null)} variant="filled">
            {toast.message}
          </Alert>
        ) : undefined}
      </Snackbar>
    </Box>
  );
};

export default ViewerPage;
export { ViewerPage };

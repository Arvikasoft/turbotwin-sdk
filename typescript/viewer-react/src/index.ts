/**
 * turbotwin-viewer-react — the TurboTwin 3D viewer's React UI.
 *
 * Three levels, pick one:
 *   `<TwinViewerHost>`  the iframe + postMessage bridge and nothing else.
 *   `<ViewerPage>`      the composed page, with slots to extend it.
 *   the panels          compose your own page out of them.
 *
 * All three need a `<ViewerHostProvider>` above them (only the panels and the
 * page read it, but wrapping once is the simpler rule).
 */

// The host contract.
export { ViewerHostProvider, useViewerHost, useTwinName } from './host';
export type { ViewerHostValue, IterableTable } from './host';

// The iframe host.
export { default as TwinViewerHost } from './TwinViewerHost';
export type {
  TwinViewerHandle,
  TwinViewerHostProps,
  TrailConfig,
  ReplayCommand,
} from './TwinViewerHost';

// The composed page.
export { default as ViewerPage } from './ViewerPage';
export type { ViewerPageProps, ViewerContextMenuItem, ViewerBuiltInPanel } from './ViewerPage';

// The twin and model right-click menus, so a host's own lists/graph/map offer the same
// labels, icons and order as the viewer.
export {
  TwinContextMenu,
  ModelContextMenu,
  MenuHeader,
  MenuSubmenu,
  GeoPropertyMenu,
  twinMenuItems,
  modelMenuItems,
} from './TwinMenu';
export type {
  TwinContextMenuProps,
  ModelContextMenuProps,
  GeoPropertyMenuProps,
  MenuAction,
  MenuSubItem,
  TwinMenuActions,
  ModelMenuActions,
} from './TwinMenu';

// One icon per content kind (twin, model, property, relationship, ...).
export { ActionIcon, ContentIcon, StatusIcon, ViewIcon } from './contentIcons';

// Run a callback when an element's box changes (a docked panel, a drag
// handle), for canvases that keep their own pixel size.
export { useElementResize } from './useElementResize';

// Rail primitives — what the built-in rail is made of, so a host's own rail
// buttons match without copying styling.
export { ToolRail, ToolRailButton } from './ToolRail';
export type { ToolRailProps, ToolRailButtonProps } from './ToolRail';

// Panels, for a host composing its own page.
export { default as LayersWidget } from './panels/LayersWidget';
export { default as AddLayerDialog } from './panels/AddLayerDialog';
export type { AddLayerArgs } from './panels/AddLayerDialog';
export { default as TrajectoryPanel } from './panels/TrajectoryPanel';
export { default as TimelinePanel } from './panels/TimelinePanel';
export { default as TimeMachineBar } from './panels/TimeMachineBar';
export { default as DropHintOverlay } from './DropHintOverlay';
export type { DropHintOverlayProps } from './DropHintOverlay';
export { default as PendingTwinsPanel } from './panels/PendingTwinsPanel';
export type { PendingTwin } from './panels/PendingTwinsPanel';
export { usePendingTwins } from './usePendingTwins';
export type {
  PendingTwinAt,
  PendingTwinsController,
  UsePendingTwinsOptions,
} from './usePendingTwins';
export { default as TerrainStyleToggle } from './panels/TerrainStyleToggle';
export {
  default as ViewerVisibilityPanel,
  RelationshipFilter,
} from './panels/ViewerVisibilityPanel';
export {
  DisplayHeader,
  DisplayOption,
  DisplaySection,
  DisplaySwitchRow,
} from './panels/DisplaySection';
export type { DisplayOpenSections } from './panels/DisplaySection';
export { markersSummary, geospatialSummary, relationshipsSummary } from './panels/displaySummary';
export { CameraControl, CameraPanel, CAMERA_MODE_ICON } from './panels/CameraControl';
export { ModelThumbnail } from './panels/ModelThumbnail';

// Data + pure helpers.
export { useDynamicTwins, PALETTE } from './trajectoryData';
export type { MovingTwin } from './trajectoryData';
export { usePlannedTwins, useTimeline } from './plannedTwins';
export type { TimelineState } from './plannedTwins';
export { DAY_MS, hiddenAt, timelineRange, timelineDate, parseTimelinePin } from './timelineHidden';
export type { PlannedTwin, TimelinePin } from './timelineHidden';
export * from './cameraModes';
export * from './layerCatalog';
export { useOptionalSubscription } from './useOptionalSubscription';
// Geospatial property values <-> vertex lists, the one converter every scene uses.
export * from './geoShape';
export { useSnapMissDialog } from './SnapMissDialog';
// ViewerPage's draw tool target, for a host passing `draw` / `onDrawChange`.
export type { GeoDraw } from './geoDraw';
export { upsertProjectSurface } from './upsertProjectSurface';
export type { ProjectSurfaceInput } from './upsertProjectSurface';

// The "Create relationship" wizard: model rules + panel, shared by graph, viewer and map.
export { relationshipsForModel, relWizardOptions, validTargets } from './relationshipTargets';
export type { RelationshipDef, InheritanceRow, TwinRow } from './relationshipTargets';
export { default as RelCreationPanel } from './RelCreationPanel';
export type { RelCreationModeState, RelCreationPanelProps } from './RelCreationPanel';

// The wire contract, re-exported so a host needs one dependency, not two.
export * from './protocol';
export * from './units';

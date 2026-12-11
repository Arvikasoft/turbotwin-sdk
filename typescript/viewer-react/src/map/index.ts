/**
 * @turbotwin/viewer-react/map — shared pieces for 2D Leaflet maps of twins.
 *
 * No MUI and no SpacetimeDB: the app reads its own data and passes it in. The
 * package's main entry never re-exports this one, so a page without a map
 * pulls in none of it. It loads no Leaflet either, so a test or worker can use
 * it without a browser: the components are in `@turbotwin/viewer-react/map/leaflet`.
 */

// The base layers (Street, Terrain, Satellite) and their attributions.
export { TILE_LAYERS, tileLayerFor } from './tileLayers';
export type { TileLayerId } from './tileLayers';

// HTML for Leaflet `L.divIcon` twin markers: one silhouette per location mode, and the ring of a
// selected one.
export {
  HEX_CLIP,
  DIAMOND_CLIP,
  MARKER_SELECTION,
  escapeHtml,
  safeMarkerThumbnailUrl,
  markerInnerHtml,
  markerSelectionRing,
} from './markerIcons';
export type {
  LocationModeTag,
  MarkerInnerHtmlOpts,
  MarkerSelectionRingOpts,
  SelectionRingReach,
} from './markerIcons';

// The selected-twin mark of every view: a ring in the twin's own colour, with a light halo.
export { SELECTION_MARK } from './selectionMark';

// Ground height from a Terrarium DEM.
export {
  terrariumHeight,
  bilinear,
  decodeTerrarium,
  tileAt,
  sampleTile,
  sampleTerrainHeight,
} from './terrarium';
export type { HeightTile, TerrainSource } from './terrarium';

// Trace (a path over time, or a route).
export { traceArrows, traceSegmentColor, traceWaypointIndices } from './trace';
export type { TraceArrow } from './trace';

// Model and relationship colours: one rule for every web host.
export {
  DEFAULT_MODEL_COLORS,
  RELATIONSHIP_DIRECTION_COLORS,
  dtmiHash,
  goldenAngleHues,
  shadedColor,
  modelColor,
  modelMarkerColors,
  relationshipColor,
} from './modelColors';
export type { ModelColors } from './modelColors';

// Model labels: the name a model shows under, one rule for every web host.
export { modelDisplayName } from './modelLabel';
export type { ModelLabelSource } from './modelLabel';

// Relationship lines: which rows to draw, where their ends go, and how they look.
export {
  relationshipEdges,
  relationshipLineStyle,
  lineEnd,
  bundleEdges,
  bundleLanes,
  LIVE_END_EVENT,
} from './relationshipEdges';
export type {
  RelationshipEdge,
  RelationshipLineStyle,
  LatLngLike,
  LiveEnd,
  EdgeBundle,
} from './relationshipEdges';

// Geospatial shapes: reading Geospatial values, styles and events.
export {
  extractGeoObjects,
  withoutGeoPart,
  geoAnchorOf,
  geoShapeEvents,
  geoShapeLit,
  geoPathStyles,
  smoothPath,
  GEO_HOVER_COLOR,
  GEO_SHAPE_COLORS,
} from './geoObjects';
export type { GeoObject, GeoHoverTarget, GeoShapeColors } from './geoObjects';
export { partsOf } from './geoValue';
export type { GeoValue, GeoVertex, GeoPosition } from './geoValue';

// Twin markers: when a flat view has to pan to show a twin, and which markers a
// relationship pick can choose.
export { outsideView, REVEAL_MARGIN_PX } from './viewport';
export { relPickOf } from './relPick';
export type { RelPick, RelPickMode } from './relPick';

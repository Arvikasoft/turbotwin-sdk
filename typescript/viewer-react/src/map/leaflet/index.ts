/**
 * @turbotwin/viewer-react/map/leaflet — the React components of a 2D twin map,
 * on react-leaflet. Needs the optional peer dependencies `leaflet` (1.9) and
 * `react-leaflet` (4.2, which needs React 18); the host imports
 * `leaflet/dist/leaflet.css` once. `TwinMap` and `ClusteredMarkersLayer` also
 * need `leaflet.markercluster` (1.5), whose `MarkerCluster.css` the host
 * imports as well.
 * The data helpers stay in `@turbotwin/viewer-react/map`, which loads no
 * Leaflet, so a test or worker can use them without a browser.
 */

// The map shell: base layer, zoom control, fit to bounds, resize with its container.
export { TurboTwinMap } from './TurboTwinMap';
export type { TurboTwinMapProps } from './TurboTwinMap';
// The base layer the map shows now, for a layer inside it (a pick in the switcher included), and the
// provider a map of your own wraps its layers in.
export { BaseLayerProvider, useBaseLayer } from './baseLayer';

// The twin map preset: the shell with clustered markers, geospatial shapes and relationship lines.
export { TwinMap } from './TwinMap';
export type { TwinMapHandle, TwinMapProps, TwinMapTwin } from './TwinMap';

// A path over time: gradient line, start/end and waypoint markers.
export { TraceLayer, TRACE_COLORS } from './TraceLayer';
export type { TraceColors, TraceLayerProps, TracePoint } from './TraceLayer';

// Relationship lines between placed twins, on one canvas renderer.
export { RelationshipLinesLayer } from './RelationshipLinesLayer';
export type { RelationshipLinesLayerProps } from './RelationshipLinesLayer';

// Geospatial shapes: polygons, lines with a wide hit area, and points.
export { GeoShapesLayer } from './GeoShapesLayer';
export type { GeoShapesLayerProps } from './GeoShapesLayer';

// Twin markers, clustered, and the icon of one marker.
export { ClusteredMarkersLayer, CLUSTER_COLORS } from './ClusteredMarkersLayer';
export type {
  ClusteredMarkersHandle,
  ClusteredMarkersLayerProps,
  ClusterColors,
  TwinMarkerEntry,
} from './ClusteredMarkersLayer';
export { makeMarkerIcon, MARKER_COLORS } from './makeMarkerIcon';
export type { MarkerColors, MarkerIconEntry, MarkerIconState, MarkerPick } from './makeMarkerIcon';

// Live markers for the twins that move: never clustered, with a nose for their heading.
export { MoversLayer } from './MoversLayer';
export type { MoversLayerProps } from './MoversLayer';
export type { MoverEntry } from './moverMarkers';

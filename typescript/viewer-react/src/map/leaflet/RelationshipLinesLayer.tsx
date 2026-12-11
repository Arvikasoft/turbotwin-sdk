/**
 * Relationship lines between placed twins for a 2D twin map, on one canvas
 * renderer so thousands of lines stay cheap. Put it inside a `TurboTwinMap`.
 *
 * The host picks the relationships (`relationshipEdges` turns relationship rows
 * into `edges`) and says where each twin sits (`endpointOf`: its marker, or the
 * cluster bubble that holds it). Relationships whose ends meet on the same pair
 * of points draw as one line, with ` ×N` after the name in its tooltip; a dot
 * marks the target end. Two lines on the same pair of twins (A→B and B→A, or two
 * names) lie side by side, a few pixels apart at every zoom, so neither hides the
 * other. Lines are dashed, so a link never reads as a twin's
 * geospatial shape (those are solid). A line's look follows the base layer the
 * map shows (`relationshipLineStyle`): over the light map tiles a line in its
 * relationship's own colour is darker, on a thin white casing. A host editor that
 * takes a twin out of the cluster group keeps that twin's lines attached by firing
 * `LIVE_END_EVENT` on the map with `{ twinId, at }` while the twin moves, and
 * `at: null` when the editor closes.
 */
import { useEffect, useRef, useState } from 'react';
import { useMap } from 'react-leaflet';
import L from 'leaflet';
import {
  LIVE_END_EVENT,
  bundleEdges,
  bundleLanes,
  relationshipLineStyle,
  type LatLngLike,
  type LiveEnd,
  type RelationshipEdge,
} from '../relationshipEdges';
import { tileLayerFor } from '../tileLayers';
import { useBaseLayer } from './baseLayer';
import { drawRelationshipLines, type RelationshipLine } from './relationshipLines';

export interface RelationshipLinesLayerProps {
  /** The relationships to draw (see `relationshipEdges`). */
  edges: readonly RelationshipEdge[];
  /** Visible map position of a twin (its cluster bubble when clustered), or null: no line. */
  endpointOf: (twinId: string) => LatLngLike | null;
  /** Change it when markers move or clusters re-form; the lines are redrawn. */
  layoutVersion?: number;
  /** Line colour, drawn with no casing. The default is `relationshipLineStyle` over the base layer shown: outgoing orange, incoming teal, and a line with no direction in its relationship's own colour. Keep it stable (not an inline arrow): a new function redraws every line. */
  colorOf?: (edge: RelationshipEdge) => string;
  /** A line click. */
  onEdgeClick?: (sourceTwinId: string, relationshipId: bigint) => void;
  /** A line right-click at viewport (`x`, `y`): every relationship the line draws. */
  onEdgeContextMenu?: (edges: RelationshipEdge[], x: number, y: number) => void;
  /** The lines take clicks and hover. False lets a click on a line through to the map, with no tooltip. Default true. */
  interactive?: boolean;
}

/** Screen pixels between two lines that join the same pair of twins (see `bundleLanes`). */
const LANE_GAP_PX = 6;

/** The line `a`→`b` moved `px` screen pixels to its left at `zoom` (a negative `px` moves it right). */
function offsetLine(
  map: L.Map,
  a: LatLngLike,
  b: LatLngLike,
  px: number,
  zoom: number,
): [L.LatLng, L.LatLng] {
  const pa = map.project([a.lat, a.lng], zoom);
  const pb = map.project([b.lat, b.lng], zoom);
  const dx = pb.x - pa.x;
  const dy = pb.y - pa.y;
  const len = Math.hypot(dx, dy) || 1;
  // Screen y points down, so (dy, -dx) is the left of the a→b direction.
  const shift = L.point((dy / len) * px, (-dx / len) * px);
  return [map.unproject(pa.add(shift), zoom), map.unproject(pb.add(shift), zoom)];
}

/** The relationship lines as one canvas layer; it draws nothing for an empty `edges`. */
export function RelationshipLinesLayer({
  edges,
  endpointOf,
  layoutVersion,
  colorOf,
  onEdgeClick,
  onEdgeContextMenu,
  interactive = true,
}: RelationshipLinesLayerProps) {
  const map = useMap();
  const dark = tileLayerFor(useBaseLayer()).dark;
  const layerRef = useRef<L.LayerGroup | null>(null);
  const rendererRef = useRef<L.Canvas | null>(null);
  // The twin a host editor took out of the cluster group: its end follows the editor (LIVE_END_EVENT).
  const [live, setLive] = useState<LiveEnd | null>(null);
  // Side-by-side lines are a pixel offset, so a zoom redraws them.
  const [zoom, setZoom] = useState(() => map.getZoom());
  useEffect(() => {
    const onZoom = () => setZoom(map.getZoom());
    map.on('zoomend', onZoom);
    return () => {
      map.off('zoomend', onZoom);
    };
  }, [map]);
  useEffect(() => {
    const onLive = (e: L.LeafletEvent) => {
      const { twinId, at } = e as unknown as { twinId: string; at: LatLngLike | null };
      setLive((p) => (at ? { twinId, at } : p?.twinId === twinId ? null : p));
    };
    map.on(LIVE_END_EVENT, onLive);
    return () => {
      map.off(LIVE_END_EVENT, onLive);
    };
  }, [map]);

  useEffect(() => {
    const renderer = L.canvas({ padding: 0.5 });
    const layer = L.layerGroup().addTo(map);
    rendererRef.current = renderer;
    layerRef.current = layer;
    return () => {
      layer.remove();
      layerRef.current = null;
      rendererRef.current = null;
    };
  }, [map]);

  useEffect(() => {
    const layer = layerRef.current;
    const renderer = rendererRef.current;
    if (!layer || !renderer || !map.hasLayer(layer)) return;
    layer.clearLayers();

    // No cap and no viewport cull: every bundle goes on the canvas renderer, so the cost grows with the relationship count.
    const bundles = bundleEdges(edges, live, endpointOf);
    const lanes = bundleLanes(bundles);
    const lines = bundles.map(({ a: from, b: to, edge, edges: bundled }, i): RelationshipLine => {
      const [a, b] = lanes[i]
        ? offsetLine(map, from, to, lanes[i] * LANE_GAP_PX, zoom)
        : [from, to];
      const style = colorOf
        ? { color: colorOf(edge), casing: null }
        : relationshipLineStyle(edge, dark);
      return { a, b, edge, bundled, style };
    });
    drawRelationshipLines(layer, renderer, lines, { interactive, onEdgeClick, onEdgeContextMenu });
  }, [
    map,
    edges,
    endpointOf,
    live,
    layoutVersion,
    zoom,
    colorOf,
    dark,
    onEdgeClick,
    onEdgeContextMenu,
    interactive,
  ]);

  return null;
}

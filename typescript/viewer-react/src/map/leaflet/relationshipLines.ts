/**
 * The Leaflet layers of `RelationshipLinesLayer`'s lines. Leaflet only, no React, so a test builds
 * them in a DOM. Every casing goes first, under every line, as one dashed path per casing colour, so
 * no casing covers another line where two cross and a casing costs one layer, not one per line. Then
 * each line, with the dot that marks its target end.
 */
import L from 'leaflet';
import { escapeHtml } from '../markerIcons';
import type { RelationshipEdge, RelationshipLineStyle } from '../relationshipEdges';

/** One line to draw: its ends on the map, the relationship it reports, every relationship it draws (`edge` first), and its look. */
export interface RelationshipLine {
  a: L.LatLngExpression;
  b: L.LatLngExpression;
  edge: RelationshipEdge;
  bundled: RelationshipEdge[];
  style: RelationshipLineStyle;
}

export interface RelationshipLineEvents {
  interactive: boolean;
  onEdgeClick?: (sourceTwinId: string, relationshipId: bigint) => void;
  onEdgeContextMenu?: (edges: RelationshipEdge[], x: number, y: number) => void;
}

/** The dash of every relationship line: geospatial shapes draw solid, so the two never look alike. */
export const RELATIONSHIP_LINE_DASH = '8 6';

const LINE_WEIGHT = 2;
const LINE_OPACITY = 0.85;
// The target dot: a circle of this radius, outlined as wide as Leaflet's default stroke.
const DOT_RADIUS = 3;
const DOT_STROKE = 3;
/** How far a casing reaches past its line, and past its dot, on each side, in screen pixels. */
const CASING_PX = 1;

/** Adds `lines` to `layer`, drawn by `renderer`. */
export function drawRelationshipLines(
  layer: L.LayerGroup,
  renderer: L.Renderer,
  lines: readonly RelationshipLine[],
  { interactive, onEdgeClick, onEdgeContextMenu }: RelationshipLineEvents,
): void {
  const casings = new Map<string, L.LatLngExpression[][]>();
  for (const { a, b, style } of lines) {
    if (!style.casing) continue;
    const parts = casings.get(style.casing);
    if (parts) parts.push([a, b]);
    else casings.set(style.casing, [[a, b]]);
  }
  // Each part is its own subpath, and a canvas starts the dash again on every subpath, so a casing's
  // dashes lie under its line's.
  for (const [color, parts] of casings) {
    L.polyline(parts, {
      renderer,
      color,
      weight: LINE_WEIGHT + 2 * CASING_PX,
      opacity: LINE_OPACITY,
      dashArray: RELATIONSHIP_LINE_DASH,
      interactive: false,
    }).addTo(layer);
  }
  for (const { a, b, edge, bundled, style } of lines) {
    const { color, casing } = style;
    const label = escapeHtml(edge.name) + (bundled.length > 1 ? ` ×${bundled.length}` : '');
    // A click on a bundled line reports its first relationship; a right-click passes every relationship it draws.
    L.polyline([a, b], {
      renderer,
      color,
      weight: LINE_WEIGHT,
      opacity: LINE_OPACITY,
      dashArray: RELATIONSHIP_LINE_DASH,
      interactive,
      bubblingMouseEvents: false,
    })
      .bindTooltip(label, { sticky: true })
      .on('click', () => onEdgeClick?.(edge.source, edge.id))
      .on('contextmenu', (e: L.LeafletMouseEvent) => {
        L.DomEvent.preventDefault(e.originalEvent);
        onEdgeContextMenu?.(bundled, e.originalEvent.clientX, e.originalEvent.clientY);
      })
      .addTo(layer);
    // A cased line's dot keeps the dot's size in the line colour, with a rim in the casing colour
    // `CASING_PX` wide around it: the dot's stroke sits on the dot's edge.
    L.circleMarker(
      b,
      casing
        ? {
            renderer,
            radius: DOT_RADIUS + DOT_STROKE / 2 + CASING_PX / 2,
            weight: CASING_PX,
            color: casing,
            opacity: LINE_OPACITY,
            fillColor: color,
            fillOpacity: 1,
            interactive: false,
          }
        : {
            renderer,
            radius: DOT_RADIUS,
            weight: DOT_STROKE,
            color,
            fillColor: color,
            fillOpacity: 1,
            interactive: false,
          },
    ).addTo(layer);
  }
}

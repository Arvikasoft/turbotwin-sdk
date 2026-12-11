/**
 * A path for a 2D twin map, first point first. Put it inside a `TurboTwinMap`; an
 * empty path draws nothing.
 *
 * `line` picks the look. A path over time is a `'gradient'` (the default): a line
 * shaded from blue (the oldest segment) to green (the newest), with small markers
 * on the points between once the path has more than ten. A route is `'dashed'` or
 * `'solid'`: one line in `color`, with no markers between its ends. Either way a
 * marker sits on the first and the last point (`endpoints`), `arrows` point the
 * way the path runs, and `activeIndex` brings out one segment, say the one being
 * flown.
 *
 * What a tooltip says is the host's: `renderTooltip` returns its content, and a
 * marker has no tooltip without it. `colors` restyles the markers; the gradient's
 * shading is fixed (`traceSegmentColor`).
 */
import { useMemo, type ReactNode } from 'react';
import { CircleMarker, Marker, Polyline, Tooltip } from 'react-leaflet';
import L from 'leaflet';
import { escapeHtml } from '../markerIcons';
import { traceArrows, traceSegmentColor, traceWaypointIndices } from '../trace';

/** A point of the path. Any object with these two fields works, and `renderTooltip` gets it back whole. */
export interface TracePoint {
  latitude: number;
  longitude: number;
}

/** The marker colours: a fill and a stroke each for the first point, the last point and the waypoints. */
export interface TraceColors {
  start: string;
  startStroke: string;
  end: string;
  endStroke: string;
  waypoint: string;
  waypointStroke: string;
}

export interface TraceLayerProps<P extends TracePoint> {
  /** The path, oldest (or first) point first. */
  points: readonly P[];
  /**
   * The line. `'gradient'` (default): blue to green, with waypoint markers once the path has
   * more than ten points. `'dashed'` or `'solid'`: one line in `color`, markers at the ends only.
   */
  line?: 'gradient' | 'dashed' | 'solid';
  /**
   * The colour of a `'dashed'` or `'solid'` line and of its arrows; a gradient ignores it. A CSS
   * colour, which goes into the arrows' inline style, so it must not come from user input.
   * Default: the blue the gradient starts with.
   */
  color?: string;
  /** Arrows along the line, one in the middle of each segment, pointing the way the path runs. Default false. */
  arrows?: boolean;
  /** Markers on the first and the last point. Default true. */
  endpoints?: boolean;
  /**
   * The segment from point `activeIndex` to the next, drawn twice as wide and solid. Null, or
   * not a segment of the path: none.
   */
  activeIndex?: number | null;
  /** Marker colours; each one left out keeps its default. */
  colors?: Partial<TraceColors>;
  /** Tooltip content for a marker; markers have no tooltip without it. */
  renderTooltip?: (point: P, kind: 'start' | 'end' | 'waypoint') => ReactNode;
}

/** The default marker colours. */
export const TRACE_COLORS: TraceColors = {
  start: '#2e7d32',
  startStroke: '#1b5e20',
  end: '#1976d2',
  endStroke: '#1565c0',
  waypoint: '#9e9e9e',
  waypointStroke: '#757575',
};

const position = (p: TracePoint): [number, number] => [p.latitude, p.longitude];

const ROUTE_COLOR = traceSegmentColor(0, 1);

/** An arrowhead pointing `rotation` degrees clockwise from up. */
const arrowIcon = (color: string, rotation: number) =>
  L.divIcon({
    className: '',
    html: `<div style="width:10px;height:10px;transform:rotate(${rotation.toFixed(1)}deg)"><div style="width:0;height:0;border-left:5px solid transparent;border-right:5px solid transparent;border-bottom:9px solid ${escapeHtml(color)}"></div></div>`,
    iconSize: [10, 10],
    iconAnchor: [5, 5],
  });

/** The path as map layers: the line, the active segment, the markers, then the arrows. */
export function TraceLayer<P extends TracePoint>({
  points,
  line = 'gradient',
  color = ROUTE_COLOR,
  arrows = false,
  endpoints = true,
  activeIndex,
  colors,
  renderTooltip,
}: TraceLayerProps<P>) {
  const gradient = line === 'gradient';
  const segmentColor = (i: number) => (gradient ? traceSegmentColor(i, points.length) : color);
  // Built only when the path or its colours change: a new icon draws the arrow again.
  const arrowMarkers = useMemo(
    () =>
      arrows
        ? traceArrows(points).map((a) => ({
            key: a.index,
            position: [a.latitude, a.longitude] as [number, number],
            icon: arrowIcon(
              gradient ? traceSegmentColor(a.index, points.length) : color,
              a.rotation,
            ),
          }))
        : [],
    [arrows, points, gradient, color],
  );
  if (points.length === 0) return null;
  const palette = { ...TRACE_COLORS, ...colors };
  const tooltip = (point: P, kind: 'start' | 'end' | 'waypoint') =>
    renderTooltip && <Tooltip direction="top">{renderTooltip(point, kind)}</Tooltip>;
  const start = points[0];
  const end = points[points.length - 1];
  const active =
    typeof activeIndex === 'number' &&
    Number.isInteger(activeIndex) &&
    activeIndex >= 0 &&
    activeIndex < points.length - 1
      ? activeIndex
      : null;
  // Styles go in `pathOptions`: react-leaflet reads a style given as its own prop only when it
  // creates the layer, so a segment kept its first shade as the path grew, and new colours
  // never reached a drawn marker.
  return (
    <>
      {points.length > 1 &&
        (gradient ? (
          points
            .slice(0, -1)
            .map((point, i) => (
              <Polyline
                key={i}
                positions={[position(point), position(points[i + 1])]}
                pathOptions={{ color: segmentColor(i), weight: 3, opacity: 0.8 }}
              />
            ))
        ) : (
          <Polyline
            key="route"
            positions={points.map(position)}
            pathOptions={{
              color,
              weight: 3,
              opacity: 0.8,
              dashArray: line === 'dashed' ? '8 6' : undefined,
            }}
          />
        ))}
      {/* Always on the map, empty when no segment is active, so it stays under the markers. */}
      <Polyline
        key="active"
        positions={active === null ? [] : [position(points[active]), position(points[active + 1])]}
        pathOptions={{
          color: active === null ? color : segmentColor(active),
          weight: 6,
          opacity: 1,
        }}
      />
      {endpoints && (
        <CircleMarker
          center={position(start)}
          radius={8}
          pathOptions={{
            fillColor: palette.start,
            fillOpacity: 0.9,
            color: palette.startStroke,
            weight: 2,
          }}
        >
          {tooltip(start, 'start')}
        </CircleMarker>
      )}
      {endpoints && points.length > 1 && (
        <CircleMarker
          center={position(end)}
          radius={8}
          pathOptions={{
            fillColor: palette.end,
            fillOpacity: 0.9,
            color: palette.endStroke,
            weight: 2,
          }}
        >
          {tooltip(end, 'end')}
        </CircleMarker>
      )}
      {/* A route's arrows carry its direction, so only a gradient marks the points between. */}
      {gradient &&
        traceWaypointIndices(points.length).map((i) => (
          <CircleMarker
            key={`waypoint-${i}`}
            center={position(points[i])}
            radius={4}
            pathOptions={{
              fillColor: palette.waypoint,
              fillOpacity: 0.7,
              color: palette.waypointStroke,
              weight: 1,
            }}
          >
            {tooltip(points[i], 'waypoint')}
          </CircleMarker>
        ))}
      {/* In the shadow pane: above every line, below every marker, and they take no clicks. */}
      {arrowMarkers.map((a) => (
        <Marker
          key={`arrow-${a.key}`}
          position={a.position}
          icon={a.icon}
          pane="shadowPane"
          interactive={false}
          keyboard={false}
        />
      ))}
    </>
  );
}

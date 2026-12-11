/**
 * The Leaflet icon of one twin marker. The shape is the twin's location mode
 * (a circle, hexagon or diamond: colour-blind redundancy with a list chip), the
 * colours are the caller's, so a map can encode the twin's model in them. A
 * selected marker keeps its colours, drawn larger, with a steady ring in its
 * fill colour that follows its shape (`markerSelectionRing`) and a light halo
 * over dark imagery. A valid pick target gets a pulsing green ring, and a name
 * pill can sit under the marker; the heading nose and the pill stay outside a
 * selected marker's ring.
 *
 * The pick ring brings its own pulse: the first icon with one adds its
 * `@keyframes` to the page (`ensureMarkerPulseKeyframes`).
 */
import L from 'leaflet';
import {
  MARKER_PULSE,
  ensureMarkerPulseKeyframes,
  escapeHtml,
  markerInnerHtml,
  markerSelectionRing,
  safeMarkerThumbnailUrl,
  type LocationModeTag,
} from '../markerIcons';
import { headingNoseHtml } from './headingNose';

/** How a marker shows a relationship pick in progress: a valid target rings green, the rest dim. */
export type MarkerPick = 'valid' | 'invalid';

/** A marker's fill and its outline. */
export interface MarkerColors {
  fill: string;
  stroke: string;
}

/** The marker colours when the host gives none. */
export const MARKER_COLORS: MarkerColors = { fill: '#1976d2', stroke: '#1565c0' };

/** What the marker icon reads of a twin. */
export interface MarkerIconEntry {
  twinId: string;
  locationMode: LocationModeTag;
  /** An image of the twin's model: the marker is drawn larger, filled with it. An unsafe URL is ignored (`safeMarkerThumbnailUrl`). */
  thumbnailUrl?: string;
}

/** How the marker shows: selected, a pick in progress, a name pill under it. */
export interface MarkerIconState {
  selected?: boolean;
  pick?: MarkerPick;
  /** Text of a name pill under the marker. */
  label?: string;
  /** The CSS rotation of a heading nose just outside the marker, in degrees clockwise from north
   *  (`headingRotation`). Null or left out: no nose. */
  noseRotation?: number | null;
  /** A thin light halo outside a selected marker's ring, for dark imagery (Satellite).
   *  `ClusteredMarkersLayer` sets it from the base layer the map shows. */
  halo?: boolean;
}

// How far outside the marker the nose's wrapper reaches: the nose's own height.
const NOSE_OUTSET = 5;

// The ring of a valid pick target.
const PICK_VALID = '#4caf50';

/** The `L.divIcon` of a twin's marker, anchored on its centre. */
export function makeMarkerIcon(
  entry: MarkerIconEntry,
  colors: MarkerColors,
  { selected = false, pick, label, noseRotation = null, halo = false }: MarkerIconState = {},
): L.DivIcon {
  // Markers carrying a thumbnail render larger so the image stays legible.
  // The URL is validated before it reaches the inline-style HTML sink; an
  // unsafe URL falls back to the plain coloured shape at the smaller size.
  const thumbnailUrl = safeMarkerThumbnailUrl(entry.thumbnailUrl);
  const size = thumbnailUrl ? (selected ? 40 : 30) : selected ? 22 : 16;
  const ring = selected
    ? markerSelectionRing({
        mode: entry.locationMode,
        size,
        color: colors.fill,
        thumbnail: !!thumbnailUrl,
        halo,
      })
    : null;
  // A selected marker's nose starts a pixel past its ring and halo (the nose turns, so past their farthest reach).
  const noseOutset = NOSE_OUTSET + (ring ? Math.ceil(ring.reach.max - size / 2 + 1) : 0);
  const nose =
    noseRotation === null ? '' : headingNoseHtml(noseRotation, colors.stroke, noseOutset);
  const pickRing = (
    inset: number,
    anim = `animation:${MARKER_PULSE} 1.4s ease-out infinite;opacity:0.65`,
  ) =>
    `<div style="position:absolute;inset:-${inset}px;border-radius:50%;border:2px solid ${PICK_VALID};${anim}"></div>`;
  // A valid pick target gets a steady ring under the pulse: the pulse alone fades out between beats.
  const pulse = !selected && pick === 'valid' ? pickRing(4, '') + pickRing(6) : '';
  if (pulse) ensureMarkerPulseKeyframes();
  const dim = pick === 'invalid' ? ';opacity:0.25' : '';
  const inner = markerInnerHtml({
    mode: entry.locationMode,
    size,
    fill: colors.fill,
    stroke: colors.stroke,
    isSelected: selected,
    thumbnailUrl,
  });
  // tooltipAnchor: -size*0.7 rather than -size/2, so the diamond's rotated top tip (which reaches
  // about size*0.2 above its box) doesn't overlap the tooltip arrow; a selected marker's tooltip
  // opens at the top of its ring and halo.
  const tooltipUp = ring ? Math.max(size * 0.7, Math.ceil(ring.reach.up)) : size * 0.7;
  // data-tt-* name the twin and its selected state, for scripts and tests that drive the map
  // (escapeHtml also escapes quotes, so it is safe in a double-quoted attribute).
  const attrs = `data-tt-twin="${escapeHtml(entry.twinId)}"${selected ? ' data-tt-selected="true"' : ''}`;
  // The pill hangs 3 px under the marker, under a selected marker's ring and halo, and past the
  // tip of a nose (which turns in place, so it can point down).
  const pillGap = Math.max(
    3 + (ring ? Math.ceil(ring.reach.down - size / 2) : 0),
    noseRotation === null ? 0 : noseOutset + 1,
  );
  const pill = label
    ? `<div style="position:absolute;top:calc(100% + ${pillGap}px);left:50%;transform:translateX(-50%);white-space:nowrap;pointer-events:none;font-size:11px;line-height:1.3;padding:0 5px;border-radius:8px;background:rgba(0,0,0,0.65);color:#fff">${escapeHtml(label)}</div>`
    : '';
  return L.divIcon({
    className: '',
    html: `<div ${attrs} style="position:relative;width:${size}px;height:${size}px${dim}">${ring?.html ?? ''}${pulse}${nose}${inner}${pill}</div>`,
    iconSize: [size, size],
    iconAnchor: [size / 2, size / 2],
    tooltipAnchor: [0, -tooltipUp],
  });
}

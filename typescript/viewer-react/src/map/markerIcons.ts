// HTML-string helpers for the Leaflet marker icons: the silhouettes, the selection ring, and
// the pick ring's keyframes (added to the page only when asked, a no-op without a DOM). No React
// or leaflet import, so its test (Vitest, node environment, no DOM) can load this file.
import { SELECTION_MARK } from './selectionMark';

/** A twin's location mode, which picks its marker silhouette. */
export type LocationModeTag = 'Static' | 'Dynamic' | 'None';

/** CSS clip-path polygon for a regular hexagon (the Dynamic silhouette). A host
 * reuses it for lists and legends that must match the marker exactly. */
export const HEX_CLIP = 'polygon(25% 0%, 75% 0%, 100% 50%, 75% 100%, 25% 100%, 0% 50%)';

/** CSS clip-path polygon for a diamond (the None silhouette).
 * Lives alongside HEX_CLIP so both location-mode silhouettes share one home. */
export const DIAMOND_CLIP = 'polygon(50% 0%, 100% 50%, 50% 100%, 0% 50%)';

// Escape user-controlled strings before interpolating into raw-HTML Leaflet
// icons and tooltips (twin ids and model names are user input, so an unescaped
// one is stored XSS). Quotes are escaped too, so element text and a double-quoted
// attribute are safe; never a URL context. A missing value (an unexpected row
// shape) renders empty instead of throwing inside a Leaflet redraw.
export const escapeHtml = (s: string | null | undefined): string =>
  (s ?? '').replace(
    /[&<>"']/g,
    (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' })[c]!,
  );

/** The selection colour of a twin's shapes (`GEO_SHAPE_COLORS.selected`) and its 25% glow. A selected
 *  marker uses neither: it keeps its own colours and rings in its fill (`markerSelectionRing`). */
export const MARKER_SELECTION = {
  selected: '#FF5722',
  selectedGlow: '#FF572240',
} as const;

/** The animation a valid pick target's ring pulses with. */
export const MARKER_PULSE = 'tt-map-pulse';

const MARKER_PULSE_STYLE_ID = 'tt-map-pulse-style';
const MARKER_PULSE_KEYFRAMES = `@keyframes ${MARKER_PULSE}{0%{transform:scale(1);opacity:0.6}70%{transform:scale(1.8);opacity:0}100%{transform:scale(1.8);opacity:0}}`;

/**
 * Adds the pick ring's `@keyframes` to the page, once: a `<style id="tt-map-pulse-style">`
 * in its head, so a host defines no CSS for them. Does nothing without a DOM.
 */
export function ensureMarkerPulseKeyframes(doc: Document | undefined = globalThis.document): void {
  if (!doc?.head || doc.getElementById(MARKER_PULSE_STYLE_ID)) return;
  const style = doc.createElement('style');
  style.id = MARKER_PULSE_STYLE_ID;
  style.textContent = MARKER_PULSE_KEYFRAMES;
  doc.head.appendChild(style);
}

// Marker icons are built as HTML strings for Leaflet's L.divIcon, so a thumbnail
// URL is interpolated into an inline `background-image:url('...')` inside a
// double-quoted style attribute. Reject any URL that isn't a plain http(s)/data
// image URL or that contains characters which could break out of that context
// (quotes, parens, angle brackets, backslash, whitespace/control chars), to
// prevent HTML/CSS injection from a malicious asset thumbnail URL. Rejected
// URLs fall back to the plain colored marker shape. A React `src` attribute
// escapes the URL itself and needs no such guard.
export function safeMarkerThumbnailUrl(url?: string): string | undefined {
  if (!url) return undefined;
  if (!/^(https?:\/\/|data:image\/)/i.test(url)) return undefined;
  // eslint-disable-next-line no-control-regex -- intentionally reject control chars
  if (/['"()<>\\\s\x00-\x1f]/.test(url)) return undefined;
  return url;
}

export interface MarkerInnerHtmlOpts {
  mode: LocationModeTag;
  size: number;
  fill: string;
  stroke: string;
  isSelected: boolean;
  /** Must come from safeMarkerThumbnailUrl: it goes unescaped into an inline style attribute. */
  thumbnailUrl?: string;
}

export function markerInnerHtml({
  mode,
  size,
  fill,
  stroke,
  isSelected,
  thumbnailUrl,
}: MarkerInnerHtmlOpts): string {
  // A selected marker keeps its colours: it is larger (the caller's `size`), opaque, with a wider
  // outline and a deeper shadow, and `markerSelectionRing` draws its ring.
  const opacity = isSelected ? 1 : 0.9;
  const strokeWidth = isSelected ? 3 : 2;
  const strokeColor = stroke;
  const shadow = isSelected
    ? 'box-shadow:0 1px 6px rgba(0,0,0,0.55);'
    : 'box-shadow:0 1px 3px rgba(0,0,0,0.4);';
  // clip-path doesn't follow box-shadow, so the hexagon/diamond shapes use
  // filter:drop-shadow on the outer wrapper instead.
  const dropShadow = isSelected
    ? 'filter:drop-shadow(0 1px 3px rgba(0,0,0,0.55));'
    : 'filter:drop-shadow(0 1px 2px rgba(0,0,0,0.4));';
  // Border-bounded shapes (circle, diamond-without-thumbnail) share this tail. They are drawn
  // border-box, so they keep `size` px in any page: centred on the anchor and inside the ring.
  const sharedTail = `background:${fill};border:${strokeWidth}px solid ${strokeColor};${shadow}opacity:${opacity}`;
  // When the model has an associated 3D thumbnail, the inner shape is filled
  // with the image instead of a flat color; the outer colored shape still
  // shows through as a ring, preserving the model color.
  // A black backing color sits behind the thumbnail image so transparent
  // regions of the PNG render black rather than showing the map (circle) or
  // the colored ring layer (hexagon/diamond) through them.
  const innerFill = thumbnailUrl
    ? `background-color:#000;background-image:url('${thumbnailUrl}');background-size:cover;background-position:center;`
    : `background:${fill};`;

  // Hexagon (Dynamic) and diamond (None-with-thumbnail) both use a clip-path:
  // an outer colored shape with an inset inner shape carrying the fill/image.
  // clip-path doesn't clip a border, so the colored ring comes from the inset.
  const clipShape = (clipPath: string): string => {
    const inset = isSelected ? 2.5 : 1.5; // 1.5px avoids the 1px anti-alias seam at 2px
    return `<div style="position:relative;width:${size}px;height:${size}px;background:${strokeColor};clip-path:${clipPath};${dropShadow}opacity:${opacity}"><div style="position:absolute;inset:${inset}px;${innerFill}clip-path:${clipPath}"></div></div>`;
  };

  if (mode === 'Dynamic') {
    return clipShape(HEX_CLIP);
  }

  if (mode === 'None') {
    // The thumbnail variant clips to a diamond; the plain variant stays a
    // cheaper bordered rotated square.
    if (thumbnailUrl) return clipShape(DIAMOND_CLIP);
    return `<div style="box-sizing:border-box;width:${size}px;height:${size}px;${sharedTail};transform:rotate(45deg)"></div>`;
  }

  // Static (circle). With a thumbnail, background-clip:padding-box keeps the
  // image inside the colored border ring rather than bleeding under it.
  const circleFill = thumbnailUrl
    ? `${innerFill}background-clip:padding-box;${shadow}opacity:${opacity}`
    : sharedTail;
  const circleBorder = thumbnailUrl ? `border:${strokeWidth}px solid ${strokeColor};` : '';
  return `<div style="box-sizing:border-box;width:${size}px;height:${size}px;border-radius:50%;${circleBorder}${circleFill}"></div>`;
}

/** A point in px from a marker's centre: x right, y down. */
type Point = readonly [number, number];

/** The outline of a marker's silhouette (`markerInnerHtml`) centred on (0, 0): a circle's radius, or
 *  the corners of a convex polygon. */
type Silhouette = { r: number } | { corners: readonly Point[] };

function silhouetteOf(mode: LocationModeTag, size: number, thumbnail: boolean): Silhouette {
  const h = size / 2;
  if (mode === 'Dynamic') {
    return {
      corners: [
        [-h / 2, -h],
        [h / 2, -h],
        [h, 0],
        [h / 2, h],
        [-h / 2, h],
        [-h, 0],
      ],
    };
  }
  if (mode === 'None') {
    // The thumbnail diamond is clipped inside the box; the plain one is the box turned 45 degrees,
    // so its corners reach past the box.
    const d = thumbnail ? h : h * Math.SQRT2;
    return {
      corners: [
        [0, -d],
        [d, 0],
        [0, d],
        [-d, 0],
      ],
    };
  }
  return { r: h };
}

/** A convex polygon (around the origin) grown by `d` px: every edge moved `d` outward, parallel to
 *  itself, so the corners stay sharp. */
function grown(corners: readonly Point[], d: number): Point[] {
  const n = corners.length;
  const outward = (a: Point, b: Point): Point => {
    const len = Math.hypot(b[0] - a[0], b[1] - a[1]);
    const x = (b[1] - a[1]) / len;
    const y = (a[0] - b[0]) / len;
    // The origin is inside the polygon, so the outward normal points away from it.
    return x * a[0] + y * a[1] >= 0 ? [x, y] : [-x, -y];
  };
  return corners.map((p, i) => {
    const n1 = outward(corners[(i + n - 1) % n], p);
    const n2 = outward(p, corners[(i + 1) % n]);
    // The corner where the two moved edges meet.
    const k = d / (1 + n1[0] * n2[0] + n1[1] * n2[1]);
    return [p[0] + (n1[0] + n2[0]) * k, p[1] + (n1[1] + n2[1]) * k];
  });
}

const px = (v: number): number => Math.round(v * 100) / 100;

/** How far a marker's selection ring and its halo reach from the marker's centre: `max` in any
 *  direction, `up` and `down` straight up and down. */
export interface SelectionRingReach {
  max: number;
  up: number;
  down: number;
}

export interface MarkerSelectionRingOpts {
  mode: LocationModeTag;
  size: number;
  /** The ring's colour: the marker's fill. A CSS colour; it must not come from user input. */
  color: string;
  /** The marker is filled with a thumbnail (its None diamond is then clipped inside its box). */
  thumbnail: boolean;
  /** A thin light halo outside the ring, for dark imagery (Satellite). */
  halo: boolean;
}

/**
 * The ring of a selected marker (`SELECTION_MARK`): a ring in `color` a small gap outside the
 * silhouette of `mode` at `size` px, following its shape, with a thin light halo outside the ring
 * when `halo`. `html` is an SVG over the marker's box that draws past it and takes no clicks.
 * `reach` counts the halo whether or not it is drawn, so a nose, a name pill or a tooltip placed
 * outside it does not move with the base layer.
 */
export function markerSelectionRing({
  mode,
  size,
  color,
  thumbnail,
  halo,
}: MarkerSelectionRingOpts): { html: string; reach: SelectionRingReach } {
  const { gapPx, ringPx, haloPx, haloOpacity, haloColor } = SELECTION_MARK;
  const shape = silhouetteOf(mode, size, thumbnail);
  // The outline `d` px outside the silhouette, stroked `width` px wide.
  const outline = (d: number, stroke: string, width: number, more = ''): string =>
    'r' in shape
      ? `<circle r="${px(shape.r + d)}" fill="none" stroke="${stroke}" stroke-width="${width}"${more}/>`
      : `<polygon points="${grown(shape.corners, d)
          .map(([x, y]) => `${px(x)},${px(y)}`)
          .join(' ')}" fill="none" stroke="${stroke}" stroke-width="${width}"${more}/>`;
  const haloSvg = halo
    ? outline(gapPx + ringPx + haloPx / 2, haloColor, haloPx, ` stroke-opacity="${haloOpacity}"`)
    : '';
  const ringSvg = outline(gapPx + ringPx / 2, escapeHtml(color), ringPx);
  const h = size / 2;
  const html = `<svg width="${size}" height="${size}" viewBox="${-h} ${-h} ${size} ${size}" style="position:absolute;left:0;top:0;overflow:visible;pointer-events:none;filter:drop-shadow(0 1px 2px rgba(0,0,0,0.4))">${haloSvg}${ringSvg}</svg>`;

  const out = gapPx + ringPx + haloPx;
  if ('r' in shape) {
    const r = shape.r + out;
    return { html, reach: { max: r, up: r, down: r } };
  }
  const edge = grown(shape.corners, out);
  return {
    html,
    reach: {
      max: Math.max(...edge.map(([x, y]) => Math.hypot(x, y))),
      up: Math.max(...edge.map(([, y]) => -y)),
      down: Math.max(...edge.map(([, y]) => y)),
    },
  };
}

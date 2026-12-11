/**
 * The markers of `MoversLayer` in a Leaflet layer, kept by id: added, moved in place and removed
 * as the movers change, never drawn again on a tick. Leaflet only, no React, so a test drives it
 * in a DOM.
 *
 * A marker is the Dynamic twin's hexagon. A mover with a heading gets a nose on a wrapper of its
 * own, so a new heading turns the wrapper in place, gliding the short way round (`headingRotation`).
 */
import L from 'leaflet';
import { headingRotation } from '../heading';
import { diffPositions, type LatLngTuple } from '../markerDiff';
import {
  escapeHtml,
  markerInnerHtml,
  markerSelectionRing,
  safeMarkerThumbnailUrl,
} from '../markerIcons';
import { headingNoseHtml, noseHeading, turnHeadingNose } from './headingNose';
import type { MarkerColors } from './makeMarkerIcon';
import { setMarkerInteractive } from './markerInteraction';

/** A moving twin to mark. Any object with these fields works, and `colorOf` gets it back whole. */
export interface MoverEntry {
  /** The same on every update: the marker is found by it. */
  id: string;
  /** Where it is now. A mover with a coordinate that is not a finite number gets no marker. */
  position: { latitude: number; longitude: number };
  /** Degrees clockwise from north: a nose on the marker points there. Null or left out: no nose. */
  heading?: number | null;
  /** Its name, on the tooltip; null or left out shows the id. */
  label?: string | null;
  /** Its model's name, on the tooltip. */
  modelName?: string | null;
  /** An image of its model: the hexagon is drawn larger, filled with it, as a twin marker with a
   *  thumbnail is (`makeMarkerIcon`). An unsafe URL is ignored (`safeMarkerThumbnailUrl`). */
  thumbnailUrl?: string | null;
}

/** How every marker shows: its colours, how high it stacks, whether it takes clicks, which one is selected. */
export interface MoverMarkersOptions<M extends MoverEntry> {
  colorOf: (mover: M) => MarkerColors;
  zIndexOffset: number;
  interactive: boolean;
  /** The selected mover's id: drawn as a selected twin marker is, and above every other marker. */
  selectedId?: string | null;
  /** A thin light halo outside the selected mover's ring, for dark imagery (Satellite). */
  halo?: boolean;
}

// The hexagon: plain, or larger with a thumbnail so the image stays legible, and larger again when
// selected (the twin marker's sizes, `makeMarkerIcon`). The box around it leaves room for the nose;
// a selected mover's ring, and its nose past the ring, overflow the box, which stays the click target.
const SIZE = 16;
const SELECTED_SIZE = 22;
const THUMB_SIZE = 30;
const SELECTED_THUMB_SIZE = 40;
const NOSE_ROOM = 5;
// The selected mover stacks above every marker, as `ClusteredMarkersLayer`'s selected twin does.
const SELECTED_Z = 100_000;

// What the layer keeps of each marker: the key of the icon last set (an unchanged icon is not set
// again), the tooltip last set, the rotation the nose shows (null: no nose), and the zIndexOffset last set.
interface MoverNote {
  marker: L.Marker;
  icon: string;
  tooltip: string;
  rotation: number | null;
  z: number;
}

export class MoverMarkers<M extends MoverEntry> {
  private readonly notes = new Map<string, MoverNote>();
  // The position the layer last gave each marker (`diffPositions`).
  private readonly last = new Map<string, LatLngTuple>();
  private interactive = true;
  private readonly layer: L.LayerGroup;
  private readonly onClick: (id: string) => void;

  /** Markers go into `layer`; a click on one calls `onClick` with its id. */
  constructor(layer: L.LayerGroup, onClick: (id: string) => void) {
    this.layer = layer;
    this.onClick = onClick;
  }

  /** Brings the markers in line with `movers`. */
  update(
    movers: readonly M[],
    { colorOf, zIndexOffset, interactive, selectedId = null, halo = false }: MoverMarkersOptions<M>,
  ) {
    const byId = new Map<string, M>();
    const positions = new Map<string, [number, number]>();
    for (const mover of movers) {
      const { latitude, longitude } = mover.position;
      if (!Number.isFinite(latitude) || !Number.isFinite(longitude)) continue;
      byId.set(mover.id, mover);
      positions.set(mover.id, [latitude, longitude]);
    }
    const { added, moved, removed } = diffPositions(this.last, positions);

    for (const id of removed) {
      const note = this.notes.get(id);
      if (note) this.layer.removeLayer(note.marker);
      this.notes.delete(id);
    }
    for (const id of moved) this.notes.get(id)?.marker.setLatLng(positions.get(id)!);
    if (interactive !== this.interactive) {
      this.interactive = interactive;
      for (const { marker } of this.notes.values()) setMarkerInteractive(marker, interactive);
    }
    for (const id of added) {
      const marker = L.marker(positions.get(id)!, { interactive, zIndexOffset });
      marker.on('click', () => this.onClick(id));
      this.notes.set(id, { marker, icon: '', tooltip: '', rotation: null, z: zIndexOffset });
    }
    for (const [id, mover] of byId) {
      const note = this.notes.get(id);
      if (!note) continue;
      const selected = id === selectedId;
      const z = selected ? SELECTED_Z : zIndexOffset;
      if (note.z !== z) {
        note.z = z;
        note.marker.setZIndexOffset(z);
      }
      this.restyle(note, mover, colorOf(mover), selected, halo);
    }
    for (const id of added) this.layer.addLayer(this.notes.get(id)!.marker);
  }

  private restyle(
    note: MoverNote,
    mover: M,
    colors: MarkerColors,
    selected: boolean,
    halo: boolean,
  ) {
    const { marker } = note;
    const heading = noseHeading(mover.heading);
    const rotation =
      heading === null
        ? null
        : (headingRotation(note.rotation ?? undefined, heading) ?? note.rotation);
    const thumbnailUrl = safeMarkerThumbnailUrl(mover.thumbnailUrl ?? undefined);
    // The halo shows on the selected mover only, so a new base layer redraws that one marker.
    const ringHalo = selected && halo;
    const icon = [
      colors.fill,
      colors.stroke,
      heading !== null,
      thumbnailUrl,
      selected,
      ringHalo,
    ].join('|');
    if (icon !== note.icon) {
      note.icon = icon;
      note.rotation = rotation;
      marker.setIcon(moverIcon(mover.id, colors, rotation, thumbnailUrl, selected, ringHalo));
    } else if (rotation !== note.rotation) {
      note.rotation = rotation;
      if (rotation === null || !turnHeadingNose(marker, rotation)) {
        marker.setIcon(moverIcon(mover.id, colors, rotation, thumbnailUrl, selected, ringHalo));
      }
    }
    const tooltip = moverTooltip(mover);
    if (tooltip !== note.tooltip) {
      note.tooltip = tooltip;
      if (marker.getTooltip()) marker.setTooltipContent(tooltip);
      else marker.bindTooltip(tooltip, { direction: 'top' });
    }
  }
}

/** The marker of a mover: the hexagon (filled with `thumbnailUrl`, already checked by
 *  `safeMarkerThumbnailUrl`, when given), and a nose at `rotation` degrees when not null. A
 *  selected mover is drawn as a selected twin marker is: larger, in its own colours, ringed in its
 *  fill colour (with a light halo when `halo`). */
function moverIcon(
  id: string,
  colors: MarkerColors,
  rotation: number | null,
  thumbnailUrl?: string,
  selected = false,
  halo = false,
): L.DivIcon {
  const size = thumbnailUrl
    ? selected
      ? SELECTED_THUMB_SIZE
      : THUMB_SIZE
    : selected
      ? SELECTED_SIZE
      : SIZE;
  const shape = markerInnerHtml({
    mode: 'Dynamic',
    size,
    fill: colors.fill,
    stroke: colors.stroke,
    isSelected: selected,
    thumbnailUrl,
  });
  const ring = selected
    ? markerSelectionRing({
        mode: 'Dynamic',
        size,
        color: colors.fill,
        thumbnail: !!thumbnailUrl,
        halo,
      })
    : null;
  // The nose sits on its own wrapper, so a new heading turns it without drawing the icon again. On a
  // selected mover the wrapper reaches past the box, so the nose starts a pixel past the ring and
  // halo (past their farthest reach: the nose turns).
  const past = ring ? Math.ceil(ring.reach.max - size / 2 + 1) : 0;
  const nose = rotation === null ? '' : headingNoseHtml(rotation, colors.stroke, past);
  const box = size + 2 * NOSE_ROOM;
  // A selected mover's tooltip opens at the top of its ring and halo.
  const tooltipUp = ring ? Math.max(box / 2, Math.ceil(ring.reach.up)) : box / 2;
  const selectedAttr = selected ? ' data-tt-selected="true"' : '';
  return L.divIcon({
    className: '',
    // data-tt-mover names the mover, for scripts and tests that drive the map.
    html: `<div data-tt-mover="${escapeHtml(id)}"${selectedAttr} style="position:relative;width:${box}px;height:${box}px">${nose}<div style="position:absolute;left:${NOSE_ROOM}px;top:${NOSE_ROOM}px;width:${size}px;height:${size}px">${ring?.html ?? ''}${shape}</div></div>`,
    iconSize: [box, box],
    iconAnchor: [box / 2, box / 2],
    tooltipAnchor: [0, -tooltipUp],
  });
}

function moverTooltip(mover: MoverEntry): string {
  return [
    `<strong>${escapeHtml(mover.label ?? mover.id)}</strong>`,
    mover.label ? `<span style="opacity:0.7">${escapeHtml(mover.id)}</span>` : null,
    mover.modelName ? escapeHtml(mover.modelName) : null,
  ]
    .filter(Boolean)
    .join('<br/>');
}

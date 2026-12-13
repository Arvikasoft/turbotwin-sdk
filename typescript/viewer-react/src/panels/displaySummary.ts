/**
 * The one-line summaries under each Display panel section title: state in,
 * string out, computed on every render and never stored. They only repeat
 * what the section's controls already carry.
 */

import type { TagOcclusionMode } from '../protocol';

const OCCLUSION_NAMES: Record<TagOcclusionMode, string> = {
  none: 'nothing',
  terrain: 'terrain',
  all: 'everything',
};

/** Markers: "With labels, hidden behind terrain", "Icons only", "Off".
 *  `occlusion` is left out where the client has no occlusion (the map). */
export function markersSummary({
  visible = true,
  labels,
  occlusion,
}: {
  visible?: boolean;
  labels: boolean;
  occlusion?: TagOcclusionMode;
}): string {
  if (!visible) return 'Off';
  const base = labels ? 'With labels' : 'Icons only';
  return occlusion ? `${base}, hidden behind ${OCCLUSION_NAMES[occlusion]}` : base;
}

/** Geospatial shapes, while the section is a single on/off switch: every
 *  twin's shapes of every kind, or nothing. */
export function geospatialSummary(visible: boolean): string {
  return visible ? 'All twins: Areas, Lines, Points' : 'Off';
}

/** Relationships: "All types", "3 of 7 types", "None", plus the per-twin
 *  filters added from a twin menu ("None, 2 twins"). */
export function relationshipsSummary({
  enabledTypes,
  totalTypes,
  customTwins = 0,
}: {
  enabledTypes: number;
  totalTypes: number;
  customTwins?: number;
}): string {
  const types =
    totalTypes === 0 && customTwins === 0
      ? 'No relationships'
      : enabledTypes === 0
        ? 'None'
        : enabledTypes >= totalTypes
          ? 'All types'
          : `${enabledTypes} of ${totalTypes} types`;
  if (customTwins === 0) return types;
  return `${types}, ${customTwins} ${customTwins === 1 ? 'twin' : 'twins'}`;
}

// Text of the measure readout strip (ViewerPage), kept pure so it is tested
// without React.

import type { MeasureChangedMessage, UnitSystem } from './protocol';
import { fmtArea, fmtLength } from './units';

export type MeasureMode = 'points' | 'size';

/** The hint under the measure readout, for the current gesture. */
export function measureHint(
  m: MeasureChangedMessage | null,
  mode: MeasureMode,
  polyline: boolean,
  snap: boolean,
): string {
  if (mode === 'size') {
    if (m?.size) return 'Rest pose. Click another twin, Delete clears, Esc exits';
    // A pin on a twin with no box: the viewer finishes with no size.
    if (m?.state === 'finished') return 'No 3D asset on this twin. Click another twin, Esc exits';
    return 'Click a twin to measure its size. Esc exits';
  }
  if (m?.state === 'finished') return 'Click to start over. Delete clears. Esc exits';
  const shift = snap
    ? 'Shift places freely'
    : 'Snapping off: points land under the cursor, hold Shift to snap once';
  if (polyline)
    return `Click to add points, click the last point to finish, the first to close. ${shift}. Delete removes the last. Esc exits`;
  return m?.points.length
    ? `Click the second point. ${shift}. Delete removes the first. Esc exits`
    : `Click the first point. ${shift}. Esc exits`;
}

/** The Size readout fields ("L 9.80 m", "W ...", "H ...", "Footprint ..."), or
 *  `null` while no box is pinned. */
export function sizeReadout(m: MeasureChangedMessage | null, units?: UnitSystem): string[] | null {
  const s = m?.size;
  if (!s) return null;
  return [
    `L ${fmtLength(s.lengthM, units)}`,
    `W ${fmtLength(s.widthM, units)}`,
    `H ${fmtLength(s.heightM, units)}`,
    `Footprint ${fmtArea(s.footprintM2, units)}`,
  ];
}

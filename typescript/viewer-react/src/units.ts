// Display units for the few lengths and speeds this package prints itself
// (camera sliders, save toasts). Values and the wire stay metric; the host
// passes the user's system as ViewerPage's `units` prop. Same format as the
// webclient's utils/formatUnits: value, thin space, unit.

import type { UnitSystem } from './protocol';

const FT = 0.3048;
const MPH_PER_MPS = 3600 / 1609.344;

/** A height: one decimal in m, whole ft. Never km or mi. */
export const fmtElevation = (m: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? `${(m / FT).toFixed(0)} ft` : `${m.toFixed(1)} m`;

/** A speed given in m/s: two decimals m/s, one decimal mph. */
export const fmtSpeed = (mps: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? `${(mps * MPH_PER_MPS).toFixed(1)} mph` : `${mps.toFixed(2)} m/s`;

const SQFT_PER_ACRE = 43_560;

/** A measured length (the measure readout): two decimals, m or ft, never km or mi. */
export const fmtLength = (m: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? `${(m / FT).toFixed(2)} ft` : `${m.toFixed(2)} m`;

/** An area, as the viewer's area label: one decimal m² (ha from a hectare),
 *  whole ft² (ac from an acre). */
export function fmtArea(m2: number, u: UnitSystem = 'metric'): string {
  if (u === 'imperial') {
    const ft2 = m2 / (FT * FT);
    return ft2 >= SQFT_PER_ACRE
      ? `${(ft2 / SQFT_PER_ACRE).toFixed(2)} ac`
      : `${ft2.toFixed(0)} ft²`;
  }
  return m2 >= 10_000 ? `${(m2 / 10_000).toFixed(2)} ha` : `${m2.toFixed(1)} m²`;
}

// Editable fields edit in the display unit and commit metres (m/s for speed).

/** The unit an editable length field shows. */
export const lengthUnit = (u: UnitSystem = 'metric') => (u === 'imperial' ? 'ft' : 'm');
/** Metres as the value of an editable length field. */
export const toDisplayLength = (m: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? m / FT : m;
/** An editable length field's value back in metres. */
export const fromDisplayLength = (v: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? v * FT : v;
/** The unit an editable speed field shows: km/h or mph. */
export const speedUnit = (u: UnitSystem = 'metric') => (u === 'imperial' ? 'mph' : 'km/h');
/** m/s as the value of an editable speed field. */
export const toDisplaySpeed = (mps: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? mps * MPH_PER_MPS : mps * 3.6;
/** An editable speed field's value back in m/s. */
export const fromDisplaySpeed = (v: number, u: UnitSystem = 'metric') =>
  u === 'imperial' ? v / MPH_PER_MPS : v / 3.6;

/**
 * The heading nose of a moving twin's marker: a small triangle on a wrapper of its own, turned to
 * the twin's heading. `MoversLayer` and `ClusteredMarkersLayer` both draw it, so a moving twin
 * points the same way on every map. A new heading turns the wrapper in place (`turnHeadingNose`),
 * gliding the short way round (`headingRotation`), without drawing the icon again.
 */
import type L from 'leaflet';

/** A heading worth a nose: a finite number of degrees clockwise from north, else null. */
export function noseHeading(heading: number | null | undefined): number | null {
  return typeof heading === 'number' && Number.isFinite(heading) ? heading : null;
}

/**
 * The nose's HTML, for a marker's positioned box: a wrapper `outset` px larger than the box on
 * every side, turned `rotation` degrees, with the triangle at its top in `color`. The triangle is
 * 5 px tall, so an outset of 5 puts it just outside the box, and 0 inside its top edge.
 */
export function headingNoseHtml(rotation: number, color: string, outset = 0): string {
  return `<div data-tt-heading style="position:absolute;inset:${-outset}px;pointer-events:none;transform:rotate(${rotation}deg);transition:transform 0.4s linear"><div style="position:absolute;left:50%;top:0;margin-left:-4px;border-left:4px solid transparent;border-right:4px solid transparent;border-bottom:5px solid ${color}"></div></div>`;
}

/** Turns the nose of a marker on the map to `rotation`; false when it has none to turn (not on the map, or no nose). */
export function turnHeadingNose(marker: L.Marker, rotation: number): boolean {
  const nose = marker.getElement()?.querySelector<HTMLElement>('[data-tt-heading]');
  if (!nose) return false;
  nose.style.transform = `rotate(${rotation}deg)`;
  return true;
}

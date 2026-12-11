/**
 * When the map shell may fit its view to bounds. Leaflet-free, so the rule is
 * testable without a browser.
 *
 * A map whose container has no size (a hidden dashboard tab is `display:none`,
 * a panel that has not laid out yet) must not fit: Leaflet's fit divides by
 * the container size and lands on NaN, which throws "Invalid LatLng object:
 * (NaN, NaN)" and, with no error boundary, blanks the page. Such a fit is held,
 * not dropped: the shell asks again when the container gets a real size.
 */

/** The container's size in pixels, as Leaflet's `getSize()` gives it. */
export interface ContainerSize {
  x: number;
  y: number;
}

/**
 * Whether to fit now: the container has a real size and these bounds (by
 * `key`) have not been fitted yet. `fittedKey` is the key of the last fit
 * done, compared by identity.
 */
export function shouldFit(size: ContainerSize, key: unknown, fittedKey: unknown): boolean {
  if (!(size.x > 0 && size.y > 0)) return false;
  return !Object.is(key, fittedKey);
}

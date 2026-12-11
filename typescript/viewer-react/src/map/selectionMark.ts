/**
 * How a selected twin looks in every web view, as in the 3D viewers: the twin keeps its own colour,
 * and a ring in that colour sits a small gap outside it, with a thin light halo outside the ring. The
 * widths are screen pixels, the same at any zoom: a view that scales its drawing divides them by its
 * zoom.
 */
export const SELECTION_MARK = {
  /** Gap between the twin and its ring. */
  gapPx: 2,
  /** The ring, in the twin's own colour. */
  ringPx: 3,
  /** The light halo just outside the ring. */
  haloPx: 1.5,
  haloOpacity: 0.9,
  haloColor: '#fafafa',
} as const;

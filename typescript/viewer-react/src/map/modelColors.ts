/**
 * The colours a 2D twin map draws a model and a relationship in, one rule for every web host (the
 * webclient's map and graph, and any host app's own map), so a model and a relationship look
 * the same wherever they show.
 *
 * Mirrored by Unreal's `FModelColor::Generate` (TurboTwin/Private/UI/Helpers/ModelColor.cpp) and
 * the bevy client's `ModelHues`: the strings here are pinned byte for byte by the tests, and a
 * change to them is a cross-client break, not a refactor. The contract the other clients check is
 * `modelColorVectors.json` and `relationshipColorVectors.json` beside this file, which
 * `node scripts/generate-color-vectors.mjs` writes from this module.
 */

/** A model's fill (`bg`) and outline (`border`), as CSS colours. */
export interface ModelColors {
  bg: string;
  border: string;
}

/** The colours of a twin with no model. */
export const DEFAULT_MODEL_COLORS: ModelColors = { bg: '#2196F3', border: '#1976D2' };

/**
 * 32-bit signed string hash, the one Unreal's model colour helper uses. Forced to int32 at every
 * step: without it a real DTMI overflows into double precision and the clients drift apart.
 */
export function dtmiHash(s: string): number {
  let h = 0;
  for (let i = 0; i < s.length; i++) {
    h = s.charCodeAt(i) + ((h << 5) - h);
    h = h | 0;
  }
  return h;
}

/**
 * One golden-angle hue per distinct key, ranked by sorted key, so the result never depends on the
 * order the keys come in. Pass every model DTMI of the project: hues are then spread over the set,
 * where a pure hash puts two models 1° apart (birthday collisions).
 */
export function goldenAngleHues(keys: Iterable<string>): Map<string, number> {
  const out = new Map<string, number>();
  [...new Set(keys)].sort().forEach((k, i) => out.set(k, Math.round((i * 137.508) % 360)));
  return out;
}

/**
 * Saturation and lightness for a hue. `shadeHash` shifts them within a bounded band (a model under
 * a parent, so siblings differ); null is the unshifted base (a root model).
 */
export function shadedColor(hue: number, shadeHash: number | null, isDark: boolean): ModelColors {
  // Unsigned shift, as Unreal's static_cast<uint32>(LeafHash) >> 8.
  const satShift = shadeHash !== null ? ((shadeHash >>> 0) % 21) - 10 : 0;
  const ligShift = shadeHash !== null ? ((shadeHash >>> 8) % 21) - 10 : 0;

  const baseSat = isDark ? 65 : 70;
  const baseLig = isDark ? 55 : 50;
  const sat = Math.min(90, Math.max(40, baseSat + satShift));
  const lig = Math.min(75, Math.max(25, baseLig + ligShift));
  const borderLig = isDark ? Math.min(90, lig + 15) : Math.max(10, lig - 15);

  return {
    bg: `hsl(${hue}, ${sat}%, ${lig}%)`,
    border: `hsl(${hue}, ${sat}%, ${borderLig}%)`,
  };
}

/**
 * A model's colours. The hue is the model's in `hues` (`goldenAngleHues` over the project's
 * models), else a hash of its family (`parentDtmi`, or the model itself for a root). A model under
 * a parent is shaded by its own hash, so siblings differ. For a model that extends several, pass
 * the lexicographically smallest parent, so every client agrees.
 */
export function modelColor(
  dtmi: string | null | undefined,
  parentDtmi: string | null | undefined,
  isDark: boolean,
  hues?: ReadonlyMap<string, number>,
): ModelColors {
  if (!dtmi) return DEFAULT_MODEL_COLORS;
  const parent = parentDtmi ?? null;
  const hue = hues?.get(dtmi) ?? Math.abs(dtmiHash(parent ?? dtmi) % 360);
  const hasFamily = parent !== null && parent !== dtmi;
  return shadedColor(hue, hasFamily ? dtmiHash(dtmi) : null, isDark);
}

/** A model's colours as a map marker's (`MarkerColors`): the fill, ringed in the outline. */
export function modelMarkerColors(
  dtmi: string | null | undefined,
  parentDtmi: string | null | undefined,
  isDark: boolean,
  hues?: ReadonlyMap<string, number>,
): { fill: string; stroke: string } {
  const { bg, border } = modelColor(dtmi, parentDtmi, isDark, hues);
  return { fill: bg, stroke: border };
}

/** A relationship line's colour by its direction from the shown twin: outgoing orange, incoming teal (never brand-tinted). */
export const RELATIONSHIP_DIRECTION_COLORS = { outgoing: '#e07012', incoming: '#14b8a6' } as const;

/**
 * Saturation and lightness (percent) of a relationship's own colour: a paler band than any model's
 * (S 55 to 75, L 45 to 65 in the dark theme), so a relationship line never looks like a twin.
 */
export const RELATIONSHIP_SATURATION = 30;
export const RELATIONSHIP_LIGHTNESS = 74;

/**
 * A relationship name's hue (0 to 359): `dtmiHash` of the name, so one relationship type has one
 * hue in every client. Not tied to a model colour: one model can have many relationship types.
 */
export function relationshipHue(name: string): number {
  return Math.abs(dtmiHash(name) % 360);
}

/**
 * The one relationship line colour for every web surface. With a direction (relative to the shown
 * twin), orange out and teal in; without one, the relationship name's own colour, so the types
 * stay apart. The bevy client's `relationships::relationship_srgb` computes the same colour (its
 * `line_color` then adds an HDR glow), checked against `relationshipColorVectors.json`. The pale
 * colour is meant for dark backgrounds.
 */
export function relationshipColor(
  name: string,
  direction?: 'outgoing' | 'incoming',
  colors: { outgoing: string; incoming: string } = RELATIONSHIP_DIRECTION_COLORS,
): string {
  if (direction === 'outgoing') return colors.outgoing;
  if (direction === 'incoming') return colors.incoming;
  return `hsl(${relationshipHue(name)}, ${RELATIONSHIP_SATURATION}%, ${RELATIONSHIP_LIGHTNESS}%)`;
}

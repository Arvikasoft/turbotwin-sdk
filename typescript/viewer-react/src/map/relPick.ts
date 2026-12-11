// The pure rule behind a map's "create a relationship" pick. No imports at all, so its test
// (Vitest, node environment, no DOM) can load this file.

/** The markers of a pick in progress: a click can choose the `valid` twins, and the source (`keep`) is never dimmed. */
export interface RelPick {
  valid: ReadonlySet<string>;
  keep: string;
}

/** The part of the Create-relationship wizard's state (`RelCreationModeState`) that decides the pick. */
export interface RelPickMode {
  /** `selectTarget` until a target is picked, then `preview`. */
  step: 'selectTarget' | 'preview';
  sourceTwinId: string;
  targetTwinId: string | null;
}

/**
 * Create relationship on a map: which markers a click can pick as the target.
 * Until a target is picked the valid targets are pickable; once one is picked
 * (preview) only it stays highlighted. The source is never dimmed. Null = no
 * pick in progress, a click opens details.
 */
export function relPickOf(
  mode: RelPickMode | null,
  validTargets: ReadonlySet<string>,
): RelPick | null {
  if (mode?.step === 'selectTarget') return { valid: validTargets, keep: mode.sourceTwinId };
  if (mode?.step === 'preview' && mode.targetTwinId)
    return { valid: new Set([mode.targetTwinId]), keep: mode.sourceTwinId };
  return null;
}

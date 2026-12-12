/**
 * Chunked apply orchestration. The reducer caller is injected so this stays
 * Spacetime-free (webclient passes conn.reducers, MCP passes its client).
 * Order: model property extensions → models → twins → relationships.
 * Cancellable between chunks; already-applied chunks stay — rerun is
 * idempotent (twin ids are deterministic, so a rerun writes the same twins;
 * property extensions re-diff against the live model on every run, so a
 * re-applied add is simply a no-op the second time around).
 */
import type { ModelPropertyAdd, TransformResult } from './transform';

/** Applies > this many rows require an explicit confirmation (plan Locked #10). */
export const ROW_CONFIRM_THRESHOLD = 5000;

export type ApplyStage = 'modelProperties' | 'models' | 'twins' | 'relationships';

export interface ApplyProgress {
  stage: ApplyStage;
  /** chunks completed so far, across all stages */
  done: number;
  total: number;
}

export interface ApplyCallbacks {
  callReducer: (graphJson: string, stage: ApplyStage) => Promise<void>;
  /**
   * Adds one property transformSource found missing on a REUSED import-owned
   * model (`dtmi:import:*`) — must land before the twin chunks that write it,
   * or the module rejects the whole chunk ("Property 'X' is not defined in
   * model 'Y'") and rolls it back. Optional: a caller that omits it (e.g. an
   * older MCP build) just skips these extensions and keeps the pre-fix
   * behavior for the reused-model case.
   */
  addModelProperty?: (add: ModelPropertyAdd) => Promise<void>;
  onProgress?: (p: ApplyProgress) => void;
  isCancelled?: () => boolean;
}

export interface ApplyOutcome {
  completedChunks: number;
  totalChunks: number;
  cancelled: boolean;
}

/** The object arguments of the core `add_model_property` reducer for one added property. */
function addModelPropertyArgs({ dtmi, name, schema, description }: ModelPropertyAdd) {
  return {
    dtmi,
    name,
    // `schema` is a lowercase DTDL primitive ('string', 'dateTime'), the whole coerce-type domain
    schema: { tag: 'Primitive' as const, value: { tag: schema.charAt(0).toUpperCase() + schema.slice(1) } },
    writable: true,
    displayName: { entries: [] as { key: string; value: string }[] },
    // a collect's row-shape note: the twin panel shows the rows by it
    description: { entries: description ? [{ key: 'en', value: description }] : [] },
    comment: undefined,
    parentRelationshipName: undefined,
  };
}

/**
 * The `addModelProperty` callback over a connection's reducer. Extends a REUSED
 * import-owned model with a property one single-property write at a time, never by
 * resending the model: that path deletes any content the diff was not told about.
 *
 * The reducer is insert-only. A property that landed since the model snapshot (a
 * concurrent import, a rapid retry) IS the desired end state, so it does not abort
 * the apply.
 */
export function modelPropertyAdder(
  call: (args: ReturnType<typeof addModelPropertyArgs>) => Promise<unknown>,
): NonNullable<ApplyCallbacks['addModelProperty']> {
  return async (add) => {
    try {
      await call(addModelPropertyArgs(add));
    } catch (e) {
      const msg = e instanceof Error ? e.message : String(e);
      if (!/already exists on model/i.test(msg)) throw e;
    }
  };
}

/** `record_import_run` rejects a created-ids blob over 1 MB: halve until it fits. */
export function boundedIdsJson(ids: string[]): { json: string; truncated: boolean } {
  const kept = [...ids];
  let json = JSON.stringify(kept);
  let truncated = false;
  while (json.length > 900_000 && kept.length > 0) {
    kept.length = Math.floor(kept.length / 2);
    json = JSON.stringify(kept);
    truncated = true;
  }
  return { json, truncated };
}

export async function applyTransform(
  result: Pick<TransformResult, 'modelsJson' | 'twinChunks' | 'relationshipChunks' | 'modelPropertyAdds'>,
  cb: ApplyCallbacks,
): Promise<ApplyOutcome> {
  const propertyAdds = cb.addModelProperty ? (result.modelPropertyAdds ?? []) : [];
  const graphWork: [ApplyStage, string][] = [
    ...(result.modelsJson ? ([['models', result.modelsJson]] as [ApplyStage, string][]) : []),
    ...result.twinChunks.map((c): [ApplyStage, string] => ['twins', c]),
    ...result.relationshipChunks.map((c): [ApplyStage, string] => ['relationships', c]),
  ];
  const total = propertyAdds.length + graphWork.length;
  let done = 0;

  for (const add of propertyAdds) {
    if (cb.isCancelled?.()) {
      return { completedChunks: done, totalChunks: total, cancelled: true };
    }
    await cb.addModelProperty!(add);
    done += 1;
    cb.onProgress?.({ stage: 'modelProperties', done, total });
  }

  for (const [stage, json] of graphWork) {
    if (cb.isCancelled?.()) {
      return { completedChunks: done, totalChunks: total, cancelled: true };
    }
    await cb.callReducer(json, stage);
    done += 1;
    cb.onProgress?.({ stage, done, total });
  }
  return { completedChunks: done, totalChunks: total, cancelled: false };
}

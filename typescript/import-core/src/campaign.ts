/**
 * Import CAMPAIGNS — an ordered list of import
 * steps saved as ONE template, plus the post-steps that repair what ordering
 * alone cannot. This is the AcmePlant runner
 * (`tools/acmeplant-import/acmeplant-excel-import.mts`) minus its credentials,
 * file paths and CLI flags: everything a webclient/MCP/CI caller has to
 * reproduce by hand today.
 *
 * Three things it exists to get right, all of them scars:
 *
 * 1. **Order.** The server SKIPS a relationship whose target twin doesn't
 *    exist yet, silently. Steps run in declaration order, targets first.
 * 2. **Cross-step context.** `transformSource` drops a relationship whose
 *    target is neither in the same file nor in `context.existingTwinIds`, so
 *    every step's twin ids are fed into the shared ValidationContext before
 *    the next step transforms — the runner's `feedContext()`. A step that is
 *    SKIPPED still validates and still feeds: its twins exist server-side from
 *    an earlier campaign run, and the steps after it link to them.
 * 3. **Reconcile.** Post-step `relink`: expected relationships (the union of
 *    every step's relationship chunks, skipped steps included) minus the live
 *    ones, re-added. Needed because an `UpdateExisting` twin upsert drops the
 *    twin's source-side relationships, so any step that re-upserts a twin an
 *    earlier step linked FROM leaves silent gaps (7,699 of them, live,
 *    2026-08-26). `conflictMode: 'MergeExisting'` (P1) is the real fix; relink
 *    stays as the verification, and as the repair for pre-P1 databases.
 *
 * The persisted form is the same `import_template.spec_json` a single spec
 * uses, tagged `kind: 'campaign'` — see `reducers/import_runs.rs`.
 */
import { z } from 'zod';
import type { ParsedSource } from './adapters';
import { applyTransform, boundedIdsJson, type ApplyCallbacks, type ApplyStage } from './apply';
import { fingerprintSource } from './profile';
import { MappingSpecSchema } from './spec';
import { transformSource, type TransformCounts, type ValidationContext } from './transform';
import { createdTwinIds, reportFromTransform, type ValidationReport } from './validate';

// ============================================================================
// The campaign document
// ============================================================================

export const CampaignStepSchema = z.object({
  /** unique within the campaign — keys receipts, `only`, and the result rows */
  name: z.string().min(1),
  /** which entry of the runner's `sources` map to read; omit when there is exactly one */
  source: z.string().optional(),
  spec: MappingSpecSchema,
  /**
   * Excluded from a whole-campaign run; runs only when named in `only`. For
   * repair passes that are destructive mid-campaign — AcmePlant's `area-fix`
   * re-upserts 30 area twins and, without MergeExisting, takes their 7,699
   * outgoing tag links with it.
   */
  optIn: z.boolean().default(false),
});
export type CampaignStep = z.infer<typeof CampaignStepSchema>;

/** Known post-steps. Mirrored server-side (`CAMPAIGN_POST_STEPS`). */
export const PostStepSchema = z.enum(['relink', 'locate']);
export type PostStep = z.infer<typeof PostStepSchema>;

export const CampaignSchema = z
  .object({
    kind: z.literal('campaign'),
    version: z.literal(1),
    name: z.string().optional(),
    steps: z.array(CampaignStepSchema).min(1),
    postSteps: z.array(PostStepSchema).default([]),
  })
  .superRefine((c, ctx) => {
    const seen = new Set<string>();
    for (const step of c.steps) {
      if (seen.has(step.name)) {
        ctx.addIssue({
          code: z.ZodIssueCode.custom,
          path: ['steps'],
          message: `duplicate step name '${step.name}'`,
        });
      }
      seen.add(step.name);
    }
  });
export type Campaign = z.infer<typeof CampaignSchema>;
export type CampaignInput = z.input<typeof CampaignSchema>;

// ============================================================================
// Callbacks + results
// ============================================================================

export interface RelationshipRef {
  sourceId: string;
  targetId: string;
  name: string;
}

/** What a caller needs to write an `import_run` receipt (undo needs one per step). */
export interface CampaignRunReceipt {
  runId: string;
  /**
   * `record_import_run`'s status. A CANCELLED step still gets a receipt: the
   * chunks it completed are on the server, and without a receipt those twins
   * are unreachable by `undo_import_run`.
   */
  status: 'applied' | 'cancelled';
  step: string;
  sourceName: string;
  fingerprint: string;
  specHash: string;
  durationMs: number;
  counts: TransformCounts;
  /** JSON array of the twin ids this step CREATED — the undo set */
  createdIdsJson: string;
  createdIdsTruncated: boolean;
}

export interface CampaignCallbacks {
  /**
   * One graph chunk. Same contract as `ApplyCallbacks.callReducer` plus the
   * step — a campaign's conflict mode is per-step (it lives in that step's
   * spec.options), so the caller cannot close over one.
   */
  callReducer: (graphJson: string, stage: ApplyStage, step: { name: string; conflictMode: string }) => Promise<void>;
  /** forwarded verbatim to applyTransform — see its doc for why it must exist */
  addModelProperty?: ApplyCallbacks['addModelProperty'];
  /** omit to run without receipts (dry runs, tests); otherwise `record_import_run` */
  recordRun?: (receipt: CampaignRunReceipt) => Promise<void>;
  /** live `twin_relationship_instance` rows — required by the `relink` post-step */
  liveRelationships?: () => Promise<Iterable<RelationshipRef>>;
  /**
   * Repair one missing relationship (`add_relationship`). Failures are counted,
   * not thrown — a target that legitimately doesn't exist must not abort the
   * rest of the reconcile. Called once per missing relationship: slow when
   * thousands are missing, but relink repairs only the gaps.
   * A bulk `add_relationships_from_json` would not do: it writes nothing when
   * one target is missing, so one bad row would fail the whole repair.
   */
  addRelationship?: (rel: RelationshipRef) => Promise<void>;
  onProgress?: (p: { step: string; stage: ApplyStage; done: number; total: number }) => void;
  /** checked between chunks AND between steps */
  isCancelled?: () => boolean;
}

export interface RunCampaignOptions {
  /** logical source name → parsed file; a step's `source` keys into this */
  sources: Record<string, ParsedSource>;
  /**
   * Seeded with the twin ids/models already in the project. MUTATED as the
   * campaign runs (each step's ids are added) — pass a fresh one per campaign.
   */
  context?: ValidationContext;
  /** run only these steps (by name), including `optIn` ones; still validates the rest */
  only?: string[];
  /** validate + reconcile-report only; no reducer calls at all */
  dryRun?: boolean;
  /**
   * Post-steps with no built-in implementation (`locate` →
   * match_scene_nodes_to_twins). NOT invoked on a `dryRun`: a handler exists to
   * call a writing reducer, so running one would break "no reducer calls at
   * all". A dry run reports the post-step as declared and stops there.
   */
  postStepHandlers?: Record<string, (result: CampaignResult) => Promise<void>>;
}

export type CampaignStepStatus = 'applied' | 'validated' | 'skipped' | 'blocked' | 'cancelled';

export interface CampaignStepResult {
  name: string;
  status: CampaignStepStatus;
  report: ValidationReport;
  chunks: { completed: number; total: number };
  runId?: string;
  /**
   * The receipt write failed. The step's writes LANDED — this says only that
   * `undo_import_run` has no handle on them, which the caller must surface
   * rather than discover later. Never thrown: throwing here would discard the
   * whole result and every other step's runId too.
   */
  receiptError?: string;
}

export interface RelinkResult {
  expected: number;
  live: number;
  missing: number;
  added: number;
  failed: number;
  /** first few failures, for the log line */
  failures: string[];
}

export interface CampaignResult {
  steps: CampaignStepResult[];
  relink?: RelinkResult;
  cancelled: boolean;
}

// ============================================================================
// Runner
// ============================================================================

const relKey = (r: RelationshipRef) => `${r.sourceId}\0${r.targetId}\0${r.name}`;

interface RelChunkDoc {
  digitalTwinsGraph?: {
    relationships?: { $sourceId: string; $targetId: string; $relationshipName: string }[];
  };
}

function collectRelationships(chunks: string[], into: Map<string, RelationshipRef>): void {
  for (const chunk of chunks) {
    for (const r of (JSON.parse(chunk) as RelChunkDoc).digitalTwinsGraph?.relationships ?? []) {
      const ref = { sourceId: r.$sourceId, targetId: r.$targetId, name: r.$relationshipName };
      into.set(relKey(ref), ref);
    }
  }
}

async function sha256Hex(text: string): Promise<string> {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

function resolveSource(step: CampaignStep, sources: Record<string, ParsedSource>): ParsedSource {
  const names = Object.keys(sources);
  const key = step.source ?? (names.length === 1 ? names[0] : undefined);
  if (key === undefined) {
    throw new Error(
      `campaign step '${step.name}' has no 'source' and there are ${names.length} sources (${names.join(', ')})`,
    );
  }
  const source = sources[key];
  if (!source) {
    throw new Error(`campaign step '${step.name}': no source named '${key}' (have: ${names.join(', ')})`);
  }
  return source;
}

/**
 * Run a campaign's steps in order against `cb`, then its post-steps.
 *
 * Stops at the first step whose spec has ERRORS (later steps hang off its
 * twins, so continuing would just deepen the damage) and returns what ran.
 * Everything else — row-level errors, skipped steps, relink failures, a failed
 * receipt write — is reported, not thrown.
 *
 * It throws ONLY from pre-flight, before anything is written: an unresolvable
 * step source, or a declared post-step whose callbacks/handler are missing.
 * Once the first chunk lands, throwing would take the result — and every
 * step's `runId`, the only undo handle on the twins just created — with it.
 */
export async function runCampaign(
  campaign: CampaignInput,
  cb: CampaignCallbacks,
  opts: RunCampaignOptions,
): Promise<CampaignResult> {
  const parsed = CampaignSchema.parse(campaign);
  const context: ValidationContext = opts.context ?? { models: [] };
  context.existingTwinIds ??= new Set<string>();
  const only = opts.only ?? [];
  const dryRun = opts.dryRun ?? false;

  // PRE-FLIGHT. Everything below is knowable before the first byte is written,
  // and a throw after step 1 has applied discards the whole CampaignResult —
  // including the runIds that are the only undo handle on the twins just
  // created. So the campaign either cannot start or does not throw.
  for (const step of parsed.steps) resolveSource(step, opts.sources);
  for (const post of parsed.postSteps) {
    if (opts.postStepHandlers?.[post]) continue;
    if (post !== 'relink') {
      throw new Error(`campaign post-step '${post}' needs an entry in postStepHandlers`);
    }
    // The built-in relink reports on a dry run (so it still reads live rows)
    // and only writes on a wet one.
    if (!cb.liveRelationships) {
      throw new Error("campaign post-step 'relink' needs the liveRelationships callback");
    }
    if (!dryRun && !cb.addRelationship) {
      throw new Error("campaign post-step 'relink' needs the addRelationship callback");
    }
  }

  const result: CampaignResult = { steps: [], cancelled: false };
  /** expected relationships across ALL steps, skipped ones included */
  const expected = new Map<string, RelationshipRef>();

  for (const step of parsed.steps) {
    if (cb.isCancelled?.()) {
      result.cancelled = true;
      break;
    }

    const source = resolveSource(step, opts.sources);
    const transformed = transformSource(step.spec, source, { context });
    const report = reportFromTransform(transformed);
    collectRelationships(transformed.relationshipChunks, expected);

    if (!report.ok) {
      result.steps.push({
        name: step.name,
        status: 'blocked',
        report,
        chunks: { completed: 0, total: 0 },
      });
      break;
    }

    const shouldApply = only.length > 0 ? only.includes(step.name) : !step.optIn;
    if (dryRun || !shouldApply) {
      feedContext(context, report);
      result.steps.push({
        name: step.name,
        status: dryRun ? 'validated' : 'skipped',
        report,
        chunks: { completed: 0, total: transformed.twinChunks.length + transformed.relationshipChunks.length },
      });
      continue;
    }

    const conflictMode = step.spec.options.conflictMode;
    const started = Date.now();
    const outcome = await applyTransform(transformed, {
      callReducer: (graphJson, stage) => cb.callReducer(graphJson, stage, { name: step.name, conflictMode }),
      addModelProperty: cb.addModelProperty,
      onProgress: (p) => cb.onProgress?.({ step: step.name, ...p }),
      isCancelled: cb.isCancelled,
    });

    let runId: string | undefined;
    let receiptError: string | undefined;
    // A CANCELLED step still gets a receipt. `applyTransform` checks
    // `isCancelled` at the TOP of each iteration, so `completedChunks` chunks
    // were fully awaited and landed server-side; skipping the receipt leaves
    // those twins with no undo handle at all. `record_import_run` has a
    // 'cancelled' status for exactly this.
    if (cb.recordRun) {
      runId = crypto.randomUUID();
      const { json, truncated } = boundedIdsJson(createdTwinIds(report.rowResults));
      try {
        await cb.recordRun({
          runId,
          status: outcome.cancelled ? 'cancelled' : 'applied',
          step: step.name,
          sourceName: source.name,
          fingerprint: await fingerprintSource(source),
          specHash: await sha256Hex(JSON.stringify(step.spec)),
          durationMs: Date.now() - started,
          counts: report.counts,
          createdIdsJson: json,
          createdIdsTruncated: truncated,
        });
      } catch (e) {
        // Reported, never thrown — see `CampaignStepResult.receiptError`.
        receiptError = String(e).slice(0, 200);
        runId = undefined;
      }
    }

    feedContext(context, report);
    result.cancelled = outcome.cancelled;
    result.steps.push({
      name: step.name,
      status: outcome.cancelled ? 'cancelled' : 'applied',
      report,
      chunks: { completed: outcome.completedChunks, total: outcome.totalChunks },
      runId,
      receiptError,
    });
    if (outcome.cancelled) break;
  }

  const ranEveryStep =
    result.steps.length === parsed.steps.length &&
    !result.cancelled &&
    !result.steps.some((s) => s.status === 'blocked');
  if (!ranEveryStep) return result;

  for (const post of parsed.postSteps) {
    const handler = opts.postStepHandlers?.[post];
    if (handler) {
      // A handler is a reducer call by definition (`locate` →
      // match_scene_nodes_to_twins, which sets twin locations and writes bbox
      // properties). `dryRun` promises no reducer calls at all, so it does not
      // get to run one.
      if (!dryRun) await handler(result);
      continue;
    }
    // 'relink' is the one post-step with a built-in; anything else without a
    // handler was refused in pre-flight, before the first write.
    result.relink = await relink(expected, cb, dryRun);
  }
  return result;
}

/**
 * Cross-step relationship targets: a target that exists only because an
 * EARLIER step created it is invisible to `transformSource` unless it is in
 * the context. Ids of error rows are fed too — the row failed validation, but
 * the twin may well exist server-side from a previous campaign run.
 */
function feedContext(context: ValidationContext, report: ValidationReport): void {
  for (const r of report.rowResults) {
    if (r.twinId) context.existingTwinIds!.add(r.twinId);
  }
}

async function relink(
  expected: Map<string, RelationshipRef>,
  cb: CampaignCallbacks,
  dryRun: boolean,
): Promise<RelinkResult> {
  if (!cb.liveRelationships) {
    throw new Error("campaign post-step 'relink' needs the liveRelationships callback");
  }
  const live = new Set<string>();
  for (const r of await cb.liveRelationships()) live.add(relKey(r));
  const missing = [...expected.values()].filter((r) => !live.has(relKey(r)));
  const out: RelinkResult = {
    expected: expected.size,
    live: live.size,
    missing: missing.length,
    added: 0,
    failed: 0,
    failures: [],
  };
  if (dryRun) return out;
  if (!cb.addRelationship) {
    throw new Error("campaign post-step 'relink' needs the addRelationship callback");
  }
  for (const rel of missing) {
    try {
      await cb.addRelationship(rel);
      out.added += 1;
    } catch (e) {
      out.failed += 1;
      if (out.failures.length < 5) {
        out.failures.push(`${rel.sourceId} -> ${rel.targetId} (${rel.name}): ${String(e).slice(0, 120)}`);
      }
    }
  }
  return out;
}

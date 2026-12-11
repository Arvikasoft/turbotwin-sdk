/**
 * Rig binding tools — framework-free handlers for `model_dof_link`:
 * declarative model-level animation bindings an agent can set up
 * ("make every truck's wheels spin with speed_kmh") without touching
 * Blueprint or the webclient.
 *
 * Model rows are per-DTMI DEFAULTS every twin of the model inherits;
 * a `twin_dof_link` row on a specific twin overrides the same dof_name.
 * Model rows bind by telemetry/property NAME (streams are per-twin and
 * cannot generalize). Validation (kinds, ranges, interface existence)
 * lives in the `set_model_dof_link` reducer — handlers surface its
 * error string rather than pre-validating a second time.
 *
 * Same consumer contract as ./twin.ts: mcp-server wraps these in
 * McpToolDef, agent-SDK can bind them as LangChain tools; descriptions
 * are exported so neither consumer hand-writes its own (tool
 * descriptions are load-bearing).
 */
import { z } from 'zod';
import { serializeForTool } from '../types.js';
import { directReducerInvoker, type ReducerInvoker } from './memory.js';

// ─────────────────────────────────────────────────────────────────────────────
// Row + connection shapes
// ─────────────────────────────────────────────────────────────────────────────

interface ModelDofLinkRow {
  linkId: bigint | { toString(): string };
  dtmi: string;
  dofName: string;
  sourceKind: string;
  sourceName: string;
  constantValue: number;
  kind: string;
  inMin: number;
  inMax: number;
  outMin: number;
  outMax: number;
  transitionSeconds: number;
  idleTimeoutSeconds: number;
}

/** Core-module connection shape used by rig tools. `model_dof_link` is
 *  optional — core modules deployed before the table have neither the table nor the reducers; handlers degrade honestly. */
export interface RigCoreConnectionLike {
  db: {
    model_dof_link?: { iter(): Iterable<ModelDofLinkRow> };
  };
  reducers: {
    setModelDofLink(args: {
      dtmi: string;
      dofName: string;
      sourceKind: string;
      sourceName: string;
      constantValue: number;
      kind: string;
      inMin: number;
      inMax: number;
      outMin: number;
      outMax: number;
      transitionSeconds: number;
      idleTimeoutSeconds: number;
    }): Promise<void>;
    clearModelDofLink(args: { dtmi: string; dofName: string }): Promise<void>;
  };
}

// ─────────────────────────────────────────────────────────────────────────────
// Zod schemas + descriptions
// ─────────────────────────────────────────────────────────────────────────────

export const RIG_TOOL_SCHEMAS = {
  list_model_dof_links: z.object({
    dtmi: z
      .string()
      .optional()
      .nullable()
      .describe('Filter by model DTMI (exact match). Omit to list every model-level binding in the project.'),
  }),
  set_model_dof_link: z.object({
    dtmi: z.string().describe('The DTDL model identifier whose twins inherit this binding'),
    dofName: z.string().describe("The rig DoF to drive (from the asset's rig manifest, e.g. 'wheel_spin')"),
    kind: z
      .enum(['position', 'velocity'])
      .describe("'position' seeks the clip (0..1 across its range); 'velocity' loops it at a rate in clip cycles/sec"),
    sourceKind: z
      .enum(['telemetry', 'property', 'constant', 'motion'])
      .describe(
        "Where the driving value comes from. 'motion' (velocity only) rolls a wheel from the twin's own movement, " +
          "using the rig's measured wheel_diameter_m, so no name or range is needed",
      ),
    sourceName: z
      .string()
      .optional()
      .nullable()
      .describe(
        "Telemetry or property NAME on the model (e.g. 'speed_kmh') — required unless sourceKind is 'constant' or 'motion'",
      ),
    constantValue: z
      .number()
      .optional()
      .nullable()
      .describe(
        "For sourceKind 'constant': the output itself — position: normalized 0..1; velocity: clip cycles/sec. No range mapping.",
      ),
    inMin: z
      .number()
      .optional()
      .nullable()
      .describe(
        'Input range start: the source value that maps to the DoF start (default 0). "30 km/h should look right" -> inMax=30.',
      ),
    inMax: z.number().optional().nullable().describe('Input range end: the source value that maps to the DoF end (default 1)'),
    outMin: z.number().optional().nullable().describe('Velocity only: output rate (cycles/sec) at inMin (default 0)'),
    outMax: z.number().optional().nullable().describe('Velocity only: output rate (cycles/sec) at inMax (default 1)'),
    transitionSeconds: z
      .number()
      .optional()
      .nullable()
      .describe(
        'Position only: smoothing time for a full-range seek, so sparse updates glide instead of snapping (default 0 = snap)',
      ),
    idleTimeoutSeconds: z
      .number()
      .optional()
      .nullable()
      .describe(
        'Velocity only: ease the rate to 0 when no sample arrives for this long — the offline-truck rule (default 0 = spin forever)',
      ),
  }),
  clear_model_dof_link: z.object({
    dtmi: z.string().describe('The DTDL model identifier'),
    dofName: z.string().describe('The DoF whose model-level binding to remove'),
  }),
} as const;

export const RIG_TOOL_DESCRIPTIONS = {
  list_model_dof_links:
    'List model-level rig animation bindings (model_dof_link): which telemetry/property/constant/motion drives which rig DoF for every twin of a model. ' +
    'Per-twin overrides live in twin_dof_link (query it with the table tools).',
  set_model_dof_link:
    "Bind a rig DoF for EVERY twin of a model (upserts on dtmi+dofName): drive a clip from a telemetry or property NAME, a constant, or the twin's own motion. " +
    "WRITES to the project. The value maps linearly from [inMin, inMax] onto the clip — 'position' seeks it, 'velocity' loops it at [outMin, outMax] cycles/sec. " +
    "For wheels on a moving vehicle use sourceKind 'motion' with kind 'velocity': the wheels then match the ground, with no range to set. " +
    'A twin_dof_link row on a specific twin overrides this default for the same DoF. DoF names come from the asset rig manifest (AssetMetadata key="rig").',
  clear_model_dof_link:
    'Remove a model-level rig binding (set_model_dof_link) by dtmi + dofName. WRITES to the project. Twins fall back to their own twin_dof_link rows, or stop animating that DoF.',
} as const;

export type RigToolName = keyof typeof RIG_TOOL_DESCRIPTIONS;

// ─────────────────────────────────────────────────────────────────────────────
// Arg types
// ─────────────────────────────────────────────────────────────────────────────

export type ListModelDofLinksArgs = z.infer<typeof RIG_TOOL_SCHEMAS.list_model_dof_links>;
export type SetModelDofLinkArgs = z.infer<typeof RIG_TOOL_SCHEMAS.set_model_dof_link>;
export type ClearModelDofLinkArgs = z.infer<typeof RIG_TOOL_SCHEMAS.clear_model_dof_link>;

// ─────────────────────────────────────────────────────────────────────────────
// Handlers
// ─────────────────────────────────────────────────────────────────────────────

function errStr(e: unknown): string {
  return e instanceof Error ? e.message : String(e);
}

const PREDATES = "model_dof_link is not available — this project's core module predates it (needs a module update).";

export async function listModelDofLinks(conn: RigCoreConnectionLike, args: ListModelDofLinksArgs): Promise<string> {
  try {
    const table = conn.db.model_dof_link;
    if (!table?.iter) return PREDATES;
    const rows = Array.from(table.iter()).filter((r) => !args.dtmi || r.dtmi === args.dtmi);
    if (rows.length === 0) {
      return args.dtmi ? `No model-level rig bindings for ${args.dtmi}.` : 'No model-level rig bindings in this project.';
    }
    return JSON.stringify(serializeForTool(rows), null, 2);
  } catch (err) {
    return `Failed to list model rig bindings: ${errStr(err)}`;
  }
}

export async function setModelDofLink(
  conn: RigCoreConnectionLike,
  args: SetModelDofLinkArgs,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(
      () =>
        conn.reducers.setModelDofLink({
          dtmi: args.dtmi,
          dofName: args.dofName,
          kind: args.kind,
          sourceKind: args.sourceKind,
          sourceName: args.sourceName ?? '',
          constantValue: args.constantValue ?? 0,
          inMin: args.inMin ?? 0,
          inMax: args.inMax ?? 1,
          outMin: args.outMin ?? 0,
          outMax: args.outMax ?? 1,
          transitionSeconds: args.transitionSeconds ?? 0,
          idleTimeoutSeconds: args.idleTimeoutSeconds ?? 0,
        }),
      'set_model_dof_link',
    );
    const source =
      args.sourceKind === 'constant'
        ? `constant ${args.constantValue ?? 0}`
        : args.sourceKind === 'motion'
          ? "the twin's own motion"
          : `${args.sourceKind} "${args.sourceName ?? ''}"`;
    return `Bound DoF "${args.dofName}" (${args.kind}) on ${args.dtmi} to ${source}. Every twin of the model inherits it; twin_dof_link rows override per twin.`;
  } catch (err) {
    return `Failed to set model rig binding: ${errStr(err)}`;
  }
}

export async function clearModelDofLink(
  conn: RigCoreConnectionLike,
  args: ClearModelDofLinkArgs,
  invoker: ReducerInvoker = directReducerInvoker,
): Promise<string> {
  try {
    await invoker(() => conn.reducers.clearModelDofLink({ dtmi: args.dtmi, dofName: args.dofName }), 'clear_model_dof_link');
    return `Cleared model-level binding for DoF "${args.dofName}" on ${args.dtmi}.`;
  } catch (err) {
    return `Failed to clear model rig binding: ${errStr(err)}`;
  }
}

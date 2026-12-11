/**
 * Import tools — the MCP surface of Import Studio.
 *
 * Claude IS the mapper on this surface: import_analyze_source returns a
 * SourceProfile, Claude authors the MappingSpec (JSON Schema published as
 * the turbotwin://schemas/mapping-spec-v1 resource), then import_validate
 * → import_apply. The heavy parsing/applying happens in this local Node
 * process — file contents never enter model context, only profiles,
 * validation summaries and receipts.
 */
import { z } from 'zod';
import * as fs from 'node:fs';
import * as path from 'node:path';
import {
  MappingSpecSchema,
  ROW_CONFIRM_THRESHOLD,
  applyTransform,
  boundedIdsJson,
  modelInfosFromTables,
  createdTwinIds,
  dtdlModelsFromNormalized,
  linkLossLines,
  modelPropertyAdder,
  normalizeDtdlPnp,
  parseSourceAsync,
  profileSource,
  transformSource,
  validateMapping,
  type MappingSpec,
  type ModelInfo,
  type ParsedSource,
  type ValidationContext,
  type ValidationReport,
} from '@turbotwin/import-core';
import { OnDemandSubscription, anyOf, readSnapshot, sqlLit } from '@turbotwin/sdk';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, readTable, isStanding } from './types.js';

// Side effect: legacy .xls in non-1252 codepages (loadParsedSource reads .xls).
// Lazy with a fallback: a source checkout whose import-core dist predates this
// file must still start (start.sh never rebuilds import-core). esbuild inlines
// a literal dynamic import, so the bundle still carries the table.
// @ts-ignore -- import-core's dist ships no .d.ts for this side-effect module
void import('@turbotwin/import-core/dist/xlsx-codepages.js').catch(() => {
  console.error('[import] xlsx codepage table unavailable; rebuild turbotwin-import-core for legacy .xls codepages');
});

const KIND_ENUM = z.enum(['csv', 'tsv', 'xlsx', 'json', 'jsonl', 'ifc']);

const sourceArgs = {
  path: z.string().optional().describe('Path to the source file on the local filesystem (preferred — the file never enters model context)'),
  content: z.string().optional().describe('Inline source text (CSV/JSON) when there is no file on disk'),
  name: z.string().optional().describe('Filename hint for inline content (drives format sniffing), e.g. "assets.csv"'),
  kind: KIND_ENUM.optional().describe('Explicit format override when the filename does not tell'),
};

function loadParsedSource(args: { path?: string; content?: string; name?: string; kind?: string }): Promise<ParsedSource> {
  if (args.path) {
    const data = /\.(xlsx|xls|ifc)$/i.test(args.path) ? new Uint8Array(fs.readFileSync(args.path)) : fs.readFileSync(args.path, 'utf-8');
    return parseSourceAsync({ name: path.basename(args.path), data, kind: args.kind as ParsedSource['kind'] | undefined });
  }
  if (args.content) {
    return parseSourceAsync({ name: args.name ?? 'inline.csv', data: args.content, kind: args.kind as ParsedSource['kind'] | undefined });
  }
  throw new Error('Provide either `path` or `content`.');
}

const MODEL_TABLES = ['dtdl_interface', 'dtdl_property', 'dtdl_relationship', 'dtdl_inheritance_chain', 'dtdl_telemetry', 'dtdl_component'];

/**
 * Project models (and with `withTwins` the twin ids) from core — same context the webclient uses:
 * the cache when the standing subscription holds every table, else one-off. Undefined with no
 * core connection, or when the read fails: validation then checks the file alone and says the
 * project was not checked (the server stays authoritative). With `required` (import_apply) a
 * failed read throws instead: without the models the run would record no created twins, so
 * import_undo_run could undo nothing.
 */
async function buildValidationContext(ctx: ToolContext, withTwins = true, required = false): Promise<ValidationContext | undefined> {
  const core = ctx.connections.core as any;
  if (!core?.db) return undefined;
  try {
    const tables = [...MODEL_TABLES, ...(withTwins ? ['digital_twin'] : [])];
    const db = tables.every((t) => isStanding(ctx, 'core', t))
      ? core.db
      : ((await readSnapshot(core, Object.fromEntries(tables.map((t) => [t, null])))).db as any);
    const twins = withTwins ? (Array.from(db.digital_twin.iter()) as any[]) : [];
    return {
      models: modelInfosFromTables(db),
      existingTwinIds: new Set<string>(twins.map((t) => t.twinId)),
      existingTwinModels: new Map<string, string>(twins.map((t) => [t.twinId, t.dtmi])),
    };
  } catch (e) {
    if (required) throw new Error(`Cannot read the project models, so nothing was applied: ${e instanceof Error ? e.message : String(e)}`, { cause: e });
    return undefined;
  }
}

/** Ids per one-off read of `digital_twin`: an OR chain of this many stays a small query. */
const ID_CHUNK = 100;

/** Chunk reads in flight at once. */
const ID_READS = 4;

/**
 * The ids of `ids` that `digital_twin` holds now, read one-off in OR chains of ID_CHUNK ids,
 * ID_READS at a time. A 10k-twin run is 100 reads (25 rounds).
 */
async function landedTwinIds(core: unknown, ids: string[]): Promise<Set<string>> {
  const landed = new Set<string>();
  const chunks: string[][] = [];
  for (let i = 0; i < ids.length; i += ID_CHUNK) chunks.push(ids.slice(i, i + ID_CHUNK));
  for (let i = 0; i < chunks.length; i += ID_READS) {
    const reads = await Promise.all(chunks.slice(i, i + ID_READS).map((c) => readTable(core, 'digital_twin', anyOf('twin_id', c))));
    for (const rows of reads) for (const r of rows?.iter() ?? []) landed.add(r.twinId);
  }
  return landed;
}

function parseSpec(raw: unknown): MappingSpec {
  const result = MappingSpecSchema.safeParse(raw);
  if (!result.success) {
    const issues = result.error.issues.map((i) => `${i.path.join('.')}: ${i.message}`).join('; ');
    throw new Error(`MappingSpec invalid: ${issues}. Schema: turbotwin://schemas/mapping-spec-v1`);
  }
  return result.data;
}

async function sha256Hex(text: string): Promise<string> {
  const digest = await crypto.subtle.digest('SHA-256', new TextEncoder().encode(text));
  return [...new Uint8Array(digest)].map((b) => b.toString(16).padStart(2, '0')).join('');
}

/** Row results are per-row — cap what enters model context. */
function summarizeReport(report: ValidationReport, maxRows = 20) {
  const problems = report.rowResults.filter((r) => r.status !== 'ok');
  const linkLoss = linkLossLines(report.counts);
  return {
    ok: report.ok,
    // A model reads this: `ok` alone would pass over the links that are not created.
    verdict: !report.ok ? 'invalid: the spec has errors' : linkLoss.length > 0 ? `valid, but ${linkLoss.join(', and ')}` : 'valid',
    totals: report.totals,
    counts: report.counts,
    specIssues: report.specIssues,
    problemRows: problems.slice(0, maxRows).map((r) => ({
      sheet: r.sheet,
      row: r.rowIndex + 1,
      twinId: r.twinId,
      status: r.status,
      messages: r.messages,
    })),
    problemRowsOmitted: Math.max(0, problems.length - maxRows),
  };
}

export function createImportTools(ctx: ToolContext): McpToolDef[] {
  return [
    {
      name: 'import_analyze_source',
      description:
        'Analyze a tabular source (CSV/TSV/XLSX/JSON/JSONL) or BIM model (IFC — projected to Spatial + Elements sheets with flattened property-set columns) for import into the twin graph: parses locally and returns a SourceProfile (sheets, columns with inferred types, null/unique ratios, samples, fingerprint) plus the project model list. Use the profile to author a MappingSpec (JSON Schema: resource turbotwin://schemas/mapping-spec-v1), then import_validate → import_apply. A sheet with several rows per key of another sheet (intervals, surveys, readings) is not an entity: collect it into the parent entity (`collect`), one JSON-array property per parent twin. Prefer `path` — file contents stay out of context.',
      inputSchema: z.object({ ...sourceArgs }),
      handler: async (args) => {
        const source = await loadParsedSource(args as any);
        const profile = await profileSource(source);
        const models = (await buildValidationContext(ctx, false))?.models.map((m) => ({
          dtmi: m.dtmi,
          properties: m.properties,
          relationships: m.relationships,
        }));
        return textResult(JSON.stringify({ profile, projectModels: models ?? 'core module not connected' }, null, 2));
      },
    },
    {
      name: 'import_validate',
      description:
        'Validate a MappingSpec against a source file without writing anything: full-file dry run (type coercions, twin-id uniqueness, relationship resolution, model/property existence, collected child rows with no parent). Returns a verdict, totals, spec issues and the first problem rows. The verdict says how many links have no target twin: those are not created. Iterate until ok, then import_apply.',
      inputSchema: z.object({
        spec: z.record(z.string(), z.any()).describe('The MappingSpec v1 (see resource turbotwin://schemas/mapping-spec-v1)'),
        ...sourceArgs,
      }),
      handler: async (args) => {
        const spec = parseSpec((args as any).spec);
        const source = await loadParsedSource(args as any);
        const report = validateMapping(spec, source, await buildValidationContext(ctx));
        return textResult(JSON.stringify(summarizeReport(report), null, 2));
      },
    },
    {
      name: 'import_apply',
      description: `Apply a validated MappingSpec: transforms rows to graph JSON and imports through the conflict-aware graph reducer in ≤2 MB chunks (models → twins → relationships). options.conflictMode sets what an existing twin keeps: MergeExisting (the default) writes this file's values and keeps its other properties, position and outgoing relationships; UpdateExisting (Replace) deletes every property, the position, the location stream and every outgoing relationship this file does not carry, plus the twin's geometry, rig and mesh-section bindings, so ask the user first. Twin ids are deterministic, so re-running writes the same twins again, no duplicates. Refuses more than ${ROW_CONFIRM_THRESHOLD} rows unless confirm=true — ask the user before confirming. Returns a receipt with counts, chunk stats and server warnings.`,
      inputSchema: z.object({
        spec: z.record(z.string(), z.any()).describe('The MappingSpec v1'),
        confirm: z.boolean().optional().describe(`Required true when the source has more than ${ROW_CONFIRM_THRESHOLD} rows`),
        ...sourceArgs,
      }),
      handler: async (args) => {
        const spec = parseSpec((args as any).spec);
        const source = await loadParsedSource(args as any);
        const context = await buildValidationContext(ctx, true, true);
        const report = validateMapping(spec, source, context);
        if (!report.ok) {
          return textResult(JSON.stringify({ applied: false, reason: 'spec has blocking errors — fix and re-validate', ...summarizeReport(report) }, null, 2));
        }
        if (report.totals.rows > ROW_CONFIRM_THRESHOLD && !(args as any).confirm) {
          return textResult(
            JSON.stringify(
              {
                applied: false,
                reason: `${report.totals.rows} rows exceeds the ${ROW_CONFIRM_THRESHOLD}-row blast-radius cap. Confirm with the user, then retry with confirm=true.`,
              },
              null,
              2,
            ),
          );
        }

        const core = ctx.connections.core as any;
        if (!core?.reducers) throw new Error('Core module not connected — cannot apply.');

        const t = transformSource(spec, source, { context });
        const linkLoss = linkLossLines(t.counts);
        const serverWarnings: { kind: string; message: string }[] = [];
        const onWarning = (_c: unknown, row: any) => serverWarnings.push({ kind: row.kind, message: row.message });
        core.db?.import_warning?.onInsert(onWarning);
        // import_warning is an event table with no run column, and the run id exists only after the apply:
        // its own subscription, applied before the apply and held until it ends. Not when the standing
        // subscription holds it: the SDK delivers an event row once per subscription, so each warning would repeat.
        const warnings = new OnDemandSubscription(() => core, ['SELECT * FROM import_warning'], { idleMs: null });
        const started = Date.now();
        try {
          const warningsLoaded = isStanding(ctx, 'core', 'import_warning') ? 'ready' : core.db?.import_warning ? await warnings.ensure() : 'error';
          const outcome = await applyTransform(t, {
            addModelProperty: modelPropertyAdder((args) => core.reducers.addModelProperty(args)),
            callReducer: async (graphJson) => {
              await core.reducers.importDtdlGraphFromJsonWithStringModes({
                graphJson,
                conflictModeStr: spec.options.conflictMode,
                configModeStr: 'SkipExisting',
              });
            },
          });
          // P2 receipt — makes this apply undoable. Fail-open on old modules.
          let runId: string | undefined;
          try {
            if (core.reducers.recordImportRun) {
              runId = crypto.randomUUID();
              const candidates = createdTwinIds(report.rowResults);
              // The connection now: a reconnect during a long apply replaced the one it started on.
              const landed = await landedTwinIds(ctx.connections.core ?? core, candidates);
              const createdIds = createdTwinIds(report.rowResults, (id) => landed.has(id));
              const { json, truncated } = boundedIdsJson(createdIds);
              await core.reducers.recordImportRun({
                runId,
                sourceName: source.name,
                fingerprint: (spec.source?.fingerprint as string) ?? '',
                specHash: await sha256Hex(JSON.stringify(spec)),
                durationMs: Date.now() - started,
                models: t.counts.models,
                twinsCreated: createdIds.length,
                twinsUpdated: t.counts.overwrites,
                relationships: t.counts.relationships,
                status: 'applied',
                createdIdsJson: json,
                createdIdsTruncated: truncated,
              });
            }
          } catch {
            runId = undefined;
          }
          return textResult(
            JSON.stringify(
              {
                applied: true,
                ...(linkLoss.length > 0 ? { linkWarning: linkLoss.join(', and ') } : {}),
                ...(runId ? { runId, undoWith: 'import_undo_run' } : {}),
                counts: t.counts,
                chunks: `${outcome.completedChunks}/${outcome.totalChunks}`,
                durationMs: Date.now() - started,
                rowWarnings: report.totals.warnings,
                serverWarnings: serverWarnings.slice(0, 20),
                serverWarningsOmitted: Math.max(0, serverWarnings.length - 20),
                ...(warningsLoaded === 'ready'
                  ? {}
                  : { serverWarningsNote: 'import_warning could not be subscribed, so the server warnings of this apply are not listed.' }),
                note: 're-running the same import writes the same twins again, no duplicates (twin ids are deterministic)',
              },
              null,
              2,
            ),
          );
        } finally {
          warnings.release();
          core.db?.import_warning?.removeOnInsert(onWarning);
        }
      },
    },
    {
      name: 'import_dtdl_models',
      description:
        'Upload one or more DTDL model definitions (interfaces) into the project — tolerant of Azure IoT Plug and Play (PnP) conventions from IoT Hub / the public iot-plugandplay-models repo (Thermostat, TemperatureController, …): semantic co-types like ["Telemetry","Temperature"] plus a `unit` field, `Component` entries whose `schema` is a bare DTMI referencing another interface in the same upload, `extends` as a string or an array, an interface-level `schemas` section of reusable schema definitions, localized displayName/description, and DTDL v2/v3 `@context`. Unsupported v3 constructs (Commands, unresolvable schema refs) degrade to warnings instead of failing the whole upload — this tool never throws on valid DTDL. Accepts a single interface, an array of interfaces, or a JSON-LD {"@graph": [...]} document. Prefer `path` — file contents never enter model context.',
      inputSchema: z.object({
        path: z.string().optional().describe('Path to a DTDL JSON file on disk (a single interface, an array of interfaces, or a JSON-LD @graph document)'),
        content: z.string().optional().describe('Inline DTDL JSON text when there is no file on disk'),
      }),
      handler: async (args) => {
        const { path: filePath, content } = args as { path?: string; content?: string };
        let raw: string;
        if (filePath) raw = fs.readFileSync(filePath, 'utf-8');
        else if (content) raw = content;
        else throw new Error('Provide either `path` or `content`.');

        let parsed: unknown;
        try {
          parsed = JSON.parse(raw);
        } catch (e) {
          return textResult(JSON.stringify({ applied: false, reason: `invalid JSON: ${e instanceof Error ? e.message : String(e)}` }, null, 2));
        }

        const { interfaces, warnings } = normalizeDtdlPnp(parsed);
        if (interfaces.length === 0) {
          return textResult(JSON.stringify({ applied: false, reason: 'no valid DTDL interfaces found in the input', warnings }, null, 2));
        }

        const core = ctx.connections.core as any;
        if (!core?.reducers?.addModels) throw new Error('Core module not connected or predates bulk model import.');

        const models = dtdlModelsFromNormalized(interfaces);
        await core.reducers.addModels({ models });

        return textResult(
          JSON.stringify(
            {
              applied: true,
              modelsUploaded: interfaces.length,
              dtmis: interfaces.map((i) => i.dtmi),
              warnings,
            },
            null,
            2,
          ),
        );
      },
    },
    {
      name: 'import_list_templates',
      description:
        'List saved import mapping templates (name, source fingerprint, when) and recent import runs (receipts with counts + status). Templates whose fingerprint matches a profiled source can be applied as the MappingSpec directly; runs with status "applied" can be undone with import_undo_run.',
      inputSchema: z.object({}),
      handler: async () => {
        const core = ctx.connections.core as any;
        // Every receipt is read (up to about 48 KB each) to show the last 20, so the read grows with the project's import history.
        const db = core?.db?.import_template ? ((await readSnapshot(core, { import_template: null, import_run: null })).db as any) : undefined;
        if (!db?.import_template) return textResult('Core module not connected or predates import templates.');
        const templates = (Array.from(db.import_template.iter()) as any[]).map((t) => ({
          id: Number(t.id),
          name: t.name,
          fingerprint: t.fingerprint,
          updatedAt: String(t.updatedAt),
        }));
        const runs = (Array.from(db.import_run?.iter() ?? []) as any[]).slice(-20).map((r) => ({
          runId: r.runId,
          source: r.sourceName,
          recordedAt: String(r.recordedAt),
          twinsCreated: r.twinsCreated,
          twinsUpdated: r.twinsUpdated,
          relationships: r.relationships,
          status: r.status,
          ...(r.status === 'undone' || r.status === 'undone_partial' ? { undoDeleted: r.undoDeleted, undoSkipped: r.undoSkipped } : {}),
          ...(r.createdIdsTruncated ? { notReached: notReached(r) } : {}),
        }));
        return textResult(JSON.stringify({ templates, recentRuns: runs }, null, 2));
      },
    },
    {
      name: 'import_save_template',
      description:
        'Save a MappingSpec as a reusable template keyed by the source fingerprint (from import_analyze_source). Re-dropping a source with the same sheets/columns then auto-matches it. Upserts by name.',
      inputSchema: z.object({
        name: z.string().describe('Template display name, e.g. "SAP monthly export"'),
        fingerprint: z.string().describe('The SourceProfile fingerprint this template applies to'),
        spec: z.record(z.string(), z.any()).describe('The MappingSpec v1 to save'),
      }),
      handler: async (args) => {
        const { name, fingerprint } = args as { name: string; fingerprint: string };
        const spec = parseSpec((args as any).spec);
        const core = ctx.connections.core as any;
        if (!core?.reducers?.saveImportTemplate) throw new Error('Core module not connected or predates import templates.');
        await core.reducers.saveImportTemplate({ name, fingerprint, specJson: JSON.stringify(spec) });
        return textResult(JSON.stringify({ saved: true, name, fingerprint }, null, 2));
      },
    },
    {
      name: 'import_undo_run',
      description:
        'Undo an import run: deletes the twins that run CREATED (cascade: properties, relationships, metadata). Twins that pre-existed are never deleted, and what the run wrote onto them is not reverted: neither its values nor what a Replace (UpdateExisting) run deleted. query_temporal (AS OF) reads the earlier state. Destructive: confirm with the user before calling.',
      inputSchema: z.object({
        runId: z.string().describe('The run id from import_apply receipts or import_list_templates recentRuns'),
      }),
      handler: async (args) => {
        const { runId } = args as { runId: string };
        const core = ctx.connections.core as any;
        if (!core?.reducers?.undoImportRun) throw new Error('Core module not connected or predates import runs.');
        await core.reducers.undoImportRun({ runId });
        // the reducer updates the run row in place — read the outcome back
        const run = Array.from((await readTable(core, 'import_run', `run_id = ${sqlLit(runId)}`))?.iter() ?? [])[0];
        return textResult(
          JSON.stringify(
            {
              status: run?.status,
              deleted: run?.undoDeleted,
              skipped: run?.undoSkipped,
              // A truncated run is still "undoing" after this call (its id list is far
              // past one batch), so the warning keys on the row, not the final status.
              ...(run?.createdIdsTruncated
                ? {
                    truncated: true,
                    notReached: notReached(run),
                    partial:
                      'The run created more twins than its receipt could list. The undo ends at status "undone_partial" and notReached twins stay in the project; tell the user.',
                  }
                : {}),
              note: 'skipped = pre-existing id collisions or already-deleted twins; what the run wrote onto twins that already existed is not reverted. status "undoing" = the rest of the listed twins is deleted in the background',
            },
            null,
            2,
          ),
        );
      },
    },
  ];
}

/** The created twins a truncated run's undo cannot reach: they never made it into its id list (cut at the size cap). */
function notReached(run: { twinsCreated: number; createdIdsJson: string }): number {
  let listed: number;
  try {
    listed = (JSON.parse(run.createdIdsJson) as unknown[]).length;
  } catch {
    listed = 0;
  }
  return Math.max(0, run.twinsCreated - listed);
}

/**
 * Client-side validation = the transform in dry-run + a summary.
 * P2 adds the server-authoritative validate_only dry-run; this is the P0 layer.
 */
import Papa from 'papaparse';
import type { ParsedSource } from './adapters';
import type { MappingSpec } from './spec';
import {
  transformSource,
  type RowResult,
  type SpecIssue,
  type TransformCounts,
  type TransformResult,
  type ValidationContext,
} from './transform';

export interface ValidationReport {
  /** true when nothing blocks an apply (row/spec warnings are allowed) */
  ok: boolean;
  totals: { rows: number; clean: number; warnings: number; errors: number };
  specIssues: SpecIssue[];
  rowResults: RowResult[];
  counts: TransformCounts;
  /** The ids of the models the import sends: `counts.models` of them. */
  modelIds: string[];
}

export function validateMapping(
  spec: MappingSpec,
  source: ParsedSource,
  context?: ValidationContext,
): ValidationReport {
  return reportFromTransform(transformSource(spec, source, { context }));
}

/**
 * The report for an ALREADY-transformed source — a caller that needs the
 * chunks too (the campaign runner) must not transform twice; a AcmePlant-sized
 * sheet is seconds of work per pass.
 */
export function reportFromTransform({
  counts,
  rowResults,
  specIssues,
  modelIds,
}: Pick<TransformResult, 'counts' | 'rowResults' | 'specIssues' | 'modelIds'>): ValidationReport {
  const totals = {
    rows: rowResults.length,
    clean: rowResults.filter((r) => r.status === 'ok').length,
    warnings: rowResults.filter((r) => r.status === 'warning').length,
    errors: rowResults.filter((r) => r.status === 'error').length,
  };
  return {
    ok: !specIssues.some((i) => i.severity === 'error'),
    totals,
    specIssues,
    rowResults,
    counts,
    modelIds,
  };
}

/**
 * The twin ids a run created, for its receipt: each id once, and only those that
 * are there after the apply (a failed or cancelled run wrote fewer than it planned).
 * The rows' create-or-overwrite was judged against the project at apply time.
 */
export function createdTwinIds(
  rowResults: Pick<RowResult, 'twinId' | 'action'>[],
  isPresent: (twinId: string) => boolean = () => true,
): string[] {
  const ids = new Set(rowResults.filter((r) => r.action === 'create').map((r) => r.twinId));
  return [...ids].filter(isPresent);
}

/** The downloadable import-report.csv (per-row results; spec issues as leading rows). */
export function buildImportReportCsv(report: Pick<ValidationReport, 'specIssues' | 'rowResults'>): string {
  const rows = [
    ...report.specIssues.map((i) => ({
      sheet: i.entity ?? '',
      row: '',
      twin_id: '',
      dtmi: '',
      status: i.severity === 'error' ? 'spec-error' : 'spec-warning',
      messages: i.message,
    })),
    ...report.rowResults.map((r) => ({
      sheet: r.sheet,
      row: r.rowIndex + 1,
      twin_id: r.twinId,
      dtmi: r.dtmi,
      status: r.status,
      action: r.action ?? '',
      messages: r.messages.join('; '),
    })),
  ];
  return Papa.unparse(rows, { columns: ['sheet', 'row', 'twin_id', 'dtmi', 'status', 'action', 'messages'] });
}

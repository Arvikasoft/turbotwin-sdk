/**
 * A `collect` packs a child sheet's rows into one string property of the
 * parent twin: a JSON array of row objects (the core stores no
 * Array<Object>). The transform marks that property's model description with
 * COLLECTED_ROWS_MARKER, so a reader (the web twin panel) can tell it apart
 * from any other string and show it as rows.
 */

/** The start of every collected property's model description (transform.ts collectDescription). */
export const COLLECTED_ROWS_MARKER = 'JSON array of rows from sheet ';

export function isCollectedRowsDescription(description: string | null | undefined): boolean {
  return !!description?.startsWith(COLLECTED_ROWS_MARKER);
}

/** The sheet a collected property's rows first came from, as its model description names it; else null. */
export function collectedSheetOf(description: string | null | undefined): string | null {
  if (!isCollectedRowsDescription(description)) return null;
  const end = description!.indexOf("': {");
  return end < 0 ? null : description!.slice(COLLECTED_ROWS_MARKER.length + 1, end);
}

export interface CollectedRows {
  rows: Record<string, unknown>[];
  /** every key of any row, in first-seen order */
  fields: string[];
}

/** A collected property's value as rows, or null when it is not a JSON array of objects. */
export function parseCollectedRows(json: string): CollectedRows | null {
  let value: unknown;
  try {
    value = JSON.parse(json);
  } catch {
    return null;
  }
  if (!Array.isArray(value)) return null;
  const fields = new Set<string>();
  for (const row of value) {
    if (row === null || typeof row !== 'object' || Array.isArray(row)) return null;
    for (const key of Object.keys(row)) fields.add(key);
  }
  return { rows: value as Record<string, unknown>[], fields: [...fields] };
}

/**
 * What a list holds, whatever the key order of its rows: equal digests mean the same rows in the same
 * order. So the transform and a reader of the stored JSON compare a list without moving the rows.
 *
 * FNV-1a in 32 bits, so a changed list reads as unchanged about once in 4 billion. That is enough for
 * what the digest is for: telling the user which stored lists an import would change.
 */
export function collectedRowsDigest(rows: readonly Record<string, unknown>[]): number {
  let hash = 0x811c9dc5;
  for (const row of rows) {
    const keys = Object.keys(row)
      .filter((k) => row[k] !== undefined)
      .sort();
    const text = JSON.stringify(keys.map((k) => [k, row[k]]));
    for (let i = 0; i < text.length; i += 1) hash = Math.imul(hash ^ text.charCodeAt(i), 0x01000193);
  }
  return hash >>> 0;
}

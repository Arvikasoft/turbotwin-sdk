---
name: tt-import
description: Import a tabular file (CSV/XLSX/JSON) into the twin graph with schema mapping
---

# Import Tabular Data

Import a CSV, TSV, XLSX, JSON or JSONL file (an asset register, a CMMS export,
a Fabric table dump…) into the TurboTwin twin graph. You author the column→model
mapping; the local tool process does all parsing and applying — the file itself
never enters your context.

## Steps

1. Ask the user for the file path if not provided as an argument. Do NOT read
   the file with the Read tool — pass the path to the tools instead.

2. Call `import_analyze_source` with `{ "path": "<file>" }`. You get back a
   `SourceProfile` (sheets, columns with inferred types, null/unique ratios,
   sample values, a fingerprint) plus the project's existing models.

3. Author a **MappingSpec v1** (JSON Schema: MCP resource
   `turbotwin://schemas/mapping-spec-v1`). Key decisions, in order:
   - **Row identity** — pick the stable column (asset tag, functional location,
     GUID): 100% filled, 100% unique, id-ish name. It becomes the slugified
     `twin_id`, so a re-import writes the same twins instead of duplicating
     them. Tell the user which column you chose and why.
   - **Several rows per parent** (intervals, surveys, readings: the key column
     is not unique and its values match another sheet's id column) — that
     sheet is not an entity: add a `collect` on the parent entity, so each
     parent twin gets one property holding those rows as a JSON array.
   - **Target model** — match each sheet to an existing model
     (`target: { "mode": "existing", "dtmi": … }`). Only propose a new
     interface (`mode: "proposeNew"`, full DTDL draft in `draft`) when nothing
     matches, and show the user the draft before applying (it creates a model).
   - **Properties** — map columns to model properties with
     `coerce: { "type": … }` matching the property schema; add
     `unit: { "from": "degF", "to": "degC" }` style conversions where the data
     clearly needs one (say so explicitly).
   - **Relationships** — FK-like columns (low-cardinality references to another
     sheet or to existing twins) become
     `{ "name": "contains", "direction": "in", "otherEnd": { "fromColumn": … } }`;
     use `crossSheet: { "sheet", "keyColumn" }` when the parent rows are in
     another sheet of the same file.
   - **Geo** — lat/lon-typed columns → `geo: { "latFrom", "lonFrom" }`.
   - **Mode** — leave `options.conflictMode` out: the default, `MergeExisting`,
     writes this file's values onto existing twins and keeps their other
     properties, position and relationships. `UpdateExisting` (Replace) deletes
     every property, the position, the location stream and every outgoing
     relationship this file does not carry, plus the twin's geometry, rig and
     mesh-section bindings: use it only when the user asks for it. A saved template
     keeps the mode it was saved with, Replace included.

4. Call `import_validate` with `{ "spec": <the spec>, "path": "<file>" }`.
   Fix spec issues and re-validate until `ok: true`. Show the user a compact
   mapping table (column → target, coercions, the id choice) plus the
   validation tally and the `verdict`. `ok: true` does not mean every link is
   made: when the verdict says links have no target twin, or were not checked,
   tell the user how many will not be created before you ask them to confirm.

5. After the user confirms, call `import_apply` with the spec and path.
   If the source exceeds 5,000 rows the tool refuses without `confirm: true` —
   only pass it after the user has explicitly approved the row count.

6. Present the receipt: twins/properties/relationships counts, duration,
   any server warnings, and the `linkWarning` when the receipt has one (links
   that were not created). Mention that re-running the same import writes the
   same twins again (no duplicates), and that the graph is visible in the
   webclient at Project → Graph (or Project → Import for the visual mapping
   studio).

## Error recovery

- `target model … does not exist` — list the project models from
  `import_analyze_source` output and re-match, or propose a new interface.
- Coercion warnings on many rows — the column type doesn't match the property
  schema; change the target property or the coerce type.
- `no row in sheet … with …` — the cross-sheet key column is wrong; check
  which column actually holds the parent key.
- XLSX over 50 MB is rejected — ask the user to export the sheet as CSV.

# @turbotwin/import-core

Tabular import engine for [TurboTwin](https://www.turbotwin.cloud/): parse a
source file, profile it, map it with a reviewable `MappingSpec`, validate,
transform to twin-graph JSON, and apply in chunks. Browser- and
Node-compatible; no DOM, no fs, no database dependency — the apply step calls
back into whatever client the host provides.

Built-in formats: CSV, TSV, XLSX, JSON, JSONL, GeoJSON, IFC (via web-ifc),
Parquet (via hyparquet).

Legacy `.xls` files saved in a codepage other than Windows-1252 (Cyrillic,
Greek, CJK, …) need SheetJS's codepage table, which is ~470 KB and therefore
opt-in: import `@turbotwin/import-core/dist/xlsx-codepages.js` once, for its
side effect, before parsing. The MCP server does; the webclient does not.

## Pipeline

```ts
import {
  parseSourceAsync, profileSource, validateMapping,
  transformSource, applyTransform,
} from '@turbotwin/import-core';

const source = await parseSourceAsync({ name: 'assets.xlsx', data: buffer });
const profile = profileSource(source);       // what a human or AI maps against
// ... author a MappingSpec (hand-written, template, or AI-proposed) ...
const report = validateMapping(source, spec, ctx);
const result = transformSource(source, spec, options);
await applyTransform(result, {
  callReducer: (graphJson, stage) => myClient.importGraphJson(graphJson),
});
```

Every stage is pure data-in/data-out except `applyTransform`, which drives the
injected `callReducer` — the webclient passes its live connection, the MCP
server passes its client, tests pass a recorder.

`report.ok` is true when no spec error blocks the apply. A link whose target
twin is missing does not block it, so read the counts too:
`counts.unresolvedLinks` is the links left out because their target is in
neither the file nor the project, and `counts.unverifiedLinks` is the links
sent without a check because no context was given (the server creates such a
link only when its target twin exists; they are not in `counts.relationships`).
Each is also a spec warning, and `linkLossLines(counts)` gives the same
sentences to put next to a verdict.

The `MappingSpec` (see `src/spec.ts`) is the single contract between all
surfaces. It is Zod-defined, versioned (`version: 1`), and its JSON Schema is
exported for AI structured outputs and template storage.

## Campaigns

A real migration is rarely one file. `runCampaign` executes an ordered list of
named steps against one injected callback set, then the post-steps:

```ts
import { runCampaign } from '@turbotwin/import-core';

await runCampaign(
  {
    kind: 'campaign', version: 1,
    steps: [
      { name: 'plant-tree', source: 'plant', spec: plantSpec },
      { name: 'equipment',  source: 'equip', spec: equipSpec },
    ],
    postSteps: ['relink'],
  },
  { callReducer, recordRun, liveRelationships, addRelationship },
  { sources: { plant, equip }, context },
);
```

Why an ordered list and not N separate imports:

- **Order is load-bearing** — the server SKIPS a relationship whose target twin
  does not exist yet, silently. Targets first.
- **Steps share a `ValidationContext`** — each step's twin ids are fed into it
  before the next step transforms, or a cross-file relationship is dropped
  client-side before it is ever sent. A step you skip still validates and still
  feeds.
- **`postSteps: ['relink']`** reconciles expected-vs-live relationships at the
  end and re-adds what is missing. Prefer `conflictMode: 'MergeExisting'`,
  which stops the gaps happening; keep relink as the verification.

`runCampaign` throws only from PRE-FLIGHT — an unresolvable step source, or a
post-step whose handler/callbacks are missing — because a throw after the first
chunk lands discards the result and every step's `runId`, the only undo handle
on the twins just created. Everything after that is reported: row errors,
skipped steps, relink failures, and a failed receipt write (`receiptError` on
the step result). A CANCELLED step still gets a receipt (`status: 'cancelled'`)
— its completed chunks are on the server and need to stay undoable. `dryRun`
means no reducer calls at all, so it does not invoke `postStepHandlers` either
(a handler exists to call a writing reducer).

The campaign document persists in the same place a single spec does
(`import_template.spec_json`, tagged `kind: 'campaign'`).

## Adding a format adapter

Formats are pluggable. An adapter turns one file format into the normalized
IR — `ParsedSource`: named sheets of row objects — and everything downstream
(profiling, mapping, validation, apply) works unchanged.

```ts
import { registerSourceAdapter, type ParsedSource } from '@turbotwin/import-core';

registerSourceAdapter({
  kind: 'survey-pts',              // becomes ParsedSource.kind
  extensions: ['pts'],             // sniffed from the file name
  parse({ name, data }): ParsedSource {
    const rows = parseMyFormat(data);
    return { kind: 'survey-pts', name, sheets: [{ name: 'points', columns: Object.keys(rows[0] ?? {}), rows }] };
  },
});
```

Contract details:

- **`extensions`** claim file extensions for sniffing; collisions with an
  already-registered adapter throw at registration time.
- **`binary: true`** if you need `ArrayBuffer`/`Uint8Array` input — string
  input is then rejected for you with a clear error.
- **`async: true` + an async `parse`** for heavy parsers. Put the dependency
  behind a dynamic `import()` inside `parse` so it loads only when the format
  is used (see the built-in IFC and Parquet adapters). Async adapters are
  reachable via `parseSourceAsync`; the sync `parseSource` fails fast with a
  pointer to it.
- **`sniffJsonRoot` + `parseJsonValue`** let a format claim plain `.json`
  files by their parsed root (GeoJSON does this for `FeatureCollection`
  roots; a CityJSON adapter would match `type: "CityJSON"`).
- Sheet **columns** should be flat, human-readable names — nested data is
  conventionally dot-flattened (`location.lat`); that is what mapping UIs and
  AI proposers see.

For a PR adding a built-in adapter: include a `*.node-test.ts` beside it and,
if a fixture file is needed, keep it small, synthetic, and hand-authored with
its provenance documented (see `src/fixtures/README.md` — no downloaded
third-party samples, no real-world data).

**Scope:** adapter contributions are welcome; the core pipeline (MappingSpec,
transform, apply semantics) is maintained by the TurboTwin team and changes
there should start as an issue, not a PR.

## License

Apache-2.0 — see [LICENSE](./LICENSE).

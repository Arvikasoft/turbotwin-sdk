import { readFileSync } from 'node:fs';
import { defineConfig } from 'vite-plus';

// Every build: the inlined schema manifest loses its $comment, which names repo
// paths, and the billing and platform modules, which no SDK or MCP client
// connects to (the MCP bundle inlines this build).
const schemaManifest = {
  name: 'tt-schema-manifest',
  load(id: string) {
    if (!/[\\/]generated[\\/]schema-manifest\.json$/.test(id)) return;
    const manifest = JSON.parse(readFileSync(id, 'utf8'));
    delete manifest.$comment;
    for (const m of ['billing', 'platform']) delete manifest.modules[m];
    return { code: `export default ${JSON.stringify(manifest)};`, moduleType: 'js' as const };
  },
};
// The built bug-report docs leave out the one reducer that only the platform's
// own deploy calls (it is in DEFAULT_BLOCKED_REDUCERS): no app can call it.
const bugReportDocs = {
  name: 'tt-bug-report-docs',
  load(id: string) {
    if (!/[\\/]reducer-docs[\\/]bugReportReducerDocs\.json$/.test(id)) return;
    const docs = JSON.parse(readFileSync(id, 'utf8'));
    delete docs.reducers.SyncDeploymentConfig;
    return { code: `export default ${JSON.stringify(docs)};`, moduleType: 'js' as const };
  },
};

export default defineConfig({
  // `vp pack` (tsdown): one ESM file per entry under dist/, shared code in chunks.
  pack: {
    // Output paths are the keys: dist/<key>.js (and .d.ts with --dts).
    entry: {
      index: 'src/index.ts',
      'service/index': 'src/service/index.ts',
      'viewer-protocol': 'src/viewer-protocol.ts',
      // `@turbotwin/sdk/icons`: the icon vocabulary as path data, no React.
      'icons/index': 'src/icons/index.ts',
      // `@turbotwin/sdk/bug-report`: browser-only, for an app's own "report a bug" form.
      'bug-report': 'src/bug-report.ts',
      // `@turbotwin/sdk/bug-report-args`: Node-safe, for the agents' feedback tool.
      'tool-handlers/bug-report-args': 'src/tool-handlers/bug-report-args.ts',
      // `@turbotwin/sdk/generated/<module>`: each shipped module's bindings and
      // named types (src/modules/<module>.ts). The optional-module loader imports
      // the same dist/generated/<module>/index.js. `platform` is not shipped.
      ...Object.fromEntries(
        ['core', 'telemetry', 'memory', 'multiplayer', 'simulator', 'bugReport', 'asset', 'org', 'launcher', 'connector'].map(
          (m) => [`generated/${m}/index`, `src/modules/${m}.ts`],
        ),
      ),
    },
    plugins: [schemaManifest, bugReportDocs],
    format: 'esm',
    target: 'node20',
    outDir: 'dist',
    clean: true,
    // dist/*.js, not .mjs: `main`, the exports map and the optional-module
    // loader's `./generated/<name>/index.js` import name these files.
    fixedExtension: false,
    // tsdown would turn declarations on by itself from `types`. The default
    // build stays JS-only: a declaration build needs the spacetimedb types,
    // which an install of this package as a file: dependency does not have.
    // `build:dts` (`--dts`) turns them on for the npm tarball.
    dts: false,
    // Drop JSDoc from dist, as tsup did; legal and annotation comments stay.
    outputOptions: { comments: { jsdoc: false } },
  },
  // `vp lint` (Oxlint) with its default rules (the correctness category).
  // maxWarnings 0: a warning fails the lint, so the count cannot grow.
  lint: {
    // Codegen output: scripts/regenerate-bindings.sh rewrites it.
    ignorePatterns: ['src/generated/**'],
    options: { maxWarnings: 0 },
  },
  // `vp fmt` (Oxfmt); `npm run lint` is `vp check`, which includes the format
  // check. The options are the ones that changed the fewest files of the
  // existing code (single quotes as before; widths 80-200 measured).
  fmt: {
    singleQuote: true,
    printWidth: 130,
    ignorePatterns: [
      'dist/**',
      // Codegen output: scripts/regenerate-bindings.sh rewrites both.
      'src/generated/**',
      'src/reducer-docs/**',
      // Prose stays as written, and npm owns package.json's layout.
      '**/*.md',
      'package.json',
    ],
  },
  // `vp test` (Vitest).
  test: {
    include: ['src/*.node-test.ts'],
    // The reconnect tests wait out real backoff timers (about 2.4 s each).
    testTimeout: 30_000,
    // Spies end with their test, as node:test's t.mock did.
    restoreMocks: true,
    // console.* writes to process.stdout/stderr, as under node:test: the
    // ServiceRuntime log-capture tests read console.log through a patched
    // process.stdout.write, which Vitest's console interception bypasses.
    disableConsoleIntercept: true,
  },
});

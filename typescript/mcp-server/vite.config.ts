import { defineConfig } from 'vite-plus';

export default defineConfig({
  // `vp pack` (tsdown). scripts/bundle.mjs builds the self-contained plugin
  // server with esbuild instead.
  pack: {
    entry: ['src/index.ts', 'src/login.ts', 'src/logout.ts', 'src/token.ts'],
    format: 'esm',
    target: 'node20',
    outDir: 'dist',
    clean: true,
    // dist/*.js, not .mjs: `main`, `bin` and the start script name them.
    fixedExtension: false,
    dts: false,
    // Drop JSDoc from dist, as tsup did; legal and annotation comments stay.
    outputOptions: { comments: { jsdoc: false } },
  },
  // `vp lint` (Oxlint): the one rule the ESLint config it replaced had on.
  // SpacetimeDB reducer calls (`conn.reducers.X(...)`) return Promises that
  // reject on the wire, and an un-awaited rejection is dropped silently: the
  // caller is the only party notified. Await every reducer call, or `void` it
  // when it has its own .catch (the startup joinMultiplayer, for example).
  lint: {
    plugins: ['typescript'],
    categories: { correctness: 'off' },
    // src/**/*.ts only, as before.
    ignorePatterns: ['dist/**', 'test/**', 'scripts/**', '*.mts', 'vite.config.ts', '**/*.{js,mjs,cjs}'],
    options: {
      // no-floating-promises needs type information (tsgolint).
      typeAware: true,
      maxWarnings: 0,
      reportUnusedDisableDirectives: 'error',
    },
    rules: {
      'typescript/no-floating-promises': ['error', { ignoreVoid: true, ignoreIIFE: true }],
    },
  },
  // `vp fmt` (Oxfmt); `npm run lint` is `vp check`, which includes the format
  // check. The options are the ones that changed the fewest files of the
  // existing code (single quotes as before; widths 80-200 measured, 160 is
  // the narrowest of the ties).
  fmt: {
    singleQuote: true,
    printWidth: 160,
    // Prose stays as written, and npm owns package.json's layout.
    ignorePatterns: ['dist/**', '**/*.md', 'package.json'],
  },
  // `vp test` (Vitest).
  test: {
    include: ['test/*.test.mjs'],
    // A temp home on every OS and BROWSER=none, before each test file
    // (test/temp-home.mjs says why).
    setupFiles: ['test/setup-home.mjs'],
    // node:test had no per-test limit. Several tests start the server or a
    // helper as a subprocess and wait seconds for it.
    testTimeout: 120_000,
    // Spies end with their test, as node:test's t.mock did.
    restoreMocks: true,
  },
});

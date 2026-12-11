import { defineConfig } from 'vite-plus';

export default defineConfig({
  // `vp pack` (tsdown).
  pack: {
    entry: ['src/index.ts', 'src/testdata.ts', 'src/xlsx-codepages.ts'],
    format: 'esm',
    target: 'node20',
    outDir: 'dist',
    clean: true,
    // dist/*.js, not .mjs: `main` and the public
    // `@turbotwin/import-core/dist/xlsx-codepages.js` path name these files.
    fixedExtension: false,
    // tsdown would turn declarations on by itself from `types`; consumers
    // read the TypeScript sources.
    dts: false,
    // Drop JSDoc from dist, as tsup did; legal and annotation comments stay.
    outputOptions: { comments: { jsdoc: false } },
  },
  // `vp fmt` (Oxfmt); `npm run lint` is `vp check`, which includes the format
  // check. The options are the ones that changed the fewest files of the
  // existing code (single quotes as before; widths 80-200 measured).
  fmt: {
    singleQuote: true,
    printWidth: 120,
    ignorePatterns: [
      'dist/**',
      // Test inputs, read byte for byte.
      'src/fixtures/**',
      // Prose stays as written, and npm owns package.json's layout.
      '**/*.md',
      'package.json',
    ],
  },
  // `vp lint` (Oxlint) with its default rules; a warning fails the lint.
  lint: { options: { maxWarnings: 0 } },
  // `vp test` (Vitest).
  test: {
    include: ['src/*.node-test.ts'],
    // node:test had no per-test limit; the IFC parse is the slow one.
    testTimeout: 30_000,
  },
});

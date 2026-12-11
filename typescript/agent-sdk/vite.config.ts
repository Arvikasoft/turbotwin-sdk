import { defineConfig } from 'vite-plus';

export default defineConfig({
  // `vp lint` (Oxlint). The ESLint config it replaced enabled no rule, and
  // Oxlint's default `correctness` category stays off to match. One rule is on:
  // an un-awaited SpacetimeDB reducer call drops its rejection silently, so
  // await every promise, or `void` it when it has its own .catch.
  lint: {
    plugins: ['typescript'],
    categories: { correctness: 'off' },
    ignorePatterns: ['dist/**', 'examples/**'],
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
  // `vp fmt` (Oxfmt); `npm run lint` is `vp check`, which runs the format
  // check and the linter. The options are the ones that changed the fewest
  // files of the existing code, which already used single quotes, semicolons
  // and trailing commas: printWidth 125 touched 61 of 79 files (120: 62,
  // 100: 65; double quotes: 76).
  fmt: {
    singleQuote: true,
    printWidth: 125,
    // The example is a package of its own; Markdown stays as written.
    ignorePatterns: ['examples/**', '**/*.md'],
  },
  // `vp pack` (tsdown). Dependencies stay external, as before.
  pack: {
    entry: ['src/index.ts'],
    format: 'esm',
    // dist/index.js, the file `main` and `exports` name (tsdown defaults to .mjs).
    fixedExtension: false,
    // No declarations: `types` and `exports.types` point at src/index.ts. `build:dts`
    // (`--dts`) turns them on for the npm tarball.
    dts: false,
  },
});

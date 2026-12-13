import { fileURLToPath } from 'node:url';
import { defineConfig } from 'vite-plus';

export default defineConfig({
  // `vp pack` (tsdown): dist/index.js for consumers that want prebuilt ESM, plus
  // one file per `./map` entry (keyed by output path).
  pack: {
    entry: {
      index: 'src/index.ts',
      'map/index': 'src/map/index.ts',
      'map/leaflet/index': 'src/map/leaflet/index.ts',
      'map/mui/index': 'src/map/mui/index.ts',
    },
    format: 'esm',
    target: 'es2020',
    outDir: 'dist',
    clean: true,
    // MUI 6's ESM icons import createSvgIcon from the directory
    // @mui/material/utils, which Node cannot load. Include just the icons
    // we use and point their helper import at the public Material entry.
    // The host still supplies Material, its theme and React.
    tsconfig: 'tsconfig.pack.json',
    // Move the icons' repeated client directives to the one entry using them.
    checks: { moduleLevelDirective: false },
    copy: [{ from: 'node_modules/@mui/icons-material/LICENSE', rename: 'LICENSE-mui-icons' }],
    deps: {
      alwaysBundle: [/^@mui\/icons-material\//],
      onlyBundle: ['@mui/icons-material'],
      neverBundle: [
        'react',
        'react-dom',
        '@mui/material',
        'leaflet',
        'leaflet.markercluster',
        'react-leaflet',
      ],
    },
    // dist/index.js, not .mjs: `main` and the exports map name it.
    fixedExtension: false,
    // tsdown would turn declarations on by itself from `types`; consumers
    // read the TypeScript sources.
    dts: false,
    // Drop JSDoc from dist, as tsup did; legal and annotation comments stay.
    outputOptions: {
      banner: (chunk) => (chunk.name === 'index' ? '"use client";' : ''),
      comments: { jsdoc: false },
      paths: { '@mui/material/utils': '@mui/material' },
    },
  },
  // `vp fmt` (Oxfmt); `npm run lint` is `vp check`, which includes the format
  // check. The options are the ones that changed the fewest files of the
  // existing code (single quotes as before; widths 80-200 measured, and the
  // default 100 won).
  fmt: {
    singleQuote: true,
    // Prose stays as written, and npm owns package.json's layout.
    ignorePatterns: ['dist/**', '**/*.md', 'package.json'],
  },
  // `vp lint` (Oxlint): the default correctness rules plus the React hooks
  // rules. Listing a plugin replaces the default set, so the defaults
  // (unicorn, typescript, oxc) are listed too. maxWarnings 0: a warning fails
  // the lint.
  lint: {
    plugins: ['unicorn', 'typescript', 'oxc', 'react'],
    rules: {
      'react/rules-of-hooks': 'error',
      'react/exhaustive-deps': 'warn',
    },
    options: { maxWarnings: 0 },
  },
  // `vp test` (Vitest).
  test: {
    include: ['src/**/*.test.mjs'],
    // The SDK is an optional peer, absent from this package's node_modules;
    // resolve its runtime sources the way tsconfig paths do for the types.
    alias: {
      '@turbotwin/sdk/generated': fileURLToPath(
        new URL('../turbotwin-sdk/src/modules', import.meta.url),
      ),
    },
  },
});

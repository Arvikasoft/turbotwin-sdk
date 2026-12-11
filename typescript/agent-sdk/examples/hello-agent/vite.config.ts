import { defineConfig } from 'vite-plus';

export default defineConfig({
  // `vp pack` (tsdown): src/index.ts -> dist/index.js, dependencies external.
  pack: {
    entry: ['src/index.ts'],
    format: 'esm',
    // Keep .js (tsdown defaults to .mjs).
    fixedExtension: false,
    dts: false,
  },
});

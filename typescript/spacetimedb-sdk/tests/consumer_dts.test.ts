import { spawnSync } from 'node:child_process';
import {
  cpSync,
  mkdtempSync,
  rmSync,
  symlinkSync,
  writeFileSync,
  mkdirSync,
} from 'node:fs';
import { createRequire } from 'node:module';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { expect, test } from 'vitest';

// fork: an app that emits declarations for generated bindings (its own SDK
// package build) must name the type of `reducers` and `procedures` through the
// package entry, so `ConvertToAccessorMap` has to be exported from it. Without
// that export tsc fails with TS2742 (TS2883 on TypeScript 7). The package sits
// in node_modules behind a symlink kept by `preserveSymlinks`, as an install.
test('generated bindings emit declarations against the installed package', () => {
  const tsc = createRequire(import.meta.url).resolve('typescript/bin/tsc');
  const pkg = fileURLToPath(new URL('..', import.meta.url));
  const dir = mkdtempSync(join(tmpdir(), 'stdb-dts-'));
  try {
    mkdirSync(join(dir, 'node_modules'));
    symlinkSync(pkg, join(dir, 'node_modules', 'spacetimedb'), 'dir');
    cpSync(
      join(pkg, 'case-conversion-test-client/src/module_bindings'),
      join(dir, 'module_bindings'),
      { recursive: true }
    );
    writeFileSync(
      join(dir, 'tsconfig.json'),
      JSON.stringify({
        compilerOptions: {
          strict: true,
          declaration: true,
          emitDeclarationOnly: true,
          outDir: 'out',
          skipLibCheck: true,
          target: 'ES2022',
          lib: ['ES2022', 'DOM'],
          module: 'ESNext',
          moduleResolution: 'Bundler',
          preserveSymlinks: true,
        },
        files: ['module_bindings/index.ts'],
      })
    );
    const result = spawnSync(
      process.execPath,
      [tsc, '-p', join(dir, 'tsconfig.json')],
      { encoding: 'utf8' }
    );
    expect(result.stdout + result.stderr).toBe('');
    expect(result.status).toBe(0);
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}, 60_000);

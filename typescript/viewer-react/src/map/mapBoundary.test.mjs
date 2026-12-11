// The map entries stay free of MUI and SpacetimeDB, so a host with neither can
// use them, and `./map` loads no Leaflet, so a test or worker can use it without
// a browser. Walks every source file of an entry's folder and everything it
// reaches through relative imports, and checks each bare import against that
// entry's allow-list.
// Run: `npm test` (vp test).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync, statSync } from 'node:fs';
import { dirname, join, relative, resolve } from 'node:path';
import { fileURLToPath } from 'node:url';

const MAP_DIR = dirname(fileURLToPath(import.meta.url));
const LEAFLET_DIR = join(MAP_DIR, 'leaflet');
const SRC = resolve(MAP_DIR, '..');
const PKG = resolve(SRC, '..');
const pkg = JSON.parse(readFileSync(join(PKG, 'package.json'), 'utf8'));

// `./map`: React at most. `./map/leaflet`: React, Leaflet and its marker cluster plugin.
// Each package must also be a peer dependency (checked below).
const PURE = /^(react|react-dom)(\/|$)/;
const WITH_LEAFLET = /^(react|react-dom|leaflet|react-leaflet|leaflet\.markercluster)(\/|$)/;

// `from 'x'` (imports and re-exports), `import 'x'`, `import('x')` and `require('x')`.
// Quoted strings only: a backtick would also match code spans in comments ("from `source`").
const SPECIFIER = /(?:\bfrom\s*|\bimport\s*\(?\s*|\brequire\s*\(\s*)['"]([^'"]+)['"]/g;

const isFile = (f) => {
  try {
    return statSync(f).isFile();
  } catch {
    return false;
  }
};
const resolveFile = (base) =>
  [base, `${base}.ts`, `${base}.tsx`, join(base, 'index.ts')].find(isFile);

/** Every file the entries reach through relative imports, the packages they import, and
 *  what is wrong with their imports. */
function walk(entries, allowed) {
  const seen = new Set();
  const packages = new Set();
  const problems = [];
  const stack = [...entries];
  while (stack.length) {
    const file = stack.pop();
    if (seen.has(file)) continue;
    seen.add(file);
    const where = relative(SRC, file);
    for (const [, spec] of readFileSync(file, 'utf8').matchAll(SPECIFIER)) {
      if (!spec.startsWith('.')) {
        if (!allowed.test(spec)) problems.push(`${where} imports '${spec}'`);
        packages.add(spec.split('/')[0]);
        continue;
      }
      const target = resolveFile(resolve(dirname(file), spec));
      if (!target) problems.push(`${where}: cannot resolve '${spec}'`);
      else if (relative(SRC, target).startsWith('..'))
        problems.push(`${where} reaches outside src/: '${spec}'`);
      else if (target === resolve(SRC, 'index.ts'))
        problems.push(`${where} imports the main entry (MUI)`);
      else stack.push(target);
    }
  }
  return { seen, packages, problems };
}

// Every shipped source file directly in a folder, exported or not (`files` ships all of src/).
const sourcesIn = (dir) =>
  readdirSync(dir)
    .filter((f) => /\.tsx?$/.test(f))
    .map((f) => join(dir, f));

test('./map reaches no Leaflet, no MUI and nothing outside its own files', () => {
  const { seen, problems } = walk(sourcesIn(MAP_DIR), PURE);
  assert.deepEqual(problems, []);
  assert.ok(seen.has(join(MAP_DIR, 'index.ts')), 'the entry was walked');
});

test('./map/leaflet reaches only React, Leaflet, its cluster plugin and the package files', () => {
  const { seen, problems } = walk(sourcesIn(LEAFLET_DIR), WITH_LEAFLET);
  assert.deepEqual(problems, []);
  assert.ok(seen.has(join(LEAFLET_DIR, 'index.ts')), 'the entry was walked');
});

test('every package the map entries import is a peer dependency', () => {
  const { packages } = walk([...sourcesIn(MAP_DIR), ...sourcesIn(LEAFLET_DIR)], WITH_LEAFLET);
  const undeclared = [...packages].filter((p) => !(p in pkg.peerDependencies));
  assert.deepEqual(undeclared, []);
});

// A host that typechecks a vendored copy of these sources finds an import's types only next to
// the package: its devDependencies, which a workspace install puts there. The `paths` into the
// webclient in tsconfig.json serve this repo's own typecheck only. react-leaflet ships its types.
const SHIPS_OWN_TYPES = new Set(['react-leaflet']);

test('every package the map entries import has its types in devDependencies', () => {
  const { packages } = walk([...sourcesIn(MAP_DIR), ...sourcesIn(LEAFLET_DIR)], WITH_LEAFLET);
  const untyped = [...packages].filter(
    (p) => !SHIPS_OWN_TYPES.has(p) && !(`@types/${p}` in pkg.devDependencies),
  );
  assert.deepEqual(untyped, []);
});

test('the walk flags a file that imports MUI', () => {
  const { problems } = walk([resolve(SRC, 'ToolRail.tsx')], WITH_LEAFLET);
  assert.ok(
    problems.some((p) => p.includes("'@mui/")),
    problems.join('\n'),
  );
});

test('package.json exports the map entries, and vp pack builds each', () => {
  const config = readFileSync(join(PKG, 'vite.config.ts'), 'utf8');
  for (const entry of ['map', 'map/leaflet', 'map/mui']) {
    assert.deepEqual(pkg.exports[`./${entry}`], {
      types: `./src/${entry}/index.ts`,
      default: `./dist/${entry}/index.js`,
    });
    // Keyed by output path; CI does not run `vp pack` for this package.
    assert.ok(config.includes(`'${entry}/index': 'src/${entry}/index.ts'`), entry);
  }
});

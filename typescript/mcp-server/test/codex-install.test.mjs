import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
import { existsSync, mkdirSync, mkdtempSync, readFileSync, symlinkSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { homedir } from 'node:os';

const installer = fileURLToPath(new URL('../codex/install.mjs', import.meta.url));
const project = () => mkdtempSync(join(homedir(), 'test folder '));
const install = (cwd) => spawnSync(process.execPath, [installer], { cwd, encoding: 'utf8' });

test('installs both Codex skills in the chosen folder with their local resources and leaves configuration untouched', () => {
  const cwd = project();
  const result = install(cwd);
  assert.equal(result.status, 0, result.stderr);
  assert.equal(existsSync(join(cwd, '.codex')), false);
  for (const name of ['turbotwin', 'turbotwin-app']) {
    const root = join(cwd, '.agents/skills', name);
    const skill = readFileSync(join(root, 'SKILL.md'), 'utf8');
    assert.ok(skill.startsWith(`---\nname: ${name}\n`));
    assert.ok(readFileSync(join(root, 'agents/openai.yaml'), 'utf8').includes('$' + name));
    for (const match of skill.matchAll(/\]\((references\/[^)]+)\)/g)) assert.ok(existsSync(join(root, match[1])));
  }
});

test('preflights both destinations before writing and preserves a customised skill', () => {
  const cwd = project();
  const root = join(cwd, '.agents/skills/turbotwin-app');
  mkdirSync(root, { recursive: true });
  writeFileSync(join(root, 'SKILL.md'), 'custom');
  assert.equal(install(cwd).status, 1);
  assert.equal(readFileSync(join(root, 'SKILL.md'), 'utf8'), 'custom');
  assert.equal(existsSync(join(cwd, '.agents/skills/turbotwin')), false);
});

test('does not follow a linked .agents directory out of the selected project', () => {
  const cwd = project();
  const other = project();
  symlinkSync(other, join(cwd, '.agents'), 'junction');
  assert.equal(install(cwd).status, 1);
  assert.equal(existsSync(join(other, 'skills')), false);
});

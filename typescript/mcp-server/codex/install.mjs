#!/usr/bin/env node
// Run from the target project. Only install local skills. Leave MCP, trust and login to the user.
import { cpSync, lstatSync, mkdirSync, realpathSync } from 'node:fs';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const names = ['turbotwin', 'turbotwin-app'];
const source = fileURLToPath(new URL('./skills/', import.meta.url));

function install() {
  if (process.argv.length !== 2) throw new Error('Run without arguments from the project directory.');
  const project = realpathSync('.');
  const agents = join(project, '.agents');
  const skills = join(agents, 'skills');
  for (const dir of [agents, skills]) {
    const existing = lstatSync(dir, { throwIfNoEntry: false });
    if (existing && !existing.isDirectory()) throw new Error(`Expected a directory, not a file or link, at ${dir}`);
  }
  for (const name of names) {
    const destination = join(skills, name);
    if (lstatSync(destination, { throwIfNoEntry: false })) throw new Error(`Already exists: ${destination}. Review it before updating.`);
    for (const file of ['SKILL.md', 'agents/openai.yaml']) {
      if (!lstatSync(join(source, name, file)).isFile()) throw new Error(`Missing ${name}/${file}`);
    }
  }
  mkdirSync(skills, { recursive: true });
  for (const name of names) {
    cpSync(join(source, name), join(skills, name), { recursive: true, force: false, errorOnExist: true });
  }
  console.log(`Installed $turbotwin and $turbotwin-app in ${skills}. Configure TurboTwin MCP and restart Codex here.`);
}

try {
  install();
} catch (error) {
  console.error(error.message);
  process.exitCode = 1;
}

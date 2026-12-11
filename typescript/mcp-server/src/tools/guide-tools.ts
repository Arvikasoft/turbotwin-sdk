/**
 * read_guide: the how-to text for a task, for an agent that has no skills (each MCP client but Claude Code with the
 * plugin). The texts are the skill files of the Claude Code plugin, so there is one source: a checkout reads the
 * plugin's folder, and the bundle carries a copy of the topics in guide-topics.json next to index.js (scripts/bundle.mjs).
 */
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { z } from 'zod';
import GUIDE_TOPICS from './guide-topics.json';
import { textResult, type McpToolDef } from './types.js';

const HERE = dirname(fileURLToPath(import.meta.url));
const guidesDir = (): string => (process.env.TT_MCP_BUNDLE === '1' ? join(HERE, 'guides') : join(HERE, '../../../packages/turbotwin-claude-plugin/skills'));

const NOTE =
  'This guide is also a skill of the TurboTwin plugin for Claude Code. A skill that it names is a topic of read_guide. ' +
  'A slash command, or a path of the plugin, exists only in Claude Code with the plugin: use the tools of this server in its place.';

function readGuide(topic: string): { description: string; body: string } {
  const dir = guidesDir();
  const text = readFileSync(join(dir, topic, 'SKILL.md'), 'utf8');
  const front = /^---\n([\s\S]*?)\n---\n?/.exec(text);
  return {
    description: /^description:\s*(.*)$/m.exec(front?.[1] ?? '')?.[1] ?? '',
    // A helper script of a skill is in the same folder as its text, here as in the plugin.
    body: text
      .slice(front?.[0].length ?? 0)
      .replaceAll('${CLAUDE_PLUGIN_ROOT}/skills/', `${dir}/`)
      .trim(),
  };
}

export function createGuideTools(): McpToolDef[] {
  return [
    {
      name: 'read_guide',
      description:
        'How-to guides for work on TurboTwin: DTDL models, twins and relationships, telemetry streams and live data, history queries, ' +
        'bulk import and export, 3D models, and an app or script on the SDKs (packages, docs, tokens). READ-ONLY, and it needs no login. ' +
        'Read the guide of a task before the first write of that task. With no topic it lists the topics.',
      inputSchema: z.object({ topic: z.string().optional().describe('A topic from the list. Omit it to get the list.') }),
      handler: async (args) => {
        const topic = typeof args.topic === 'string' ? args.topic.trim() : '';
        if (GUIDE_TOPICS.includes(topic)) return textResult(`${NOTE}\n\n${readGuide(topic).body}`);
        const topics = GUIDE_TOPICS.map((t) => ({ topic: t, description: readGuide(t).description }));
        return textResult(JSON.stringify(topic ? { error: `no guide '${topic}'`, topics } : { topics }, null, 2));
      },
    },
  ];
}

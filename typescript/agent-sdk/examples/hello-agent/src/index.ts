/**
 * Hello Agent Entry Point
 *
 * Uses AgentRunner to handle connections, multiplayer, health, and lifecycle.
 * Run with: npx tsx src/index.ts
 */

import '@turbotwin/sdk';
import { AgentRunner } from '@turbotwin/agent-sdk';
import { HelloAgent } from './hello-agent.js';

// Load config from turbotwin-agent.json (or fall back to env vars)
const runner = AgentRunner.fromConfigFile('./turbotwin-agent.json');

runner.register((connections, config) => new HelloAgent(connections, config));

runner.start().catch((err) => {
  console.error('[hello-agent] Fatal error:', err);
  process.exit(1);
});

// A real stdio MCP server with one tool, `echo`, built on this package's own
// @modelcontextprotocol/sdk. Spawned by mcp-stdio-smoke.test.ts.
import { McpServer } from '@modelcontextprotocol/sdk/server/mcp.js';
import { StdioServerTransport } from '@modelcontextprotocol/sdk/server/stdio.js';
import { z } from 'zod';

const server = new McpServer({ name: 'echo-fixture', version: '1.0.0' });
server.registerTool(
  'echo',
  { description: 'Returns its input text.', inputSchema: { text: z.string() } },
  async ({ text }) => ({ content: [{ type: 'text', text: `echo: ${text}` }] }),
);
await server.connect(new StdioServerTransport());

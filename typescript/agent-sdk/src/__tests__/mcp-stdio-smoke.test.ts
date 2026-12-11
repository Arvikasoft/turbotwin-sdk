import { describe, expect, it } from 'vite-plus/test';
import { fileURLToPath } from 'node:url';
import { createMcpTools } from '../tools/mcp-tools.js';

/**
 * End-to-end smoke over a REAL stdio MCP server (no adapter stubs): spawn the
 * fixture, load its tools through @langchain/mcp-adapters, and call one. The
 * other MCP tests stub the adapters, so a break between @modelcontextprotocol/sdk
 * and the adapters (the 1.22.0 pin existed because adapters 0.6 threw at import
 * against SDK >= 1.23) was invisible to CI. createMcpTools swallows such a break
 * into zero tools + a health error, so assert on health and on a real call.
 */
const fixture = fileURLToPath(new URL('./fixtures/echo-mcp-server.mjs', import.meta.url));

describe('createMcpTools over a real stdio server', () => {
  it('connects, loads the tool, and calls it', async () => {
    const handle = await createMcpTools({
      name: 'fixture',
      command: process.execPath,
      args: [fixture],
      healthCheckMs: 0,
    });
    try {
      expect(handle.health()).toMatchObject({ connected: true, toolCount: 1, lastError: null });
      expect(handle.health().pid).toEqual(expect.any(Number));

      const echo = handle.tools.find((t) => t.name.endsWith('echo'));
      expect(echo).toBeDefined();
      expect(JSON.stringify(await echo!.invoke({ text: 'hello' }))).toContain('echo: hello');
    } finally {
      await handle.close();
    }
    expect(handle.health().connected).toBe(false);
  }, 30_000);
});

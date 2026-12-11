#!/usr/bin/env node
/**
 * handshake.mjs <command> [args...]: start an MCP server over stdio and run
 * initialize + tools/list against it, the way Claude Code does. It fails when
 * the server dies before answering, a connection tool is missing, a guide of read_guide does not read or an
 * operator tool is listed (the customer bundle must not carry one), and prints `<server name> <version>: <n> tools`. `--version` exits before any
 * tool registers, so it cannot catch a server that crashes while registering
 * them (MCP SDK 1.31 threw on a plain JSON-schema inputSchema).
 *
 * Offline: the server runs in a throwaway HOME with no STDB_/TT_/WORKOS_ env,
 * so it has no login and dials nothing. test/stdio-handshake.test.mjs runs it
 * on the source; CI runs it on the plugin bundle before it ships.
 */
import { existsSync, mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { Client } from '@modelcontextprotocol/sdk/client/index.js';
import { StdioClientTransport } from '@modelcontextprotocol/sdk/client/stdio.js';

/** The zero-argument tools of src/tools/connection-tools.ts. */
export const CONNECTION_TOOLS = ['get_connection_status', 'find_my_viewers', 'list_my_orgs', 'get_project_config', 'list_projects'];

/** Tools that need a platform operator's rights: the source checkout lists them, the bundle never does. */
export const OPERATOR_TOOLS = ['list_available_orgs', 'query_logs'];

/** Resolves to the server's initialize info and tools/list; rejects with its stderr when it never answers. */
export async function handshake(command, args, cwd) {
  const home = mkdtempSync(join(tmpdir(), 'tt-handshake-'));
  const env = Object.fromEntries(Object.entries(process.env).filter(([k]) => !/^(STDB_|TT_|WORKOS_)/.test(k)));
  const transport = new StdioClientTransport({
    command,
    args,
    cwd,
    stderr: 'pipe',
    env: { ...env, HOME: home, USERPROFILE: home, CLAUDE_CONFIG_DIR: home },
  });
  let stderr = '';
  transport.stderr.on('data', (d) => {
    stderr += d;
  });
  const client = new Client({ name: 'tt-handshake', version: '1' });
  try {
    await client.connect(transport, { timeout: 30_000 });
    const { tools } = await client.listTools(undefined, { timeout: 30_000 });
    // With no login, the status names the login command. A bundle names its own login.js: the file must be there.
    const status = await client.callTool({ name: 'get_connection_status', arguments: {} }, undefined, { timeout: 30_000 });
    const statusText = status.content?.[0]?.text ?? '';
    const cli = /node "([^"]+)"/.exec(statusText)?.[1];
    if (cli && !existsSync(cli)) throw new Error(`the login hint names ${cli}, which does not exist`);
    // read_guide needs no login. Each topic it lists must read, from the plugin's folder (a checkout) or the bundle's own copy,
    // and a helper script that a guide names by its full path must be there.
    const guide = async (args) => (await client.callTool({ name: 'read_guide', arguments: args }, undefined, { timeout: 30_000 })).content?.[0]?.text ?? '';
    const { topics } = JSON.parse(await guide({}));
    for (const { topic, description } of topics) {
      const text = await guide({ topic });
      const gone = [...text.matchAll(/node "(\/[^"]+)"/g)].map((m) => m[1]).filter((f) => !existsSync(f));
      if (!description || text.length < 500 || text.includes('${CLAUDE_PLUGIN_ROOT}/skills/') || gone.length) {
        throw new Error(`read_guide ${topic}: no description, no text, a plugin path or a missing file (${gone.join(', ')})`);
      }
    }
    return { server: client.getServerVersion(), tools, statusText, instructions: client.getInstructions(), guides: topics.map((t) => t.topic) };
  } catch (e) {
    throw new Error(`${e.message}\n--- server stderr ---\n${stderr}`);
  } finally {
    await client.close();
    rmSync(home, { recursive: true, force: true });
  }
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
  const [command, ...args] = process.argv.slice(2);
  const { server, tools } = await handshake(command, args);
  const missing = CONNECTION_TOOLS.filter((n) => !tools.some((t) => t.name === n));
  if (missing.length) {
    console.error(`tools/list is missing: ${missing.join(', ')}`);
    process.exit(1);
  }
  const operator = tools.filter((t) => OPERATOR_TOOLS.includes(t.name)).map((t) => t.name);
  if (operator.length) {
    console.error(`tools/list has operator tools: ${operator.join(', ')}`);
    process.exit(1);
  }
  console.log(`${server.name} ${server.version}: ${tools.length} tools`);
}

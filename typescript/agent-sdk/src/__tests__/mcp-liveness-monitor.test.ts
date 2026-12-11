import { afterEach, beforeEach, describe, expect, it, vi } from 'vite-plus/test';
import { EventEmitter } from 'node:events';
import { pipeStderr, startMcpLivenessMonitor, type McpLivenessState } from '../tools/mcp-tools.js';

/**
 * Regression: `McpToolHandle.health().connected` was a STARTUP SNAPSHOT — set
 * true once after the initial getTools() and false only by close(). A data-MCP
 * subprocess that died after the adapters' single silent restart attempt was
 * never detected: consumers (system prompts, tool lists) kept advertising a
 * dead tool forever, and the silent restart wiped server-side conversation
 * state with no TS-side signal. The liveness monitor pings per interval and
 * tracks PID changes so both become visible.
 */

function freshState(): McpLivenessState {
  return { connected: true, pid: 100, lastError: null, restarts: 0 };
}

describe('startMcpLivenessMonitor', () => {
  beforeEach(() => vi.useFakeTimers());
  afterEach(() => vi.useRealTimers());

  it('flips connected=false with lastError when the ping fails (dead subprocess becomes visible)', async () => {
    const state = freshState();
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      ping: async () => {
        throw new Error('Connection closed');
      },
      getPid: async () => null,
      state,
    });

    await vi.advanceTimersByTimeAsync(1000);
    expect(state.connected).toBe(false);
    expect(state.lastError).toMatch(/Connection closed/);
    mon.stop();
  });

  it('recovers connected=true when a later ping succeeds (adapter restart)', async () => {
    const state = freshState();
    let alive = false;
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      ping: async () => {
        if (!alive) throw new Error('down');
      },
      getPid: async () => 100,
      state,
    });

    await vi.advanceTimersByTimeAsync(1000);
    expect(state.connected).toBe(false);
    alive = true;
    await vi.advanceTimersByTimeAsync(1000);
    expect(state.connected).toBe(true);
    mon.stop();
  });

  it('counts a PID change as a restart (server-side state was wiped)', async () => {
    const state = freshState();
    let pid = 100;
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      ping: async () => {},
      getPid: async () => pid,
      state,
    });

    await vi.advanceTimersByTimeAsync(1000);
    expect(state.restarts).toBe(0);
    pid = 222; // adapters' silent restart spawned a new subprocess
    await vi.advanceTimersByTimeAsync(1000);
    expect(state.restarts).toBe(1);
    expect(state.pid).toBe(222);
    mon.stop();
  });

  it('re-attaches the stderr pump on a PID change (the new child has a new stream)', async () => {
    const state = freshState();
    let pid = 100;
    let reattached = 0;
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      ping: async () => {},
      getPid: async () => pid,
      onRestart: () => {
        reattached++;
      },
      state,
    });

    await vi.advanceTimersByTimeAsync(1000);
    expect(reattached).toBe(0);
    pid = 222;
    await vi.advanceTimersByTimeAsync(1000);
    expect(reattached).toBe(1);
    mon.stop();
  });

  it('a null pid probe does not clobber the known pid or count a restart', async () => {
    const state = freshState();
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      ping: async () => {},
      getPid: async () => null, // internals shape changed — probe degraded
      state,
    });

    await vi.advanceTimersByTimeAsync(2000);
    expect(state.pid).toBe(100);
    expect(state.restarts).toBe(0);
    mon.stop();
  });

  it('a hanging ping does not stack concurrent probes (reentrancy guard)', async () => {
    const state = freshState();
    let pings = 0;
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      // Wedged subprocess: the ping never settles (the SDK default request
      // timeout is 60s — far longer than the tick interval).
      ping: () => {
        pings++;
        return new Promise(() => {});
      },
      getPid: async () => 100,
      state,
    });

    await vi.advanceTimersByTimeAsync(5000);
    expect(pings).toBe(1);
    mon.stop();
  });

  it('stop() halts ticking', async () => {
    const state = freshState();
    let pings = 0;
    const mon = startMcpLivenessMonitor({
      name: 'data',
      intervalMs: 1000,
      ping: async () => {
        pings++;
      },
      getPid: async () => 100,
      state,
    });

    await vi.advanceTimersByTimeAsync(2000);
    mon.stop();
    await vi.advanceTimersByTimeAsync(5000);
    expect(pings).toBe(2);
  });
});

/**
 * Regression: the stdio child was spawned with the MCP SDK's default
 * `stderr: 'inherit'`, handing it our raw fd 2. Log capture is a monkey-patch of
 * `process.stderr.write`, which an inherited fd bypasses — so MCP server output
 * never reached the log pane. Now spawned with `stderr: 'pipe'` and re-emitted
 * through the patched writer.
 */
describe('pipeStderr', () => {
  const fakeClient = (stderr: unknown) => ({ getClient: async () => ({ transport: { stderr } }) }) as never;

  it('forwards child stderr through process.stderr.write (the patched path)', async () => {
    const stderr = new EventEmitter();
    const written: string[] = [];
    const spy = vi.spyOn(process.stderr, 'write').mockImplementation((c: unknown) => {
      written.push(String(c));
      return true;
    });

    await pipeStderr(fakeClient(stderr), 'data');
    stderr.emit('data', 'boom\n');

    expect(written).toEqual(['[mcp:data] boom\n']);
    spy.mockRestore();
  });

  it('re-attaching does not double-forward', async () => {
    const stderr = new EventEmitter();
    const written: string[] = [];
    const spy = vi.spyOn(process.stderr, 'write').mockImplementation((c: unknown) => {
      written.push(String(c));
      return true;
    });

    const client = fakeClient(stderr);
    await pipeStderr(client, 'data');
    await pipeStderr(client, 'data'); // e.g. after a silent restart probe
    stderr.emit('data', 'once\n');

    expect(written).toHaveLength(1);
    spy.mockRestore();
  });

  it('degrades silently when the transport exposes no stderr (adapter internals changed)', async () => {
    await expect(pipeStderr(fakeClient(undefined), 'data')).resolves.toBeUndefined();
  });
});

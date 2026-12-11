/**
 * Unit tests for the MCP liveness monitor.
 *
 * Regression context: the probe used to ping unconditionally. An MCP server
 * handles requests serially, so a ping issued during a long tool call (Genie
 * regularly exceeds 10s) queued behind it and timed out; the MCP SDK answers
 * its own timeout by sending `notifications/cancelled`, which tore down the
 * FastMCP stdio session mid-call and killed the subprocess — losing the Genie
 * conversation that had already started successfully. The agent then told the
 * user the data connection was down.
 */
import { describe, it, expect, vi } from 'vite-plus/test';
import { DynamicStructuredTool } from '@langchain/core/tools';
import { z } from 'zod';
import { startMcpLivenessMonitor, withInFlightTracking, type McpLivenessState } from './mcp-tools.js';

function freshState(): McpLivenessState {
  return { connected: true, pid: 1, lastError: null, restarts: 0 };
}

/** Drive one interval tick and let its async body settle. */
async function tick(ms: number): Promise<void> {
  await vi.advanceTimersByTimeAsync(ms);
}

describe('startMcpLivenessMonitor', () => {
  it('does NOT ping while a tool call is in flight', async () => {
    vi.useFakeTimers();
    try {
      const ping = vi.fn(async () => {});
      const state = freshState();
      let busy = true;

      const monitor = startMcpLivenessMonitor({
        name: 'test',
        intervalMs: 1000,
        ping,
        getPid: async () => 1,
        state,
        isBusy: () => busy,
      });

      await tick(3000);
      expect(ping).not.toHaveBeenCalled();

      // Call finishes — probing resumes.
      busy = false;
      await tick(1000);
      expect(ping).toHaveBeenCalledTimes(1);

      monitor.stop();
    } finally {
      vi.useRealTimers();
    }
  });

  it('a busy skip does not mark the server disconnected', async () => {
    vi.useFakeTimers();
    try {
      const state = freshState();
      const monitor = startMcpLivenessMonitor({
        name: 'test',
        intervalMs: 1000,
        ping: vi.fn(async () => {}),
        getPid: async () => 1,
        state,
        isBusy: () => true,
      });

      await tick(5000);
      // An in-flight call is itself proof of life.
      expect(state.connected).toBe(true);
      expect(state.lastError).toBeNull();

      monitor.stop();
    } finally {
      vi.useRealTimers();
    }
  });

  it('still pings — and still reports failure — when idle', async () => {
    vi.useFakeTimers();
    try {
      const state = freshState();
      const ping = vi.fn(async () => {
        throw new Error('Request timed out');
      });

      const monitor = startMcpLivenessMonitor({
        name: 'test',
        intervalMs: 1000,
        ping,
        getPid: async () => 1,
        state,
        isBusy: () => false,
      });

      await tick(1000);
      expect(ping).toHaveBeenCalledTimes(1);
      expect(state.connected).toBe(false);
      expect(state.lastError).toBe('Request timed out');

      monitor.stop();
    } finally {
      vi.useRealTimers();
    }
  });
});

describe('withInFlightTracking', () => {
  function probe(impl: (args: Record<string, unknown>) => Promise<unknown>) {
    // Mirrors how @langchain/mcp-adapters builds its tools — these properties
    // are load-bearing and an instrumentation layer must not drop them.
    return new DynamicStructuredTool({
      name: 'probe',
      description: 'test tool',
      schema: z.object({}),
      responseFormat: 'content_and_artifact',
      metadata: { annotations: { readOnlyHint: true } },
      func: impl,
    });
  }

  it('counts a call for its whole duration', async () => {
    let inFlight = 0;
    const seen: number[] = [];

    const tool = withInFlightTracking(
      probe(async () => {
        seen.push(inFlight); // observed from inside the call
        return ['ok', null];
      }),
      {
        onStart: () => {
          inFlight += 1;
        },
        onEnd: () => {
          inFlight -= 1;
        },
      },
    );

    expect(inFlight).toBe(0);
    await tool.invoke({});
    expect(seen).toEqual([1]);
    expect(inFlight).toBe(0);
  });

  it('decrements when the tool throws, so a failure cannot silence the probe forever', async () => {
    let inFlight = 0;
    const tool = withInFlightTracking(
      probe(async () => {
        throw new Error('boom');
      }),
      {
        onStart: () => {
          inFlight += 1;
        },
        onEnd: () => {
          inFlight -= 1;
        },
      },
    );

    await expect(tool.invoke({})).rejects.toThrow('boom');
    expect(inFlight).toBe(0);
  });

  it('preserves adapter-configured properties', async () => {
    // Regression: an earlier implementation re-wrapped the tool in a bare
    // DynamicStructuredTool, silently dropping responseFormat (artifacts then
    // collapse into message content), metadata.annotations and defaultConfig.
    const original = probe(async () => ['ok', null]);
    const tool = withInFlightTracking(original, { onStart: () => {}, onEnd: () => {} });

    expect(tool).toBe(original); // instrumented in place, not replaced
    expect((tool as unknown as { responseFormat?: string }).responseFormat).toBe('content_and_artifact');
    expect(tool.metadata).toEqual({ annotations: { readOnlyHint: true } });
    expect(tool.name).toBe('probe');
    expect(tool.description).toBe('test tool');
  });

  it('forwards RunnableConfig into the underlying tool', async () => {
    // The adapter's own func threads `config` through to _callTool; losing it
    // would break callbacks, tracing and abort signals. Assert the config
    // reaches the INNER func — checking the outer tool's own callbacks would
    // pass even when nothing is forwarded.
    let innerTags: string[] | undefined;
    const inner = new DynamicStructuredTool({
      name: 'probe',
      description: 'test tool',
      schema: z.object({}),
      responseFormat: 'content_and_artifact',
      func: async (_args, _runManager, config) => {
        innerTags = (config as { tags?: string[] } | undefined)?.tags;
        return ['ok', null];
      },
    });

    const tool = withInFlightTracking(inner, { onStart: () => {}, onEnd: () => {} });
    await tool.invoke({}, { tags: ['trace-me'] });

    expect(innerTags).toContain('trace-me');
  });
});

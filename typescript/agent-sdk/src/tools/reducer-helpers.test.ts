/**
 * Unit tests for the caller-scoping route decision: which reducer calls run with the
 * asking user's rights instead of the agent's own, so a user cannot borrow
 * the agent's rights.
 */
import { describe, it, expect } from 'vite-plus/test';
import { routeReducer, DEFAULT_CALLER_SCOPED_MODULES } from './reducer-helpers.js';

const base = {
  hasResolver: true,
  agentPrivileged: new Set<string>(),
  callerScopedModules: DEFAULT_CALLER_SCOPED_MODULES,
};

describe('routeReducer', () => {
  it('routes core/telemetry writes to the caller when a resolver is set', () => {
    expect(routeReducer({ ...base, module: 'core', reducerName: 'AddTwin' })).toBe('caller');
    expect(routeReducer({ ...base, module: 'telemetry', reducerName: 'CreateNewStream' })).toBe('caller');
  });

  it('keeps mp/memory/unknown-module reducers on the agent', () => {
    expect(routeReducer({ ...base, module: 'multiplayer', reducerName: 'AgentNavigateToTwin' })).toBe('agent');
    expect(routeReducer({ ...base, module: 'memory', reducerName: 'FormFactualMemory' })).toBe('agent');
    expect(routeReducer({ ...base, module: undefined, reducerName: 'Unknown' })).toBe('agent');
  });

  it('honors the onboarding carve-out (agent-privileged allowlist, case-insensitive)', () => {
    const opts = { ...base, agentPrivileged: new Set(['provisionprojectresources']) };
    // Even though it is a core write, the carve-out forces it to run as the agent.
    expect(routeReducer({ ...opts, module: 'core', reducerName: 'ProvisionProjectResources' })).toBe('agent');
  });

  it('is backward-compatible: no resolver → always agent', () => {
    expect(routeReducer({ ...base, hasResolver: false, module: 'core', reducerName: 'AddTwin' })).toBe('agent');
  });
});

import { describe, it, expect } from 'vite-plus/test';
import { DEFAULT_BLOCKED_REDUCERS, AGENT_BLOCKED_BULK_REDUCERS } from '@turbotwin/sdk';
import {
  PendingActionStore,
  CONFIRM_REQUIRED_REDUCERS,
  CONFIRM_DECISION_RE,
  CONFIRM_PROMPT_RE,
  blockedWithConfirmCarveOut,
} from './confirm-actions.js';

const stub = () => ({
  description: 'DeleteTwin({"twinId":"t1"})',
  sessionId: 1n,
  requesterHex: 'abc123',
  execute: async () => '{"success":true}',
});

describe('PendingActionStore', () => {
  it('take is one-shot', () => {
    const store = new PendingActionStore();
    const { token } = store.add(stub());
    expect(store.take(token)?.description).toContain('DeleteTwin');
    expect(store.take(token)).toBeNull();
  });

  it('expired actions are not returned', () => {
    const store = new PendingActionStore(-1); // already expired
    const { token } = store.add(stub());
    expect(store.take(token)).toBeNull();
  });

  it('unknown token returns null', () => {
    expect(new PendingActionStore().take('nope')).toBeNull();
  });
});

describe('blockedWithConfirmCarveOut', () => {
  it('removes exactly the confirm-required reducers, case-insensitively', () => {
    const blocked = new Set(['DeleteTwin', 'ClearAllData', 'deletetwinproperty']);
    const out = blockedWithConfirmCarveOut(blocked);
    expect(out.has('DeleteTwin')).toBe(false);
    expect(out.has('deletetwinproperty')).toBe(false);
    expect(out.has('ClearAllData')).toBe(true); // bulk stays blocked
  });

  it("keeps every bulk writer blocked in Turbot's union (EDIT-HISTORY-UNDO 2e)", () => {
    const out = blockedWithConfirmCarveOut(new Set([...DEFAULT_BLOCKED_REDUCERS, ...AGENT_BLOCKED_BULK_REDUCERS]));
    for (const name of AGENT_BLOCKED_BULK_REDUCERS) expect(out.has(name), name).toBe(true);
  });

  it('bulk/clear ops are not in the confirm set', () => {
    for (const bulk of ['ClearAllData', 'DeleteModelCascade', 'DeleteAllRelationshipsForTwin']) {
      expect(CONFIRM_REQUIRED_REDUCERS.has(bulk)).toBe(false);
    }
  });
});

describe('confirm chat markers', () => {
  it('prompt marker round-trips token + description', () => {
    const m = CONFIRM_PROMPT_RE.exec('[[confirm:ab-12]] Delete twin Pump-01');
    expect(m?.[1]).toBe('ab-12');
    expect(m?.[2]).toBe('Delete twin Pump-01');
  });

  it('decision marker parses confirmed and cancelled, rejects prose', () => {
    expect(CONFIRM_DECISION_RE.exec('[[confirmed:ab-12]]')?.[1]).toBe('confirmed');
    expect(CONFIRM_DECISION_RE.exec('[[cancelled:ab-12]]')?.[1]).toBe('cancelled');
    expect(CONFIRM_DECISION_RE.test('please run [[confirmed:ab-12]] now')).toBe(false);
  });
});

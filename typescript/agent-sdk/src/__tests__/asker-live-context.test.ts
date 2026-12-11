import { describe, test, expect } from 'vite-plus/test';
import { formatAskerLiveContext } from '../base-agent.js';

/**
 * Regression: the block used to bail whenever `currentRoute` was empty. A route is a WEB
 * concept — the Unreal client writes none — so a consumer's agent got NO live context at
 * all, including the focused twin it was supposed to resolve "this truck" against.
 */
describe('formatAskerLiveContext', () => {
  test('Unreal shape (focused twin, NO route) still yields context', () => {
    const out = formatAskerLiveContext({ focusedTwinId: 'ACME-OPS-TRK-777-06' });
    expect(out).not.toBeNull();
    expect(out).toContain('ACME-OPS-TRK-777-06');
  });

  test('webclient shape (route) still names the numeric project id', () => {
    const out = formatAskerLiveContext({ currentRoute: '/project/25384/graph', currentTab: 'graph' });
    expect(out).toContain('NUMERIC id 25384');
    expect(out).toContain('graph');
  });

  test('selected twins become an explicit scope clause', () => {
    const out = formatAskerLiveContext({
      focusedTwinId: 'T1',
      focusedTwinDtmi: 'dtmi:mz:Truck;1',
      selectedTwinIdsJson: '["T1","T2"]',
    });
    expect(out).toContain('selected twin(s): T1, T2');
    expect(out).toContain('dtmi:mz:Truck;1');
  });

  test('a malformed selected_twin_ids_json never throws', () => {
    for (const bad of ['not json', '{"a":1}', '[1,2]', '', null, undefined]) {
      const out = formatAskerLiveContext({ focusedTwinId: 'T1', selectedTwinIdsJson: bad as never });
      expect(out).toContain('T1');
      expect(out).not.toContain('selected twin(s)');
    }
  });

  test('a project name, when known, is stated next to the numeric id; without one the text is unchanged', () => {
    const focus = { currentRoute: '/project/1/twins' };
    expect(formatAskerLiveContext(focus, 'iss-demo')).toContain('Their current project is "iss-demo" (NUMERIC id 1).');
    expect(formatAskerLiveContext(focus, null)).toBe(formatAskerLiveContext(focus));
    expect(formatAskerLiveContext(focus)).toContain('the one with NUMERIC id 1.');
    expect(formatAskerLiveContext({ currentRoute: '/org' }, 'iss-demo')).not.toContain('iss-demo');
  });

  test('nothing useful → null (no empty block in the prompt)', () => {
    expect(formatAskerLiveContext({})).toBeNull();
    expect(formatAskerLiveContext(null)).toBeNull();
    expect(formatAskerLiveContext({ currentTab: 'graph' })).toBeNull();
  });
});

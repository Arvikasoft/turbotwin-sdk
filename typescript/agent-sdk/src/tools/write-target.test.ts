import { describe, expect, it } from 'vite-plus/test';
import { AIMessage, HumanMessage, ToolMessage, type BaseMessage } from '@langchain/core/messages';
import { writeTargetRefusal, writeTargets } from './write-target.js';

const setOn = (twinId: string) => ({
  name: 'update_twin_property',
  args: { twinId, propertyName: 'purpose', propertyValue: 'infill' },
});
const reducer = (reducerName: string, params: unknown) => ({ name: 'call_reducer', args: { reducerName, params } });
const toolRound = (id: string, name: string, args: Record<string, unknown>, result: string): BaseMessage[] => [
  new AIMessage({ content: '', tool_calls: [{ id, name, args }] }),
  new ToolMessage({ tool_call_id: id, name, content: result }),
];
/** A search result in the shape search_twins returns. */
const hits = (...twins: Array<[string, string]>) =>
  JSON.stringify({
    twins: twins.map(([twinId, displayName]) => ({ twinId, displayName, dtmi: 'dtmi:x:Hole;1' })),
    matched: twins.length,
  });

describe('writeTargets', () => {
  it.each([
    [setOn('a'), ['a']],
    [reducer('DeleteTwin', { twin_id: 'a' }), ['a']],
    [reducer('core:UpdateTwinPropertiesFromJson', { twinId: 'a', json: '{}' }), ['a']],
    [reducer('UpdateTwinStaticLocation', '{"twin_id":"a","latitude":1}'), ['a']],
    [reducer('AddRelationship', { source_twin_id: 'a', target_twin_id: 'b', name: 'feeds' }), ['a', 'b']],
    [reducer('RetargetRelationship', { new_target_twin_id: 'a' }), ['a']],
    [reducer('DeleteTwins', { twin_ids: ['a', 'b'] }), ['a', 'b']],
    // Starts like a create, changes an existing twin.
    [reducer('AddTwinGeometryBinding', { twinId: 'a', asset_id: 'x' }), ['a']],
    [reducer('core:add_twin_geometry_binding', { twin_id: 'a', asset_id: 'x' }), ['a']],
  ])('%j targets %j', (call, targets) => {
    expect(writeTargets(call)).toEqual(targets);
  });

  it.each([
    [reducer('AddTwin', { twinId: 'new-1', dtmi: 'dtmi:x:Hole;1' })],
    [reducer('core:add_twin_with_metadata', { twin_id: 'new-1' })],
    [reducer('AddTwinComplete', { twin_id: 'new-1' })],
    [reducer('AddTwins', { twin_ids: ['new-1'] })],
    [reducer('AddTwinsComplete', { twin_ids: ['new-1'] })],
    [reducer('AddTwinsFromJson', { twin_ids: ['new-1'] })],
    [reducer('add_twins_with_metadata', { twin_ids: ['new-1'] })],
    [reducer('CreateAlertRule', { name: 'r' })],
    [reducer('DeleteTwin', 'not json')],
    [{ name: 'get_twin_info', args: { twinId: 'a' } }],
  ])('%j targets no existing twin', (call) => {
    expect(writeTargets(call)).toEqual([]);
  });
});

describe('writeTargetRefusal', () => {
  it('refuses a twin the model picked from a list: "the hole" in a project of many', () => {
    const thread = [
      new HumanMessage('Set the purpose to infill on the hole'),
      ...toolRound('c1', 'search_twins', { query: 'the hole' }, 'No twins matching "the hole" ...'),
      ...toolRound('c2', 'search_twins', { query: 'DH', limit: 20 }, hits(['dh-2001', 'DH-2001'], ['dh-2002', 'DH-2002'])),
    ];
    const refusal = writeTargetRefusal(setOn('dh-2001'), thread, []);
    expect(refusal).toMatch(/^Not written: the user has not named or selected "dh-2001"/);
    expect(refusal).toMatch(/ask which one/);
  });

  it('refuses a pick the model narrated this turn, or searched for by the id it picked', () => {
    const thread = [
      new HumanMessage('Set the purpose to infill on the hole'),
      new AIMessage('I will use DH-2001.'),
      ...toolRound('c1', 'search_twins', { query: 'DH-2001' }, hits(['dh-2001', 'DH-2001'])),
    ];
    expect(writeTargetRefusal(setOn('dh-2001'), thread, [])).toMatch(/^Not written/);
  });

  it.each([
    ['the id', 'Set the purpose of dh-2001 to infill'],
    ['the id in other case', 'set DH-2001 to infill'],
    ['the id with spaces', 'set dh 2001 to infill'],
  ])('lets a write through when the person wrote %s', (_label, question) => {
    expect(writeTargetRefusal(setOn('dh-2001'), [new HumanMessage(question)], [])).toBeNull();
  });

  it('a name inside a longer id is not that id', () => {
    expect(writeTargetRefusal(setOn('pump-1'), [new HumanMessage('set pump-12 to on')], [])).toMatch(/^Not written/);
  });

  it.each([
    ['a longer id with a suffix', 'dh-1', 'set dh-1-a to infill'],
    ['a longer id with an underscore suffix', 'dh_1', 'set dh_1_a to infill'],
    ['a longer id with a prefix', 'dh-1', 'set old-dh-1 to infill'],
  ])('an id inside %s is not that id', (_label, twinId, question) => {
    expect(writeTargetRefusal(setOn(twinId), [new HumanMessage(question)], [])).toMatch(/^Not written/);
  });

  it('lets a write through by display name when a tool result gave it', () => {
    for (const result of [
      hits(['p-1', 'Main Feed Pump'], ['p-2', 'Booster Pump']),
      '{"twinId":"p-2","twinDisplayName":"Booster Pump","dtmi":"x","modelDisplayName":{"entries":[]}}',
      '{\n  "dtmi": "x",\n  "twinId": "p-2",\n  "displayName": "Booster Pump"\n}',
    ]) {
      const thread = [new HumanMessage('Delete the booster pump'), ...toolRound('c1', 'lookup', {}, result)];
      expect(writeTargetRefusal(reducer('DeleteTwin', { twin_id: 'p-2' }), thread, [])).toBeNull();
    }
  });

  it('asked which one, and the person answers: the earlier turn counts', () => {
    const thread = [
      new HumanMessage('Delete the pump'),
      ...toolRound('c1', 'search_twins', { query: 'pump' }, hits(['p-1', 'Main Feed Pump'], ['p-2', 'Booster Pump'])),
      new AIMessage('Main Feed Pump or Booster Pump?'),
      new HumanMessage('The booster.'),
    ];
    // The agent's reply named both, by display name, so "the booster" and "the first one" both work.
    expect(writeTargetRefusal(reducer('DeleteTwin', { twin_id: 'p-2' }), thread, [])).toBeNull();
    expect(writeTargetRefusal(reducer('DeleteTwin', { twin_id: 'p-1' }), thread, [])).toBeNull();
    expect(writeTargetRefusal(reducer('DeleteTwin', { twin_id: 'p-3' }), thread, [])).toMatch(/^Not written/);
  });

  it('a name from turns ago no longer counts', () => {
    const thread = [
      new HumanMessage('What is on dh-2001?'),
      new AIMessage('Assays.'),
      new HumanMessage('Thanks'),
      new AIMessage('Sure.'),
      new HumanMessage('And the weather?'),
      new AIMessage('No idea.'),
      new HumanMessage('Set the purpose on the hole'),
    ];
    expect(writeTargetRefusal(setOn('dh-2001'), thread, [])).toMatch(/^Not written/);
  });

  it('a search for the person’s own word with one hit resolves it; with two it does not', () => {
    const q = new HumanMessage('Rename the chiller');
    expect(
      writeTargetRefusal(
        setOn('cu-2'),
        [q, ...toolRound('c1', 'search_twins', { query: 'chiller' }, hits(['cu-2', 'Cooling Unit 2']))],
        [],
      ),
    ).toBeNull();
    const two = hits(['cu-1', 'Cooling Unit 1'], ['cu-2', 'Cooling Unit 2']);
    expect(
      writeTargetRefusal(setOn('cu-2'), [q, ...toolRound('c1', 'search_twins', { query: 'chiller' }, two)], []),
    ).toMatch(/^Not written/);
    // limit: 1 hides the others: `matched` still says two.
    const clipped = JSON.stringify({ twins: [{ twinId: 'cu-2', displayName: 'Cooling Unit 2' }], matched: 2 });
    expect(
      writeTargetRefusal(
        setOn('cu-2'),
        [q, ...toolRound('c1', 'search_twins', { query: 'chiller', limit: 1 }, clipped)],
        [],
      ),
    ).toMatch(/^Not written/);
  });

  it('a search for the value being written names no twin', () => {
    const q = new HumanMessage('Set the purpose to infill on the hole');
    const pad = hits(['infill-pad-1', 'Infill Pad 1']);
    expect(
      writeTargetRefusal(setOn('infill-pad-1'), [q, ...toolRound('c1', 'search_twins', { query: 'infill' }, pad)], []),
    ).toMatch(/^Not written/);
    // The same for the property's own name, and for a reducer's other params.
    const purpose = hits(['purpose-1', 'Purpose 1']);
    expect(
      writeTargetRefusal(setOn('purpose-1'), [q, ...toolRound('c1', 'search_twins', { query: 'purpose' }, purpose)], []),
    ).toMatch(/^Not written/);
    expect(
      writeTargetRefusal(
        reducer('UpdatePropertyString', { twin_id: 'infill-pad-1', name: 'purpose', value: 'infill' }),
        [q, ...toolRound('c1', 'search_twins', { query: 'infill' }, pad)],
        [],
      ),
    ).toMatch(/^Not written/);
  });

  it('a focused or selected twin needs no name', () => {
    expect(writeTargetRefusal(setOn('a'), [new HumanMessage('set this one to infill')], ['a'])).toBeNull();
  });

  it('a twin created in these turns needs no name', () => {
    const thread = [
      new HumanMessage('Add a truck'),
      ...toolRound('c1', 'call_reducer', { reducerName: 'AddTwin', params: { twinId: 'truck-9' } }, 'ok'),
    ];
    expect(writeTargetRefusal(setOn('truck-9'), thread, [])).toBeNull();
  });

  it('binding geometry neither unlocks the twin nor counts as creating it', () => {
    const bound = reducer('AddTwinGeometryBinding', { twin_id: 'dh-2001', asset_id: 'x' });
    const q = new HumanMessage('Set the purpose to infill on the hole');
    expect(writeTargetRefusal(bound, [q], [])).toMatch(/^Not written/);
    const thread = [q, ...toolRound('c1', bound.name, bound.args, 'ok')];
    expect(writeTargetRefusal(setOn('dh-2001'), thread, [])).toMatch(/^Not written/);
  });

  it('asks for every unnamed target of one call, and ignores what is not a twin write', () => {
    const q = new HumanMessage('connect pump-1 to the valve');
    expect(
      writeTargetRefusal(reducer('AddRelationship', { source_twin_id: 'pump-1', target_twin_id: 'v-9' }), [q], []),
    ).toMatch(/selected "v-9",/);
    expect(writeTargetRefusal(reducer('AddTwin', { twinId: 'x' }), [q], [])).toBeNull();
    expect(writeTargetRefusal({ name: 'memory', args: {} }, [q], [])).toBeNull();
  });
});

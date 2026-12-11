import { expect, mock } from 'claude-code/testing'

import { BAND, fakeServer, ME, test } from './fake'

test("the band shows the user's own focus, and every button moves only the user's camera", async ($, on) => {
  const clock = mock.clock(on)
  const calls = fakeServer(on, ME)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...BAND })
    expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: /their-twin/ })).toBeUndefined()
    expect(await ui.find({ type: 'Text', text: /\+1 selected/ })).toBeDefined()

    await ui.press({ key: 'fly' })
    expect(calls.at(-1)).toEqual({ tool: 'fly_to_twin', args: { twinId: 'pump-12', targetPresenceId: ME } })
    await ui.press({ key: 'highlight' })
    expect(calls.at(-1)).toEqual({ tool: 'cinematic_highlight', args: { twinIds: ['pump-12', 'pump-14'], targetPresenceId: ME } })
    await ui.press({ key: 'stop' })
    expect(calls.at(-1)).toEqual({ tool: 'stop_camera', args: { targetPresenceId: ME } })
    await ui.unmount()
  }
})

test('without a presence id of the user, no camera button shows', async ($, on) => {
  const clock = mock.clock(on)
  fakeServer(on, null)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  await $.tool.call({ tool: 'mcp__turbotwin__get_twin_info', tool_use_id: 't0', twinId: 'valve-3' } as never)

  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect((await ui.findAll({ type: 'Button' })).filter(b => b.key !== 'target:change')).toHaveLength(0)
})

// The kit sends a plugin's $.session.append straight to its bottom, past every
// hook, so the focus note is checked live, not here.
test('a prompt resets the turn twins, and twins the model named become fly-to buttons', async ($, on) => {
  const clock = mock.clock(on)
  const calls = fakeServer(on, ME)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  // The band shows the focus once the first refresh finished.
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()

  await $.tool.call({ tool: 'mcp__turbotwin__get_twin_info', tool_use_id: 't0', twinId: 'old-twin' } as never)
  expect(await ui.find({ key: 'twin:old-twin' })).toBeDefined()
  await $.prompt.submit({ text: 'why is this one hot?', wait: false, origin: { kind: 'composer' } })
  expect(await ui.find({ key: 'twin:old-twin' })).toBeUndefined()

  await $.tool.call({ tool: 'mcp__turbotwin__get_twin_info', tool_use_id: 't1', twinId: 'valve-3' } as never)
  await $.tool.call({ tool: 'Bash', tool_use_id: 't2', command: 'echo', twinId: 'not-a-twin' } as never)

  await ui.press({ key: 'twin:valve-3' })
  expect(calls.at(-1)).toEqual({ tool: 'fly_to_twin', args: { twinId: 'valve-3', targetPresenceId: ME } })
  expect(await ui.find({ key: 'twin:not-a-twin' })).toBeUndefined()
})

test("a model camera call without a target moves only the user's camera", async ($, on) => {
  const clock = mock.clock(on)
  const seen = fakeServer(on, ME).toolCalls
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()

  await $.tool.call({ tool: 'mcp__turbotwin__orbit_twin', tool_use_id: 'c1', twinId: 'pump-12' } as never)
  expect(seen.at(-1)?.targetPresenceId).toBe(ME)
  // An explicit target is a deliberate choice and passes as given.
  await $.tool.call({ tool: 'mcp__turbotwin__stop_camera', tool_use_id: 'c2', targetPresenceId: '77' } as never)
  expect(seen.at(-1)?.targetPresenceId).toBe('77')
})

test("in -p (no tick runs), a model camera call reads the user's presence then and moves only their camera", async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME)
  await $.session.start({ cwd: '/tmp', surface: null, isInteractive: false })
  await clock.settle()
  expect(fake).toHaveLength(0)
  const r = await $.tool.call({ tool: 'mcp__plugin_turbotwin_turbotwin__fly_to_twin', tool_use_id: 'c1', twinId: 'pump-3' } as never)
  expect(JSON.stringify(r)).not.toContain('deny')
  expect(fake.toolCalls.at(-1)?.targetPresenceId).toBe(ME)
  expect(fake.map(c => c.tool)).toEqual(['get_connection_status'])
})

test('without allow rules the tick reads nothing and the status line says so; a camera call says why it is refused', async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME)
  // The default, acceptEdits and plan modes: a call without a rule would open a dialog every 5 s.
  fake.permission.decision = 'ask'
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.advance(20000)
  await clock.settle()
  expect(fake).toHaveLength(0)
  expect(fake.statuses.at(-1)).toBe('TT paused · /tt-ui-setup')
  const r = await $.tool.call({ tool: 'mcp__turbotwin__orbit_twin', tool_use_id: 'c1', twinId: 'pump-12' } as never)
  expect(JSON.stringify(r)).toContain('could not read')
  expect(fake.toolCalls).toHaveLength(0)

  // Rules added (or a switch to a mode that allows): the next tick reads again.
  fake.permission.decision = 'allow'
  await clock.advance(5000)
  await clock.settle()
  expect(fake.statuses.at(-1)).toMatch(/^TT dev\.example\.cloud/)
})

test('without an own viewer, a model camera call is refused', async ($, on) => {
  const clock = mock.clock(on)
  fakeServer(on, null)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const r = await $.tool.call({ tool: 'mcp__turbotwin__fly_to_twin', tool_use_id: 'c3', twinId: 'pump-12' } as never)
  expect(JSON.stringify(r)).toContain('moves every participant')
  const viaReducer = await $.tool.call({
    tool: 'mcp__turbotwin__call_reducer',
    tool_use_id: 'c4',
    reducerName: 'cmd_fly_to_location',
    params: { sessionId: '1', lat: 1, lon: 2 },
  } as never)
  expect(JSON.stringify(viaReducer)).toContain('moves every participant')
})

test("a model call_reducer of a cmd_* reducer without a target moves only the user's camera", async ($, on) => {
  // get_reducer_info finds every reducer, so guards lets each call_reducer through.
  on('tool.call', { tool: /get_reducer_info$/ }, (_$, e) => {
    const text = JSON.stringify({ name: String((e as unknown as Record<string, unknown>).name), module: 'multiplayer', parameters: [] })
    return { result: text, text }
  })
  const clock = mock.clock(on)
  const seen = fakeServer(on, ME).toolCalls
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
  const reducer = async (id: string, reducerName: string, params: unknown) => {
    await $.tool.call({ tool: 'mcp__turbotwin__get_reducer_info', tool_use_id: `i${id}`, name: reducerName.replace(/^\w+:/, '') } as never)
    await $.tool.call({ tool: 'mcp__turbotwin__call_reducer', tool_use_id: id, reducerName, params } as never)
    return seen.at(-1)?.params
  }

  // No MCP tool covers transparency: the model's way there is call_reducer.
  expect(await reducer('r1', 'cmd_set_transparency', { sessionId: '1', twinIds: ['pump-12'], opacity: 0.3 })).toEqual({
    sessionId: '1',
    twinIds: ['pump-12'],
    opacity: 0.3,
    targetPresenceId: ME,
  })
  expect(await reducer('r2', 'multiplayer:CmdFlyToTwin', '{"sessionId":"1","twinId":"pump-12","targetPresenceId":null}')).toEqual({
    sessionId: '1',
    twinId: 'pump-12',
    targetPresenceId: ME,
  })
  // An explicit target, in either spelling, passes as given; other reducers are untouched.
  expect(await reducer('r3', 'cmd_stop_camera', { sessionId: '1', target_presence_id: '77' })).toEqual({ sessionId: '1', target_presence_id: '77' })
  expect(await reducer('r4', 'add_twin', { twinId: 'pump-1' })).toEqual({ twinId: 'pump-1' })
})

test('the status line names the server and the modules (the band row names the target), and each MCP action toasts once', async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
  await clock.advance(5000)
  await clock.settle()
  await ui.find({ type: 'Text', text: /pump-12/ })
  expect(fake.statuses.at(-1)).toBe('TT dev.example.cloud · 2/2 modules')
  expect(fake.toasts.filter(t => t === 'Plugin auto-update is off.')).toHaveLength(1)
})

test('while the login is broken a tick calls only get_connection_status, and an outage is no change of target', async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME)
  const healthy = fake.replies.get_connection_status as Record<string, unknown>
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()

  // Every other tool passes the MCP's gate, which re-syncs (WorkOS, platform HTTP) per call.
  fake.replies.get_connection_status = { ...healthy, auth: 'TurboTwin needs a login' }
  const before = fake.length
  await clock.advance(5000)
  await clock.settle()
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeUndefined()
  expect(fake.slice(before).map(c => c.tool)).toEqual(['get_connection_status'])
  expect(fake.statuses.at(-1)).toBe('TT dev.example.cloud · 2/2 modules · auth: TurboTwin needs a login')

  // Back, but get_project_config answers an error: still no change of target.
  fake.replies.get_connection_status = healthy
  fake.replies.get_project_config = undefined
  await clock.advance(5000)
  await clock.settle()
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
  fake.replies.get_project_config = { orgName: 'acme', projectName: 'plant' }
  await clock.advance(5000)
  await clock.settle()
  await ui.find({ type: 'Text', text: /pump-12/ })
  expect(fake.toasts.filter(t => t.includes('target changed'))).toHaveLength(0)
  // A real move still toasts.
  fake.replies.get_project_config = { orgName: 'acme', projectName: 'mill' }
  await clock.advance(5000)
  await clock.settle()
  await ui.find({ type: 'Text', text: /pump-12/ })
  expect(fake.toasts.filter(t => t.includes('target changed'))).toEqual(['TurboTwin target changed: acme/plant → acme/mill'])
})

test('server text with control characters draws cleaned: the band is never refused', async ($, on) => {
  const clock = mock.clock(on)
  fakeServer(on, ME, { query_table: { rows: [{ presenceId: ME, focusedTwinId: 'pump\u001b[2J', selectedTwinIdsJson: '[]' }] } })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  await $.tool.call({ tool: 'mcp__turbotwin__get_twin_info', tool_use_id: 't0', twinId: 'evil\u001b[31m' } as never)
  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...BAND })
    expect(await ui.find({ type: 'Text', text: 'pump [2J' })).toBeDefined()
    expect(await ui.find({ key: 'fly' })).toBeDefined()
    expect(await ui.find({ type: 'Button', text: 'evil [31m' })).toBeDefined()
    await ui.unmount()
  }
})

for (const isAttached of [true, false]) {
  test(`a session the desktop app starts (not interactive) ${isAttached ? 'runs the mod once a surface attaches' : 'polls nothing while none is attached'}`, async ($, on) => {
    const clock = mock.clock(on)
    const calls = fakeServer(on, ME)
    on('session.attach', (_$, e) => ({ clientId: e.clientId }))
    await $.session.start({ cwd: '/tmp', surface: null, isInteractive: false })
    if (isAttached) await $.session.attach({ surface: 'desktop', clientId: 'desktop:default' })
    await clock.settle()
    if (!isAttached) {
      await clock.advance(20000)
      await clock.settle()
      expect(calls).toHaveLength(0)
      return
    }
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'desktop', ...BAND })
    expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
    await $.tool.call({ tool: 'mcp__turbotwin__orbit_twin', tool_use_id: 'c1', twinId: 'pump-12' } as never)
    expect(calls.toolCalls.at(-1)?.targetPresenceId).toBe(ME)
  })
}

test('an MCP without the presenceId field shows no camera button', async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()

  // An older MCP: the same status without the field.
  const { presenceId: _, ...older } = fake.replies.get_connection_status as Record<string, unknown>
  fake.replies.get_connection_status = older
  await clock.advance(5000)
  await clock.settle()
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeUndefined()
  expect((await ui.findAll({ type: 'Button' })).filter(b => b.key !== 'target:change')).toHaveLength(0)
})

test('one tick reads my_player_focuses once, although the viewer and the target row both use it', async ($, on) => {
  const clock = mock.clock(on)
  const calls = fakeServer(on, ME)
  const focusReads = () => calls.filter(c => c.tool === 'query_table' && c.args.tableName === 'my_player_focuses').length
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
  const before = focusReads()
  await clock.advance(5000)
  await clock.settle()
  await ui.find({ type: 'Text', text: /pump-12/ })
  expect(focusReads() - before).toBe(1)
})

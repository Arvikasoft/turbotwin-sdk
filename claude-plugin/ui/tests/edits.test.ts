import type { On } from 'claude-code'
import { expect, mock } from 'claude-code/testing'

import { BAND, fakeServer, ME, test } from './fake'

const PANE = {
  component: 'Pane',
  requestId: 'tt-edits',
  props: { title: 'TurboTwin edits', isFocused: false, bodyColumns: 80, placement: 'inline', scroll: { offset: 0, bodyRows: 10 }, view: {} },
} as const

const STATUS = { auth: 'ok', presenceId: ME, modules: { core: { isConnected: true, database: 'acme-plant-core' }, multiplayer: { isConnected: true } } }
// query_table serializes both Identity columns (edit_journal.actor, presence_state.userIdentity) alike.
const MINE = '1234567890'
const row = (editId: string, summary: string, undoneBy?: string, actor = MINE) => ({ editId, actor, targetKind: 'twin', targetIds: ['pump-12'], summary, undoneBy })

/**
 * The journal and the presences as the MCP's local cache answers query_table. Registered before fakeServer, so it answers first.
 * `note`: a text block the MCP puts before the answer (a table still loading), when set.
 */
function editTables(on: On, note?: { text?: string }) {
  const tables: Record<string, unknown[]> = {
    edit_journal: [row('7', 'Moved pump-7 before the session')],
    presence_state: [
      { presenceId: '5000', userIdentity: '999' },
      { presenceId: ME, userIdentity: MINE },
    ],
  }
  on('mcp.call', { tool: 'query_table', args: { tableName: /^(edit_journal|presence_state)$/ } }, (_$, e) => ({
    value: {
      content: [...(note?.text ? [{ type: 'text', text: note.text }] : []), { type: 'text', text: JSON.stringify({ rows: tables[e.args.tableName as string] }) }],
      isError: false,
    },
  }))
  return tables
}

test("the band counts only the user's edits of this session, and the pane undoes one with the person's consent", async ($, on) => {
  const clock = mock.clock(on)
  const tables = editTables(on)
  const fake = fakeServer(on, ME, { get_connection_status: STATUS })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  const band = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await band.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
  expect(await band.find({ type: 'Text', text: /this session/ })).toBeUndefined()

  // After the start: #9 was undone by #10, and #11 is a teammate's (an import, their webclient).
  tables.edit_journal = [
    row('11', "Changed property 'p' on twin 'theirs'", undefined, '999'),
    row('10', 'Undo of #9: Moved pump-12'),
    row('9', 'Moved pump-12', '10'),
    row('8', "Changed property 'p' on twin 'x\u001b[2J'"),
    row('7', 'Moved pump-7 before the session'),
  ]
  await clock.advance(5000)
  await clock.settle()
  expect(await band.find({ type: 'Text', text: /3 edits this session/ })).toBeDefined()
  await band.unmount()

  for (const surface of ['terminal', 'desktop'] as const) {
    // A summary holding an ESC draws cleaned, never getting the whole pane refused.
    const pane = await $.ui.mount({ plugin: 'turbotwin', surface, ...PANE })
    const texts = (await pane.findAll({ type: 'Text' })).map(t => t.text)
    expect(texts.filter(t => /^#\d+/.test(t ?? ''))).toEqual(['#10 Undo of #9: Moved pump-12', '#9 Moved pump-12', "#8 Changed property 'p' on twin 'x [2J'"])
    expect(await pane.find({ key: 'edits:undo:11' })).toBeUndefined()
    expect(await pane.find({ key: 'edits:undo:9' })).toBeUndefined()
    expect(await pane.find({ key: 'edits:undo:7' })).toBeUndefined()

    await pane.press({ key: 'edits:undo:8' })
    expect(fake.toolCalls.at(-1)).toMatchObject({ tool: 'mcp__turbotwin__undo_edit', editId: '8', consent: expect.stringContaining('Undo') })
    expect(fake.toasts.length).toBeGreaterThan(0)
    await pane.unmount()
  }
})

test('/tt-edits opens the edits pane, and the band hides the count when a project has none', async ($, on) => {
  const clock = mock.clock(on)
  const opened: string[] = []
  on('ui.open', (_$, e) => {
    opened.push(e.id)
    return { value: { isPlaced: true } }
  })
  editTables(on).edit_journal = []
  fakeServer(on, ME, { get_connection_status: STATUS })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()

  const r = await $.command.run({
    command: 'tt-edits',
    args: '',
    origin: { kind: 'composer' },
    presentation: { isFullscreen: false, columns: 120 },
  })
  expect(opened).toEqual(['tt-edits'])
  expect(r.text).toBe('TurboTwin edits pane opened.')
  const pane = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...PANE })
  expect(await pane.find({ type: 'Text', text: /No TurboTwin edits/ })).toBeDefined()
  const band = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await band.find({ type: 'Text', text: /this session/ })).toBeUndefined()
})

test("with the plugin's own server connected, every read goes to it and Undo calls its tool name", async ($, on) => {
  const clock = mock.clock(on)
  const tables = editTables(on)
  // $.mcp.connect answers the /mcp spelling; registered before fakeServer, so it answers first.
  on('mcp.connect', { server: 'turbotwin' }, (_$, e) => ({ value: { isConnected: true, server: `plugin:turbotwin:${e.server}` } }) as const)
  const fake = fakeServer(on, ME, { get_connection_status: STATUS })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  tables.edit_journal = [row('8', 'Moved pump-12'), row('7', 'Moved pump-7 before the session')]
  const seen = fake.servers.length
  await clock.advance(5000)
  await clock.settle()
  expect(fake.servers.length).toBeGreaterThan(seen)
  expect(new Set(fake.servers.slice(seen))).toEqual(new Set(['plugin:turbotwin:turbotwin']))

  const pane = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...PANE })
  await pane.press({ key: 'edits:undo:8' })
  expect(fake.toolCalls.at(-1)).toMatchObject({ tool: 'mcp__plugin_turbotwin_turbotwin__undo_edit', editId: '8' })
})

test("a poll answer with the MCP's \"not loaded\" note block before it still parses", async ($, on) => {
  const clock = mock.clock(on)
  const note: { text?: string } = {}
  const tables = editTables(on, note)
  fakeServer(on, ME, { get_connection_status: STATUS })
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  // The MCP still loads edit_journal: it read the rows one-off and says so in a block of its own.
  note.text = 'Note: not loaded: core edit_journal (still loading). This answer may miss those rows; it does not mean there are none. Retry in a few seconds.'
  tables.edit_journal = [row('8', 'Moved pump-12'), row('7', 'Moved pump-7 before the session')]
  await clock.advance(5000)
  await clock.settle()
  const band = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await band.find({ type: 'Text', text: /1 edit this session/ })).toBeDefined()
})

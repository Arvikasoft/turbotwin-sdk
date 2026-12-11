import { expect } from 'claude-code/testing'

import { fakeServer, ME, test } from './fake'

// query_table's answer as the MCP sends it: 20 of 342 rows, one name long enough to be cut.
const ROWS = Array.from({ length: 20 }, (_, i) => ({
  twinId: `pump-${i}`,
  name: i === 0 ? `Feed pump with a very long display name ${'x'.repeat(80)}` : `Pump ${i}`,
  temperature: 40 + i,
}))
const ANSWER = JSON.stringify({ table: 'digital_twin', module: 'core', totalCount: 342, returnedCount: 20, fields: ['twinId', 'name', 'temperature'], rows: ROWS })
const VIEWPORT = { columns: 60, rows: 40 }
const result = (output: unknown, tool = 'mcp__turbotwin__query_table', isErrored = false) =>
  ({ component: 'ToolResult', props: { tool_use_id: 't1', tool, output, isErrored }, viewport: VIEWPORT }) as const

test("query_table's rows draw as a table of at most 15 rows that fits the width", async ($, on) => {
  fakeServer(on, ME)
  on('config.list', () => ({ value: [] }))

  for (const surface of ['terminal', 'desktop'] as const) {
    // The MCP's text blocks, with or without a note block before the answer, and a plain string draw the same.
    const note = { type: 'text', text: 'Note: not loaded: multiplayer my_player_focuses (still loading).' }
    for (const output of [[{ type: 'text', text: ANSWER }], [note, { type: 'text', text: ANSWER }], ANSWER]) {
      const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...result(output) })
      const code = await ui.find({ type: 'Code' })
      const lines = String(code?.props.source).split('\n')
      expect(lines[0]).toMatch(/^twinId\s+name\s+temperature$/)
      expect(lines).toHaveLength(2 + 15)
      expect(lines.at(-1)).toMatch(/^pump-14\s+Pump 14\s+54$/)
      expect(lines.every(l => l.length <= VIEWPORT.columns - 6)).toBe(true)
      expect(lines[2]).toContain('…')
      expect(await ui.find({ type: 'Text', text: '15 of 342 rows · digital_twin' })).toBeDefined()
      await ui.unmount()
    }
  }
})

test('errors, non-JSON, rowless answers, verbose and other tools keep the engine drawing', async ($, on) => {
  fakeServer(on, ME)
  let verbose = false
  on('config.list', () => ({
    value: verbose ? [{ key: 'verbose', label: 'Verbose output', kind: 'boolean', value: true, provider: { plugin: 'engine', tier: 'core' }, isLocked: false }] : [],
  }))

  for (const surface of ['terminal', 'desktop'] as const) {
    const cases = [
      result(ANSWER, 'mcp__turbotwin__query_table', true),
      result('Table "nope" not found'),
      result(JSON.stringify({ error: 'Table "nope" not found', availableTables: [] })),
      result(ANSWER, 'mcp__turbotwin__list_tables'),
    ]
    for (const c of cases) {
      const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...c })
      expect(await ui.find({ type: 'Code' })).toBeUndefined()
      await ui.unmount()
    }
    // The installed plugin's spelling draws; with verbose on, the full result shows instead.
    const plugin = await $.ui.mount({ plugin: 'turbotwin', surface, ...result(ANSWER, 'mcp__plugin_turbotwin_turbotwin__query_table') })
    expect(await plugin.find({ type: 'Code' })).toBeDefined()
    await plugin.unmount()
    verbose = true
    const full = await $.ui.mount({ plugin: 'turbotwin', surface, ...result(ANSWER) })
    expect(await full.find({ type: 'Code' })).toBeUndefined()
    await full.unmount()
    verbose = false
  }
})

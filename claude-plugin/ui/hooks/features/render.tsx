import type { EngineInterface, On, RenderElement } from 'claude-code'

import { oneLine } from '../lib/mcp'

// render: query_table's rows as a compact table under its transcript row. Drawing only:
// the model reads the tool's own result, untouched.

const QUERY_TABLE = /^mcp__(plugin_turbotwin_)?turbotwin__query_table$/
const MAX_ROWS = 15
const GAP = '  '

/** An MCP result's text blocks: a string is one. */
function resultBlocks(output: unknown): string[] {
  if (typeof output === 'string') return [output]
  if (Array.isArray(output)) return output.map(b => (typeof b?.text === 'string' ? b.text : ''))
  return []
}

/** The answer's JSON: the whole text, else its last block (the MCP puts a "not loaded" note in a block before it). */
function resultJson(output: unknown): unknown {
  const blocks = resultBlocks(output)
  for (const t of [blocks.join(''), blocks.at(-1)]) {
    try {
      return JSON.parse(t ?? '')
    } catch {
      /* the next */
    }
  }
  throw new Error('not JSON')
}

// Server text is untrusted: one line per cell, no control characters (an ESC would reach the terminal).
const cell = (v: unknown) => oneLine(v == null ? '' : typeof v === 'object' ? JSON.stringify(v) : v)

/** Column widths that fit `room`: the widest column gives up a cell at a time, down to 3. */
function fit(natural: number[], room: number): number[] {
  const w = natural.map(n => Math.min(n, room))
  while (w.reduce((a, b) => a + b, 0) > room) {
    const i = w.indexOf(Math.max(...w))
    // Too many columns even at 3 cells each: Claude Code's truncate-end cuts the rest at the edge.
    if ((w[i] ?? 0) <= 3) break
    w[i] = (w[i] ?? 0) - 1
  }
  return w
}

// ToolResult carries no isExpanded (ctrl+o): the verbose setting is the one "draw it all" signal it has.
// Read per drawing, which the engine caches per props, so a toggle shows on new rows only.
async function isVerbose($: EngineInterface): Promise<boolean> {
  const rows = await $.config.list().catch(() => [])
  return rows.some(r => r.key === 'verbose' && r.value === true)
}

export function renderHooks(on: On) {
  on('ui.render', { component: 'ToolResult', props: { tool: QUERY_TABLE } }, async ($, e, next) => {
    if (e.props.isErrored || (await isVerbose($))) return next(e)
    let data: any
    try {
      data = resultJson(e.props.output)
    } catch {
      return next(e)
    }
    // An { error } answer (unknown table) has no rows: the engine draws its text.
    if (!Array.isArray(data?.rows)) return next(e)

    const rows = (data.rows as any[]).slice(0, MAX_ROWS)
    const fields: string[] = Array.isArray(data.fields) ? data.fields : Object.keys(rows[0] ?? {})
    const grid = [fields.map(cell), ...rows.map(r => fields.map(f => cell(r?.[f])))]
    const gaps = GAP.length * Math.max(fields.length - 1, 0)
    // Width is UTF-16 length, so wide glyphs (CJK, emoji) overrun; Claude Code's truncate-end keeps the edge.
    // The 6 cells are the tool row's indent; a narrow screen still gets 3 cells a column.
    const room = Math.max(Math.min(e.viewport?.columns ?? 80, 400) - 6 - gaps, 3 * fields.length)
    const widths = fit(
      fields.map((_, c) => Math.max(...grid.map(line => (line[c] ?? '').length))),
      room,
    )
    const pad = (s: string, w: number) => (s.length > w ? `${s.slice(0, w - 1)}…` : s.padEnd(w))
    const lines = grid.map(line => line.map((s, c) => pad(s, widths[c] ?? 0)).join(GAP).trimEnd())
    lines.splice(1, 0, '─'.repeat(widths.reduce((a, b) => a + b, 0) + gaps))

    const total = typeof data.totalCount === 'number' ? data.totalCount : data.rows.length
    const table = typeof data.table === 'string' ? ` · ${cell(data.table)}` : ''
    const { Box, Code, Text } = $.ui.resolve(e)
    return (
      <Box flexDirection="column">
        {rows.length > 0 ? <Code source={lines.join('\n')} wrap="truncate-end" /> : null}
        <Text dimColor>{`${rows.length} of ${total} rows${table}`}</Text>
      </Box>
    ) as RenderElement
  })
}

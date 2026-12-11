import { atom, read, update } from 'claude-code'
import type { EngineInterface, On, RenderElement } from 'claude-code'

import type { SessionEdit } from '../../types'
import { json, mcp, oneLine, write } from '../lib/mcp'
import type { McpCall } from '../lib/mcp'
import { onRefresh } from '../lib/refresh'
import type { Snapshot } from '../lib/refresh'

// edits: the user's project edits made since this session started, newest first; /tt-edits
// opens a pane with an Undo button per edit, and the band counts them.

const PANE = 'tt-edits'
// Reads the newest 100 journal rows (any actor) per tick; past 100 edits in one session the count stops at "100+".
const LIMIT = 100
const sessionEdits = atom({ plugin: 'turbotwin', key: 'sessionEdits' } as const, [])
// Per core database (one per project): the newest edit id when this session first read its
// journal. Edits above it are this session's, so a project switch starts its own list. In
// $.state, not a module variable: a hot reload would set a new mark and lose the session's edits.
const editsSince = atom({ plugin: 'turbotwin', key: 'editsSince' } as const, {})

// '' matches no list, so the first tick after a load rewrites the state.
let editsKey = ''
// The user's identity, from their presence: the MCP shares it, so it is the `actor` of their
// edits (the server refuses an Undo of anyone else's). Without a presence, no edit shows.
let own: { presenceId: string; identity: string } | undefined

async function ownIdentity(call: McpCall, presenceId: unknown): Promise<string | undefined> {
  if (typeof presenceId !== 'string' || presenceId === '') return undefined
  if (own?.presenceId !== presenceId) {
    // By the primary key: the MCP reads that one row one-off, with no count, once per new presence id.
    const rows = (json(
      await mcp(call, 'query_table', { tableName: 'presence_state', filterField: 'presenceId', filterValue: presenceId, fields: ['presenceId', 'userIdentity'], limit: 1 }),
    )?.rows ?? []) as any[]
    const row = rows.find(r => String(r.presenceId) === presenceId)
    if (!row) return undefined
    own = { presenceId, identity: String(row.userIdentity) }
  }
  return own.identity
}

async function refresh($: EngineInterface, { status: s, live, call }: Snapshot) {
  const core = s?.modules?.core
  // Seeded only from real rows: query_table answers edit_journal from its applied subscription (the MCP starts it on
  // the first poll) or a one-off read, never from an empty cache, which would set the mark at 0 and show the whole journal.
  if (!live || !core?.database || !core.isConnected || core.subscriptionError) return
  // query_table, not list_edits: it reads the polled table from the cache, and it carries undoneBy and the target ids.
  const rows = json(
    await mcp(call, 'query_table', {
      tableName: 'edit_journal',
      sortBy: 'editId',
      sortOrder: 'desc',
      limit: LIMIT,
      fields: ['editId', 'actor', 'targetKind', 'targetIds', 'summary', 'undoneBy'],
    }),
  )?.rows as any[] | undefined
  if (!Array.isArray(rows)) return
  const db: string = core.database
  let mark = (await read($, editsSince))[db]
  if (mark === undefined) {
    const seeded = String(rows[0]?.editId ?? 0)
    mark = seeded
    await update($, editsSince, old => ({ ...old, [db]: seeded }))
  }
  // Both are Identity columns, serialized alike by query_table.
  const identity = await ownIdentity(call, s.presenceId)
  const list: SessionEdit[] = rows
    .filter(r => BigInt(r.editId) > BigInt(mark) && identity !== undefined && String(r.actor) === identity)
    .map(r => ({
      id: String(r.editId),
      twinId: r.targetKind === 'twin' ? (r.targetIds?.[0] ?? null) : null,
      summary: String(r.summary ?? ''),
      isUndone: r.undoneBy != null,
    }))
  const key = JSON.stringify(list)
  if (key !== editsKey) {
    editsKey = key
    await update($, sessionEdits, () => list)
  }
}

export function editsHooks(on: On) {
  on('session.start', { isInteractive: [true, false] }, async ($, e, next) => {
    onRefresh(snap => refresh($, snap))
    await $.command.register({ name: PANE, description: "Show this session's TurboTwin edits, each with an Undo button" })
    return next(e)
  })

  // The text is the row the model reads too: no server text in it.
  on('command.run', { command: PANE }, async $ => {
    await $.ui.open({ id: PANE, title: 'TurboTwin edits' })
    return { text: 'TurboTwin edits pane opened.' }
  })

  on('ui.render', { component: 'AbovePrompt' }, async ($, e, next) => {
    if (e.props.hasSurvey) return next(e)
    const n = (await read($, sessionEdits)).length
    if (n === 0) return next(e)
    const { Box, Text, Button } = $.ui.resolve(e)
    return (
      <Box flexDirection="column">
        <Box columnGap={1}>
          <Text dimColor>
            {n >= LIMIT ? `${LIMIT}+` : n} edit{n === 1 ? '' : 's'} this session
          </Text>
          <Button key="edits:open" hotkey="u" dimColor label="Show" onPress={() => void $.ui.open({ id: PANE, title: 'TurboTwin edits' })} />
        </Box>
        {await next(e)}
      </Box>
    ) as RenderElement
  })

  on('ui.render', { component: 'Pane', requestId: PANE }, async ($, e) => {
    const { Box, Text, Button } = $.ui.resolve(e)
    const list = (await read($, sessionEdits)).slice(0, 10)
    // An Undo is a write the person asked for by the press (write() carries their consent).
    // Summaries are server text: shown, never sent to the model.
    const undo = (id: string) => async () => {
      const r = await write(i => $.tool.call(i as never), 'Undo', 'undo_edit', { editId: id })
      $.ui.toast(r.text.slice(0, 160))
    }
    return (
      <Box flexDirection="column">
        {list.length === 0 ? <Text dimColor>No TurboTwin edits in this session yet.</Text> : null}
        {list.map(x => (
          <Box key={`edits:${x.id}`} columnGap={1}>
            {x.isUndone ? <Text dimColor>undone</Text> : <Button key={`edits:undo:${x.id}`} label="Undo" onPress={undo(x.id)} />}
            <Text dimColor={x.isUndone} wrap="truncate-end">
              #{x.id} {oneLine(x.summary)}
            </Text>
          </Box>
        ))}
      </Box>
    ) as RenderElement
  })
}

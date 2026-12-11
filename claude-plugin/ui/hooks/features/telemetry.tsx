import { atom, read, update } from 'claude-code'
import type { EngineInterface, On, RenderElement } from 'claude-code'

import { json, mcp } from '../lib/mcp'
import { onRefresh } from '../lib/refresh'
import type { Snapshot } from '../lib/refresh'

// telemetry: /tt-watch <stream name> follows a stream's latest value in the "Telemetry" pane,
// one row per stream with a sparkline; /tt-unwatch <name> stops it, and the pane closes when none is left.

const PANE = 'tt-watch'
const MAX_SAMPLES = 60
const NAME_W = 24
const VALUE_W = 10
const SPARK_FG = 0x4fc1ff
const DEFAULT_COLOR = 0x01000000

// Keyed by stream NAME: a stream_id is a per-table auto_inc, so one id names a stream in several tables.
const watched = atom({ plugin: 'turbotwin', key: 'watched' } as const, [])
const samples = atom({ plugin: 'turbotwin', key: 'samples' } as const, {})

function tt($: EngineInterface, tool: string, args: Record<string, unknown> = {}) {
  return mcp((s, t, a) => $.mcp.call(s, t, a), tool, args)
}

/** A reading as a number: numbers, booleans and numeric text (a u64 arrives as text); NaN for anything else. */
const num = (v: unknown) => (typeof v === 'number' || typeof v === 'boolean' || (typeof v === 'string' && v.trim() !== '') ? Number(v) : NaN)

/** One tick: the latest value of each watched stream. get_recent_telemetry loads the value tables on its first call and then reads the MCP's local cache. */
async function refresh($: EngineInterface, { live, call }: Snapshot) {
  const names = await read($, watched)
  // A pane the person closed by hand pauses the watch; /tt-watch opens it again.
  if (!live || names.length === 0 || !(await $.ui.panes()).some(p => p.id === PANE)) return
  const latest = await Promise.all(
    names.map(async name => {
      // streamName is a substring filter, sorted newest first: a name inside more than 100 fresher
      // stream names misses that tick.
      const readings = (json(await mcp(call, 'get_recent_telemetry', { streamName: name, limit: 100 }))?.readings ?? []) as any[]
      return num(readings.find(r => r.streamName === name)?.value)
    }),
  )
  // The whole record is rebuilt from the polled names, so an unwatched stream's samples drop out.
  await update($, samples, old =>
    Object.fromEntries(
      names.map((name, i) => {
        const v = latest[i] ?? NaN
        const had = old?.[name] ?? []
        return [name, Number.isFinite(v) ? [...had, v].slice(-MAX_SAMPLES) : had]
      }),
    ),
  )
}

/** One Raster row of block glyphs U+2581-2588, scaled from the samples' min to max. */
function sparkCodes(s: number[]): number[] {
  const lo = Math.min(...s)
  const hi = Math.max(...s)
  return s.map(v => 0x2581 + (hi === lo ? 3 : Math.round(((v - lo) / (hi - lo)) * 7)))
}

function sparkCells(codes: number[]): string {
  const words = new Uint32Array(codes.flatMap(c => [c, SPARK_FG, DEFAULT_COLOR]))
  return btoa(String.fromCharCode(...new Uint8Array(words.buffer)))
}

export function telemetryHooks(on: On) {
  on('session.start', { isInteractive: [true, false] }, async ($, e, next) => {
    onRefresh(snap => refresh($, snap))
    await $.command.register({ name: 'tt-watch', description: 'Watch a TurboTwin telemetry stream in the Telemetry pane', argumentHint: '<stream name>' })
    await $.command.register({ name: 'tt-unwatch', description: 'Stop watching a TurboTwin telemetry stream (all without a name)', argumentHint: '[stream name]' })
    return next(e)
  })

  on('command.run', { command: 'tt-watch' }, async ($, e) => {
    const name = e.args.trim()
    if (!name) return { text: 'Usage: /tt-watch <stream name>' }
    const streams = (json(await tt($, 'list_telemetry_streams', { query: name, limit: 20 }))?.streams ?? []) as any[]
    const found = streams.find(s => s.streamName === name)
    // Stream names are server text: shown in a toast, never handed to the model.
    if (!found) {
      const near = streams.slice(0, 3).map(s => String(s.streamName))
      $.ui.toast(`TurboTwin: no telemetry stream named "${name}"${near.length > 0 ? `. Close: ${near.join(', ')}` : ''}`)
      return {}
    }
    if (!Number.isFinite(num(found.value))) {
      $.ui.toast(`TurboTwin: "${name}" is a ${String(found.type)} stream; /tt-watch draws numbers only`)
      return {}
    }
    const names = await update($, watched, old => (old?.includes(name) ? old : [...(old ?? []), name]))
    await $.ui.open({ id: PANE, title: 'Telemetry' })
    return { text: `Watching ${names.join(', ')} in the Telemetry pane.` }
  })

  on('command.run', { command: 'tt-unwatch' }, async ($, e) => {
    const name = e.args.trim()
    const names = await update($, watched, old => (name ? (old ?? []).filter(n => n !== name) : []))
    if (names.length > 0) return { text: `Watching ${names.join(', ')}.` }
    await $.ui.close({ id: PANE })
    return { text: 'Watching no telemetry stream.' }
  })

  on('ui.render', { component: 'Pane', requestId: PANE }, async ($, e) => {
    const { Box, Text } = $.ui.resolve(e)
    // Raster is the terminal's alone; elsewhere the same glyphs draw as text.
    const Raster = e.surface === 'terminal' ? $.ui.resolve(e).Raster : undefined
    const names = await read($, watched)
    const all = await read($, samples)
    if (names.length === 0) return (<Text dimColor>No stream watched: /tt-watch &lt;stream name&gt;</Text>) as RenderElement
    const sparkW = Math.max(1, Math.min(512, e.props.bodyColumns - NAME_W - VALUE_W - 2))

    return (
      <Box flexDirection="column">
        {names.map(name => {
          const s = (all[name] ?? []).slice(-sparkW)
          const codes = s.length > 0 ? sparkCodes(s) : []
          return (
            <Box key={`telemetry:${name}`} columnGap={1}>
              <Box width={NAME_W}>
                <Text wrap="truncate-end">{name}</Text>
              </Box>
              <Box width={VALUE_W} justifyContent="flex-end">
                {s.length > 0 ? <Text bold>{String(Number(s.at(-1)!.toPrecision(6)))}</Text> : <Text dimColor>…</Text>}
              </Box>
              {codes.length === 0 ? null : Raster ? (
                <Raster key={`telemetry:spark:${name}`} columns={codes.length} rows={1} cells={sparkCells(codes)} />
              ) : (
                <Text>{String.fromCharCode(...codes)}</Text>
              )}
            </Box>
          )
        })}
      </Box>
    ) as RenderElement
  })
}

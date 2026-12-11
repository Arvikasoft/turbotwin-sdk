import { atom, read, update } from 'claude-code'
import type { On } from 'claude-code'

import { namedParams, normReducer as norm } from '../lib/mcp'

// guards: the model's call_reducer needs a get_reducer_info for that reducer first, and
// the discover-then-write chain (plus query_table) stays out of ToolSearch deferral.

// Keyed by name alone, as call_reducer names a reducer: a name in two modules passes once either module's info was read.
const seen = atom({ plugin: 'turbotwin', key: 'reducerInfoSeen' } as const, [])

export function guardsHooks(on: On) {
  on('tool.call', { tool: /^mcp__(plugin_turbotwin_)?turbotwin__(call_reducer|get_reducer_info)$/ }, async ($, e, next) => {
    const a = e as unknown as Record<string, unknown>
    if (String(e.tool).endsWith('__get_reducer_info')) {
      const done = await next(e)
      // A reducer the registry does not know answers plain text ("not found"), not JSON.
      let info: any
      try {
        info = done.deny === undefined && !done.isError ? JSON.parse(done.text ?? '') : undefined
      } catch {
        // Not found: nothing learned.
      }
      if (typeof info?.name === 'string') await update($, seen, old => [...new Set([...(old ?? []), norm(info.name)])])
      return done
    }

    // Only the model's own calls; a plugin's $.tool.call goes as its press asked.
    if (next.origin.plugin !== 'engine') return next(e)
    const name = String(a.reducerName ?? '')
    if (!(await read($, seen)).includes(norm(name))) {
      return {
        deny: `TurboTwin: no get_reducer_info for "${name}" ran in this session. Call search_reducers, then get_reducer_info for the reducer, and pass its parameter names in call_reducer.`,
      }
    }
    if (!namedParams(a.params)) {
      return {
        deny: 'TurboTwin: call_reducer params must be an object of named parameters ({ params: { twinId: ... } }); positional arguments silently fail.',
      }
    }
    return next(e)
  })

  // Deferred, each tool waits behind ToolSearch; the server instructions mandate this chain, so it is always bound.
  on('tool.describe', { tool: /^mcp__(plugin_turbotwin_)?turbotwin__(search_reducers|get_reducer_info|call_reducer|query_table)$/ }, async ($, e, next) => ({
    ...(await next(e)),
    isDeferred: false,
  }))
}

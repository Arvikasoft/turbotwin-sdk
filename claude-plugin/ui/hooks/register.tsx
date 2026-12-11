import type { EngineInterface, Register } from 'claude-code'

import { gated, useServer } from './lib/mcp'
import { POLL_MS, refreshAll } from './lib/refresh'
import { alertsHooks } from './features/alerts'
import { editsHooks } from './features/edits'
import { guardsHooks } from './features/guards'
import { renderHooks } from './features/render'
import { statusHooks } from './features/status'
import { targetHooks } from './features/target'
import { telemetryHooks } from './features/telemetry'
import { viewerHooks } from './features/viewer'

// Wiring only. The engine follows `$` only into functions of the same file, so each feature
// registers its own (matched) hooks in features/<name> through one <name>Hooks(on). Their
// order here is the hook order: tool.call steps nest first-outermost (viewer's camera guard
// first), and each band hook stacks its rows above the later features' rows (target last: its
// TT row sits right above the prompt). Engine rules: a module gets ONE unmatched hook per event
// (a second one stops the whole module loading), so every other hook of that event needs a
// match; and `on` may be handed to an imported top-level function, as here, never to a method.
export const register: Register = on => {
  viewerHooks(on)
  statusHooks(on)
  guardsHooks(on)
  alertsHooks(on)
  editsHooks(on)
  telemetryHooks(on)
  renderHooks(on)
  targetHooks(on)

  // The one refresh loop. The mod's one session.start hook without a matcher (a second
  // would stop the module loading); the features' own match { isInteractive: [true, false] }
  // and, registered above this one, subscribe (onRefresh) before its first tick. It runs while
  // someone can see it: under the REPL, or once a surface attached to a session the desktop
  // app or an SDK host started (isInteractive false); never in a plain -p run.
  on('session.start', async ($, e, next) => {
    // The plugin's own server, by the name this session runs it under. Not awaited: start never waits on it.
    void $.mcp
      .connect('turbotwin')
      .then(c => {
        if (c.isConnected) useServer(c.server)
      })
      .catch(() => {})
    if (e.isInteractive || (await $.session.surfaces()).length > 0) startLoop($)
    return next(e)
  })
  on('session.attach', async ($, e, next) => {
    startLoop($)
    return next(e)
  })

}

// Per load: a hot reload drops the old environment's timer and starts this one afresh.
let isLooping = false

function startLoop($: EngineInterface) {
  if (isLooping) return
  isLooping = true
  let busy = false
  const tick = () => {
    if (busy) return
    busy = true
    // gated: only allow-listed reads, so a tick never opens a permission dialog.
    refreshAll(gated(i => $.tool.check(i), (s, t, a) => $.mcp.call(s, t, a)))
      .catch(() => {})
      .finally(() => {
        busy = false
      })
  }
  tick()
  $.clock.every(POLL_MS, tick)
}

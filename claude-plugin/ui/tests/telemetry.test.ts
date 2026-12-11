import type { On } from 'claude-code'
import { expect, mock } from 'claude-code/testing'
import type { Engine } from 'claude-code/testing'

import { fakeServer, ME, test } from './fake'

const STREAMS = {
  streams: [
    { streamName: 'pump-12-temp-max', type: 'Double', value: 90 },
    { streamName: 'pump-12-temp', type: 'Double', value: 41.5 },
    { streamName: 'flow-3', type: 'Long', value: '7' },
    { streamName: 'valve-3-state', type: 'String', value: 'open' },
  ],
}
// A fresher stream whose name holds the watched one's: the substring filter returns both.
const readings = (temp: number) => ({
  readings: [
    { streamName: 'pump-12-temp-max', value: 90 },
    { streamName: 'pump-12-temp', value: temp },
    { streamName: 'flow-3', value: '7' },
  ],
})
const pane = (bodyColumns: number) =>
  ({
    component: 'Pane',
    requestId: 'tt-watch',
    props: { title: 'Telemetry', isFocused: false, bodyColumns, placement: 'dock', scroll: { offset: 0, bodyRows: 10 }, view: {} },
  }) as const

/** The pane bottoms: what the plugin opened and closed, and the panes open now (`open`). */
function panes(on: On) {
  const opened: string[] = []
  const closed: string[] = []
  const open = new Set<string>()
  on('ui.open', (_$, e) => {
    opened.push(e.id)
    open.add(e.id)
    return { value: { isPlaced: true } }
  })
  on('ui.close', (_$, e) => {
    closed.push(e.id)
    open.delete(e.id)
    return { value: undefined }
  })
  on('ui.panes', () => ({ value: [...open].map(id => ({ id, title: id, isShown: true, isFocused: false, isPlaced: true })) }))
  return { opened, closed, open }
}

const run = ($: Engine, command: string, args: string) =>
  $.command.run({ command, args, origin: { kind: 'composer' }, presentation: { isFullscreen: true, columns: 160 } })

/** The glyphs of a Raster's cells: every third u32 is a code point. */
function glyphs(cells: string) {
  const words = new Uint32Array(Uint8Array.from(atob(cells), c => c.charCodeAt(0)).buffer)
  return String.fromCharCode(...words.filter((_, i) => i % 3 === 0))
}

test("/tt-watch opens the Telemetry pane, and each tick adds the stream's own latest value to its sparkline", async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME, { list_telemetry_streams: STREAMS, get_recent_telemetry: readings(40) })
  const { opened } = panes(on)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  // Nothing watched, nothing polled.
  expect(fake.some(c => c.tool === 'get_recent_telemetry')).toBe(false)

  expect((await run($, 'tt-watch', 'pump-12-temp')).text).toContain('pump-12-temp')
  expect(opened).toEqual(['tt-watch'])
  for (const temp of [40, 48, 44]) {
    fake.replies.get_recent_telemetry = readings(temp)
    await clock.advance(5000)
    await clock.settle()
  }
  expect(fake.at(-1)).toEqual({ tool: 'get_recent_telemetry', args: { streamName: 'pump-12-temp', limit: 100 } })

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...pane(80) })
    expect(await ui.find({ type: 'Text', text: 'pump-12-temp' })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: /^44$/ })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: /90/ })).toBeUndefined()
    // One Raster on the terminal; the same glyphs as text elsewhere.
    if (surface === 'terminal') {
      const spark = await ui.find({ key: 'telemetry:spark:pump-12-temp' })
      expect(spark?.type === 'Raster' && glyphs(String(spark.props.cells))).toBe('▁█▅')
    } else expect(await ui.find({ type: 'Text', text: '▁█▅' })).toBeDefined()
    await ui.unmount()
  }

  // A narrow pane draws only the newest samples that fit.
  const narrow = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...pane(38) })
  expect((await narrow.find({ type: 'Raster' }))?.props.columns).toBe(2)
})

test('an unknown or non-numeric stream is toasted and not watched; /tt-unwatch closes the pane once none is left', async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME, { list_telemetry_streams: STREAMS, get_recent_telemetry: readings(40) })
  const { opened, closed } = panes(on)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()

  await run($, 'tt-watch', 'pump-12')
  expect(fake.toasts.at(-1)).toMatch(/no telemetry stream named "pump-12"\. Close: pump-12-temp-max/)
  await run($, 'tt-watch', 'valve-3-state')
  expect(fake.toasts.at(-1)).toMatch(/String stream; \/tt-watch draws numbers only/)
  await clock.advance(5000)
  await clock.settle()
  expect(opened).toEqual([])
  expect(fake.some(c => c.tool === 'get_recent_telemetry')).toBe(false)

  await run($, 'tt-watch', 'pump-12-temp')
  await run($, 'tt-watch', 'flow-3')
  await run($, 'tt-unwatch', 'pump-12-temp')
  expect(closed).toEqual([])
  await clock.advance(5000)
  await clock.settle()
  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...pane(80) })
    expect(await ui.find({ type: 'Text', text: 'flow-3' })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: /^7$/ })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: 'pump-12-temp' })).toBeUndefined()
    await ui.unmount()
  }

  await run($, 'tt-unwatch', 'flow-3')
  expect(closed).toEqual(['tt-watch'])
  const polls = fake.length
  await clock.advance(5000)
  await clock.settle()
  expect(fake.slice(polls).some(c => c.tool === 'get_recent_telemetry')).toBe(false)
})

test('closing the Telemetry pane by hand pauses the watch, and /tt-watch opens it again', async ($, on) => {
  const clock = mock.clock(on)
  const fake = fakeServer(on, ME, { list_telemetry_streams: STREAMS, get_recent_telemetry: readings(40) })
  const { open } = panes(on)
  await $.session.start({ cwd: '/tmp', surface: 'terminal', isInteractive: true })
  await clock.settle()
  await run($, 'tt-watch', 'pump-12-temp')

  // The test kit cannot raise the person's close: the surface just stops listing the pane.
  open.delete('tt-watch')
  const polls = fake.length
  await clock.advance(5000)
  await clock.settle()
  expect(fake.slice(polls).some(c => c.tool === 'get_recent_telemetry')).toBe(false)

  await run($, 'tt-watch', 'pump-12-temp')
  await clock.advance(5000)
  await clock.settle()
  expect(fake.at(-1)?.tool).toBe('get_recent_telemetry')
})

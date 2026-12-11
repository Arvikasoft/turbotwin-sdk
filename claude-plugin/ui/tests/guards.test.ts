import { expect } from 'claude-code/testing'

import { fakeServer, test } from './fake'

test('the model calls a reducer only after get_reducer_info found it, and only with named params', async ($, on) => {
  // get_reducer_info as the MCP answers it: the reducer as JSON, or plain text when it does not exist.
  on('tool.call', { tool: /get_reducer_info$/ }, (_$, e) => {
    const name = String((e as unknown as Record<string, unknown>).name)
    const text = /^add_?twin$/i.test(name)
      ? JSON.stringify({ name: 'AddTwin', module: 'core', parameters: [] })
      : `Reducer "${name}" not found. Use search_reducers to find available reducers.`
    return { result: text, text }
  })
  const seen = fakeServer(on, null).toolCalls
  const reducer = (id: string, reducerName: string, params: unknown) =>
    $.tool.call({ tool: 'mcp__turbotwin__call_reducer', tool_use_id: id, reducerName, params } as never)

  expect(JSON.stringify(await reducer('r1', 'AddTwin', { twinId: 'pump-1' }))).toContain('search_reducers, then get_reducer_info')
  await $.tool.call({ tool: 'mcp__turbotwin__get_reducer_info', tool_use_id: 'i1', name: 'AddTwinz' } as never)
  expect(JSON.stringify(await reducer('r2', 'AddTwinz', { twinId: 'pump-1' }))).toContain('no get_reducer_info')
  expect(seen).toHaveLength(0)

  // The installed plugin's spelling counts too, and every name the registry matches passes.
  await $.tool.call({ tool: 'mcp__plugin_turbotwin_turbotwin__get_reducer_info', tool_use_id: 'i2', name: 'add_twin' } as never)
  for (const [i, name] of ['AddTwin', 'add_twin', 'addTwin', 'core:add_twin'].entries()) {
    await reducer(`ok${i}`, name, { twinId: 'pump-1' })
    expect(seen.at(-1)).toMatchObject({ reducerName: name, params: { twinId: 'pump-1' } })
  }
  await reducer('ok-json', 'AddTwin', '{"twinId":"pump-1"}')
  expect(seen.at(-1)?.params).toBe('{"twinId":"pump-1"}')

  // Positional args silently fail on the server: refused here.
  for (const params of [['pump-1'], '["pump-1"]', 'pump-1', undefined]) {
    expect(JSON.stringify(await reducer('pos', 'AddTwin', params))).toContain('named parameters')
  }
  expect(seen).toHaveLength(5)
})

test('the discover-then-write chain and query_table stay out of ToolSearch, under both server spellings', async ($, on) => {
  on('tool.describe', (_$, e) => ({ description: e.description, isDeferred: e.isDeferred }))
  const describe = (tool: string) =>
    $.tool.describe({ tool, description: 'd', isDeferred: true, provider: { plugin: 'mcp:turbotwin', tier: 'user' } })

  for (const server of ['turbotwin', 'plugin_turbotwin_turbotwin']) {
    for (const name of ['search_reducers', 'get_reducer_info', 'call_reducer', 'query_table']) {
      expect(await describe(`mcp__${server}__${name}`)).toEqual({ description: 'd', isDeferred: false })
    }
    expect((await describe(`mcp__${server}__list_twins`)).isDeferred).toBe(true)
  }
})

import type { On } from 'claude-code'
import type { Mounted as MountedOf } from 'claude-code/testing'
import { expect, mock } from 'claude-code/testing'

import { BAND, errorReply, fakeServer, ME, NOT_LISTED, test } from './fake'

const PANE = {
  plugin: 'turbotwin',
  component: 'Pane',
  requestId: 'tt-where',
  props: { title: 'TurboTwin target', isFocused: true, bodyColumns: 56, placement: 'dock', scroll: { offset: 0, bodyRows: 20 }, view: {} },
} as const
const RUN = { args: '', origin: { kind: 'composer' }, presentation: { isFullscreen: true, columns: 160 } } as const
const TREE = 'target:tree'
// The surfaces that draw the tree: a Client is the terminal's and the desktop's.
type Mounted = MountedOf<'terminal' | 'desktop', 'Pane'>
/** The tree's rows as drawn, top to bottom: each an engine Button (or a note's Text). */
async function rows(ui: Mounted): Promise<Array<{ text: string; key: string | undefined; type: string; dim: boolean }>> {
  return (await ui.findAll({ in: TREE }))
    .filter(t => (t.type === 'Button' || t.type === 'Text') && /^[› ][▸▾ ]/.test(t.text))
    .map(t => ({ text: t.text, key: t.key, type: t.type, dim: t.props.dimColor === true }))
}
/** The first row whose text matches. */
async function rowOf(ui: Mounted, text: RegExp) {
  const row = (await rows(ui)).find(r => text.test(r.text))
  if (!row?.key) throw new Error(`no tree row matches ${text}: ${JSON.stringify((await rows(ui)).map(r => r.text))}`)
  return row
}
// A click is the engine's press on that row's Button: the engine hit-tests it, as it does every Button.
const click = async (ui: Mounted, text: RegExp) => ui.press({ key: (await rowOf(ui, text)).key! })
const key = (ui: Mounted, k: string) => ui.key({ key: k, in: TREE })
const START = { cwd: '/repo', surface: 'terminal', isInteractive: true } as const

// The login script's --status lines: no token, the session's profile marked '*'.
const STATUS_OUT = [
  '* house  instance=house.example.com  user=a@example.com  org=acme  token=10 min  refresh=yes  client=c1  iss=x  session started ?',
  '  other  instance=other.example.com  user=a@example.com  org=beta  token=5 min  refresh=yes  client=c2  iss=x  session started ?',
  '  old  instance=?  user=a@example.com  org=-  token=expired  refresh=yes  client=c1  iss=x  session started ?',
].join('\n')
// The user's own viewer is in project 7, 'mine' (Claude is on 'plant'); a colleague's route never counts.
const OWN = { presenceId: ME, currentRoute: '/project/7/viewer', focusedTwinId: 'pump-12', selectedTwinIdsJson: '[]' }
const COLLEAGUE = { ...OWN, presenceId: '5000', currentRoute: '/project/8/viewer' }

/**
 * The fake MCP plus a TurboTwin checkout at /repo: the login script (`process.run` answers
 * --status, `process.spawn` records a sign-in), my_projects (7 → mine, 8 → plant), opened and
 * closed panes. Hooks registered here before fakeServer's answer first.
 */
function world(on: On, extra: Record<string, unknown> = {}) {
  const runs: Array<readonly string[]> = []
  const spawned: Array<readonly string[]> = []
  const opened: string[] = []
  const closed: string[] = []
  // The login script's --status run: a test may make it fail.
  const status = { exitCode: 0, stdout: STATUS_OUT, stderr: '' }
  const rows = [
    { id: 7, projectName: 'mine' },
    { id: 8, projectName: 'plant' },
  ]
  on('mcp.call', { tool: 'query_table', args: { tableName: 'my_projects' } }, () => ({
    value: { content: [{ type: 'text', text: JSON.stringify({ rows }) }], isError: false },
  }))
  on('fs.exists', (_$, e) => ({ value: e.path === '/repo/mcp-server/src/login.ts' }))
  on('process.run', (_$, e) => {
    // `runs`: the login script's runs (git only finds the checkout).
    if (e.argv[0] !== 'git') runs.push(e.argv)
    const r = e.argv[0] === 'git' ? { exitCode: 0, stdout: '/repo\n', stderr: '' } : status
    return { value: { ...r, isStdoutTruncated: false, isStderrTruncated: false } }
  })
  on('process.spawn', async function* (_$, e) {
    spawned.push(e.argv)
    return { value: { code: 1, signal: null } } as never
  })
  on('ui.open', (_$, e) => {
    opened.push(e.id)
    return { value: { isPlaced: true } }
  })
  on('ui.close', (_$, e) => {
    closed.push(e.id)
    return { value: undefined }
  })
  on('ui.panes', () => ({
    value: [...new Set(opened)].filter(id => opened.lastIndexOf(id) > closed.lastIndexOf(id) || !closed.includes(id))
      .map(id => ({ id, title: 'TurboTwin target', isShown: true, isFocused: true, isPlaced: true })),
  }))
  const fake = fakeServer(on, ME, { query_table: { rows: [COLLEAGUE, OWN] }, ...extra })
  return Object.assign(fake, { runs, spawned, opened, closed, status, count: (tool: string) => fake.filter(c => c.tool === tool).length })
}

/** Answers `tool` (an MCP call, or with `isToolCall` a tool call) with `reply()`'s text and records each call. */
function answer(on: On, tool: string, reply: () => string, isToolCall = false) {
  const seen: Array<Record<string, unknown>> = []
  if (isToolCall) {
    on('tool.call', { tool: new RegExp(`__${tool}$`) }, (_$, e) => {
      seen.push(e as unknown as Record<string, unknown>)
      return { result: reply(), text: reply() }
    })
  } else {
    on('mcp.call', { tool }, (_$, e) => {
      seen.push(e.args)
      return { value: { content: [{ type: 'text', text: reply() }], isError: false } }
    })
  }
  return seen
}

test('the band names the account, org and project with Change; a viewer in another project shows as a hint', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on)
  await $.session.start(START)
  await clock.settle()

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface, ...BAND })
    expect(await ui.find({ type: 'Text', text: 'house › acme › plant' })).toBeDefined()
    expect((await ui.find({ key: 'target:change' }))?.type).toBe('Button')
    expect(await ui.find({ type: 'Text', text: /your viewer: mine/ })).toBeDefined()
    expect(await ui.findAll({ type: 'Text', text: /this session/ })).toHaveLength(0)
    await ui.unmount()
  }

  // No hint while the viewer is in Claude's project, on an org page, or in a project not listed.
  for (const route of ['/project/8/viewer', '/', '/project/99/viewer']) {
    fake.replies.query_table = { rows: [{ ...OWN, currentRoute: route }] }
    await clock.advance(5000)
    await clock.settle()
    const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
    expect(await ui.find({ type: 'Text', text: 'house › acme › plant' })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: /your viewer/ })).toBeUndefined()
    await ui.unmount()
  }

  // No row while the MCP does not answer.
  fake.replies.get_connection_status = undefined
  await clock.advance(5000)
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ type: 'Text', text: /pump-12/ })).toBeDefined()
  expect(await ui.find({ key: 'target:change' })).toBeUndefined()
})

test('the 5 s tick reads no server list, switches nothing and never runs the login script', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on)
  await $.session.start(START)
  await clock.settle()
  const ui = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  expect(await ui.find({ key: 'target:change' })).toBeDefined()

  await clock.advance(65_000)
  await clock.settle()
  await ui.find({ key: 'target:change' })
  expect(fake.count('get_connection_status')).toBeGreaterThan(10)
  expect(fake.map(c => c.tool).filter(t => /^(list_my_orgs|find_my_viewers|list_projects|switch_)/.test(t))).toEqual([])
  expect(fake.toolCalls).toEqual([])
  expect(fake.runs).toEqual([])
  expect(fake.spawned).toEqual([])
})

test('/tt-where and its alias /tt-switch open the target pane, and each open reads the lists once', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on)
  await $.session.start(START)
  await clock.settle()

  for (const [i, command] of (['tt-where', 'tt-switch'] as const).entries()) {
    expect((await $.command.run({ ...RUN, command })).text).toBe('Opened the TurboTwin target selector.')
    await clock.settle()
    expect(fake.opened).toEqual(Array(i + 1).fill('tt-where'))
    expect(fake.runs).toHaveLength(i + 1)
    // The checkout's login script, as /tt-login runs it there: no shell.
    expect(fake.runs[i]).toEqual(['npx', '--no-install', 'tsx', 'src/login.ts', '--status'])
    for (const tool of ['list_my_orgs', 'list_projects', 'find_my_viewers']) expect(fake.count(tool)).toBe(i + 1)
  }
})

test('the pane draws the accounts, orgs and projects as a tree: click or → opens, ← closes, ↑↓ never open; every row is an engine Button', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on, {
    list_my_orgs: {
      profile: 'house',
      orgs: [
        { id: 'org_2', name: 'beta\u001b[2J', current: false },
        { id: 'org_1', name: 'acme', current: true },
      ],
    },
    list_projects: { orgName: 'acme', projects: [{ name: 'plant' }, { name: 'mine', displayName: 'Mine' }] },
    find_my_viewers: {
      current: 'house',
      profiles: [
        { profile: 'house', orgId: 'org_1', viewers: [] },
        { profile: 'other', orgId: 'org_2', viewers: [{ presenceId: '1', clientType: 'Webclient' }] },
      ],
    },
  })
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ ...PANE, surface })
    expect((await ui.find({ key: TREE }))?.type).toBe('Client')
    // Collapsed: one row per section with what Claude is on.
    expect((await rows(ui)).map(r => r.text)).toEqual(['›▸ Account house', ' ▸ Org     acme', ' ▸ Project plant'])

    // ↓ moves the cursor and opens nothing; → opens; → again steps into the first item.
    await key(ui, 'down')
    expect((await rows(ui)).map(r => r.text)).toEqual([' ▸ Account house', '›▸ Org     acme', ' ▸ Project plant'])
    await key(ui, 'right')
    // Server text draws cleaned: a control character would refuse the pane.
    expect((await rows(ui)).map(r => r.text)).toEqual([' ▸ Account house', '›▾ Org     ', '    ● beta [2J', '      acme ◂', ' ▸ Project plant'])
    // The current item at full strength, the others dim.
    expect((await rows(ui)).filter(r => /beta|acme/.test(r.text)).map(r => r.dim)).toEqual([true, false])
    await key(ui, 'right')
    expect((await rows(ui))[2]?.text).toBe('›   ● beta [2J')
    // ← from an item closes its section and puts the cursor on it.
    await key(ui, 'left')
    expect((await rows(ui)).map(r => r.text)).toEqual([' ▸ Account house', '›▸ Org     acme', ' ▸ Project plant'])

    // A click opens a section, a second click closes it. Every row is the engine's own Button, so the
    // engine hit-tests the click and inverts the row under the pointer.
    await click(ui, /Account/)
    expect((await rows(ui))[2]?.text).toBe('    ● other · other.example.com')
    expect((await rows(ui)).map(r => r.text)).toContain('      old · ?')
    expect((await rows(ui)).map(r => r.text)).toContain('      Add platform account…')
    expect((await rows(ui)).every(r => r.type === 'Button')).toBe(true)
    await click(ui, /Account/)
    await click(ui, /Project/)
    expect((await rows(ui)).map(r => r.text).slice(-2)).toEqual(['      plant ◂', '      Mine ◂ your viewer'])
    expect(await ui.find({ type: 'Text', text: /moves login profile house/ })).toBeDefined()
    await ui.unmount()
  }
  expect(fake.filter(c => /^switch_/.test(c.tool))).toEqual([])

  // While the project config names no org (a broken login), WorkOS's `current` marks the profile's org.
  fake.replies.get_project_config = {}
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  await ui.press({ key: 'target:refresh' })
  await click(ui, /Org/)
  expect((await rows(ui)).map(r => r.text)).toContain('      acme ◂')
})

test('a pick switches: Enter or a click on an item, each by a tool call carrying the press; the next section opens; replies show', async ($, on) => {
  const clock = mock.clock(on)
  let accountReply = JSON.stringify({ success: true, profile: 'other' })
  let orgReply = JSON.stringify({ success: true, org: 'beta' })
  let projectReply = JSON.stringify({ success: true, projectName: 'mine' })
  const accountCalls = answer(on, 'switch_login_profile', () => accountReply, true)
  const orgCalls = answer(on, 'switch_org', () => orgReply, true)
  const projectCalls = answer(on, 'switch_project', () => projectReply, true)
  const fake = world(on, {
    list_my_orgs: {
      profile: 'house',
      orgs: [
        { id: 'org_1', name: 'acme', current: true },
        { id: 'org_2', name: 'beta', current: false },
      ],
    },
    list_projects: { orgName: 'acme', projects: [{ name: 'plant' }, { name: 'mine' }] },
  })
  const config = fake.replies.get_project_config
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()
  const toasts = fake.toasts.length

  for (const surface of ['terminal', 'desktop'] as const) {
    accountReply = JSON.stringify({ success: true, profile: 'other' })
    orgReply = JSON.stringify({ success: true, org: 'beta' })
    projectReply = JSON.stringify({ success: true, projectName: 'mine' })
    const ui = await $.ui.mount({ ...PANE, surface })
    const runs = fake.runs.length
    const reads = ['list_my_orgs', 'list_projects', 'find_my_viewers'].map(fake.count)

    // Keys: → opens Account, ↓↓ to `other`, Enter picks.
    await key(ui, 'right')
    await key(ui, 'down')
    await key(ui, 'down')
    await key(ui, 'return')
    expect(accountCalls.at(-1)).toMatchObject({ tool: 'mcp__turbotwin__switch_login_profile', profile: 'other' })
    expect(String(accountCalls.at(-1)?.consent)).toContain('Switch account')
    // The new account's lists are read again, and the Org section opens with them.
    expect(fake.runs).toHaveLength(runs + 1)
    expect(['list_my_orgs', 'list_projects', 'find_my_viewers'].map(fake.count)).toEqual(reads.map(n => n + 1))
    expect((await rows(ui)).map(r => r.text)).toContain('›▾ Org     ')

    // A click on an org item picks it, through a tool call that carries the press.
    await click(ui, /^ {6}beta$/)
    expect(orgCalls.at(-1)).toMatchObject({ tool: 'mcp__turbotwin__switch_org', orgId: 'org_2' })
    expect(String(orgCalls.at(-1)?.consent)).toContain('Switch org')
    expect(['list_my_orgs', 'list_projects', 'find_my_viewers'].map(fake.count)).toEqual(reads.map(n => n + 2))
    expect((await rows(ui)).map(r => r.text)).toContain('›▾ Project ')

    fake.replies.get_project_config = { ...(config as object), projectName: 'mine' }
    await click(ui, /^ {6}mine/)
    expect(projectCalls.at(-1)).toMatchObject({ tool: 'mcp__turbotwin__switch_project', projectName: 'mine' })
    expect(String(projectCalls.at(-1)?.consent)).toContain('Switch project')
    // The pane shows the new project at once, not on the next tick.
    expect((await rows(ui)).map(r => r.text)).toContain('›▸ Project mine')
    fake.replies.get_project_config = config
    await clock.advance(5000)
    await clock.settle()

    // A refusal is server text, shown in the pane.
    projectReply = 'Failed to switch project: no project "mine" in this org.'
    await ui.post({ pick: 'project', value: 'mine' }, { in: TREE })
    expect(await ui.find({ type: 'Text', text: /Failed to switch project/ })).toBeDefined()
    accountReply = "Login profile 'other' is on another cluster: restart the TurboTwin MCP server (/mcp) to use it."
    await ui.post({ pick: 'account', value: 'other' }, { in: TREE })
    expect((await ui.find({ type: 'Text', text: /another cluster/ }))?.props.color).toBe('error')
    orgReply = "org_2 is not a provisioned TurboTwin org (no org info). Login profile 'house' is back on org_1."
    await ui.post({ pick: 'org', value: 'org_2' }, { in: TREE })
    expect(await ui.find({ type: 'Text', text: /not a provisioned TurboTwin org/ })).toBeDefined()
    // Anything but the three sections is dropped.
    const before = [accountCalls.length, orgCalls.length, projectCalls.length]
    await ui.post({ pick: 'call_reducer', value: 'x' }, { in: TREE })
    await ui.post({ pick: 'org', value: 7 }, { in: TREE })
    expect([accountCalls.length, orgCalls.length, projectCalls.length]).toEqual(before)
    await ui.unmount()
  }
  expect(fake.closed).toEqual([])
  // No success toast from the selector (status.ts toasts a changed target on its next tick).
  expect(fake.toasts).toHaveLength(toasts)
})

test('Close (x) closes the pane with a wide hit target, next to Refresh', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on)
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()
  for (const surface of ['terminal', 'desktop', 'mobile'] as const) {
    const ui = await $.ui.mount({ ...PANE, surface })
    expect((await ui.find({ key: 'target:close' }))?.props).toMatchObject({ label: 'Close', hotkey: 'x' })
    await ui.press({ key: 'target:close' })
    expect(fake.closed.at(-1)).toBe('tt-where')
    await ui.unmount()
  }
})

test('a login profile the MCP keeps for a tool of its own is never offered as an account, unless the session is on it', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on)
  const status = fake.replies.get_connection_status as Record<string, unknown>
  // `old` (the login script's third line) is the MCP's own: its admin-org login for /cloud-logs, say.
  fake.replies.get_connection_status = { ...status, reservedProfiles: ['old'] }
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()
  const accounts = async (ui: Mounted) => {
    const tree = (await ui.find({ key: TREE }))?.props.props as { sections: Array<{ items: Array<{ value: string }> }> }
    return tree.sections[0]?.items.map(i => i.value)
  }
  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ ...PANE, surface })
    expect(await accounts(ui)).toEqual(['house', 'other', '+add'])
    await ui.unmount()
  }
  const phone = await $.ui.mount({ ...PANE, surface: 'mobile' })
  expect(await phone.find({ key: 'target:account:old' })).toBeUndefined()
  await phone.unmount()

  // The session is on it (the model switched): it shows, so the person can switch away.
  fake.replies.get_connection_status = { ...status, profile: 'old', reservedProfiles: ['old'] }
  await clock.advance(5000)
  await clock.settle()
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  expect(await accounts(ui)).toEqual(['house', 'other', 'old', '+add'])
})

test('Add platform account… starts the sign-in with only a validated instance URL and profile name', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on)
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ ...PANE, surface })
    expect(await ui.find({ key: 'target:add' })).toBeUndefined()
    await click(ui, /Account/)
    await click(ui, /Add platform account/)
    expect((await ui.find({ key: 'target:add' }))?.type).toBe('Input')

    const spawned = fake.spawned.length
    for (const text of ['a b c', 'x --org org_1', '--url https://acme.example.com', 'file:///etc', '']) {
      await ui.input({ key: 'target:add', text })
      expect(await ui.find({ type: 'Text', text: 'Type your instance URL, then optionally a profile name.' })).toBeDefined()
    }
    expect(fake.spawned).toHaveLength(spawned)

    await ui.input({ key: 'target:add', text: ' acme.example.com/any/path acme ' })
    expect(fake.spawned).toHaveLength(spawned + 1)
    expect(fake.spawned.at(-1)?.slice(-3)).toEqual(['acme', '--url', 'https://acme.example.com'])
    expect(await ui.find({ key: 'target:add' })).toBeUndefined()

    // Cancel closes the form without a sign-in.
    await ui.post({ pick: 'account', value: '+add' }, { in: TREE })
    await ui.press({ key: 'target:add-cancel' })
    expect(await ui.find({ key: 'target:add' })).toBeUndefined()
    expect(fake.spawned).toHaveLength(spawned + 1)
    await ui.unmount()
  }
})

test('on mobile, which draws no Client, the pane lists buttons that pick the same way', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on, {
    list_projects: { orgName: 'acme', projects: [{ name: 'plant' }, { name: 'mine' }] },
    switch_project: { success: true, projectName: 'mine' },
  })
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()

  const ui = await $.ui.mount({ ...PANE, surface: 'mobile' })
  expect(await ui.findAll({ type: 'Client' })).toHaveLength(0)
  expect((await ui.find({ key: 'target:account:house' }))?.props.label).toBe('  house · house.example.com ◂')
  expect((await ui.find({ key: 'target:org:org_1' }))?.props.label).toBe('  acme ◂')
  expect((await ui.find({ key: 'target:project:plant' }))?.props.label).toBe('plant ◂')
  expect((await ui.find({ key: 'target:project:mine' }))?.props.label).toBe('mine ◂ your viewer')
  await ui.press({ key: 'target:project:mine' })
  expect(fake.toolCalls.filter(c => /__switch_project$/.test(String(c.tool)))).toMatchObject([{ tool: 'mcp__turbotwin__switch_project', projectName: 'mine' }])
})

test('a refused pick says why and to run /tt-ui-setup', async ($, on) => {
  const clock = mock.clock(on)
  on('tool.call', { tool: /__switch_project$/ }, () => ({ deny: 'the classifier refused this call' }))
  world(on, { list_projects: { orgName: 'acme', projects: [{ name: 'plant' }, { name: 'mine' }] } })
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()

  const ui = await $.ui.mount({ ...PANE, surface: 'mobile' })
  await ui.press({ key: 'target:project:mine' })
  expect(await ui.find({ type: 'Text', text: /switch_project was refused \(please run \/tt-ui-setup\): the classifier refused this call/ })).toBeDefined()
})

test('a switch outside the pane re-reads its orgs and projects at once while it is open; the old target\'s lists are never offered', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on, {
    list_my_orgs: {
      profile: 'house',
      orgs: [
        { id: 'org_1', name: 'acme', current: true },
        { id: 'org_2', name: 'beta', current: false },
      ],
    },
    list_projects: { orgName: 'acme', projects: [{ name: 'plant' }, { name: 'mine' }] },
  })
  const status = fake.replies.get_connection_status as Record<string, unknown>
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()
  const reads = () => ['list_my_orgs', 'list_projects'].map(fake.count)
  const at = reads()

  // The model moves the session's org: the next tick reads the new org's lists, with no Refresh.
  fake.replies.get_project_config = { orgId: 'org_2', orgName: 'beta', projectName: 'plant' }
  fake.replies.list_projects = { orgName: 'beta', projects: [{ name: 'harbor' }] }
  await clock.advance(5000)
  await clock.settle()
  expect(reads()).toEqual(at.map(n => n + 1))
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  await click(ui, /Project/)
  expect((await rows(ui)).map(r => r.text)).toEqual([' ▸ Account house', ' ▸ Org     beta', '›▾ Project ', '      harbor'])
  await ui.unmount()

  // Another account: its orgs at once, never the old account's (or its `current` one).
  fake.replies.get_connection_status = { ...status, profile: 'other' }
  fake.replies.get_project_config = { orgId: 'org_9', orgName: 'gamma', projectName: 'plant' }
  fake.replies.list_my_orgs = { profile: 'other', orgs: [{ id: 'org_9', name: 'gamma', current: true }] }
  await clock.advance(5000)
  await clock.settle()
  const phone = await $.ui.mount({ ...PANE, surface: 'mobile' })
  expect(await phone.find({ key: 'target:org:org_1' })).toBeUndefined()
  expect((await phone.find({ key: 'target:org:org_9' }))?.props.label).toBe('  gamma ◂')

  // An unchanged target reads nothing more; with the pane closed, a change reads nothing either.
  const settled = reads()
  await clock.advance(5000)
  await clock.settle()
  expect(reads()).toEqual(settled)
  await phone.press({ key: 'target:close' })
  fake.replies.get_project_config = { orgId: 'org_1', orgName: 'acme', projectName: 'plant' }
  await clock.advance(5000)
  await clock.settle()
  expect(reads()).toEqual(settled)
})

test('without the read rules (paused) a switch outside the pane reads nothing; the old lists are hidden until Refresh', async ($, on) => {
  const clock = mock.clock(on)
  const fake = world(on, { list_my_orgs: { profile: 'house', orgs: [{ id: 'org_1', name: 'acme', current: true }] } })
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()
  const at = fake.count('list_my_orgs')
  fake.permission.decision = 'ask'
  fake.replies.get_project_config = { orgId: 'org_2', orgName: 'beta', projectName: 'plant' }
  await clock.advance(5000)
  await clock.settle()
  expect(fake.count('list_my_orgs')).toBe(at)
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  await click(ui, /Org/)
  expect((await rows(ui)).map(r => r.text)).not.toContain('      acme ◂')
  expect(await ui.find({ type: 'Text', text: /new target.s orgs/, in: TREE })).toBeDefined()
})

test('every open starts clean: no add form left from an Esc, no finished sign-in line', async ($, on) => {
  const clock = mock.clock(on)
  world(on)
  await $.session.start(START)
  await clock.settle()
  // A sign-in that fails (the fake login exits 1) leaves its line.
  await $.command.run({ ...RUN, command: 'tt-sign-in', args: 'acme --url https://acme.example.com' })
  await clock.settle()
  let ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  expect(await ui.find({ type: 'Text', text: 'Sign-in failed' })).toBeDefined()
  await ui.post({ pick: 'account', value: '+add' }, { in: TREE })
  expect(await ui.find({ key: 'target:add' })).toBeDefined()
  await ui.unmount()

  // Esc closed the pane; Change on the band opens it again.
  const band = await $.ui.mount({ plugin: 'turbotwin', surface: 'terminal', ...BAND })
  await band.press({ key: 'target:change' })
  await clock.settle()
  ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  expect(await ui.find({ key: 'target:add' })).toBeUndefined()
  expect((await rows(ui))[0]?.text).toBe('›▸ Account house')
  expect(await ui.find({ type: 'Text', text: 'Sign-in failed' })).toBeUndefined()
})

test('each failed or partial read draws its own cleaned line, and the rest of the pane still draws', async ($, on) => {
  const clock = mock.clock(on)
  let projectsReply = JSON.stringify({
    orgName: 'acme',
    projects: [{ name: 'plant' }],
    note: 'admin_list_projects failed (x\u0007); showing only projects you are a member of or that are public.',
  })
  answer(on, 'list_projects', () => projectsReply)
  on('mcp.call', { tool: 'find_my_viewers' }, () => ({ value: { content: [{ type: 'text', text: 'boom\u001b[2J' }], isError: true } }))
  const fake = world(on, { list_my_orgs: { profile: 'house', error: 'HTTP 403: no\u001b[2Jpe' } })
  fake.status.exitCode = 1
  fake.status.stdout = ''
  fake.status.stderr = 'no login script\u001b[2J here'
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()

  // What both surfaces draw outside the tree: the cleaned partial-list note and the login script's error.
  const outside = async (ui: { find: MountedOf<'terminal' | 'mobile', 'Pane'>['find'] }) => {
    expect(await ui.find({ type: 'Text', text: /^admin_list_projects failed \(x.\); showing only/ })).toBeDefined()
    expect((await ui.find({ type: 'Text', text: /^no login script.\[2J here$/ }))?.props.color).toBe('error')
    expect(await ui.find({ type: 'Text', text: /\u001b|\u0007/ })).toBeUndefined()
  }
  // On the terminal the org line is the open Org section's empty line, in the tree.
  const term = await $.ui.mount({ ...PANE, surface: 'terminal' })
  await click(term, /Org/)
  expect(await term.find({ type: 'Text', text: /HTTP 403: no.\[2Jpe$/, in: TREE })).toBeDefined()
  expect(await term.find({ type: 'Text', text: /\u001b|\u0007/, in: TREE })).toBeUndefined()
  await outside(term)
  await term.unmount()
  const phone = await $.ui.mount({ ...PANE, surface: 'mobile' })
  expect(await phone.find({ type: 'Text', text: /^HTTP 403: no.\[2Jpe$/ })).toBeDefined()
  await outside(phone)
  await phone.unmount()

  // A plain-text refusal of list_projects, and an account with no org.
  projectsReply = 'No organization is set\u0007.'
  fake.replies.list_my_orgs = { profile: 'house', orgs: [] }
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  await ui.press({ key: 'target:refresh' })
  await click(ui, /Org/)
  expect(await ui.find({ type: 'Text', text: /No org on this account\.$/, in: TREE })).toBeDefined()
  await click(ui, /Org/)
  await click(ui, /Project/)
  expect(await ui.find({ type: 'Text', text: /No organization is set.\.$/, in: TREE })).toBeDefined()
})

test('a tool the MCP server lacks (an older plugin) shows the update hint, not the raw error', async ($, on) => {
  const clock = mock.clock(on)
  // list_my_orgs as the engine refuses a tool its list lacks; list_projects as the MCP SDK answers a stale list.
  world(on, { list_my_orgs: NOT_LISTED, list_projects: errorReply('MCP error -32602: Tool list_projects not found') })
  await $.session.start(START)
  await clock.settle()
  await $.command.run({ ...RUN, command: 'tt-where' })
  await clock.settle()

  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  // Each hint is the empty line of its open section in the tree.
  for (const [tool, section] of [['list_my_orgs', /Org/], ['list_projects', /Project/]] as const) {
    await click(ui, section)
    const hint = `${tool} is missing from the TurboTwin MCP server: update the plugin (claude plugin update turbotwin@turbotwin, then /reload-plugins).`
    expect(await ui.find({ type: 'Text', text: `    ${hint}`, in: TREE })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: /-32602|not connected/, in: TREE })).toBeUndefined()
  }
  expect(await ui.find({ type: 'Text', text: /-32602|not connected/ })).toBeUndefined()
})

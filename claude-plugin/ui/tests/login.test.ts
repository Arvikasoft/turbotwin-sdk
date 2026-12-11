import type { On } from 'claude-code'
import { expect, mock } from 'claude-code/testing'

import { bundledLogin } from '../hooks/features/target'
import { fakeServer, test } from './fake'

const PANE = {
  plugin: 'turbotwin',
  component: 'Pane',
  requestId: 'tt-where',
  props: { title: 'TurboTwin target', isFocused: false, bodyColumns: 100, placement: 'inline', scroll: { offset: 0, bodyRows: 10 }, view: {} },
} as const
const RUN = { command: 'tt-sign-in', origin: { kind: 'composer' }, presentation: { isFullscreen: true, columns: 120 } } as const
const URL = 'https://auth.example.authkit.app/device?user_code=ABCD-EFGH'

type Step = { stream: 'stdout' | 'stderr'; text: string } | Promise<void>

/**
 * A TurboTwin checkout at /repo and its login script, which writes `steps` (a promise
 * holds it there, as the browser confirmation does) and exits with `code`. Records each
 * spawned command, opened pane and copied text.
 */
function fakeLogin(on: On, steps: Step[], code = 0) {
  const spawned: Array<{ argv: readonly string[]; cwd?: string }> = []
  const opened: string[] = []
  const copied: string[] = []
  on('fs.exists', (_$, e) => ({ value: e.path === '/repo/mcp-server/src/login.ts' }))
  on('process.run', () => ({ value: { exitCode: 0, stdout: '/repo\n', stderr: '', isStdoutTruncated: false, isStderrTruncated: false } }))
  on('process.spawn', async function* (_$, e) {
    spawned.push({ argv: e.argv, cwd: e.cwd })
    for (const step of steps) {
      if (step instanceof Promise) await step
      else yield step
    }
    // A $-call's bottom answers { value }, a streaming one too, after its pieces.
    return { value: { code, signal: null } } as never
  })
  on('ui.open', (_$, e) => {
    opened.push(e.id)
    return { value: { isPlaced: true } }
  })
  on('ui.copy', (_$, e) => {
    copied.push(e.text)
    return { value: { isCopied: true } }
  })
  return { spawned, opened, copied }
}

test('/tt-sign-in shows the URL and the code to copy, refuses a second run, and moves the session on success', async ($, on) => {
  const clock = mock.clock(on)
  let confirm = () => {}
  const confirmed = new Promise<void>(resolve => (confirm = resolve))
  const server = fakeServer(on, null, { switch_login_profile: { success: true, profile: 'acme', org: 'acme-org' } })
  const login = fakeLogin(on, [
    { stream: 'stdout', text: `  Instance: https://acme.example.com (server https://db.example.com)\nSign-in URL: ${URL}\n  Code: ABCD-` },
    { stream: 'stdout', text: 'EFGH — confirm it in the browser (expires in 5 min)\n\n' },
    confirmed,
    { stream: 'stdout', text: 'Login successful!\n  User: someone@example.com\n  Profile: acme (active)\n' },
  ])
  await $.session.start({ cwd: '/repo', surface: 'terminal', isInteractive: true })
  await clock.settle()

  const started = await $.command.run({ ...RUN, args: 'acme --url acme.example.com/any/path' })
  expect(started.text).toContain('"TurboTwin target" pane')
  // The login and the pane's lists run on after the command answered.
  await clock.settle()
  // Only what the person typed, the URL cut to its origin, run as /tt-login runs it in a checkout,
  // but never with a tsx npx would download (no TTY: it would install without asking).
  expect(login.spawned).toEqual([{ argv: ['npx', '--no-install', 'tsx', 'src/login.ts', 'acme', '--url', 'https://acme.example.com'], cwd: '/repo/mcp-server' }])
  expect(login.opened).toEqual(['tt-where'])

  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ ...PANE, surface })
    expect(await ui.find({ type: 'Text', text: /^ABCD-EFGH$/ })).toBeDefined()
    expect(await ui.find({ type: 'Link' })).toBeDefined()
    await ui.press({ key: 'login:copy-code' })
    expect(login.copied.at(-1)).toBe('ABCD-EFGH')
    await ui.press({ key: 'login:copy-url' })
    expect(login.copied.at(-1)).toBe(URL)
    await ui.unmount()
  }

  expect((await $.command.run({ ...RUN, args: '' })).text).toContain('running already')
  expect(login.spawned).toHaveLength(1)

  await clock.settle()
  const orgReads = () => server.filter(c => c.tool === 'list_my_orgs').length
  const before = orgReads()
  confirm()
  await clock.settle()
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  expect(await ui.find({ type: 'Text', text: /now uses profile acme \(org acme-org\)/ })).toBeDefined()
  // A tool call carrying the sign-in, as auto mode's classifier refuses a plain $.mcp.call.
  expect(server.toolCalls.filter(c => /__switch_login_profile$/.test(String(c.tool)))).toMatchObject([{ tool: 'mcp__turbotwin__switch_login_profile', profile: 'acme' }])
  expect(String(server.toolCalls.at(-1)?.consent)).toContain('Sign in')
  // The new account's orgs and projects are read once.
  expect(orgReads() - before).toBe(1)
  expect(server.toasts.at(-1)).toContain('now uses profile acme')
  // The code is spent: its copy buttons are gone.
  expect(await ui.find({ key: 'login:copy-code' })).toBeUndefined()
  expect(await ui.find({ key: 'login:copy-url' })).toBeUndefined()
})

test('/tt-sign-in passes on only a profile name and an instance origin', async ($, on) => {
  const clock = mock.clock(on)
  fakeServer(on, null)
  const login = fakeLogin(on, [])
  await $.session.start({ cwd: '/repo', surface: 'terminal', isInteractive: true })
  await clock.settle()

  for (const args of ['acme --org org_1', '--status', '-x', 'a b', '--url', '--url https://someone@evil.example', '--url http://example.com', '--url file:///etc']) {
    expect((await $.command.run({ ...RUN, args })).text).toContain('Usage')
  }
  expect(login.spawned).toHaveLength(0)
})

test('a failed login shows its error line, moves nothing, and lets the next sign-in run', async ($, on) => {
  const clock = mock.clock(on)
  const server = fakeServer(on, null)
  const error = "Unknown login profile 'nope'. For another platform account run /tt-login nope --url <your instance URL>. Nothing was changed."
  // An error line may carry server text: a control character in it would refuse the whole pane.
  const login = fakeLogin(on, [{ stream: 'stdout', text: `${error.replace('. For', '.\u001b[2J For')}\n` }], 1)
  await $.session.start({ cwd: '/repo', surface: 'terminal', isInteractive: true })
  await clock.settle()

  await $.command.run({ ...RUN, args: 'nope' })
  await clock.settle()
  for (const surface of ['terminal', 'desktop'] as const) {
    const ui = await $.ui.mount({ ...PANE, surface })
    expect(await ui.find({ type: 'Text', text: 'Sign-in failed' })).toBeDefined()
    expect(await ui.find({ type: 'Text', text: error.replace('. For', '. [2J For') })).toBeDefined()
    await ui.unmount()
  }
  expect(server.toolCalls.some(c => /__switch_login_profile$/.test(String(c.tool)))).toBe(false)

  await $.command.run({ ...RUN, args: 'nope' })
  expect(login.spawned).toHaveLength(2)
})

test('in the installed plugin, the profile list and the sign-in run its bundled login.js with node, never through a shell', async ($, on) => {
  const clock = mock.clock(on)
  const checked: string[] = []
  const runs: Array<readonly string[]> = []
  const spawned: Array<{ argv: readonly string[]; cwd?: string }> = []
  on('fs.exists', (_$, e) => {
    checked.push(e.path)
    return { value: e.path.endsWith('/server/login.js') }
  })
  on('process.run', (_$, e) => {
    runs.push(e.argv)
    const stdout = '* house  instance=house.example.com  user=a@example.com  org=acme  token=10 min\n'
    return { value: { exitCode: 0, stdout, stderr: '', isStdoutTruncated: false, isStderrTruncated: false } }
  })
  on('process.spawn', async function* (_$, e) {
    spawned.push({ argv: e.argv, cwd: e.cwd })
    return { value: { code: 1, signal: null } } as never
  })
  on('ui.open', () => ({ value: { isPlaced: true } }))
  fakeServer(on, null)
  await $.session.start({ cwd: '/anywhere', surface: 'terminal', isInteractive: true })
  await clock.settle()

  await $.command.run({ ...RUN, args: 'acme --url acme.example.com' })
  await clock.settle()
  const script = checked.find(p => p.endsWith('/server/login.js'))
  expect(script).toBeDefined()
  // No sh (none on native Windows), no git, no npx: node and the script, one argv element each.
  expect(runs).toEqual([['node', script, '--status']])
  expect(spawned).toEqual([{ argv: ['node', script, 'acme', '--url', 'https://acme.example.com'], cwd: undefined }])
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  const tree = (await ui.find({ key: 'target:tree' }))?.props.props as { sections: Array<{ items: unknown[] }> }
  expect(tree.sections[0]?.items).toContainEqual({ value: 'house', label: '  house · house.example.com', isCurrent: true })

  // A Windows install path stays one argument: a drive letter, backslashes and a space in it.
  const root = 'C:\\Users\\Jane Doe\\.claude\\plugins\\cache\\turbotwin\\turbotwin\\0.4.0'
  expect(bundledLogin(root)).toBe(`${root}/server/login.js`)
})

test('with no bundled login and no source checkout, the pane says what to install and runs no script', async ($, on) => {
  const clock = mock.clock(on)
  const runs: Array<readonly string[]> = []
  on('fs.exists', () => ({ value: false }))
  on('process.run', (_$, e) => {
    runs.push(e.argv)
    return { value: { exitCode: 128, stdout: '', stderr: 'fatal: not a git repository', isStdoutTruncated: false, isStderrTruncated: false } }
  })
  on('ui.open', () => ({ value: { isPlaced: true } }))
  fakeServer(on, null)
  await $.session.start({ cwd: '/anywhere', surface: 'terminal', isInteractive: true })
  await clock.settle()

  await $.command.run({ ...RUN, command: 'tt-where', args: '' })
  await clock.settle()
  expect(runs.every(argv => argv[0] === 'git')).toBe(true)
  const ui = await $.ui.mount({ ...PANE, surface: 'terminal' })
  expect(await ui.find({ type: 'Text', text: /^No login script: install the turbotwin plugin/ })).toBeDefined()
})

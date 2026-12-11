import { atom, read, update } from 'claude-code'
import type { EngineInterface, On, RenderElement, UiPressArgument } from 'claude-code'

import type { Choices, LoginProgress, Where } from '../../types'
import { json, mcp, oneLine, short, write } from '../lib/mcp'
import type { McpCall } from '../lib/mcp'
import type { TreeSection } from './targetTree'
import { onRefresh } from '../lib/refresh'
import type { Snapshot } from '../lib/refresh'

// target: where Claude works in TurboTwin. The band row `TT ▸ account › org › project [Change]`,
// and the 'TurboTwin target' pane (/tt-where, alias /tt-switch): an account, an org and a project
// to pick, and the device-code sign-in (/tt-sign-in, or Add platform account…) drawn inside it.
// The 5 s tick reads only the local cache; the pane's lists are read on a person's action, and a
// switch runs only from a pick. It reads the login script's output lines: never a token, never
// ~/.turbotwin/*.json.

const where = atom({ plugin: 'turbotwin', key: 'where' } as const, null)
const choices = atom({ plugin: 'turbotwin', key: 'choices' } as const, { profiles: [], orgs: [], projects: [], viewerProfiles: [], viewerOrgs: [] })
const adding = atom({ plugin: 'turbotwin', key: 'adding' } as const, false)
const login = atom({ plugin: 'turbotwin', key: 'login' } as const, null)

const PANE = 'tt-where'
const USAGE = 'Usage: /tt-sign-in [profile] [--url <instance URL>]. For the other login options run /tt-login.'
// A name the login script reads as a profile, never as an option.
const PROFILE = /^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/
// The login script's --status lists the profiles and never prints a token, so profiles.json stays unread.
const NO_LOGIN = 'No login script: install the turbotwin plugin, or run Claude Code in a TurboTwin source checkout.'
// `* name  instance=x  user=...  org=y  token=...`: the mark, the name, the instance, the org.
const PROFILE_LINE = /^([* ]) (\S+)\s+instance=(\S+).*?\sorg=(\S+)/

// The child dies with the module, so the guard against a second sign-in lives in the module too.
let running = false
let whereKey = ''

function tt($: EngineInterface, tool: string, args: Record<string, unknown> = {}) {
  return mcp((s, t, a) => $.mcp.call(s, t, a), tool, args)
}

/** The project the user's own viewer is in, by name. Local cache reads only, through the tick's gated call. */
async function viewerProject(call: McpCall, focuses: Snapshot['focuses'], presenceId: unknown): Promise<string | null> {
  if (typeof presenceId !== 'string' || presenceId === '') return null
  // presence_state carries no project: the viewer's route names it, /project/<id>/...
  const focus = (await focuses()).find(r => String(r.presenceId) === presenceId)
  const id = /^\/project\/(\d+)/.exec(String(focus?.currentRoute ?? ''))?.[1]
  if (!id) return null
  // my_projects is the user's member + public projects, so an org admin's viewer in a project they
  // are no member of shows no row. list_projects sees all, but it is a server call on every tick.
  const rows: any[] = json(await mcp(call, 'query_table', { tableName: 'my_projects', limit: 500 }))?.rows ?? []
  const want = rows.find(p => String(p.id) === id)?.projectName
  return typeof want === 'string' ? want : null
}

const whereOf = (s: any, c: any, want: string | null): Where => ({
  profile: s.profile ?? null,
  orgId: c.orgId ?? null,
  org: c.orgName ?? c.orgId ?? null,
  project: c.projectName ?? null,
  want: want && want !== c.projectName ? want : null,
  reserved: Array.isArray(s.reservedProfiles) ? s.reservedProfiles.map(String) : [],
})

/** The target the pane's org and project lists are read for. */
const targetKey = (w: Where | null) => `${w?.profile}|${w?.orgId}`

async function setWhere($: EngineInterface, w: Where | null) {
  const key = JSON.stringify(w)
  if (key === whereKey) return
  whereKey = key
  await update($, where, () => w)
}

/**
 * The 5 s tick: local cache reads, never a switch or the login script. One exception, and only on a
 * change: when the target moved (the model, another session, a pick) while the pane is open, its org
 * and project lists are read again at once, through the tick's gated call.
 */
async function refresh($: EngineInterface, { status: s, config: c, focuses, call, paused }: Snapshot) {
  const w = s ? whereOf(s, c, await viewerProject(call, focuses, s.presenceId)) : null
  await setWhere($, w)
  if (!w || paused || (await read($, choices)).for === targetKey(w)) return
  if ((await $.ui.panes()).some(pane => pane.id === PANE)) await loadLists($, call)
}

async function setChoices($: EngineInterface, part: Partial<Choices>) {
  await update($, choices, c => ({ ...c, ...part }))
}

/** The band's row now, after a person's switch (the tick would show it within 5 s). */
async function loadWhere($: EngineInterface) {
  const s = json(await tt($, 'get_connection_status'))
  if (!s) return
  const c = json(await tt($, 'get_project_config')) ?? {}
  await setWhere($, whereOf(s, c, (await read($, where))?.want ?? null))
}

/**
 * The pane's lists. Only on a person's action (open, Refresh, a switch, a sign-in): list_my_orgs is
 * a WorkOS call and find_my_viewers one /sql per saved profile. Each part fills on its own, so a
 * slow find_my_viewers holds up no list.
 */
/**
 * The org and project lists of the current target. The orgs and projects belong to the target they
 * were read for: another target's lists go at once, and a late answer to an older read is dropped.
 */
async function loadLists($: EngineInterface, call: McpCall) {
  const key = targetKey(await read($, where))
  const blank = { orgs: [], orgsError: undefined, projects: [], projectsError: undefined, projectsNote: undefined }
  await update($, choices, c => ({ ...c, for: key, ...(c.for === key ? {} : blank) }))
  const fill = (part: Partial<Choices>) => update($, choices, c => (c.for === key ? { ...c, ...part } : c))
  await Promise.allSettled([
    (async () => {
      const r = await mcp(call, 'list_my_orgs')
      const j = json(r)
      await fill(
        Array.isArray(j?.orgs)
          ? { orgs: j.orgs.map((o: any) => ({ id: String(o.id), name: String(o.name), current: o.current === true })), orgsError: j.orgs.length ? undefined : 'No org on this account.' }
          : { orgs: [], orgsError: oneLine(j?.error ?? r.text).slice(0, 160) },
      )
    })(),
    (async () => {
      const r = await mcp(call, 'list_projects')
      const j = json(r)
      await fill(
        Array.isArray(j?.projects)
          ? {
              projects: j.projects.map((p: any) => ({ name: String(p.name), label: String(p.displayName || p.name) })),
              projectsError: undefined,
              // A partial list (admin_list_projects failed) must not read as the org's whole list.
              projectsNote: j.note ? oneLine(String(j.note)).slice(0, 200) : undefined,
            }
          : { projects: [], projectsError: oneLine(r.text).slice(0, 160) },
      )
    })(),
  ])
}

async function load($: EngineInterface) {
  // Read when the pane opens and after a switch, with no timer while it is open: Refresh (r) reads again.
  await loadWhere($).catch(() => {})
  await update($, choices, c => ({ ...c, note: undefined }))
  await Promise.allSettled([
    (async () => {
      const cmd = await loginCommand($, ['--status'])
      if (!cmd) return setChoices($, { profiles: [], note: NO_LOGIN })
      const r = await $.process
        .run(cmd.argv, { cwd: cmd.cwd, timeoutMs: 60_000 })
        .catch((err: unknown) => ({ exitCode: 1, stdout: '', stderr: String(err) }))
      const profiles = r.stdout.split('\n').flatMap(l => {
        const [, , name, instance = '?'] = PROFILE_LINE.exec(l) ?? []
        return name ? [{ name, instance }] : []
      })
      const isBroken = profiles.length === 0 && r.exitCode !== 0
      await setChoices($, { profiles, ...(isBroken ? { note: oneLine(r.stderr || r.stdout).slice(0, 160) } : {}) })
    })(),
    loadLists($, (s, t, a) => $.mcp.call(s, t, a)),
    (async () => {
      const seen = ((json(await tt($, 'find_my_viewers'))?.profiles ?? []) as any[]).filter(p => p?.viewers?.length)
      await setChoices($, { viewerProfiles: seen.map(p => String(p.profile)), viewerOrgs: seen.map(p => p.orgId).filter(Boolean).map(String) })
    })(),
  ])
}

async function openPane($: EngineInterface) {
  // Each open starts clean: no add form left from an Esc, and a finished sign-in's line goes (a running one stays).
  await update($, adding, () => false)
  if (!running) await update($, login, () => null)
  // A band press keeps the keys on the band, so `focus` is refused there; /tt-where from an empty composer gets them.
  await $.ui.open({ id: PANE, title: 'TurboTwin target', focus: true, closeOnEscape: true, columns: 56 })
  // Not awaited: the command's row would wait for every list (find_my_viewers is one /sql per profile).
  void load($).catch(() => {})
}

/** The origin of an instance URL (https, or http on this machine), else undefined. */
function instanceOrigin(v: string | undefined): string | undefined {
  if (!v) return undefined
  try {
    const u = new URL(/^\w+:\/\//.test(v) ? v : `https://${v}`)
    const isLocal = u.hostname === 'localhost' || u.hostname === '127.0.0.1'
    if ((u.protocol === 'https:' || (isLocal && u.protocol === 'http:')) && !u.username && !u.password && /^[a-z0-9.-]+$/.test(u.hostname)) {
      return u.origin
    }
  } catch {
    // Not a URL.
  }
  return undefined
}

/** The login script's arguments from what the person typed; undefined unless it is `[profile] [--url <URL>]`. */
function loginArgs(typed: string): string[] | undefined {
  const words = typed.split(/\s+/).filter(Boolean)
  let profile: string | undefined
  let url: string | undefined
  for (let w = words.shift(); w !== undefined; w = words.shift()) {
    if (w === '--url' && url === undefined) {
      url = instanceOrigin(words.shift())
      if (!url) return undefined
    } else if (profile === undefined && PROFILE.test(w)) profile = w
    else return undefined
  }
  return [...(profile ? [profile] : []), ...(url ? ['--url', url] : [])]
}

/** The add form's `<instance URL> [profile name]` as the login's validated arguments, else undefined. */
function addArgs(typed: string): string[] | undefined {
  const [url, name, ...rest] = typed.trim().split(/\s+/)
  return url && rest.length === 0 ? loginArgs(`${name ?? ''} --url ${url}`) : undefined
}

/** The plugin's bundled login script: Node takes the '/' in a Windows path too, and argv keeps a space in it whole. */
export const bundledLogin = (root: string) => `${root}/server/login.js`

/**
 * The login as /tt-login resolves it, run without a shell (none on native Windows): the plugin's
 * bundled login.js, else this checkout's mcp-server.
 */
async function loginCommand($: EngineInterface, args: string[]): Promise<{ argv: string[]; cwd?: string } | undefined> {
  // The installed plugin's path: this module ships inside it, next to server/.
  const bundled = bundledLogin($.plugin.root)
  if (await $.fs.exists(bundled)) return { argv: ['node', bundled, ...args] }
  // Only in a TurboTwin source checkout, which loads ui/ without server/. npx is npx.cmd on native Windows,
  // which no shell resolves here: on native Windows only the installed plugin's login runs from the pane.
  // --no-install: without a TTY npx would fetch an unpinned tsx from the registry and run the login (it writes the refresh tokens) under it.
  const top = await $.process.run(['git', 'rev-parse', '--show-toplevel']).catch(() => undefined)
  const dir = `${top?.stdout.trim()}/mcp-server`
  if (top?.exitCode === 0 && (await $.fs.exists(`${dir}/src/login.ts`))) return { argv: ['npx', '--no-install', 'tsx', 'src/login.ts', ...args], cwd: dir }
  return undefined
}

/** Runs the login to its end; its output lines fill the pane's state. */
async function runLogin($: EngineInterface, cmd: { argv: string[]; cwd?: string }, p: LoginProgress) {
  const show = () => update($, login, () => ({ ...p }))
  let isSignedIn = false
  const take = (line: string) => {
    // oneLine: an error line may carry server text, and a control character would refuse the pane.
    const t = oneLine(line).trim()
    const m = /^(Sign-in URL|Code|Profile):\s*(\S+)/.exec(t)
    if (m?.[1] === 'Sign-in URL') p.url = m[2]
    else if (m?.[1] === 'Code') {
      p.code = m[2]
      p.phase = 'code'
    } else if (m?.[1] === 'Profile') p.profile = m[2]
    else if (t.startsWith('Login successful')) isSignedIn = true
    // The script's latest word: a wait notice, or the error.
    else if (t) p.message = t.slice(0, 200)
  }
  try {
    const child = $.process.spawn(cmd)
    const partial = { stdout: '', stderr: '' }
    for await (const { stream, text } of child) {
      const lines = (partial[stream] + text).split(/\r?\n/)
      partial[stream] = lines.pop() ?? ''
      lines.forEach(take)
      await show()
    }
    take(partial.stdout)
    take(partial.stderr)
    const end = await child.result
    if (isSignedIn && end.code === 0 && p.profile) {
      // A new login reaches this session only through switch_login_profile, also for its current profile.
      const r = await write(i => $.tool.call(i as never), 'Sign in', 'switch_login_profile', { profile: p.profile })
      const j = json(r)
      p.phase = 'done'
      // The reply is server text: shown, never sent to the model.
      p.message = j?.success ? `This session now uses profile ${p.profile}${j.org ? ` (org ${oneLine(j.org)})` : ''}.` : oneLine(r.text).slice(0, 200)
      // The new account's orgs and projects.
      if (j?.success) await load($)
    } else {
      p.phase = 'failed'
      p.message ??= `The login ended with exit code ${end.code ?? end.signal}.`
    }
  } catch (err) {
    p.phase = 'failed'
    p.message = `The login could not run: ${err instanceof Error ? err.message : String(err)}`
  } finally {
    running = false
  }
  await show()
  $.ui.toast(`TurboTwin sign-in: ${p.message}`)
}

/** Starts the sign-in; the reason when it cannot start, else undefined. */
async function startSignIn($: EngineInterface, args: string[]): Promise<string | undefined> {
  if (running) return 'A TurboTwin sign-in is running already: confirm its code in the browser, or wait until it ends.'
  const cmd = await loginCommand($, args)
  if (!cmd) return 'No TurboTwin login found: run /tt-login from the TurboTwin plugin, or run this in a TurboTwin checkout.'
  running = true
  const p: LoginProgress = { phase: 'starting', profile: args[0] === '--url' ? undefined : args[0] }
  await update($, login, () => ({ ...p }))
  // A refused state write (the module unloading) must not surface as an unhandled rejection.
  void runLogin($, cmd, p).catch(() => {})
  return undefined
}

/** An https link as the Link element takes it, else undefined (the URL stays text to copy). */
function openable(url: string): string | undefined {
  try {
    const href = new URL(url).href
    return href.startsWith('https://') && href.length <= 2048 && /^[\x21-\x3f\x41-\x7e]+$/.test(href) ? href : undefined
  } catch {
    return undefined
  }
}

// Every pick is a person's: a switch never runs from a draw or a timer. Each pick is a tool call carrying
// the press, so it needs no allow rule (auto mode's classifier refuses a plain $.mcp.call). Replies are
// server text: shown, never sent to the model. Success toasts come from status.ts on the next tick.
const note = ($: EngineInterface, text: string | undefined) => setChoices($, { note: text })

async function pickAccount($: EngineInterface, v: string) {
  await update($, adding, () => v === '+add')
  if (v === '+add' || v === (await read($, where))?.profile) return
  const r = await write(i => $.tool.call(i as never), 'Switch account', 'switch_login_profile', { profile: v })
  if (json(r)?.success) await load($)
  else await note($, oneLine(r.text).slice(0, 200))
}

async function pickOrg($: EngineInterface, v: string) {
  if (v === (await read($, where))?.orgId) return
  const r = await write(i => $.tool.call(i as never), 'Switch org', 'switch_org', { orgId: v })
  if (json(r)?.success) await load($)
  else await note($, oneLine(r.text).slice(0, 200))
}

async function pickProject($: EngineInterface, v: string) {
  if (v === (await read($, where))?.project) return
  const r = await write(i => $.tool.call(i as never), 'Switch project', 'switch_project', { projectName: v })
  if (json(r)?.success) await loadWhere($)
  else await note($, oneLine(r.text).slice(0, 200))
}

export function targetHooks(on: On) {
  on('session.start', { isInteractive: [true, false] }, async ($, e, next) => {
    onRefresh(snap => refresh($, snap))
    // Also runs on a hot reload, which killed a running login's child: its code is dead, so the pane must not offer it.
    const was = await read($, login)
    if (!running && (was?.phase === 'starting' || was?.phase === 'code')) {
      await update($, login, () => ({ phase: 'failed' as const, profile: was.profile, message: 'The sign-in stopped when the TurboTwin UI reloaded; run /tt-sign-in again.' }))
    }
    await $.command.register({ name: 'tt-where', description: 'Choose where Claude works in TurboTwin: platform account, org, project' })
    await $.command.register({ name: 'tt-switch', description: 'Same as /tt-where' })
    await $.command.register({
      name: 'tt-sign-in',
      description: 'Sign in to TurboTwin (sign-in URL and code to copy), then move this session to that profile, in the TurboTwin target pane',
      argumentHint: '[profile] [--url <instance URL>]',
    })
    return next(e)
  })

  on('command.run', { command: ['tt-where', 'tt-switch'] }, async $ => {
    await openPane($)
    return { text: 'Opened the TurboTwin target selector.' }
  })

  on('command.run', { command: 'tt-sign-in' }, async ($, e) => {
    const args = loginArgs(e.args)
    if (!args) return { text: USAGE }
    const refused = await startSignIn($, args)
    await openPane($)
    return { text: refused ?? 'TurboTwin sign-in started: the "TurboTwin target" pane shows the URL and the code to confirm.' }
  })

  on('ui.render', { component: 'AbovePrompt' }, async ($, e, next) => {
    if (e.props.hasSurvey) return next(e)
    const w = await read($, where)
    if (!w) return next(e)
    const { Box, Text, Button } = $.ui.resolve(e)
    // Registered last: this row is the band's bottom one, right above the prompt.
    return (
      <Box flexDirection="column">
        <Box key="target:row" flexWrap="wrap" columnGap={1}>
          <Text dimColor>TT ▸</Text>
          <Text>{`${short(w.profile ?? '?')} › ${short(w.org ?? 'no org')} › ${short(w.project ?? 'no project')}`}</Text>
          {w.want ? <Text color="warning">{`· your viewer: ${short(w.want)}`}</Text> : null}
          <Button key="target:change" hotkey="w" dimColor label="Change" onPress={() => openPane($)} />
        </Box>
        {await next(e)}
      </Box>
    ) as RenderElement
  })

  // The tree's picks (targetTree.tsx posts { pick, value }). Only these three sections; anything else is dropped.
  on('ui.message', { requestId: PANE }, async ($, e) => {
    const d = e.data as { pick?: unknown; value?: unknown } | null
    const v = typeof d?.value === 'string' ? d.value : undefined
    if (v === undefined) return {}
    if (d?.pick === 'account') await pickAccount($, v)
    else if (d?.pick === 'org') await pickOrg($, v)
    else if (d?.pick === 'project') await pickProject($, v)
    return {}
  })

  on('ui.render', { component: 'Pane', requestId: PANE }, async ($, e) => {
    const w = await read($, where)
    const ch = await read($, choices)
    const isAdding = await read($, adding)
    const p = await read($, login)
    // Lists read for another target (the model or a sign-in switched it since) are never offered: their ids belong there.
    const isStale = ch.for !== undefined && ch.for !== targetKey(w)
    const orgs = isStale ? [] : ch.orgs
    const projects = isStale ? [] : ch.projects
    // WorkOS's `current` stands in while the project config names no org (a broken login).
    const orgValue = (orgs.find(o => o.id === w?.orgId) ?? orgs.find(o => o.current))?.id
    const submitAdd = async (text: string) => {
      const a = addArgs(text)
      if (!a) return note($, 'Type your instance URL, then optionally a profile name.')
      await note($, await startSignIn($, a))
      await update($, adding, () => false)
    }

    const { Box, Text, Button, Link } = $.ui.resolve(e)
    const dot = (isOpen: boolean) => (isOpen ? '● ' : '  ')
    // A profile the MCP keeps for a tool of its own (the admin-org login /cloud-logs reads with) is no
    // place to work: reach that org through your own account's Org list. Shown only while bound to it.
    const isOffered = (name: string) => name === w?.profile || !w?.reserved.includes(name)
    const accounts = [...(w?.profile && !ch.profiles.some(a => a.name === w.profile) ? [{ name: w.profile, instance: '?' }] : []), ...ch.profiles].filter(a =>
      isOffered(a.name),
    )
    const accountLabel = (a: { name: string; instance: string }) => `${dot(ch.viewerProfiles.includes(a.name))}${short(a.name)} · ${short(a.instance)}`
    const orgLabel = (o: { id: string; name: string }) => `${dot(ch.viewerOrgs.includes(o.id))}${short(o.name)}`
    const projectLabel = (x: { name: string; label: string }) => `${short(x.label)}${x.name === w?.want ? ' ◂ your viewer' : ''}`
    const orgsEmptyText = isStale ? 'Reading the new target’s orgs… (r refreshes)' : (ch.orgsError ?? 'Loading orgs…')
    const projectsEmptyText = isStale ? '' : (ch.projectsError ?? 'No projects')
    const projectsNote = !isStale && ch.projectsNote ? <Text dimColor>{ch.projectsNote}</Text> : null

    const copy = (what: string, text: string) => async (press: UiPressArgument) => {
      const r = await $.ui.copy({ text, surface: press.surface })
      $.ui.toast(r.isCopied ? `Copied the ${what}.` : `Could not copy the ${what} (${r.reason}).`)
    }
    const isLive = p?.phase === 'starting' || p?.phase === 'code'
    const href = p?.url ? openable(p.url) : undefined
    const title = { starting: `Signing in${p?.profile ? ` to ${p.profile}` : ''}…`, code: 'Confirm this code in the browser', done: 'Signed in', failed: 'Sign-in failed' }
    const signIn = p ? (
      <Box flexDirection="column">
        <Text bold color={p.phase === 'failed' ? 'error' : p.phase === 'done' ? 'success' : undefined}>
          {title[p.phase]}
        </Text>
        {isLive && p.url ? (
          <Box flexWrap="wrap" columnGap={1}>
            <Text dimColor>Sign-in URL</Text>
            <Text>{p.url}</Text>
            <Button key="login:copy-url" label="Copy" onPress={copy('sign-in URL', p.url)} />
            {href ? <Link href={href} label="Open" /> : null}
          </Box>
        ) : null}
        {isLive && p.code ? (
          <Box flexWrap="wrap" columnGap={1}>
            <Text dimColor>Code</Text>
            <Text bold>{p.code}</Text>
            <Button key="login:copy-code" hotkey="c" label="Copy" onPress={copy('code', p.code)} />
          </Box>
        ) : null}
        {p.message ? <Text dimColor={p.phase !== 'failed'}>{p.message}</Text> : null}
      </Box>
    ) : null
    // A wide Close next to Refresh: the engine's own close mark is a single cell.
    const actions = (hint: string) => (
      <Box flexWrap="wrap" columnGap={1}>
        <Button key="target:refresh" hotkey="r" label="Refresh" onPress={() => load($)} />
        <Button key="target:close" hotkey="x" label="Close" onPress={() => $.ui.close({ id: PANE })} />
        <Text dimColor>{hint}</Text>
      </Box>
    )
    const tail = (
      <Box flexDirection="column">
        <Text dimColor>{`Changing the org moves login profile ${short(w?.profile ?? '?')}: other sessions on it too.`}</Text>
        {ch.note ? <Text color="error">{ch.note}</Text> : null}
      </Box>
    )

    // The terminal and the desktop draw the tree (targetTree.tsx): hover, click, ←→ open and close.
    if (e.surface === 'terminal' || e.surface === 'desktop') {
      const { Client, Input } = $.ui.resolve(e)
      const sections: TreeSection[] = [
        {
          id: 'account',
          title: 'Account',
          summary: w?.profile ? short(w.profile) : '?',
          items: [
            ...accounts.map(a => ({ value: a.name, label: accountLabel(a), isCurrent: a.name === w?.profile })),
            // The two cells the ● column takes in the other rows, so every item lines up.
            { value: '+add', label: '  Add platform account…', isCurrent: false },
          ],
          empty: '',
        },
        {
          id: 'org',
          title: 'Org',
          summary: w?.org ? short(w.org) : 'no org',
          items: orgs.map(o => ({ value: o.id, label: orgLabel(o), isCurrent: o.id === orgValue })),
          empty: orgsEmptyText,
        },
        {
          id: 'project',
          title: 'Project',
          summary: w?.project ? short(w.project) : 'no project',
          items: projects.map(x => ({ value: x.name, label: `  ${projectLabel(x)}`, isCurrent: x.name === w?.project })),
          empty: projectsEmptyText,
        },
      ]
      return (
        <Box flexDirection="column">
          {actions('click or ↑↓ →← ⏎')}
          {signIn}
          <Client key="target:tree" module="./targetTree.tsx" props={{ sections }} />
          {isAdding ? (
            <Box flexWrap="wrap" columnGap={1}>
              {/* No `value`: a redraw would reset the typing. */}
              <Input key="target:add" label="Instance URL " placeholder="app.example.com [profile name]" autoFocus onSubmit={submitAdd} />
              <Button key="target:add-cancel" label="Cancel" onPress={() => update($, adding, () => false)} />
            </Box>
          ) : null}
          {projectsNote}
          {tail}
        </Box>
      ) as RenderElement
    }

    // VS Code and mobile draw no Client: a clickable button per account, org and project.
    const mark = (isCurrent: boolean) => (isCurrent ? ' ◂' : '')
    return (
      <Box flexDirection="column">
        {actions('')}
        {signIn}
        <Text bold>Account</Text>
        {accounts.map(a => (
          <Button key={`target:account:${a.name}`} label={`${accountLabel(a)}${mark(a.name === w?.profile)}`} onPress={() => pickAccount($, a.name)} />
        ))}
        <Text dimColor>Add one with /tt-sign-in --url &lt;your instance URL&gt;.</Text>
        <Text bold>Org</Text>
        {orgs.length > 0
          ? orgs.map(o => <Button key={`target:org:${o.id}`} label={`${orgLabel(o)}${mark(o.id === orgValue)}`} onPress={() => pickOrg($, o.id)} />)
          : <Text dimColor>{orgsEmptyText}</Text>}
        <Text bold>Project</Text>
        {projects.length > 0
          ? projects.map(x => (
              <Button key={`target:project:${x.name}`} label={`${projectLabel(x)}${mark(x.name === w?.project)}`} onPress={() => pickProject($, x.name)} />
            ))
          : projectsEmptyText ? <Text dimColor>{projectsEmptyText}</Text> : null}
        {projectsNote}
        {tail}
      </Box>
    ) as RenderElement
  })
}

// /tt-ui-setup adds or prints commands/tt-ui-setup.md's allow blocks. The kit cannot read a markdown file
// (`claude plugin test` imports only the module's own .ts), so this check runs under plain node:
//   node packages/turbotwin-claude-plugin/ui/tests/tt-ui-setup.check.mjs
// It fails when the block misses a prefix or a read tool the hooks call themselves (the timer pauses
// without its rules), or allows a tool that changes something: a switch, a camera button, or a write
// the hooks send down the permission path with the person's consent. Allow rules cover Claude's own
// calls too, so a change stays behind the normal prompt.
import { readFileSync, readdirSync } from 'node:fs'
import { join } from 'node:path'
import { fileURLToPath } from 'node:url'

const ui = fileURLToPath(new URL('..', import.meta.url))
const md = readFileSync(join(ui, '..', 'commands', 'tt-ui-setup.md'), 'utf8')
// The first block is Reads, the second Everything (one rule per server, the user's explicit choice).
const [allow = [], everything = []] = [...md.matchAll(/```json\n([\s\S]*?)\n```/g)].map(m => JSON.parse(m[1]).permissions?.allow ?? [])
const PREFIXES = ['mcp__plugin_turbotwin_turbotwin__', 'mcp__turbotwin__']

const src = readdirSync(join(ui, 'hooks'), { recursive: true })
  .filter(f => /\.tsx?$/.test(f))
  .map(f => readFileSync(join(ui, 'hooks', f), 'utf8'))
  .join('\n')
const names = re => [...new Set([...src.matchAll(re)].map(m => m[1]))].sort()
// The hooks' own MCP calls: the tt()/mcp() shims and the camera buttons' cam().
const called = names(/\b(?:tt\(\$, |mcp\(call, |cam\()'([a-z_]+)'/g)
// Writes as tool calls carrying the press: write(toolCall, '<label>', '<tool>', ...).
const consented = names(/\bwrite\([^,]+, '[^']+', '([a-z_]+)'/g)
// Tools that change something: the camera buttons, the switches, the consented writes.
const changes = [...names(/\bcam\('([a-z_]+)'/g), ...called.filter(t => t.startsWith('switch_')), ...consented]
const reads = called.filter(t => !changes.includes(t))

const tools = [...new Set(allow.map(r => r.replace(/^mcp__(plugin_turbotwin_)?turbotwin__/, '')))].sort()
const problems = [
  ...PREFIXES.flatMap(p => tools.filter(t => !allow.includes(p + t)).map(t => `missing ${p}${t}`)),
  ...allow.filter(r => !PREFIXES.some(p => r.startsWith(p))).map(r => `unknown prefix: ${r}`),
  ...reads.filter(t => !tools.includes(t)).map(t => `the hooks read ${t}, which the block does not allow`),
  ...changes.filter(t => tools.includes(t)).map(t => `${t} changes something and must stay out (a rule would also let Claude call it unasked)`),
]
if (JSON.stringify(everything) !== JSON.stringify(PREFIXES.map(p => p.slice(0, -2)))) problems.push(`the Everything block must be exactly ${PREFIXES.map(p => p.slice(0, -2)).join(', ')}`)
if (reads.length < 8 || changes.length < 8) problems.push(`the source scan found too little (${reads.length} reads, ${changes.length} changes): fix its patterns`)
if (problems.length) {
  console.error(`tt-ui-setup.md:\n  ${problems.join('\n  ')}`)
  process.exit(1)
}
console.log(`tt-ui-setup.md: ${allow.length} rules, ${tools.length} tools x ${PREFIXES.length} prefixes; covers ${reads.length} hook reads, leaves out ${changes.join(', ')}`)

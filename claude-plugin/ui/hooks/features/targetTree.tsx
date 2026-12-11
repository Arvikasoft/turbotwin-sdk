import type { ClientKeyEvent, ClientModule } from 'claude-code'

// The target pane's surface module: the account, org and project lists as one tree. Click or →
// opens a section, ← or a second click closes it, ↑↓ move without opening, Enter picks. Every row
// is the engine's own Button, so the engine hit-tests the clicks and inverts the row under the
// pointer (no pointer arithmetic here). A pick posts { pick, value } to target.tsx, which switches.

export type TreeItem = { value: string; label: string; isCurrent: boolean }
export type TreeSection = { id: string; title: string; summary: string; items: TreeItem[]; empty: string }
export type TreeProps = { sections: TreeSection[] }

type Row =
  | { kind: 'head'; section: TreeSection; id: string }
  | { kind: 'item'; section: TreeSection; item: TreeItem; id: string }
  | { kind: 'note'; text: string; id: string }
// The cursor is a row id, not an index: opening a section moves every row under it.
type State = { open: string | null; cursor: string }

// After a pick the next section opens: an account shows its orgs, an org its projects.
const NEXT: Record<string, string | null> = { account: 'org', org: 'project', project: null }

const TargetTree: ClientModule<TreeProps, State> = (props, surface) => {
  const { Box, Text, Button } = surface.elements
  const st: State = surface.state ?? { open: null, cursor: 'head:account' }
  const rows: Row[] = props.sections.flatMap(section => {
    const head: Row = { kind: 'head', section, id: `head:${section.id}` }
    if (st.open !== section.id) return [head]
    const items: Row[] = section.items.map(item => ({ kind: 'item', section, item, id: `item:${section.id}:${item.value}` }))
    return [head, ...(items.length ? items : [{ kind: 'note' as const, text: section.empty, id: `note:${section.id}` }])]
  })
  const at = Math.max(0, rows.findIndex(r => r.id === st.cursor))
  const set = (next: Partial<State>) => surface.setState({ ...st, ...next })
  const headId = (sectionId: string) => `head:${sectionId}`

  // ↑↓ walk the rows a person can act on; a note is skipped.
  const step = (by: 1 | -1) => {
    for (let i = at + by; i >= 0 && i < rows.length; i += by) {
      if (rows[i]?.kind !== 'note') return set({ cursor: rows[i]!.id })
    }
  }
  const act = (row: Row | undefined) => {
    if (!row || row.kind === 'note') return
    if (row.kind === 'head') return set({ open: st.open === row.section.id ? null : row.section.id, cursor: row.id })
    surface.post({ pick: row.section.id, value: row.item.value })
    const next = row.item.value === '+add' ? null : NEXT[row.section.id] ?? null
    set({ open: next, cursor: headId(next ?? row.section.id) })
  }

  surface.onKey((k: ClientKeyEvent) => {
    const row = rows[at]
    if (k.key === 'up') step(-1)
    else if (k.key === 'down') step(1)
    else if (k.key === 'return' || k.key === ' ') act(row)
    else if (k.key === 'right' && row?.kind === 'head') {
      // Closed: open it. Open: step into its first item.
      if (st.open !== row.section.id) set({ open: row.section.id })
      else step(1)
    } else if (k.key === 'left' && row && row.kind !== 'note') {
      const sectionId = row.section.id
      if (row.kind === 'item' || st.open === sectionId) set({ open: null, cursor: headId(sectionId) })
    }
  })

  // One row each: a label longer than the region would wrap onto a second row.
  const fit = (s: string) => (surface.columns > 1 && s.length > surface.columns ? `${s.slice(0, surface.columns - 1)}…` : s)
  return (
    <Box flexDirection="column">
      {rows.map((row, i) => {
        // The keyboard's row carries the › mark; the engine inverts the pointer's.
        const mark = i === at ? '›' : ' '
        if (row.kind === 'note') return <Text key={row.id} dimColor wrap="truncate-end">{`    ${row.text}`}</Text>
        const label =
          row.kind === 'head'
            ? `${mark}${st.open === row.section.id ? '▾' : '▸'} ${row.section.title.padEnd(8)}${st.open === row.section.id ? '' : row.section.summary}`
            : `${mark}   ${row.item.label}${row.item.isCurrent ? ' ◂' : ''}`
        return <Button key={row.id} plain dimColor={row.kind === 'item' && !row.item.isCurrent} label={fit(label)} onPress={() => act(row)} />
      })}
    </Box>
  )
}

export default TargetTree

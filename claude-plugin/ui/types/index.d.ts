/** The user's own open viewer: the presence the camera buttons target, and what it focuses. */
export type OwnView = { presenceId: string; twinId: string | null; selected: string[]; tab: string | null }

/** Where Claude works: this session's login profile (platform account), org and project. `want` is the project the user's viewer is in, when it differs. */
/** `reserved`: login profiles the MCP keeps for a tool of its own (get_connection_status.reservedProfiles), never offered as an account. */
export type Where = { profile: string | null; orgId: string | null; org: string | null; project: string | null; want: string | null; reserved: string[] }

/** The target pane's lists, read on a person's action: saved login profiles, the user's orgs and projects, and where their viewers are open (the ● dots). */
export type Choices = {
  profiles: Array<{ name: string; instance: string }>
  orgs: Array<{ id: string; name: string; current: boolean }>
  orgsError?: string
  projects: Array<{ name: string; label: string }>
  projectsError?: string
  /** The MCP's warning that the project list is partial. */
  projectsNote?: string
  /** The target (`profile|orgId`) the orgs and projects were read for. */
  for?: string
  viewerProfiles: string[]
  viewerOrgs: string[]
  note?: string
}

/** An edit made in this session, undoable by its id (edit_journal / undo_edit). */
export type SessionEdit = { id: string; twinId: string | null; summary: string; isUndone: boolean }

/** A device-code sign-in in progress (the login run /tt-login uses). */
export type LoginProgress = { phase: 'starting' | 'code' | 'done' | 'failed'; profile?: string; url?: string; code?: string; message?: string }

declare module 'claude-code' {
  interface PluginState {
    turbotwin: {
      /** status: the MCP's `actions` already toasted this session (one toast each, also across a hot reload). */
      actionsSeen: string[]

      /** viewer: the user's own viewer; null while no client of theirs is open (then no camera button shows). */
      view: OwnView | null
      /** viewer: twin ids the model's TurboTwin tool calls named since the last prompt. */
      turnTwins: string[]

      /** target: the band's account › org › project; null while the MCP does not answer. */
      where: Where | null
      /** target: the pane's lists, filled on open, Refresh, a successful switch or a sign-in. */
      choices: Choices
      /** target: the add-account form is open (a Select reverts to its value on the next draw, so the mode lives here). */
      adding: boolean

      /** guards: reducer names get_reducer_info answered this session (call_reducer passes for these). */
      reducerInfoSeen: string[]

      /** alerts: ids of events not acknowledged yet, newest first. */
      alertUnacked: string[]

      /** edits: this session's edits by the user, newest first. */
      sessionEdits: SessionEdit[]
      /** edits: per core database, the newest edit id when this session first read its journal (edits above it are this session's). */
      editsSince: Record<string, string>

      /** telemetry: stream names /tt-watch follows (a stream_id repeats across the typed telemetry tables; a name does not). */
      watched: string[]
      /** telemetry: the latest samples per watched stream name, oldest first, for the sparklines. */
      samples: Record<string, number[]>

      /** target: the sign-in in progress; null when none runs. */
      login: LoginProgress | null
    }
  }
}

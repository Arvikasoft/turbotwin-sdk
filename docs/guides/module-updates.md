# Module Updates

Module updates are how new backend features reach your projects. When the TurboTwin platform ships new functionality, each organization's modules (core, telemetry, simulator, etc.) need to be republished with the new WASM binaries. This guide covers how updates flow, the **update policy** that decides whether a project rides the latest version or holds back, and how org admins approve or automate updates.

## How Updates Flow

```mermaid
flowchart LR
    A[TurboTwin Platform<br/>publishes new WASM] --> B[Org sees<br/>available updates]
    B --> C{Update policy}
    C -->|Ride latest| D[Pending list]
    C -->|Hold| E[Held back]
    D --> F{Auto-apply?}
    F -->|On| G[Republished<br/>automatically]
    F -->|Off| H[Admin clicks<br/>Update All]
    E --> I[Admin updates<br/>per-row when ready]
```

1. The TurboTwin platform team ships new module code; CI publishes the new WASM.
2. Each org sees available updates in the **Operations** page of the webclient.
3. How each update is handled depends on the project's **update policy** (below):
   a module set to **ride latest** lands in the **Pending** list; one set to **hold**
   lands in **Held back**.
4. Pending updates are either applied **automatically** (if the org has turned on
   auto-apply) or wait for an OrgAdmin to click **Update All**. Held-back updates
   always wait for a deliberate per-row action.
5. Each module is republished individually — most complete in a few seconds; modules
   with temporal storage (core, telemetry) can take 30–60+ seconds.

!!! note "Who can change policy and approve updates?"
    Only users with the **OrgAdmin** role can set update policy or approve module
    updates. OrgViewers and Members can see what's available but cannot trigger
    anything.

## Update policy: ride latest, hold, or inherit

Every project has an **update policy** that decides how its module updates are routed.
This replaces the old single "Automatic module updates" on/off toggle with a clearer
three-way choice that also inherits a sensible default.

| Policy | Meaning | Where updates land |
|--------|---------|--------------------|
| **Auto — ride latest** | The project always takes the newest published module version. | **Pending** (then auto-applied, or approved with Update All) |
| **Manual — hold** | The project stays on its current versions until you deliberately update it. | **Held back** (per-row Update only) |
| **Inherit (org default)** | Defer to the organization's default policy. | Whatever the org default resolves to |

**Inheritance cascade (most specific wins):**

```
Project policy  →  Org default  →  Platform default (Auto)
```

A project set to **Inherit** uses the **org default**; if the org default is *also*
Inherit, it falls through to the platform default (**Auto / ride latest**). So a
brand-new project rides the latest version unless you or your org admin says otherwise.

!!! info "Ride latest ≠ updates with no clicks"
    "Auto — ride latest" controls *which list* an update lands in (Pending, not
    Held back). It does **not**, on its own, mean updates install without anyone
    clicking. Whether pending updates are republished automatically is a separate,
    org-wide **auto-apply** switch (below). With auto-apply off — the default — a
    ride-latest project's updates still wait in **Pending** for an OrgAdmin to click
    **Update All**. Turning auto-apply on is what makes updates fully hands-off.

### Setting a project's policy

1. Go to **Projects** and click a project to open its detail panel.
2. Switch to the **Module Deployments** tab.
3. Use the **Module update policy** dropdown:
   - **Inherit (org default)** — follow the org default (the default for every project).
   - **Auto — ride latest** — always take the newest version.
   - **Manual — hold** — freeze on the current versions.

```mermaid
flowchart TD
    A[Projects Page] --> B[Click project]
    B --> C[Module Deployments tab]
    C --> D[Module update policy dropdown]
    D -->|Manual — hold| E[Project frozen<br/>updates go to Held back]
    D -->|Auto — ride latest| F[Project rides latest<br/>updates go to Pending]
    D -->|Inherit| G[Follows org default]
```

When a project is held (Manual, or Inherit resolving to a held default):

- New module updates for it appear in Operations with a 🔒 icon and a **Held back**
  status — they are *not* included in **Update All**.
- The project's current modules keep running unchanged.
- An alert on the Module Deployments tab shows how many modules are behind.

### Org-wide defaults and auto-apply

OrgAdmins manage org-wide behavior from **Operations → Module Updates**. Three controls
live there (hidden for the platform-admin org):

| Control | What it does |
|---------|--------------|
| **Project module update default** | The default policy for projects set to **Inherit**. Options: *Platform default (Auto)*, *Auto — ride latest*, *Manual — hold*. Individual projects can still override on their Module Deployments tab. |
| **Auto-apply project module updates** | When **on**, "ride latest" projects republish automatically as soon as a new version is available — no clicking **Update All**. When **off** (default), today's pending/approve behavior is kept. |
| **Auto-apply org module updates** | When **on**, the org's *shared* modules (org, multiplayer, assets, agents) republish automatically. Project modules are unaffected by this one. |

!!! warning "Roll out auto-apply as a canary"
    Auto-apply means a platform update can republish your modules without a human in
    the loop. That is convenient for rolling dev environments but risky for production.
    Both auto-apply switches default to **off**. When you enable them, do it for **one
    project's org first**, verify it behaves, then widen. You can always set
    client-facing or production projects to **Manual — hold** so they opt out
    regardless of the org default.

## The Operations page

Navigate to **Operations → Module Updates** to see the status of your org's modules.
Pending updates (ride-latest) and held-back updates (held) appear in a single table, so
you have one place to see everything that's behind.

| Element | Meaning |
|---------|---------|
| **Update All** button | Approves and republishes every row with **Pending** status. Held-back rows are never touched. |
| 🔒 **Lock icon** on a row | That project is holding back (Manual policy, or an Inherit project resolving to a held default). The row has its own per-row **Update** button. |
| **Held back** status | Held module — use the row's **Update** button to republish just that one. |
| **Pending** status | Will be republished on the next **Update All** (or automatically, if auto-apply is on). |
| **Updated** / **Failed** status | Shown after a republish attempt. Failed rows become clickable — tap the status chip for the full error text plus a **Copy Raw** button. |
| Per-row **Retry** button | Shown next to a failed row. Republishes *just that database*. No data wiped. |
| Per-row **Clear & Republish** | Shown next to a failed row. Wipes that database and republishes. Destructive. Not offered when the error starts with *published (the new version is live), but* or with *publish was acknowledged after a retry, but*: the new version is already running there, or may be, and **Retry** completes the update. If **Retry** keeps failing with the same error, ask a platform admin. |

!!! danger "Clear & Republish is destructive"
    Clear & Republish deletes all twin data, telemetry, relationships, and other module
    data in the chosen database. It cannot be undone. Only use it when a normal update
    fails due to an incompatible schema migration.

Per-row actions only affect the database on that row. Other modules — even other failed
ones — are never touched.

## Version Column

The **Module Deployments** tab on any project shows a **Version** column for each module:

| Display | Meaning |
|---------|---------|
| `v9` (muted) | Module is on the latest version — nothing to do. |
| `v7 → v9` (arrow, latest in green) | Module is behind. Update from the Operations page. |
| `—` | Version info not yet loaded. Refreshes automatically when you open the tab. |

The count in the "X modules behind latest version" alert at the top of the tab matches
the number of rows showing a `→`.

## Updating a held-back project

When you're ready to update a project that's holding back (e.g., after verifying the new
version works on a dev project), you have two options:

**Option 1 — Per-module (recommended)**

1. Go to **Operations → Module Updates**.
2. Find the locked row (🔒 icon, **Held back** status).
3. Click the row's **Update** button.

Only that one module is republished. Other held modules in the same project, or other
held projects, are not affected.

**Option 2 — Switch the policy to ride latest**

Set the project's **Module update policy** to **Auto — ride latest** (or **Inherit** if
the org default is Auto). Held-back updates for that project move into the main pending
list, and the next **Update All** (or auto-apply) republishes them. The TurboTwin
platform is also asked for a fresh state check, so the count reflects any new versions
published while the project was held.

### Recommended setup

| Project Type | Suggested policy |
|--------------|------------------|
| Dev / sandbox projects | **Auto — ride latest** (or Inherit, with an Auto org default) — stay on latest |
| Client demo projects | **Manual — hold** — pin to a verified version, update during a maintenance window |
| Production projects | **Manual — hold** — update during scheduled maintenance windows |

For a fully hands-off dev org, set the org default to **Auto** and turn on
**Auto-apply project module updates** — but only after canarying it, and keep production
projects on **Manual — hold** so they never auto-update.

## Troubleshooting

### The page shows a "schema mismatch" banner

This happens when the webclient is briefly ahead of an org module's deployed schema
(a new platform release whose module update hasn't been applied yet). The banner is
non-blocking and names the affected tables: only the out-of-sync tables are held back —
the rest of the page keeps working — so you can usually carry on while you recover. For
an **OrgAdmin** the banner includes a recovery button that pushes the pending module
update directly, even when the normal Operations table can't render. Click it, wait for
the republish (~90s per module), then reload. You don't need to be a platform admin to
recover.

### Update failed with a migration error

If a row's status shows a failure with a schema migration error (e.g., "cannot reorder
columns" or "cannot drop table with rows"), the new module has incompatible schema
changes for your existing data. You have three options:

1. **Retry** — if the failure looked transient (server hiccup, temporary lock), the
   per-row Retry button re-attempts a normal publish on just that database.
2. **Wait for a patch** — sometimes the platform team will ship a follow-up update that
   handles the migration.
3. **Clear & Republish** — if you can tolerate losing data in that one database, the
   per-row Clear & Republish button publishes the new version fresh.

Contact the TurboTwin team if you're unsure which path to take.

### Update is stuck / timed out

Module updates have a 90-second timeout per attempt. Large modules (core, telemetry) can
legitimately take this long because the server rebuilds temporal indexes. While a database is
electing a leader or starting, the update is retried for up to a minute before it reports a
failure; a Clear & Republish is sent once and is not retried. If the webclient shows a spinner
for more than a few minutes, refresh the page — the update likely completed on the server.

### The Module Deployments tab shows a project as held but I know updates exist

Open the project's **Module Deployments** tab again — it triggers a fresh check against
the platform (throttled to once every 30 seconds). The **Version** column and the alert
count will update to reflect what's actually available.

### I don't see the update policy dropdown

The **Module update policy** dropdown and the org-wide controls on Operations only appear
for OrgAdmins. If you're logged in as an OrgViewer or Member, contact an org admin.

## Related

- [Getting Access](../getting-access.md) — roles and how to request OrgAdmin
- [Authentication](../authentication.md) — how admin credentials work
- [App Distribution Guide](../launcher/distribution-guide.md) — pinning the desktop/Unreal client per project (a separate, independently-versioned artifact)

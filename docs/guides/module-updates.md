# Module updates

Open **Operations → Module Updates** to see which databases have a new
module version. Each module updates independently. **OrgAdmins** control
updates and policies. OrgViewers and Members can check availability.

Two settings determine what happens when TurboTwin publishes a new version.
The project policy decides which updates enter **Pending**. The organization's
auto-apply switch decides whether those updates need approval.

## How updates flow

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

Most modules republish in seconds. Core and Telemetry may need 30–60
seconds or more to rebuild temporal indexes.

## Update policy: ride latest, hold, or inherit

| Policy | What happens when a new version is available |
|---|---|
| **Auto — ride latest** | The update enters **Pending**. By default an administrator must approve it with **Update All**. |
| **Manual — hold** | The current version keeps running. The update enters **Held back** until you update that specific row or change the policy. |
| **Inherit (org default)** | The project follows the organization default. If that also inherits, the platform default is **Auto — ride latest**. |

### Setting a project's policy

1. Open **Projects** and select the project.
2. Open **Module Deployments**.
3. Set **Module update policy**. New projects start on **Inherit (org default)**.

For example, use **Auto — ride latest** on a development project. Keep
demo and production projects on **Manual — hold** until you've tested
the update and scheduled a maintenance window.

### Org-wide defaults and auto-apply

Open **Operations → Module Updates** as an OrgAdmin. The following controls
are hidden in the platform administration organization.

| Control | Scope |
|---|---|
| **Project module update default** | Projects set to **Inherit**. Choose **Platform default (Auto)**, **Auto — ride latest** or **Manual — hold**. |
| **Auto-apply project module updates** | Automatically republishes pending project modules. Held projects stay on their current versions. |
| **Auto-apply org module updates** | Automatically republishes shared modules such as org, multiplayer, assets and agents. This switch operates independently of project policies. |

!!! warning "Test automatic updates in a development organization first"
    Both switches start off. Turning one on allows modules in its scope
    to update without approval. Check every affected project before you
    enable it. A project hold covers its project modules only.

## The Operations page

The table lists pending and held updates together. **Update All** applies
every pending row. Actions on a single row affect only that database.

| Status | What to do |
|---|---|
| **Pending** | Choose **Update All** or wait for auto-apply if enabled. |
| **Held back** (lock icon) | Choose **Update** on the row when you're ready. **Update All** skips it. |
| **Updated** | The module is running the new version. |
| **Failed** | Open the status to see the full error. Use **Copy Raw** to share it. **Retry** repeats the update without clearing data. |

!!! danger "Clear & Republish is destructive"
    Clear & Republish deletes all twin data, telemetry, relationships, and other module
    data in the chosen database. It cannot be undone. Only use it when a normal update
    fails due to an incompatible schema migration.

If an error starts with *published (the new version is live), but* or
*publish was acknowledged after a retry, but*, the new module may
already be running. **Clear & Republish** is unavailable. Use **Retry**
to finish the update. If the error repeats, contact a platform administrator.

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

To update **one module**, open **Operations → Module Updates**. Find the
locked **Held back** row and click **Update**. The project keeps its policy.

To resume **all updates** for that project, switch to **Auto — ride latest**
or inherit an Auto default. TurboTwin checks for new versions. Outstanding
updates move to **Pending** for the next **Update All** or auto-apply.

## Troubleshooting

### The page shows a "schema mismatch" banner

The web client expects a newer schema than the organization module
currently provides. The affected tables pause while the rest of the page
continues working. An OrgAdmin can use the banner's recovery button even
if the Operations table won't load. Wait for the update (about 90 seconds
per module), then reload the page.

### Update failed with a migration error

Open **Failed** for details. Errors such as “cannot reorder columns” or
“cannot drop table with rows” can mean the new schema is incompatible
with existing data.

- For a temporary lock or server error, choose **Retry**.
- To preserve the data, contact the TurboTwin team about a migration patch.
- Only consider **Clear & Republish** if you can permanently lose everything in that database.

### An update timed out

Each attempt has a 90-second timeout. Core and Telemetry can take that
long while rebuilding temporal indexes. During startup or leader election,
the platform retries for up to a minute. It sends a destructive
**Clear & Republish** request only once.

If the spinner lasts several minutes, refresh to check whether the
server finished.

### The version count looks stale

Reopen **Module Deployments** to check for new versions. The tab requests
a fresh check at most once every 30 seconds.

### I can't find the policy controls

Only OrgAdmins see **Module update policy** and the organization-wide
settings in **Operations**. Ask your organization administrator for help.

## Related

- [Getting Access](../getting-access.md) — roles and how to request OrgAdmin
- [Authentication](../authentication.md) — how admin credentials work
- [App Distribution Guide](../launcher/distribution-guide.md) — pinning the desktop/Unreal client per project (a separate, independently-versioned artifact)

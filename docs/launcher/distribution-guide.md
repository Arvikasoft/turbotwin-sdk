# App Distribution Guide

Distribute desktop applications (Unreal Engine, Unity, or any packaged app) to your organization's users through the TurboTwin Launcher.

## Overview

The TurboTwin Launcher is a distribution system built on SpacetimeDB. Admins upload application builds, and users install and launch them from the web UI. A native helper app on each user's machine handles the actual file downloads and process launching.

**Architecture:**

```
Web UI (Browser) ──reducers──→ SpacetimeDB Launcher Module ──subscriptions──→ Native Helper App
       ↑                                                                           │
       └──────────────── progress updates via SpacetimeDB ←────────────────────────┘
```

The browser never touches the filesystem directly. All file operations (download, install, launch, uninstall) are queued as commands in SpacetimeDB and executed by the native helper app running on the user's machine.

## Prerequisites

Before you begin:

1. **TurboTwin account** with **Admin** role in your organization (required to create apps and upload versions)
2. **Native helper app installed** -- the web UI prompts first-time users to download and run `turbotwin-launcher.exe`, which self-installs to `Documents\TurboTwin\` and registers the `turbotwin://` protocol handler
3. **Your app packaged as a directory** -- for Unreal Engine, this is the output of `Package Project` (the folder containing your `.exe` and all supporting files)

## Creating an App

### Via the Web UI

1. In the TurboTwin web client, click the launcher button (the rocket icon) in the top bar
2. Click **Create App**
3. Fill in the app details:

| Field | Description | Example |
|-------|-------------|---------|
| **App ID** | Unique slug identifier (lowercase, hyphens) | `factory-viewer` |
| **Display Name** | Human-readable name shown to users | `Factory Viewer` |
| **Description** | What the app does | `3D visualization of the factory floor` |
| **Platform** | Target OS | `Windows` |
| **App Type** | Category of application | `UnrealApp`, `UnityApp`, or `Generic` |
| **Distribution Mode** | How files are organized | `Monolithic` (single directory) |
| **Executable Path** | Relative path to the main `.exe` within the build directory | `FactoryViewer.exe` (leave blank for auto-detect) |

### Org-Scoped vs Platform Apps

| Scope | Who can create | Who can see | Use case |
|-------|---------------|-------------|----------|
| **Org apps** | Org Admins | Users in that org | Internal tools for your team |
| **Platform apps** | Platform Admins, and members of the platform admin organization | All users across all orgs | One client for every organization on a platform account |

Most apps are org-scoped. A platform app is the right shape when every
organization on your platform account runs the same client and the per-site
content comes from elsewhere, for example a level pak published per
organization (see the Unreal plugin's level paks guide).

**Maintainer organizations.** A platform app can list the organizations that
maintain it. An **Admin** of a listed organization can change the app's
channel arguments and upload versions, and an **Uploader** token of that
organization can upload versions, without anyone being a Platform Admin.
Members of the platform admin organization can create platform apps, maintain
them and edit the maintainer list; a Platform Admin can do all of that for any
app. The list is edited from the platform launcher page; in your own
organization's launcher page a platform app your organization maintains shows
a "Maintained by your organization" badge with the upload and edit actions
enabled.

**Pins on a platform app.** Any organization Admin can pin their own projects
to a version of a platform app, maintainer or not. A pin set by an
organization applies to that organization's project only.

### Auto-Detect Executable

If you leave **Executable Path** blank, the launcher automatically finds the main executable when launching. It searches in this order:

1. Root directory of the install
2. `Binaries/Win64/`
3. `Binaries/Win64/Shipping/`

It excludes common non-main executables (CrashReporter, UnrealEditor, ShaderCompileWorker) and prefers shorter filenames closer to root. This works well for standard Unreal Engine packaged builds.

## Uploading a Version

Every app version goes through a lifecycle: **Draft** (uploading/editing) then **Published** (visible to users).

### Via the Web UI

1. Open the launcher (the rocket button in the top bar), find your app
2. Click **Upload Version**
3. The web UI sends a command to your native helper app, which opens a folder picker
4. Select the build directory (e.g., the Unreal `WindowsNoEditor` output folder)
5. The helper uploads files with chunked transfer and deduplication -- only new or changed chunks are sent
6. Progress is displayed in the web UI in real time

### Via the CLI

For scripted or CI/CD workflows, use the helper binary directly:

```bash
# First time: authenticate (opens browser for OIDC login)
turbotwin-launcher login --token <token-from-web-ui>

# Upload a build directory as a new version
turbotwin-launcher upload --app-id factory-viewer --channel dev --path ./build/WindowsNoEditor
```

The upload process:

1. Scans the directory and computes BLAKE3 hashes for each file chunk
2. Checks which chunks already exist in the store (deduplication)
3. Uploads only new chunks
4. Registers file metadata and finalizes the version

### Uploads Survive a Dropped Connection

A long upload hashes the build first, registers its files, then sends the
chunks. If the connection to TurboTwin drops in any of those steps, the
launcher reconnects and continues from what the server already holds, up to
twenty times per upload, so a reset during a multi-minute hash does not start
the upload over. If it gives up, the error names the step, and a rerun of the
same upload reuses the chunks already stored.

### Chunked Upload and Deduplication

Files are split into chunks and content-addressed by BLAKE3 hash. If you upload a new version where 90% of the files are unchanged from the previous version, only the 10% that changed is actually transferred. This makes incremental updates fast even for large Unreal builds (often 5-20 GB).

### Release Channels

Each version is assigned to a release channel:

| Channel | UI label | Purpose |
|---------|----------|---------|
| `dev` | Dev | Development and testing builds — usually auto-updating |
| `beta` | Testing | Pre-release builds for wider testing |
| `stable` | Stable | Production-ready builds — usually pinned to a known-good version |

You set the channel when creating a version. You can change it later (while the version is still in Draft status) via the web UI or the `UpdateVersion` reducer.

### Publishing a Version

After upload completes, the version is in **Draft** status. To make it available to users:

1. Open the launcher (the rocket button in the top bar), find the app version
2. Click **Publish**

Publishing sets the version as the current release for its channel. Users on that channel will see it as an available update.

To roll back, **Unpublish** a version to revert it to Draft. The channel automatically falls back to the latest remaining published version.

### Per-Channel Configuration

Each channel can be configured independently per app — different launch arguments, different pinned versions, even a different display name. This lets one packaged binary target multiple environments (e.g. the same `MyApp.exe` running against `myapp-sandbox` on Dev and `myapp-demo` on Stable).

From the **Launcher page**, click the pencil icon to edit an app. In the **Per-Channel Launch Configuration** section you'll see three blocks — **Dev**, **Stable**, and a collapsible **Testing** — each with:

- **Display name** (optional) — override the channel label shown to users
- **Project** — dropdown of your org's projects. Selecting one auto-adds `-TurboTwinProject=<name>` to the launch args. Select `None` to omit it; a packaged TurboTwin app launched without a project arg shows its project selector at login.
- **Pinned version** — dropdown of published versions (from any channel). This is the **channel-wide** pin. See [Version Pinning](#version-pinning) below.
- **Project pin** — an optional **per-project** override on top of the channel pin, keyed off the channel's selected **Project**: *Follow channel* / *Hold* / *Pin v{N}*. See [Per-project version pins](#per-project-version-pins) below.
- **Extra launch args** — any additional arguments. Keep it empty unless you need non-project overrides.

Leave a channel's fields blank to not configure it — users won't see it in the dropdown.

### Version Pinning

Each channel independently pins a specific `AppVersion` as its "current" release. The **Pinned version** dropdown offers two modes:

**Latest (auto-update)** — whenever a new version is published to this channel, the pin automatically advances. Good for Dev where you want users always on the newest build.

**Pinned to v{N}** — the channel stays frozen at version N regardless of new publishes. Good for Stable when a specific build has been validated for production/demo use.

Typical setup for the dev/demo split:

- **Dev** → **Latest (auto-update)** + `Project: myapp-sandbox`
- **Stable** → **Pinned to v7** (a known-good build) + `Project: myapp-demo`

When you ship v8 → v9 → v10 on Dev, the Stable channel stays on v7. Switch Stable's pin to v10 when you've validated it.

### Per-Project Version Pins

The channel pin above moves the version for *everyone* on that channel. A **project pin**
goes one level finer: it holds or hard-pins the version for a **single project** — the
one a channel targets via its **Project** dropdown (`-TurboTwinProject=`) — while the
channel keeps advancing for every other project.

This is the "frozen prod scene" story at project granularity. A customer can run a rolling
**dev** project and a frozen **prod** project off the *same* channel and binary, with prod
held on a validated build.

In the channel's configuration block, the **Project pin** selector offers three modes:

| Mode | Effect |
|------|--------|
| **Follow channel** (default) | No override — the project uses the channel's pinned version. Inherits future channel advances. |
| **Hold** | Freezes the project on the version the channel is currently pinned to. The channel can advance; this project stays put until you change the pin. |
| **Pin v{N}** | Hard-pins the project to a specific published version `N`, regardless of the channel. |

The launcher resolves the version a user gets in this order: **project pin → channel
pinned version → latest**. So a project pin always wins; with no project pin, the channel
pin applies as before.

!!! note "Pins are independent of disk installs"
    Changing a project pin only changes *which version is selected* for that project's
    launches. Each distinct version still installs into its own folder and shares unchanged
    files via hardlinks (see [Multi-Version Installs](#multi-version-installs)), so holding
    a project on an older version costs no extra disk.

### Multi-Version Installs

Each pinned version installs into its own folder on the user's disk:

```
Apps/MyApp-Sandbox/
  v7/   ← Stable channel's pinned version
  v8/   ← Dev channel's pinned version
```

The launcher hardlinks unchanged files between version folders, so having two channels installed doesn't double the disk usage — typical overhead is 5–10% for the files that actually differ. Launching from each folder spawns that specific build.

!!! note "Cross-channel version pinning"
    A channel can pin to a version originally published under a different channel. In the dropdown, each version shows its origin in parentheses: `v8 (Dev) ✓`. Pinning Stable to a Dev-published version is common when you want to promote a build without re-uploading.

## Distributing to Users

### Who Sees What

- Users with **User** or **Admin** role in an org see all org-scoped apps for that org
- **Platform apps** are visible to all authenticated users across all orgs
- Visibility is automatic -- no per-user assignment needed

### User Install Flow

1. User navigates to the **Launcher** page in the TurboTwin web client
2. Available apps are listed
3. User selects a **Channel** from the dropdown on the app's detail pane (Dev / Testing / Stable — whichever the admin has configured)
4. User clicks **Install** — the web UI sends a download command via SpacetimeDB to the user's native helper
5. The helper downloads, verifies, and installs the app to `Documents\TurboTwin\Apps\{app-id}\v{version-id}\`
6. Progress bar is shown in the web UI during download
7. Once installed, the user clicks **Launch** to start the app natively
8. The channel's pinned version determines which `-TurboTwinProject=...` and other launch args are applied — the launcher handles this automatically

Users can switch between channels at any time. Each channel's install is independent — switching from Stable to Dev won't uninstall Stable, and launching Dev will start the Dev-pinned version with Dev's configured args. Disk usage is shared across channels via hardlinks on unchanged files.

### Updates

When a new version is pinned to the user's selected channel (either automatically via **Latest** mode or manually by an admin), users see an **Update** button. The update uses chunked/deduplicated download and hardlink-seeded delta patching — only changed chunks are fetched, typically 5–10% of the full build for an incremental update.

### Staying Signed In

The helper keeps its own sign-in and renews it in the background. A dropped network, a laptop waking from sleep, or a brief outage of the sign-in service does not stop it: it keeps running and retries (after a minute, then up to every 5 minutes) until the renewal succeeds. It exits when the sign-in service rejects its session, for example because the session was revoked or has expired; a firewall or proxy that blocks the renewal with an access error can end it the same way. Switching organizations asks for a browser sign-in whenever the renewal fails. Start it again from the **Launcher** page and sign in.

### Additional Actions

| Action | Description |
|--------|-------------|
| **Sync** | Check for updates and download if available |
| **Verify** | Check file integrity of an installed app |
| **Open Folder** | Open the install directory in the file explorer |
| **Uninstall** | Remove the app from the local machine |

## CLI Reference

The `turbotwin-launcher` binary supports both interactive (protocol-launched) and headless (CLI) usage.

### Authentication

```bash
# Login with a token obtained from the web UI
turbotwin-launcher login --token <jwt-token>

# Check authentication status
turbotwin-launcher status

# Clear stored credentials
turbotwin-launcher logout
```

Credentials are stored securely in the system keyring.

### Upload

```bash
# Upload a build directory as a new app version (uses stored credentials)
turbotwin-launcher upload --app-id <id> --channel <dev|beta|stable> --path <build-dir>

# Upload with explicit token (for CI/automation)
turbotwin-launcher upload --app-id <id> --channel <dev|beta|stable> --path <build-dir> --token <jwt>
```

### Download and Launch

```bash
# Download a specific version
turbotwin-launcher download --app-id <id> --path <install-dir>

# Launch an installed app (auto-detects executable)
turbotwin-launcher launch --app-id <id> --path <install-dir>

# Launch with explicit executable
turbotwin-launcher launch --app-id <id> --path <install-dir> --exe MyGame.exe
```

### Other Commands

```bash
# Start the command loop (normally launched by the browser via turbotwin:// protocol)
turbotwin-launcher protocol "turbotwin://start?stdb_url=...&org_id=..."

# Register the turbotwin:// protocol handler
turbotwin-launcher register

# Sync local installations with the server
turbotwin-launcher sync
```

## CI/CD Integration

Automate builds and uploads in your CI pipeline using a CI upload token (a 90-day service token you renew yourself; see Token Management below).

### Generate a CI Token

1. Go to the **Launcher** page in the web client
2. Find your app card and click **CI Upload**
3. Enter a name for the token (e.g., "GitHub Actions - Factory Viewer")
4. Click **Generate Token**
5. Copy the pre-built CLI command or .bat script

The generated token has the **Uploader** role, which can only upload app versions — it cannot create/delete apps, manage users, or perform other admin operations. Each token is scoped to your organization.

### CLI Upload with Token

```bash
turbotwin-launcher.exe upload ^
  --app-id factory-viewer ^
  --channel dev ^
  --server wss://your-instance.turbotwin.cloud ^
  --module turbotwin-launcher ^
  --token eyJhbGci... ^
  --path "C:\Build\WindowsNoEditor"
```

### Batch Script (Windows)

The CI Token dialog generates a ready-to-use `.bat` script:

```bat
@echo off
REM TurboTwin CI Upload Script
REM Usage: upload.bat "C:\Path\To\Build\Output"

if "%~1"=="" (
  echo Usage: %~nx0 "path\to\build\output"
  exit /b 1
)

REM Download launcher if not present
if not exist turbotwin-launcher.exe (
  echo Downloading TurboTwin Launcher...
  curl -o turbotwin-launcher.exe ^
    https://assets.your-instance.turbotwin.cloud/downloads/turbotwin-launcher.exe
)

turbotwin-launcher.exe upload ^
  --app-id "factory-viewer" ^
  --channel dev ^
  --server wss://your-instance.turbotwin.cloud ^
  --module turbotwin-launcher ^
  --token "YOUR_CI_TOKEN" ^
  --path "%~1"
```

### GitHub Actions Example

```yaml
jobs:
  upload:
    runs-on: windows-latest
    steps:
      - name: Build Unreal Project
        run: # ... your build step

      - name: Download TurboTwin Launcher
        run: |
          curl -o turbotwin-launcher.exe `
            https://assets.your-instance.turbotwin.cloud/downloads/turbotwin-launcher.exe

      - name: Upload to TurboTwin
        run: |
          .\turbotwin-launcher.exe upload `
            --app-id factory-viewer `
            --channel dev `
            --server wss://your-instance.turbotwin.cloud `
            --module turbotwin-launcher `
            --token "${{ secrets.TURBOTWIN_CI_TOKEN }}" `
            --path ".\build\WindowsNoEditor"
```

Store your CI token as a GitHub Secret (`TURBOTWIN_CI_TOKEN`).

### Token Management

| Action | How |
|--------|-----|
| **Generate** | Launcher page → app card → CI Upload |
| **View expiry** | Organization → Services → service card shows days until expiry |
| **Renew** | Organization → Services → open the service → Renew (same identity) → Show Token → update the GitHub Secret |
| **Rotate** | Only when the token may have leaked: Organization → Services → open the service → Rotate Token → Show Token → update the GitHub Secret at once. The old token stops working about a minute later. |
| **Revoke** | Organization → Services → find service → Deregister |

CI tokens expire after **90 days**, and nothing renews the copy in your CI: renew the token before it expires and update the secret (the same steps work after it has expired). Renew keeps the token's identity, and the copy in your CI keeps working until its own expiry, so a running pipeline is not cut off. A rotate is not a renewal: it cuts the old copy about a minute after the new token is issued. See [Token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal).

### Tips

- Use the `dev` channel for automated CI builds, promote to `beta` or `stable` via the web UI after testing
- Deduplication means CI uploads are fast for incremental changes — only modified chunks are transferred
- Version numbers are auto-generated (sequential integers per app), so you don't need to manage them manually
- CI needs no cloud storage credentials: for each transfer the launcher gets a short-lived upload URL for that one file from the platform
- CI tokens use the **Uploader** role (upload only, no app management)

## Default Paths

| Item | Location |
|------|----------|
| Helper install | `%USERPROFILE%\Documents\TurboTwin\turbotwin-launcher.exe` |
| Apps folder | `%USERPROFILE%\Documents\TurboTwin\Apps\` |
| App manifest | `Apps\{app-id}\.turbotwin.json` |

## Next Steps

- [Getting Access](../getting-access.md) -- set up your TurboTwin account
- [Authentication](../authentication.md) -- understand tokens and credential management
- [Unreal Plugin](../unreal-plugin/integration-guide.md) -- integrate TurboTwin into your Unreal project

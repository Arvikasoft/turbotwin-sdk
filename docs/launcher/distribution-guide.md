# App Distribution Guide

Use TurboTwin Launcher to distribute a packaged Windows app. If you’re installing an existing app, [start with the user steps](#user-install-flow).

!!! warning "Check channel pins before uploading"
    A successful launcher upload publishes the build. **Latest (auto-update)** follows the latest published build of the app across channels. A Dev upload can also move Stable. To keep users on a tested version, [pin that version](#version-pinning) before uploading.

## Overview

The web console sends commands through the Spacetime launcher module. A native helper on the user’s computer installs files, starts the app and reports progress back to the console.

| Task | Where to do it |
|---|---|
| Create an app or change the version users receive | [Web console](#creating-an-app) |
| Upload a signed build | [Web console or CLI](#uploading-a-version) |
| Automate uploads | [CI pipeline](#cicd-integration) |

## Prerequisites

1. **Check your role.** To create an organization app, sign in as an organization Admin. For shared apps, check [platform permissions](#org-scoped-vs-platform-apps).
2. **Install the helper.** Open **Launcher** in the web console and follow the prompt to run `turbotwin-launcher.exe`. It installs under `Documents\TurboTwin\` and registers `turbotwin://`.
3. **Package the app.** Keep the executable and supporting files in one directory. For Unreal, use the staged Windows output from **Package Project**.
4. **Sign the staged Windows build before upload.** Windows application control can block unsigned binaries. Signing changes the file hashes, so sign first. If you need to sign a previously uploaded build, upload it as a new version.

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

Choose an organization app for an internal tool. Choose a platform app when every organization uses the same client. Keep site-specific files separate, for example in [Unreal level paks](../unreal-plugin/level-paks.md).

**Maintainer organizations** can manage a shared app without receiving platform-wide admin rights. Platform Admins and members of the platform admin organization edit the list on the platform launcher page.

| Role | What you can do |
|---|---|
| Admin of a listed maintainer organization | Edit channel arguments and upload versions. Look for **Maintained by your organization** |
| Uploader token from a listed organization | Upload versions |
| Admin of any participating organization | Pin versions for your own projects, even if your organization doesn’t maintain the app |

### Auto-Detect Executable

If you leave **Executable Path** blank, the launcher automatically finds the main executable when launching. It searches in this order:

1. Root directory of the install
2. `Binaries/Win64/`
3. `Binaries/Win64/Shipping/`

It excludes common non-main executables (CrashReporter, UnrealEditor, ShaderCompileWorker) and prefers shorter filenames closer to root. This works well for standard Unreal Engine packaged builds.

## Uploading a Version

Check the app ID, destination organization, channel pins and signed build directory. Coordinate with anyone else uploading to this app. A fresh upload normally deletes an existing draft before creating a new one.

### Via the Web UI

1. Select the rocket icon in the top bar and open your app.
2. Select **Upload Version** and check the target channel.
3. In the native folder picker, select the signed build directory.
4. Watch progress in the web console. When the upload finishes, [check the published version](#publishing-a-version) and the pins for each channel.

### Via the CLI

For an interactive upload, use a browser login. Replace the sample app ID and build directory. Use [CI credentials](#cicd-integration) for unattended uploads.

```bash
turbotwin-launcher login
turbotwin-launcher status
turbotwin-launcher upload --app-id factory-viewer --version auto --channel dev --path ./build/Windows
```

The CLI accepts `--version` for compatibility. The server assigns the actual version number. Use `--resume` only to continue the **same build** with the same set of files. A draft can retain files from an earlier attempt.

### Uploads Survive a Dropped Connection

The launcher can reconnect up to 20 times during hashing, registration and transfer. If it stops, the error identifies the failed step. Retrying the same build reuses chunks already in storage.

### Chunked Upload and Deduplication

The launcher hashes each file chunk with BLAKE3, checks the store and uploads only missing chunks. A small change to a large file can therefore require much less data than the whole file.

### Release Channels

| CLI value | UI label | Typical use |
|---|---|---|
| `dev` | Dev | Frequent development builds |
| `testing` (also accepts `beta`) | Testing | Wider testing |
| `stable` | Stable | A version validated for release |

The upload channel records where a version originated. The [pins](#version-pinning) determine where it runs.

### Publishing a Version

The launcher creates a **Draft** while it uploads files, then publishes the completed version. Check that the version shows **Published** and confirm which builds Dev, Testing and Stable now select.

**To roll back one channel**, pin it to a previous published version. **Unpublish** returns a version to Draft and affects any channels pointing at it. Auto-updating channels fall back to the newest remaining published version of the app. Manual channels look for the newest published version from their own channel. If there is no eligible version, the channel loses its pin.

### Per-Channel Configuration

To run the same `MyApp.exe` against different projects, edit the app with the pencil icon on **Launcher**. Under **Per-Channel Launch Configuration**, set up **Dev**, **Stable** or the expandable **Testing** section.

| Field | What to set |
|---|---|
| **Display name** | An optional name users will recognize. |
| **Project** | A project in your organization. The launcher adds `-TurboTwinProject=<name>` automatically. Choose **None** to let users pick a project at sign-in. |
| **Pinned version** | The [version for this channel](#version-pinning). You can select a published build from any channel. |
| **Project pin** | An optional [override for the selected project](#per-project-version-pins). |
| **Extra launch args** | Other options your app needs. Leave blank if you only need the project argument. |

Leave every field empty to hide a channel from the dropdown.

### Version Pinning

Use the **Pinned version** dropdown to decide when each channel moves.

| Choice | What happens when you publish |
|---|---|
| **Latest (auto-update)** | The channel follows the newest build of the app, even if you uploaded it to another channel |
| **Pinned to v{N}** | The channel stays on the selected published build until you change the pin or unpublish that build |

For example, set Dev to **Latest** and Stable to **v7**. Upload v8 to Dev and test it. Stable stays on v7. Once you approve v8, select it on Stable without uploading the files again.

### Per-Project Version Pins

If one project needs to stay on an older build, select it under **Project** in the channel configuration and set **Project pin**. Other projects continue to follow their existing settings.

| Mode | Effect |
|------|--------|
| **Follow channel** (default) | No override — the project uses the channel's pinned version. Inherits future channel advances. |
| **Hold** | Freezes the project on the version the channel is currently pinned to. The channel can advance; this project stays put until you change the pin. |
| **Pin v{N}** | Hard-pins the project to a specific published version `N`, regardless of the channel. |

The launcher first checks the project pin, then the channel pin, then the latest version. Changing a pin selects a build for future launches. It leaves local installations in place.

### Multi-Version Installs

Each pinned version installs into its own folder on the user's disk:

```
Apps/MyApp-Sandbox/
  v7/   ← Stable channel's pinned version
  v8/   ← Dev channel's pinned version
```

The launcher shares unchanged files through hardlinks. Files that differ between versions take additional space. The version dropdown shows the original channel beside each build, so you can promote a tested Dev build by pinning it on Stable.

## Distributing to Users

### Who Sees What

- Users with **User** or **Admin** role in an org see all org-scoped apps for that org
- **Platform apps** are visible to all authenticated users across all orgs
- Visibility is automatic -- no per-user assignment needed

### User Install Flow

1. Open **Launcher** in the web console. If prompted, install the helper and sign in.
2. Select the app and the channel your administrator recommends.
3. Select **Install** and watch the progress bar. The helper downloads and verifies the files under `Documents\TurboTwin\Apps\{app-id}\v{version-id}\`.
4. Select **Launch**. Check that the expected project opens.

You can switch channels without uninstalling the previous build. Each launch uses the selected channel’s configuration and the applicable version pin.

### Updates

When the selected version changes, choose **Update**. The launcher reuses unchanged files and downloads missing chunks.

### Staying Signed In

The helper refreshes its own sign-in. After a temporary outage it retries after a minute, then at intervals up to five minutes. If the session expires, is revoked or a proxy denies the request, the helper can exit. Reopen **Launcher** and sign in again. Switching organizations can also prompt a browser sign-in.

### Additional Actions

| Action | Description |
|--------|-------------|
| **Sync** | Check for updates and download if available |
| **Verify** | Check file integrity of an installed app |
| **Open Folder** | Open the install directory in the file explorer |
| **Uninstall** | Remove the app from the local machine |

## CLI Reference

Run `turbotwin-launcher --help` for the installed version. Put global options such as `--server`, `--module` and `--profile` **before** the command.

### Authentication

```bash
turbotwin-launcher login
turbotwin-launcher status
turbotwin-launcher logout
```

`login` opens your browser and stores credentials in the system keyring. `login --token` accepts an existing token. Use `--profile you@example.com` before the command to select a saved profile.

### Upload

```bash
turbotwin-launcher upload --app-id factory-viewer --version auto --channel dev --path ./build/Windows
```

[Check the pins and sign the build](#prerequisites) before running this command. A successful upload publishes the new version.

### Download and Launch

```bash
turbotwin-launcher download --app-id factory-viewer --version-id 7 --path ./installed/v7
turbotwin-launcher launch --app-id factory-viewer --path ./installed/v7 --exe FactoryViewer.exe
```

Replace `7` with the version ID. Omit `--version-id` for the latest version. Supply the executable name when launching from the CLI.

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

Use a separate Uploader token for each pipeline. It can upload and publish builds for authorized apps within its scope. It cannot create or delete apps or manage users.

### Generate a CI Token

1. On **Launcher**, open the app’s **CI Upload** dialog.
2. Give the token a recognizable name, such as `Factory Viewer Windows CI`.
3. Select **Generate Token** and save the value in your CI secret store. Use the generated command to identify your server and launcher module. Keep tokens out of committed scripts and logs.

### CLI Upload with Token

This Windows command expects the launcher on `PATH`, a signed build, and the token in `TURBOTWIN_CI_TOKEN`. Replace the example server and module with the values from the dialog.

```bat
turbotwin-launcher.exe --server wss://your-server.turbotwin.cloud --module turbotwin-launcher upload ^
  --app-id factory-viewer --version auto --channel dev ^
  --token "%TURBOTWIN_CI_TOKEN%" --path "C:\Build\Windows"
```

### Batch Script (Windows)

Pass the signed build directory to this script. Set the server and module variables from **CI Upload**.

```bat
@echo off
if "%~1"=="" exit /b 1
if not defined TURBOTWIN_CI_TOKEN exit /b 1
if not defined TT_SERVER exit /b 1
if not defined TT_MODULE exit /b 1
turbotwin-launcher.exe --server "%TT_SERVER%" --module "%TT_MODULE%" upload ^
  --app-id factory-viewer --version auto --channel dev ^
  --token "%TURBOTWIN_CI_TOKEN%" --path "%~1"
exit /b %ERRORLEVEL%
```

### GitHub Actions Example

Add this step to a Windows job after installing the launcher, building the app and signing its binaries. Configure `TT_SERVER` and `TT_MODULE` as Actions variables and `TURBOTWIN_CI_TOKEN` as a secret.

```yaml
- name: Publish signed Windows build to TurboTwin
  shell: pwsh
  env:
    TT_SERVER: ${{ vars.TT_SERVER }}
    TT_MODULE: ${{ vars.TT_MODULE }}
    TURBOTWIN_CI_TOKEN: ${{ secrets.TURBOTWIN_CI_TOKEN }}
  run: |
    if (!$env:TURBOTWIN_CI_TOKEN -or !$env:TT_SERVER -or !$env:TT_MODULE) {
      throw 'Check the launcher settings and CI token.'
    }
    turbotwin-launcher.exe --server $env:TT_SERVER --module $env:TT_MODULE upload `
      --app-id factory-viewer --version auto --channel dev `
      --token $env:TURBOTWIN_CI_TOKEN --path ".\build\Windows"
```

### Token Management

| Action | How |
|--------|-----|
| **Generate** | Launcher page → app card → CI Upload |
| **View expiry** | Organization → Services → service card shows days until expiry |
| **Renew** | Organization → Services → open the service → Renew (same identity) → Show Token → update the GitHub Secret |
| **Rotate** | Only when the token may have leaked: Organization → Services → open the service → Rotate Token → Show Token → update the GitHub Secret at once. The old token stops working about a minute later. |
| **Revoke** | Organization → Services → find service → Deregister |

Renew before the **90-day** expiry and replace the secret in CI. Renewal keeps the previous copy valid until its expiry. Rotation invalidates that copy after about a minute. See [token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal).

### Tips

- Before automating Dev uploads, pin any channel that must stay on a validated build.
- The server numbers versions sequentially per app. Use that number to promote a tested build.
- The launcher gets temporary upload URLs from the platform, so CI doesn’t need cloud storage credentials.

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

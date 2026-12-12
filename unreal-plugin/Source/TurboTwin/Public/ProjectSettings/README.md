# ProjectSettings

Two settings classes, two panels under **Project Settings > Plugins**:

| Class | Panel | Holds | Read via |
|-------|-------|-------|----------|
| `UTurboTwinSettings` | TurboTwin | App-wide: visuals, camera, materials, pak loading, spawning defaults. Same for every project the app opens. | `UTurboTwinSettings::Get()` / "Get TurboTwin Settings" |
| `UTurboTwinProjectSettings` | TurboTwin Project | Per project: connection fallbacks, `ModelClassFallbacks` / `TwinClassFallbacks`, `TwinVisualRegions`. The only section a connection profile carries. | `UTurboTwinProjectSettings::Get()` / "Get TurboTwin Project Settings" |

One app build serves many projects, so anything keyed by project data (DTMIs, twin ids, org, server) is project settings; everything else is app settings.

## Command-Line Overrides

Connection settings can be overridden at launch, so one packaged binary can target different environments, for example the launcher spawning the same Unreal executable against `dev` and `demo` orgs via per-channel `launch_args` (`AppChannelConfig.launch_args` in the launcher module).

| Argument | Overrides |
|----------|-----------|
| `-TurboTwinOrg=<name>` | `DefaultOrganizationName` |
| `-TurboTwinProject=<name>` | `DefaultProjectName` |
| `-TurboTwinWorkOSOrgId=<id>` | `WorkOSOrganizationId` |
| `-TurboTwinWorkOSClientId=<id>` | `WorkOSClientId` |
| `-TurboTwinInstanceURL=<url>` | `InstanceURL` |
| `-TurboTwinServerURL=<url>` | `DefaultServerURL` |

```
MyGame.exe -TurboTwinOrg=acme -TurboTwinProject=acme-demo -TurboTwinWorkOSOrgId=org_XXXXX
```

Overrides are applied once per process on the first `UTurboTwinProjectSettings::Get()` call and take precedence over `DefaultGame.ini`. Logged with the `[TurboTwin]` prefix.

The server URL decides where the user's token goes, so the plugin connects only to an `https`/`wss` URL under `turbotwin.cloud`, or to `localhost` (any scheme). It refuses any other `DefaultServerURL`, from any source, logs the refusal, and opens no connection. It also refuses when engine config would let a third party read the token: an HTTP proxy (`-httpproxy=`, `[HTTP] HttpProxyAddress` or the system proxy) on a cleartext `localhost` URL, or a weakened TLS check (`-lws-insecure=`, `[LwsWebSocket] bDisableCertValidation`, `[SSL] DebuggingCertificatePath` or `OverrideCertificateBundlePath`).

**Packaged builds ignore the `DefaultProjectName` ini**: the baked value is an editor convenience (connection profiles set it so PIE connects without args). In a packaged build the project comes from `-TurboTwinProject=` only; without the arg the login UI shows the project selector. The other settings keep their ini fallbacks in packaged builds.

## Project-owned settings live in Spacetime (`ue_project_config`)

Five settings have **no ini field at all**. They describe the project's data, so the
core module's `ue_project_config` row (webclient: Project Config > Unreal Client) is
their only source:

| Column | Effective property | Default when unset |
|--------|--------------------|--------------------|
| `scene_yaw_offset_deg` | `EffectiveSceneYawOffsetDegrees` | 90 |
| `auto_teleport_player_to_project_origin` | `bEffectiveAutoTeleportPlayerToProjectOrigin` | true |
| `clamp_dynamic_twins_to_terrain` | `bEffectiveClampDynamicTwinsToTerrain` | false |
| `clamp_static_twins_to_terrain` | `bEffectiveClampStaticTwinsToTerrain` | false |

Consumers (C++ and Blueprint) read the Transient `Effective*` properties on
`UTurboTwinSettings`; `UTurboTwinProjectConfigSubsystem` resets them to the defaults and
applies the row at session-ready and on every table event. They are never Config, so a
settings-panel save cannot bake one project's values into `DefaultGame.ini`.

The comments in `TurboTwinSettings.h` describe each setting.

## Connection profiles (Config/TurboTwinProfiles)

Consumer projects that switch between deployment targets commit ini files under
`{ProjectDir}/Config/TurboTwinProfiles/` (one per target) carrying a
`[/Script/TurboTwin.TurboTwinProjectSettings]` section. The TurboTwin Editor tab's
Auth panel lists them with Apply (loads the file into the live config and
`DefaultGame.ini`, then disconnects), Save and Export (writes the current project
settings as a profile). Because a profile only carries the project section, applying
one never touches the app-wide settings. A profile exported before the split (whole `[/Script/TurboTwin.TurboTwinSettings]` section) still applies, limited to the project keys; Export or Save rewrites it in the new format.

## WorkOS / deployment

`InstanceURL` is the address of the TurboTwin web console the user signs in to. The plugin builds in no sign-in client: at the first sign-in it reads `workos.desktopClientId` from `<InstanceURL>/config.json` (https, a host under `turbotwin.cloud` only) and checks that the file's `serverUrl` is `DefaultServerURL`. `WorkOSClientId` (or `-TurboTwinWorkOSClientId=`) wins over that lookup and needs no request; set it **together with** `WorkOSOrganizationId`, from the same instance. `WorkOSOrganizationId` forces auth into the correct organization.

## Twin class resolution

Class resolution priority when spawning a twin:

> Spacetime `twin_ue_class` > Spacetime `model_ue_class` > `TwinClassFallbacks` > `ModelClassFallbacks` > LocationMode default (`DefaultStatic/Dynamic/NoneTwinClass`) > skip (nullptr).

`*ClassFallbacks` (maps of DTMI/TwinId to class, project settings) are only consulted when Spacetime has no `*_ue_class` entry. Prefer setting the class in Spacetime: the webclient's Class Overrides table (Project Config > Unreal Client), the UE Class field in the model/twin detail dialogs, or the `$turboTwin.ueClass` DTDL extension. When emptying an ini fallback map, add the DB rows first or affected twins spawn with the default class in the gap.

# Install the Plugin from Fab

Use the plugin’s **Startup** level to see your twins in Unreal before you build a level of your own.

## What you need

- **Unreal Engine 5.8 on Windows (Win64).** The Fab build includes the Spacetime SDK. If you need Cesium, 3D Tiles or LiDAR point clouds, [build from source](integration-guide.md#plugin-installation). Check the [Fab build limits](limits.md) before you choose.
- **A TurboTwin account and access to a project.** Choose a project with at least one placed twin so you can check the result. A project with only Core connects. Live readings need its Telemetry database: deploy it under **Projects → ⋮ → Deploy Modules**.
- **Your instance URL.** This is the address where you sign in to the web console, such as `https://your-instance.turbotwin.cloud`.

## 1. Install the plugin

If you have access to TurboTwin on Fab, add it to your library and install it for Unreal Engine 5.8. For a source checkout, follow the [integration guide](integration-guide.md#plugin-installation) instead.

## 2. Enable the plugin

1. Open your project in the Unreal editor.
2. Go to **Edit > Plugins**, search for **TurboTwin** and enable it.
3. Restart the editor. Look for **TurboTwin** next to **Help**.

Enabling TurboTwin adds [engine plugins and configuration settings](project-additions.md). If your project already uses the first custom trace channel, check for a collision settings conflict.

## 3. Connect the project to your instance

A connection profile gives Unreal the server address, organization, project and sign-in settings in one file.

1. In the web console, open **Project Config > Unreal Client**.
2. In the **Connection profile** row, select **Download**.
3. Save the `.ini` file in `Config/TurboTwinProfiles/` in your Unreal project. Create the folder if needed. If your browser blocks the download, select **Copy** and paste the text into a new `.ini` file there.
4. In Unreal, open **TurboTwin > Open TurboTwin Editor**. In the **Auth** panel, select **Apply** next to your profile.

To enter the settings manually, copy these values from the same web console page into **Project Settings > Plugins > TurboTwin Project > Connection**.

| Setting | What goes there |
|---|---|
| **Instance URL** | The address of your web console. The plugin reads its sign-in settings from it |
| **Server URL** | The server your twins come from. It is not the same address as your instance URL |
| **Organization Name** | Your organization |
| **Project Name** | The project to open. Leave it empty to pick a project after you sign in |
| **WorkOS Org ID** | The id of your organization for sign-in. Without it, a member of more than one organization can sign in to the wrong one |

Use HTTPS for the instance URL and HTTPS or WSS for the server URL. Hosted addresses must be under `turbotwin.cloud`. In an `.ini` file, put each URL in double quotes. Launch arguments `-TurboTwinInstanceURL=` and `-TurboTwinServerURL=` override the saved values. See [connection settings](integration-guide.md#connect-the-editor-to-your-instance).

## 4. Sign in

Sign in from the **Auth** panel or wait until you press **Play** in the next step. Complete sign-in in your browser and return to Unreal.

If the browser stays closed, look for `Cannot sign in:` in Unreal. Fill in the missing settings and try again. For other messages, see [sign-in troubleshooting](integration-guide.md#sign-in-and-your-instance-url).

## First run

1. In the Content Browser settings, enable **Show Plugin Content**.
2. Open **Plugins > TurboTwin Content > Maps > Startup** and press **Play**.
3. Sign in if prompted and select your project.

Look for the connection panel, followed by your twins and a session strip in the upper left with your role and **Disconnect**. If the project has no startup map, you’ll see your twins in [BlankWorld](levels.md).

**If the connection fails**, search the Output Log for `[TurboTwin] Connection settings resolved:`. Compare the organization, project, server and sign-in settings with your profile.

**To use your own level**, set **World Settings > GameMode Override** to `TurboTwinGameMode`. For a project-wide default, use **Project Settings > Maps & Modes > Default GameMode** or add this entry under the exact section shown in `Config/DefaultEngine.ini`.

```ini
[/Script/EngineSettings.GameMapsSettings]
GlobalDefaultGameMode=/Script/TurboTwin.TurboTwinGameMode
```

The game mode supplies the camera, controller, HUD and sign-in flow. If the level has no georeferencing actor, the plugin can [create one at runtime](georeferencing.md) using the project origin.

**If twins are missing**, check **Project Settings > Plugins > TurboTwin > Spawning**. Static and dynamic twins default to `TTwinActor`. Clearing a default disables spawning for that kind unless a class override applies. Your organization can set overrides by twin or model.

Next, [customize your project](integration-guide.md#after-the-first-run).

## Related

- [The Plugin's Levels](levels.md)
- [Limits of the Fab Build](limits.md)
- [Integration Guide](integration-guide.md)
- [What the Plugin Adds to Your Project](project-additions.md)
- [Georeferencing](georeferencing.md)

# Install the Plugin from Fab

This page takes you from the Fab listing to your twins on screen in the Unreal editor. It is for a
first install. To add the plugin from source instead, with git, see
[Plugin Installation](integration-guide.md#plugin-installation) in the Integration Guide.

## What you need

- **Unreal Engine 5.8 on Windows.** The plugin on Fab is built for this engine version and for
  Win64 only. See [Limits of the Fab Build](limits.md).
- **A TurboTwin account.** The plugin is free, but it shows nothing without an account: your twins
  come from a project in your organization.
- **Your instance URL.** This is the address of your TurboTwin web console, the page where you
  sign in, for example `https://your-instance.turbotwin.cloud`.

## 1. Install the plugin

Add the TurboTwin plugin to your Fab library, then install it to your Unreal Engine 5.8.

The plugin on Fab already holds the SpacetimeDB SDK it uses. You do not install a second plugin.

## 2. Enable the plugin

1. Open your project in the Unreal editor.
2. Open **Edit > Plugins**, search for "TurboTwin" and tick it.
3. Restart the editor when it asks.

Enabling the plugin also enables some engine plugins and adds a few settings to your project.
[What the Plugin Adds to Your Project](project-additions.md) lists them.

After the restart the editor has a **TurboTwin** menu next to **Help**. **TurboTwin > Open TurboTwin
Editor** opens the TurboTwin Editor tab.

## 3. Connect the project to your instance

The plugin has no built-in instance. It needs the server URL, your organization, your project and
the sign-in settings of your instance. The simple way is a connection profile from the web console,
which holds all of them.

**With a connection profile (recommended):**

1. In the web console, open **Project Config > Unreal Client**.
2. Press **Download** in the **Connection profile** row.
3. Put the downloaded `.ini` file in the `Config/TurboTwinProfiles/` folder of your Unreal project.
   Create the folder if it does not exist.
4. In the editor, open **TurboTwin > Open TurboTwin Editor**. In its Auth panel, press **Apply**
   next to the profile.

If your browser blocks the `.ini` download, press **Copy** on the same row and paste the text into
a new `.ini` file in that folder.

**By hand:** open **Project Settings > Plugins > TurboTwin Project** and fill in, under
**Connection**:

| Setting | What goes there |
|---|---|
| **Instance URL** | The address of your web console. The plugin reads its sign-in settings from it |
| **Server URL** | The server your twins come from. It is not the same address as your instance URL |
| **Organization Name** | Your organization |
| **Project Name** | The project to open. Leave it empty to pick a project after you sign in |
| **WorkOS Org ID** | The id of your organization for sign-in. Without it, a member of more than one organization can sign in to the wrong one |

The web console shows the right values on the same **Project Config > Unreal Client** page. The
plugin accepts only `https` addresses under `turbotwin.cloud` (the server URL may also be `wss`). If you write the values in an ini
file yourself, put each URL in double quotes. See
[Connect the editor to your instance](integration-guide.md#connect-the-editor-to-your-instance) for
the details.

You can also pass the instance URL at launch with `-TurboTwinInstanceURL=` and the server URL with
`-TurboTwinServerURL=`. A launch argument wins over the setting.

## 4. Sign in

You sign in in your browser, with your TurboTwin account. The sign-in starts when you press
**Play** in a level that uses the plugin's game mode, such as the plugin's Startup level (next step). In the editor you can also sign
in from the Auth panel of the TurboTwin Editor tab.

When a value is missing, the plugin opens no browser. It shows a message that starts with
`Cannot sign in:` and names each setting that is not set. The other messages and what to do about
them are in [Sign-in and your instance URL](integration-guide.md#sign-in-and-your-instance-url).

## First run

No code, no level and no project setting is needed to see your twins in the editor.

1. Connect the project to your instance, as in step 3 above.
2. Open the plugin's **Startup** level: in the Content Browser, turn on **Show Plugin Content** in
   the settings menu, then open **Plugins > TurboTwin Content > Maps > Startup**.
3. Press **Play**, sign in and pick a project.

The app opens the level the project names as its startup map. For a project that names none it
opens the plugin's empty level, BlankWorld, and shows the twins there. See
[The Plugin's Levels](levels.md) for both levels and for how to build your own from BlankWorld.

To press **Play** in a level of your own instead, set the Game Mode to `TurboTwinGameMode`: in
**World Settings > GameMode Override** for the level, or in
**Project Settings > Maps & Modes > Default GameMode** for the project. It brings its own camera,
controller and HUD, and starts the sign-in. The same project-wide setting as text, in
`Config/DefaultEngine.ini`:

```ini
[/Script/EngineSettings.GameMapsSettings]
GlobalDefaultGameMode=/Script/TurboTwin.TurboTwinGameMode
```

The line works only under that section. Under another section it is ignored without a message.

Twins spawn as `TTwinActor`, the plugin's own twin actor, unless you choose another class. The two
defaults are under **Project Settings > Plugins > TurboTwin > Spawning** (default static and
default dynamic twin class), and the organization can set a class for one twin or one model. Clear
a default to spawn no twins of that kind.

A level of your own needs no georeferencing actor. When a level has neither Unreal's `GeoReferencingSystem`
actor nor a Cesium georeference, the plugin adds a `GeoReferencingSystem` while the game runs and
sets its origin from the project's location, so twins land at their own coordinates. The added
actor is not saved with the level. A level that has its own actor keeps it. See
[Georeferencing](georeferencing.md).

What you see: your browser opens for sign-in, a connect panel shows in the viewport, the twins of
the project spawn, and a strip with the session, your role and **Disconnect** shows in the upper
left.

If nothing connects, find the line `[TurboTwin] Connection settings resolved:` in the Output Log.
It prints the organization, project, server and sign-in values the plugin used.

With twins on screen, continue with
[After the first run](integration-guide.md#after-the-first-run).

## Related

- [The Plugin's Levels](levels.md)
- [Limits of the Fab Build](limits.md)
- [Integration Guide](integration-guide.md)
- [What the Plugin Adds to Your Project](project-additions.md)
- [Georeferencing](georeferencing.md)

# Your first Unreal project

Change a thermostat in the browser and see `eco` appear in Unreal’s Output Log. You’ll start with **TwinLab**, a small C++ project that opens the plugin’s Startup map. You can do the rest in Blueprints. This exercise uses Core only. Leave Cesium, LiDAR and Telemetry off.

## 1. Set up a practice project

Sign in at the address in your invitation with your own account. Select your organization and an **empty practice project** where you have **Writer** access. Ask your organization administrator for one if needed.

Follow [Explore a sample building](../quickstart.md#your-first-10-minutes). The import sets the origin to Stockholm and clears the project’s Unreal startup map. Check that you see **11 twins** and that `thermostat-101` has `mode` set to `auto`. Expect markers in an empty level. The sample contains positions and properties without building meshes or live readings.

## 2. Build TwinLab

Install **Unreal Engine 5.8 for Windows**, [Visual Studio with the Unreal C++ tools](integration-guide.md#prerequisites), Git and [Git LFS](https://git-lfs.com/). Both plugins ship as source. If you already have a C++ project, [install the plugins there](install.md) and skip to step 3.

Open PowerShell in a **new, empty folder** with a short path such as `C:\Projects\TwinLab`. These commands get the latest public release and copy the starter into your own folder. Keep the SDK subfolder in place.

```powershell
git lfs install
git clone --depth 1 --sparse https://github.com/Arvikasoft/turbotwin-sdk.git SDK/TurboTwin-SDK
git -C SDK/TurboTwin-SDK sparse-checkout set --cone unreal-starter unreal-plugin unreal-spacetimedb-sdk
git -C SDK/TurboTwin-SDK lfs ls-files
Copy-Item -Recurse SDK\TurboTwin-SDK\unreal-starter\* .
```

Check for a star beside `Startup.umap` and `BlankWorld.umap`. A dash means you have a placeholder. Run `git -C SDK/TurboTwin-SDK lfs pull --exclude=""` and check again. If `unreal-starter` is missing, check your [SDK release](https://github.com/Arvikasoft/turbotwin-sdk/tags). Version 0.15.0 predates TwinLab and fails to compile without Cesium.

Right-click **TwinLab.uproject** in your new folder, select **Generate Visual Studio project files**, then open the solution. Build **TwinLab** for **Development Editor** and **Win64**. Open the same `.uproject` in Unreal and look for the **TurboTwin** menu.

## 3. Connect and press Play

1. In the web console, open your practice project and choose **Project Config → Unreal Client → Connection profile → Download**. Save the `.ini` file in `Config/TurboTwinProfiles/` next to your project’s `Source/` folder. Create the profiles folder if needed.
2. In Unreal, choose **TurboTwin → Open TurboTwin Editor → Auth**. Apply the profile and complete sign-in in your browser.
3. In **Startup**, press **Play**. If you need to open the map manually, turn on **Show Plugin Content** in the Content Browser and open **Plugins → TurboTwin Content → Maps → Startup**.
4. Choose the practice project if prompted. Look for your role in the session strip and the sample twins in **BlankWorld**. Stop Play.

If the connection fails, compare the organization, project and server in the Output Log’s `[TurboTwin] Connection settings resolved:` line with your [connection profile](install.md#3-connect-the-project-to-your-instance).

## 4. Make a Blueprint respond

1. Create a **Blueprint Class**. Under **All Classes**, select `TTwinActor` (C++ name `ATTwinActor`). Save it as `BP_Thermostat` in your project’s **Content → Blueprints** folder.
2. In the Event Graph, add **Event On String Property Changed**. Right-click the event and choose **Add Call to Parent Function** if available. Forward **Twin Id**, **Property Name** and **New Value** to the parent.
3. Connect the execution output to a **Branch**. Compare **Property Name** with `mode` using **Equal (Name)**. Connect the result to **Condition**. On **True**, use **Print String** with **New Value** as **In String** and **Print to Log** enabled. Compile and save.
4. In the browser, open **Digital Twins → thermostat-101 → Visual Config → Advanced → UE Actor Class**. Save the following class path, including the final `_C`.

    ```text
    /Game/Blueprints/BP_Thermostat.BP_Thermostat_C
    ```

5. Press **Play** again so the twin spawns with the new class. Once connected, change **Data → mode** on `thermostat-101` from `auto` to `eco` in the browser and save. Check for **eco** in Unreal’s Output Log. Restore `auto` and watch for a second update.

If nothing prints, confirm both clients have the same project open. Search the log for `ResolveTwinActorClass` and check the folder, class name and `_C` suffix. The class override is shared by every client of this project. **Clear the override and save** when you finish so other users can use the default actor.

## Next steps

[Add a mesh or use your own level](integration-guide.md#after-the-first-run). Before integrating into an existing game, [check for collision channel conflicts](project-additions.md) and [pin the SDK release](integration-guide.md#method-1-git-submodule-recommended).

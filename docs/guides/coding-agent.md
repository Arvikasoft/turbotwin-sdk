# Build a twin or an app with a coding agent

Use a coding agent to build a greenhouse you can control in 3D or a dashboard that flags a pump with low pressure.

**Before you start**, create an account or sign in on [production](https://app.turbotwin.cloud). Review the terms yourself and create a new, empty Free project. If signup or the Free plan is unavailable, stop here. Development access requires an invitation.

Open an empty folder in Claude Code, Codex or Antigravity. Pick a prompt below and replace the first sentence with your idea.

**Using Codex?** [Connect TurboTwin MCP](../mcp-server/setup.md#codex-cli) to let Codex check your project. If you installed the [optional skills](../mcp-server/setup.md#optional-codex-skills), start the twin prompt with `$turbotwin` or the app prompt with `$turbotwin-app`.

**Build me a twin** uses the console or MCP. Creating twins needs no SDK installation.

```text
I want an 8 × 4 m greenhouse with two zones and separate roof vents.
Read https://github.com/Arvikasoft/TurboTwin-SDK/blob/main/docs/guides/coding-agent.md
and follow the twin instructions. Check my account and Free project first.
Use the greenhouse example. Build the Sculta model and check twin.json.
Confirm placement and ask before importing, uploading or linking.
Verify the graph, model and vents in TurboTwin. Use no paid services.
```

**Build me an app** adds a TypeScript web interface using the public SDK. Your app runs locally. Connecting it to Core also requires configured browser sign-in.

```text
Build a dashboard for two pumps. Let me filter by low pressure.
Read https://github.com/Arvikasoft/TurboTwin-SDK/blob/main/docs/guides/coding-agent.md
and follow the app instructions. Check my account and Free project first.
Build and test with sample data. Ask before importing into my empty
project. Verify Core and app access separately. Use no paid services.
```

## Instructions for the agent

First confirm that the user has signed in on production and created a new, empty Free project. If needed, direct the user to the console and wait. The user handles signup, terms and sign-in personally. Stop if Free or access is unavailable. Never ask for secrets, inspect saved credentials or accept terms. A local demo alone does not complete setup.

1. **Start with the idea.** Pick two or three connected objects, a property that changes and an interaction that illustrates the idea. Make reasonable assumptions and list them. Work in a fresh folder and leave existing files intact.
2. **Build the graph.** Save the starting state in `twin.json`. Adapt the example below to the user's subject. Use unique IDs and one declared model per type. Set every declared property directly on its twin. Use `string`, `boolean`, `integer` or `double`. Each relationship must match the name and target model declared by its source. Keep the graph to Core. Omit project settings, assets and telemetry streams.
3. **Prepare the model.** For a twin or a 3D app, follow [Build the 3D twin](#build-the-3d-twin). For a dashboard without 3D, skip the model steps. For a custom app, also follow [Build the app](#build-the-app).
4. **Check the graph.** Copy [check-twin.mjs](../example/check-twin.mjs) beside the graph and run `node check-twin.mjs twin.json` with Node.js 22 or later. This checks only the graph. Fix any errors and rerun. [Import and verify](#import-and-verify-both-paths) only after the user approves the whole plan.

### Build the 3D twin

Use the built-in TurboTwin 3D viewer. Creating and viewing a twin there requires no client SDK installation. An illustration or a standalone scene cannot verify a TurboTwin twin.

1. Ask for the main dimensions and intended placement if missing. Use the user's approved model if supplied. Otherwise follow the [model-from-prompt skill](https://github.com/Arvikasoft/TurboTwin-SDK/blob/main/claude-plugin/skills/model-from-prompt/SKILL.md) and its checker to make an approximate GLB with Sculta. Inspect the render and dimensions. For moving parts, add named pivots and [rig clips](rigged-assets.md) before uploading. The [two-zone greenhouse](../example/greenhouse/README.md) includes the graph, Sculta source and working hinge clips.
2. Before any writes, verify the project and its Core connection, the organization's asset connection, storage, Writer access to the project scope and Free entitlement. With authorized MCP, use `get_connection_status` and `get_project_config`. Stop if anything is missing or would cost money. Show the user the graph counts, target, files, intended bindings and pose. Wait for explicit approval.
3. [Import and verify the graph](#import-and-verify-both-paths) first. Check that the target has no existing asset binding or pose to replace. Upload the GLB to the exact project scope. For a rig, use the console upload and check both the Rig tab and its sliders. For a static GLB, `upload_asset` with `scope` set to the project name also works. A successful file upload alone does not confirm rig metadata.
4. Use `link_twin_asset` with the returned asset ID and the intended owner twin ID. Discover the installed reducer signatures before calling them. Place the owner with `UpdateTwinStaticPose` using approved coordinates, elevation and orientation. Bind selectable child nodes and moving parts as needed. Read back the asset link, pose and bindings.
5. In TurboTwin, select each zone and compare values with Core. Exercise the requested controls, then reload. Report a blocked step precisely if you cannot see or confirm it. Hand over the project, graph, model and verification results. Keep sample readings labeled.

### Build the app

1. In a new TypeScript web project, follow [Install the SDK Packages](../typescript/packages.md) for your registry and pin the SDK version. Inspect the installed types. Use the browser entry point. The coding agent builds a client, so it needs no hosted agent runtime.
2. Start with **Sample data** from `twin.json`. Build a responsive view and one useful interaction such as a filter, selection or comparison. Keep sample and connected data separate. Test with sample values above and below any threshold.
3. Build a read-only adapter with [ConnectionManager](../typescript/connection-manager.md). Supply the approved instance URI and Core module from the project. Set the telemetry, memory and multiplayer module names to empty strings and omit optional services. Use the installed Core bindings to read twin IDs and the properties the screen displays. Typecheck, build and test the adapter. Run the app locally and document the commands.
4. After the approved import, use [browser sign-in](../typescript/browser-client.md) only with a registered origin, redirects and authorized organization. A console login alone does not register a new app. Never paste tokens into source or chat. If access is missing, name the missing setup and leave the app in sample mode. Show connection failures explicitly. Only label data live after comparing IDs and values with Core. Do not deploy the app or enable paid services.

#### Embed the viewer in a 3D app

Check that your registry has both [`@turbotwin/viewer-react`](../typescript/packages.md) and `@turbotwin/sdk` at the same version (0.15.0 or later). Install that exact version of both packages. If either is missing, stop and tell the user which package they need. The package provides React components. Your TurboTwin instance serves the 3D viewer itself.

The hosted viewer allows frames only from its own origin. A local dashboard can test sample data, but it cannot embed the hosted viewer from localhost. Confirm the app can run on the instance’s origin before promising a 3D preview. Stop if that requires a deployment or access the user has not approved.

Use `ViewerHostProvider` with the active Core connection. Pass `ViewerPage` the in-memory session, organization and project names, platform account ID and approved viewer URL. Check the [viewer protocol](../typescript/viewer-protocol.md), WebGPU support and browser sign-in. Verify that selecting a part picks the right twin and that the controls move the uploaded model. If the viewer cannot load, report the missing prerequisite. Never substitute a custom renderer.

### Example graph

This pump feeds a tank that starts 40% full.

```json
{
  "digitalTwinsModels": [
    {
      "@context": "dtmi:dtdl:context;3",
      "@type": "Interface",
      "@id": "dtmi:example:Tank;1",
      "contents": [{ "@type": "Property", "name": "level", "schema": "double" }]
    },
    {
      "@context": "dtmi:dtdl:context;3",
      "@type": "Interface",
      "@id": "dtmi:example:Pump;1",
      "contents": [
        { "@type": "Property", "name": "running", "schema": "boolean" },
        { "@type": "Relationship", "name": "feeds", "target": "dtmi:example:Tank;1" }
      ]
    }
  ],
  "digitalTwinsGraph": {
    "digitalTwins": [
      { "$dtId": "tank-1", "$metadata": { "$model": "dtmi:example:Tank;1" }, "level": 40 },
      { "$dtId": "pump-1", "$metadata": { "$model": "dtmi:example:Pump;1" }, "running": false }
    ],
    "relationships": [
      { "$sourceId": "pump-1", "$relationshipName": "feeds", "$targetId": "tank-1" }
    ]
  }
}
```

## Import and verify both paths

If the plan is unclear or payment is requested, stop. A Free project uses Core for the graph. The organization provides asset storage separately. Graph import does not upload a GLB, link it or place it.

1. Confirm the signed-in user can write to the same **new, empty Free project**. Show the organization, project and graph counts. Require explicit permission before importing through either path. Do not select a different project or enable paid services.
2. If the user authorizes [TurboTwin MCP](../mcp-server/setup.md), call `get_connection_status`. Verify the named server, organization, project and Core connection. Use `list_tables` with `{"module":"core"}` and `get_table_info` with each discovered `tableName` to confirm there are no existing models or twins. An unknown count is not zero. Do not proceed without confirmation.
3. Call `read_guide` with `{"topic":"data-import-export"}`, then `search_reducers` with `{"module":"core","query":"import dtdl graph"}`. Confirm the signature via `get_reducer_info` with `{"name":"ImportDtdlGraphFromJsonWithStringModes"}`. Call `call_reducer` once with that `reducerName` and a `params` object containing `graph_json` (the file text), `conflict_mode_str` (`FailOnConflict`) and `config_mode_str` (`SkipExisting`). Stop on mismatches, conflicts or an uncertain result.
4. If MCP is unavailable, have the user confirm the project has no models or twins. Guide them through **Import** in that project. Drop `twin.json`, check the counts, choose **Fail if anything exists** and click **Import graph**.
5. Read back the twin IDs, models, property values and relationship endpoints from Core using the discovered tables and `query_table`, or ask the user to check **Digital Twins** and **Graph**. Report the project and matching values. Mark hosting unverified if you lack confirmation. Hand over the local file paths, how to try the control and the next step.

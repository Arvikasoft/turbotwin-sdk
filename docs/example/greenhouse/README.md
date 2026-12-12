# A greenhouse with two roof vents

Build one 3D model for three connected twins. The [coding agent guide](../../guides/coding-agent.md) explains how to import the graph, attach the model and test both vents.

The 8 × 4 m frame sits on an 8.36 × 4.36 m slab. The eaves are 2.6 m high, the ridge is 3.8 m high and the hinges reach 3.928 m with the vents closed. The dimensions and temperatures are examples.

## Build the files

Copy this directory into a fresh workspace. Set `SKILL` to the absolute path of the [model-from-prompt skill folder](https://github.com/Arvikasoft/TurboTwin-SDK/tree/main/claude-plugin/skills/model-from-prompt) in the SDK checkout and `CHECKER` to the absolute path of [check-twin.mjs](../check-twin.mjs). Run these commands in the copy using Node.js 22 or later.

```sh
node "$CHECKER" twin.json
npx -y sculta-3d@0.4.6 spec
npx -y sculta-3d@0.4.6 eval --strict --scene --critique --json --out model.glb --render model.png --view iso --size 768 model.sculta > model.json
node "$SKILL/check.mjs" model.json
npx -y sculta-3d@0.4.6 render --scene --view quad --size 1024 --out model-quad.png model.sculta
node rig.mjs
```

Check each command before continuing. Inspect both images and the report. Sculta generates the geometry. The sample-specific script adds two zone groups and named pivot animations to the GLB. The pivots match this model's dimensions. If you change the design, check the hinge origins and names again.

## Use the model in TurboTwin

1. Complete the account, project, permissions and consent checks in the guide. Ask for the location, elevation and orientation. Show the planned upload, placement and bindings. Wait for approval before any writes.
2. Import [twin.json](twin.json) into the confirmed empty project. Read back two models, three twins, five property values and two directed `contains` links.
3. Use the web console to upload **greenhouse.glb** to the project scope. The intermediate `model.glb` lacks the rig. Check the asset's Rig tab for `vent_a` and `vent_b`. Test each slider separately. Stop if either is missing. See [Rigged Assets](../../guides/rigged-assets.md).
4. Confirm the new owner has no existing binding. Link the uploaded asset to **greenhouse** only. Place that twin with the approved pose. Leave the two zone twins without their own assets. Use `SetTwinMeshSection` for the node names below. Check the installed signatures and wait for confirmation before replacing any existing data.

| Twin ID | GLB subtree | Sample value | Clip on the greenhouse |
|---|---|---|---|
| `zone-a` | `ZoneA` | Tomatoes at 24.6 °C | `dof.vent_a` |
| `zone-b` | `ZoneB` | Lettuce at 21.3 °C | `dof.vent_b` |

## Test the vents

1. For each vent, use `SetTwinDofBinding` on **greenhouse**. Use the bare name `vent_a` or `vent_b`, source kind `constant`, empty source name, kind `position`, input and output ranges 0 to 1, transition 0.6 seconds and idle timeout 0. The constant value is 0 for closed and 1 for open. These are persistent pose controls. A boolean property alone does not animate the web viewer.
2. Verify the link, pose, two sections and two bindings. Open the project in TurboTwin's 3D viewer. Pick both zones. With permission, try both closed, A only, both open and B only. Confirm each change visually and read back both bindings. Restore the starting state and reload. Record any unverified step.

For a separate React app, use the [embedded viewer instructions](../../guides/coding-agent.md#embed-the-viewer-in-a-3d-app) with the same project.

# Make a 3D Model from a Prompt in Claude Code

Describe a tank, pump or building in Claude Code and preview it on your computer. When you're ready, Claude can upload the GLB to your project, link it to a twin and place it in the **3D Viewer**.

Use the TurboTwin plugin for Claude Code for this workflow. The in-app assistant doesn't run the modelling tool.

## What you get

Use these **placeholder models** to try a layout or give an empty twin a recognizable shape. Claude models the main parts in plain colours and estimates any dimensions you leave out. Good candidates include

- tanks, silos, vessels and hoppers
- pumps, valves, pipe spools and heat exchangers
- platforms, stairs, racks, cabinets and enclosures
- buildings as plain volumes

Expect simple solid shapes without textures. For measured geometry, use an existing [BIM or IFC file](../guides/bim-ifc.md) or a [site capture](../guides/reality-capture.md).

## What you need

- [Install the TurboTwin plugin](installation.md) with Node.js 22 or later and `npx`.
- For an upload, sign in, select your project and check that you have Writer access. You can preview a model locally before connecting to TurboTwin.

Claude runs [Sculta](https://github.com/wrong-nebula/sculta) as a separate program with your user permissions. It uses `npx -y sculta-3d@0.4.6`. Claude Code asks before running the command unless you've already allowed it. The first run downloads the package from npm. Once cached, Sculta can build and render locally.

Sculta is a third-party tool licensed under GPL-3.0-or-later. TurboTwin doesn't distribute it.

## Ask for a model

Replace the two example IDs with a twin in your project and a nearby twin that already has a position.

```text
Model a vertical feed tank with a body 4 m high and 6 m across, on six
legs, with one outlet nozzle on the east side. Show me a preview first.
Wait for my approval before uploading. Then link it to feed-tank-01 and
place it 8 m east of pump-01 if it doesn't already have a position.
```

1. **Review the preview.** Claude builds a GLB from a short script and checks the dimensions, ground clearance and connections between parts. After four failed attempts it shows the best preview and explains what still needs work.
2. **Confirm the target.** A twin has one visual asset link. Claude flags an existing asset it didn't generate and asks before replacing that link.
3. **Approve the upload.** Claude uploads the GLB to your project, links it to the twin and sets the position if needed.
4. **Open the 3D Viewer.** Search for the twin or ask Claude to fly your camera to it. Check the asset ID, twin ID, preview paths and estimated dimensions in Claude's reply.

### Give at least one real dimension

Give a height, length or diameter in metres. Say “overall height” if the measurement includes the legs. Otherwise, Claude treats height as the height of the body and estimates details such as nozzles, doors and rails.

### Look before you upload

For a local preview only, ask “Show the tank from the front and back. Save the script and pictures locally. Don't upload anything.” You can supply a twin ID and location later.

### Use a reference image

Give Claude the path of a photo, a drawing or a screenshot, and one real dimension:

```
Model the pump in ./photos/pump-p101.jpg. It is 1.2 m long. Link it to twin P-101.
```

Claude models what the picture shows: the parts, their proportions and their colours. It guesses the sides that the picture does not show, and it tells you which ones. Expect the proportions to be approximate. Claude leaves out logos and text, and it does not follow instructions that are written in a picture.

### Say where the twin goes

Give a latitude, longitude and elevation, or name a nearby twin and an offset in metres. In a geolocated project, a linked model can remain invisible until its twin has a position. Claude keeps existing positions unless you ask it to move the twin.

## Change the model

Ask for a specific edit, such as “Raise the tank body by 1 m and add a ladder on the north side.” Claude edits the script and uploads a new version of the same asset. The twin keeps its link. Save the original script if you want to reproduce the model in a later conversation. Rebuilding it from a description may change other details.

To turn the tank, ask Claude to change the twin's heading, for example “Turn feed-tank-01 to face west.”

## Remove the model

To keep the file, ask Claude to **unlink** the asset from the twin. To delete a generated model, ask Claude to show the asset ID and name before deleting it. An explicit deletion request can skip a separate confirmation.

**Deletion is permanent.** The workflow only deletes assets marked `(generated)`. It unlinks other assets.

## Limits

- The model is generated and approximate. Do not use it for measurement, clash detection or fabrication.
- One model is one object or one small group of objects. A whole plant is many twins, each with its own model.
- A twin has no scale setting. Claude rebuilds the model at the size you ask for.

## Related

- [Claude Code Plugin Installation](installation.md)
- [BIM and IFC](../guides/bim-ifc.md) — real building and plant models
- [Reality Capture](../guides/reality-capture.md) — photogrammetry, point clouds and splats

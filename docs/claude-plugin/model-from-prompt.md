# Make a 3D Model from a Prompt in Claude Code

With the TurboTwin plugin, Claude Code can make a simple 3D model from a description or a reference image, upload it to your project, link it to a twin and place the twin. You get a model in the 3D Viewer without a CAD file and without a modelling tool.

This runs in Claude Code on your own machine. It is not a feature of the in-app assistant.

## What you get

A **placeholder model**: a clean solid model with the main parts, rough proportions and plain colours. Only the dimensions that you give are real; Claude estimates the rest. Typical subjects:

- tanks, silos, vessels and hoppers
- pumps, valves, pipe spools and heat exchangers
- platforms, stairs, racks, cabinets and enclosures
- buildings as plain volumes

It is not a copy of a real object, and it has no textures and no organic shapes. For real geometry, upload a BIM file (see [BIM and IFC](../guides/bim-ifc.md)) or a capture of the site (see [Reality Capture](../guides/reality-capture.md)).

## What you need

- The TurboTwin plugin, signed in, with a project selected. See [Claude Code Plugin Installation](installation.md).
- Writer access to the project.
- Node.js 18 or later, with `npx`.

Claude builds the model with [Sculta](https://github.com/wrong-nebula/sculta), an open-source modelling tool by a third party. Claude runs the npm package `sculta-3d` at the fixed version `0.4.6` with `npx` (`npx -y sculta-3d@0.4.6 ...`), as a separate program on your machine and with your user's rights. Claude Code asks before it runs the command, unless you allowed it. The first run downloads the package from the npm registry; after that it needs no network. Sculta is licensed under GPL-3.0-or-later. It is not part of TurboTwin and TurboTwin does not ship it.

## Ask for a model

Say what you want, how large it is, and which twin gets it:

```
Model a vertical feed tank, 4 m high and 6 m across, on six legs, with one
outlet nozzle on the east side. Link it to twin feed-tank-01 and put it
8 m east of pump-01.
```

Claude then:

1. writes a short model script and builds a GLB file and a preview picture from it
2. checks that the parts touch, that nothing is below the ground and that the size is right, and corrects the script if not. After four failed tries Claude shows you the best picture and says what is still wrong
3. checks the twin. A twin has one model link: if the twin already has a model that Claude did not generate, Claude tells you which asset the new model replaces and waits for your answer
4. uploads the GLB as an asset of your project and links the asset to the twin
5. places the twin, if it has no position yet

At the end Claude gives you the asset id, the twin id, the paths of the preview pictures and the sizes that it chose itself. Open the **3D Viewer** of the project to see the model. If your viewer is already open, ask Claude to fly the camera to the twin.

### Give at least one real dimension

Claude needs one real size in metres: a height, a length or a diameter. It scales the other parts from that. For details that you do not give (legs, nozzles, doors, rails) Claude takes typical sizes and lists them.

### Look before you upload

To see the model first, say so ("show me the picture first, do not upload yet"). Claude builds the model and shows the pictures. Nothing goes to your project until you ask.

### Use a reference image

Give Claude the path of a photo, a drawing or a screenshot, and one real dimension:

```
Model the pump in ./photos/pump-p101.jpg. It is 1.2 m long. Link it to twin P-101.
```

Claude models what the picture shows: the parts, their proportions and their colours. It guesses the sides that the picture does not show, and it tells you which ones. Expect the proportions to be approximate. Claude leaves out logos and text, and it does not follow instructions that are written in a picture.

### Say where the twin goes

A twin's place is geographic: a latitude, a longitude and an elevation. You can give those values, or you can name a twin that is already placed and an offset in metres ("8 m east of pump-01"). Claude then computes the position.

A twin that has no position is not shown in a project that has a location. A twin that is already placed keeps its place, unless you ask Claude to move it.

## Change the model

Ask for the change ("make the tank 1 m higher", "add a ladder on the north side"). Claude edits the script and publishes a new version of the same asset. The twin keeps its link. In a later conversation Claude writes the script again, so other details of the model can change too.

To turn the model, ask for a new heading ("turn it to face west"). The heading belongs to the twin, not to the model.

## Remove the model

Ask Claude to remove it. Claude shows you the asset that it is about to delete and waits for your answer. Then it unlinks the twin and deletes the asset. Claude deletes only a model that it generated. A deleted asset cannot be restored.

## Limits

- The model is generated and approximate. Do not use it for measurement, clash detection or fabrication.
- One model is one object or one small group of objects. A whole plant is many twins, each with its own model.
- A twin has no scale setting. Claude rebuilds the model at the size you ask for.

## Related

- [Claude Code Plugin Installation](installation.md)
- [BIM and IFC](../guides/bim-ifc.md) — real building and plant models
- [Reality Capture](../guides/reality-capture.md) — photogrammetry, point clouds and splats

# Import a CAD drawing or survey surface

Bring a terrain surface, pit design or structure into your project's 3D view.
TurboTwin converts each layer you choose into a 3D model and uses the
drawing's coordinate system to place it on the map.

Already imported this drawing? [Replace the source file](cad-update-drawing.md)
to keep its position, or [correct its coordinate system](cad-change-coordinate-system.md)
without uploading it again.

## Before you start

- Sign in at your instance URL with the **Writer** role or higher in the
  project. Ask your project admin for access if **Assets** is missing.
- Export your surfaces as 3D faces in a DXF. You can also use a ZIP or a
  survey STL. Check [which file to upload](cad-reference.md#which-file-to-upload).
- Ask the surveyor or designer for the drawing's [EPSG code](cad-placement.md#epsg-codes).
  If you don't have it, you can import the drawing now and place it later.
- Use a recent version of Chrome or Edge with hardware acceleration enabled.

## Open the project

On your organization's start page, find **Project Quick Access**. Note the
project's short name, such as `demo-project`, then open its card. Check the
organization and project in the top bar.

Select **Assets** in the left menu under **Distribution**. If the menu is
collapsed, look for the box icon under **DIST**. The asset list may be empty.

![Collapsed sidebar with the box icon highlighted and the Assets tooltip open](images/cad-import/1-assets-menu.png)

## Step 1: Start a new asset

1. Select **New Asset** in the top right.
2. Drag your file into **Drop a 3D file to import now** or select **Browse**.
   For a CAD drawing, the window shows six steps from **File** to **Done**.
3. Check **Asset Name**. TurboTwin uses the filename without its extension.
   Choose a unique name in this project.
4. Check **Scope**. If you see **Organization**, type the first few letters of
   your project's short name and select it. [Scope determines who can use the asset](cad-reference.md#scope).
5. Select **Create & Import**.

## Step 2: Upload and read the file

Keep the window open while the server reads the layers, bounds, units and any
coordinate system in the file. Progress can pause for about a minute. Large
files can take several minutes.

A drawing with a single layer goes straight to **Coordinate system**. For a
drawing with multiple layers, [closing the window early](cad-reference.md#leave-the-import-before-it-ends)
can leave all the layers in one asset.

## Step 3: Choose the layers

Review the triangle count, size and shape of each layer. Check the suggested
**Role** against what the layer represents. For example, a pit design may
appear as terrain because of its name.

| Role | When to use it |
| --- | --- |
| **Terrain** | The layer represents the ground, such as a surveyed surface. |
| **Object** | The layer represents a structure, dump or design solid. |
| **Skip** | You want to leave the layer out of this import. |

If you keep several terrain layers, choose one under **Show in the project**.
TurboTwin imports the others and hides them initially. Select **Next**.

## Step 4: Enter the coordinate system

1. Enter or verify **Coordinate system (EPSG code)**. For example, WGS 84 /
   UTM zone 12N accepts `32612`, `epsg:32612` or `EPSG:32612`. You can type the
   code directly. [Check any suggested code](cad-placement.md#where-a-suggested-code-comes-from)
   with the person who supplied the file.
2. Compare the model and project locations on the map. Hover over each marker
   to see its label. If the code isn't in the list, the map shows the position
   after conversion.
3. If the location looks right, select **Convert**.

![EPSG 32612 places the model at the orange dot southeast of the blue project marker in this example](images/cad-import/2-coordinate-system.png)

**If the drawing lands far from the project**, check the code and UTM zone
before continuing. See [Far from the project](cad-placement.md#far-from-the-project).

**If you don't know the code**, choose **Skip**. If prompted for **Unit of
the drawing**, select metres, feet, US survey feet or millimetres first.
For a [local mine grid](cad-placement.md#local-coordinates-a-mine-grid), use
its code if you know it. Otherwise skip placement and align the model later.

## Step 5: Wait for the conversion

Layers convert in parallel. Each row shows progress. A small drawing can take
about a minute. If a row says **Failed**, read its message and select **Retry**.
To finish without that layer, select **Next** after the other rows finish.
When all layers succeed, **Done** opens automatically.

## Step 6: Check the result

Check each outline and the **Placed at** coordinates on the **Import finished**
screen. A converted model may still need a project location or a layer.

![Import finished lists two models, Example site – A and B, and confirms that both joined the project's layers](images/cad-import/3-import-finished.png)

| What you see | Next step |
| --- | --- |
| **Added to the project's layers** | Select **Open in 3D viewer**. In **Layers**, look under **Terrain & surfaces**. |
| **This project has no location yet** | Check the model's position. **Use this model's location for the project** sets the center of the 3D view for everyone. Select **Continue** to confirm. |
| **Not placed (no coordinate system)** | You skipped placement. [Set the coordinate system](cad-change-coordinate-system.md) when you have the code. |
| A warning or missing layer | Find the message in [CAD import troubleshooting](cad-troubleshooting.md). |

## Related

- [CAD import reference](cad-reference.md) covers formats, layer roles and permissions.
- [Terrain and surfaces](terrain-surfaces.md) explains how to show, order and clip surfaces.
- For building models, see [BIM and IFC import](bim-ifc.md). For point clouds
  and photogrammetry, see [Reality capture](reality-capture.md).

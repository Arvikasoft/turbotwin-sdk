# CAD & Survey Import

This guide shows how to put a mine design or a survey surface from your CAD or
mine-planning software into a TurboTwin project. You need only a web browser.
You do not install anything. When you give the coordinate system of the
drawing (Step 4), TurboTwin puts the drawing at its real position on the map.
It shows in the project's 3D view when the project has a location near the
drawing (Step 6 helps you with this).

The screenshots come from a test project. Your names and your data are
different.

## Before you start

1. **A TurboTwin account.** Sign in at your instance URL (the web address you
   got with your account) with the account that you got from your admin.
2. **The Writer role (or higher) in your project.** Without it, the **Assets**
   icon is not in the menu. Ask your project admin for the role.
3. **A DXF file of the drawing.** Export the triangulations (surfaces) to
   DXF. See [Which file to upload](cad-reference.md#which-file-to-upload).
4. **The coordinate system of the drawing (its EPSG code).** It depends on
   where the site is: `32612`, for example, is only for UTM zone 12N. See
   [EPSG codes](cad-placement.md#epsg-codes).
5. **A computer that can show 3D.** Use an up-to-date Chrome or Edge browser
   with hardware acceleration on.

## Open the project

1. Open your instance URL and sign in. The start page of your organization
   opens.
2. Click your project's card under **Project Quick Access**. The top bar shows
   `<organization> / <project>`. The card also shows the short name of the
   project (for example `demo-project`). Some lists use this short name.
3. In the menu on the left, click **Assets**: the box icon in the group marked
   **DIST** (**DISTRIBUTION** when the menu is wide). When the menu is narrow,
   it shows only icons: put the mouse on an icon to see its name.

![The Assets icon in the left menu](images/cad-import/1-assets-menu.png)

The list of the project's assets (3D models and files) opens. It can be empty.

## Step 1: Start a new asset

1. Click **New Asset** (top right). The **New Asset** window opens.
2. Drag your `.dxf` or `.zip` file onto the box "Drop a 3D file to import
   now", or click **Browse** in that box and select the file. The window says
   "CAD drawing: you choose its layers and coordinate system next". The steps at the top of the
   window have the same numbers as the steps of this guide: **1 File**,
   **2 Upload & read**, **3 Layers**, **4 Coordinate system**, **5 Convert**
   and **6 Done**.
3. Check **Asset Name**. By default, it is the file name without the
   extension. You can change it. The name must be unique in the project.
4. Check that **Scope** shows the short name of your project. If it shows
   **Organization**, click the field, type the first letters of your project's
   short name, and select it. See [Scope](cad-reference.md#scope).
5. Click **Create & Import**.

If the window shows a message, see [CAD Import
Troubleshooting](cad-troubleshooting.md).

## Step 2: Upload and read the file

The window says **Preparing the file…**, then **Uploading…** with a progress
bar. Then the server reads the file: its layers, its extent, its unit, and the
coordinate system it declares, if any. The text changes several times (for
example **Starting…**, **Reading layers**, **Downloading…**), and it can stay
the same for about one minute. This is normal. A small file takes about one
minute. A large file can take several minutes.

Keep the window open until the **Layers** step opens (for a drawing with only
one layer, the **Coordinate system** step). See [Leave the import before it
ends](cad-reference.md#leave-the-import-before-it-ends).

## Step 3: Choose the layers

The window shows one row for each layer, with its number of triangles, its
size and its shape (**surface** or **solid**). For each layer, select a
**Role**:

- **Terrain**: the ground, for example a topography surface.
- **Object**: everything else, for example a design solid, a dump or a
  structure.
- **Skip**: do not import this layer.

TurboTwin suggests a role for each layer. Check the suggestions: a pit design
can be suggested as Terrain because of its name. See
[Layers](cad-reference.md#layers).

The column **Show in the project** is used only for terrain layers. If you
have more than one terrain layer, select the one to show. TurboTwin imports
the other terrain layers too, but hides them. Click **Next**.

## Step 4: Enter the coordinate system

![The coordinate system step](images/cad-import/2-coordinate-system.png)

1. Type the drawing's code in **Coordinate system (EPSG code)**. The code
   depends on where the site is. For example, `32612` is only for UTM zone
   12N; you can type it as `32612`, `epsg:32612` or `EPSG:32612`. The list
   then shows the matching zone. You do not have to select it.
2. Look at the map. The orange dot shows where the drawing will be. If the
   project has a location, a blue dot shows it. Put the mouse on a dot to see
   its name, **Where the model lands** or **Project location**. If the code is
   not in the list, the map says "The map shows the position after the
   conversion." instead.
3. Click **Convert**.

At each decision:

- The field is filled in already: check the code. See [Where a suggested code
  comes from](cad-placement.md#where-a-suggested-code-comes-from).
- "This lands N km from this project's location": the code is probably wrong.
  See [Far from the project](cad-placement.md#far-from-the-project).
- You do not know the code: click **Skip**. If the window shows **Unit of the
  drawing**, select metres, feet, US survey feet or millimetres first. See
  [Models without a position](cad-placement.md#models-without-a-position).
- The drawing uses a local mine grid: if you know an EPSG code for the grid,
  type it. Otherwise click **Skip**. Then see [Local coordinates (a mine
  grid)](cad-placement.md#local-coordinates-a-mine-grid).

## Step 5: Wait for the conversion

Each layer has its own row with a progress bar and a status. All layers
convert at the same time. A small drawing takes about one minute. A large
drawing takes longer. When all rows are done, the window goes to **Done** by
itself. If a row shows **Failed**, read the message and click **Retry**. To
continue without that layer, click **Next** when the other rows are done.

## Step 6: Check the result

![The Done step](images/cad-import/3-import-finished.png)

The **Done** step shows **Import finished**, a map with the outline of each
model, and where each model was placed ("Placed at …"). Then:

- **"Added to the project's layers: …"** — Good. The models are in the
  project's 3D view.
- **"This project has no location yet, so the 3D viewer cannot show the
  model."** — Click **Use this model's location for the project**. A question
  asks if you want to set the center of the 3D view for everyone in the
  project. Click **Continue**. Then the message changes to "Added to the
  project's layers: …".
- **No message, and "Not placed (no coordinate system)"** — You clicked
  **Skip** in Step 4. Add the code later: see [Change a CAD Drawing's
  Coordinate System](cad-change-coordinate-system.md).
- **A different message** — See [CAD Import
  Troubleshooting](cad-troubleshooting.md).

Click **Open in 3D viewer**. The models are in the **Layers** widget under
**Terrain & surfaces**. See [Terrain & Surfaces](terrain-surfaces.md).

## Related

- [Update a CAD Drawing](cad-update-drawing.md) — when the drawing changes
- [Change a CAD Drawing's Coordinate System](cad-change-coordinate-system.md)
  — when a model is in the wrong place
- [CAD Coordinates & Placement](cad-placement.md) · [CAD Import
  Reference](cad-reference.md) · [CAD Import
  Troubleshooting](cad-troubleshooting.md)
- [BIM / IFC Import](bim-ifc.md) — building models · [Reality
  Capture](reality-capture.md) — point clouds and photogrammetry

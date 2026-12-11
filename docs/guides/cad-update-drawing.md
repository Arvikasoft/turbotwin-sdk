# Update a CAD Drawing

When the drawing changes, do not make a new asset. Replace the file instead.
Then the new version goes to exactly the same place. Keep the same layer names
in your CAD software (for a zip of STL files, the same file names), because
each asset finds its layer by its name.

To import a drawing for the first time, see [CAD & Survey
Import](cad-survey-import.md).

## Replace the file

1. In **Assets**, click the name of one of the assets of the drawing. The
   asset's page opens.
2. Find the **Renditions (N)** tab in the lower part of the page. If you see
   only a small bar **Renditions (N) · Attributes · Metadata · Links** at the
   bottom right, click it to open the panel.
3. Find the row with the tag `zip` (or `dxf`). This is your source file. The
   `glb` row under it is the converted 3D model.

    ![The Renditions panel](images/cad-import/4-renditions-panel.png)

4. On the `zip` row (not the `glb` row), click the upload icon (a page with
   an arrow up). It is the icon just left of the gear. Its tooltip says
   "Upload a new file as the next version of this rendition". The window
   **Replace zip rendition of …** opens.
5. Click **Choose file…** and select the revised file. It must have the same
   file type: a zip for a zip, a DXF for a DXF.
6. Keep **Also replace it in the N other asset(s) from this file** ticked.
   Then all layers of the drawing update together.

    ![The Replace window](images/cad-import/5-replace-window.png)

7. Click **Upload new version**.

## Wait for the new version

A message such as "Replaced the zip file. 2 assets re-convert." shows. The
`glb` row shows a status (for example **Converting**, **Downloading…**,
**Baking LODs**, **Uploading…**). When the status goes away and the version
number goes up (for example `v2`), the new model is ready. This takes about
one minute for a small drawing.

Each asset converts again with its stored coordinate system, unit and layer.
The origin is stored too (see [The origin is
fixed](cad-placement.md#the-origin-is-fixed)), so the revised model lands in
the same place, even when its extent changed. If the outline changed, the
asset's page shows "Position out of date.": click **Update** to give the
project layer the new outline.

## Related

- [Change a CAD Drawing's Coordinate System](cad-change-coordinate-system.md)
  — when the model is in the wrong place
- [CAD Import Troubleshooting](cad-troubleshooting.md)

# Update a CAD drawing

Replace the source file to keep a revised drawing aligned with the previous
version. TurboTwin matches each asset to a layer by name. Keep the same layer
names in your CAD software, or the same filenames for a ZIP of STL files.

If this is the first version, [import the drawing](cad-survey-import.md) instead.

## Replace the file

1. In **Assets**, open one asset from the drawing.
2. Open **Renditions** near the bottom of the page. If the panel is collapsed,
   select the bar that lists **Renditions**, **Attributes**, **Metadata** and **Links**.
3. Find the source row (`zip` or `dxf`). The indented `glb` row is the converted
   model. On the source row, select the upload icon just left of the gear.
   Its tooltip reads **Upload a new file as the next version of this rendition**.

    ![Renditions shows a ZIP source above its GLB model, with the upload icon beside the gear on the ZIP row](images/cad-import/4-renditions-panel.png)

4. Select **Choose file…** and choose the revised file. Keep the original file
   type, such as ZIP for ZIP or DXF for DXF.
5. To update the entire drawing, keep **Also replace it in the … other assets
   from this file** selected. Check the list of affected assets.
6. Select **Upload new version**.

![Replacing example-site.zip on Example site – A also updates Example site – B while the checkbox is selected](images/cad-import/5-replace-window.png)

## Wait for the new version

Watch the `glb` row during conversion. When the status clears and the version
number increases, for example from `v1` to `v2`, the model is ready. Allow
about a minute for a small drawing.

TurboTwin reuses the saved coordinate system, unit, layer and
[origin](cad-placement.md#the-origin-is-fixed). If the revised drawing has
different bounds, check the asset page for **Position out of date**. Select
**Update** to refresh the project layer's outline.

## Related

- [Correct a drawing's position](cad-change-coordinate-system.md)
- [Troubleshoot a CAD import](cad-troubleshooting.md)

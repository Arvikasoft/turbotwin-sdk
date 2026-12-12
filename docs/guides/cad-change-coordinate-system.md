# Change a drawing's coordinate system

If a drawing appears in the wrong place, check the [EPSG code and UTM zone](cad-placement.md).
TurboTwin keeps the source file so you can correct the position without
uploading it again.

## Set the new code

1. In **Assets**, open any asset from the drawing and select **Change coordinate
   system**. If you skipped placement during import, select **Set coordinate
   system** instead. **Import settings** may take a minute to read the file.
2. In **Coordinate system (EPSG code)**, hover over the field and clear the old
   code. Enter the correct one. **Saving an empty field removes the map
   position.**
3. Compare the model and project markers. If you see a distance warning,
   [verify the code](cad-placement.md#far-from-the-project) before saving.
4. Leave **Layers** unchanged. Keep **Also apply to the … other assets from
   this file** selected to move the layers together.
5. Select **Save and convert**. Keep the dialog open until conversion finishes
   and each model reports that its layer moved or joined the project.
   Allow a minute or two for a small drawing.

![Import settings for Example site – A with EPSG 32612, layer A and the option to apply the change to the other asset selected](images/cad-import/6-import-settings.png)

If you closed the dialog early and see **Position out of date** on an asset,
select **Update**.

You can also open **Import settings** from the [Renditions panel](cad-update-drawing.md#replace-the-file).
Select the gear icon on the source row (`zip` or `dxf`).

## Related

- [Replace a revised drawing](cad-update-drawing.md)
- [Troubleshoot a CAD import](cad-troubleshooting.md)

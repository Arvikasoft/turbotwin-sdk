# Change a CAD Drawing's Coordinate System

If a model is in the wrong place, the EPSG code is probably wrong. You can fix
it without a new upload: the source file is kept and converts again. For a
model that has no position yet, see the note at the end of this page.

For what an EPSG code is and how to find the correct one, see [CAD Coordinates
& Placement](cad-placement.md).

## Set the new code

1. Open one of the assets of the drawing. At the top right of its page, click
   **Change coordinate system**. If the page says "Not in this project's 3D
   view yet. It lands N km from this project's location", that message has a
   **Change coordinate system** button too. The window **Import settings — …**
   opens. It can say "Reading the file…" for up to one minute first.

    ![The Import settings window](images/cad-import/6-import-settings.png)

2. The field **Coordinate system (EPSG code)** shows the old code. Put the
   mouse on the field: a **✕** shows at its right end. Click the **✕** to clear
   the field. Then type the correct code. If the window says "This lands N km
   from this project's location", check the new code again.
3. Do not change **Layers**.
4. Keep **Also apply to the N other asset(s) from this file** ticked. Then
   every layer from the same upload moves together.
5. Click **Save and convert**.
6. Keep the window open until it says "The conversion is finished." AND each
   model says "Moved its layer in this project to the new position." (or
   "Added to the project's layers." for a model that had no position). This
   takes one to two minutes for a small drawing.

If you close the window too early, the asset's page shows "Position out of
date." later. Click **Update**.

You can open the same window from the asset's **Renditions (N)** panel too: on
the `zip` (or `dxf`) row, click the gear icon (its tooltip says **Import
settings…**). Steps 1 and 2 of [Update a CAD
Drawing](cad-update-drawing.md#replace-the-file) show how to open the panel.

> A model without a position (you clicked **Skip**) shows the message "Not
> placed on the map yet." at the top left of its page. Click **Set coordinate
> system** to open the same window.

## Related

- [Update a CAD Drawing](cad-update-drawing.md) — when the drawing changes
- [CAD Import Troubleshooting](cad-troubleshooting.md)

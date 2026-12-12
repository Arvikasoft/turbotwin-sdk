# Layer terrain and surfaces

Use a surface for geometry with its own location, such as a surveyed site,
pit shell or haul road. Each surface sits in the same stack as the project's
[background layers](background-layers.md). You can cut away the ground below
a surface and restore it at any time.

## The Terrain & surfaces panel

Open **Layers → Terrain & surfaces** at the top left of the 3D viewer.
Toggle any surface to compare it with the ground beneath it. Only your view
changes. Reload to restore project defaults.

With edit access, you can also change the shared layer.

| Control | Effect |
| --- | --- |
| **Clip** (scissors) | Open the ground inside the footprint. An amber icon explains why clipping can't take effect. |
| **Georeference** (pin) | Edit the surface's position and footprint. Each surface keeps its own copy. Changes on the source asset affect future surfaces. |
| **Reorder** | Move the surface up or down. Higher surfaces can clip lower ones. |
| **Remove** | Remove the project layer while keeping the asset. |

### Defaults per client

An Unreal build may already include its own landscape. To avoid displaying
the same ground twice, an organization or project admin can open **Defaults**
and choose separate **Web** and **Unreal** visibility settings per surface.

Both clients check your local toggle first, then the client default, then
the surface's original visibility.

## Clipping — non-destructive terrain modification

For example, stack a survey above the basemap, a pit above the survey and a
road above the pit. Enable **Clips ground** on each surface that should cut
through the layers below it. Hide the road to see the pit intact again.
Clipping leaves the source geometry and its versions unchanged.

### Two things a surface needs before it can clip

1. **A footprint.** TurboTwin uses a GeoJSON polygon with longitude first.
   During import it derives a slightly inset outline to avoid gaps around
   the edge. For a surveyed boundary, paste your own polygon into the
   georeference dialog or the source rendition. Without an outline you
   can't enable clipping.
2. **An order above zero.** Background layers sit at zero. New surfaces
   start at one. Only lower layers are clipped. Give two surfaces the same
   order if you want to compare them without either cutting the other.

## Where surfaces come from

!!! warning "Check asset links before making a surface"
    Enabling **Terrain surface in this project** lists the twin and model
    links that will be removed. Confirming removes all of those links in
    the project. While the surface exists the visual picker hides its
    asset. Remove the surface before linking the asset again.

- **From a file.** Upload a [survey mesh](cad-survey-import.md), set its
  coordinates and add it to the project. Ground surfaces let clicks and
  hover actions pass through to equipment. The camera can still pivot on
  the ground as you zoom.
- **From a twin.** Open the twin's **Visual → Move to terrain surfaces**
  to place its geometry using the twin's georeference. The twin, telemetry
  and relationships stay in the graph. To reverse this, remove the surface
  and bind the asset again.

## Aligning imported terrain to reality

Check the [drawing's coordinate system](cad-placement.md) and units first.
For a known position, select the pin and enter longitude, latitude, altitude
and heading. For an estimated origin, use the [alignment tool](survey-control-points.md)
(**F4**). Match two widely spaced features with their surveyed positions
or points on satellite imagery. Add a third pair to check the fit.

Review the position, heading, elevation and scale before applying.
**Scale changes affect every use of the asset.**

## Related

- [Background Layers](background-layers.md) — the basemap + imagery the
  surfaces sit on and cut into
- [Survey Control Points](survey-control-points.md) — surveyed monuments and
  model alignment
- [3D Tiles Streaming](3d-tiles.md) — large tiled surfaces

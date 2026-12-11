# Terrain & Surfaces

A **surface** is georeferenced ground geometry that no digital twin places: a
drone survey of a site, a designed pit shell, a haul road, a stockpile, a
resurfaced pad. Unlike a twin's model (which is positioned by the twin),
a surface sits at its own real-world location and is part of the scene
independently of the twin graph — and, uniquely, it can **cut the terrain
beneath it** non-destructively.

Surfaces share the project's **Layers widget** with
[background layers](background-layers.md): the basemap, a surveyed ground, a
pit shell and a haul road all compete for the same pixels and are ordered
against each other, so they live in one stack.

## The Terrain & surfaces panel

Open the **Layers** widget (top-left of the 3D viewer). Below the background
layers, a **Terrain & surfaces** section lists every surface in the project,
in render order. For each surface, anyone can:

- **Toggle** it on or off **in their own view**. Nobody else's viewer changes,
  and nothing is saved: reloading returns to the project defaults (below).
  Turning a clipping surface off makes the terrain underneath return, with
  nothing rebuilt and nothing lost.

With edit rights you can also:
- **Clip** (the scissors icon) — whether this surface *opens the ground*
  beneath its footprint (see Clipping below). It turns amber, and says why, when
  clipping is on but cannot work.
- **Georeference** (the pin icon) — where the surface sits on the planet, plus
  the footprint it clips with. A surface carries its own copy of both, so this
  is where an existing surface is moved; editing the asset changes what future
  surfaces inherit, not this one.
- **Reorder** (up/down) — the paint and clip order. A higher surface clips a
  lower one.
- **Remove** it from the scene. The underlying asset is untouched; this only
  unstacks the surface from this project.

### Defaults per client

The web viewer and the Unreal app often render different terrain (an Unreal
build may ship its own landscape), so a surface that belongs in one can double
up in the other. **Defaults** in the Layers header (org and project admins) has a
Terrain & surfaces grid with one row per surface and a switch for **Web** and
**Unreal**:
what each client shows when someone opens the project. Each viewer's own
toggle then sits on top of its client's default. Both clients apply the same
rule: your own toggle, else your client's default, else the surface's original
on/off state.

## Clipping — non-destructive terrain modification

Ground-covering layers stack by order, the basemap implicitly at the bottom.
A surface flagged **clips ground** *opens* the terrain under its footprint: a
drone survey replaces the coarse global basemap inside its area; a pit shell
cuts the survey; a road cuts the pit. There is no "terrain vs modification"
concept — only order in the stack. Toggle the clip off and the terrain closes
back up.

This is visual and reversible by design. It is **not** a destructive bake, so
you keep every property that makes it a digital twin: toggling (plan vs
as-built), versioning, layering, and — because the core database is temporal —
the ability to scrub a pit's progression over time.

### Two things a surface needs before it can clip

Clipping silently does nothing without both, so the scissors icon reports which
one is missing.

**A footprint** — the outline it cuts with, as a GeoJSON polygon in lon/lat.
Without one there is no shape to open the ground with, and turning clipping on
is refused rather than accepted and ignored. Footprints are derived
automatically at import from the mesh's own outline, inset slightly so the
surface laps over the rim of its hole instead of leaving a hairline gap. You can
also paste one — from the georeference dialog, or on the asset's rendition — and
a real surveyed boundary or permit limit beats a derived outline.

**An order above 0.** Order 0 is the background world: the basemap and any
global 3D-tiles terrain. A surface cuts only what it *strictly* outranks, so one
at order 0 cuts nothing however it is configured. Surfaces you create start at 1.

Two surfaces at the **same** order never cut each other — deliberate, so a pit
shell and a drone survey of the same ground can be toggled one at a time without
one erasing the other. Give them different orders only when one really should
open the other.

## Where surfaces come from

**Ingested as a surface.** A surveyed ground mesh or a pit-shell model is
uploaded and georeferenced, then added to the stack at its own location.
Ground surfaces are non-interactive in the viewer — hovering and clicking pass
through them to whatever is behind, so terrain never gets in the way of
selecting equipment (the camera still pivots on it when you zoom).

**Promoted from a twin.** Terrain that arrived as a twin-instanced model —
common when a whole site is imported from USD/CAD — can be moved into the
surface stack. On the twin's detail page, **Visual → Move to terrain
surfaces** turns its geometry into a surface placed from the twin's own
georeference. The twin itself stays in the graph (keeping its telemetry and
relationships); only its geometry moves to the surface path, where it gains the
toggle/order/clip controls. Reversible: remove the surface and re-bind the
asset.

**A surface is never a twin visual.** Turning on **Terrain surface in this
project** on an asset's page removes every twin and model link to that asset in
the project, after a confirm that lists them. While the asset is a surface, no
twin or model can link to it and the visual asset picker hides it. Remove it
from the stack to link it again.

## Aligning imported terrain to reality

A site imported from USD/CAD often lands on an *estimated* origin, tens of
metres off — sometimes at the wrong scale entirely, if the source was authored
in feet or centimetres and said so in a way the importer could not read. A CAD
drawing imported with its EPSG code lands at its real position instead: see
[CAD Coordinates & Placement](cad-placement.md).

**If you know the numbers**, type them: the pin icon on the surface row takes
longitude, latitude, altitude and heading directly.

**If you don't**, measure them. The [alignment tool](survey-control-points.md)
(`F4`) fits the correction from clicked pairs — a feature on the misplaced
geometry, then where it truly belongs — and applies position, heading, elevation
and scale in one step. It works against surveyed monuments where you have them
and against satellite imagery where you don't. Two pairs solve it exactly; a
third tells you how well.

Scale is worth understanding before you use it: it belongs to the **asset**, not
to the surface, so correcting it fixes every place that asset is used and
changes them all at once.

## Related

- [Background Layers](background-layers.md) — the basemap + imagery the
  surfaces sit on and cut into
- [Survey Control Points](survey-control-points.md) — surveyed monuments and
  model alignment
- [3D Tiles Streaming](3d-tiles.md) — large tiled surfaces

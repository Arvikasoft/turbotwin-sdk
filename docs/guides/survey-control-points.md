# Survey Control Points

Survey control points are the surveyed monuments a site is built against — the
authoritative reference every drawing keys off. TurboTwin can import them,
show them in 3D at their real positions, report any point in every coordinate
system, and **fit an imported model onto them** so a CAD/USD site lands on
survey-grade truth instead of an estimated origin.

## Importing points

Control points are delivered as a structured file (grid coordinates plus the
datum block). Importing derives every other coordinate system once, so the
viewer needs no projection library — the survey defines its own projection.
Re-importing updates points in place, matched by point name, and keeps each
point's on/off state.

### Points with every coordinate already computed

Any project Writer can load points directly with the core module's
`import_control_points` reducer, using their own access: through the SDK, or
the TurboTwin MCP `call_reducer` tool. Each point carries its name, grid and
ground easting/northing/elevation, WGS84 latitude/longitude, elevation in
metres, and a datum label (`get_reducer_info` lists the exact fields). Nothing
about the org's Asset Service needs to change, so prefer this path.

### The platform import job

The job takes the points file, derives WGS84 latitude/longitude from the
state-plane grid, and loads the points. The web client and the TurboTwin MCP
tools do not offer it. Start it through the SDK with the org asset module's
`requestAssetIngestion` procedure: a new `requestId`, `operation:
"control_points"`, `sourceUrl` set to a URL the job can download the points
file from, `targetModule` set to the project's core database
(`{org}-{project}-core`), `scope` set to the same `{project}`, `format: "json"`,
`assetId` and `sourceRenditionId` both `0`, and the other fields empty.

The points file is JSON:

```json
{
  "datum": { "grid_epsg": 32633, "horizontal": "WGS 84", "vertical": "MSL", "geoid": "EGM2008" },
  "grid":   { "CP1": { "easting": 500100.0, "northing": 4649776.2, "elevation": 312.4 } },
  "ground": { "CP1": { "easting": 500100.1, "northing": 4649776.4, "elevation": 312.4 } }
}
```

`grid_epsg` must be a projected CRS, and every easting, northing and elevation
is in that CRS's linear unit. `horizontal`, `vertical` and `geoid` are labels
for the datum text. `ground` is optional: a point without a ground entry uses
its grid values.

The job writes the points as the org's **Asset Service**, not as you. That
works only when the Asset Service is anchored to the target project. The Asset
Service a new org starts with is org-wide and cannot write a project's
databases, so the job fails there. An org has one Asset Service, so it can
be anchored to one project at a time.

To anchor it (OrgAdmin), first read where it is anchored now. In **Organization →
Services**, look at the **Project** column of the Asset Service: it reads
"Project #0" for the org-wide one. If it already names the target project,
there is nothing to swap. Skip to **Resync Permissions**, the second half of
step 3. Otherwise the target project must be Active: check its **Status** in
**Organization → Projects**, because the **Project** list in step 2 shows Active
projects only. Then:

1. In **Organization → Services**, open the Asset Service and **Deregister** it. The
   outage starts here, so go straight on to step 2.
2. **Register Service** → **Asset Service**. Change the **Name** the dialog
   proposes, `asset-service`: the revoked Asset Service keeps its name until
   it is deleted. Pick the target project under **Project**, and **Register**.
3. Open the new Asset Service and wait until **Token > Provisioned** shows a
   time. It shows "-" until the token reaches the org's asset module. The
   status reads Provisioned from the moment you register, so it does not tell
   you. Then open **Organization → Projects**, open the anchored project's menu and
   choose **Resync Permissions**. Registering does not give it write access
   to the project's databases by itself: the resync does, or the hourly
   permission sync. A job started before then fails as before.
4. Housekeeping, which the outage does not wait for: the revoked row is
   hidden from the list. Turn on **Show revoked**, open the revoked Asset
   Service and **Delete Permanently** to free its name.

What this costs: from Deregister until the new Asset Service's **Token >
Provisioned** shows a time, every upload, download and conversion in the org
fails. Models and thumbnails stop loading in the viewer for everyone, and
conversions already queued are lost. Do it outside working hours, and check
that time before you go on. If it still shows "-" after a few minutes, contact
support: the org's assets stay unavailable until the token arrives.
Afterwards the Asset Service can write every database of that project, not
just core. Anchoring it to another project repeats these steps.

The request ends Completed when the points have loaded, once the update that
lets this job finish without an asset has reached your platform. Until then it
can stay Building and end Failed two hours later even when the points loaded,
so check the result in the project: the markers in the viewer, or the core
module's `project_control_point` rows, show what was imported.

## Seeing them in 3D

Enabled control points appear in the project viewer as bright markers, each
labeled with its point name, at its **surveyed** position. Because they sit at
ground truth, the gap between a marker and the corresponding feature on an
imported model *is* the model's placement error — which is exactly what the
alignment tool measures away.

**Click a marker** to open its coordinate panel — the point in every system at
once: state-plane grid, ground (surface-scaled), geodetic latitude/longitude,
plus the derived local ENU metres and ECEF. The text is selectable for copying.

## Reading any point's coordinates

Press **C** in the viewer to cycle the coordinate readout of the orbit-focus
point through: geodetic, grid, ground, ENU metres, and ECEF. Grid and ground
readouts work for *any* point — the loaded control points define the local
state-plane projection, so the viewer can report grid coordinates without a
projection engine.

## Aligning a model — the alignment tool

When a site was imported on an estimated origin, the control points let you fit
the correction rigorously instead of eyeballing it.

1. Press **F4** to enter alignment mode.
2. Click the misplaced geometry first — a building corner, a pad edge, an
   **as-built** feature rather than a designed pit face. Then click where that
   feature really belongs.
3. Repeat for two or more pairs. Three or more is better, and pin them as far
   apart as you can.
4. Press **Enter** to apply.

The model click comes first because it names what you are aligning. The second
click can be a **survey marker** — the highest-accuracy truth there is, and it
wins whenever one is under the cursor — or **any point on the ground**, so the
tool still works on a site with no monuments, aiming at satellite imagery
instead.

Each pair draws a ring on the feature and a ring on its target, numbered
`1m`/`1t`, `2m`/`2t`, with a line between them. Press **H** to hide the geometry
you are aligning: the nearer it is to correct, the more it hides the very thing
you are aiming at. Your pins stay visible while it is hidden.

The tool fits the single 2-D similarity — **rotation (yaw), uniform scale and
translation** — that best maps the geometry onto its targets, and solves the
**vertical** separately from the pins' own elevations, since a ground click
knows the height the feature should have sat at. The panel shows exactly what
will be written before you commit, with a residual RMS: sub-metre means a good,
consistent fit; a large RMS means a click landed on the wrong feature.

Applying writes the corrected position, heading and elevation. If the fit needs
a scale change, that lands on the **asset**, not the surface — so it applies
everywhere that asset is used, in every project and org. The panel says so
before you press Enter.

Three things it will refuse or reduce, each on purpose:

- **Pins too close together** can't measure rotation or scale, so it applies the
  shift alone and says it did. That is still the commonest repair on a big site.
- **A fit that would write an implausible scale** is refused outright. Nothing in
  the unit ladder is more than a thousandfold out, so such a fit means a mis-click.
- **A stale frame** — the viewer's local origin moved after the geometry was
  placed — is refused, because every pin then measured that shift rather than the
  misplacement.

## Related

- [Terrain & Surfaces](terrain-surfaces.md) — the surveyed ground and terrain
  the control points align
- [Import Studio](import-studio.md) — importing site models
- [CAD Coordinates & Placement](cad-placement.md) — where an imported CAD drawing
  lands, and drawings on a local mine grid

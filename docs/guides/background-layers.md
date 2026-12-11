# Background Layers

The background world a project renders — satellite imagery, terrain
elevation, and large 3D Tiles datasets — is configured per project from a
shared **layer catalog**. The project sets what everyone sees by default;
each viewer can then show or hide layers for themselves without changing
anyone else's view.

## The Layers widget

In the project's **3D Viewer**, click the layers button (top-left) to open
the panel:

- **Toggle** a layer on or off **in your own view**. Nothing is saved and
  nobody else's viewer changes; reloading returns to the project defaults. At
  most one imagery, one terrain and one Google 3D Tiles layer render at a time
  — showing another one swaps it in.
- **Defaults** (org and project admins) sets what everyone sees when they open the
  project: one switch per layer, plus the per-client surface defaults (see
  [Terrain & Surfaces](terrain-surfaces.md)).
- **Ordering** is stored per layer.
- **Add layer** opens the catalog browser (see below).
- A warning icon appears when the catalog entry behind a layer changed since
  it was added (URL moved, key rotated) — click it to update the project's
  copy.
- **Two ground layers are on** appears when more than one shown layer draws
  the ground: imagery, Google Photorealistic 3D Tiles, TurboTwin world
  terrain. It is a hint: show only one of them to see a single ground.

A project that has never touched the panel renders the built-in defaults:
Esri World Imagery draped over Terrarium global elevation. The panel shows
these as *default* entries. Their switches, like every other layer switch,
change only your own view; an admin turns a default off for everyone in the
**Defaults** dialog.

Below the background layers, a **Terrain & surfaces** section lists the
project's georeferenced ground geometry — surveyed terrain, pit shells, haul
roads — with the same toggle/order controls plus a per-surface clip switch.
See [Terrain & Surfaces](terrain-surfaces.md).

## Where layers come from

**Catalog.** Two tiers, browsed together:

| Tier | Managed by | Typical content |
|---|---|---|
| Global | TurboTwin platform | open data: Esri imagery, Terrarium DEM, public national tilesets |
| Organization | org admins | licensed/keyed providers, the org's own basemap datasets |

The global tier ships with the viewer:

| Layer | Kind | What it is |
|---|---|---|
| Esri World Imagery | Imagery | Global satellite and aerial imagery. |
| Terrarium global elevation | Terrain | Global elevation (Mapzen / AWS Open Data). |
| TurboTwin world terrain | 3D Tiles | Global terrain from Copernicus DEM GLO-90 with NASA Blue Marble imagery baked in. Coarse: for a whole-world view, not for site detail. Off until a project adds it. |

**From asset.** Any asset with a `3dtiles` rendition (see
[3D Tiles Streaming](3d-tiles.md)) can be added as a world layer — the
project streams the tileset at its stored location. Local-frame tilesets
render at the project origin; georeferenced (ECEF / region) tilesets place
themselves on the globe in the project's frame automatically.

**External URL.** A public `tileset.json` or `.3tz` URL can be added
directly. Attribution text is required.

**Google Photorealistic 3D Tiles.** A special live-streamed layer kind: an
org admin sets it up once (see *API keys* below), then any project flips it
on from the widget. P3DT content is **never cached or stored** (Google's
terms) — tiles stream straight from Google on every view, the aggregated
data attributions and the Google logo render in the viewer overlay, and the
org's daily request cap is enforced client-side as a hard stop.

## Attribution

Every layer carries an attribution string, and the viewer renders the
attributions of all active layers in the corner overlay. This is a hard
requirement of most providers' terms (Esri, Google, Copernicus) — catalog
entries cannot be saved without one.

## API keys

Some providers (e.g. Google map tiles) require an API key. Keys are stored
in a private key table beside the org catalog entry and served to registered
org members through the `my_org_background_layer_keys` view (project
selections get theirs through `my_project_background_layer_keys`). Members
can still read the key **by
design** — map-tile keys ride in requests the browser makes directly to the
provider, so there is no way to keep them secret client-side. Protect the
key at the provider instead: restrict it by HTTP referrer (your TurboTwin
domain) and by API, and set a daily request cap both at the provider and on
the catalog entry.

Org admins manage keyed entries at **Organization → Layers**:

1. Click **Set up with API key** on the Google Photorealistic 3D Tiles card
   (or **Add layer** for any other keyed provider).
2. Paste the key — for Google, create it in the Cloud Console with the
   **Map Tiles API** enabled.
3. Confirm the provider-side-restriction checkbox (the form refuses to save
   a key without it): HTTP-referrer restriction to your web origins + API
   restriction to the specific API. Referrer-list gotcha: Google's `/*`
   wildcard does **not** match the bare origin, and browsers send only the
   origin as the referrer — so add both `your-domain/*` and the exact entry
   `https://your-domain/`, or every request is rejected.
4. Set the **daily request cap**. Google bills Photorealistic 3D Tiles per
   root (session-opening) request after a free monthly tier, and the cap
   counts exactly those — in-session tile streaming is free and uncounted.
   When it trips, no new sessions start until the next UTC day (per
   browser); a session already streaming keeps going. `0` disables the
   client-side stop (not recommended).

The entry then appears in every project's **Add layer** catalog browser for
that org; entries that require a key but don't have one yet are shown
disabled.

## Reference

| Behaviour | Detail |
|---|---|
| Selection scope | per project, shared by all members |
| Exclusivity | one enabled imagery + one terrain layer at a time; any number of 3D Tiles layers |
| Defaults | Esri World Imagery + Terrarium elevation when nothing is configured |
| Stale indicator | project copies of catalog specs are snapshots; the widget flags drift and re-syncs on click |

## Related

- [3D Tiles Streaming](3d-tiles.md) — building `3dtiles` renditions

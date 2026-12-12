# Choose background layers

Start with the imagery and elevation you need for the site. Your project
opens with Esri World Imagery over Terrarium elevation unless an admin
has set different defaults.

## The Layers widget

Open **Layers** at the top left of **3D Viewer**.

| Task | Action |
| --- | --- |
| Try a different view | Toggle a layer. Only your view changes. Reload to restore project defaults. |
| Change the opening view for everyone | As a project or organization admin, open **Defaults**. Set each layer and the Web and Unreal defaults for [terrain surfaces](terrain-surfaces.md). |
| Add data | Choose **Add layer** and select a source below. Each layer has a saved order. |
| Refresh an outdated URL or key | Select the warning icon to update the project's copy from the catalog. |
| Resolve **Two ground layers are on** | Choose which ground to display. Imagery, Google Photorealistic 3D Tiles and TurboTwin world terrain may overlap. |

You can show one imagery layer, one terrain layer and one Google 3D Tiles
layer at a time. Selecting another in the same category replaces the current
one. Other tilesets can coexist.

Use **Terrain & surfaces** below the background layers to control surveyed
ground, roads or pit shells, including their clipping order.

## Where layers come from

The catalog combines global and organization layers.

| Tier | Managed by | Typical content |
|---|---|---|
| Global | TurboTwin platform | open data: Esri imagery, Terrarium DEM, public national tilesets |
| Organization | org admins | licensed/keyed providers, the org's own basemap datasets |

The viewer includes these global entries.

| Layer | Kind | What it is |
|---|---|---|
| Esri World Imagery | Imagery | Global satellite and aerial imagery. |
| Terrarium global elevation | Terrain | Global elevation (Mapzen / AWS Open Data). |
| TurboTwin world terrain | 3D Tiles | Global terrain from Copernicus DEM GLO-90 with NASA Blue Marble imagery baked in. Use this for a global overview. Add it to the project to enable it. |

### Add a tileset

- **From asset** streams a [`3dtiles` rendition](3d-tiles.md) at the project's
  origin for local coordinates, or at its stored location for georeferenced
  ECEF or region tilesets.
- **External URL** accepts a public `tileset.json` or `.3tz` URL with attribution.
- **Google Photorealistic 3D Tiles** becomes available after an organization
  admin [configures a key](#api-keys). The viewer streams directly from
  Google, displays the Google logo and data attributions, and doesn't cache
  or store the content.

## Attribution

Provide attribution text when saving a catalog entry. The viewer shows
attributions for all active layers in the corner overlay.

## API keys

**Members can read browser map keys.** The browser sends the key directly to
the provider. Restrict the key at the provider before adding it. Set a quota
there as well as a local request cap.

As an organization admin, open **Organization → Layers**.

1. For Google Photorealistic 3D Tiles, enable **Map Tiles API** in the Google
   Cloud console. Restrict the key to that API and your web origins. Include
   both `https://your-domain/` and `https://your-domain/*` to cover requests
   that send only the origin.
2. Choose **Set up with API key** on the Google card, or **Add layer** for
   another provider.
3. Paste the key and confirm you've set the provider restrictions. The form
   requires this confirmation.
4. Set the **daily request cap**. For Google this counts root requests that
   open sessions. It skips subsequent tile requests in the same session.

The cap applies per browser. Reaching it blocks new sessions until the next
UTC day. Existing sessions continue. Avoid `0`, which disables the local
limit. Use provider quotas to manage usage across browsers.

The catalog now lists the entry in every project in the organization. Entries
that require a missing key stay disabled.

## Reference

TurboTwin stores keys separately from the catalog in a private table.
Registered members receive them through `my_org_background_layer_keys` or,
for a project selection, `my_project_background_layer_keys`. Each project
stores a snapshot of the catalog entry. Use the warning icon in **Layers**
to refresh it after a change.

## Related

- [3D Tiles Streaming](3d-tiles.md) — building `3dtiles` renditions

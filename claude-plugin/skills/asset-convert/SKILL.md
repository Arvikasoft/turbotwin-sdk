---
name: asset-convert
description: Convert 3D files between formats (IFC, USD, FBX, GLB) using TurboTwin's cloud asset-conversion service. Use when the user wants to convert a model file, import a BIM/CAD file into the asset module, or transform 3D assets between formats.
---

# 3D File Conversion

Convert 3D files between formats using TurboTwin's cloud asset-conversion service. It accepts IFC, USD/USDZ, FBX, GLB/glTF, OBJ, and STL files and produces web-ready GLB output with full metadata preservation.

## How It Works

The conversion pipeline uses the existing asset ingestion infrastructure:

1. The source file is a **rendition** of an asset in the asset module (uploaded via `upload_asset`, the launcher, or the webclient)
2. The `request_ingestion` tool calls the asset module's `request_asset_ingestion` procedure in rendition mode (asset id + source rendition id)
3. The service picks up the job, downloads the source rendition, converts it, extracts metadata
4. The result GLB is published as a new rendition of the SAME asset, with hierarchy, bounds, and BIM properties
5. The ingestion request transitions: Pending → Building → Completed/Failed

## Conversion Workflow

### Step 1: Check the connection

```
get_connection_status
```

Verify the asset module is connected. If not, `switch_org` / `switch_project` to a project that has an asset module deployed.

### Step 2: Get the source rendition

The source must be a rendition in the asset module. If the user has a local file, either:
- Use `upload_asset` (it returns the asset id and the rendition id), then continue with Step 3
- Use the webclient's "Convert File" drag-and-drop dialog (Assets page) — it uploads AND dispatches

For an asset that is already uploaded, find its source rendition id (`format` = the uploaded format, e.g. `ifc`):

```
query_table({ tableName: "my_asset_rendition", filterField: "assetId", filterValue: "<asset id>" })
```

### Step 3: Queue the conversion

```
request_ingestion({ asset_id: "<asset id>", rendition_id: "<source rendition id>", operation: "convert", format: "glb" })
```

The tool reads the asset's own scope, dispatches the job to the conversion service, and returns a `request_id`. `operation` also takes `lod_bake` (glb → LOD chain as a new version of the same rendition) and `tile_mesh` (glb → 3D Tiles rendition; `geo_origin` = `"lon,lat,h"` georeferences it). Both need a glb rendition with a published version.

Do not call `requestAssetIngestion` through `call_reducer`: it is an asset-module procedure, and `call_reducer` does not reach the asset module. The survey control-point import (`operation: "control_points"`) is not available through these tools.

### Step 4: Monitor progress

```
ingestion_status({ request_id: "<request_id>" })
```

Poll this every 10-15 seconds. Status transitions:
- `Pending` → request received, waiting for the service to pick it up
- `Building` → the conversion is running
- `Completed` → GLB uploaded to asset module
- `Failed` → check the `error` field for details

### Step 5: Verify the result

Once status is `Completed`, the asset has a new `glb` rendition:

```
query_table({ tableName: "my_asset_rendition", filterField: "assetId", filterValue: "<asset id>" })
```

Check its metadata. `asset_metadata` is keyed by version, not by asset: use the glb rendition's `currentVersionId`:

```
query_table({
  tableName: "asset_metadata",
  filterField: "versionId",
  filterValue: "<currentVersionId of the glb rendition>"
})
```

Expected metadata keys:
- `hierarchy` — scene graph node list (paths matching glTF node names, types, triangle counts). Structure + identity only for IFC — property sets live in the sidecar (below)
- `mount` — mount configuration for the viewer
- `geo_origin` — geospatial coordinates (if source had them)
- `conversion_info` — source format, converter version, timestamp

IFC conversions additionally produce:
- `ifc/schema`, `ifc/project_name`, `ifc/element_count`, `ifc/triangle_count`, `ifc/pset_elements` — summary keys
- `ifc/site_lat` / `ifc/site_lon` — decimal degrees from the IfcSite georeference (when declared)
- an **`ifc_elements.json` sidecar file** on the glb version (not a metadata key): the full per-element property-set index `{elements: [{globalId, name, ifcClass, path, properties}]}` — fetch its `download_url` from the version's files to query element properties; the webclient's element search reads the same file

## Supported Format Conversions

| Input | Output | Metadata preserved |
|-------|--------|-------------------|
| IFC (2x3, 4, 4x3) | GLB | Full: property sets, spatial structure, materials, geospatial. One named node per element (`IfcClass:GlobalId`), `ifc/*` + `hierarchy` metadata keys; per-element identity survives into 3D Tiles feature tables. A legacy IFC path (geometry only, `pset:*`/`qto:*` glTF extras) still exists but is not the default |
| USD/USDC/USDA/USDZ | GLB | Good: hierarchy, custom attributes, materials (MaterialX) |
| FBX | GLB | Good: hierarchy, custom properties, animations. Lossy: PBR materials |
| GLB/glTF | GLB | Full round-trip (re-export with metadata enrichment) |
| OBJ | GLB | Geometry + materials only |
| STL | GLB | Geometry only (no materials, no hierarchy) |

## Metadata Convention

The conversion service uses `tt:` prefixed custom properties that survive format conversion:

- `tt:twin_id` — digital twin identifier
- `tt:dtmi` — DTDL model identifier
- `tt:geo_lat`, `tt:geo_lon`, `tt:geo_alt` — geospatial coordinates
- `tt:prop:*` — DTDL property values

IFC identity travels in the glTF **node names** (`IfcClass:GlobalId`, nested
under the spatial structure) — that is what the tilers, scene-node extraction
and click-to-element resolve through. Property sets are NOT embedded in the
GLB; they live in the `ifc_elements.json` sidecar (above). (`pset:*`/`qto:*`
glTF extras are only produced by the legacy IFC path.)

## Renditions and Unreal

All renditions hang off the same asset, and one format-free `model_asset_binding` row (`link_model_asset`) links that asset to the DTMI — each client then picks the rendition it can render. Unreal `.pak` files are cooked locally in the user's editor, not by this service.

## Troubleshooting

- **Status stuck on Pending**: The conversion service may not be running or configured for this instance. Check with the admin.
- **Status Failed with "download" error**: The source rendition has no published version. Publish it and retry.
- **Status Failed with an IFC parsing error**: The file may use unsupported IFC features or be malformed.
- **No new rendition after Completed**: The upload step inside the conversion job failed. Ask the admin to check the service logs.

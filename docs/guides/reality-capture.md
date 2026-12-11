# Bringing Reality-Capture Data into TurboTwin

TurboTwin ingests reality-capture **products** — meshes, point clouds, and
Gaussian splats produced from drone photos, laser scans, or any other
capture method. Reconstruction itself (turning raw photos into a 3D model)
runs in your own tooling, on your own hardware or cloud. That openness is
deliberate: any reconstruction tool that emits a standard format — glTF/GLB,
LAS/LAZ, or a 3D Gaussian Splatting `.ply` — feeds straight into TurboTwin.
Once uploaded, the platform takes over: converting, tiling, and streaming the
result as [3D Tiles](3d-tiles.md) alongside the rest of your twin.

## Drone and aerial photos

Process your photo set with [OpenDroneMap](https://www.opendronemap.org/)
(ODM) on your own hardware or in the cloud, then upload the outputs.

Two of ODM's outputs map directly onto TurboTwin's ingest paths:

| ODM output | Upload as | TurboTwin does |
|---|---|---|
| Textured mesh (`--gltf`, a GLB) | mesh asset | tiles it into streamable 3D Tiles 1.1 |
| Georeferenced point cloud (LAS/LAZ) | point-cloud asset | tiles it into streamable 3D Tiles 1.1 |

A minimal run that produces both:

```bash
docker run -ti --rm \
  -v /path/to/datasets:/datasets \
  opendronemap/odm --project-path /datasets my-site \
  --gltf
```

The textured model lands in `odm_texturing/` as a `.glb`, and the
georeferenced point cloud lands in `odm_georeferencing/` as `.laz` — ODM
produces the point cloud by default, no extra flag needed. Upload either (or
both) through **Assets → New Asset**.

!!! warning "Don't use ODM's `--3d-tiles` flag"
    ODM can also emit a `--3d-tiles` output directly, but it's the legacy 3D
    Tiles 1.0 format (`b3dm`/`pnts`), which TurboTwin's viewer does not load.
    Upload the GLB or LAS/LAZ instead and let TurboTwin's own tiling produce
    a 3D Tiles 1.1 tileset — that's the supported path.

One more detail worth knowing: ODM's `--gltf` output is Draco-compressed by
default. TurboTwin ingests that fine — no extra flag or pre-processing
needed.

## Laser scans

If your scanner (or scan-processing software) already exports LAS or LAZ,
upload it directly as a point-cloud asset — no conversion needed. TurboTwin
tiles point clouds automatically on import; see
[3D Tiles Streaming](3d-tiles.md) for the size limit and how streaming works
once the tileset exists.

## E57 scans

E57 isn't natively supported yet. If your scanner's native export is E57,
convert it to LAS/LAZ first with a free tool such as
[CloudCompare](https://www.cloudcompare.org/), then upload the converted
file as you would any other laser scan.

## Gaussian splats

Train a 3D Gaussian Splatting model on a workstation with whatever trainer
you prefer — for example, an Apache-licensed toolkit such as nerfstudio's
`splatfacto` — then upload the standard 3DGS `.ply` output. TurboTwin
detects the 3DGS header on upload and ingests it as a splat asset, which
tiles into 3D Tiles with the standard vertex-colour fallback for renderers
without Gaussian-splat support.

A plain mesh `.ply` is **not** the same thing: TurboTwin only accepts `.ply`
files carrying the 3DGS training header, and rejects a mesh `.ply` with a
clear message rather than silently mis-ingesting it. Export mesh data as GLB
instead.

## Where to upload

Two surfaces accept these uploads:

- **The webclient** — **Assets → New Asset** accepts GLB/glTF, LAS/LAZ,
  and 3DGS `.ply` alongside the other supported asset formats.
- **AI assistants** — the MCP `upload_asset` tool uploads a local file the
  same way; see the [MCP server tools reference](../mcp-server/setup.md).

Either path produces the same asset, with the same automatic tiling.

## Related

- [3D Tiles Streaming](3d-tiles.md) — how uploaded meshes, point clouds, and
  splats get tiled and streamed, and how automatic tiling thresholds work
- [Survey Control Points](survey-control-points.md) — aligning an imported
  model onto surveyed ground truth

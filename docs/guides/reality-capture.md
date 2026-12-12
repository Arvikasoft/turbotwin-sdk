# Import a drone survey or laser scan

Process raw photos and scans in your reconstruction tool first. Upload a
GLB or glTF mesh, LAS or LAZ point cloud, or 3D Gaussian splat (`.ply`)
to **Assets → New Asset**. TurboTwin can then stream the result as
[3D Tiles](3d-tiles.md).

## Drone and aerial photos

Process your photo set with [OpenDroneMap](https://www.opendronemap.org/)
(ODM) on your own hardware or in the cloud, then upload the outputs.

To generate a textured model and a point cloud, place the photos under
`my-site/images` inside your datasets directory. Replace `/path/to/datasets`
with its absolute path and run the following command.

```bash
docker run -ti --rm \
  -v /path/to/datasets:/datasets \
  opendronemap/odm --project-path /datasets my-site \
  --gltf
```

| File to upload | Where to look |
| --- | --- |
| Textured mesh (`.glb`) | `odm_texturing/`. TurboTwin accepts the default Draco compression. |
| Georeferenced point cloud (`.laz`) | `odm_georeferencing/`. ODM generates the point cloud by default. |

!!! warning "Use the mesh or point cloud as your source"
    Avoid legacy 3D Tiles 1.0 output (`b3dm` or `pnts`) from `--3d-tiles`.
    TurboTwin's viewer needs 3D Tiles 1.1. Upload the GLB or LAS/LAZ
    and [build tiles in TurboTwin](3d-tiles.md).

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

Train a model in your preferred tool, such as nerfstudio's `splatfacto`.
Export a 3DGS `.ply` and upload it. TurboTwin checks the 3DGS header.
For an ordinary mesh, export GLB instead. A mesh `.ply` will fail this check.

Choose **Build 3D Tiles** on the `gsplat` rendition. The tiles include vertex
colors so viewers without Gaussian splat support can show a point cloud.

## Where to upload

Use **Assets → New Asset** in the web client. If you're working with an AI
assistant, see [`upload_asset` in the MCP guide](../mcp-server/setup.md)
for local file uploads. Check **Renditions** after import to see which
formats are available.

## Related

- [3D Tiles Streaming](3d-tiles.md) — how uploaded meshes, point clouds, and
  splats get tiled and streamed, and how automatic tiling thresholds work
- [Survey Control Points](survey-control-points.md) — aligning an imported
  model onto surveyed ground truth

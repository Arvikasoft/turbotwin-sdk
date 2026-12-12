# Align a model with survey control points

Use a surveyed marker to check whether a feature in the model lines up with
the site. If it doesn't, [fit the model to the markers](#aligning-a-model-the-alignment-tool).
You can also use visible features on satellite imagery when no markers are available.

## Importing points

Use the project Writer workflow if you have the coordinates. Use the platform
job if you need to derive latitude and longitude from a projected grid.
Importing a point with the same name updates it and keeps its visibility.

### Points with every coordinate already computed

As a project **Writer**, call the Core `import_control_points` reducer
through the SDK or the [MCP server](../mcp-server/setup.md) tool `call_reducer`.
Use `get_reducer_info` for exact fields. Supply the point name, grid and ground
easting, northing and elevation, WGS 84 latitude and longitude, elevation in
metres and a datum label. This route leaves the Asset Service unchanged.

### The platform import job

The SDK can start a job to derive geographic coordinates from a JSON file.
The web client and MCP tools don't start this job. First check whether
the organization's Asset Service can write to your project.

!!! warning "Changing the Asset Service interrupts the entire organization"
    Deregistering the service stops uploads, downloads, model and thumbnail
    loading, and conversions until the new token arrives. Queued conversions
    are lost. The replacement gains write access to **every database in the
    selected project**. Schedule a maintenance window or use the Writer
    workflow above.

#### Prepare the file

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

#### Check the service and permissions

An organization has one Asset Service. It can write to one project at a
time. As an **OrgAdmin**, open **Organization → Services** and check its
**Project**. **Project #0** means organization-wide access, which doesn't
allow writes to project databases. If your project is already selected,
skip to the permission sync in step 4.

1. Check that the target project is **Active** in **Organization → Projects**.
   Only active projects appear during registration.
2. During the maintenance window, open the Asset Service and choose
   **Deregister**. The outage begins now.
3. Select **Register Service → Asset Service**. Choose a new name because
   the revoked service still holds its old name. Select the project and
   register. Open the new service and wait for a timestamp under **Token →
   Provisioned**. The service status alone is insufficient. If the field
   still reads `-` after a few minutes, contact support. Assets remain
   unavailable until the token arrives.
4. In **Organization → Projects**, open the target project's menu and
   select **Resync Permissions** or wait for the hourly sync. Jobs started
   before permissions arrive will fail.
5. To release the old name after recovery, select **Show revoked**, check
   the old service carefully and choose **Delete Permanently**.

#### Submit and check the job

Call `requestAssetIngestion` on the organization's asset module. Use a new
`requestId`, set the following fields and leave the remaining fields empty.

| Field | Value |
| --- | --- |
| `operation` | `"control_points"` |
| `sourceUrl` | A URL where the job can download your JSON |
| `targetModule` | `{org}-{project}-core` |
| `scope` | The same `{project}` |
| `format` | `"json"` |
| `assetId`, `sourceRenditionId` | `0` |

Check the markers or Core's `project_control_point` rows after import.
The request normally ends **Completed**. On older versions, the job may
stay **Building** and fail after two hours even if the points loaded.

## Seeing them in 3D

Each enabled point appears at its surveyed position. Compare its marker with
the same feature on the model. Select the marker to copy grid, ground,
geodetic, local east-north-up (ENU, metres) and Earth-centered, Earth-fixed
(ECEF) coordinates.

## Reading any point's coordinates

Press **C** to cycle through geodetic, grid, ground, ENU and ECEF coordinates
for the camera's orbit focus. Grid and ground readings use the projection
derived from the loaded control points.

## Aligning a model — the alignment tool

1. Press **F4**. Click a feature on the misplaced model first, such as an
   existing building corner. Choose something you can identify on site.
2. Click its true position. Survey markers take priority under the cursor.
   If you have none, click the corresponding point on the ground.
3. Repeat with widely spaced features. Two pairs define a fit. Add a third
   or more to check it. Numbered rings connect each model point (`1m`) to
   its target (`1t`). Press **H** to hide obstructing geometry and keep
   the pins visible.
4. Review the proposed position, heading, elevation and scale. **A scale
   change affects every use of the asset across projects and organizations.**
5. Press **Enter** to apply once you've checked the fit and its scope.

The horizontal fit uses yaw, uniform scale and translation. Elevation is
calculated separately. The root mean square (RMS) residual measures how
closely the fitted points match the targets. If it's large for your site,
check for mismatched features. A small residual alone doesn't verify accuracy.

| Problem | Result |
| --- | --- |
| Pins too close together | Only the shift is applied. Use more widely spaced points for rotation and scale. |
| Implausible scale | The tool rejects the fit. Check the selected features and units. |
| Local viewer origin changed after placement | The tool rejects the stale coordinate frame. Recheck placement before aligning again. |

## Related

- [Terrain & Surfaces](terrain-surfaces.md) — the surveyed ground and terrain
  the control points align
- [Import Studio](import-studio.md) — importing site models
- [CAD Coordinates & Placement](cad-placement.md) — where an imported CAD drawing
  lands, and drawings on a local mine grid

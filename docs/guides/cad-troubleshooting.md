# Troubleshoot a CAD import

Find the stage where your [CAD import](cad-survey-import.md) stopped. If a
model converted successfully but doesn't appear in 3D, check its project,
position and layer before uploading again.

## Upload and conversion

| Message or problem | What to do |
| --- | --- |
| **You need the Writer role on this project's assets** | Ask your project admin for Writer access. |
| **Already imported as …** | Select **Open** to see the existing asset. To create a separate copy, continue with a different **Asset Name**. To revise the original, [replace the file](cad-update-drawing.md). |
| **DWG import is not available yet** | Export the drawing as DXF. |
| **This drawing holds no 3D faces** | Export the surfaces as `3DFACE` triangles or STL. Linework alone won't produce a model. |
| **CAD import needs an update of your workspace's asset service** | Ask your organization admin to apply pending updates under **Operations → [Module Updates](module-updates.md)**. |
| The upload stops on a slow network | Compress the DXF into a ZIP and start again. Uploads can't resume. |
| **Not converted: …** in **Done** | Open the failed layer's asset and retry conversion. |

## Position and visibility

| Message or problem | What to do |
| --- | --- |
| **This lands N km from this project's location** or the map shows the wrong site | Check the EPSG code and UTM zone. For an existing model, [change the coordinate system](cad-change-coordinate-system.md). Use **Add anyway** only after [confirming the location](cad-placement.md#far-from-the-project). |
| **This model is stored in the assets of project …** | Check [Scope](cad-reference.md#scope). You can add the model in the source project, import it into your intended project, or ask an organization admin to add the source project to your project's asset read list. Project layers can use the project's own assets, organization assets and assets from that list. |
| **Not in this project's 3D view yet** | Check the distance warning and project location first. Then select **Add to project** on the asset page. |
| **Position out of date** | Select **Update** on the asset page. |
| **The model could not be added to the project's layers** | Select **Retry**. |
| A surface is missing from the viewer | Check **Project Config → Project Location**. If the project has no location, you can also select **Use this model's location for the project** in **Done**. This changes the center for everyone. If you left the import early, open the asset and select **Add to project**. |
| The viewer stays black | Check hardware acceleration in a recent Chrome or Edge release, or try a different computer. |

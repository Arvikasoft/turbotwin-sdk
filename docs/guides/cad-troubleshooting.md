# CAD Import Troubleshooting

This page lists the messages and problems of the [CAD & Survey
Import](cad-survey-import.md), and tells you what to do.

| Message or problem | What to do |
|---|---|
| "You need the Writer role on this project's assets." | Ask your project admin for the Writer role. |
| "Already imported as …" in the **New Asset** window | The same file is already in the project. Click **Open** to go to it. To import it again, continue with Step 1 of the import. If the name is already used, type a different **Asset Name**. |
| "DWG import is not available yet" | Export the drawing as DXF and import the DXF. |
| "This drawing holds no 3D faces." | The drawing has only lines. Export the surfaces as 3D faces (triangulations), or as STL. |
| "CAD import needs an update of your workspace's asset service." | Tell your org admin to apply the pending module updates (**Operations → Module Updates**, see [Module Updates](module-updates.md)). |
| "This lands N km from this project's location." | Check the EPSG code. For a model that is already imported, click **Change coordinate system** on the asset's page. See [Change a CAD Drawing's Coordinate System](cad-change-coordinate-system.md) and [Far from the project](cad-placement.md#far-from-the-project). |
| "This model is stored in the assets of project …" | The asset was saved in another project's assets (on the Done step: in [Step 1 of the import](cad-survey-import.md#step-1-start-a-new-asset) you selected a different **Scope**). A project's layers show only its own assets, the organization's and those on its asset read list. Import the drawing again with your project in **Scope**, add it from that project, or ask an org admin to add that project to your project's asset read list. |
| "Not in this project's 3D view yet." on an asset's page | Click **Add to project**. If the message says the model lands N km away, the EPSG code is probably wrong: click **Change coordinate system** and fix it. Click **Add anyway** only if the position is correct. If the message says the project has no location, set the location first under **Project Config → Project Location**. |
| "Position out of date." on an asset's page | Click **Update**. |
| "Not converted: …" on the Done step | A layer failed. Open that asset later and convert it again. |
| "The model could not be added to the project's layers." | Click **Retry**. |
| The model is in the wrong place on the map | The EPSG code is probably wrong. Click **Change coordinate system** at the top right of the asset's page. See [Change a CAD Drawing's Coordinate System](cad-change-coordinate-system.md). |
| The model does not show in the 3D viewer | The viewer shows surfaces only when the project has a location. Use **Use this model's location for the project** on the Done step, or set it under **Project Config → Project Location**. If you left the window before the Done step, click **Add to project** on the asset's page. |
| The 3D viewer stays black | Your browser cannot use the graphics card. Use an up-to-date Chrome or Edge with hardware acceleration on, or use a different computer. |
| The upload stops on a slow network | Put the DXF in a zip file and try again. The upload cannot resume. |

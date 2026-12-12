# Save and share a camera view

Save a camera angle and notes so teammates can return to the same spot.
For example, save **North ramp, looking toward crusher** and note which
clearance you want the team to check.

## Opening the panel

Select **Saved views** (camera icon) beside **AI Render** on the left rail.
Each row shows the screenshot, name, first line of notes, client and capture
time. **Bevy** means the web viewer. A star marks the start view.

Select a row to jump directly to it. All project members can open views.
If the button is missing, ask your admin to check [module updates](module-updates.md).

## Saving and changing views

With **Writer** access, frame the scene, select **+** and enter a name and
optional notes. The screenshot is a 640 × 360 JPEG of the scene without
the controls. Open the row menu to make changes.

| Action | Result |
| --- | --- |
| **Retake screenshot** | Return to the saved camera and capture the latest scene there. |
| **Update to current view** | Replace the camera position and screenshot with the current ones. |
| **Edit name and notes** | Update the description. |
| **Set as start view** or **Clear start view** | Change where the project opens for everyone. |
| **Delete** | Remove the view for everyone. Deleting the start view clears it. |

## In the Unreal client

Open **Saved views** beside the camera controls on the HUD rail. Both clients
share one list. Writers can use **Save current view** or the row buttons to
make the same changes as in the web client. Select delete twice to confirm.
A screenshot taken here replaces the shared image and displays **Unreal**
as its source.

## The start view

Both clients start at the saved camera when the scene loads. To return,
select **Go to start view** below **Fit to view**. With no start view, the
button reads **Go to project location**.

The project's **Project Quick Access** card uses the start view screenshot
or a folder icon if no start view is set.

## Good to know

- A view is stored as two points: where the camera is and what it looks at.
  The web viewer and the Unreal client have a slightly different field of
  view, so the same view frames a little differently in each.
- Each retake stores a new image, so no browser keeps showing an old one.

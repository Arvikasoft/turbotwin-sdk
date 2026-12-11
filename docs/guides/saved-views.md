# Saved Views

A **saved view** is a named camera position in a project, with notes and a
screenshot: "crusher from the north ramp", "check if the valve should be
moved". Everyone who can open the project sees its saved views and can jump to
one. One view can be the project's **start view**: the project opens there,
and its screenshot becomes the picture on the project's card in the org
dashboard.

## Opening the panel

In the 3D viewer, the **Saved views** button (the camera) sits in the lower
part of the left tool rail, next to **AI Render**. It opens a list of the
project's views. Each row shows:

- the screenshot,
- the name, with a star when it is the start view,
- the first line of the notes,
- which client took the screenshot and when, for example "Bevy, 3 weeks ago"
  (Bevy is the web viewer, Unreal the desktop client).

Click a row to go there. The camera moves at once, without a flight. The
button is hidden when the project's database is older than saved views (an
org on manual module updates).

## Saving and changing views

Saving and changing views needs the **Writer** role in the project. Readers
see the list and can open views, nothing more.

- **Save the current view**: the **+** button in the panel header. Give it a
  name and, if you like, notes. The camera position and a screenshot are
  stored together.
- The **⋮** menu on a row:
  - **Retake screenshot**: goes to the view, waits a moment for the scene to
    load, and takes a new screenshot. The position stays as it was. Use it
    when the project has changed since the screenshot was taken.
  - **Update to current view**: stores where the camera is now, with a new
    screenshot, in place of the old position.
  - **Edit name and notes**.
  - **Set as start view** / **Clear start view**.
  - **Delete**: removes the view for everyone. Deleting the start view leaves
    the project without one.

The screenshot is a 640 by 360 JPEG of the 3D scene, without the panels and
buttons around it. A view saved or retaken from the Unreal client replaces the
screenshot the same way, and the row then says "Unreal".

## In the Unreal client

The Unreal client has the same list: the **Saved views** button on the HUD
rail, next to the camera controls, opens it. Everyone can go to a view; with
the **Writer** role the panel also has the name and notes boxes and **Save
current view**, and each row has buttons to retake the screenshot, update the
view to the current camera, edit the text, set or clear the start view (a
**Start view** label marks it), and delete (click twice). Going to a view is a
teleport, as in the web viewer.

## The start view

When a project has a start view, opening the 3D viewer or the Unreal client
puts the camera there as soon as the scene is ready. The **Go to start view** button at the top
right (under **Fit to view**) goes back to it at any time; in a project
without a start view the same button is **Go to project location**.

The project's card in the org dashboard (**Project Quick Access**) shows the
start view's screenshot. A project without one shows the folder icon.

## Good to know

- A view is stored as two points: where the camera is and what it looks at.
  The web viewer and the Unreal client have a slightly different field of
  view, so the same view frames a little differently in each.
- Each retake stores a new image, so no browser keeps showing an old one.

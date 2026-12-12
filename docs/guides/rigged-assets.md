# Animate rigged assets

To raise a loader's boom or turn a truck's wheels, create one Blender
animation clip for each **degree of freedom** (DoF). TurboTwin uses a
sensor reading, property or test slider to choose the pose or rotation
speed.

The GLB contains the whole rig. On import, TurboTwin reads each clip's
name, kind, range and unit into a rig manifest. Test the motion on the
asset page before connecting live data.

## Authoring the rig in Blender

Parent rigid parts to one another and animate each object's rotation
or translation. The viewer ignores armatures and skinned meshes.

!!! warning "Face the vehicle along +Y in Blender"
    Use +Y forward, +X right and +Z up. Blender exports +Y as −Z,
    the glTF forward axis. Facing +X makes the vehicle travel sideways.
    A positive X rotation raises the boom. Z controls yaw.
    For an existing asset, set **correction yaw** on the rendition.

!!! warning "Set the origin at ground level"
    TurboTwin places the model origin at the reported elevation. Rest
    the bottom of the wheels on `z = 0` in Blender. An origin above
    ground sinks the wheels into the surface, and one below ground
    makes them float. For an existing asset, use **correction offset**
    on the rendition.

### Create a clip for each degree of freedom

1. Key one Action from the mechanical minimum in the first frame to the maximum in the last. TurboTwin normalizes the duration.
2. Push the Action onto an NLA track named `dof.<name>`, for example `dof.boom_raise`. For four wheels spinning together, give each wheel a track with the same name. The exporter merges them into one clip.
3. Animate each object with a single DoF. Import warns if clips overlap on one object. To combine steering and wheel spin, rotate a parent pivot for steering and the wheel itself for spin.
4. Add a string property to the Blender **scene**. For `dof.boom_raise`, name the property `tt:dof:boom_raise` and use the following JSON as its value.

```json
{"min": -40, "max": 45, "unit": "deg", "default": 0.4, "kind": "position"}
```

| Kind | How to animate it |
|---|---|
| `position` (default) | Animate a pose over the real range in `min` and `max`. Here the boom moves from −40° to 45°. |
| `velocity` | Animate one cycle, such as a complete wheel revolution. Use cycles per second (`rev/s`). Start the keys at the scene start for a seamless loop. |

Extra fields such as `wheel_diameter_m` pass through to the manifest.
Without a scene property the clip uses a 0–1 range. Adjust that range
in the binding. Conversion and optimization align each clip to time zero.

## Import and testing

Upload a GLB or FBX. Conversion from FBX preserves the animation clips.
Open **Rig** on the asset page and drag each slider through its full
range. Check that the part moves in the expected direction, rotates
around the correct pivot and stops at the mechanical limits. A position
slider sets a pose. A velocity slider sets the rotation rate.

## Driving twins from data

Open **Visual → Default rig bindings** on the model. Bind each DoF once
and every twin of that model uses its own matching data.

| Source | Example |
|---|---|
| Telemetry | A `boom_angle` stream controls the boom. |
| Property | A `tray_raised` boolean switches between two positions in the desktop client. |
| Constant | A conveyor runs at a fixed speed. |
| Motion | Wheels or tracks rotate as the twin moves. |

For a single vehicle, open **Visual & 3D** on the twin. Choose
**Override** on an *Inherited* DoF to change its source or range.
**Clear** restores the model default.

### Map source values to movement

Position inputs map linearly from the input range to the clip range.
Values beyond the limits stop at the nearest end. The default range
comes from Blender, so a boom angle already in degrees needs no conversion.

- For velocity, set the output range in cycles per second. A pump running at 120 rpm turns twice per second.
- For a boolean property, use an input range of 0 to 1 to switch between two poses.
- A constant supplies the output directly, either a position from 0 to 1 or a rate in cycles per second.
- **Motion** needs no range. Wheel speed is ground speed divided by circumference (π × diameter).
- For nonlinear calculations, such as deriving a joint angle from cylinder data, bind the result of a [computed channel](telemetry.md).

Use **Smooth** to ease position changes over a set number of seconds.
The viewer also interpolates between samples, so a boom can move
continuously with just one reading per second. Set **Idle stop** on a
velocity DoF to slow it to a stop when readings go silent.

## Vehicles: wheels and steering for free

A position stream is enough to animate the wheels of a moving truck.
Use these exact names and kinds to enable automatic motion in both
the web viewer and desktop client.

| DoF name | kind | Driven by |
|----------|------|-----------|
| `wheel_spin` | `velocity` | Ground speed ÷ wheel circumference → revolutions per second. Reversing spins the wheels backwards. |
| `steering` | `position` | The steering angle implied by the turn rate at that speed (bicycle model), clamped to the authored range. Below a crawl the wheels return to centre rather than twitch on noise. |

The viewer measures wheel diameter from the mesh animated by
`wheel_spin`. Check **Rig → Wheel Ø (m)** against the actual tire.
The wheel turns once per circumference traveled.

For other names, such as `front_wheels` or `tracks`, bind **motion** in
the model's default rig bindings. This follows the movement on screen.
A live speed stream can arrive slightly ahead of the displayed position
and start the wheels turning too early.

You can supply the rolling diameter and wheelbase explicitly in Blender.

```
tt:dof:wheel_spin  →  {"min": 0, "max": 5, "unit": "rev/s",
                       "kind": "velocity", "wheel_diameter_m": 3.5}
tt:dof:steering    →  {"min": -35, "max": 35, "unit": "deg",
                       "kind": "position", "wheelbase_m": 6.0}
```

- `wheel_diameter_m` **overrides the measurement**. Declare it only when the
  wheel's geometry isn't its true rolling diameter (a tyre modelled with a
  wide flange, say). The Rig tab's Wheel Ø field edits the same value after
  upload.
- `wheelbase_m` is the distance between front and rear axles. It determines the steering angle for a given turn rate. The default is 5 m.
- **Positive steering turns right**, clockwise from above. With +Y forward, the `max` end of the clip uses a negative Z rotation.
- **Forward wheel spin** rotates around negative X for an axle along X. Key the clip `0 → -360`.
- Declare `deg` or `rad` for `steering`. Without an angular unit, the viewer skips derived steering. You can still bind it to a stream.

Explicit bindings take precedence for that DoF only. For example, a
steering-angle sensor can drive `steering` while `wheel_spin` continues
to follow the truck's movement.

## Limits and notes

- Rigid hierarchies only: armatures/skinned meshes are ignored by the
  viewer.
- Rebinding replaces the previous source. A twin override
  fully replaces the model default for that DoF.
- Numeric streams and numeric/boolean properties drive DoFs; convert other
  types via a computed channel.
- Property-driven DoFs currently animate only in the desktop client.
- Clips with arbitrary names (marketplace assets) upload fine and appear as
  *untyped clips* on the asset page's rig tab — promote one to a DoF (name,
  kind, range) to make it bindable.
- LOD generation preserves the rig — decimated levels keep their clips and
  respond to the same bindings.

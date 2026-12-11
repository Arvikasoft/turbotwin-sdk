# Rigged Assets

Mobile equipment — haulers, loaders, drills, cranes — needs to *move* to read
as a living digital twin: wheels spin and steer, booms raise, buckets curl.
TurboTwin drives these articulations from a **rig** you author once in
Blender. Each degree of freedom (DoF) is an ordinary named animation clip;
at runtime the platform never "plays" the clip — it **seeks** it to the
position your telemetry (or a test slider) commands.

The rig travels inside the GLB itself: no sidecar files, no custom formats.
On import, TurboTwin extracts a **rig manifest** describing every DoF (name,
kind, engineering range, unit), which powers the asset page's test sliders
and the twin's telemetry bindings.

## Authoring the rig in Blender

Model the machine as a **rigid part hierarchy** — parented objects, animated
with plain object rotation/translation. Armatures and skinned meshes are not
supported (and not needed: hydraulic arms, wheels, and masts are rigid
bodies).

!!! warning "Face the vehicle **+Y** in Blender (forward), Z up"

    TurboTwin points a twin along its heading by rotating a **−Z-forward**
    model — the glTF convention. Blender's exporter maps **+Y → −Z**, so a
    vehicle must be modelled **driving toward +Y**, with **+X** to its right
    and **+Z** up. Model it facing +X (the natural-feeling choice) and it will
    drive **sideways**, 90° off its heading, at every site.

    The same axes decide the rig senses: with forward = +Y, the **pitch axis is
    X** (a boom raises with a positive X rotation) and the **yaw axis is Z**.

    If you inherit a model that faces the wrong way, don't re-author it — set
    the rendition's **correction yaw** on the asset page instead.

!!! warning "Put the model **origin at the ground-contact point**"

    A twin is placed with its **model origin** at the elevation its telemetry
    reports. So the origin must be the point that touches the ground — for a
    vehicle, the bottom of the wheels (`z = 0` in Blender, with the wheels
    resting on it).

    An origin at the chassis centre makes the machine float; an origin above
    the wheels makes it sink. The error is exactly the offset, and it is the
    most common reason a correctly-placed vehicle looks half-buried.

    For a model you can't re-author, use the rendition's **correction offset**
    on the asset page — the same fix-up that carries correction yaw.

For each degree of freedom:

1. **Key one Action** that sweeps the DoF's full mechanical range: the first
   frame is the minimum, the last frame the maximum. Duration doesn't matter
   — the clip is normalized at runtime.
2. **Push the Action onto an NLA track named `dof.<name>`** (e.g.
   `dof.boom_raise`). The track name becomes the exported clip name. A DoF
   that moves several objects (four spinning wheels) gets one same-named
   track per object — the exporter merges them into a single clip.
3. **One node, one DoF.** Two clips animating the same object is an
   authoring error (import warns). Steering and wheel-spin coexist by
   putting the steering rotation on a parent pivot and the spin on the wheel
   itself.
4. **Declare the range** as a custom property on the Blender **scene**
   (string value, JSON):

   ```
   tt:dof:boom_raise  →  {"min": -40, "max": 45, "unit": "deg",
                          "default": 0.4, "kind": "position"}
   ```

   - `kind: "position"` (the default) — the DoF is a pose, seeked to a
     value. `min`/`max` are the real engineering range the clip endpoints
     represent.
   - `kind: "velocity"` — the DoF is a continuous motion (wheel spin, drill
     rotation). Author the clip as **one cycle** (e.g. one wheel
     revolution) and declare the unit in cycles per second (`rev/s`).
   - Extra fields (e.g. `wheel_diameter_m`) pass through to the manifest
     untouched.

   A DoF without a property still imports, with a normalized 0–1 range you
   can compensate for in the binding mapping.

Continuous loops should start their keys at the scene start so the cycle
wraps seamlessly — TurboTwin's processing pipeline also rebases clips to
t = 0 automatically when it converts or optimizes the asset.

## Import and testing

Upload the GLB like any other asset (or an FBX — the conversion to GLB
preserves the clips). The rig manifest is extracted automatically on upload.

On the asset's detail page, a **Rig** panel appears with one slider per DoF,
labeled in the authored engineering units. Dragging a slider drives the 3D
preview live — this is the authoring feedback loop: verify ranges, signs,
and pivots before the asset ever meets telemetry. Position DoFs glide
smoothly to the slider value; velocity DoFs spin at the commanded rate.

## Driving twins from data

Bindings live at two levels, and the model level is where fleets get cheap:

- **Model defaults** — the model's **Visual** tab gains a **Default rig
  bindings** table when the model's asset carries a rig. Bind each DoF once
  by **telemetry or property name** (`speed_kmh`, `tray_raised`) and every
  twin of the model animates from its own matching data. A third source
  kind, **constant**, drives always-on ambient motion (a conveyor, a flag)
  with no data at all. A fourth, **motion**, rolls a velocity DoF from the
  twin's own movement — the source for wheels and tracks (see
  [Vehicles](#vehicles-wheels-and-steering-for-free)).
- **Per-twin overrides** — the twin's **Visual & 3D** tab shows the same
  table with each un-overridden DoF marked *Inherited*; Override binds just
  that twin (a different source, tighter ranges), Clear returns it to the
  model default.

Mapping rules, both levels:

- The source value maps **linearly** from `[in min, in max]` onto the DoF's
  motion range, clamped at the ends. The defaults are the ranges authored in
  Blender, so a boom-angle stream already in degrees binds with two clicks.
- Velocity DoFs also take an output range in clip cycles per second — e.g.
  a pump-speed stream in rpm maps to impeller revolutions per second. For
  wheels, bind **motion** instead: it needs no range.
- Boolean properties arrive as 0/1 — bind them over an input range of 0..1
  to toggle a position DoF (a raised tray, an open gate). Constants skip the
  mapping entirely: the value IS the output (position 0..1, or cycles/sec).
  So does motion: the wheel turns at ground speed ÷ (π × wheel diameter).
- Anything beyond a linear map (unit conversions, kinematics from cylinder
  pressures) belongs in a [computed channel](telemetry.md) feeding a derived
  stream, which you then bind.

Two timing knobs round the motion off: **Smooth** (position DoFs) eases each
change over the given seconds instead of snapping, and **Idle stop**
(velocity DoFs) winds the motion down when the data goes silent for that
long — a truck that stops reporting stops spinning its wheels instead of
rolling forever.

The viewer also smooths between samples — a 1 Hz boom-angle stream sweeps
continuously rather than stepping once a second.

## Vehicles: wheels and steering for free

A machine that reports only *where it is* — a hauler with a GPS position
stream and nothing else — still looks alive. TurboTwin derives the two
motion DoFs from how the twin is actually moving:

| DoF name | kind | Driven by |
|----------|------|-----------|
| `wheel_spin` | `velocity` | Ground speed ÷ wheel circumference → revolutions per second. Reversing spins the wheels backwards. |
| `steering` | `position` | The steering angle implied by the turn rate at that speed (bicycle model), clamped to the authored range. Below a crawl the wheels return to centre rather than twitch on noise. |

Name the DoFs exactly that, and the wheels match the ground on their own:
rotation is tied to distance travelled (`revolutions = distance ÷ π·diameter`),
so a wheel turns once per circumference rolled and never skates. **The wheel
diameter is measured from the mesh your `wheel_spin` clip animates** — you do
not have to declare it. Nothing to author, nothing to keep in sync when the
model changes. Both the web viewer and the desktop client do this.

Wheels under another name (`front_wheels`, `rear_axle`, `tracks`) roll the
same way once bound to the **motion** source, each at its own diameter. Bind
it once in the model's **Default rig bindings** and every twin of the model
follows. Prefer motion over binding a speed stream: the viewer plays
positions slightly behind live, while a speed stream arrives live, so a
speed-bound wheel starts turning before the vehicle visibly moves. Motion is
measured from the movement you see, so wheels and ground stay in step.

The asset page's **Rig** tab shows each velocity DoF's **Wheel Ø (m)**. Check
it against the real tyre: it is the one number that sets how fast the wheels
turn.

Two optional extras override or refine that:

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
- `wheelbase_m` (front-to-rear axle distance) sets how hard the wheels crank
  for a given turn rate. Defaults to 5 m — worth declaring, it's one number
  and it's the difference between a lazy and a twitchy-looking steer.
- **Sign convention: positive steering = turning right** (clockwise seen
  from above). Author the clip so its `max` end is a right-hand lock — with
  forward = +Y that is a **negative** rotation about Z.
- **Wheel spin must roll forward.** With forward = +Y and the axle along X,
  rolling forward is a *negative* X rotation (the top of the wheel moves the
  way the machine does). Key the clip `0 → -360`, not `0 → 360`, or the wheels
  turn backwards while the truck drives forwards.
- `steering` must declare an angular `unit` (`deg` or `rad`) — without a real
  scale there is nothing to map a computed angle onto, so the derived
  steering is skipped (the DoF still works when bound to a stream).

An explicit binding always wins: bind `steering` to a real steering-angle
sensor and the derived value steps aside for it, while `wheel_spin` keeps
being derived. Nothing needs configuring for the derived path — a rigged,
correctly-named hauler with a position stream rolls and steers the moment it
loads.

## Limits and notes

- Rigid hierarchies only: armatures/skinned meshes are ignored by the
  viewer.
- One source per DoF per level (rebinding replaces it); a twin override
  fully replaces the model default for that DoF.
- Numeric streams and numeric/boolean properties drive DoFs; convert other
  types via a computed channel.
- Property-driven DoFs currently animate in the desktop client only; the
  web viewer follows.
- Clips with arbitrary names (marketplace assets) upload fine and appear as
  *untyped clips* on the asset page's rig tab — promote one to a DoF (name,
  kind, range) to make it bindable.
- LOD generation preserves the rig — decimated levels keep their clips and
  respond to the same bindings.

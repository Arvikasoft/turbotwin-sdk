/**
 * PostMessage protocol between an embedding host (the TurboTwin webclient, or
 * any third-party page) and the TurboTwin 3D viewer iframe (WASM guest).
 *
 * The viewer's own protocol definition is authoritative; contract fixtures on
 * both sides pin the wire byte-for-byte.
 *
 * Cross-cutting wire rules (each also documented per-message):
 *
 * - **Inbound numerics are INTEGERS (or strings) only — never floats.** The
 *   viewer deserializes inbound messages through serde_json's
 *   `arbitrary_precision` reader, where a fractional float wire value fails to
 *   parse and silently kills the whole message. Hence `unixMillis`, `latE7`,
 *   `elevMilli`, `valueMilli`, … Outbound floats are fine.
 * - **Yaw/heading is a COMPASS bearing**: 0° = North, clockwise, 90° = East —
 *   shared by `flyToGeo`, `twinOrientation`, `twinTransform`, `cameraPose`.
 *   Pitch is 0 = horizon, negative = looking down.
 * - **Elevations are ORTHOMETRIC metres** (above the geoid, roughly mean sea
 *   level), in both directions: the project's height datum, shared by the
 *   default terrain DEM, the project origin and the twin rows. The viewer adds
 *   the geoid undulation only where it meets ECEF content (Google
 *   Photorealistic 3D Tiles, ECEF tilesets). The `datum` field on pick replies
 *   names the layer that was hit, not a different height reference.
 *
 * Correlation: every inbound message may carry an optional `requestId` (level
 * 14), and the viewer answers each tagged one with exactly one `requestDone`
 * naming that id and how the action ended. What "done" means is fixed by what
 * this channel is. The bridge is the IMPERATIVE channel — a host's intent to a
 * per-session UI process — and DATA never travels on it: twins and telemetry
 * reach the viewer and the host alike by SpacetimeDB subscription, and a write
 * goes viewer intent → host reducer → row → subscription. So a `completed`
 * outcome means THE VIEWER FINISHED THE UI ACTION. It never means anything was
 * persisted.
 *
 * Distribution (third-party hosts): the supported hosting model is a
 * same-origin copy of the 3D viewer bundle that YOUR platform instance serves
 * under `/bevy/`, staged at deploy time (the bundle is BSL-licensed — never commit it).
 * Pulling from your own instance keeps the viewer in lockstep with the
 * instance's server modules. Released bundles ship `/bevy/version.json`
 * (`{ commit, builtAt, protocolVersion, files: { path: sha256 } }`) — pin,
 * verify, and log that instead of scraping `index.html`.
 */

/**
 * Version of this contract — a monotonic FEATURE LEVEL, not a breaking-change
 * counter. Bumped on EVERY contract change, additive included, so hosts can
 * gate optional features with `>=` checks instead of blind defensive no-ops.
 * The viewer reports it in `ReadyMessage.protocolVersion`.
 *
 * History: 1 = first versioned contract (`editable` on
 * `contextMenu`, `setTwinGhosting`, `datum` on ground/path vertices). A
 * `ready` with no `protocolVersion` predates versioning and lacks all three.
 * 2 = `setTerrainStyle` (runtime ground styling).
 * 3 = `surfaceAligned` (the pin-pair georeferencing tool posts a
 * solved `project_surface` georeference, with the asset-global rendition
 * correction it implies carried inside the same message).
 * 4 = `alignSurface` (arm/disarm the surface alignment tool from
 * the host — absolute state, the same switch `F4` toggles).
 * 5 = `placePendingTwin` / `pendingTwinPlaced` (drop-to-place —
 * the host raycasts a dropped model at cursor coords and the viewer replies
 * with the ground/air coordinate to stage the draft placeholder there).
 * 6 = `pickPoint` / `pointPicked` (a host-armed "pick a point"
 * tool — while armed, a left click raycasts terrain + objects and the viewer
 * replies with the snapped WGS84 coordinate, without selecting a twin or arming
 * a gizmo. Built for host-embedded tour/route editors: click the 3D map to
 * set a stop's start/end location).
 * 7 = `flyToTwin` / `lookAtTwin` / `lookAtGeo` / `flyToTwinLookAtTwin`
 * (cinematic camera verbs — twin-targeted framing, rotate-in-place
 * look-at (twin or coordinate), and frame-one-twin-from-another's-direction;
 * the verbs a guided tour drives to present a step).
 * 8 = `setGeoPropertiesVisible` (hide/show the viewer's rendering
 * of twins' DTDL geospatial properties — the 2D map's geo overlay in 3D).
 * 9 = `setHiddenTwins` (per-twin show/hide — the host's current
 * hidden-twin id set, applied to whole-glTF geometry AND to 3D-Tiles feature
 * tiles by index-filtering the hidden features' triangles).
 * 10 = empty-`twinId` deselect (`select` with `twinId: ''` clears
 * the selection). Behaviour also changed at this level WITHOUT a new message: a
 * twin-targeted camera verb whose target never resolves reports the
 * existing `error` on expiry instead of dropping silently, so a host driving a
 * tour stops waiting on a verb the viewer gave up on. A level-10 viewer has
 * NO per-verb completion ack — `cameraPose` is the only correlated reply.
 * 11 = `requestId` on one-shot camera verbs + `cameraVerbDone`:
 * the per-verb completion ack level 10 lacks. A host that tags
 * `flyToGeo` / `flyToTwin` / `lookAtTwin` / `lookAtGeo` / `flyToTwinLookAtTwin`
 * with a `requestId` gets back exactly one `cameraVerbDone` naming that id and
 * how the verb ended, so a guided tour awaits the beat it actually sent instead
 * of a fixed delay. Fully optional: a verb with no `requestId` acks nothing.
 * 12 = the host-extension batch: `describe`/`description`
 * (self-describing message lists), `releaseCamera` (+ `frameScene` releases
 * the host camera claim), `frameTwins`, `setHighlightedTwins` (absolute set),
 * `showRadius` (ring; 0 removes), `projectTwins`/`twinsProjected` (world→screen
 * in CSS pixels with the tag markers' occlusion policy; one-shot by default,
 * `subscribe: true` keeps the answer live and posts nothing while the scene is
 * still), `setOverlay`/`removeOverlay`/`clearOverlays` (per-session host
 * drawings), and `gizmo` on `authorMode` ('yaw-elevate' | 'full').
 * 13 = selection as a set + path vertex editing: `setSelection
 * { twinIds }` states the selection absolutely (`[]` clears; unspawned ids
 * latch like `select`'s; never moves the camera) and `selectionChanged
 * { twinIds }` reports the whole set on every change from any cause — a host
 * message, a click, ctrl/cmd-click (toggle), shift-click (add), Escape (clear);
 * `selected { twinId }` is unchanged and still names the primary alone.
 * `drawPath` gains `mode: 'edit'` + `coords` (draggable vertex handles, insert
 * on a midpoint, remove with a modifier click; one `pathDrawn` on finish,
 * exactly as for a new path). `mode` absent = `'new'`.
 * 14 = request correlation: level 11's per-verb ack generalised to
 * the whole inbound surface. EVERY inbound message may carry a `requestId`, and
 * a tagged one gets back exactly one `requestDone { requestId, requestType,
 * outcome, reason? }` — `outcome` being `'completed' | 'failed' | 'interrupted'
 * | 'unsupported'`. The id rides the message ENVELOPE, so the five camera
 * verbs' existing `requestId` is the same field, not a second one. A
 * synchronous state change completes when the viewer has applied it; an
 * interactive tool (`drawPath`, `pickPoint`, `placePendingTwin`,
 * `alignSurface`, `captureScreenshot`) completes when its own reply is posted
 * and is `'interrupted'` when it is disarmed or re-armed; a camera verb still
 * posts its byte-for-byte `cameraVerbDone` AND now a `requestDone`, mapping
 * `'unresolvable'`/`'timeout'` → `'failed'`. `'completed'` means the viewer
 * finished the UI action, never that data was persisted. A message this viewer
 * does not know at all cannot reply — feature-detect with `describe`;
 * `'unsupported'` is for a KNOWN message whose action is impossible in the
 * current viewer mode.
 * 15 = `vfovDeg` + `aspect` on `cameraPose`, so a host can build
 * the view frustum; both optional, absent on a non-perspective camera.
 * 16 = `snapToGround { twinId }`: drop an editable twin onto
 * whatever is under it, the way the authoring gizmo's `G` key does. The viewer
 * casts straight down from above the twin (its own geometry excluded), keeps
 * the pivot-to-bottom offset, and posts the result as the same `twinTransform`
 * a drag release posts, so the host persists it on the path it already has.
 * Tagged with a `requestId` it completes when that `twinTransform` is posted,
 * `'failed'` when nothing is under the twin or the project has no origin,
 * `'unsupported'` when the twin is not gizmo-eligible.
 * 17 = `setTagMarkerLabelsVisible` + `setTagMarkerDistanceScale` (hide
 * the label pills while keeping the icons, and scale the Far/Close distance
 * bands; percent as an integer, no floats over the wire).
 * 18 = `notEditableReason` on `contextMenu` (the viewer says
 * WHY a twin's "Move & rotate" is greyed out — still loading, 3D-tiles, no
 * model, or live-driven — so the host can show it as a tooltip. Optional and
 * absent when `editable` is true).
 * 19 = `setTwinTransparency { twinIds, opacityMilli }` (fade a SET of twins to
 * `opacityMilli/1000`; each message REPLACES the faded set, an empty list or
 * `opacityMilli >= 1000` restores. Twins stay pickable, unlike `setTwinGhosting`.
 * Some viewers below 19 already accept it: feature-detect with `describe`).
 * 20 = `showStopMarker { latE7?, lonE7?, elevMilli? }` + `stopMarkerReached` /
 * `stopMarkerLeft` (an interactive stop marker for tour editors — a glowing
 * "tube" at a stop's geo point the author flies into. All
 * three coords present = show, ANY absent = clear, like `highlightGeo`; the
 * viewer posts the two bare events as the camera enters / leaves the tube)
 * + `twinDoubleClicked { twinId }` (a deliberate "pick this twin" gesture,
 * additive to the camera framing a double-click already does; some viewers
 * below 20 already post it).
 * 21 = `finishDrawPath` (commit the armed draw tool's path from the
 * host exactly as `Enter` does, so a host can show a Finish button beside
 * Cancel while a footprint or path is being drawn. No-op when nothing is
 * armed; `drawPath { enabled: false }` remains the cancel) + `OverlayStyle.straight`
 * (draw an overlay's vertices as given, no spline smoothing: for shapes that ARE
 * polygons, such as a clip footprint, rather than paths that look like one).
 * 22 = `setSurfaceVisibility { hidden, shown }` (this viewer's own
 * terrain-surface toggles, layered over the project's per-client defaults, so
 * a Layers switch does not write shared state for every viewer).
 * 23 = `setLayerVisibility { hidden, shown }` (the same for the
 * background layers — this viewer's own show/hide of `project_background_layer`
 * rows, layered over each row's `enabled`, which is the project default).
 * 24 = `setPlaybackSpeed { factorMilli }` (a tour editor's
 * play-speed control. Scales the viewer's virtual clock so ALL timed camera
 * motion — fly-to, flyAlongPath, orbit, look, focus — and the free camera run
 * at `factorMilli / 1000`× speed; 1000 = normal, 2000 = 2×, 500 = half. Global
 * and persistent until changed. It paces only what the viewer renders, so the
 * host must scale its own beat / narration timing by the same factor to stay in
 * sync.)
 * 25 = `pendingTwins { ids, at? }` (`at` places a draft's placeholder
 * at a geodetic point the host already has, `{ id, latE7, lonE7, elevMilli }` per
 * draft, so a draft dropped on a map shows in 3D where it will be created. A
 * pre-25 viewer ignores `at` and lays those drafts out in its centred row.)
 * 26 = `select { twinId, reveal? }` (`reveal: true` selects without
 * flying or zooming. The camera only turns in place to face the twin, and only
 * when the twin is outside the view, in every camera mode. A pre-26 viewer
 * ignores `reveal` and flies as before, so a host sends `setSelection` there.)
 * 27 = `pathChanged { kind, coords }` (outbound: the armed draw
 * tool reports its path after every completed gesture, in the `pathDrawn`
 * shape. Edit mode: after a drag ends (a midpoint insert is its drag) and
 * after a removal; new mode: after each click once the path is valid. A host
 * that writes each one lets every client follow the edit live; `pathDrawn` on
 * finish is unchanged. A pre-27 viewer reports only on finish.)
 * 28 = `geoContextMenu { twinId, propertyName, part?, x, y }` (outbound: a
 * right-click on a drawn geospatial shape names its twin,
 * property and Multi* part, so the host can offer that property's menu. A
 * twin mesh nearer the camera and a hovered relationship line keep their own
 * menus; the shape's twin gets no `contextMenu` for it. The same pick
 * skips the geo of hidden and ghosted twins, and is off while the draw tool
 * is armed. A pre-28 viewer sends the twin's `contextMenu`, or nothing.
 * Declared here too: `relationshipContextMenu { sourceTwinId, targetTwinId,
 * name, relationshipId, members?, x, y }`, outbound, posted on a right-click
 * on a relationship line with `relationshipClicked`'s payload (the twin
 * behind the line gets no `contextMenu`). Some viewers below 28 already post
 * it, so feature-detect it with `describe`.)
 * 29 = `setGeoHighlight { twinId, propertyName, part? }` (the
 * host highlights one twin's geospatial property, or one Multi* part of it;
 * all absent clears. A host sends it while its Geospatial menu row is
 * hovered. The highlight has its own look
 * (magenta, double width, pulsing, the twin's other geo dimmed, a name
 * label), not the hover colour. A pre-29 viewer drops it.)
 * 30 = closed lines in the draw tool (no new message: a `line`
 * whose last coord equals its first in lat/lon, with at least 4 coords, is a
 * closed line, and `drawPath`, `pathDrawn` and `pathChanged` carry it closed,
 * as stored. Edit mode shows one handle per vertex plus a midpoint on the
 * closing segment; dragging an end of an open line of 4 or more vertices
 * onto the other end closes it, and in new mode a click on the first vertex
 * with 3 or more placed closes the line and finishes. A host keeps the
 * reported coords as they are. A pre-30 viewer shows a closed line's two ends
 * as separate handles and reports what it edits unchanged.)
 * 31 = `pathSegmentContextMenu { segment, x, y }` (outbound: a
 * right-click on a midpoint or vertex handle while the draw tool edits a
 * closed line, so the host can offer "Open here". `segment` runs from vertex
 * `segment` to the next, the last being the closing segment: a midpoint's own
 * segment, or for a vertex the one after it, so it becomes the end; the host opens
 * the line there and re-sends `drawPath` with the open vertices. The twin
 * under the cursor gets no `contextMenu` for it. A pre-31 viewer sends
 * nothing.)
 * 32 = `setUnits { system }` (the host's display units,
 * `metric` | `imperial`, for every length the viewer prints: gizmo and path
 * labels, control point, CRS and alignment panels, the debug HUD. Display
 * only: nothing on the wire or in a table changes unit. The viewer never
 * persists it; `?units=imperial` seeds it for standalone pages. A pre-32
 * viewer drops it and keeps metres.)
 * 33 = `measure { enabled, polyline?, color? }` and outbound
 * `measureChanged { state, points, segmentsM, totalM, riseM, slopeDeg,
 * areaM2?, closed, armed }` (a CAD-style measure tool in the viewer,
 * armed like `pickPoint`. A snap glyph follows the cursor and two clicks
 * measure a distance; with `polyline` a click adds a point, clicking the last
 * point finishes and clicking the first with 3 or more placed closes the loop
 * and adds its area. Metres on the wire; the viewer's own midpoint labels
 * follow `setUnits`. `measureChanged` is posted on every click, finish,
 * clear and disarm, and at most every 50 ms while the cursor moves; `armed`
 * is false once the tool is off (a second Escape disarms it). A
 * `requestId` completes on finish and is interrupted on disarm. A pre-33
 * viewer drops `measure`.)
 * 34 = `measure.snap?` (a persistent snap toggle, absent = on.
 * With `snap: false` points land on the raw hit and holding Shift snaps
 * once; Shift always inverts whichever mode is on. The measurement's own
 * first / last point stays a finish / close target either way. A pre-34
 * viewer ignores the field and keeps snapping.)
 * 35 = the Sightline tool: `flyAlongPath.lookAt?` (a twin id or
 * a geodetic point; the path flight aims at it, following a moving twin, and
 * a drag or scroll during that flight does nothing), `setPathPlayback {
 * playing, reverse, positionMilli? }` (pause, reverse and seek the running
 * path flight, not a camera verb), outbound `pathProgress { alongM, totalM,
 * elevM, playing, reverse }` while a path flight runs, inbound `sightline {
 * enabled, reverse }` arming the viewer's start picker on drawn lines, and
 * outbound `sightlineChanged { armed, state, twinId, propertyName, part, alongM,
 * totalM, elevationOk }`. A pre-35 viewer drops all of them and flies
 * `flyAlongPath` looking along travel. Same level: `measure.mode?`
 * (`points` | `size`, absent = `points`) and `measureChanged.size?` (the Size
 * mode: a click pins the twin's oriented bounding box, measured from its loaded
 * mesh in the twin's own frame; `size { twinId, lengthM, widthM, heightM,
 * footprintM2, source }` rides on a `finished` state with no points while a box
 * is pinned, and a `requestId` completes on the pin). A pre-35 viewer ignores
 * `mode` and stays in Points.
 * 36 = `sightline.lockAlongMilli?` (the host moves the viewer's
 * locked start to a station in millimetres along the locked line, so the
 * scrubber and the station field before a drive move the ring in the scene;
 * the viewer answers with `sightlineChanged` at the new station. A pre-36
 * viewer ignores the field and keeps the ring where it was clicked.)
 * 37 = `trail.live?` (a live trail is a moving window. The
 * viewer seeds it from history, then appends every live row of the stream,
 * drops points older than `rangeMinutes` and fades the line to transparent at
 * the old edge. A pre-37 viewer ignores the field and draws the fixed window.)
 * 38 = outbound `cameraMotionEnded { twinId }` (a
 * host-started `followTwin` / `orbitTwin` ended because the user took the
 * camera; clear a still-matching follow state. A pre-38 viewer never posts it.)
 * 39 = `durationMillis: 0` on `flyToGeo`, `flyToTwin`, `flyToTwinLookAtTwin`,
 * `flyToLookAt` and `frameTwins` (the camera is on the pose
 * at once, no flight. A pre-39 viewer flies with its default duration.
 * `flyAlongPath` keeps 0 = derive the duration from the path length.)
 * 40 = `sampleGround { points, excludeTwinId? }` and outbound
 * `groundSampled { requestId, elevs }` (the height of whatever is under each
 * point: terrain, surfaces, tiles and other twins' meshes, never
 * `excludeTwinId`'s. `elevs` follows the order of `points`, metres in the
 * project datum as in `pathDrawn`, `null` where nothing is under the point;
 * then `requestDone`, `'failed'` without a project origin. Points are
 * `{ latE7, lonE7 }` per the float rule. A pre-40 viewer drops it.)
 *
 * The viewer carries the same number in its own `VIEWER_PROTOCOL_VERSION`;
 * the viewer's contract fixtures pin the two to one value, so a one-sided
 * bump fails its build.
 */
export const VIEWER_PROTOCOL_VERSION = 40;

// --- Host → Bevy (inbound to iframe) ---

export type InboundMessage =
  | AuthMessage
  | ModeMessage
  | SelectMessage
  | HighlightNodeMessage
  | FocusMessage
  | PendingTwinsMessage
  | PlacePendingTwinMessage
  | FrameSceneMessage
  | CaptureScreenshotMessage
  | EditTransformMessage
  | SetTimeMessage
  | TrailMessage
  | ReplayMessage
  | SetDofMessage
  | ThumbnailsMessage
  | SetRelationshipsMessage
  | FlyToGeoMessage
  | FlyAlongPathMessage
  | SetPlaybackSpeedMessage
  | FlyToTwinMessage
  | LookAtTwinMessage
  | LookAtGeoMessage
  | FlyToTwinLookAtTwinMessage
  | FlyToLookAtMessage
  | OrbitTwinMessage
  | FollowTwinMessage
  | StopCameraMessage
  | SetCameraModeMessage
  | GetCameraPoseMessage
  | GhostMarkersMessage
  | HighlightGeoMessage
  | HighlightFlyMessage
  | HighlightTwinMessage
  | AuthorModeMessage
  | DrawPathMessage
  | AlignSurfaceMessage
  | PickPointMessage
  | FinishDrawPathMessage
  | SetTwinGhostingMessage
  | SetHiddenTwinsMessage
  | SetHighlightedTwinsMessage
  | ShowRadiusMessage
  | SetTerrainStyleMessage
  | SetGridVisibleMessage
  | SetTagMarkersVisibleMessage
  | SetTagMarkerOcclusionMessage
  | SetRelationshipLinesVisibleMessage
  | SetRelationshipTypeFilterMessage
  | SetGeoPropertiesVisibleMessage
  // --- level 12 ---
  | DescribeMessage
  // --- level 12: host camera release + multi-twin framing ---
  | ReleaseCameraMessage
  | FrameTwinsMessage
  // --- level 12: host overlays ---
  | SetOverlayMessage
  | RemoveOverlayMessage
  | ClearOverlaysMessage
  // --- level 12: world→screen projection ---
  | ProjectTwinsMessage
  // --- end level 12 ---
  // --- level 13: multi-select ---
  | SetSelectionMessage
  // --- end level 13 ---
  // --- level 16: snap to ground ---
  | SnapToGroundMessage
  // --- end level 16 ---
  // --- level 17: marker labels + distance scale ---
  | SetTagMarkerLabelsVisibleMessage
  | SetTagMarkerDistanceScaleMessage
  // --- end level 17 ---
  // --- level 19: host-controlled twin transparency ---
  | SetTwinTransparencyMessage
  // --- end level 19 ---
  // --- level 20: interactive stop marker ---
  | ShowStopMarkerMessage
  // --- end level 20 ---
  // --- level 22: local surface toggles ---
  | SetSurfaceVisibilityMessage
  // --- end level 22 ---
  // --- level 23: local background-layer toggles ---
  | SetLayerVisibilityMessage
  // --- end level 23 ---
  // --- level 29: host geo highlight ---
  | SetGeoHighlightMessage
  // --- end level 29 ---
  // --- level 32: display units ---
  | SetUnitsMessage
  // --- end level 32 ---
  // --- level 33: measure tool ---
  | MeasureMessage
  // --- end level 33 ---
  // --- level 35: sightline tool and path playback ---
  | SetPathPlaybackMessage
  | SightlineMessage
  // --- end level 35 ---
  // --- level 40: sample the ground under points ---
  | SampleGroundMessage;
// --- end level 40 ---

/**
 * The level-14 correlation envelope. EVERY inbound message may carry a
 * `requestId`, and the viewer answers each tagged one with exactly one
 * `requestDone`.
 *
 * A separate shape rather than a field on all fifty message interfaces, because
 * it is a property of the ENVELOPE, not of any message: the viewer reads it off
 * the same JSON object before dispatching. The five camera verbs declare their
 * own `requestId` (level 11) and it is the SAME key — one id on the wire, read
 * once.
 */
export interface RequestEnvelope {
  /** Correlate this message with the `requestDone` that reports how it ended.
   *  Omit it and the viewer acks nothing, which is every pre-level-14 host. */
  requestId?: string;
}

/**
 * An inbound message with the level-14 envelope applied — what a host that
 * correlates actually posts. `InboundMessage` stays the bare union so a host
 * that never tags anything needs no change.
 */
export type CorrelatedInboundMessage = InboundMessage & RequestEnvelope;

/**
 * Hand the viewer an access token and the project to open. Send it after
 * `ready`, then AGAIN every time your token refreshes: access tokens live
 * minutes and connections drop and reconnect routinely, so a token sent once
 * is stale by the first reconnect after it expires. The viewer swaps a new
 * token in without reconnecting. Once the token it holds is more than a
 * minute past its `exp`, it stops reconnecting and waits for your next `auth`.
 * Send it before the token expires: a reconnect with an expired token fails,
 * and a telemetry connection that failed stays down until the viewer reloads.
 */
export interface AuthMessage {
  type: 'auth';
  token: string;
  orgId: string;
  projectId: string;
}

export interface ModeMessage {
  type: 'mode';
  mode: 'project' | 'asset' | 'model' | 'twin';
  assetId?: number;
  dtmi?: string;
  twinId?: string;
  /** Asset mode only: preview a specific LOD level. Omit = primary. */
  lodLevel?: number;
  /** Asset mode only: pin which rendition to preview ("3dtiles" vs "glb").
   *  Omit = the viewer's best-format priority (3dtiles tops). */
  format?: string;
}

export interface SelectMessage {
  type: 'select';
  /**
   * The twin to select (highlight + focus camera).
   *
   * **An empty `twinId` clears the selection** (protocol level 10, gate on
   * `protocolVersion >= 10`): the outline goes away and the viewer's selection
   * state returns to none — the same state a click on empty space leaves —
   * without moving the camera. A non-empty id the viewer does not know is
   * logged and ignored, as before.
   *
   * Since level 13 this is `setSelection` with one id (or none), routed through
   * the same latch — with the one difference that `select` still focuses the
   * camera on its target and `setSelection` never does.
   *
   * The focus keeps the camera's tilt, except that a camera looking more than
   * 60 degrees down eases to 30 degrees down. `focus` always keeps the tilt.
   */
  twinId: string;
  /**
   * Level 26: select without flying or zooming. The camera stays where it is,
   * and only a twin outside the view turns it in place to face it, in every
   * camera mode (in orbit the twin also becomes the pivot, at the current
   * distance). For a selection made in another view of the host. A pre-26
   * viewer ignores it and flies, so send `setSelection` there instead.
   */
  reveal?: boolean;
}

/**
 * Highlight (and fly to) a node of the standalone asset/model preview by its
 * rooted glTF node-name path (`/seg/seg`). Resolved best-effort against the
 * spawned scene's node names (exact path, else suffix, else unique leaf name);
 * a group path highlights its whole subtree. Empty `path` clears the selection.
 * Pairs with `NodeSelectedMessage`.
 */
export interface HighlightNodeMessage {
  type: 'highlightNode';
  path: string;
}

export interface FocusMessage {
  type: 'focus';
  /** Twin id to fly the camera to — a draft placeholder id (the host's draft
   *  localId) or a real twin id. */
  twinId: string;
}

/**
 * The host's current set of unsaved (draft) twins, keyed by opaque host ids
 * (the draft localIds). The viewer shows one transparent placeholder mesh per
 * id so the camera can focus/cycle them. An empty list clears all placeholders.
 */
export interface PendingTwinsMessage {
  type: 'pendingTwins';
  ids: string[];
  /** Level 25: drafts whose position the host already has (a draft dropped on a
   *  map), placed there instead of the viewer's centred row. An id without an
   *  entry keeps its drop-to-place point. A pre-25 viewer ignores it. */
  at?: PendingTwinPoint[];
}

/** Where a draft's placeholder sits (`pendingTwins` `at`): its host id and a
 *  geodetic point in the `GeoPathPoint` units. */
export interface PendingTwinPoint extends GeoPathPoint {
  id: string;
}

/**
 * Place a staged draft twin at a dropped screen point (drop-to-place). Sent
 * right after `pendingTwins` stages the draft: the viewer raycasts the cursor
 * at (`x`, `y`) — CSS px relative to the viewer canvas, top-left origin, exactly
 * the space `contextMenu`/`relationshipHover` report — and moves that draft's
 * placeholder to the hit point. A ground/geometry hit snaps there; a MISS (e.g.
 * the ISS space scene, which has no terrain) falls back to a point on the drop
 * ray at the camera's focus distance, so the draft lands under the cursor in
 * the air rather than nowhere. The viewer replies with `pendingTwinPlaced`
 * carrying the resolved coordinate so the host can persist it on Confirm.
 */
export interface PlacePendingTwinMessage {
  type: 'placePendingTwin';
  /** The draft's opaque host id (its `pendingTwins` localId). */
  id: string;
  x: number;
  y: number;
}

/** Reset the camera to frame the whole scene (all real twins). */
export interface FrameSceneMessage {
  type: 'frameScene';
}

/** Terrain style values for {@link SetTerrainStyleMessage}. */
export type TerrainStyle = 'plain' | 'terrain' | 'satellite';

/**
 * How untextured ground renders — Google-Maps-style toggle. `terrain` shades a
 * hypsometric elevation ramp in the viewer; `satellite` drapes basemap imagery
 * onto the ground at runtime (no baked textures involved). Requires viewer
 * `protocolVersion >= 2`.
 */
export interface SetTerrainStyleMessage {
  type: 'setTerrainStyle';
  style: TerrainStyle;
}

/**
 * Show or hide the viewer's metric ground grid. On by default, including in
 * scene modes — it is the only scale reference on a site rendered entirely as
 * imagery. Requires viewer `protocolVersion >= 2`.
 */
export interface SetGridVisibleMessage {
  type: 'setGridVisible';
  visible: boolean;
}

/**
 * Show or hide the viewer's tag markers — billboard dot + label over every
 * located twin (e.g. plant tags placed from equipment bboxes, area twins).
 * On by default; the host owns the toggle.
 */
export interface SetTagMarkersVisibleMessage {
  type: 'setTagMarkersVisible';
  visible: boolean;
}

/**
 * How aggressively tag markers hide behind geometry.
 *
 * - `none` — draw every marker whatever is in front of it.
 * - `terrain` (default) — hide a marker whose line of sight is blocked by
 *   ground: basemap height meshes and `is_ground` surfaces. This is what stops
 *   an underground twin's marker floating over the hillside you are standing
 *   on, and a surface twin's marker showing through the rock while you are in
 *   the drift below it. Pit clipping is respected, so markers inside an open
 *   pit stay visible.
 * - `all` — ground plus twin/tile geometry. A twin never occludes its own
 *   marker (tags sit at component bbox centres, i.e. inside the mesh).
 */
export type TagOcclusionMode = 'none' | 'terrain' | 'all';

export interface SetTagMarkerOcclusionMessage {
  type: 'setTagMarkerOcclusion';
  mode: TagOcclusionMode;
}

// --- level 17: marker labels + distance scale ---
/**
 * Show or hide the tag markers' label pills while keeping the icons (level 17;
 * the Unreal marker panel's "Labels" switch). On by default; the host owns the
 * toggle.
 */
export interface SetTagMarkerLabelsVisibleMessage {
  type: 'setTagMarkerLabelsVisible';
  visible: boolean;
}

/**
 * Scale the Far/Close distance bands that size and fade tag markers (level 17;
 * the Unreal marker panel's "Distance Scale" slider). `percent` 100 = the
 * defaults (Far beyond 150 m, Close within 50 m); the viewer clamps to 10..500.
 * An integer, like every number on this bridge.
 */
export interface SetTagMarkerDistanceScaleMessage {
  type: 'setTagMarkerDistanceScale';
  percent: number;
}
// --- end level 17 ---

// --- level 19: host-controlled twin transparency ---
/**
 * Fade a SET of twins to an opacity — the orientation editor's `SetTransparency`
 * beat, and the counterpart to Unreal's `SetCommandTransparency`. Every id
 * listed renders translucent at `opacityMilli/1000`; a twin NOT listed is
 * restored to opaque, so each message REPLACES the faded set (empty list =
 * restore all), exactly like `setTwinGhosting`/`setHiddenTwins`.
 * `opacityMilli >= 1000` is opaque, so listing a twin at 1000 restores it.
 *
 * Distinct from `setTwinGhosting`, which fades at a FIXED alpha AND
 * pick-excludes the twin: this keeps the twin fully pickable — a visual cue,
 * not a click-through. GLB/CAD materials only, like ghosting (a 3D-Tiles
 * rendition's tiles keep rendering opaque). Declared at level 19.
 */
export interface SetTwinTransparencyMessage {
  type: 'setTwinTransparency';
  twinIds: string[];
  /** 0..1000; `>= 1000` restores the twin to opaque. */
  opacityMilli: number;
}
// --- end level 19 ---

// --- level 20: interactive stop marker ---
/**
 * Show (or clear) the interactive STOP MARKER — the tall glowing "tube" the
 * author flies into to start/advance an orientation preview. Integer E7/milli
 * per the wire rule, same units as `flyToGeo`. All three coords present = show
 * at that geodetic point; ANY absent = clear. The viewer posts
 * `stopMarkerReached` / `stopMarkerLeft` as the camera enters / leaves the tube.
 * Requires viewer `protocolVersion >= 20`.
 */
export interface ShowStopMarkerMessage {
  type: 'showStopMarker';
  latE7?: number;
  lonE7?: number;
  elevMilli?: number;
}
// --- end level 20 ---

// --- level 22: local surface toggles ---
/**
 * This viewer's OWN show/hide of terrain surfaces (`project_surface` ids, as
 * numbers), layered over the project defaults: `hidden` ids are hidden and
 * `shown` ids shown whatever the defaults say; any other id follows its default
 * (`project_surface_client_state` for `"web"`, else the row's `enabled`). Each
 * message REPLACES both sets; two empty lists drop every local toggle. Nothing
 * is written to the database. A hidden clipping surface also stops clipping.
 * Requires viewer `protocolVersion >= 22`.
 */
export interface SetSurfaceVisibilityMessage {
  type: 'setSurfaceVisibility';
  hidden: number[];
  shown: number[];
}
// --- end level 22 ---

// --- level 23: local background-layer toggles ---
/**
 * A background-layer kind with a built-in default provider (see
 * `SetLayerVisibilityMessage.hiddenDefaults`).
 */
export type DefaultSlotKind = 'Imagery' | 'Terrain';

/**
 * This viewer's OWN show/hide of background layers (`project_background_layer`
 * `selectionId`s, as numbers), layered over each row's `enabled` (the project
 * default). Same replace-set semantics as `setSurfaceVisibility`. Exclusivity
 * is the host's job: show one imagery (or terrain) row and also list the other
 * rows of that kind in `hidden` — the viewer applies the sets as given, and the
 * lowest `layerOrder` wins a slot with two rows on. Requires viewer
 * `protocolVersion >= 23`.
 */
export interface SetLayerVisibilityMessage {
  type: 'setLayerVisibility';
  hidden: number[];
  shown: number[];
  /** Built-in default slots this viewer hides: the provider a kind falls back
   *  to when the project has no row of it (so no `selectionId` to list in
   *  `hidden`). Absent = none. An older viewer ignores it. */
  hiddenDefaults?: DefaultSlotKind[];
}
// --- end level 23 ---

// --- level 29: host geo highlight ---
/**
 * Highlight one twin's geospatial property: every line, area and point of
 * `propertyName`, or only Multi* part `part` (a MultiPolygon part is all its
 * rings). The viewer draws it in its own highlight colour (magenta, not the
 * cursor's hover cyan), lines and outlines at twice the width and points at
 * twice the size, pulsing after a short fade-in, with the twin's other geo
 * dimmed and the property's DTDL display name (else its name) as a label
 * beside it. Each message replaces the highlight, which stays until the host
 * replaces or clears it: send it without `twinId` or `propertyName` to clear.
 * Independent of the viewer's own cursor hover, which is never reported to the
 * host. Requires viewer `protocolVersion >= 29`; an older viewer drops it.
 */
export interface SetGeoHighlightMessage {
  type: 'setGeoHighlight';
  twinId?: string;
  propertyName?: string;
  /** The part of a Multi* value; absent for the whole property. */
  part?: number;
}
// --- end level 29 ---

// --- level 32: display units ---
/** Display unit system for lengths the viewer prints. */
export type UnitSystem = 'metric' | 'imperial';

/**
 * The host's display units for every length the viewer prints (gizmo and path
 * labels, control point, CRS and alignment panels, debug HUD). Display only:
 * stored values and this protocol stay metric. The viewer does not persist
 * it, so a host re-sends it after `ready`. Requires viewer
 * `protocolVersion >= 32`; an older viewer drops it and keeps metres.
 */
export interface SetUnitsMessage {
  type: 'setUnits';
  system: UnitSystem;
}
// --- end level 32 ---

// --- level 33: measure tool ---
/**
 * Arm (or disarm) the viewer's measure tool. Absolute, host-owned state like
 * `pickPoint`; arming it disarms `pickPoint` and the draw tool. While armed
 * the viewer posts `measureChanged` on every change. The host owns the
 * button and the readout; the viewer's midpoint labels follow `setUnits`.
 * Requires viewer `protocolVersion >= 33`; an older viewer drops it.
 */
export interface MeasureMessage {
  type: 'measure';
  enabled: boolean;
  /** Multi-segment mode. Absent = off: two clicks measure one distance. */
  polyline?: boolean;
  /** `#rrggbb` for the lines and glyphs. Absent = the viewer default. */
  color?: string;
  /**
   * Snap to vertices and edges. Absent = on; holding Shift inverts it. Level
   * 34; an older viewer ignores it and keeps snapping.
   */
  snap?: boolean;
  /**
   * `points` measures distances, `size` pins a clicked twin's oriented
   * bounding box. Absent = `points`. Level 35; an older viewer ignores it and
   * stays in Points.
   */
  mode?: 'points' | 'size';
}
// --- end level 33 ---

// --- level 35: sightline tool and path playback ---
/**
 * Pause, resume, reverse or seek the running `flyAlongPath` flight. Acts only
 * on a path flight in progress and is ignored otherwise (never an error).
 * Not a camera verb: it carries no `requestId`, does not end the flight, and
 * the flight's own `cameraVerbDone` still fires once, at either end or on
 * interruption. Reverse runs back along the same path at the same speed and
 * completes at the start. Requires viewer `protocolVersion >= 35`.
 */
export interface SetPathPlaybackMessage {
  type: 'setPathPlayback';
  /** False holds the camera where it is. */
  playing: boolean;
  /** True runs back toward the path's first point. */
  reverse: boolean;
  /** Seek first: arc length along the flown path in mm (0 to its total). */
  positionMilli?: number;
}

/**
 * Arm (or disarm) the viewer's Sightline start picker. While armed, hovering a
 * drawn `LineString` or `MultiLineString` property shows a ring at the
 * nearest point (ends snap) with an arrow along travel, and a click locks it
 * as the start; a second click moves it, Escape clears the lock, and an Escape
 * with nothing locked leaves the tool (`sightlineChanged.armed` false). Re-sending
 * with a new `reverse` only flips the arrow. Arming it puts the measure and
 * draw tools away, and they put it away. The viewer reports through
 * `sightlineChanged`; the host owns the panel and the flight. Requires viewer
 * `protocolVersion >= 35`.
 */
export interface SightlineMessage {
  type: 'sightline';
  /** False disarms and clears the hover and the lock. */
  enabled: boolean;
  /** Travel toward the line's first vertex: flips the arrow. */
  reverse: boolean;
  /** Level 36: move the viewer's locked start to this station, millimetres
   *  along the locked line's authored vertices (the host's scrubber or station
   *  field). Ignored without a lock; a pre-36 viewer ignores the field. */
  lockAlongMilli?: number;
}
// --- end level 35 ---

/**
 * Draw ALL relationship edges between anchored twins, harmonizing the 3D view
 * with the Graph page. Off by default (the full graph is a hairball on a big
 * site); independent of the per-twin `setRelationships` context-menu toggle.
 */
export interface SetRelationshipLinesVisibleMessage {
  type: 'setRelationshipLinesVisible';
  visible: boolean;
}

/**
 * Enable relationship lines BY TYPE — `types` is the set of relationship type
 * names (the edge kind, e.g. `contains`, `flowsTo`) the Visibility filter has
 * ticked. Replaces the whole set each message. An edge draws when its type is in
 * this set OR a per-twin `setRelationships` filter touches it (independent,
 * OR-ed). Empty clears the type filter. Independent of the legacy
 * `setRelationshipLinesVisible` global toggle.
 */
export interface SetRelationshipTypeFilterMessage {
  type: 'setRelationshipTypeFilter';
  types: string[];
}

/**
 * Show or hide the viewer's rendering of twins' DTDL geospatial properties —
 * the lines/areas/points the 2D map page draws as its geo overlay. On by
 * default; the host owns the toggle (v8).
 */
export interface SetGeoPropertiesVisibleMessage {
  type: 'setGeoPropertiesVisible';
  visible: boolean;
}

export interface CaptureScreenshotMessage {
  type: 'captureScreenshot';
  width?: number;
  height?: number;
  /**
   * Capture the full scene (basemap/sky/grid included)
   * instead of the thumbnail cut-out. The default capture path hides the
   * environment and unpremultiplies alpha for a transparent asset thumbnail;
   * this flag skips that so the frame looks like what the user actually sees.
   * Omitted/false = today's thumbnail-style capture (unchanged default).
   */
  fullScene?: boolean;
}

/** Toggle the correction-transform gizmo (Asset preview mode only). */
export interface EditTransformMessage {
  type: 'editTransform';
  enabled: boolean;
}

/**
 * Set the scene clock to an absolute UTC instant. Drives the sun position and
 * (later stages) the star field — used by the host time scrubber and the replay
 * transport.
 *
 * Carried as integer milliseconds (`Date.now()`), NOT seconds: the guest
 * deserializes this through serde's internally-tagged enum with
 * `arbitrary_precision` on, where fractional float wire values fail to parse.
 * Keep every inbound numeric field integer-valued.
 */
export interface SetTimeMessage {
  type: 'setTime';
  unixMillis: number;
}

/**
 * Draw (or update) a temporal trajectory trail — the path a twin took over a
 * time window, rendered in 3D at true altitude. The host sends only the CONFIG;
 * the guest fetches the `twin_transform` window itself (the telemetry
 * module's `transform_window` procedure over its live telemetry connection)
 * and projects the geodetic samples through its live origin.
 * `rangeMinutes`/`intervalSec` set the window and its sample spacing
 * (integers — see `SetTimeMessage`); `colorRgb` is integer 0–255 channels. Empty `streamName`
 * clears the trail with this `trailId`. `nonce` is a refresh generation — the
 * guest re-queries on every trail message, so bumping it refreshes an unchanged
 * trail "to now".
 * `live` (level 37) keeps the window moving: the guest appends every live row of
 * the stream, drops points older than `rangeMinutes` and fades the line to
 * transparent at the old edge. Absent or false = a fixed window.
 */
export interface TrailMessage {
  type: 'trail';
  trailId: string;
  streamName: string;
  rangeMinutes: number;
  intervalSec: number;
  colorRgb: [number, number, number];
  nonce: number;
  live?: boolean;
}

/**
 * Replay "time machine" transport. The guest opens its own dedicated
 * `with_replay()` connection and STREAMS history via the SDK `ReplayController`
 * (server-driven clock/scrub/speed) — no pre-queried samples cross the bridge.
 * `enter` carries the window start (`startMillis`) + `speedMilli`; `seek` the
 * target (`clockMillis`). All times are integer millis; `speedMilli` is
 * thousandths (1000 = 1×) — see `SetTimeMessage`.
 */
export interface ReplayMessage {
  type: 'replay';
  action: 'enter' | 'exit' | 'play' | 'pause' | 'seek' | 'setSpeed';
  startMillis?: number;
  endMillis?: number;
  clockMillis?: number;
  speedMilli?: number;
}

/**
 * Drive one rig DoF of the standalone asset/model preview.
 * `clip` is the glTF animation clip name (`dof.<name>` — the host
 * resolves DoF → clip via the rig manifest in AssetMetadata; the guest never
 * sees the manifest). `kind` is `'position'` (seek) or `'velocity'` (looping
 * play rate). `valueMilli` is integer thousandths (see `SetTimeMessage` for
 * why no floats): position = normalized 0..1000 across the clip; velocity =
 * clip loops per second × 1000 (negative = reverse).
 */
export interface SetDofMessage {
  type: 'setDof';
  clip: string;
  kind: 'position' | 'velocity';
  valueMilli: number;
}

/**
 * Per-twin thumbnail URLs. The viewer draws a twin's thumbnail inside its
 * twin marker (a cluster badge keeps its count).
 * `data` is CSV `twinId,url` per line (a string). A marker takes only
 * `http(s)://` and `data:image/` URLs without quotes, parentheses, angle
 * brackets, backslashes or whitespace; any other URL leaves the plain marker.
 * The host resolves the URLs (it subscribes to the asset store; the guest
 * does not) and re-sends the whole list whenever it changes, for example when
 * presigned URLs are renewed.
 */
export interface ThumbnailsMessage {
  type: 'thumbnails';
  data: string;
}

/**
 * Toggle whether a twin's relationship lines are drawn in the viewer — the web
 * analogue of Unreal's per-twin "Toggle Relationship Lines", driven from the
 * context menu. Relationships are NO LONGER shown automatically on selection;
 * the host owns per-twin visibility and sends this to add (`shown: true`) or
 * remove (`shown: false`) a twin from the viewer's shown set.
 */
export interface SetRelationshipsMessage {
  type: 'setRelationships';
  twinId: string;
  shown: boolean;
}

/**
 * Fly the orbit camera to a geodetic point (Project/Twin mode only) — the
 * coordinate-driven counterpart to `focus`. Every field is an INTEGER (the
 * viewer's JSON reader rejects fractional floats): `latE7`/`lonE7` are degrees
 * × 1e7, `elevMilli` millimetres of height in the project datum (required — no
 * sane default). Optionals absent = keep the camera's current value; 0 is a
 * meaningful heading (North) / pitch (horizon). `headingMilli` is a compass
 * bearing × 1000 (clockwise from North); `pitchMilli` × 1000, negative =
 * looking down; `rangeMilli` is the orbit radius in millimetres.
 *
 * `durationMillis` paces the flight (absent = the viewer's default flight),
 * for hosts choreographing a globe→site dive. 0 = no flight: the camera is on
 * the pose at once (level 39; an older viewer flies with the default duration).
 */
export interface FlyToGeoMessage {
  type: 'flyToGeo';
  latE7: number;
  lonE7: number;
  elevMilli: number;
  headingMilli?: number;
  pitchMilli?: number;
  rangeMilli?: number;
  durationMillis?: number;
  /** Opaque correlation id. Present = the viewer posts exactly one
   *  `cameraVerbDone` carrying this id when the verb ends, however it ends.
   *  Absent = no ack (the pre-level-11 behaviour). A string, not a number, for
   *  the same reason `getCameraPose.requestId` is: the inbound
   *  no-fractional-floats rule would silently kill a `Date.now() +
   *  Math.random()` id. Requires viewer `protocolVersion >= 11`. */
  requestId?: string;
}

/** One point on a `flyAlongPath` — a geodetic position in the same integer units
 *  as `flyToGeo` (`latE7`/`lonE7` degrees × 1e7, `elevMilli` mm of height
 *  in the project datum). */
export interface GeoPathPoint {
  latE7: number;
  lonE7: number;
  elevMilli: number;
}

/**
 * Fly the camera smoothly along a PATH of geodetic points (`flyAlongPath`) — a
 * spline fly-through for guided tours (a mine drift, a haul road). The viewer
 * builds a Catmull-Rom spline through the points and flies the camera along it at
 * constant arc-length speed (eased at the ends), looking along the direction of
 * travel, over `durationMillis`. One command spans a whole multi-bend traversal
 * that would otherwise be many `flyToGeo` legs.
 *
 * Altitudes are taken as authored — the camera does NOT terrain-snap, so an
 * underground path at drift level flies at drift level. Needs the project origin
 * (Project/Twin mode). Fewer than 2 points is rejected. Requires viewer
 * `protocolVersion >= 7` (additive — no version bump).
 */
export interface FlyAlongPathMessage {
  type: 'flyAlongPath';
  points: GeoPathPoint[];
  /** Total flight time in ms. Absent/0 = derived from the path length at a sane
   *  cruise speed. */
  durationMillis?: number;
  /** Opaque correlation id; present = one `cameraVerbDone` on completion. */
  requestId?: string;
  /**
   * Aim the camera at this target for the whole flight instead of along
   * travel: a twin (its live position, so a moving twin is followed) or a
   * fixed geodetic point. With it set (and while the `sightline` tool is
   * armed) a drag or scroll does nothing; the transport (`setPathPlayback`,
   * `stopCamera`) is the only control. A twin
   * the viewer does not know fails the verb before the camera moves. Level
   * 35; an older viewer ignores it and looks along travel.
   */
  lookAt?: PathLookAt;
}

/** A `flyAlongPath.lookAt` target: a twin, or a point in `GeoPathPoint` units. */
export type PathLookAt = PathLookAtTwin | GeoPathPoint;

/** A `flyAlongPath.lookAt` twin target. */
export interface PathLookAtTwin {
  /** The twin to keep in view; followed while it moves. */
  twinId: string;
}

/**
 * Set the GLOBAL playback speed of all camera motion — the orientation editor's
 * play-speed control. The viewer scales its virtual clock, so every timed camera
 * verb (fly-to, flyAlongPath, orbit, look, focus) AND the free camera run
 * proportionally faster or slower, with no per-verb change. `factorMilli / 1000`
 * is the multiplier (1000 = normal, 2000 = 2×, 500 = half); the viewer clamps it
 * to a sane range. Global and persistent until the next `setPlaybackSpeed`; a
 * fresh session starts at 1×. This paces only what the VIEWER renders — the host
 * must scale its own beat / narration timing by the same factor to stay in sync.
 * Requires `protocolVersion >= 24`.
 */
export interface SetPlaybackSpeedMessage {
  type: 'setPlaybackSpeed';
  /** Playback multiplier × 1000 (integer; 1000 = normal). */
  factorMilli: number;
}

/**
 * Fly the orbit camera to a TWIN and frame it — the twin-targeted counterpart to
 * `flyToGeo`. The viewer resolves the twin's live world position and bounds
 * itself (no coordinate, and no project origin needed — the twin is already in
 * world space), so this lands even before the origin resolves.
 *
 * `rangeMilli` absent = frame the twin's own bounds (a bounding-sphere stand-off,
 * the framing `focus`/`select` use); present = an explicit orbit radius in mm.
 * `headingMilli`/`pitchMilli` absent keep the camera's current bearing/tilt (same
 * absent-vs-zero contract as `flyToGeo`: 0 is a meaningful North / horizon). All
 * integer fields. The orbit always looks at its pivot, so on arrival the twin is
 * both centred and the new orbit centre — no separate "look at destination" flag.
 * Requires viewer `protocolVersion >= 7`.
 */
export interface FlyToTwinMessage {
  type: 'flyToTwin';
  twinId: string;
  rangeMilli?: number;
  headingMilli?: number;
  pitchMilli?: number;
  /** Flight time in milliseconds. Absent = the viewer's default flight. 0 = no
   *  flight: the camera is on the pose at once (level 39; an older viewer flies
   *  with the default duration). */
  durationMillis?: number;
  /** Opaque correlation id. Present = the viewer posts exactly one
   *  `cameraVerbDone` carrying this id when the verb ends, however it ends.
   *  Absent = no ack (the pre-level-11 behaviour). A string, not a number, for
   *  the same reason `getCameraPose.requestId` is: the inbound
   *  no-fractional-floats rule would silently kill a `Date.now() +
   *  Math.random()` id. Requires viewer `protocolVersion >= 11`. */
  requestId?: string;
}

/**
 * Rotate the camera IN PLACE to face a twin — no translation. The camera
 * position is held; the orbit re-pivots onto the twin (it becomes the new orbit
 * centre) so a subsequent orbit revolves around it. `durationMillis` paces the
 * turn (absent = the viewer's snappy default). The viewer derives the bearing/
 * tilt from the live camera position and the twin's world position, so no
 * coordinate or origin is needed. Requires viewer `protocolVersion >= 7`.
 */
export interface LookAtTwinMessage {
  type: 'lookAtTwin';
  twinId: string;
  durationMillis?: number;
  /** Opaque correlation id. Present = the viewer posts exactly one
   *  `cameraVerbDone` carrying this id when the verb ends, however it ends.
   *  Absent = no ack (the pre-level-11 behaviour). A string, not a number, for
   *  the same reason `getCameraPose.requestId` is: the inbound
   *  no-fractional-floats rule would silently kill a `Date.now() +
   *  Math.random()` id. Requires viewer `protocolVersion >= 11`. */
  requestId?: string;
}

/**
 * Rotate the camera in place to face a WGS84 coordinate — the coordinate-targeted
 * counterpart to `lookAtTwin`. Needs the project origin to project the target
 * (Project/Twin mode only). Integer fields, same units as `flyToGeo` (degrees ×
 * 1e7, millimetres of height in the project datum). Requires `protocolVersion >= 7`.
 */
export interface LookAtGeoMessage {
  type: 'lookAtGeo';
  latE7: number;
  lonE7: number;
  elevMilli: number;
  durationMillis?: number;
  /** Opaque correlation id. Present = the viewer posts exactly one
   *  `cameraVerbDone` carrying this id when the verb ends, however it ends.
   *  Absent = no ack (the pre-level-11 behaviour). A string, not a number, for
   *  the same reason `getCameraPose.requestId` is: the inbound
   *  no-fractional-floats rule would silently kill a `Date.now() +
   *  Math.random()` id. Requires viewer `protocolVersion >= 11`. */
  requestId?: string;
}

/**
 * Frame one twin as seen FROM the direction of another: the orbit pivots on
 * `lookAtTwinId` and the camera ends on `flyTwinId`'s side of it, looking back at
 * the look-at twin. `rangeMilli` absent = stand off at the distance between the
 * two twins (camera roughly at the fly twin); present = an explicit orbit radius.
 *
 * Orbit easing couples position and rotation into ONE eased transition, so —
 * unlike the Unreal client's equivalent — there is no separate look-at
 * blend-start knob; the whole move is a single paced transition. Requires viewer
 * `protocolVersion >= 7`.
 */
export interface FlyToTwinLookAtTwinMessage {
  type: 'flyToTwinLookAtTwin';
  flyTwinId: string;
  lookAtTwinId: string;
  rangeMilli?: number;
  /** Flight time in milliseconds. Absent = the viewer's default flight. 0 = no
   *  flight: the camera is on the pose at once (level 39; an older viewer flies
   *  with the default duration). */
  durationMillis?: number;
  /** Opaque correlation id. Present = the viewer posts exactly one
   *  `cameraVerbDone` carrying this id when the verb ends, however it ends.
   *  Absent = no ack (the pre-level-11 behaviour). A string, not a number, for
   *  the same reason `getCameraPose.requestId` is: the inbound
   *  no-fractional-floats rule would silently kill a `Date.now() +
   *  Math.random()` id. Requires viewer `protocolVersion >= 11`. */
  requestId?: string;
}

/**
 * Fly to one target while aiming the camera at ANOTHER for the whole flight —
 * the generalized fly-and-look, where EACH of the fly and look targets is a twin
 * (`flyTwinId` / `lookTwinId`) OR a WGS84 coordinate (`flyLatE7`/`flyLonE7`/
 * `flyElevMilli`, `lookLatE7`/`lookLonE7`/`lookElevMilli`; integer E7/milli like
 * `flyToGeo`). A superset of `flyToTwinLookAtTwin` (kept for back-compat) —
 * provide exactly one of the twin id or the lat/lon/elev triple per target. The
 * geo cases need the project origin; the twin cases don't. `rangeMilli` absent =
 * stand off at the distance between the two resolved points.
 */
export interface FlyToLookAtMessage {
  type: 'flyToLookAt';
  flyTwinId?: string;
  flyLatE7?: number;
  flyLonE7?: number;
  flyElevMilli?: number;
  lookTwinId?: string;
  lookLatE7?: number;
  lookLonE7?: number;
  lookElevMilli?: number;
  rangeMilli?: number;
  /** Flight time in milliseconds. Absent = the viewer's default flight. 0 = no
   *  flight: the camera is on the pose at once (level 39; an older viewer flies
   *  with the default duration). */
  durationMillis?: number;
  /** Opaque correlation id — same ack contract as the other camera verbs. */
  requestId?: string;
}

/**
 * Continuously orbit the camera around a twin. Unlike the one-shot verbs, this
 * runs every frame until a `stopCamera` (or any other camera command) replaces
 * it — the pivot stays locked on the twin as the camera revolves.
 * `rotateSpeedMilli` = degrees/second × 1000 (absent = a gentle default; **0 is
 * meaningful** — a parked framing hold, not "no rotation requested").
 * `distanceMilli` (orbit radius, mm) and `pitchMilli` (tilt, negative-down,
 * deg × 1000) are optional; absent keeps the current arm / tilt. All integer
 * fields — see `setTime`. The continuous camera-motion verbs are guarded by a
 * STANDALONE fixture case on each side, kept out of the mirrored
 * `INBOUND_FIXTURES` array (matching the Rust `camera_motion_commands_deserialize`
 * test).
 */
export interface OrbitTwinMessage {
  type: 'orbitTwin';
  twinId: string;
  rotateSpeedMilli?: number;
  distanceMilli?: number;
  pitchMilli?: number;
}

/**
 * Keep the camera trained on a twin as it moves: each frame the orbit pivot is
 * re-centred on the twin's live world position, holding the camera's bearing /
 * tilt / arm, so a moving twin stays framed. Runs until `stopCamera` (or
 * another camera command). `distanceMilli` (follow arm, mm) and `pitchMilli`
 * (tilt, negative-down, deg × 1000) are optional; absent keeps the current
 * arm / tilt. Unlike `orbitTwin` there is no rotation and no duration — a
 * follow holds a fixed offset indefinitely.
 */
export interface FollowTwinMessage {
  type: 'followTwin';
  twinId: string;
  distanceMilli?: number;
  pitchMilli?: number;
}

/**
 * Stop any continuous camera motion started by `orbitTwin` / `followTwin`.
 * A no-op when none is active.
 */
export interface StopCameraMessage {
  type: 'stopCamera';
}

/**
 * Per-mode camera tuning, INTEGER-ENCODED per the wire rule (the bridge drops
 * fractional floats): speeds as mm/s (`*Mm`), sensitivities/scales as
 * value×1000 (`*Milli`), booleans as-is. Every field is optional; the viewer
 * keeps its current value for any omitted one.
 */
export interface CameraParams {
  /** Free Look move speed, mm/s. */
  freeLookSpeedMm?: number;
  /** Look sensitivity (Free Look / Walk), ×1000. */
  lookSensMilli?: number;
  /** Free Look wheel-dolly scale, ×1000. */
  freeLookScrollMoveScaleMilli?: number;
  /** Free Orbit rotate sensitivity, ×1000. */
  orbitRotateMilli?: number;
  /** Free Orbit zoom sensitivity (relative to the 0.15 baseline), ×1000. */
  orbitZoomMilli?: number;
  /** Free Orbit pan sensitivity, ×1000. */
  orbitPanMilli?: number;
  /** Free Orbit smoothing, ×1000. */
  orbitSmoothingMilli?: number;
  /** Free Orbit pivot-focus marker dot. */
  orbitPivotDot?: boolean;
  /** Walk speed, mm/s. */
  walkSpeedMm?: number;
  /** Walk gravity scale, ×1000. */
  walkGravityMilli?: number;
}

/**
 * Switch the interactive camera rig: `freeLook` (WASD drone + RMB-hold look),
 * `freeOrbit` (RMB orbits a cursor-raycast pivot, MMB pans, wheel zooms), or
 * `walk` (grounded first-person). `params` carries per-mode tuning and is
 * re-sent on every change (the viewer applies params even when the mode is
 * unchanged). Additive — a viewer built before this verb ignores it and keeps
 * its current rig — so it carries no protocol-version bump.
 */
export interface SetCameraModeMessage {
  type: 'setCameraMode';
  mode: 'freeLook' | 'freeOrbit' | 'walk';
  params?: CameraParams;
}

/**
 * Ask where the camera is; the viewer replies with exactly one `cameraPose`
 * carrying the same `requestId` (a string on purpose — an inbound number
 * would be subject to the integer-only rule).
 */
export interface GetCameraPoseMessage {
  type: 'getCameraPose';
  requestId: string;
}

/**
 * Pre-import ghost markers: the would-be positions of twins a mapped import
 * WOULD create, shown as translucent dots before apply. No DB writes. `data`
 * is CSV `lat_e7,lon_e7,elev_milli` per line (same units as `flyToGeo`);
 * empty string clears; each message replaces the whole set.
 */
export interface GhostMarkersMessage {
  type: 'ghostMarkers';
  data: string;
}

/**
 * Highlight ONE geodetic point — a pulsing marker at the host's currently
 * selected geo location (e.g. a tour command's coordinates), matching the
 * host's own 2D-map highlight. Complements `ghostMarkers` (the whole tour
 * path). Integer E7/milli per the wire rule, same units as `flyToGeo`. All
 * three coords present = show; ANY absent = clear. Additive — an older
 * viewer drops it silently.
 */
export interface HighlightGeoMessage {
  type: 'highlightGeo';
  latE7?: number;
  lonE7?: number;
  elevMilli?: number;
}

/**
 * Highlight a SECOND geodetic point in GREEN, shown alongside `highlightGeo`
 * (orange) — the orientation editor marks a Fly + look command's two location
 * targets with the pair (fly = this green point, look = the orange one). Same
 * integer E7/milli wire rule and clear-on-any-absent semantics as
 * `highlightGeo`, independent of it (either can show without the other).
 * Additive — an older viewer drops it silently.
 */
export interface HighlightFlyMessage {
  type: 'highlightFly';
  latE7?: number;
  lonE7?: number;
  elevMilli?: number;
}

/**
 * Highlight a twin by id. Unlike `highlightGeo` (a fixed coordinate), the viewer
 * resolves the twin's ACTUAL world position — its mesh centre, or its live
 * entity position for a mesh-less twin — and drives the same pulsing marker, so
 * the cue lands where the twin renders rather than on its stored geo anchor.
 * An empty `twinId` clears the highlight. Additive — an older viewer ignores it.
 */
export interface HighlightTwinMessage {
  type: 'highlightTwin';
  twinId: string;
}

/**
 * Toggle authoring mode: the in-viewer translate+rotate gizmo on the selected
 * twin (project/twin mode). On drag-end the viewer posts a `twinTransform`,
 * which the host persists via `update_twin_static_location` +
 * `update_twin_static_orientation`.
 *
 * Distinct from `editTransform` on purpose — that is the ASSET inspector's
 * correction gizmo (it also drives the twin ROTATE-only gizmo for
 * backwards-compatibility). Both toggles are independent and stay live; the
 * viewer keeps their targets disjoint. Defaults to off: an embed that never
 * sends this behaves exactly as before.
 */
export interface AuthorModeMessage {
  type: 'authorMode';
  enabled: boolean;
  /**
   * Which handles the twin gizmo offers (level 12). Omit for `'full'` — every
   * host written before level 12 is unaffected.
   *
   * - `'yaw-elevate'` — rotate about the VERTICAL axis + move ALONG it, and
   *   nothing else. Place a machine, turn it, lift it onto a pad; a stray drag
   *   cannot shift it off its surveyed lat/lon, tilt it, or stretch its asset.
   *   Scale is off in this mode.
   * - `'full'` — every handle the twin is eligible for (translate/rotate on all
   *   three axes). The twin gizmo never offers scale: that is the asset's
   *   shared rendition correction, edited on the asset page only.
   *
   * `twinTransform` still reports the full pose either way; under
   * `'yaw-elevate'` only `elev` and `yawDeg` can actually change.
   */
  gizmo?: GizmoPolicy;
}

/** Handle set for the authoring gizmo — see {@link AuthorModeMessage.gizmo}. */
export type GizmoPolicy = 'yaw-elevate' | 'full';

/** What a drawn path means: an open polyline or a closed area. */
export type PathKind = 'line' | 'polygon';

/**
 * Arm (or disarm) the path/area draw tool. While armed, each authoring ground
 * click appends a vertex instead of posting `groundPicked`, and the growing path
 * renders live. Double-click or `Enter` finishes it → `pathDrawn`; `Escape`
 * discards the in-progress vertices.
 *
 * Arming is HOST-owned and never self-clears: finishing leaves the tool armed
 * for the next path, and `Escape` only throws away the vertices — so this
 * toggle's state can't silently desync from the viewer's. Send `enabled: false`
 * to put the tool away (which also discards anything in progress).
 *
 * Requires `authorMode` — the vertices are the same ground pick, so with
 * authoring off the tool is armed but inert.
 */
export interface DrawPathMessage {
  type: 'drawPath';
  kind: PathKind;
  enabled: boolean;
  /**
   * Level 13. `'edit'` edits the existing path in `coords` instead of drawing a
   * new one; omitted = `'new'`, the whole-path redraw every host got before 13.
   */
  mode?: PathDrawMode;
  /**
   * Level 13, `mode: 'edit'` only — the path's CURRENT vertices, which the
   * viewer renders with one draggable handle each.
   *
   * Integer-encoded (`latE7` / `lonE7` / `elevMilli`, the same shape overlays
   * and `flyToGeo` use), NOT the float `PathVertex`es `pathDrawn` reports: this
   * is an inbound message, and a fractional float silently kills the whole
   * message (see the float rule at the top of this file). Send back the
   * `elevMilli` you got from `pathDrawn`'s `elev`. An omitted `elevMilli`
   * puts the vertex on the ground datum, where the viewer draws a geospatial
   * vertex with no altitude, and `pathDrawn` then reports that height for it.
   *
   * A CLOSED polygon ring (first vertex repeated as the last — exactly what
   * `pathDrawn` handed you) is accepted and de-duplicated, so the round-trip
   * needs no fix-up in either direction.
   */
  coords?: OverlayCoord[];
  /**
   * Where a dropped vertex's coordinate comes from. `'ground'` (the default)
   * raycasts the surface under the cursor — the classic surface draw.
   * `'camera'` instead records the viewer CAMERA's own world position, so an
   * author can free-fly through an underground drift and drop a waypoint per
   * click at drift level, where there is no ground under the cursor to pick.
   * Either way the finish posts the same `pathDrawn`, so the host save path is
   * unchanged. Omitted = `'ground'`, byte-for-byte with pre-this-level hosts.
   */
  capture?: PathCaptureSource;
}

// --- level 13: path vertex edit ---
/**
 * Which job `drawPath` arms the tool for (level 13).
 *
 * - `'new'` — click out a fresh path from nothing. The default, and the only
 *   mode before level 13.
 * - `'edit'` — load `DrawPathMessage.coords` and edit them in place: drag a
 *   handle to move a vertex (ground-snapped exactly like a fresh click, same
 *   datum rules), click a segment MIDPOINT handle to insert one, and
 *   modifier-click (Shift/Alt) or `Delete`/`Backspace` over a handle to remove
 *   one — never below the kind's minimum (2 for a line, 3 for a polygon).
 *
 * Both modes finish the same way (`Enter` or double-click) and reply with the
 * same `pathDrawn`, carrying the FULL vertex list — so a host writes an edit
 * with exactly the code it already writes a new path with, and needs no new
 * write path at all. Since level 27 every completed gesture (a drag end, a
 * removal; in new mode each click once the path is valid) also posts
 * `pathChanged` in the same shape, for a host that writes per gesture;
 * mid-drag positions are never sent.
 *
 * `Escape` (or `enabled: false`) cancels: nothing is posted and nothing is
 * restored — you still hold the original, which you never gave up.
 */
export type PathDrawMode = 'new' | 'edit';
// --- end level 13: path vertex edit ---

/**
 * Where `drawPath` sources a dropped vertex's coordinate.
 *
 * - `'ground'` — the raycast hit under the cursor (the default, the only source
 *   before this field). Surface draw: haul roads, pit outlines, anything with
 *   ground beneath it.
 * - `'camera'` — the viewer camera's own world position. The author free-flies
 *   the camera through the mine and each click drops a waypoint where the camera
 *   IS, so an underground path is authored at drift level where there is no
 *   ground under the cursor to pick.
 *
 * Both finish the same way and reply with the same `pathDrawn`, so a host
 * persists either exactly as it already persists a ground-drawn path.
 */
export type PathCaptureSource = 'ground' | 'camera';

/**
 * Arm/disarm the surface ALIGNMENT tool — the same state `F4` toggles in the
 * viewer, so the hotkey and a host control drive one switch and cannot desync.
 * Needs no target: the first MODEL click names the surface being aligned.
 */
export interface AlignSurfaceMessage {
  type: 'alignSurface';
  enabled: boolean;
}

/**
 * Arm (or disarm) the pick-point tool. While armed, a left click raycasts
 * terrain + every object under the cursor and the viewer replies with the
 * snapped WGS84 coordinate as `pointPicked`.
 *
 * Independent of `authorMode`: arms NO gizmo, creates no twin, and — unlike the
 * authoring `groundPicked` — snaps to ANY geometry including interactive
 * twins/buildings (a rooftop is a valid stop point). Twin selection is
 * suppressed while armed, so a pick click never opens a details drawer.
 * Absolute state, host-owned, never self-clears (like `alignSurface`): send
 * `enabled: false` to put it away. Requires viewer `protocolVersion >= 6`.
 *
 * Built for the orientation-tour editor: arm it while the user sets a stop's
 * start/end location by clicking the 3D map, read back the coordinate, disarm.
 */
export interface PickPointMessage {
  type: 'pickPoint';
  enabled: boolean;
}

/**
 * Commit the armed draw tool's path from the host, exactly as `Enter` does
 * (level 21): the viewer posts the same `pathDrawn` and the tool stays armed
 * for the host to put away. A no-op when nothing is armed or the path is
 * below its kind's minimum (2 for a line, 3 for a polygon). Cancelling is
 * still `drawPath { enabled: false }`.
 */
export interface FinishDrawPathMessage {
  type: 'finishDrawPath';
}

/**
 * Host-controlled twin ghosting. Every twin named here renders translucent and
 * is excluded from ALL pick raycasts (selection click/hover, context menu,
 * authoring ground pick, camera zoom pivot), so clicks and gizmo placement
 * resolve through it to whatever is underneath. Same set semantics as
 * `pendingTwins`/`ghostMarkers`: each message REPLACES the whole ghost set; an
 * empty list clears it.
 *
 * Distinct from `ghostMarkers` on purpose — that one previews the would-be
 * POSITIONS of a mapped import as translucent dots; this one ghosts EXISTING
 * twins by id. GLB/CAD twins only: a 3D-tiles rendition's tiles render in
 * world space and are not ghosted in v1 (they are still pick-excluded, but
 * keep rendering opaque).
 */
export interface SetTwinGhostingMessage {
  type: 'setTwinGhosting';
  twinIds: string[];
}

/**
 * Per-twin show/hide. Every twin named here stops rendering AND stops picking,
 * and its tag marker goes with it. Same set semantics as `setTwinGhosting`:
 * each message REPLACES the whole hidden set, an empty list shows everything
 * again.
 *
 * Both render paths obey it. Whole-glTF scenes hide per mesh-group entity, so a
 * mesh-section twin hides independently of the parent twin whose asset it lives
 * in — and the parent can be hidden while a section of it stays visible.
 * 3D-Tiles renditions have the hidden features' triangles filtered out of each
 * resident tile's index buffer: exact at leaf tiles, approximate on the coarse
 * interior tiles that weld geometry across features.
 *
 * Distinct from `setTwinGhosting`, which keeps a twin VISIBLE (translucent)
 * while excluding it from picks.
 */
export interface SetHiddenTwinsMessage {
  type: 'setHiddenTwins';
  twinIds: string[];
}

/**
 * Ask the viewer what it speaks (level 12). Answered with exactly one
 * `description` listing the protocol level and every message `type` the loaded
 * bundle understands and emits. Costs nothing to send and is safe to send
 * early — but a viewer BELOW level 12 ignores it silently, so time out (a
 * second is plenty after `ready`) and fall back to `ReadyMessage.protocolVersion`.
 *
 * Opt-in on purpose: `ready` is unchanged and still carries only
 * `protocolVersion`. Prefer feature-detecting by NAME
 * (`inbound.includes('flyToTwin')`) over by level — a name is exact, and it
 * survives a bundle that ships a message ahead of its level bump.
 */
export interface DescribeMessage {
  type: 'describe';
}
// --- level 12: host camera release + multi-twin framing ---

/**
 * Hand the camera back to the viewer.
 *
 * Any `flyToGeo` / `flyToTwin` / `lookAtTwin` / `lookAtGeo` /
 * `flyToTwinLookAtTwin` / `orbitTwin` / `followTwin` CLAIMS the camera, which
 * suppresses the viewer's own project auto-framing so streaming twin bounds
 * cannot stomp the host's move. That claim used to last the whole session: one
 * fly-to at boot left every project the user opened afterwards unframed, sitting
 * on the previous site's pose.
 *
 * `releaseCamera` drops the claim, stops whatever motion or flight is running
 * (each acking `interrupted` if it carried a `requestId`), and RE-ARMS the
 * auto-framer, so the viewer frames the site again at its next opportunity —
 * on the twins it has now, and again on the next project.
 *
 * Send it when your camera choreography is over: the end of a guided tour, or
 * when the user closes the panel that was driving the camera. Prefer
 * `frameScene` when you want the whole scene framed RIGHT NOW — that also
 * releases the claim, but frames once instead of re-arming.
 *
 * Requires viewer `protocolVersion >= 12`.
 */
export interface ReleaseCameraMessage {
  type: 'releaseCamera';
}

/**
 * Frame the camera on a SET of twins — the multi-twin counterpart to
 * `frameScene` (whole scene) and `flyToTwin` (exactly one).
 *
 * The viewer unions the listed twins' LIVE world positions and re-poses the
 * orbit on that box, keeping the camera's current bearing and tilt. Off-site
 * outliers are excluded exactly as the auto-framer excludes them, so one listed
 * twin with a bogus location cannot stretch the frame across the planet.
 *
 * Ids that have not spawned yet (or have no location) are SKIPPED, so a
 * partially streamed project frames what it has. An empty `twinIds`, or a set
 * where nothing ever resolves, moves nothing and posts an `error`.
 *
 * `durationMillis` paces the re-pose (absent = the viewer's snappy default;
 * 0 = on the pose at once, level 39); `requestId` opts into a
 * `cameraVerbDone` ack, exactly as on the one-shot camera verbs. Requires
 * viewer `protocolVersion >= 12`.
 */
export interface FrameTwinsMessage {
  type: 'frameTwins';
  twinIds: string[];
  durationMillis?: number;
  /** Opaque correlation id. Present = the viewer posts exactly one
   *  `cameraVerbDone` carrying this id when the verb ends, however it ends. */
  requestId?: string;
}
// --- level 12: host-driven highlight overlays ---

/**
 * The ABSOLUTE set of highlighted twins (level 12). Every id listed gets the
 * pulsing highlight marker at its live position, every twin the host
 * highlighted before and did NOT re-list loses it, and an empty list clears all
 * of them. Same replace-set semantics as `setTwinGhosting` / `setHiddenTwins`.
 *
 * The visual FOLLOWS each twin: the viewer re-resolves the ids to world points
 * every frame, so an id whose twin has not streamed in yet stays latched and
 * lights up on the frame it spawns (highlight a batch-review result before the
 * twins arrive), and a twin that moves takes its marker with it. An id for a
 * twin with no location in a geo project is deliberately never drawn.
 *
 * Composes with `select`: selection keeps its own distinct outline on the mesh,
 * so a twin can be selected and highlighted at once and read as both. Composes
 * with `highlightTwin` by REPLACEMENT — the two are one answer to "what is
 * highlighted", so a single `highlightTwin` after a set drops the set, and a set
 * drops the single `highlightTwin`/`highlightGeo` marker. Whichever the host
 * sent last is the whole answer.
 */
export interface SetHighlightedTwinsMessage {
  type: 'setHighlightedTwins';
  twinIds: string[];
}

/**
 * Draw a flat radius ring around a twin (level 12) — a horizontal circle of
 * `radiusM` metres centred on the twin's ground point, drawn x-ray (through
 * terrain and geometry) so it reads as a footprint on a pit or a slope. Like
 * `setHighlightedTwins` it follows the twin: latched until the twin spawns, and
 * it tracks a twin that moves.
 *
 * The HOST supplies the number — the viewer reads no twin property for it.
 * One ring per twin: a second message for the same `twinId` replaces the first.
 * **Removal has exactly ONE form: `radiusM: 0`** (any value <= 0) removes that
 * twin's ring. There is deliberately no `hideRadius`, so a host can never
 * desync a show against a hide.
 *
 * Integer metres, per the no-floats wire rule. A ring, not a translucent
 * sphere: the viewer already draws circles as gizmos (one call, no mesh, no
 * material, no transparent-pass sorting), and a sphere reads worse against
 * terrain.
 */
export interface ShowRadiusMessage {
  type: 'showRadius';
  twinId: string;
  radiusM: number;
}
// --- level 12: host overlays -----------------------------------------------

/** What a `setOverlay` draws. (level 12) */
export type OverlayKind = 'point' | 'line' | 'polygon';

/**
 * One overlay vertex. (level 12) Integer-encoded like every other inbound
 * coordinate on this bridge: degrees × 1e7, millimetres of height in the
 * project datum (see the float and elevation rules at the top of this file).
 *
 * `elevMilli` is optional rather than defaulted because 0 is a meaningful
 * height (the datum's zero), and OMITTING it means something else: **clamp this
 * vertex to the ground**, exactly as the viewer resolves a DTDL geometry that
 * carries no altitude. A host drawing on the terrain omits it entirely.
 */
export interface OverlayCoord {
  latE7: number;
  lonE7: number;
  elevMilli?: number;
}

/**
 * Optional per-overlay styling. (level 12) Every field is optional and takes a
 * viewer default when omitted. Integer-encoded per the float rule, which is why
 * the fill fraction is `fillOpacityMilli` (0–1000) rather than a float.
 */
export interface OverlayStyle {
  /** `#rrggbb` or `#rrggbbaa`. Unparseable = the default colour, not a drop. */
  color?: string;
  /**
   * Line/outline width in pixels. The viewer draws overlays with immediate-mode
   * gizmos, whose width is a property of the config GROUP rather than of one
   * line, so the LARGEST width any live overlay asks for applies to all of them.
   */
  widthPx?: number;
  /** Polygon fill alpha in thousandths (0–1000); 0 = outline only. */
  fillOpacityMilli?: number;
  /** Point dot diameter in pixels (approximately screen-constant). */
  pointSizePx?: number;
  /**
   * Level 21. Draw the vertices exactly as given, no Catmull-Rom smoothing.
   * The default smoothing makes a host drawing match a DTDL geospatial
   * property, which is right for a road and wrong for a surface's clip
   * footprint: that cuts with straight edges, so showing it rounded misstates
   * the hole. Points are never smoothed, so this is a no-op for them.
   */
  straight?: boolean;
}

/**
 * Draw (or REPLACE) one **host overlay**: a per-session scratch drawing the
 * embedding app owns — a planned haul road, a dig pocket, a survey annotation
 * it wants on the 3D scene while the user is looking at it. (level 12)
 *
 * **Overlays are per-session, host-owned, never persisted and never shared.**
 * They live in the viewer iframe's memory only: no database write, no other
 * viewer ever sees them, a reload draws nothing, and a `mode` change or project
 * switch clears them (the scene is rebuilt). Anything that should survive a
 * reload or be visible to a colleague is TABLE data — write it as a twin's DTDL
 * geospatial property and the viewer renders it from `core.complex_property`
 * instead, in the same visual language. This message is the scratch pad; that
 * one is the document.
 *
 * `id` is your own key, opaque to the viewer: sending the same id again
 * REPLACES that overlay wholesale (upsert — there is no incremental vertex
 * edit). `kind` picks the drawing: `point` = a billboard dot per coordinate
 * with the optional `label` beside it, `line` = a polyline through the
 * coordinates, `polygon` = a translucent fill plus its outline (the viewer
 * closes the ring, so don't repeat the first vertex unless you want to).
 *
 * Lines and outlines are drawn THROUGH terrain (the same x-ray treatment the
 * viewer's geospatial-property overlay uses), so a road stays visible over a
 * ridge. Overlays are **not pickable** — no selection, no hover, no context
 * menu; a click passes through them. They are also unaffected by
 * `setGeoPropertiesVisible`, which toggles twins' geospatial properties, not
 * this scratch pad; to hide overlays, remove them.
 */
export interface SetOverlayMessage {
  type: 'setOverlay';
  id: string;
  kind: OverlayKind;
  coords: OverlayCoord[];
  style?: OverlayStyle;
  /** Shown beside each dot of a `point` overlay. Ignored for line/polygon. */
  label?: string;
}

/**
 * Remove one host overlay by the `id` `setOverlay` created it with. An unknown
 * id is ignored. (level 12)
 */
export interface RemoveOverlayMessage {
  type: 'removeOverlay';
  id: string;
}

/**
 * Remove every host overlay. (level 12) Equivalent to one `removeOverlay` per
 * live id; the viewer also does this on its own when the `mode` changes.
 */
export interface ClearOverlaysMessage {
  type: 'clearOverlays';
}
// --- level 12: world→screen projection ---

/**
 * Ask where these twins are ON SCREEN. The viewer replies with
 * `twinsProjected` — one entry per twin it can place, in CSS pixels relative to
 * the iframe viewport with a top-left origin: the same space `contextMenu` and
 * `relationshipHover` report, and the same space the viewer positions its own
 * DOM tag markers in. This is the primitive for a host that draws its own
 * labels, label clustering or annotation anchors over the canvas.
 *
 * `subscribe` absent or `false` = ONE reply for this list, now; it leaves any
 * standing subscription alone. `subscribe: true` = reply now and again on every
 * frame the answer CHANGES (camera or twin motion) — nothing is posted while the
 * scene is still, so a host can bind the message straight to layout. A later
 * `subscribe: true` REPLACES the subscribed set outright, and an empty `twinIds`
 * with `subscribe: true` ends the subscription (silently — no final reply).
 *
 * Twins the viewer has not spawned are simply absent from the reply; asking
 * about an unknown id is not an error, and an id that spawns later starts
 * appearing on its own under a subscription. Gate on `protocolVersion >= 12`.
 */
export interface ProjectTwinsMessage {
  type: 'projectTwins';
  twinIds: string[];
  /** Absent = one-shot. See the message doc for the set semantics. */
  subscribe?: boolean;
}

/** One twin's screen placement, inside `TwinsProjectedMessage`. */
export interface TwinScreenPosition {
  twinId: string;
  /**
   * CSS pixels in the iframe viewport, top-left origin — write them straight
   * into `left` / `top` on an absolutely-positioned overlay element. This is the
   * twin ANCHOR (its entity origin, exactly where the viewer's own tag marker
   * sits for a Static-located twin), not a bounding-box corner.
   *
   * When `visible` is false because the twin does not project at all (behind the
   * camera), `x` and `y` are `0` and mean nothing — gate on `visible`, never on
   * the coordinates.
   */
  x: number;
  y: number;
  /**
   * The whole verdict for "should I draw this": in front of the camera, inside
   * the viewport, AND not occluded under the current `setTagMarkerOcclusion`
   * mode (default `terrain`, so a twin behind the hillside reads false; send
   * `setTagMarkerOcclusion` with `mode: 'none'` to get pure frustum visibility).
   */
  visible: boolean;
  /**
   * Metres from the camera eye to that anchor — meaningful even for a twin that
   * doesn't project, and the same distance the viewer's own label arbiter ranks
   * by, so a host doing label priority, size falloff or a distance cutoff can
   * use it directly. The viewer always sends it; the `?` only keeps the type
   * tolerant of a sender that doesn't.
   */
  depthM?: number;
}

/**
 * Reply to `projectTwins`: where each requested twin sits on screen right now.
 * Twins the viewer has not spawned are omitted, so `positions` can be shorter
 * than the request (or empty). Under a subscription this arrives only when the
 * answer actually changed.
 */
export interface TwinsProjectedMessage {
  type: 'twinsProjected';
  positions: TwinScreenPosition[];
}

// --- end level 12 ---
// --- level 13: multi-select ---

/**
 * The ABSOLUTE set of selected twins. Every id listed becomes selected, every
 * twin not listed is deselected, and `[]` clears the selection — the host states
 * the whole selection, it does not add to or subtract from one. Gate on
 * `protocolVersion >= 13`.
 *
 * Ids the viewer has not spawned yet LATCH exactly as `select`'s do, on the same
 * retry window: the twins that already exist are selected now and the rest join
 * as they hydrate, so a set sent right after `ready` survives auth → connect →
 * subscription → spawn. A click in the viewer (or `Escape`) cancels a still-
 * latching request, so the viewer never yanks a selection back out from under
 * the user. Ids it never spawns are simply dropped after the window; the twins
 * that did resolve stay selected.
 *
 * **This never moves the camera** — the one way it differs from `select`, whose
 * "highlight + focus camera" contract predates it. Send `frameTwins` (or
 * `flyToTwin`) alongside when you want framing too. The canonical "select these,
 * then act on them" flow is therefore: `setSelection` → optional `frameTwins` →
 * do the host-side work, and `setSelection` with `[]` when done.
 *
 * `select { twinId }` stays and is this message with one id (an empty `twinId`
 * being this message with none), so nothing written against an earlier level has
 * to change. Pairs with `SelectionChangedMessage`.
 */
export interface SetSelectionMessage {
  type: 'setSelection';
  twinIds: string[];
}

// --- end level 13 ---

// --- level 16: snap to ground ---

/**
 * Drop a twin onto whatever is under it (level 16): the ground, a pad, a roof.
 * The viewer casts straight down from above the twin, excluding the twin's own
 * geometry, and moves the twin so the BOTTOM of its bound mesh sits on the
 * first hit (the pivot-to-bottom offset is preserved, so a model whose origin
 * is not at ground contact still lands on its feet). It then posts the same
 * `twinTransform` a gizmo drag release posts, which the host persists exactly
 * as it persists a drag. The `G` key does the same for the twin the authoring
 * gizmo is attached to.
 *
 * Same eligibility as `authorMode`'s gizmo (a GLB/CAD-bound twin whose pose is
 * not live-driven, see `contextMenu.editable`); anything else answers
 * `'unsupported'`. Needs a resolved project origin, like a translate drag.
 * Tag it with a `requestId` to learn how it ended: `'completed'` once the
 * `twinTransform` is posted, `'failed'` when nothing is under the twin or the
 * twin is not in the scene. Requires viewer `protocolVersion >= 16`.
 */
export interface SnapToGroundMessage {
  type: 'snapToGround';
  twinId: string;
}

// --- end level 16 ---

// --- level 40: sample the ground under points ---
/** One point to sample: degrees × 1e7 (the float rule), no height. */
export interface GroundSamplePoint {
  latE7: number;
  lonE7: number;
}

/**
 * The height of whatever is under each point (level 40): terrain, surfaces,
 * tiles and other twins' meshes, the same ground `snapToGround` lands on. The
 * viewer casts straight down from above the scene, so a point's stored height
 * does not matter. `excludeTwinId` skips that twin's meshes (the twin that
 * owns the shape being snapped, so it does not lift its own route).
 *
 * Tag it with a `requestId`: the answer is `groundSampled` with the same id,
 * then `requestDone` (`'completed'`, or `'failed'` without a project origin,
 * with no `groundSampled`). Requires viewer `protocolVersion >= 40`.
 */
export interface SampleGroundMessage {
  type: 'sampleGround';
  /** The points to sample, answered in this order. */
  points: GroundSamplePoint[];
  /** A twin whose meshes are not ground for this request. */
  excludeTwinId?: string;
}
// --- end level 40 ---

// --- Bevy → Host (outbound from iframe) ---

export type OutboundMessage =
  | ReadyMessage
  | SelectedMessage
  | NodeSelectedMessage
  | ErrorMessage
  | ScreenshotCapturedMessage
  | BootMessage
  | ActiveLodMessage
  | ReplayClockMessage
  | RenditionTransformMessage
  | TwinOrientationMessage
  | TwinTransformMessage
  | GroundPickedMessage
  | PendingTwinPlacedMessage
  | PointPickedMessage
  | PathDrawnMessage
  | PathChangedMessage
  | RelationshipHoverMessage
  | RelationshipHoverEndMessage
  | RelationshipClickedMessage
  | RelationshipContextMenuMessage
  | GeoContextMenuMessage
  | PathSegmentContextMenuMessage
  | ContextMenuMessage
  | CameraPoseMessage
  | SurfaceAlignedMessage
  | CameraVerbDoneMessage
  | CameraParamChangedMessage
  // --- level 12 ---
  | DescriptionMessage
  // --- level 12: world→screen projection ---
  | TwinsProjectedMessage
  // --- end level 12 ---
  // --- level 13: multi-select ---
  | SelectionChangedMessage
  // --- level 14: request correlation ---
  | RequestDoneMessage
  // --- end level 14 ---
  // --- level 20: interactive stop marker ---
  | StopMarkerReachedMessage
  | StopMarkerLeftMessage
  | TwinDoubleClickedMessage
  // --- end level 20 ---
  // --- level 33: measure tool ---
  | MeasureChangedMessage
  // --- end level 33 ---
  // --- level 35: sightline tool and path playback ---
  | PathProgressMessage
  | SightlineChangedMessage
  // --- end level 35 ---
  // --- level 38: continuous motion ended by the user ---
  | CameraMotionEndedMessage
  // --- end level 38 ---
  // --- level 40: sampled ground heights ---
  | GroundSampledMessage;
// --- end level 40 ---

/**
 * The one-shot camera verb tagged `requestId` has ENDED — exactly one of these
 * per tagged verb, whichever way it ends. This is what a guided tour awaits
 * instead of a fixed delay. Without it a host could see a verb start and never
 * learn whether it landed, so an orientation runtime awaiting a beat on a
 * geometry-less or unplaced twin locked its controls forever (downstream issue 77).
 *
 * `verb` is the `type` of the message that carried the id (`'flyToTwin'`, …),
 * so a host can log and route without keeping its own id→verb map.
 *
 * `outcome`:
 *  - `'completed'` — the verb reached its target. For the flying verbs
 *    (`flyToGeo` / `flyToTwin` / `flyToTwinLookAtTwin`) that is the moment the
 *    scripted flight arrives; for the rotate-in-place look verbs it is the
 *    moment the pose is written (the orbit crate eases the last few degrees
 *    after, so read this as "committed", not "pixels settled"). A flight the
 *    viewer finds already framed — below its minimum flight distance — snaps
 *    and reports `'completed'` too.
 *  - `'interrupted'` — something superseded it before it finished: a newer
 *    camera verb, `orbitTwin` / `followTwin` / `stopCamera`, or the user
 *    grabbing the rig (orbit/pan drag, scroll zoom). The camera is wherever the
 *    interruption left it. A tour should read this as "the human took over",
 *    not as an error.
 *  - `'unresolvable'` — the target never resolved inside the viewer's ~30 s
 *    budget: the named twin never spawned or has no location, the project
 *    origin never came up, or the viewer is in a mode with no basemap. The
 *    uncorrelated `error` is ALSO posted, for hosts
 *    below level 11 — a level-11 host should key off this and ignore that one,
 *    or it double-reports.
 *  - `'timeout'` — the flight armed but never reached its end (the viewer lost
 *    its camera mid-flight). Distinct from `'unresolvable'`: the target WAS
 *    resolved. Rare; it exists so "exactly one ack per tagged verb" holds
 *    without a host-side timer as backstop.
 *
 * `reason` is human-readable detail, present on the failure outcomes only.
 * Never parse it — the outcome is the contract, the reason is for logs.
 */
export interface CameraVerbDoneMessage {
  type: 'cameraVerbDone';
  /** Echoes the `requestId` of the verb that ended. */
  requestId: string;
  /** The `type` of the verb that ended, e.g. `'flyToTwin'`. */
  verb: string;
  outcome: 'completed' | 'interrupted' | 'unresolvable' | 'timeout';
  reason?: string;
}

/**
 * A camera tuning value was changed IN the viewer (today: Free Look move speed
 * via `+`/`-` or Shift+wheel). The gesture scales the SAME base speed the host
 * authors through `setCameraMode.params.freeLookSpeedMm`, and this reports the
 * new value so the host's camera-controls UI stays truthful. Echoing the
 * identical value back in the host's next params re-send is a no-op by
 * construction, so there is no feedback loop. Additive — a host that doesn't
 * know this message just ignores it.
 */
export interface CameraParamChangedMessage {
  type: 'cameraParamChanged';
  mode: string;
  /** mm/s — the same encoding as the inbound `freeLookSpeedMm` param. */
  freeLookSpeedMm: number;
}

/**
 * Reply to `getCameraPose`, echoing its `requestId` — this bridge's only
 * correlated response. `lat`/`lon`/`elev` are the CAMERA's position, `focus*`
 * the orbit pivot (metres in the project datum). `headingDeg` is a compass
 * bearing, `pitchDeg` negative when looking down — exactly what `flyToGeo`
 * accepts, so a pose can be fed straight back into a fly-to. Floats are fine
 * outbound; the integer-only rule is inbound-only.
 *
 * `vfovDeg` (vertical field of view, DEGREES) and `aspect` (width / height)
 * complete the view frustum, so a host can ask the server what is in view and
 * not merely where the camera stands. Level 12. Optional twice over: absent
 * from a pre-12 viewer, and absent on a non-perspective camera, which has no
 * field of view to report.
 */
export interface CameraPoseMessage {
  type: 'cameraPose';
  requestId: string;
  lat: number;
  lon: number;
  elev: number;
  headingDeg: number;
  pitchDeg: number;
  rangeM: number;
  focusLat: number;
  focusLon: number;
  focusElev: number;
  vfovDeg?: number;
  aspect?: number;
}

/**
 * The cursor is hovering a relationship line in the 3D viewer. `x`/`y` are the
 * cursor position in CSS pixels relative to the viewer canvas — the host anchors a
 * tooltip there naming the edge. Sent on hover enter / switch; cleared by
 * `RelationshipHoverEndMessage`.
 */
export interface RelationshipHoverMessage {
  type: 'relationshipHover';
  sourceTwinId: string;
  targetTwinId: string;
  name: string;
  /** How many relationships this MERGED line carries (the twin-pair's count).
   *  1 = a lone relationship; >1 means several collapsed into one line — show
   *  "N relationships". `name` is the representative (first) one. */
  count: number;
  x: number;
  y: number;
}

/** The cursor left the hovered relationship line — host hides the tooltip. */
export interface RelationshipHoverEndMessage {
  type: 'relationshipHoverEnd';
}

/**
 * The user left-clicked a relationship line in the 3D viewer. The host opens the
 * relationship's properties window — the same scoped relationship view the graph
 * section pops on an edge tap (the source twin's details, filtered to this
 * relationship instance). `relationshipId` is the row's 64-bit id as a STRING (a
 * JS number would lose precision past 2^53); parse it to a `bigint` to match the
 * relationship row. `x`/`y` are the cursor in CSS pixels relative to the viewer
 * canvas — the same space `RelationshipHoverMessage` reports. Clicking a line
 * does NOT also select the twin behind it.
 */
/**
 * One relationship in a clicked merged line — enough to label a picker row
 * (`name`, `sourceTwinId`→`targetTwinId`) and open its properties by
 * `relationshipId` (parse to `bigint`).
 */
export interface RelationshipClickedMember {
  relationshipId: string;
  name: string;
  sourceTwinId: string;
  targetTwinId: string;
}

export interface RelationshipClickedMessage {
  type: 'relationshipClicked';
  sourceTwinId: string;
  targetTwinId: string;
  name: string;
  relationshipId: string;
  /**
   * Every relationship the clicked MERGED line carries (the representative
   * above is `members[0]`). One entry for a lone line; several when the line
   * bundles a cluster-pair's relationships — the host pops a picker of these and
   * opens the chosen one's properties. Omitted by an older viewer, so fall back
   * to the single representative fields above.
   */
  members?: RelationshipClickedMember[];
  x: number;
  y: number;
}

/**
 * The user right-clicked a relationship line in the 3D viewer. Same payload as
 * {@link RelationshipClickedMessage}; the host pops the relationship menu
 * (properties, retarget, delete) at `x`/`y`. The twin drawn behind the line
 * gets no `contextMenu` for this click.
 */
export interface RelationshipContextMenuMessage {
  type: 'relationshipContextMenu';
  sourceTwinId: string;
  targetTwinId: string;
  name: string;
  relationshipId: string;
  /** Every relationship the line carries, as in `relationshipClicked`. */
  members?: RelationshipClickedMember[];
  x: number;
  y: number;
}

/**
 * Level 28: the user right-clicked a drawn geospatial shape (a twin's
 * `Geospatial` property value) in the 3D viewer. The host pops that
 * property's menu at `x`/`y`, CSS pixels relative to the canvas, as for
 * `contextMenu`. A twin mesh nearer the camera keeps its `contextMenu` and a
 * hovered relationship line its `relationshipContextMenu`; while the draw
 * tool is armed a shape is not hit.
 */
export interface GeoContextMenuMessage {
  type: 'geoContextMenu';
  twinId: string;
  propertyName: string;
  /** The part of a Multi* value (a MultiPolygon part is all its rings); absent for a single shape. */
  part?: number;
  x: number;
  y: number;
}

/**
 * Level 31: the user right-clicked a midpoint or vertex handle while the draw
 * tool edits a closed line (a vertex gives the segment after it). The host pops "Open here" at `x`/`y`, CSS pixels
 * relative to the canvas, as for `contextMenu`. `segment` runs from vertex
 * `segment` to the next (the vertices as `drawPath` sent them, without the
 * closing copy), the last one being the closing segment.
 */
export interface PathSegmentContextMenuMessage {
  type: 'pathSegmentContextMenu';
  segment: number;
  x: number;
  y: number;
}

/**
 * The user right-clicked a twin in the 3D viewer. `x`/`y` are the cursor
 * position in CSS pixels relative to the viewer canvas — the host pops an HTML
 * context menu there with per-twin actions. Selection is left untouched (so
 * right-click doesn't open the details drawer); menu actions use `twinId`.
 *
 * `editable` mirrors the viewer's gizmo eligibility: every twin is movable
 * (GLB/CAD, anchored 3D-tiles, placeholder, or no asset at all — the entity
 * is the pose) except one streaming a georeferenced 3D-tiles set, or one
 * whose pose is live-driven by transform telemetry (a Dynamic twin with no
 * stream data yet is editable — the edit sets its seed pose). Grey out
 * "Move & rotate" when false.
 *
 * `notEditableReason` (level 18): a user-facing sentence saying why
 * (georeferenced 3D-tiles, or the live stream's name), present exactly when
 * `editable` is false — show it as the tooltip on the greyed items.
 */
export interface ContextMenuMessage {
  type: 'contextMenu';
  twinId: string;
  x: number;
  y: number;
  editable: boolean;
  notEditableReason?: string;
  /**
   * When the right-clicked marker is a CLUSTER (overlapping markers merged into
   * one badge), the twins sharing it — the representative (`twinId`) first, each
   * with its own editability. Absent/empty for a single marker or the canvas
   * picker. When present with more than one, the host shows a menu of the members
   * and opens the full twin menu as each one's submenu.
   */
  members?: ContextMenuMember[];
}

/** One twin sharing a cluster marker, in {@link ContextMenuMessage.members}. */
export interface ContextMenuMember {
  twinId: string;
  editable: boolean;
  notEditableReason?: string;
}

/**
 * The user finished rotating a twin with the in-viewer rotate gizmo
 * (Project/Twin mode). Only model-based twins (GLB/CAD) are rotatable — 3D-tiles
 * twins render in world space and don't follow the twin entity; `Dynamic`
 * (telemetry-driven) twins are excluded too. The host persists this via
 * `update_twin_static_orientation`. Angles are COMPASS degrees (`yawDeg` 0°=North,
 * clockwise, 90°=East — the convention the reducer and the viewer's spatial
 * source share). The rotation persists across reload for Static twins. Rotation
 * only: the twin keeps its static/geo position.
 */
export interface TwinOrientationMessage {
  type: 'twinOrientation';
  twinId: string;
  yawDeg: number;
  pitchDeg: number;
  rollDeg: number;
}

/**
 * The user finished dragging a twin with the in-viewer AUTHORING gizmo
 * (`authorMode`; Project/Twin mode). Position AND rotation — the host persists
 * both, via `update_twin_static_location` + `update_twin_static_orientation`.
 * Same eligibility as `twinOrientation`: model-based (GLB/CAD) twins only, never
 * `Dynamic` ones.
 *
 * `lat`/`lon` are WGS84 degrees and `elev` is metres in the project datum
 * (the one twin rows use; see the top of this file). Angles are COMPASS degrees (`yawDeg`
 * 0°=North, clockwise), like `twinOrientation` and `cameraPose`.
 *
 * Does NOT replace `twinOrientation`: that stays the rotate-only message the
 * `editTransform` toggle emits, and it is also what an authoring drag falls back
 * to when the viewer has no resolved project origin to un-project against (a
 * project with no geo metadata anywhere) — rotation still persists there.
 */
export interface TwinTransformMessage {
  type: 'twinTransform';
  twinId: string;
  lat: number;
  lon: number;
  elev: number;
  yawDeg: number;
  pitchDeg: number;
  rollDeg: number;
}

/**
 * The user clicked the GROUND in authoring mode (`authorMode`) — a left click
 * that hit no selectable twin but did hit terrain. The placement primitive: pair
 * it with a staged pending twin and create the twin there.
 *
 * "Ground" is real geometry only — the basemap quadrants, `project_surface`
 * ground surfaces, background tileset layers (Google 3D Tiles included), and
 * twin/tile meshes (which is how a terrain twin flagged
 * `is_ground` is pickable even though clicking it never selects it). A click
 * that hits nothing sends nothing: there is no imaginary datum plane to fall
 * back to.
 *
 * `lat`/`lon` are WGS84 degrees, un-projected exactly as `twinTransform` is, so
 * a picked point and a dragged twin agree. `elev` is metres in the project datum
 * whatever was hit. `datum` names the layer: `'orthometric'` for a basemap
 * height-mesh hit, `'ellipsoidal'` for a surface, twin/tile mesh or background
 * tileset layer (Google 3D Tiles included) hit. Both are reported in the
 * project datum; the label is kept for wire compatibility.
 */
export interface GroundPickedMessage {
  type: 'groundPicked';
  lat: number;
  lon: number;
  elev: number;
  datum: 'ellipsoidal' | 'orthometric';
}

/**
 * Reply to `placePendingTwin`: the coordinate the dropped draft's placeholder
 * was placed at. `id` echoes the draft's host id. `lat`/`lon`/`elev`/`datum`
 * carry the same meaning and caveats as `groundPicked` — un-projected through
 * the live project origin. Unlike `groundPicked`, this is ALWAYS sent (a scene
 * with no ground still resolves the camera-focus-distance fallback), so the
 * host can rely on it to stage every drop. The host stores the coordinate on
 * the draft and persists it via `add_twin_complete` on Confirm.
 */
export interface PendingTwinPlacedMessage {
  type: 'pendingTwinPlaced';
  id: string;
  lat: number;
  lon: number;
  elev: number;
  datum: 'ellipsoidal' | 'orthometric';
}

/**
 * Reply to `pickPoint`: the WGS84 coordinate a left click snapped to while the
 * pick-point tool was armed. `lat`/`lon`/`elev`/`datum` carry the same meaning
 * and caveats as `groundPicked` — un-projected through the live project origin,
 * with the same `datum` layer label. Like `groundPicked` (and unlike `pendingTwinPlaced`)
 * a click that hits nothing sends nothing: there is no datum plane to invent.
 * The orientation-tour editor writes this into the stop's start/end location.
 */
export interface PointPickedMessage {
  type: 'pointPicked';
  lat: number;
  lon: number;
  elev: number;
  datum: 'ellipsoidal' | 'orthometric';
}

/** One vertex of a drawn path — same datum caveat as `groundPicked`. */
export interface PathVertex {
  lat: number;
  lon: number;
  elev: number;
}

/**
 * A drawn path/area is finished — double-click or `Enter` after arming the tool
 * with `drawPath`. Write it onto a twin's DTDL geospatial property via
 * `update_property_complex` (`LineString` for `'line'`, a single-ring `Polygon`
 * for `'polygon'`).
 *
 * `coords` are the clicked ground points in order, each a NAMED
 * `{lat, lon, elev}` rather than a GeoJSON `[lon, lat, alt]` triple — every
 * other geo message on this bridge is named, and the positional form is the
 * classic lat/lon swap trap.
 *
 * For `'polygon'` the ring is CLOSED (first vertex repeated as the last), so it
 * drops straight into a GeoJSON/DTDL ring. A path too short to mean anything
 * (< 2 clicks for a line, < 3 for an area) is discarded and never sent.
 */
export interface PathDrawnMessage {
  type: 'pathDrawn';
  kind: PathKind;
  coords: PathVertex[];
}

/**
 * Level 27: the armed draw tool's path after a completed gesture, in the
 * `pathDrawn` shape (a polygon ring CLOSED). Edit mode: after a drag ends (a
 * midpoint insert is its drag) and after a removal. New mode: after each click
 * once the path is valid (2 vertices for a line, 3 for a polygon). Mid-drag
 * positions are never sent. The tool stays armed and keeps its vertices, so a
 * host that writes each one lets every client follow the edit live; sending
 * the same path back as `drawPath { mode: 'edit' }` is unnecessary (the viewer
 * already shows it). A pre-27 viewer never sends it: write on `pathDrawn` too.
 */
export interface PathChangedMessage {
  type: 'pathChanged';
  kind: PathKind;
  coords: PathVertex[];
}

/** Replay playhead tick — lets the host transport bar follow playback. */
export interface ReplayClockMessage {
  type: 'replayClock';
  clockMillis: number;
  playing: boolean;
  atEnd: boolean;
}

// Two emitters in the iframe: loader.mjs (Trunk data-initializer) during the
// wasm download, then boot.rs (OutboundMessage::Boot) from the first painted
// frame on.
/**
 * Startup progress, in two stages:
 *  - while the viewer downloads: `phase: 'download'` with `current`/`total` in
 *    BYTES (total is known, so a determinate bar works), then `'compile'` and
 *    `'engine'`.
 *  - once it runs: `'engine'` on the first painted frame, then
 *    `'assets'`/`'ready'` with `loaded`/`total` as GLB COUNTS.
 *
 * `current` and `loaded` carry the same idea from the two stages; read
 * `current ?? loaded`.
 */
export interface BootMessage {
  type: 'boot';
  phase: 'download' | 'compile' | 'engine' | 'assets' | 'ready' | 'error';
  current?: number;
  loaded?: number;
  total?: number;
  message?: string;
}

/**
 * The viewer is booted and ready to receive messages. `protocolVersion` is the
 * viewer's `VIEWER_PROTOCOL_VERSION` — compare against the host's to detect
 * contract skew.
 */
export interface ReadyMessage {
  type: 'ready';
  readonly protocolVersion: number;
}

/**
 * The PRIMARY selected twin changed. Unchanged since level 1 and deliberately
 * so — it names one twin, it is never sent for a deselect, and every host built
 * against any level keeps working.
 *
 * Since level 13 the selection is a set and this reports only its primary (the
 * last twin added, or the first listed after an absolute `setSelection`). For
 * the whole selection, and for the deselect this message cannot express, read
 * `selectionChanged`.
 */
export interface SelectedMessage {
  type: 'selected';
  twinId: string;
}

/**
 * A node of the standalone asset/model preview was selected (via 3D click).
 * `path` is the rooted glTF node-name path of the clicked mesh's node, so the
 * host can highlight + scroll to the matching row in its scene-hierarchy
 * outliner. Pairs with `HighlightNodeMessage`.
 */
export interface NodeSelectedMessage {
  type: 'nodeSelected';
  path: string;
}

export interface ErrorMessage {
  type: 'error';
  message: string;
}

export interface ScreenshotCapturedMessage {
  type: 'screenshotCaptured';
  dataUrl: string;
}

/**
 * Asset/Model preview — the LOD level currently displayed. `pinned` is true
 * when the host forced it via `ModeMessage.lodLevel`, false when the viewer's
 * screen-space-error selector picked it from camera distance. `maxLevel` is the
 * coarsest level in the chain (0 = single mesh / no LOD chain). Emitted whenever
 * the displayed level or its pinned-ness changes.
 */
export interface ActiveLodMessage {
  type: 'activeLod';
  level: number;
  pinned: boolean;
  maxLevel: number;
}

/**
 * The user finished dragging the correction gizmo on a rendition.
 * The host persists this via `set_rendition_transform`. `offset` is metres,
 * `eulerDeg` is `[yaw, pitch, roll]` in degrees (YXZ order), `scale` is a
 * per-axis factor.
 */
export interface RenditionTransformMessage {
  type: 'renditionTransform';
  /** Resolved glb-rendition id, or 0 when the asset has no rendition yet
   *  (the host resolves/creates the glb rendition from `assetId`). */
  renditionId: number;
  assetId: number;
  offset: [number, number, number];
  eulerDeg: [number, number, number];
  scale: [number, number, number];
}

/**
 * The composed `asset_rendition` correction an alignment implies — the same
 * fields as `RenditionTransformMessage`, persisted the same way
 * (`set_rendition_transform`).
 */
export interface RenditionCorrection {
  renditionId: number;
  offset: [number, number, number];
  eulerDeg: [number, number, number];
  scale: [number, number, number];
}

/**
 * The user applied the pin-pair ALIGNMENT tool (`F4`, then `Enter`) to a
 * `project_surface`: they pinned points on misplaced geometry to the ground
 * truth those points belong on, and this is the georeference that fit implies.
 *
 * Persist it with the `add_project_surface` UPSERT — which overwrites the WHOLE
 * row, so `name`, `layerOrder`, `enabled`, `isGround`, `clipsGround` and
 * (critically) `footprintGeojson` must be resupplied from the live row; only
 * `lat`/`lon`/`alt`/`headingDeg` here are new.
 *
 * `lat`/`lon` are WGS84 degrees and `alt` is metres in the project datum, the same
 * un-projection `twinTransform` and `groundPicked` use. The fit is PLANAR
 * (E/N): `alt` is the anchor's unchanged height re-un-projected at the new
 * position, not a solved elevation. `headingDeg` is a compass bearing.
 *
 * `renditionCorrection` is present only when the fit measured a scale
 * (`project_surface` has no scale column) — persist it with
 * `set_rendition_transform`, exactly like `renditionTransform`. **It applies to
 * the ASSET**, so it lands on every twin, project and org using it; say so
 * before writing. A `scale` near 0.3048 means the source was authored in feet.
 * Both halves ride ONE message on purpose: they used to be two, and a host that
 * only knew `renditionTransform` persisted the asset-global scale while
 * silently dropping the georeference. Persist the surface first — if that
 * throws, do not write the asset-global half.
 *
 * `rmsM` is the fit residual and is identically zero at 2 pins (4 DOF, 4
 * equations); treat it as a quality figure only at `pins >= 3`. The viewer
 * refuses to emit at all when the pins are too close together to measure a
 * scale, or when the fitted scale is absurd — those guards live in the viewer.
 */
export interface SurfaceAlignedMessage {
  type: 'surfaceAligned';
  surfaceId: number;
  assetId: number;
  lat: number;
  lon: number;
  alt: number;
  headingDeg: number;
  scale: number;
  pins: number;
  rmsM: number;
  renditionCorrection?: RenditionCorrection;
}

/**
 * The reply to `describe` (level 12) — what the loaded bundle speaks.
 * `protocolVersion` is the same number `ready` carries; `inbound` / `outbound`
 * are every message `type` it accepts / emits, in the contract's own
 * declaration order. Both lists are generated from the viewer's serde enums, so
 * they describe the running code rather than the documented contract.
 *
 * Gate optional behaviour on membership and treat a missing name as "not
 * supported here". Names are only ever ADDED — a message the viewer once
 * listed is not removed without a breaking release.
 */
export interface DescriptionMessage {
  type: 'description';
  protocolVersion: number;
  /** Every `type` the viewer accepts from the host. */
  inbound: string[];
  /** Every `type` the viewer can post to the host. */
  outbound: string[];
}

// --- level 13: multi-select ---

/**
 * The selection CHANGED, and this is all of it (level 13) — in selection order,
 * `[]` when nothing is selected.
 *
 * Posted on every change from any cause: an inbound `select` or `setSelection`,
 * a click, a ctrl/cmd-click (toggle), a shift-click (add), `Escape`, a click on
 * empty space, or the viewer closing its own properties panel. It is the only
 * message that can report a DESELECT — `selected` names the primary alone and,
 * as it always has, says nothing when the selection empties.
 *
 * The primary (the twin `selected` names) is the LAST id added, except right
 * after an absolute `setSelection`, where it is the FIRST listed. A host that
 * only ever cares about one twin can keep reading `selected` and ignore this.
 */
export interface SelectionChangedMessage {
  type: 'selectionChanged';
  twinIds: string[];
}

// --- end level 13 ---

// --- level 14: request correlation ---

/**
 * How a tagged inbound message ended.
 *
 *  - `'completed'` — the viewer finished the UI action. For a synchronous state
 *    change that is the moment it is applied; for an interactive tool, the
 *    moment its own reply is posted; for a camera verb, the verb's own
 *    `'completed'`. **It says nothing about persistence.**
 *  - `'failed'` — attempted and did not land: a camera verb whose target never
 *    resolved or whose flight never arrived, or an argument the viewer could
 *    not decode. `reason` says which.
 *  - `'interrupted'` — superseded or cancelled: an armed tool disarmed or
 *    re-armed, a camera verb the user or a newer verb took over. Read it as
 *    "the state moved on", not as an error.
 *  - `'unsupported'` — the message is understood but its action is impossible
 *    in the viewer's current mode (`editTransform` outside asset mode,
 *    `authorMode` inside one). A message the viewer does not know AT ALL cannot
 *    reply at all — use `describe` to feature-detect those.
 */
export type RequestOutcome = 'completed' | 'failed' | 'interrupted' | 'unsupported';

/**
 * An inbound message that carried a `requestId` has ENDED — exactly one of
 * these per tagged message, whichever way it ends (level 14).
 *
 * **`'completed'` means THE VIEWER FINISHED THE UI ACTION. It never means data
 * was persisted.** The bridge is the imperative channel — host intent to a
 * per-session UI process — and data does not travel on it: twins and telemetry
 * reach the viewer and the host alike by SpacetimeDB subscription, and a write
 * goes viewer intent → host reducer → row → subscription. A host that reads
 * `'completed'` as "saved" is reading the wrong channel.
 *
 * Exactly-once is structural: the viewer consumes its pending-request entry to
 * build this, so a second resolution of the same id posts nothing.
 *
 * A tagged camera verb posts BOTH this and its level-11 `cameraVerbDone`, which
 * is unchanged. Read one of the two, not both, or you will double-report.
 */
export interface RequestDoneMessage {
  type: 'requestDone';
  /** Echoes the `requestId` of the message that ended. */
  requestId: string;
  /** The `type` of the inbound message that carried the id, e.g.
   *  `'setHiddenTwins'`. Not spelled `type` for the dull reason that this
   *  message's own `type` already occupies that key — `cameraVerbDone` calls
   *  the same thing `verb`. */
  requestType: string;
  outcome: RequestOutcome;
  /** Human-readable detail on the non-`'completed'` outcomes. For logs: the
   *  outcome is the contract. */
  reason?: string;
}

// --- end level 14 ---

// --- level 20: interactive stop marker ---
/**
 * The camera entered the active stop marker's "tube" (`showStopMarker`). The
 * host treats it as "arrived at the stop" — it shows the Start/Advance prompt.
 */
export interface StopMarkerReachedMessage {
  type: 'stopMarkerReached';
}

/**
 * The camera left the active stop marker's tube before confirming — the host
 * dismisses the Start/Advance prompt.
 */
export interface StopMarkerLeftMessage {
  type: 'stopMarkerLeft';
}

/**
 * A twin was DOUBLE-clicked in the 3D view. Distinct from `selected` (single
 * click): an embedded host reads it as a deliberate "pick this twin" gesture —
 * e.g. the orientation editor adds the twin to a World-selection check's
 * expected set. The viewer also frames the clicked point; this is additive.
 * Requires viewer `protocolVersion >= 20`.
 */
export interface TwinDoubleClickedMessage {
  type: 'twinDoubleClicked';
  twinId: string;
}
// --- end level 20 ---

// --- level 33: measure tool ---
/** One placed measure point: degrees x 1e7 and orthometric elevation in mm. */
export interface MeasurePoint {
  latE7: number;
  lonE7: number;
  elevMm: number;
}

/**
 * The armed measure tool's measurement changed (`measure`). Posted on every
 * click, finish, clear and disarm, and at most every 50 ms while the cursor
 * moves. All lengths are metres, straight lines in the local ENU frame; the
 * host formats them. While `placing`, the live segment to the cursor is the
 * last entry of `segmentsM` and counts in `totalM`. `riseM` / `slopeDeg`
 * describe the current segment (the live one while placing, else the last
 * fixed one). `areaM2` is the area of a closed loop in its own best-fit plane
 * (plan area on flat ground, face area on a wall), absent otherwise.
 * `idle` with no points means the tool was cleared or disarmed; `armed`
 * tells the two apart (false once the tool is off, by the host or by a
 * second Escape in the viewer: drop the host's button state then).
 */
export interface MeasureChangedMessage {
  type: 'measureChanged';
  state: 'idle' | 'placing' | 'finished';
  points: MeasurePoint[];
  segmentsM: number[];
  totalM: number;
  riseM: number;
  slopeDeg: number;
  areaM2?: number;
  closed: boolean;
  armed: boolean;
  /**
   * The pinned box in Size mode (level 35): then `state` is `finished`,
   * `points` is empty and the segment fields are zero. Absent otherwise.
   */
  size?: MeasureSize;
}

/**
 * A pinned twin's oriented bounding box (`measureChanged.size`, level 35).
 * Metres along the asset's own axes: `lengthM` the longer horizontal extent,
 * `widthM` the other, `heightM` the vertical; `footprintM2` = length x width.
 * Rest pose. `source` is `mesh` when measured from the loaded mesh, `stored`
 * while the rendition's stored bounds stand in until the mesh streams in.
 */
export interface MeasureSize {
  twinId: string;
  lengthM: number;
  widthM: number;
  heightM: number;
  footprintM2: number;
  source: 'mesh' | 'stored';
}
// --- end level 33 ---

// --- level 35: sightline tool and path playback ---
/**
 * A `flyAlongPath` flight is running (`setPathPlayback`). Posted at most about
 * 10 times a second while it moves, and once on every pause, reverse, seek
 * and at the end. `alongM` / `totalM` are metres along the flown path, from
 * its first point. `elevM` is the camera's elevation in metres, in the same
 * frame as `cameraPose`'s elevation and `flyAlongPath`'s `elevMilli`.
 */
export interface PathProgressMessage {
  type: 'pathProgress';
  /** Metres flown from the path's first point. */
  alongM: number;
  /** The flown path's length in metres. */
  totalM: number;
  /** The camera's elevation in metres (eye height included). */
  elevM: number;
  /** False while paused. */
  playing: boolean;
  /** True while running back toward the first point. */
  reverse: boolean;
}

/**
 * The armed Sightline picker's state changed (`sightline`). Posted at most
 * every 50 ms while the cursor moves, and once on every lock, unlock and
 * clear. `hover` names the line under the cursor, `locked` the placed start;
 * `alongM` / `totalM` are metres along the line's authored vertices, from its
 * first. `part` is the Multi* part, null for a single line. `elevationOk` is
 * false when any vertex lacks an elevation (the line cannot be driven). For
 * `none` the strings are empty and the numbers 0. `armed: false` means the
 * tool left (disarmed by the host, by another tool, or by an Escape with
 * nothing locked); the host closes its panel.
 */
export interface SightlineChangedMessage {
  type: 'sightlineChanged';
  /** False once the tool has left. */
  armed: boolean;
  /** Nothing armed or under the cursor, a line under the cursor, or a placed start. */
  state: 'none' | 'hover' | 'locked';
  /** The line's twin. */
  twinId: string;
  /** The line's geospatial property. */
  propertyName: string;
  /** The Multi* part, null for a single line. */
  part: number | null;
  /** Metres from the line's first vertex to the ring. */
  alongM: number;
  /** The line's length in metres. */
  totalM: number;
  /** Every vertex has an elevation, so the line can be driven. */
  elevationOk: boolean;
}
// --- end level 35 ---
// --- level 38: continuous motion ended by the user ---
/**
 * A continuous camera motion the host started (`followTwin` / `orbitTwin`) ended
 * on its own inside the viewer because the user took the camera — a pan off a
 * followed twin, or any grab during an orbit. The host never asked for it to
 * stop and nothing else reports it (a continuous motion carries no verb ack), so
 * without this a menu's "Stop following" / "Stop orbiting" entry would linger on
 * a twin the camera no longer tracks. `twinId` is the twin the motion was locked
 * onto: clear the follow state only when it still matches, so a follow started
 * again in the meantime is left alone.
 */
export interface CameraMotionEndedMessage {
  type: 'cameraMotionEnded';
  twinId: string;
}
// --- end level 38 ---

// --- level 40: sampled ground heights ---
/**
 * The answer to `sampleGround`: `elevs[i]` is the height under `points[i]` in
 * metres in the project datum (as `pathDrawn`'s `elev`), `null` where nothing
 * is under it. Completes the request; `requestDone` follows.
 */
export interface GroundSampledMessage {
  type: 'groundSampled';
  /** Echoes the request's `requestId`; absent when it carried none. */
  requestId?: string;
  /** One height per point, in the order of `points`; `null` = nothing under it. */
  elevs: (number | null)[];
}
// --- end level 40 ---

---
description: Check and manage multiplayer presence
allowed-tools: [mcp__turbotwin, mcp__plugin_turbotwin_turbotwin]
---

# Multiplayer Presence

Claude Code automatically joins multiplayer as a visible participant ("Claude Code" with purple avatar) when the MCP server starts. Use these tools to interact with other users.

## Steps

### See who's online

```
list_online_players {}
```

### See what users are viewing

```
get_player_context {}
get_focused_twins {}
```

### Highlight something for users

```
highlight_element {elementType: "Twin", elementId: "building-1", message: "Check this anomaly"}
```

Element types: Twin, Relationship, TelemetryStream, Annotation, GraphNode, GraphEdge, Viewport3DObject

### Create a persistent insight

```
create_insight {twinId: "sensor-1", insightType: "Anomaly", content: "Temperature reading 3 sigma above normal"}
```

Insight types: Anomaly, Warning, Info, Recommendation

### Guide users to a twin

```
navigate_to_twin {twinId: "building-1", message: "Look at this building's telemetry"}
```

## Cinematic camera shots

Use the cinematic camera tools to direct the viewer's camera during demos, walkthroughs, or anomaly investigations. Every tool accepts optional `targetPresenceId` (scope to one player) and `sessionId` (override session).

### Fly to a twin with a duration

Smoothly move the camera to focus on a twin over a specified duration.

```
fly_to_twin {twinId: "building-1", message: "Heading to HQ", durationMs: 4000}
```

### Orbit a twin

Auto-rotate around a twin so viewers can inspect it from all sides.

```
orbit_twin {twinId: "turbine-3", distance: 25, pitch: -20, rotateSpeed: 20, durationMs: 12000, message: "Inspecting turbine-3"}
```

### Stop the camera

Cancel any active fly, orbit, or follow and hand camera control back to the viewer.

```
stop_camera {}
```

### Select twins for inspection

Replace the viewer's current selection with a specific set of twins.

```
select_twins {twinIds: ["sensor-101", "sensor-102", "sensor-103"], message: "These three sensors look anomalous"}
```

### Fly to a location and look at a twin

Cinematic establishing shot — fly to a vantage point while rotating to face a different twin. `flyTarget` and `lookAtTarget` are CommandTarget unions: `{tag: 'Twin', value: 'twinId'}` or `{tag: 'Location', value: {latitude, longitude, altitude?}}`.

```
fly_and_look_at {
  flyTarget: {tag: "Location", value: {latitude: 59.3293, longitude: 18.0686, altitude: 250}},
  lookAtTarget: {tag: "Twin", value: "building-1"},
  durationMs: 6000,
  lookAtBlendStart: 0.5,
  message: "Approach shot on HQ"
}
```

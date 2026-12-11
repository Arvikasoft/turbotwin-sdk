# Metadata Reducers

Metadata reducers manage TurboTwin's spatial metadata — geolocation, orientation, and location mode. These extend standard DTDL with spatial awareness.

## Location Modes

| Mode | Data Location | Use Case |
|------|---------------|----------|
| **Static** | `turbotwin_metadata` table (Core Module) | Buildings, rooms, fixed equipment |
| **Dynamic** | `twin_transform` table (Telemetry Module) | Vehicles, drones, moving assets |

## Core Module Reducers

### createTurbotwinMetadata

Initialize spatial metadata for a twin. Metadata always starts in Static
mode; use `updateTwinLocationMode` + `updateTwinDynamicLocationStreamName`
to switch a twin over to the Dynamic (`twin_transform`) path.

```typescript
connections.core.reducers.createTurbotwinMetadata({
  twinId: 'building-a',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 100.0,
  yaw: 0.0,
  pitch: 0.0,
  roll: 0.0
});
```

### updateTwinStaticLocation

Update a twin's geographic coordinates (static mode).

```typescript
connections.core.reducers.updateTwinStaticLocation({
  twinId: 'building-a',
  latitude: 47.6062,
  longitude: -122.3321,
  elevation: 120.0
});
```

### updateTwinStaticOrientation

Update a twin's orientation angles.

```typescript
connections.core.reducers.updateTwinStaticOrientation({
  twinId: 'sensor-1',
  yaw: 90.0,    // 0° = North, 90° = East
  pitch: -30.0, // positive = up
  roll: 0.0
});
```

### updateTwinLocationMode

Switch between Static and Dynamic location modes. Tagged-union encoding —
`{ tag: 'Static' }` / `{ tag: 'Dynamic' }` — per the SpacetimeDB 2.x SDK
convention.

```typescript
// Enable dynamic (telemetry-driven) location
connections.core.reducers.updateTwinLocationMode({
  twinId: 'vehicle-001',
  newMode: { tag: 'Dynamic' }
});

// Switch back to fixed position
connections.core.reducers.updateTwinLocationMode({
  twinId: 'asset-123',
  newMode: { tag: 'Static' }
});
```

### updateTwinDynamicLocationStreamName

Bind a twin's dynamic location to a telemetry `twin_transform` stream.
Call this after switching a twin to Dynamic mode; the stream name is
what the telemetry module writes transforms against.

```typescript
connections.core.reducers.updateTwinDynamicLocationStreamName({
  twinId: 'vehicle-001',
  streamName: 'vehicle_001_transform'
});
```

### deleteTurbotwinMetadata

Remove spatial metadata from a twin.

```typescript
connections.core.reducers.deleteTurbotwinMetadata({ twinId: 'sensor-1' });
```

Note: `deleteTwin` removes metadata automatically.

## Telemetry Module Reducers

### sendTransformByStreamName

Send real-time location + orientation data for a dynamic twin, addressed
by stream name. Use the paired `sendTransformByStreamId` variant when you
already hold the numeric `stream_id`.

```typescript
connections.telemetry.reducers.sendTransformByStreamName({
  streamName: 'vehicle_001_transform',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: null  // omit → server timestamp; or pass a Timestamp for backfill
});
```

### sendTransformByStreamId

Same payload as above, keyed on the numeric stream id.

```typescript
connections.telemetry.reducers.sendTransformByStreamId({
  streamId: 12345n,
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: null
});
```

## Reading Location Data

### Static Twins

```typescript
const metadata = connections.core.db.turbotwin_metadata
  .find(m => m.twinId === 'building-a');

if (metadata?.locationMode === 'Static') {
  console.log(`Location: ${metadata.geoLocationLatitude}, ${metadata.geoLocationLongitude}`);
}
```

### Dynamic Twins

```typescript
const metadata = connections.core.db.turbotwin_metadata
  .find(m => m.twinId === 'vehicle-001');

if (metadata?.locationMode === 'Dynamic') {
  const transforms = connections.telemetry.db.twin_transform
    .filter(t => t.streamName === metadata.streamName);

  // Latest position
  const latest = transforms[transforms.length - 1];
  console.log(`Position: ${latest.latitude}, ${latest.longitude}`);
}
```

### Every Placed Twin (`twin_position`)

The core module also keeps `twin_position`: one row per twin whose metadata has a latitude and longitude, maintained by the server after every metadata write. Its columns are plain numbers rather than optional ones, so unlike the metadata columns they can be compared in SQL, and latitude and longitude are indexed. Use it for area queries:

```sql
SELECT * FROM twin_position
WHERE latitude >= 59.30 AND latitude <= 59.35
  AND longitude >= 18.00 AND longitude <= 18.10
```

| Column | Type | Notes |
|--------|------|-------|
| `twin_id` | string | Primary key |
| `latitude`, `longitude` | f64 | WGS84 degrees, indexed |
| `elevation` | f64 | Metres; `0` when the metadata has none |
| `yaw`, `pitch`, `roll` | f32 | Degrees; `0` when the metadata has none |

There is no reducer for this table: it follows `turbotwin_metadata`, so write locations through the reducers above. A `Dynamic` twin has a row too, holding its seed position, where it renders until its stream reports; read its live position from `twin_transform`.

## See Also

- [TurboTwin Extension](../dtdl/turbotwin-extension.md) — spatial metadata in the DTDL graph format
- [Dual-Module Architecture](../architecture.md) — static vs dynamic data locations

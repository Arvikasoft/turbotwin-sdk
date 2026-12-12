# Metadata Reducers

Place a twin by setting its position and orientation in Core. For a moving twin, link a transform stream and send each new position to Telemetry.

## Location Modes

| Mode | Data Location | Use Case |
|------|---------------|----------|
| **Static** | `turbotwin_metadata` table (Core Module) | Buildings, rooms, fixed equipment |
| **Dynamic** | `twin_transform` table (Telemetry Module) | Vehicles, drones, moving assets |

## Core Module Reducers

### createTurbotwinMetadata

A new record starts in Static mode. Use WGS84 latitude and longitude in degrees and elevation in metres. For a moving twin, first set its starting position here. Then switch its mode and bind a stream.

```typescript
await connections.core.reducers.createTurbotwinMetadata({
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
await connections.core.reducers.updateTwinStaticLocation({
  twinId: 'building-a',
  latitude: 47.6062,
  longitude: -122.3321,
  elevation: 120.0
});
```

### updateTwinStaticOrientation

Update a twin's orientation angles.

```typescript
await connections.core.reducers.updateTwinStaticOrientation({
  twinId: 'sensor-1',
  yaw: 90.0,    // 0° = North, 90° = East
  pitch: -30.0, // positive = up
  roll: 0.0
});
```

### updateTwinLocationMode

Use a tagged value to switch the source of a twin’s position.

```typescript
// Enable dynamic (telemetry-driven) location
await connections.core.reducers.updateTwinLocationMode({
  twinId: 'vehicle-001',
  newMode: { tag: 'Dynamic' }
});

// Switch back to fixed position
await connections.core.reducers.updateTwinLocationMode({
  twinId: 'asset-123',
  newMode: { tag: 'Static' }
});
```

### updateTwinDynamicLocationStreamName

Use the exact stream name that receives the vehicle’s transforms.

```typescript
await connections.core.reducers.updateTwinDynamicLocationStreamName({
  twinId: 'vehicle-001',
  streamName: 'vehicle_001_transform'
});
```

### deleteTurbotwinMetadata

Remove spatial metadata from a twin.

```typescript
await connections.core.reducers.deleteTurbotwinMetadata({ twinId: 'sensor-1' });
```

Deleting the twin also removes its metadata.

## Telemetry Module Reducers

### sendTransformByStreamName

Send position and orientation together. Use `undefined` for the server timestamp or pass a `Timestamp` to preserve the original event time.

```typescript
await connections.telemetry.reducers.sendTransformByStreamName({
  streamName: 'vehicle_001_transform',
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: undefined
});
```

### sendTransformByStreamId

Same payload as above, keyed on the numeric stream id.

```typescript
await connections.telemetry.reducers.sendTransformByStreamId({
  streamId: 12345n,
  latitude: 47.6205,
  longitude: -122.349,
  elevation: 50.0,
  yaw: 135.0,
  pitch: 2.0,
  roll: -1.0,
  description: '',
  eventTime: undefined
});
```

## Reading Location Data

Subscribe to the Core metadata table and, for moving twins, the Telemetry transform table. The examples below read the current local snapshot.

### Static Twins

```typescript
const metadata = connections.core.db.turbotwinMetadata.twinId.find('building-a');

if (metadata?.locationMode.tag === 'Static') {
  console.log(`Location: ${metadata.geoLocationLatitude}, ${metadata.geoLocationLongitude}`);
}
```

### Dynamic Twins

```typescript
const metadata = connections.core.db.turbotwinMetadata.twinId.find('vehicle-001');

if (metadata?.locationMode.tag === 'Dynamic') {
  const current = [...connections.telemetry.db.twinTransform.iter()]
    .find(row => row.streamName === metadata.streamName);
  if (current) console.log(current.latitude, current.longitude);
}
```

### Every Placed Twin (`twin_position`)

To find twins in an area, query `twin_position`. Core maintains one row for each twin whose metadata includes both coordinates. Latitude and longitude are indexed, non-null numbers you can compare directly in SQL.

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

Write changes through the metadata reducers. For a Dynamic twin, `twin_position` holds the starting position the viewer shows until the first stream update. Read the current position from `twin_transform`.

## See Also

- [TurboTwin Extension](../dtdl/turbotwin-extension.md) — spatial metadata in the DTDL graph format
- [Architecture](../architecture.md) — static vs dynamic data locations

# System Reducers

Use Core to configure a project, track model versions and validate the graph. For a reset, first check which database you intend to clear. Core and Telemetry both have a reducer named `clearAllData`.

## Configuration

### setSystemConfig

Use a string key and value. Calling the reducer again with the same key replaces its value.

```typescript
await connections.core.reducers.setSystemConfig({
  configKey: 'deploymentRegion',
  configValue: 'us-west-2'
});
```

### Reserved keys

Open **Project Config → System Configuration** in the web client to see which keys affect client behavior.

| Key | Meaning |
|-----|---------|
| `display_name_property` | Name of the string twin property clients show as a twin's display name. Resolution order: this property, then `displayName`, then `name`, then the twin id. Set it when a project's data uses a different property (for example `name`) as the human-readable label. Unset means the default `displayName`/`name` fallback chain applies. |

Reserved keys are set and deleted with the same `setSystemConfig` / `deleteSystemConfig`
reducers as any other key.

### deleteSystemConfig

Remove a configuration entry:

```typescript
await connections.core.reducers.deleteSystemConfig({ configKey: 'oldFeatureFlag' });
```

## Model Versioning

### createModelVersion

Create a version record for a DTDL model:

```typescript
await connections.core.reducers.createModelVersion({
  dtmi: 'dtmi:com:example:Room;1',
  version: '1.0.0',
  status: { tag: 'Active' }  // Active, Deprecated or Draft
});
```

### updateModelVersionStatus

Update the status of a model version:

```typescript
await connections.core.reducers.updateModelVersionStatus({
  versionId: 123n,
  newStatus: { tag: 'Deprecated' }
});
```

### deleteModelVersion

Delete a version tracking record (does not affect the model itself):

```typescript
await connections.core.reducers.deleteModelVersion({ versionId: 123n });
```

## Data Management

!!! warning "A reset deletes data"
    Verify the database name, save an export and pause writers before clearing data. Each reset requires its own exact confirmation token. The validation call is read-only.

### clearAllTwinData

Delete all twin instances, relationships, properties, and metadata while **preserving models**:

```typescript
await connections.core.reducers.clearAllTwinData({
  confirmationToken: 'CONFIRM_DELETE_ALL_TWINS'
});
```

### clearAllData (telemetry)

Delete all telemetry data while preserving twins, properties, relationships,
and models. This reducer lives on the **telemetry** module — call it via
the telemetry connection:

```typescript
await connections.telemetry.reducers.clearAllData({
  confirmationToken: 'DELETE_ALL_TELEMETRY_DATA'
});
```

Use this when resetting telemetry for a new simulation run without losing twin structure.

### clearAllData (core)

Clear models, twins, relationships and configuration from the Core database.

```typescript
await connections.core.reducers.clearAllData({
  confirmationToken: 'DELETE_EVERYTHING'
});
```

### validateDataIntegrity

Check for orphaned records, broken references, and data integrity issues:

```typescript
try {
  await connections.core.reducers.validateDataIntegrity({});
} catch (err) {
  console.error(err); // Data integrity validation found N errors
}
```

A clean graph returns normally. If the check fails with `Data integrity validation found N errors`, inspect the server logs for each issue. Run this before an export or after a bulk change.

## Common Workflows

### Data Migration

1. Validate and [export the original graph](graph.md#export). Save the export outside the database.
2. Test the import in an empty project with `FailOnConflict`. Confirm the model, twin and relationship counts.
3. If you need to replace twin data in the destination, confirm the destination first. Use `clearAllTwinData` only if you intend to retain its models and remove its twins.
4. [Import the graph](graph.md#import) and run `validateDataIntegrity` again. Clearing and importing are separate transactions. A failed import cannot undo the reset.

### Telemetry Reset (Simulator)

```typescript
// Clear old telemetry without affecting twins — telemetry module
await connections.telemetry.reducers.clearAllData({
  confirmationToken: 'DELETE_ALL_TELEMETRY_DATA'
});

// Check stream names and links before restarting the simulator.
```

# System Reducers

System reducers handle administrative operations: model versioning, configuration management, and data management. All system reducers run in the **Core Module**.

## Configuration

### setSystemConfig

Set or update a system configuration value:

```typescript
connections.core.reducers.setSystemConfig({
  configKey: 'deploymentRegion',
  configValue: 'us-west-2'
});
```

All values are stored as strings. Any key name is accepted.

### Reserved keys

Some keys have platform-defined meaning and are read by the clients. The webclient's
Project Config page (System Configuration tab) lists them separately from the free-form
entries, with inline documentation.

| Key | Meaning |
|-----|---------|
| `display_name_property` | Name of the string twin property clients show as a twin's display name. Resolution order: this property, then `displayName`, then `name`, then the twin id. Set it when a project's data uses a different property (for example `name`) as the human-readable label. Unset means the default `displayName`/`name` fallback chain applies. |

Reserved keys are set and deleted with the same `setSystemConfig` / `deleteSystemConfig`
reducers as any other key.

### deleteSystemConfig

Remove a configuration entry:

```typescript
connections.core.reducers.deleteSystemConfig({ configKey: 'oldFeatureFlag' });
```

## Model Versioning

### createModelVersion

Create a version record for a DTDL model:

```typescript
connections.core.reducers.createModelVersion({
  dtmi: 'dtmi:com:example:Room;1',
  version: '1.0.0',
  status: 'active'  // "active", "deprecated", or "draft"
});
```

### updateModelVersionStatus

Update the status of a model version:

```typescript
connections.core.reducers.updateModelVersionStatus({
  versionId: 123n,
  newStatus: 'deprecated'
});
```

### deleteModelVersion

Delete a version tracking record (does not affect the model itself):

```typescript
connections.core.reducers.deleteModelVersion({ versionId: 123n });
```

## Data Management

These are destructive operations that require exact confirmation tokens.

### clearAllTwinData

Delete all twin instances, relationships, properties, and metadata while **preserving models**:

```typescript
connections.core.reducers.clearAllTwinData({
  confirmationToken: 'CONFIRM_DELETE_ALL_TWINS'
});
```

### clearAllData (telemetry)

Delete all telemetry data while preserving twins, properties, relationships,
and models. This reducer lives on the **telemetry** module — call it via
the telemetry connection:

```typescript
connections.telemetry.reducers.clearAllData({
  confirmationToken: 'DELETE_ALL_TELEMETRY_DATA'
});
```

Use this when resetting telemetry for a new simulation run without losing twin structure.

### clearAllData (core)

Delete everything on the **core** module — models, twins, relationships, config.
Complete core-database reset:

```typescript
connections.core.reducers.clearAllData({
  confirmationToken: 'DELETE_EVERYTHING'
});
```

Note that both modules expose a `clearAllData` reducer; the module you
call it on determines the blast radius.

### validateDataIntegrity

Check for orphaned records, broken references, and data integrity issues:

```typescript
try {
  await connections.core.reducers.validateDataIntegrity({});
} catch (err) {
  console.error(err); // Data integrity validation found N errors
}
```

It changes no data. Each problem it finds is logged server-side. If it finds any, the call fails with `Data integrity validation found N errors`; a clean graph returns normally. Run this before exports or after bulk operations.

## Common Workflows

### Data Migration

```typescript
// 1. Validate current state (rejects, and so stops here, if it finds errors)
await connections.core.reducers.validateDataIntegrity({});

// 2. Clear twin data (preserves models)
connections.core.reducers.clearAllTwinData({ confirmationToken: 'CONFIRM_DELETE_ALL_TWINS' });

// 3. Import new data
connections.core.reducers.importDtdlGraphFromJson({
  graphJson,
  conflictMode: { tag: 'FailOnConflict' },
  configMode: { tag: 'ReplaceAll' }
});

// 4. Validate result
await connections.core.reducers.validateDataIntegrity({});
```

### Telemetry Reset (Simulator)

```typescript
// Clear old telemetry without affecting twins — telemetry module
connections.telemetry.reducers.clearAllData({
  confirmationToken: 'DELETE_ALL_TELEMETRY_DATA'
});

// Simulator can immediately start sending fresh data
```

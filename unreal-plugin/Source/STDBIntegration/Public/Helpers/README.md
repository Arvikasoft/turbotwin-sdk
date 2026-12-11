# Helpers

Blueprint function libraries for read-only queries against the local
SpacetimeDB cache: `DtdlHelperFunctionLibrary` (model inheritance chains),
`ComponentHelperFunctionLibrary` (component instances/schemas), and
`TelemetryHelperFunctionLibrary` (telemetry across the 20+ per-type tables).

Two conventions that aren't visible from the signatures:

- **`OptionalConnectionName` (last param, defaults to `""`)** — when empty, the
  call resolves against the current active connection from
  `STDBBackendSubsystem::GetCurrentConnectionName()`. Pass it explicitly only in
  multi-connection scenarios.
- **Dotted path syntax** — component accessors take `"component.property"` /
  `"component.telemetry"` strings (e.g.
  `GetComponentPropertyValueDouble(twinId, "frontLeftWheel.tirePressure")`).

DTDL inheritance queries (`IsModelCompatibleWith`, `GetAllPropertiesForModel`,
…) are O(1) via the materialized `dtdl_inheritance_chain` table; content getters
take `bIncludeAncestors` (default `true`) to fold in inherited members.

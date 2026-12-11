# STDBIntegration — Private

## Why `CoreConnectionCreator` / `TelemetryConnectionCreator` exist

The Core and Telemetry module bindings declare delegates with **identical
names**, which collide when both headers land in the same translation unit.
Each `*ConnectionCreator` isolates one binding to its own `.cpp` so the two
headers are never co-included. Don't fold them back into a shared file.

# @turbotwin/sdk

The TypeScript client library for TurboTwin. It bundles the generated bindings
for each TurboTwin module plus the connection, query and temporal helpers that
build on the Spacetime database.

[Install the SDK](https://www.turbotwin.cloud/docs/typescript/packages/) and
[run your first query](https://www.turbotwin.cloud/docs/typescript/getting-started/).
To connect, you need an invitation to a TurboTwin project and its instance URL.

## Spacetime dependency

The `spacetimedb` runtime comes from `@turbotwin/spacetimedb`, TurboTwin's
redistribution of the Spacetime TypeScript client. That keeps this client on
the same Spacetime line as the TurboTwin server modules.

## Generated bindings

The per-module bindings (core, telemetry, memory, multiplayer, org, simulator,
connector, launcher and asset) are generated from the server modules. Do not
edit them: each SDK release carries bindings regenerated from the modules it
targets.

## Entry points

| Import | Contents |
|--------|----------|
| `@turbotwin/sdk` | `ConnectionManager`, generated bindings, query/temporal helpers. Safe in a browser bundle. |
| `@turbotwin/sdk/service` | **Optional, Node-only.** The platform's *container* contract: `ServiceRuntime` (heartbeat + log shipping), `SERVICE_CONFIG_JSON` parsing, `HealthServer`, log capture. |
| `@turbotwin/sdk/icons` | The TurboTwin icon vocabulary as data: one Material icon (24x24 path) per concept. See [Icons](#icons). |
| `@turbotwin/sdk/viewer-protocol` | Types-only: the viewer-embed postMessage contract (`InboundMessage`/`OutboundMessage` + `VIEWER_PROTOCOL_VERSION`), the same wire format the TurboTwin 3D viewer speaks. |

Import `@turbotwin/sdk/service` only when the platform is **deploying your
container** (a simulator, connector, or worker). Nothing in it is reachable from
the main entry, so a user-facing client neither bundles it nor is affected by it.
An AI agent should use `@turbotwin/agent-sdk`, which is this same runtime plus a
LangGraph brain. The TurboTwin documentation has a guide to service containers.

**Subscriptions:** `ConnectionManager` derives one `SELECT * FROM <table>` per table
from the generated bindings and **never** emits `SELECT * FROM *` — a blanket
subscribe crash-loops any client whose pinned bindings have drifted from the live
module. An absent/empty table list means *subscribe to nothing*, which is correct
for a module you only call reducers on.

## Icons

`@turbotwin/sdk/icons` is the icon vocabulary every TurboTwin client shows: one
icon per twin content kind, view, common action and status, so the chain link
means "relationship" in the browser, the portal and Unreal alike. It is pure
data, no React:

- `Icons`: `Icons.<group>.<concept>` (groups `content`, `view`, `action`,
  `status`) is `{ name, material, path }`, `path` being filled SVG path
  data in a 24x24 viewBox and `material` the Material icon name (`null` for
  a custom glyph).
- `iconSvg(spec, { size, fill })`: the icon as standalone SVG markup (fill
  `currentColor` unless given), for an `<img>`, a file or an Unreal asset.
- `ICON_VOCABULARY` and `MATERIAL_PATHS`: the raw tables.

A React app without MUI renders the path directly:

```tsx
import { Icons, type IconSpec } from '@turbotwin/sdk/icons';
const Icon = ({ spec, size = 20 }: { spec: IconSpec; size?: number }) => (
  <svg width={size} height={size} viewBox="0 0 24 24" fill="currentColor" aria-hidden><path d={spec.path} /></svg>
);
<Icon spec={Icons.action.delete} />;
```

Read the header comment of `src/icons/vocabulary.ts` before picking an icon:
it holds the reserved meanings (the globe is public visibility only, the cube
is the 3D viewer only) and the action rules (`delete` destroys, `remove`
only drops an item). A missing concept is added there upstream, never defined
by the client.

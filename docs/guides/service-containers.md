# Service containers

Use a container to run a connector, simulator, worker or agent on TurboTwin.
[Register a service and deploy its image](services.md) first. At startup,
TurboTwin supplies the credentials and connection details. Your process
reports its health and logs back to TurboTwin.

## Choose a package

Use `@turbotwin/sdk` and its Node-only `@turbotwin/sdk/service` entry
point for a worker or connector. For AI agents, use
[`@turbotwin/agent-sdk`](../typescript/agent-sdk.md). Browser apps only
need the main SDK.

| | `@turbotwin/sdk` | `@turbotwin/sdk/service` | `@turbotwin/agent-sdk` |
|---|---|---|---|
| Connect, reconnect, **scoped subscriptions** | ✅ | — | ✅ |
| Config from `SERVICE_CONFIG_JSON` | — | ✅ | ✅ |
| Heartbeat, log reporting, health server | — | ✅ | ✅ |
| LangGraph agent loop, tools, TTS | — | — | ✅ |
| Heavy deps (LangChain, OpenAI, MCP) | none | none | **required** |

## The contract

Check each step when testing a new image. A container can start
successfully yet still fail to report logs or recover a dropped connection.

| # | Requirement | Why it matters |
|---|-------------|----------------|
| 1 | Read config from `SERVICE_CONFIG_JSON` | The platform injects token, WS URI, and module→database map at deploy time |
| 2 | Bind the health port **before** anything slow | A slow boot can fail the first health probe |
| 3 | Subscribe **narrowly** — never `SELECT * FROM *` | Unrelated schema changes can break your client |
| 4 | Send `service_heartbeat` on an interval | Without it the platform has no liveness signal |
| 5 | Ship logs via `report_service_logs` | Otherwise the only logs are console logs, and you'll need platform access to read them |
| 6 | Handle SIGTERM and disconnect cleanly | Redeploys are frequent |

## 1. Configuration

The platform injects `SERVICE_CONFIG_JSON` into the container environment at
deploy time: the provisioned service token, the WebSocket URI, and the map of
module names to database names built from the service's `target_modules`.

```json
{
  "version": 2,
  "org": "my-org",
  "service": { "id": 42, "name": "my-service", "token": "eyJ..." },
  "connection": {
    "uri": "wss://your-instance.turbotwin.cloud",
    "projects": ["my-project"]
  }
}
```

The service ID enables heartbeat and log reporting. Without it, both
loops stay off.

Read the token from `SERVICE_CONFIG_JSON` on every startup. Tokens last
90 days. About a week before expiry, the platform renews the token and
redeploys running containers. If your deployment was stopped, choose
**Redeploy** to pick up the new token. **Start** and **Restart** reuse
the old one.

A normal renewal preserves identity. **Rotate Token** changes it, as
does a renewal that couldn't retain the old identity. For persistent
state keyed by service name, see [rebinding a bot](players-and-identities.md#rebind-a-bot-after-a-new-identity)
and [token renewal](../authentication.md#token-lifetimes-and-renewal).

`resolveServiceConfig` derives names such as `{org}-{project}-core`
from `org` and `projects[0]`. It names every module, also those the
project does not have: a new project has only Core, and a name for a
database that does not exist makes `connect()` fail and retry. Set
`stdbTelemetryModule: ''` unless the project has Telemetry (read
`deployedOptionalModules` on the `{org}-org` connection), and empty the
other modules your worker does not use, as the example in step 3 does.
Override individual databases in `connection.modules` if necessary.

## 2. Subscribe only to the tables you read

A connection that only calls reducers needs no subscriptions. For
example, you can call `service_heartbeat` and `report_service_logs`
on `{org}-org` without reading a single table.

Avoid `SELECT * FROM *`. A broad subscription can expose your client
to schema changes in tables it never uses.

- **Unknown table.** The SDK skips the row and logs a warning. A busy table can fill your log buffer with warnings, hiding useful messages.
- **Changed row layout.** A new column can break binary decoding in older generated bindings. Repeated `RangeError: Tried to read N bytes...` errors can look like a network failure. Check the deployed schema and your bindings.

For an external module, pass its generated `DbConnectionClass` and
`tables`, then list the server-side names you need in `tableNames`.
These are two alternative registrations.

```typescript
// Reads tables: subscribe to exactly those.
connectionManager.registerExternalModule({
  name: 'acme',
  DbConnectionClass,
  moduleName: 'my-org-my-project-srv-console',
  tables,
  tableNames: ['agent_users', 'agent_assignments'],
});

// Reducer-only (logs + heartbeat): no tables or subscriptions.
connectionManager.registerExternalModule({
  name: 'acmeLite',
  DbConnectionClass,
  moduleName: 'my-org-my-project-srv-console',
});
```

For built-in modules, set the corresponding `SdkConfig` field explicitly.
Use an empty array for a connection that only calls reducers.

```typescript
const cm = new ConnectionManager({
  ...resolveServiceConfig(loadServiceConfig()).sdkConfig,
  stdbTelemetryModule: '', // only when the project has Telemetry deployed
  stdbOrgTables: [], // reducer-only: skip all table subscriptions
});
```

Use `stdbCoreTables` for Core. Omitting these settings selects the SDK's
default tables. For an external module, omitting `tableNames` derives the
list from the supplied `tables`. Omitting both subscribes to nothing.
`registerExternalModule` reserves built-in names such as `core` and `org`.

!!! warning "Using the underlying Spacetime client?"
    Skip `subscriptionBuilder()` for reducer-only connections.
    Calling `subscribe([])` throws “Subscriptions must have at least one query.”

Subscriptions deliver complete rows. Large inline blobs can make the
initial snapshot time out. Prefer a metadata view and fetch blobs on demand.

## 3. Heartbeat, logs and health

`ServiceRuntime` calls the organization module's reducers under the
service's provisioned identity. This Node example connects just to
that module. Add the modules and tables your worker actually reads.

```typescript
import { ConnectionManager } from '@turbotwin/sdk';
import {
  loadServiceConfig, resolveServiceConfig, ServiceRuntime, HealthServer,
} from '@turbotwin/sdk/service';

const cfg = resolveServiceConfig(loadServiceConfig());
const cm = new ConnectionManager({
  ...cfg.sdkConfig,
  stdbCoreModule: '',
  stdbTelemetryModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
  stdbOrgTables: [],
});

let connections: Awaited<ReturnType<typeof cm.connect>> | undefined;
const getHealth = () => ({ status: cm.hasFatalError() ? 'unhealthy' : 'healthy' });
const runtime = new ServiceRuntime({
  serviceId: cfg.serviceId,
  getReducers: () => connections?.org?.reducers,
  reconnect: () => cm.isModuleConnected('org') && cm.manualReconnect('org'),
  getHealth,
});

runtime.captureLogs();
new HealthServer(getHealth).start(cfg.healthPort);
connections = await cm.connect();
runtime.start();

process.on('SIGTERM', async () => {
  await runtime.stop();
  cm.disconnect();
  process.exit(0);
});
```

By default, the runtime sends a heartbeat every 60 seconds and ships
new log lines every second. After two missed heartbeat replies it calls
`reconnect` to replace a socket that still appears open.

### Signal a failed health check

`/health` returns **503** for `status: 'unhealthy'` or `healthy: false`.
Other responses, including `'starting'`, return **200**. For a custom
rule, use `new HealthServer(getStatus, routes, { statusCode })`.

The example above reports a fatal disconnect through the health check.
To log which module failed, register a listener before connecting.

```ts
cm.onDisconnect(({ moduleName, error, fatal }) => {
  if (fatal) console.error(`${moduleName} will not reconnect: ${error}`);
});
```

On `fatal: true`, the manager stops retrying. Check for outdated
bindings and deploy an image built against the current schema.
`cm.getStatus()[module]` also exposes `fatalError` and `connectionError`.

!!! danger "Prevent a loop of failed log reports"
    Await reducer calls. An unhandled rejection can add another error
    to the very log buffer that failed to send. `ServiceRuntime` drops
    failed batches, disables reporting after repeated failures or a
    single authorization failure, and stops capturing logs when reporting
    stops. Keep these safeguards in any custom implementation.

## 4. Recover from dropped connections

A WebSocket can close with `code=1006` during normal operation.
Reconnect with capped exponential backoff and restore subscriptions.
Keep expensive initialization separate from reconnects so a burst of
retries doesn't overload the module. Heartbeats alone can't restore a
dropped connection.

## 5. Image requirements

- Non-root user.
- `HEALTHCHECK` against your health port.
- Health server binds **before** any slow initialization.
- A `.dockerignore` — the build uploads the context, and a stray `node_modules/`
  is hundreds of megabytes.
- Push a **moving tag** (`:main`) plus an immutable `:{sha}`. Pointing the
  registered image at the moving tag lets the platform's image-freshness poll
  redeploy you automatically on every push.

## Checklist

Check these behaviors before deploying.

- [ ] Config read from `SERVICE_CONFIG_JSON`; no hardcoded database names
- [ ] **No `SELECT * FROM *` anywhere** — subscriptions list explicit tables, or none
- [ ] Reducer-only connections subscribe to **nothing**
- [ ] Every reducer call is `await`ed
- [ ] Log reporting backs off and disables itself on repeated failure
- [ ] `service_heartbeat` on an interval
- [ ] Reconnect with backoff; re-subscribe after reconnect
- [ ] SIGTERM → graceful disconnect
- [ ] Health port bound before slow init

## Related

- [Register and run a service](services.md)
- [Agent SDK](../typescript/agent-sdk.md) for a LangChain agent loop with `AgentRunner`

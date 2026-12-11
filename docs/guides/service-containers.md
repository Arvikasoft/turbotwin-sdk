# Service Containers

A **service container** is your own long-running process — a simulator, a
connector, a worker, an agent — that the TurboTwin platform deploys, supervises,
and injects credentials into. It lives in **your** repo and your container
registry; the platform runs it, hands it a service token, and gives it a place to
report health and logs.

This guide is the **runtime contract**: what your container must do once it
starts. It is written for people building a service from scratch in another
repo — the failure modes below are all real, and every one of them has taken a
production service down.

!!! tip "You do not have to implement any of this"
    | | `@turbotwin/sdk` | `@turbotwin/sdk/service` | `@turbotwin/agent-sdk` |
    |---|---|---|---|
    | Connect, reconnect, **scoped subscriptions** | ✅ | — | ✅ |
    | Config from `SERVICE_CONFIG_JSON` | — | ✅ | ✅ |
    | Heartbeat, log reporting, health server | — | ✅ | ✅ |
    | LangGraph agent loop, tools, TTS | — | — | ✅ |
    | Heavy deps (LangChain, OpenAI, MCP) | none | none | **required** |

    Build a **service container** (simulator, connector, worker) with
    `@turbotwin/sdk` + `@turbotwin/sdk/service`. Build an **AI agent** with
    `turbotwin-agent-sdk`, which is the same runtime plus a LangChain brain.
    You should never need to hand-roll a connect loop — the failure modes in this
    guide were all found by doing exactly that.

!!! info "Building a browser / user-facing client? Ignore this page."
    `@turbotwin/sdk/service` is a **separate, optional, Node-only** entry point.
    Nothing in it is reachable from the main `@turbotwin/sdk` import, so a
    webclient or browser app is completely unaffected by it — it doesn't ship in
    your bundle and its stdout capture never engages. Import it only if the
    platform is *deploying your container*.

## The contract

Your container must do six things. Missing any of them mostly *looks* like it
works, which is why they're listed explicitly.

| # | Requirement | Why it matters |
|---|-------------|----------------|
| 1 | Read config from `SERVICE_CONFIG_JSON` | The platform injects token, WS URI, and module→database map at deploy time |
| 2 | Bind the health port **before** anything slow | The orchestrator probes it; a slow boot reads as a dead container |
| 3 | Subscribe **narrowly** — never `SELECT * FROM *` | See below. This is the one that keeps killing services |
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
  "service": { "name": "my-service", "token": "eyJ..." },
  "connection": {
    "uri": "wss://your-instance.turbotwin.cloud",
    "projects": ["my-project"]
  }
}
```

The token lives 90 days. The platform renews it about a week before it expires
and **redeploys your running container** with the new one, so read the token from
`SERVICE_CONFIG_JSON` at startup and do not copy it anywhere else. A stopped
deployment is not redeployed: when you start it again after a renewal, use
**Redeploy**, not **Start** or **Restart**, which keep the token it was deployed
with. A renewal keeps the service's identity, but **Rotate Token** gives it a new
one (and so does a renewal the platform could not complete for the same
identity): key any state you keep on the service name, not on the identity. See [Token lifetimes and renewal](../authentication.md#token-lifetimes-and-renewal).

Module database names follow `{org}-{project}-core` and friends, so they can be
derived from `org` + `projects[0]` — override individually via
`connection.modules` if your service targets something unusual. Don't hardcode
database names; they differ per TurboTwin instance and per org.

## 2. Subscribe narrowly — the `SELECT * FROM *` footgun

**This is the most important section in this guide.**

Your client is built against **pinned, generated bindings**. The live modules
keep evolving. A blanket subscription asks the server to stream you every row of
every table, including tables and columns your bindings have never heard of.
Two distinct failures follow, and they compound:

- **Unknown table** → the SDK can't decode the row, logs a warning, and skips it.
  Survivable, but a high-churn platform table (a scheduler, a sweep queue) emits
  these *continuously*.
- **Known table that gained a column** → the BSATN row no longer matches the
  pinned layout, the decode misaligns, and the client dies with
  `RangeError: Tried to read N bytes...`. **This is fatal, not a warning**, and
  it produces a crash-loop that looks like a network problem.

The warning path is the nastier one in practice, because it is *silent until it
isn't*. A real incident: a service subscribed to its org module with no query
list, so it got every org table — including the platform's high-churn scheduler
tables. Each undecodable row emitted a `console.warn`; those warnings fed the
service's own log ring buffer; the buffer stayed permanently saturated with
noise. Real log lines stopped reaching the platform **for 47 hours**, and the
condition was invisible precisely because the logs that would have shown it were
the ones being crowded out.

### The rule

**Subscribe to exactly the tables you read. If you only call reducers, subscribe
to nothing.**

Reducer calls do **not** require a subscription. A service that connects to
`{org}-org` purely to call `report_service_logs` and `service_heartbeat` needs
**zero** subscriptions on that connection. That is the common case, and it is the
safest possible configuration: a table you don't subscribe to cannot break you.

With `ConnectionManager`, pass the tables you actually need — or omit them
entirely for a reducer-only module:

```typescript
// Reads tables: subscribe to exactly those.
connectionManager.registerExternalModule({
  name: 'acme',
  DbConnectionClass,
  moduleName: 'my-org-my-project-srv-console',
  tables: { agent_users: {}, agent_assignments: {} }, // → SELECT * FROM agent_users, ...
});

// Reducer-only (logs + heartbeat): no tables, no subscription. Cannot drift.
connectionManager.registerExternalModule({
  name: 'acmeLite',
  DbConnectionClass,
  moduleName: 'my-org-my-project-srv-console',
});
```

The builtin `org` connection takes the same treatment through `SdkConfig`. A
service container talks to `{org}-org` only to call `service_heartbeat` and
`report_service_logs`, so subscribe it to nothing — otherwise the *first* column
appended to any org table is a fatal decode error in your container, for a table
you never read:

```typescript
const cm = new ConnectionManager({
  ...resolveServiceConfig(cfg).sdkConfig,
  stdbOrgTables: [], // reducer-only: subscribe to nothing. Cannot drift.
});
```

`stdbCoreTables` narrows the core module the same way. Do **not** reach for
`registerExternalModule` to work around a builtin module's subscription — it
rejects the builtin names (`org`, `core`, …) by design.

`ConnectionManager` never issues `SELECT * FROM *`. An absent or empty table list
means *subscribe to nothing*, not *subscribe to everything*.

!!! warning "If you hand-roll the connection"
    The underlying `spacetimedb` SDK **throws** on `subscribe([])`
    (*"Subscriptions must have at least one query"*). "Subscribe to nothing"
    means **skip the `subscriptionBuilder()` call entirely** — not pass it an
    empty array. Getting this wrong throws inside your `onConnect` handler,
    which is a confusing place to debug.

### Also: don't subscribe to fat tables

Subscriptions deliver **whole rows**. A table with large inline blobs makes the
initial snapshot enormous, so the subscription applies slowly or times out
repeatedly. Subscribe to a metadata view, or fetch the blob on demand.

## 3. Heartbeat, logs and health — `ServiceRuntime`

Heartbeat and log shipping are reducers on the **org** module, gated on identity:
they must be called from the service's own provisioned identity, using the token
the platform injected. `ServiceRuntime` runs both loops for you, with the
hardening described below:

```typescript
import { ConnectionManager } from '@turbotwin/sdk';
import {
  loadServiceConfig, resolveServiceConfig, ServiceRuntime, HealthServer,
} from '@turbotwin/sdk/service';

const cfg = resolveServiceConfig(loadServiceConfig());   // file or SERVICE_CONFIG_JSON

let connections: any;
const runtime = new ServiceRuntime({
  serviceId: cfg.serviceId,
  getReducers: () => connections?.org?.reducers,          // resolved lazily
  // 2 heartbeats without a reply on a socket the manager thinks is up
  reconnect: () => cm.isModuleConnected('org') && cm.manualReconnect('org'),
  getHealth: () => ({ status: 'healthy', sim: { tick } }),
});

runtime.captureLogs();                                    // FIRST — catches startup failures
new HealthServer(() => ({ status: 'ok' })).start(cfg.healthPort);  // before anything slow

const cm = new ConnectionManager(cfg.sdkConfig);
cm.registerExternalModule({ name: 'myModule', DbConnectionClass, tables });  // scoped
connections = await cm.connect();

runtime.start();                                          // heartbeat + log shipping
process.on('SIGTERM', async () => { await runtime.stop(); cm.disconnect(); process.exit(0); });
```

That's the whole contract. Heartbeat defaults to 60s; logs ship as deltas.

### Failing the probe on purpose

`/health` answers **200 unless the payload says otherwise**: `status: 'unhealthy'`
or `healthy: false` returns **503**. Every other value — `'healthy'`, `'ok'`,
`'starting'` — is 200, so nothing changes unless you opt in. Pass
`new HealthServer(getStatus, routes, { statusCode })` if your health can't be
expressed as that field.

Use it when the container is alive but can no longer do its job, because a
liveness probe cannot see that on its own. The case that matters:

```ts
cm.onDisconnect(({ moduleName, error, fatal }) => {
  if (fatal) log.error(`${moduleName} will not reconnect: ${error}`);
});
```

`fatal: true` means the SDK closed the socket itself and `ConnectionManager` will
**not** retry — today that is schema drift (your bindings are older than the
deployed module, so rows no longer decode). Retrying walks back into the same
bytes, so the container would sit alive and silent forever. Report unhealthy,
let the orchestrator restart it, and re-pull an image built against the current
schema — that, not a retry, is the cure. `cm.getStatus()[module]` carries
`fatalError` and `connectionError` if you'd rather poll than subscribe.

!!! danger "Why this is a library and not a snippet: a bare reducer call can run away"
    A SpacetimeDB reducer call returns a Promise that **rejects on server-side
    errors** (e.g. the identity guard above). An un-awaited call leaks that
    rejection as an `unhandledRejection`. If your crash handler logs it — and it
    will — that log line lands in the buffer you're about to ship, which fails
    again, which logs again. A runaway logging loop like this once wrote tens of
    GB of logs in days, before caps existed.

    `ServiceRuntime` awaits every call, drops (never requeues) a failed delta,
    disables reporting after repeated failures — immediately on an authorization
    error, which will never succeed on retry — and stops log capture when it does,
    so the buffer nothing drains anymore cannot grow without bound. If you
    reimplement this, reimplement all of it.

## 4. Reconnect, don't assume a stable socket

WebSocket drops (`code=1006`) are **normal and stochastic** — not a sign of a bug
in your service. Reconnect with capped exponential backoff and re-subscribe on
reconnect. Do not add a heartbeat/keepalive to "fix" disconnects; it doesn't, and
the retry storm it hides is worse. Make reconnection cheap instead: if every
reconnect re-runs expensive setup, a routine drop turns into a thundering herd
against the module.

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

Before you call a service container done:

- [ ] Config read from `SERVICE_CONFIG_JSON`; no hardcoded database names
- [ ] **No `SELECT * FROM *` anywhere** — subscriptions list explicit tables, or none
- [ ] Reducer-only connections subscribe to **nothing**
- [ ] Every reducer call is `await`ed
- [ ] Log reporting backs off and disables itself on repeated failure
- [ ] `service_heartbeat` on an interval
- [ ] Reconnect with backoff; re-subscribe after reconnect
- [ ] SIGTERM → graceful disconnect
- [ ] Health port bound before slow init

Using `@turbotwin/sdk/service` gives you every line of that except the first two —
and `ConnectionManager` makes the first two hard to get wrong.

## Related

- `turbotwin-agent-sdk` — `AgentRunner`: this runtime plus a LangChain agent loop

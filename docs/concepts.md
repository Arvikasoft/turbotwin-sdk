# Core Concepts

This page defines the key terms and concepts used throughout the TurboTwin SDK documentation.

## SpacetimeDB

SpacetimeDB is the real-time database that powers TurboTwin. It stores all twin data, handles authentication, and provides WebSocket-based subscriptions so clients receive updates instantly. Each SpacetimeDB instance hosts multiple **modules** (databases), each responsible for a different domain.

## Modules

A module is an independent SpacetimeDB database with its own tables and reducers. TurboTwin splits functionality across modules:

| Module | Purpose |
|--------|---------|
| **core** | DTDL models, digital twins, relationships, properties, auth |
| **telemetry** | Time-series sensor data, streams, temporal queries |
| **multiplayer** | Presence, cursors, annotations, collaboration, sessions |
| **memory** | AI agent memory and handoff bundles |
| **org** | Organization management, projects, users |
| **simulator** | Device telemetry simulation |
| **connector** | External data ingestion (Modbus, MQTT, OPC UA). Configured via `SERVICE_CONFIG_JSON`. |
| **asset** | File storage, versioning, commands |

The SDK's `ConnectionManager` connects to all required modules simultaneously over WebSocket.

## Organizations and Projects

TurboTwin uses a multi-tenant hierarchy: **Platform > Organization > Project**. An organization represents a company or team. Projects contain the actual digital twin data. Each project gets its own set of SpacetimeDB databases (core, telemetry, simulator, connector), while some modules (multiplayer, assets, agent memory) are shared at the org level. Database names follow the pattern `{org}-{project}-{type}` for project-scoped modules (e.g., `acme-inc-plant-demo-core`) and `{org}-{type}` for org-scoped modules. See [Getting Access](getting-access.md) for database naming conventions.

## Reducers

Reducers are SpacetimeDB's write operations. They are server-side functions that validate input and modify table data atomically. In the TypeScript SDK, reducer parameters are passed as a single object:

```typescript
connections.core.reducers.addTwin({ twinId: 'sensor-001', dtmi: 'dtmi:com:example:Sensor;1' });
```

## Tables

Tables hold the persistent state in each module. The SDK provides a local cache that mirrors server-side tables via WebSocket subscriptions. You can iterate rows, subscribe to inserts/updates/deletes, and query the cache without network round-trips.

## Subscriptions

SpacetimeDB pushes inserts, updates, and deletes to your client in real
time over WebSocket. The client chooses which rows to receive by
subscribing to one or more **`SELECT`** queries. Public tables can be
subscribed to directly; certain multiplayer/session tables are private
and are exposed to clients only through `my_*` **views** that filter by
the calling identity's session memberships.

```typescript
// Explicit subscription to specific tables/views (recommended)
connections.core
  .subscriptionBuilder()
  .subscribe([
    'SELECT * FROM digital_twin',
    'SELECT * FROM twin_relationship_instance',
    // multiplayer session-scoped views (server filters per user)
    'SELECT * FROM my_chat_messages',
    'SELECT * FROM my_annotations',
  ]);

connections.core.db.digital_twin.onInsert((ctx, twin) => {
  /* new twin created */
});
```

Some higher-level SDK adapters call `subscribeToAllTables()` for
convenience, which subscribes to every **public** table in the module.
That's a convenience layer, not a wire-level "subscribe to everything"
capability — private tables still stay private.

## Billing and Usage

Compute draws from an allowance of **Credits**: the WASM work that reducers
and views do. Procedures and HTTP handlers are not charged yet, but they stop
when the Credits are used up (see below). The server charges compute to the identity
that **owns** a database, not to the caller and not to a project. Your
organization's identity owns all of its project databases, so their usage
adds up on that one owner.

**Only enrolled owners are metered and capped.** An owner is enrolled when
the platform operator sets a Credits grant on it. An owner with no grant is
not metered and has no cap. There is no automatic free-tier grant and no
self-service top-up. A Server Module database is owned by its own identity,
not by your organization's identity, so a grant on your organization does
not apply to it.

When an enrolled owner has used all of its Credits:

- Reducers of every database it owns fail immediately. Over HTTP `/call`
  the answer is `402` with the text "Module energy budget exhausted.", the
  server's wording for "the owner used its Credits"; over the WebSocket
  the reducer status is `OutOfEnergy`.
- Procedures and HTTP handlers of every database it owns also fail, but
  with HTTP `500` (an internal error that names the fuel trap), not `402`.
  Over the WebSocket the procedure status is `InternalError`.
- Lifecycle reducers (`init`, `client_connected`, `client_disconnected`)
  still run, so clients still connect and the databases stay republishable.
- Views still answer until the balance is far below zero (five times the
  grant). Then views stop too.
- Storage is not charged against the grant.

### Per-call fuel ceiling

Each reducer, procedure, HTTP handler or view call also has its own fixed
instruction budget (roughly one minute of computation; the real time
changes with the host and the workload). This ceiling applies to every
database, enrolled or not.

- A reducer call that goes past it is rolled back and fails with the same
  `402` text (`OutOfEnergy` over the WebSocket). An `init` reducer that goes
  past it makes the publish fail.
- A procedure or HTTP handler that goes past it stops with HTTP `500`.
  A procedure is not rolled back as a whole: the transactions that it
  committed before that point (`with_tx` in Rust, `withTx` in TypeScript)
  stay committed, and the HTTP requests that it sent have happened.

Split large work into batches, for example a scheduled reducer that does one
part in each call.

To tell the two reducer `402` answers apart:

| | Owner grant used | Per-call fuel ceiling |
|---|---|---|
| Which calls fail | Every reducer call of every database of that owner, short calls too, until the Credits are granted again | Only the call that did too much work |
| When it fails | Immediately | After the call has used its instruction budget |
| Applies to | Enrolled owners only | Every database |

## Computed Channels

Computed channels are server-side derivations on top of raw telemetry —
e.g. a rolling average, a rate-of-change, or a unit conversion. They
appear alongside primitive telemetry streams from the client's point of
view: same subscribe shape, same `send_telemetry_*`-shaped `on_insert`.
The difference is that the source rows come from a computation the
telemetry module runs, not from an external ingester.

## Service Tokens

Headless applications (import scripts, MCP servers, custom agents,
simulators) authenticate with **service tokens** instead of the
interactive OIDC flow. A service token is a JWT for one service in your
organization, provisioned via **Organization → Services** in the web client. It lives
90 days, except a Server Module publish token, which does not expire. The
Services page produces a `.env` block containing `STDB_URI`, `STDB_TOKEN`,
`STDB_ORG`, and `STDB_PROJECT` — everything a headless client needs to
connect. Tokens are rotatable (except a Server Module publish token) and the
access they were granted is revocable.
A service registered for a project gets roles on that project's modules; a
service with no project works at the organization level. The platform renews
the tokens of the containers it runs; a token you copy out you renew yourself
before it expires. See [Token lifetimes and renewal](authentication.md#token-lifetimes-and-renewal).

## DTDL (Digital Twins Definition Language)

[DTDL](https://github.com/Azure/opendigitaltwins-dtdl) is the schema language for defining twin types. TurboTwin's parser accepts **DTDL v2, v3, and v4**; **v4 is the default context** applied when a model omits `@context`. A DTDL **Interface** describes the properties, telemetry, relationships, and components that instances of that type can have. Models are identified by a **DTMI** (Digital Twin Model Identifier), e.g., `dtmi:com:example:Thermostat;1`.

## Twins (Digital Twins)

A twin is an instance of a DTDL model. Each twin has a unique `twinId` string and references its model via `dtmi`. Twins represent real-world assets — buildings, sensors, machines, rooms — and carry properties that describe their current state.

## Properties

Digital twins have properties that store their current state. Properties are typed (string, double, integer, boolean, datetime, etc.) and can be updated individually. Properties are defined in the DTDL model and instantiated on each twin when it is created.

## Twin Graph

The twin graph is the network of twins connected by **relationship instances**. Each relationship has a source twin, a target twin, and a relationship name (e.g., building → "hasFloor" → floor). The graph lets you model physical hierarchies and navigate between related assets.

## Telemetry Streams

Telemetry streams carry time-series sensor data. Each stream has a numeric `streamId`, is linked to a twin, and has a data type (double, string, integer, boolean, float, long, or complex JSON). Streams are defined in the telemetry module and data is sent via reducers like `SendTelemetryDoubleByStreamId`.

## Temporal Queries

Temporal queries let you query historical state using time-travel SQL against the SpacetimeDB commit log:

- **AS OF** — point-in-time snapshot: what did the data look like at a specific moment?
- **BETWEEN ... SAMPLE** — time range with downsampling: get N evenly-spaced samples over a period
- **BETWEEN ... EVERY** — interval sampling: get one sample per time interval (e.g., every 1 hour)
- **FOR event_time** — query by when the event actually occurred (vs. when it was ingested)

Applications read history through **curated module procedures** (e.g. `telemetryWindow`, `coreTablesAsOf`) — typed calls that express these same shapes and enforce project roles inside the module. Raw time-travel SQL remains available as an admin/owner surface.

See the [Temporal Queries](typescript/temporal-queries.md) guide for the procedure API, full syntax, and examples.

## Sessions

Sessions are an opt-in scoping layer within the multiplayer module that isolate collaboration features (chat, highlights, annotations, cursors) while keeping **presence global**. Each project has a **default session** that is auto-created when the first user joins — this maintains backward compatibility so existing users see the same behavior as before sessions were introduced.

Non-default session types (Onboarding, Collaboration, Review) enable private or focused workflows. For example, an AI agent can create an Onboarding session for a 1:1 guided tour without other users seeing the agent's highlights and chat. When a user enters a private session, they can optionally leave the default session's spatial layer (avatars, cursors) to work without distractions.

Presence is one row per person, but each live connection says two more things about itself. `set_client_scope` names the project room it is in (the scope the org module's `join_project_session` returns), and `set_client_app` names the app it is, a display name of at most 40 characters. Player lists use them to show who is in a project and with which apps: someone with the 3D client and your portal open shows both icons, and the web icon's tooltip reads "Web client: Your Portal". Members of a project room read them through the `my_scope_peers` and `my_scope_peer_apps` views, so a name shows only for a connection that is in a room. Call it after `register_presence`, and again after a reconnect, since a new connection starts with no name:

```typescript
await conn.reducers.setClientApp({ app: 'Your Portal' });
```

## Roles and Permissions

TurboTwin uses role-based access control (RBAC) at the organization and project level.

**Organization-level roles** (set by the org admin):

| Role | Access |
|------|--------|
| **OrgAdmin** | Full access to all projects, users, and deployments |
| **OrgViewer** | Sees every project of the organization, its people and its assets, read-only. Opens a project's twins and telemetry only with a project role, or when the project is public |
| **Member** | Project-only access (must be assigned to specific projects) |

**Project-level roles** (assigned per project):

| Role | Access |
|------|--------|
| **ProjectAdmin** | Can manage project settings and assign users |
| **ProjectWriter** | Can create and modify project content (twins, telemetry, etc.) |
| **ProjectReader** | Read-only access to project content |

OrgAdmins have implicit full access to all projects. Members and OrgViewers must be explicitly assigned a project-level role for each private project whose twins and telemetry they need to open; a public project is open to every member of the organization, read-only.

An OrgAdmin, or a project's ProjectAdmin for that project, adds people from **People** in the organization sidebar, with **Invite people**: pick the project, then pick an existing member or type an email address to invite someone new. A member is added at once with the chosen role, and has nothing to accept; a new address gets an invitation email only if it has no account yet, and the role is granted automatically at the person's first sign-in (the invitation is valid for 7 days). Only an OrgAdmin can grant the ProjectAdmin role. A ProjectAdmin can grant Reader or Writer but cannot change or remove another ProjectAdmin. Opening a project from that page (or **Manage people** in a project's drawer) shows that project's people, roles, invitations, service identities and share links.

An OrgAdmin or OrgViewer opens **People** in the organization sidebar to see, for each person, which projects they can open and why — an explicit project role, or full access as an OrgAdmin — along with any invitation that is still pending. An OrgAdmin can change a role, remove it, or add the person to another project there. A person with full access as an OrgAdmin can also be given an explicit project role, which stays if their organization role is later lowered. The list shows people. Turn on **Service identities** to add service tokens and agents to it; they are read-only there, and their roles are managed in that project's view on this page. An OrgAdmin also manages the organization itself from the same page: pick a person to change their organization role (Member, Org Viewer or Org Admin) or choose **Remove from organization**, cancel an invitation to the organization, or choose **Invite people** and leave the project empty to invite someone to the organization alone. Share links are listed in the project's view, not in the people list.

To see your own role in the webclient, open the user menu: its role chip shows **Project role** on a project's pages and **Org role** on the organization's pages. The dashboard's **System Status** widget also lists your **Project role**. On a project page, an OrgAdmin without a project assignment sees the project role their access maps to (for example ProjectWriter), not OrgAdmin.

## Next Steps

- [Getting Access](getting-access.md) -- how to get an account and find your configuration values
- [TypeScript SDK](typescript/getting-started.md) -- build applications with the SDK
- [Agent SDK](typescript/agent-sdk.md) -- build AI agents with LangGraph
- [MCP Server](mcp-server/setup.md) -- give AI assistants access to your twins
- [Claude Plugin](claude-plugin/installation.md) -- domain knowledge and skills for Claude Code
- [Unreal Plugin](unreal-plugin/integration-guide.md) -- 3D visualization in Unreal Engine

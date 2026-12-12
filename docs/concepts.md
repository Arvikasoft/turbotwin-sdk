# Core concepts

A thermostat has a target temperature and a measured temperature. They may use the same units, but your app reads them differently. The **target** is a property of the twin. The **measurement** comes from a telemetry stream.

## DTDL (Digital Twins Definition Language)

A [DTDL model](dtdl/modeling-guide.md) defines a type of object. Its Interface lists the properties, telemetry, relationships and components a twin can have. Each model has a Digital Twin Model Identifier (DTMI), such as `dtmi:com:turbotwin:example:Thermostat;1`. TurboTwin parses DTDL v2, v3 and v4. If you omit `@context`, it assumes v4.

## Twins (Digital Twins)

A **twin** represents one object, such as the thermostat in the lobby. Its `twinId` distinguishes it from the other thermostats in the project. Its `dtmi` identifies the model they share.

## Properties

A property holds a typed value on a twin. For example, `setpoint` is a number and `mode` is a string. Changing the lobby setpoint affects that thermostat alone.

## Twin graph

A relationship connects two twins in one direction. For example, `room-101` has a `hasThermostat` link to `thermostat-101`. Follow those links through [Riverside HQ](example/README.md) to find every thermostat on a floor.

## Telemetry streams

A stream receives readings over time. Each stream has a name, a numeric ID and a value type. A link in Core tells you which stream supplies the thermostat’s temperature. Streams can also exist before you link them to a twin. See [Core and Telemetry](architecture.md).

## Computed channels

A computed channel derives values from other streams. For example, you could display the average temperature over the last hour alongside the latest reading. Subscribe to the result as you would to a sensor stream.

## Temporal queries

Use [typed procedures](typescript/temporal-queries.md) such as `telemetryWindow` and `coreTablesAsOf` to read history with the caller’s project permissions. An administrator or database owner can also query the commit log with temporal SQL.

| Question | SQL feature |
| --- | --- |
| What did the graph look like at noon? | `AS OF` |
| What were 50 evenly spaced readings over the shift? | `BETWEEN ... SAMPLE` |
| What was the value once an hour? | `BETWEEN ... EVERY` |
| When did the sensor measure it, even if it arrived late? | `FOR event_time` |

## Organizations and projects

An organization groups people and projects within a platform account. Project databases hold the twins and their readings. The organization shares other databases, such as the asset store, across projects. Check the [database names](getting-access.md#database-naming-convention) before connecting.

## Spacetime

TurboTwin uses the Spacetime database to store the graph, run operations and push changes to connected clients over WebSockets. Spacetime is TurboTwin's build of [SpacetimeDB](https://spacetimedb.com) by Clockwork Labs, so packages, crates, code samples and Blueprint categories keep the `spacetimedb` and `SpacetimeDB` names.

## Modules

A module is a database with its own tables and operations. A new project has only Core. An org admin adds Telemetry, Simulator or Connector from **Projects → ⋮ → Deploy Modules** (or **Deploy Modules** on the project's page). Org, Multiplayer, Asset and Memory are shared by the organization. Check which modules your project has before you configure [ConnectionManager](typescript/connection-manager.md).

| Module | What it handles |
| --- | --- |
| Core | Models, twins, relationships, properties and links to sensor streams |
| Telemetry | Readings, computed values and moving objects |
| Simulator | Test readings for devices |
| Connector | Data from systems such as Modbus, MQTT and OPC UA |
| Org | Projects, people and permissions |
| Asset | Files, versions and processing commands |
| Multiplayer | Presence, cursors, annotations and sessions |
| Memory | Agent notes and handoffs |
| Launcher | Desktop app versions and distribution channels |

## Reducers

A reducer validates a request and changes data in one transaction. If the operation fails, those changes roll back. The TypeScript SDK takes one object containing the [reducer arguments](api-reference/index.md).

## Tables

A table stores rows of one type. Your client can read subscribed rows from a local cache without a network round trip. A row outside your subscription won’t appear in that cache.

## Subscriptions

A subscription gives you the matching rows and then sends changes. Use the typed query builder when you can. If you need SQL, keep each query on the module that owns the table.

```typescript
// Use a direct Core connection without an existing subscription.
core.subscriptionBuilder().subscribe([
  'SELECT * FROM digital_twin',
  'SELECT * FROM twin_relationship_instance',
]);

// These views belong to Multiplayer. Each returns only the caller’s sessions.
multiplayer.subscriptionBuilder().subscribe([
  'SELECT * FROM my_chat_messages',
  'SELECT * FROM my_annotations',
]);
```

Wait for the subscription to apply before reading the initial rows. You can listen for later changes with `onInsert`, `onUpdate` and `onDelete`. If your connection manager already subscribes to the same rows, reuse its cache.

## Sessions

A multiplayer session groups chat, highlights, cursors and annotations. The first person to join a project creates its default session automatically. For a smaller audience, use an Onboarding, Collaboration or Review session. You can leave the default spatial layer to hide its avatars and cursors. Presence remains visible across sessions.

One person can use several apps at once. After `register_presence`, call the Org procedure `join_project_session` over WebSocket with the project name. Check that the JSON response reports success and take the `scope` string from `data.scope`.

Use that scope on the app’s Multiplayer connection. Choose a display name of up to 40 characters. Repeat both calls after reconnecting.

```typescript
await multiplayer.reducers.setClientScope({ scope });
await multiplayer.reducers.setClientApp({ app: 'Your Portal' });
```

Members of the room can read `my_scope_peers` and `my_scope_peer_apps` to see which apps each person has open.

## Roles and permissions

Open the user menu to see your role. It shows your organization role on organization pages and your effective project role on project pages. The **System Status** dashboard widget also shows the project role.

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

OrgAdmins can access every project. Other members need an explicit role to open a private project’s twins or telemetry. A public project gives everyone in the organization read access.

### Manage access

- In **People → Invite people**, choose a project and a role. Leave the project blank to invite someone to the organization only. New accounts receive a seven-day invitation. Existing members get their roles immediately.
- Only an OrgAdmin can appoint a ProjectAdmin. ProjectAdmins can grant Reader or Writer access to their own projects. They cannot change another ProjectAdmin’s role.
- OrgAdmins and OrgViewers can inspect each person’s access and pending invitations in **People**. OrgAdmins can change roles, remove members or cancel invitations. Check explicit project roles before lowering an organization role. Those grants remain in effect.
- Open a project’s **Manage people** view for project roles, invitations, service identities and share links. Enable **Service identities** to include agents and service tokens in the organization list. Edit their roles in the project view.

## Service tokens

A background service uses a token issued under **Organization → Services**. The service’s roles determine which databases it can use. If you copy a token into your own system, [renew it before it expires](authentication.md#token-lifetimes-and-renewal).

## Billing and Usage

**Credits** measure the work reducers and views perform. The database owner pays for that work. Your organization owns its project databases, so those projects share one balance. Procedures and HTTP handlers currently consume no Credits, but they stop when that balance runs out.

**Only enrolled owners are metered and capped.** An owner is enrolled when
the platform operator sets a Credits grant on it. An owner with no grant is
not metered and has no cap. There is no automatic free-tier grant and no
self-service top-up. A Server Module database is owned by its own identity,
not by your organization's identity, so a grant on your organization does
not apply to it.

When an enrolled owner runs out of Credits, the following limits apply.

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

Both limits can return `402`. Check whether small calls still succeed.

| | Owner grant used | Per-call fuel ceiling |
|---|---|---|
| Which calls fail | Every reducer call of every database of that owner, short calls too, until the Credits are granted again | Only the call that did too much work |
| When it fails | Immediately | After the call has used its instruction budget |
| Applies to | Enrolled owners only | Every database |

## Next steps

[Explore the sample](quickstart.md), [build a client](typescript/getting-started.md) or [connect an agent](mcp-server/setup.md).

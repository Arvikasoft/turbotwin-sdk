# Org Module

The org module provides project discovery, user management, role checking, and service tokens for your organization. It is optional -- configure it when you need to list projects, check permissions, or look up database names for project-level modules.

## Overview

| Detail | Value |
|--------|-------|
| Config field | `stdbOrgModule` |
| Database name pattern | `{org}-org` |
| Example | `acme-org` |

The org module exposes tables and per-user views that sync via SpacetimeDB subscriptions. Once connected, you have a local mirror of the projects you can see, the roles on them, the organization's members and the module deployments.

The `project` and `project_user` tables are private, and a subscription to them is refused. You read them through two views, which the module computes for each connection:

| View | Rows |
|------|------|
| `my_projects` | The projects you have a role in, plus every public project of the organization |
| `my_project_users` | The role rows of the projects you have a role in: yours and those of the other people on those projects |

An Org Admin or Org Viewer sees every project without a role in it, so the views do not list everything they can see. They list all projects with the `admin_list_projects` procedure (see [Listing Projects You Have Access To](#listing-projects-you-have-access-to)).

## Connecting

### Via ConnectionManager

Add the `stdbOrgModule` field to your config. The ConnectionManager connects to it alongside the other modules:

```typescript
import { ConnectionManager, SdkConfig } from '@turbotwin/sdk';

const config: SdkConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: 'your-auth-token',
  stdbCoreModule: 'myorg-myproject-core',
  stdbTelemetryModule: 'myorg-myproject-telemetry',
  stdbMemoryModule: 'myorg-agents',
  stdbMultiplayerModule: 'myorg-mp',
  stdbOrgModule: 'myorg-org',
};

const manager = new ConnectionManager(config);
const connections = await manager.connect();

// Access org tables and views via connections.org
const projects = Array.from(connections.org.db.myProjects.iter());
```

### Direct connection

For standalone org-only use, connect directly with the generated `DbConnection`:

```typescript
import { DbConnection } from '@turbotwin/sdk/generated/org';

const conn = DbConnection.builder()
  .withUri('wss://your-instance.turbotwin.cloud')
  .withModuleName('myorg-org')
  .withTokenProvider(() => getAuthToken()) // resolved per connection attempt
  .onConnect((conn, identity, token) => {
    console.log('Connected to org module as', identity);

    // Subscribe to the views and tables you need. A batch fails as a whole
    // when the module refuses one name in it.
    conn.subscriptionBuilder()
      .onApplied(() => console.log('Org data loaded'))
      .subscribe([
        'SELECT * FROM my_projects',
        'SELECT * FROM my_project_users',
        'SELECT * FROM admin_user',
        'SELECT * FROM module_deployment',
      ]);
  })
  .build();
```

## Listing Projects You Have Access To

This is the most common use case. A Member reads the `my_projects` view: the module has already filtered it to the projects you have a role in and the public ones. An Org Admin or Org Viewer calls the `admin_list_projects` procedure, which returns every project of the organization; anyone else gets the error `Org admin (or viewer) role required`.

```typescript
const connections = await manager.connect();
const org = connections.org;

// After subscriptions are applied, the views and tables are available locally.
// Get your identity from the connection.
const myIdentity = org.identity;

const me = Array.from(org.db.adminUser.iter())
  .find(u => u.identity.isEqual(myIdentity));

if (me?.role?.tag === 'OrgAdmin' || me?.role?.tag === 'OrgViewer') {
  // Every project of the organization. The reply is a JSON string:
  // { success, data: { projects: [...] } } or { success: false, error }
  const reply = JSON.parse(await org.procedures.adminListProjects({}));
  if (!reply.success) throw new Error(reply.error);

  // Each project is plain JSON keyed by column name: an enum is its tag, a
  // timestamp is microseconds since the Unix epoch, and `user_count` is the
  // number of role rows the project has.
  for (const p of reply.data.projects) {
    if (p.status === 'Active') console.log(`${p.display_name} (${p.project_name})`);
  }
} else {
  // Your projects plus the public ones
  const activeProjects = Array.from(org.db.myProjects.iter())
    .filter(p => p.status?.tag === 'Active');

  for (const project of activeProjects) {
    console.log(`${project.displayName} (${project.projectName})`);
  }
}
```

The procedure's reply is a snapshot: call it again to see a change. The view updates by itself (see [Listening for Changes](#listening-for-changes)).

## Checking Your Role & Permissions

### Org-level roles

The `admin_user` table stores each user's org-level role:

| Role | `AdminRole` tag | Access |
|------|-----------------|--------|
| Org Admin | `OrgAdmin` | Full access to all projects and org settings |
| Org Viewer | `OrgViewer` | Sees every project, its people and its assets, read-only. Opens a project's twins and telemetry only with a project role, or when the project is public |
| Member | `Member` | Access to the projects they have a role in, and read-only access to public projects |

```typescript
const me = Array.from(org.db.adminUser.iter())
  .find(u => u.identity.isEqual(myIdentity));

console.log('My org role:', me?.role?.tag); // 'OrgAdmin' | 'OrgViewer' | 'Member'
```

### Project-level roles

The `my_project_users` view holds the per-project roles of the projects you have a role in:

| Role | `ProjectUserRole` tag | Access |
|------|----------------------|--------|
| Project Admin | `ProjectAdmin` | Manage project users and share links (deploying modules takes Org Admin) |
| Project Writer | `ProjectWriter` | Read/write twins, telemetry, etc. |
| Project Reader | `ProjectReader` | Read-only access to project data |

```typescript
const myProjectRole = Array.from(org.db.myProjectUsers.iter())
  .find(pu =>
    pu.userIdentity.isEqual(myIdentity) && pu.projectId === targetProjectId
  );

console.log('My project role:', myProjectRole?.role?.tag);
// 'ProjectAdmin' | 'ProjectWriter' | 'ProjectReader', or undefined (no role)
```

No role row does not always mean no access. An Org Admin has full access to every project through the org role and usually holds no row, and a public project opens read-only to every member of the organization.

To read all the roles of one project, an Org Admin, an Org Viewer or that project's Project Admin calls `admin_list_project_users({ projectId })`. Its reply has the same JSON shape as `admin_list_projects`, with the roles under `data.users`.

## Getting Project Database Names

Once you know which project to connect to, use the `module_deployment` table to look up the actual SpacetimeDB database names:

```typescript
const deployments = Array.from(org.db.moduleDeployment.iter())
  .filter(d => d.projectId === project.id && d.status?.tag === 'Active');

for (const dep of deployments) {
  console.log(`${dep.moduleType?.tag}: ${dep.databaseName}`);
  // Core: myorg-myproject-core
  // Telemetry: myorg-myproject-telemetry
  // Simulator: myorg-myproject-simulator
  // Connector: myorg-myproject-connector
}

// Use the database names to build a full SdkConfig
const coreDep = deployments.find(d => d.moduleType?.tag === 'Core');
const telDep = deployments.find(d => d.moduleType?.tag === 'Telemetry');

const projectConfig: SdkConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: 'your-auth-token',
  stdbCoreModule: coreDep.databaseName,
  stdbTelemetryModule: telDep.databaseName,
  // ... other modules as needed
};
```

## Listening for Changes

SpacetimeDB tables and views support `onInsert`, `onUpdate`, and `onDelete` callbacks for reactive updates. Both views have the primary key `id`, so a changed row arrives as an update:

```typescript
// React to a project you can now see (a new role, a new public project)
org.db.myProjects.onInsert((ctx, project) => {
  console.log('New project:', project.displayName);
});

// React to role changes on your projects
org.db.myProjectUsers.onUpdate((ctx, oldRow, newRow) => {
  if (oldRow.role?.tag !== newRow.role?.tag) {
    console.log(`Role changed from ${oldRow.role?.tag} to ${newRow.role?.tag}`);
  }
});

// React to a project you can no longer see (removed, made private, or your role removed)
org.db.myProjects.onDelete((ctx, project) => {
  console.log('Project removed:', project.projectName);
});
```

## Key Views and Tables Reference

### `my_projects`

Rows of the private `project` table: the projects you have a role in, plus the public ones.

| Field | Type | Description |
|-------|------|-------------|
| `id` | `u32` | Primary key |
| `projectName` | `string` | Unique machine name (used in database naming) |
| `displayName` | `string` | Human-readable name |
| `description` | `string` | Project description |
| `status` | `ProjectStatus` | Active, Suspended, or Archived |
| `createdBy` | `Identity` | Identity of the creator |
| `createdAt` | `Timestamp` | Creation time |
| `updatedAt` | `Timestamp` | Last update time |
| `autoUpdate` | `bool` | Older form of `updatePolicy`, kept in step with it |
| `isPublic` | `bool` | Every member of the organization sees the project and opens it read-only |
| `updatePolicy` | `UpdatePolicy` | The project's [update policy](../guides/module-updates.md#update-policy-ride-latest-hold-or-inherit): `Auto` rides the latest version, `Manual` holds, `Inherit` follows the organization's default |
| `assetReadScopes` | `string[]?` | Other projects of the organization whose assets this project reads |
| `startViewThumbnail` | `string?` | Path of the start view image shown on the project's card |

### `my_project_users`

Rows of the private `project_user` table: every role row of the projects you have a role in.

| Field | Type | Description |
|-------|------|-------------|
| `id` | `u32` | Primary key |
| `projectId` | `u32` | Foreign key to `project.id` |
| `userIdentity` | `Identity` | The user's SpacetimeDB identity |
| `role` | `ProjectUserRole` | ProjectAdmin, ProjectWriter, or ProjectReader |
| `assignedAt` | `Timestamp` | When the role was assigned |
| `assignedBy` | `Identity` | Who assigned the role |

### `admin_user`

| Field | Type | Description |
|-------|------|-------------|
| `identity` | `Identity` | Primary key -- the user's SpacetimeDB identity |
| `username` | `string?` | Optional display name |
| `role` | `AdminRole` | OrgAdmin, OrgViewer, or Member |
| `createdAt` | `Timestamp` | Account creation time |
| `lastConnectedAt` | `Timestamp` | Last WebSocket connection time |
| `isConnected` | `bool` | Whether the user is currently connected |

### `module_deployment`

| Field | Type | Description |
|-------|------|-------------|
| `id` | `u32` | Primary key |
| `projectId` | `u32` | Foreign key to `project.id` |
| `moduleType` | `ModuleType` | Core, Telemetry, Simulator, Launcher, or Connector |
| `databaseName` | `string` | SpacetimeDB database name to connect to |
| `status` | `DeploymentStatus` | Pending, Deploying, Active, Failed, or Suspended |
| `wasmHash` | `string?` | Hash of the deployed WASM binary |
| `errorMessage` | `string?` | Error details if deployment failed |
| `createdAt` | `Timestamp` | When the deployment was created |
| `updatedAt` | `Timestamp` | Last status change |
| `deployedBy` | `Identity` | Who triggered the deployment |

A new project's Core row is `Deploying` until its database answers. While it is, `deploy_project_with_options` and `deploy_project` refuse Telemetry, Simulator and Connector: wait for the Core row to be `Active`, then deploy them.

## Enums Reference

| Enum | Values |
|------|--------|
| `ProjectStatus` | `Active`, `Suspended`, `Archived` |
| `ProjectUserRole` | `ProjectAdmin`, `ProjectWriter`, `ProjectReader` |
| `AdminRole` | `OrgAdmin`, `OrgViewer`, `Member` |
| `ModuleType` | `Core`, `Telemetry`, `Simulator`, `Launcher`, `Connector`, `ServerModule` |
| `DeploymentStatus` | `Pending`, `Deploying`, `Active`, `Failed`, `Suspended` |
| `UpdatePolicy` | `Inherit`, `Auto`, `Manual` |

All enums are tagged unions. Check their value with the `.tag` property:

```typescript
if (project.status?.tag === 'Active') { ... }
if (user.role?.tag === 'OrgAdmin') { ... }
```

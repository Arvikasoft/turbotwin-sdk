# Org Module

Build a project picker, check a person's role or find the database behind a project. Start with your organization's database, then open a project connection after the user selects one.

## Overview

| Detail | Value |
|--------|-------|
| Config field | `stdbOrgModule` |
| Database name pattern | `{org}-org` |
| Example | `acme-org` |

Subscribe to the views below. The module filters them for the signed-in user and keeps your local copy up to date. Direct subscriptions to the private `project` and `project_user` tables fail.

| View | Rows |
|------|------|
| `my_projects` | The projects you have a role in, plus every public project of the organization |
| `my_project_users` | The role rows of the projects you have a role in: yours and those of the other people on those projects |

Org Admins and Org Viewers can also see projects where they have no role. For the full list, call [`admin_list_projects`](#listing-projects-you-have-access-to).

## Connecting

### Via ConnectionManager

Set `stdbOrgModule` to your organization's database and supply a valid access token. This example skips project modules and waits for the tables it needs. It uses the [SDK 0.15.0 or later](packages.md) exports for Org.

```typescript
import { ConnectionManager, onDemandTables, type OrgDbConnection, type SdkConfig } from '@turbotwin/sdk';

const config: SdkConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: getAuthToken(),
  stdbCoreModule: '',
  stdbTelemetryModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
  stdbOrgModule: 'myorg-org',
};

const manager = new ConnectionManager(config);
const connections = await manager.connect();

const org = connections.org as OrgDbConnection;
const tables = onDemandTables(module => connections[module]);
const results = await tables.ensure({
  org: ['my_projects', 'my_project_users', 'admin_user', 'module_deployment'],
});
if (results.some(table => table.result !== 'ready')) {
  throw new Error('Could not load organization data');
}
const projects = Array.from(org.db.myProjects.iter());
```

### Direct connection

If you manage connections yourself, pass a token for the initial connection and a provider for retries. In both examples, `getAuthToken()` returns your current access token.

```typescript
import { DbConnection } from '@turbotwin/sdk/generated/org';

const conn = DbConnection.builder()
  .withUri('wss://your-instance.turbotwin.cloud')
  .withDatabaseName('myorg-org')
  .withToken(getAuthToken())
  .withTokenProvider(() => getAuthToken())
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

Continue with `org` from the manager example. Members read `my_projects`. Org Admins and Org Viewers can call `admin_list_projects` for the entire organization. Other roles receive `Org admin (or viewer) role required`.

```typescript
const myIdentity = org.identity;
if (!myIdentity) throw new Error('Waiting for identity');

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

Call the procedure again to refresh its snapshot. The subscribed view [updates automatically](#listening-for-changes).

## Checking Your Role & Permissions

### Org-level roles

Use the `role` field on `admin_user` to decide which organization controls to show.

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

Find your own row in `my_project_users` by matching both your identity and the project ID.

| Role | `ProjectUserRole` tag | Access |
|------|----------------------|--------|
| Project Admin | `ProjectAdmin` | Manage project users and share links (deploying modules takes Org Admin) |
| Project Writer | `ProjectWriter` | Read and write twins and telemetry |
| Project Reader | `ProjectReader` | Read-only access to project data |

```typescript
const myProjectRole = Array.from(org.db.myProjectUsers.iter())
  .find(pu =>
    pu.userIdentity.isEqual(myIdentity) && pu.projectId === targetProjectId
  );

console.log('My project role:', myProjectRole?.role?.tag);
// 'ProjectAdmin' | 'ProjectWriter' | 'ProjectReader', or undefined (no role)
```

An absent row can still mean access. Org Admins inherit full project access, and all organization members can read public projects.

To read all the roles of one project, an Org Admin, an Org Viewer or that project's Project Admin calls `admin_list_project_users({ projectId })`. Its reply has the same JSON shape as `admin_list_projects`, with the roles under `data.users`.

## Getting Project Database Names

Use the selected project’s numeric ID to find its active deployments in `module_deployment`. A project may have only Core.

```typescript
const deployments = Array.from(org.db.moduleDeployment.iter())
  .filter(d => d.projectId === targetProjectId && d.status?.tag === 'Active');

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

if (!coreDep) throw new Error('Core is not active yet');
const projectConfig: SdkConfig = {
  ...config,
  stdbOrgModule: undefined,
  stdbCoreModule: coreDep.databaseName,
  stdbTelemetryModule: telDep?.databaseName ?? '',
};
```

## Listening for Changes

Use `onInsert` and `onDelete` to keep the picker in sync as visibility changes. Both views use `id` as the primary key, so edits to a row trigger `onUpdate`.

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
  console.log('Project no longer visible:', project.projectName);
});
```

## Key Views and Tables Reference

### `my_projects`

Includes projects where you have a role and all public projects in your organization.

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

Includes each person’s role on projects where you also have a role.

| Field | Type | Description |
|-------|------|-------------|
| `id` | `u32` | Primary key |
| `projectId` | `u32` | Foreign key to `project.id` |
| `userIdentity` | `Identity` | The user's Spacetime identity |
| `role` | `ProjectUserRole` | ProjectAdmin, ProjectWriter, or ProjectReader |
| `assignedAt` | `Timestamp` | When the role was assigned |
| `assignedBy` | `Identity` | Who assigned the role |

### `admin_user`

| Field | Type | Description |
|-------|------|-------------|
| `identity` | `Identity` | Primary key -- the user's Spacetime identity |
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
| `databaseName` | `string` | Spacetime database name to connect to |
| `status` | `DeploymentStatus` | Pending, Deploying, Active, Failed, or Suspended |
| `wasmHash` | `string?` | Hash of the deployed WASM binary |
| `errorMessage` | `string?` | Error details if deployment failed |
| `createdAt` | `Timestamp` | When the deployment was created |
| `updatedAt` | `Timestamp` | Last status change |
| `deployedBy` | `Identity` | Who triggered the deployment |

Wait for Core to become `Active` before deploying Telemetry, Simulator or Connector. While Core is `Deploying`, both `deploy_project_with_options` and `deploy_project` refuse those deployments.

## Enums Reference

| Enum | Values |
|------|--------|
| `ProjectStatus` | `Active`, `Suspended`, `Archived` |
| `ProjectUserRole` | `ProjectAdmin`, `ProjectWriter`, `ProjectReader` |
| `AdminRole` | `OrgAdmin`, `OrgViewer`, `Member` |
| `ModuleType` | `Core`, `Telemetry`, `Simulator`, `Launcher`, `Connector`, `ServerModule` |
| `DeploymentStatus` | `Pending`, `Deploying`, `Active`, `Failed`, `Suspended` |
| `UpdatePolicy` | `Inherit`, `Auto`, `Manual` |

These enums are tagged unions. Read `.tag` to check the current value.

```typescript
const active = project.status?.tag === 'Active';
const isAdmin = user.role?.tag === 'OrgAdmin';
```

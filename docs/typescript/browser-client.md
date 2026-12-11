# Browser Client

A recipe for a browser app without React that signs players in with WorkOS
and connects to your [Server Module](../guides/server-modules.md) through the
TurboTwin SDK's `ConnectionManager`.

The platform can host the built app for your organization: see
[Hosted Web Apps](../guides/hosted-web-apps.md). Sign-in for a hosted app is
set up as below.

## 1. Get the values from the platform team

Ask the TurboTwin platform team for:

- the **WorkOS client id** that your app uses on your platform account;
- your organization's **WorkOS organization id** (`org_…`).

The platform team also registers three entries for your app in their WorkOS
environment. Give them the exact values:

- the **redirect URI** (for example `https://game.example.com/callback`);
- the **sign-out URI** (for example `https://game.example.com`);
- the **web origin** (for example `https://game.example.com`). The browser
  exchanges the sign-in code with WorkOS directly, and WorkOS answers that
  request with a CORS header only for an origin that is listed exactly. A
  wildcard entry is not enough. Without this entry, sign-in returns to your
  app and then loops back to the sign-in page. You cannot use your own WorkOS
environment: the server accepts sign-in tokens from the platform's WorkOS
environment only.

## 2. Install the packages

Use the `spacetimedb` client package from the TurboTwin SDK, so the client
matches the server's version. The SDK's `ConnectionManager` gives
`config.stdbToken` to each connection for its first connect (`withToken`) and
reads it again for every reconnect (`withTokenProvider`), so the first connect
carries your token. If you build a `DbConnection` yourself, call `.withToken`
as well: the `spacetimedb` package asks a token provider only after one
connect succeeded, so a connection with only a provider starts without a token
and your module's gate refuses it.

Add `@turbotwin/sdk` and its `spacetimedb` line as
[Install the SDK Packages](packages.md) says. Your generated bindings
(`spacetime generate --lang typescript`) import `spacetimedb`, so that line
gives them the same client as the SDK. Then add AuthKit:

```json
{
  "dependencies": {
    "@workos-inc/authkit-js": "^0.20.4"
  }
}
```

## 3. Sign in to your organization

Each player signs in to your organization. The token's `org_id` claim must be
your organization's id, or `verify_org_membership` refuses the connection. A
player who is a member of several organizations, or whose session started
while they accepted an invitation, can have a token for another organization
or with no `org_id`. Check the claim and switch:

```typescript
import { createClient, getClaims } from '@workos-inc/authkit-js';
import type { SdkConfig } from '@turbotwin/sdk';

const CLIENT_ID = 'client_…'; // from the platform team
const ORG_ID = 'org_…';       // your organization's WorkOS id

const config: SdkConfig = {
  stdbUri: 'wss://your-instance.turbotwin.cloud',
  stdbToken: '',
  // '' = do not connect the TurboTwin built-in modules.
  stdbCoreModule: '',
  stdbTelemetryModule: '',
  stdbMemoryModule: '',
  stdbMultiplayerModule: '',
};

const authkit = await createClient(CLIENT_ID, {
  redirectUri: `${location.origin}/callback`,
  // Keep the refresh token in localStorage, so a page reload keeps the session.
  devMode: true,
  // Each new connection attempt reads config.stdbToken (see step 4).
  onRefresh: ({ accessToken }) => {
    config.stdbToken = accessToken;
  },
});

if (!authkit.getUser()) {
  await authkit.signIn({ organizationId: ORG_ID }); // goes to the sign-in page
}
let token = await authkit.getAccessToken();
if (getClaims(token).org_id !== ORG_ID) {
  // Goes to the sign-in page when WorkOS cannot switch silently.
  await authkit.switchToOrganization({ organizationId: ORG_ID });
  token = await authkit.getAccessToken();
}
config.stdbToken = token;
```

Do not set `apiHostname`. A custom WorkOS API domain changes the token's
issuer, and the server refuses that token.

`devMode` keeps the WorkOS refresh token in `localStorage`. Use a strict
Content Security Policy on your app, because any script on the page can read
it.

## 4. Connect to your module

```typescript
import { ConnectionManager } from '@turbotwin/sdk';
import { DbConnection, tables } from './generated';

const manager = new ConnectionManager(config);
manager.registerExternalModule({
  name: 'game',
  DbConnectionClass: DbConnection,
  tables,
  moduleName: 'myorg-srv-game',
});

const connections = await manager.connect();
const game = connections.game as DbConnection;
```

The manager keeps a reference to your `config` object and reads
`config.stdbToken` on each connection attempt. So the `onRefresh` callback in
step 3 is all that a routine token refresh needs. `manager.updateToken()` does
the same and keeps every open connection; it also reconnects at once a module
that is down. An open connection stays open after its token expires.

The rest of the `ConnectionManager` API (reconnects, status, reducer calls) is
in [Connection Manager](connection-manager.md).

## Sign-in loops back to the sign-in page

If the browser console shows a CORS error on
`https://api.workos.com/user_management/authenticate`, the code exchange
failed, and the browser hides the real reason. WorkOS sends no CORS header
on an error response, and none on any response to an origin that is not
listed. Check these:

- Your exact origin is registered as a web origin (see step 1).
- `createClient` also runs when the page loads at your redirect URI, so the
  client can finish the exchange there.
- Sign-in starts on the same origin that receives the callback.
- A service worker does not answer the redirect URI from its cache.

Ask the platform team to read the WorkOS event log for your sign-in attempt:
it shows the real result.

## 5. Show why a connection was refused

When your module's `client_connected` refuses a player, the WebSocket closes
with no reason. The manager then asks the server once for the reason, and
puts it in the module's status:

```typescript
try {
  await manager.connect();
} catch {
  const why = manager.getStatus().game?.connectionError;
  // For example: "myorg-srv-game refused this login: Connection rejected:
  // JWT org_id 'org_…' != expected 'org_…'"
  showError(why ?? 'Could not connect');
  manager.disconnect();
}
```

Things to know:

- A refused first connection makes `connect()` reject after about 30
  seconds, not at once.
- After `connect()` rejects, the manager keeps trying in the background, but
  `getConnections()` stays `null`, also after a later success. Call
  `disconnect()`, and create a new `ConnectionManager` for the next try (for
  example after the player switched organization).
- A refusal does not go away by itself. Common causes: the player is not a
  member of your organization, the token is for another organization (step
  3), or the module is not bootstrapped yet.

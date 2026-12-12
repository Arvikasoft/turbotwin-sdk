# Browser Client

Sign players in with WorkOS and connect a browser app to your [server module](../guides/server-modules.md). The example uses plain TypeScript and the SDK's `ConnectionManager`. It also works for [apps hosted by TurboTwin](../guides/hosted-web-apps.md).

## 1. Get the values from the platform team

Use the platform's WorkOS environment. Your server accepts tokens issued by that environment. Ask the platform team for your **WorkOS client ID** and **organization ID** (`org_…`).

Send the team these three exact values for registration.

| Setting | Example | Purpose |
|---|---|---|
| Redirect URI | `https://game.example.com/callback` | Receives the sign-in code |
| Sign-out URI | `https://game.example.com` | Returns players to your app after sign-out |
| Web origin | `https://game.example.com` | Allows your browser to exchange the code with WorkOS |

A wildcard web origin won't work. If the origin doesn't match, players can get stuck in a sign-in loop.

## 2. Install the packages

Follow [Install the SDK Packages](packages.md) to add `@turbotwin/sdk` and the `spacetimedb` alias. The bindings you generate with `spacetime generate --lang typescript` use this alias. Add AuthKit to your dependencies too.

```json
{
  "dependencies": {
    "@workos-inc/authkit-js": "^0.20.4"
  }
}
```

## 3. Sign in to your organization

Check the token's `org_id` before opening a connection. Players who belong to several organizations or just accepted an invitation can start with a different organization or none at all. Switch to your organization's ID so the server can verify membership.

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

Leave `apiHostname` unset. A custom WorkOS API domain changes the token issuer and the server will refuse the token.

**Protect the refresh token.** This example sets `devMode` to keep the session across page reloads. That stores the refresh token in `localStorage`, where any script running on your page can read it. Restrict scripts with a strict Content Security Policy.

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

`ConnectionManager` reads `config.stdbToken` on the first attempt and every reconnect. The `onRefresh` callback above keeps it current. For an immediate retry on a disconnected module, call `manager.updateToken(token)`. Open connections stay open when the token expires.

If you build a `DbConnection` directly, pass both `.withToken(token)` for the first connection and `.withTokenProvider(() => config.stdbToken)` for retries. The provider alone leaves the first connection unauthenticated.

See [Connection Manager](connection-manager.md) for status, reconnects and reducer calls.

## Sign-in loops back to the sign-in page

If the browser console shows a CORS error on
`https://api.workos.com/user_management/authenticate`, the code exchange
failed, and the browser hides the real reason. WorkOS sends no CORS header
on an error response, and none on any response to an origin that is not
listed. Check the following before retrying.

- Your exact origin is registered as a web origin (see step 1).
- `createClient` also runs when the page loads at your redirect URI, so the
  client can finish the exchange there.
- Sign-in starts on the same origin that receives the callback.
- A service worker does not answer the redirect URI from its cache.

If the loop continues, ask the platform team to check the WorkOS event log for your sign-in attempt.

## 5. Show why a connection was refused

If `client_connected` refuses a player, the WebSocket can close without a reason. The manager asks the server for details and records them on the module's status. Wrap the `manager.connect()` call from step 4 to display that message.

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

The manager allows up to 30 seconds for each initial connection. A refusal can arrive sooner. If `connect()` rejects, other modules may still be connected. The manager retries failed connections in the background and updates `getConnections()` as they recover.

The example calls `disconnect()` to stop retries while the player fixes their sign-in. Check organization membership, the `org_id` claim and whether the module has completed setup before trying again.

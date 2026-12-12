# Players and identities

Use your organization membership to decide who can connect to a
[server module](server-modules.md). Use each player's Spacetime identity
to keep track of their seats, scores and ownership across sessions.

## Invite players

An organization administrator can add players under **Access** in the
organization sidebar. See [Getting access](../getting-access.md).

| Player | What happens | What to send them |
|---|---|---|
| New to WorkOS | WorkOS emails an invitation. Accepting it opens the TurboTwin web app. | Your app's URL so they can open it after accepting. |
| Already has a WorkOS account | They join your organization immediately without an email. | A message confirming they have access, with your app's URL. |

## Check the active organization

The recommended gate, `verify_org_membership`, checks the `org_id` in the
player's WorkOS token. A session created during an invitation can have no
`org_id` or point to another organization. Check that claim in your app
and switch to your organization before connecting. Follow
[Browser client, step 3](../typescript/browser-client.md#3-sign-in-to-your-organization).

For other kinds of callers, see
[Wire the connection gate yourself](server-modules.md#wire-the-connection-gate-yourself).

## Each player has one identity

Spacetime derives `ctx.sender()` from the token's issuer and subject.
It stays the same across sessions and organizations. Key player data by
that identity. Some WorkOS tokens omit the `email` claim.

## Bots and other services

A bot connects with a service token from **Organization → Services** (see
[Service Tokens](../authentication.md#service-tokens-headless-apps-and-agents)).
`verify_org_membership` admits the service tokens that your organization
issued.

Register a separate service for each bot that needs its own identity.
If one bot plays several seats, use one service and record its seats in
your module's tables. This also lets the bot reclaim its seats after a restart.

### When does a bot get a new identity?

See [token renewal](../authentication.md#a-renewal-can-change-the-services-identity)
for the full lifecycle.

| Event | Identity |
|---|---|
| The platform renews the token of a container it runs (7 to 10 days before expiry). It redeploys the container, so your bot restarts. | Same |
| **Renew (same identity)** of a token you copied out | Same |
| The platform cannot renew a container's token for the same identity before it expires | New |
| **Rotate Token** | New |
| The platform renews a Simulator token, or the token of its asset-processing service | New |

### Rebind a bot after a new identity

After rotation, the new identity has no rights to the old identity's
rows. Before you use `service_name` to reassign them, verify both conditions.

1. `caller_minted_by_admin(ctx)` returns true. This confirms your organization issued the token. Other issuers can set arbitrary claims.
2. The service name appears on your module's allowlist. Other services in the same organization also pass the first check.

```rust
use shared_org_auth::{caller_minted_by_admin, get_jwt_claims};
use spacetimedb::ReducerContext;

/// Service names your module trusts, as registered in Organization → Services.
const BOT_SERVICES: &[&str] = &["dealer-bot"];

/// The caller's service name, when the caller is a service token that your
/// organization issued and the name is on the allowlist.
pub fn trusted_service_name(ctx: &ReducerContext) -> Option<String> {
    if !caller_minted_by_admin(ctx) {
        return None;
    }
    let claims = get_jwt_claims(ctx)?;
    let name = claims.get("service_name")?.as_str()?;
    BOT_SERVICES.contains(&name).then(|| name.to_string())
}
```

Key bot rows by trusted service name, or transfer ownership to
`ctx.sender()` when the name matches. Reusing the name for a new service
also gives that service access to the rows.

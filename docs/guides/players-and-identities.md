# Players and Identities

Who can connect to your [Server Module](server-modules.md), and how to keep
your module's data tied to the right player or bot.

## Players are members of your organization

With the recommended gate (`verify_org_membership`), a player connects with a
WorkOS sign-in token whose `org_id` is your organization. So each player is a
member of your organization in WorkOS. Other callers are your module's
choice: see
[Wire the connection gate yourself](server-modules.md#wire-the-connection-gate-yourself).

An org admin adds players from the TurboTwin web client (**Access** in the
organization sidebar, see [Getting Access](../getting-access.md)):

- An email that is new to WorkOS gets an invitation email.
- An email that already has a WorkOS user is added to your organization at
  once. That player gets **no email**: tell them yourself.
- A player who accepts an invitation lands on the TurboTwin web app, not on
  your app. Send players your app's URL yourself.
- A session that starts while a player accepts an invitation can carry no
  `org_id`, or the `org_id` of another organization. Your app must check the
  claim and switch to your organization: see
  [Browser Client, step 3](../typescript/browser-client.md#3-sign-in-to-your-organization).

## Each player has one identity

The server derives a player's SpacetimeDB identity (`ctx.sender()`) from the
token's issuer and subject. A player keeps the same identity in every session
and in every organization. Key player data (seats, scores, ownership) on the
identity. Do not key it on the `email` claim: not every WorkOS environment
puts an email in the token.

## Bots and other services

A bot connects with a service token from **Organization → Services** (see
[Service Tokens](../authentication.md#service-tokens-headless-apps-and-agents)).
`verify_org_membership` admits the service tokens that your organization
issued.

**One service has one identity.** For bots with separate identities, register
one service for each bot. For one bot process that plays several seats, use
one service and let your module record which seats that service's identity
plays.

**Which renewals keep the identity** (details in
[A renewal can change the service's identity](../authentication.md#a-renewal-can-change-the-services-identity)):

| Event | Identity |
|---|---|
| The platform renews the token of a container it runs (7 to 10 days before expiry). It redeploys the container, so your bot restarts. | Same |
| **Renew (same identity)** of a token you copied out | Same |
| The platform cannot renew a container's token for the same identity before it expires | New |
| **Rotate Token** | New |
| The platform renews a Simulator token, or the token of its asset-processing service | New |

Design the bot for a restart: keep its state in your module's tables, and let
it find its seats again when it connects.

### Rebind a bot after a new identity

After a rotation, the bot's new identity owns none of the rows of the old
one. To move them, your module can trust the `service_name` claim, but only
under two conditions:

- `caller_minted_by_admin(ctx)` is true: your organization issued the token.
  Anyone can mint a token with any claims, so a claim on another token proves
  nothing.
- The name is on an allowlist in your module. Every service of your
  organization passes the first check, and you trust only your bots.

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

Key bot rows on the trusted service name, or move the rows from the old
identity to `ctx.sender()` when the name matches. Then a service that an
admin registers again with the same name also gets those rows.

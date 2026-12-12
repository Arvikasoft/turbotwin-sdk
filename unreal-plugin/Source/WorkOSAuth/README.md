# WorkOSAuth Module

Standalone OAuth 2.0 (PKCE) authentication against [WorkOS](https://workos.com/)
AuthKit. **No Spacetime dependency** — `STDBIntegration` depends on this module,
not the reverse. Depends only on engine modules (Core, Engine, HTTP, Json, Sockets,
Networking).

`UWorkOSAuthSubsystem` is the engine subsystem entry point (token lifecycle,
expiration monitoring, login/logout); the flow is spread across ~12 collaborating
classes (`UWorkOSAuthLogin`, `…Logout`, `…TokenExchange`, `…TokenRefresh`, `…PKCE`,
`…JWTDecoder`, `…RedirectHandler`, `…SaveGame`).

## OAuth flow

```
1. UWorkOSAuthSubsystem::StartLogin()
2. Generate PKCE params (code_verifier, code_challenge, state)
3. Start local HTTP callback server on 127.0.0.1, first free port in 4000-4010
4. Open browser → WorkOS AuthKit login page
5. User authenticates (email, SSO, etc.)
6. Browser redirects to http://127.0.0.1:400X/auth/callback with the auth code
7. UWorkOSAuthTokenExchange exchanges code + code_verifier for JWTs
8. UWorkOSAuthJWTDecoder extracts claims
9. Subsystem stores the token (AES-256, device-specific key) → OnLoginSuccess
```

## Token refresh — and why it ticks in the editor

`Tick()` checks expiry every 60s and broadcasts `OnTokenExpiringSoon` inside the
warning window, then `TryRefreshToken()`. Transient refresh failures are retried on
a short backoff (3 attempts); only after exhaustion — or an immediate
`invalid_grant`, which means the refresh token itself is dead — does it clear stored
credentials and fall back to browser re-auth. A successful refresh does NOT bounce
live Spacetime connections: the server validates the JWT only at the WebSocket handshake,
so the new token is simply picked up wherever the next socket is opened.

On startup, `StartLogin()` restores from encrypted storage. An expired stored
*access* token is the normal case (access tokens live minutes, set per WorkOS
application) — the stored *refresh* token survives it and is used for silent
recovery, so a browser opens only when there is no usable refresh token or refresh
keeps failing (above). The recovered token is org-checked against
`WorkOSOrganizationId` (launcher-spawned different-org case) after refresh, since
refresh tokens are opaque.

## A CI token pair from the environment (not in Shipping)

Before the stored token, `StartLogin()` reads `TURBOTWIN_CI_ACCESS_TOKEN` and
`TURBOTWIN_CI_REFRESH_TOKEN` once per subsystem, then removes both from the process
environment so no child process (the browser, the crash reporter) inherits them. A CI
run sets them on the one packaged-test call, with a pair minted for the CI test user.
`ClassifyEnvironmentTokenPair` decides: a current access token for the configured org
is used; a missing, unreadable or expiring one (60 s or less left) is refreshed first;
a token for another org, or an expired one with no refresh token, fails the sign-in.
While the pair's sign-in is active, a repeat `StartLogin()` (a module connect while the
first refresh is in flight) answers from it. Its tokens are never saved, a failed
refresh fails the sign-in instead of opening a browser, and a logout or re-authenticate
keeps the stored token, which on a dev PC is a person's. A person's own login later in
the process follows the normal rules. Shipping builds compile the path out
(`#if !UE_BUILD_SHIPPING`). WorkOS rotates the refresh token on each refresh, so a pair
serves one game process. Tests: `TurboTwin.WorkOSAuth.TokenData.EnvironmentPair` and
`.EnvironmentRepeatLogin`.

The expiry check **runs in the editor outside PIE** (`IsTickableInEditor()` returns
true): the Spacetime session is engine-scoped and survives PIE stop/start, so the token
must keep refreshing while the editor is open or later reconnects fail with "no valid
auth token". If the id token expires without hitting the warning window (editor
blocked, machine slept), the subsystem attempts one silent refresh-token recovery
before clearing auth state and broadcasting `OnTokenExpired`.

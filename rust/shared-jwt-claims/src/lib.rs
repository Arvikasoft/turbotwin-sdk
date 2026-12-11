//! Single home for JWT claim extraction and issuer classification (the
//! email-whitelist matcher went with #1277: no module matches on an address).
//!
//! Before this crate, `get_jwt_claims` + the typed claim getters were
//! implemented verbatim in three modules (shared-org-auth, launcher,
//! bug-report), `WorkosJwtClaims` existed in two diverged copies (org,
//! platform), the `https://api.workos.com` issuer literal was inlined in four
//! security gates, and two email whitelists each carried their own
//! normalization code. Every copy was a divergence point; several had already
//! drifted (the platform claims struct could not see `token_type`, the
//! bug-report getters could not see `scope`).
//!
//! ## Issuer classification — fail-closed by construction
//!
//! [`SenderTokenKind`] classifies a connection's JWT by issuer:
//!
//! - `"localhost"` is the STDB node's local issuer (see
//!   `stdb/crates/client-api/src/auth.rs` `LOCALHOST`); every server-minted
//!   self-signed token (service tokens, org-owner tokens) carries it — in
//!   production deployments too.
//! - An `https://` issuer whose host is exactly one of [`WORKOS_ISSUER_HOSTS`]
//!   is a human AuthKit/OIDC token. The host is the text before the first
//!   `/`; it is never a prefix match, so a look-alike host, a `user@host`, a
//!   port or `http://` is not WorkOS.
//! - Anything else is [`SenderTokenKind::Other`], including a WorkOS **Auth API
//!   custom domain** until its host is listed here.
//!
//! This only says "WorkOS". Every WorkOS tenant mints under the same host, so
//! the server's exact `SPACETIMEDB_ALLOWED_ISSUERS` list is what decides which
//! client ids get in. A node with no list admits a foreign tenant's token.
//!
//! Security gates must key on the allowlist (`NoToken | SelfSigned` for
//! service-only reducers), never on "not WorkOS": a not-WorkOS check silently
//! fails open the day an issuer change moves every human token to `Other`.

use spacetimedb::ReducerContext;
use serde::Deserialize;

// ============================================================================
// Issuer classification
// ============================================================================

/// Issuer of STDB server-minted self-signed tokens (the node's local issuer;
/// `LOCALHOST` in `stdb/crates/client-api/src/auth.rs`). Production ttdb
/// deployments mint with this issuer as well.
pub const SELF_SIGNED_ISSUER: &str = "localhost";

/// Hosts whose issuers are WorkOS human logins. Exact host, never a prefix.
/// SPACETIMEDB_ALLOWED_ISSUERS decides which client ids get in; this only says "WorkOS".
// Compiled, house hosts only. A customer's own Auth API domain cannot go here
// (no customer names in code); that would need a per-deployment list.
// Never list an AuthKit domain host without a check that tells humans from
// Connect/agent/M2M tokens: they carry that host as `iss`. `sub.starts_with("user_")`
// stops M2M; it may not stop a Connect token acting for a user.
pub const WORKOS_ISSUER_HOSTS: &[&str] = &["api.workos.com"];

/// `true` iff `iss` is `https://<host>` or `https://<host>/...` for a host in
/// [`WORKOS_ISSUER_HOSTS`].
pub fn is_workos_issuer(iss: &str) -> bool {
    iss.strip_prefix("https://")
        .map(|rest| rest.split_once('/').map_or(rest, |(host, _)| host))
        .is_some_and(|host| WORKOS_ISSUER_HOSTS.contains(&host))
}

pub fn is_self_signed_issuer(iss: &str) -> bool {
    iss == SELF_SIGNED_ISSUER
}

/// What kind of token (by issuer) the calling connection presented.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum SenderTokenKind {
    /// No JWT on the connection (e.g. a tokenless local `spacetime call`).
    NoToken,
    /// STDB server-minted self-signed token (service / org-owner / CLI).
    SelfSigned,
    /// Human WorkOS AuthKit/OIDC token.
    Workos,
    /// Unrecognized issuer — unknown OIDC provider, or a WorkOS Auth API
    /// custom domain not in [`WORKOS_ISSUER_HOSTS`]. Treat as untrusted (fail closed).
    Other,
}

/// Classify the calling connection's token by issuer.
pub fn sender_token_kind(ctx: &ReducerContext) -> SenderTokenKind {
    match ctx.sender_auth().jwt() {
        None => SenderTokenKind::NoToken,
        Some(jwt) => {
            let iss = jwt.issuer();
            if is_self_signed_issuer(iss) {
                SenderTokenKind::SelfSigned
            } else if is_workos_issuer(iss) {
                SenderTokenKind::Workos
            } else {
                SenderTokenKind::Other
            }
        }
    }
}

/// Token kinds whose JWT custom claims (`org_id`/`role`) may be trusted for
/// claim-DERIVED privilege. ONLY genuine WorkOS tokens qualify: self-signed
/// (`localhost`) tokens carry caller-forgeable claims (`POST /v1/identity`
/// embeds arbitrary claims; only `iss`/`sub`/`exp`/… are reserved), and
/// unknown issuers are fail-closed: a self-minted token that forges
/// `{org_id:<victim>, role:"admin"}` must get nothing from those claims.
/// Service identities must gain access
/// via explicit identity rows (module_user / service_config), never by claim.
pub fn claim_tier_trusted(kind: SenderTokenKind) -> bool {
    kind == SenderTokenKind::Workos
}

/// [`claim_tier_trusted`] evaluated for the calling connection: `true` iff the
/// caller presented a genuine WorkOS token whose claims may drive privilege.
/// See [`payload_claims_trusted`] for the `created_by` refusal.
pub fn caller_claims_trusted(ctx: &ReducerContext) -> bool {
    ctx.sender_auth()
        .jwt()
        .is_some_and(|jwt| payload_claims_trusted(sender_token_kind(ctx), jwt.raw_payload()))
}

/// The pure decision of [`caller_claims_trusted`]: a WorkOS-kind token whose
/// payload parses and carries no `created_by`. A WorkOS login never carries
/// `created_by`; a token that does was not issued by WorkOS, so its
/// `org_id`/`role` are not trusted (as in `shared-org-auth`).
pub fn payload_claims_trusted(kind: SenderTokenKind, raw_payload: &str) -> bool {
    claim_tier_trusted(kind)
        && serde_json::from_str::<serde_json::Value>(raw_payload)
            .is_ok_and(|claims| claims.get("created_by").is_none())
}

/// Gate for service-only reducers (`register_admin_service`,
/// `register_org_admin_service`, `set_launcher_broker_config`): allow
/// self-signed tokens and tokenless local calls; reject human WorkOS tokens
/// AND unknown issuers (fail closed).
/// Legacy service tokens minted before `token_type` existed still pass —
/// they are self-signed, so they carry the local issuer.
pub fn require_self_signed_or_no_token(ctx: &ReducerContext, reducer_name: &str) -> Result<(), String> {
    match sender_token_kind(ctx) {
        SenderTokenKind::NoToken | SenderTokenKind::SelfSigned => Ok(()),
        SenderTokenKind::Workos | SenderTokenKind::Other => Err(format!(
            "{} requires a service token (not a human/WorkOS token)",
            reducer_name
        )),
    }
}

// ============================================================================
// Raw claim getters (serde_json::Value based)
// ============================================================================

/// Get the parsed JWT payload as a JSON value (for inspecting custom claims).
/// Returns `None` if there is no JWT or the payload doesn't parse.
pub fn get_jwt_claims(ctx: &ReducerContext) -> Option<serde_json::Value> {
    ctx.sender_auth()
        .jwt()
        .and_then(|jwt| serde_json::from_str(jwt.raw_payload()).ok())
}

fn get_string_claim(ctx: &ReducerContext, key: &str) -> Option<String> {
    get_jwt_claims(ctx)
        .and_then(|v| v.get(key).and_then(|s| s.as_str()).map(String::from))
}

/// Get the `org_id` claim from the JWT, if present.
/// Set by WorkOS on human tokens and by the org module on service tokens.
pub fn get_claims_org_id(ctx: &ReducerContext) -> Option<String> {
    get_string_claim(ctx, "org_id")
}

/// Get the `scope` claim from the JWT, if present.
/// Format: comma-separated `module:permission` pairs (e.g. `"launcher:upload,asset:upload"`).
pub fn get_claims_scope(ctx: &ReducerContext) -> Option<String> {
    get_string_claim(ctx, "scope")
}

/// Get the `token_type` claim from the JWT.
/// Values: `"service"`, `"org_service"`, or absent for human OIDC tokens.
pub fn get_claims_token_type(ctx: &ReducerContext) -> Option<String> {
    get_string_claim(ctx, "token_type")
}

/// Get the `role` claim from the JWT, if present (WorkOS org role).
pub fn get_claims_role(ctx: &ReducerContext) -> Option<String> {
    get_string_claim(ctx, "role")
}

/// Get the `email` claim from the JWT, if present, and only from a genuine
/// WorkOS token ([`caller_claims_trusted`]).
///
/// SECURITY: `email` is not a reserved claim, so `POST /v1/identity` mints a
/// self-signed token naming any address. Callers key identity on this value
/// (the org module's `PreapprovedEmail` match in `self_register` and the
/// email-invitation claim), and the self-signed `email` once got the
/// pre-approved role, OrgAdmin included. The gate is here, not at each call
/// site, for the reason [`claims_org_admin`] bundles its own: a caller cannot
/// forget it. No caller needs an untrusted address.
pub fn get_claims_email(ctx: &ReducerContext) -> Option<String> {
    if !caller_claims_trusted(ctx) {
        return None;
    }
    get_string_claim(ctx, "email")
}

/// The WorkOS org-admin role mapping, in ONE place: `"admin"` and
/// `"super_admin"` are org admins, everything else is not.
///
/// This mapping used to be re-typed as a `matches!` in shared-auth, asset, org,
/// platform and billing; each copy then had to re-apply the forgeable-claim gate
/// on its own (see [`caller_claims_trusted`]). Pure so the sites that only hold a
/// parsed role string (`jwt_role_to_admin_role`, `jwt_role_to_platform_role`,
/// billing's `client_connected`) can share it too; use [`claims_org_admin`]
/// wherever a `ReducerContext` is in hand, since it carries the gate.
pub fn role_is_org_admin(role: Option<&str>) -> bool {
    matches!(role, Some("admin") | Some("super_admin"))
}

/// `true` iff the caller's JWT `role` claim marks them a WorkOS org admin AND
/// those claims may be trusted for derived privilege ([`caller_claims_trusted`]).
///
/// SECURITY: `role` is caller-settable on self-signed tokens (`POST /v1/identity`
/// embeds arbitrary claims), so the trust gate is not optional — it is bundled
/// here precisely so a call site cannot forget it.
pub fn claims_org_admin(ctx: &ReducerContext) -> bool {
    caller_claims_trusted(ctx) && role_is_org_admin(get_claims_role(ctx).as_deref())
}

/// Get a display name from the JWT: the `name` claim, falling back to `email`
/// (a WorkOS token's only, see [`get_claims_email`]).
pub fn get_claims_display_name(ctx: &ReducerContext) -> Option<String> {
    get_string_claim(ctx, "name").or_else(|| get_claims_email(ctx))
}

/// Check whether a comma-separated scope string contains a specific permission.
/// E.g., `has_scope("launcher:upload,project:core", "launcher:upload")` → true.
pub fn has_scope(scope: &str, required: &str) -> bool {
    scope.split(',').any(|s| s.trim() == required)
}

// ============================================================================
// Scoped database tokens (org module `mint_db_token`)
// ============================================================================

/// Pure admission check for a scoped database token at a module's connect
/// gate. `true` iff the presented token is a genuine short-lived scoped token
/// minted by this database's registered admin service — the org module's
/// `mint_db_token` procedure, which member-gates the mint and then mints as
/// the org identity (== the database owner, decision B 2026-08-23).
///
/// The checks, in trust order:
/// - self-signed issuer (scoped tokens come from `POST /v1/identity`);
/// - `scope` is exactly one of the scopes `mint_db_token` issues
///   (`read` / `temporal:read`) — fail-closed on anything else;
/// - `db_identity` names THIS database. Caller-settable on its own
///   (`POST /v1/identity` embeds arbitrary claims), so it binds the token to
///   this database only in combination with:
/// - **`created_by == admin_identity` — the load-bearing check.**
///   `created_by` is server-injected and RESERVED (`RESERVED_CLAIM_NAMES` in
///   `stdb/.../routes/identity.rs` strips a caller-supplied value), so a
///   self-minted forgery carries the forger's own identity here and fails.
///   Mirrors `stdb/crates/client-api/src/claims_gate.rs::decide`, which
///   applies the same rule against the database owner one layer up.
///
/// This admits CONNECT only. It must never feed a role tier: the token is
/// read-only by construction, SQL permissions come from the client-api
/// claims gate (RLS still applies), and `effective_role` stays `None` so
/// `require_reader`/`require_writer` keep refusing reducer calls.
pub fn scoped_db_claims_admit(
    kind: SenderTokenKind,
    claims: &serde_json::Value,
    module_identity: spacetimedb::Identity,
    admin_identity: spacetimedb::Identity,
) -> bool {
    if kind != SenderTokenKind::SelfSigned {
        return false;
    }
    let claim = |k: &str| claims.get(k).and_then(|v| v.as_str());
    let parse = |hex: &str| {
        spacetimedb::Identity::from_hex(hex.strip_prefix("0x").unwrap_or(hex)).ok()
    };
    if !matches!(claim("scope"), Some("read") | Some("temporal:read")) {
        return false;
    }
    if claim("db_identity").and_then(parse) != Some(module_identity) {
        return false;
    }
    claim("created_by").and_then(parse) == Some(admin_identity)
}

// ============================================================================
// Typed claims struct
// ============================================================================

/// Parsed claims from a JWT payload (union of every field the modules read).
#[derive(Debug, Deserialize)]
pub struct WorkosJwtClaims {
    /// JWT issuer (`iss` claim). Distinguishes WorkOS tokens from STDB
    /// self-signed service tokens. `org_id` is only required on WorkOS
    /// tokens — self-signed tokens have no `org_id` claim by design.
    #[serde(default)]
    pub iss: Option<String>,
    /// Standard JWT subject claim (typically the user id / email).
    #[serde(default)]
    pub sub: Option<String>,
    /// WorkOS organization ID (custom claim)
    #[serde(default)]
    pub org_id: Option<String>,
    /// WorkOS role within the organization (custom claim)
    #[serde(default)]
    pub role: Option<String>,
    /// Token type — "service" for provisioned service tokens
    #[serde(default)]
    pub token_type: Option<String>,
    /// Service name (only present on service tokens)
    #[serde(default)]
    pub service_name: Option<String>,
}

impl WorkosJwtClaims {
    /// `true` if this JWT was issued by WorkOS ([`is_workos_issuer`]: the `iss`
    /// host is exactly a WorkOS host). Self-signed tokens return `false`.
    pub fn is_workos_token(&self) -> bool {
        self.iss.as_deref().is_some_and(is_workos_issuer)
    }

    /// `true` if this JWT is an STDB server-minted self-signed token
    /// (`iss == "localhost"`). A missing `iss` claim returns `false` —
    /// unknown provenance must not classify as trusted.
    pub fn is_self_signed_token(&self) -> bool {
        self.iss.as_deref().is_some_and(is_self_signed_issuer)
    }

    /// `true` if the claims mark a provisioned service token.
    pub fn is_service_token(&self) -> bool {
        self.token_type.as_deref() == Some("service")
    }
}

/// Parse claims from the raw JWT payload JSON.
/// Returns None if the payload cannot be parsed as JSON.
pub fn extract_workos_claims(raw_payload: &str) -> Option<WorkosJwtClaims> {
    serde_json::from_str(raw_payload).ok()
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn issuer_classification() {
        assert!(is_workos_issuer("https://api.workos.com/user_management/client_x"));
        assert!(!is_workos_issuer("https://auth.example.com"));
        assert!(is_self_signed_issuer("localhost"));
        assert!(!is_self_signed_issuer("localhost:3000"));
        // A custom AuthKit domain is NEITHER — must classify as Other/untrusted
        assert!(!is_workos_issuer("https://auth.turbotwin.cloud"));
        assert!(!is_self_signed_issuer("https://auth.turbotwin.cloud"));
    }

    /// `is_workos_issuer` is an exact host match, never a prefix. The
    /// look-alike, `@`, port and `?` rows passed the old `starts_with` rule.
    #[test]
    fn workos_issuer_is_exact_host() {
        for iss in [
            "https://api.workos.com",
            "https://api.workos.com/",
            "https://api.workos.com/user_management/client_x",
        ] {
            assert!(is_workos_issuer(iss), "{iss} must be WorkOS");
        }
        for iss in [
            "https://api.workos.com.example.invalid",
            "https://api.workos.com.example.invalid/user_management/client_x",
            "https://api.workos.com@evil.example/user_management/client_x",
            "https://api.workos.com:444/user_management/client_x",
            "http://api.workos.com/user_management/client_x",
            "https://api.workos.com?x",
            "",
            "localhost",
            "https://auth.example.com",
            // A custom domain is not WorkOS until its host is listed.
            "https://auth.turbotwin.cloud",
        ] {
            assert!(!is_workos_issuer(iss), "{iss:?} must not be WorkOS");
        }
    }

    /// SECURITY REGRESSION (2026-07-11): claim-derived privilege must trust
    /// the JWT `org_id`/`role` claims ONLY for genuine WorkOS tokens. A
    /// self-minted `localhost` token can forge those claims
    /// (`POST /v1/identity`), so a self-signed / unknown / no-token caller
    /// must fall through to explicit identity-row auth. Confirmed exploitable
    /// on dev before the guard: a forged `{org_id, role:"admin"}` got Writer
    /// on another org's project core. Locks the exact trusted set so a
    /// refactor can't widen it (e.g. to `!= SelfSigned`, which would let
    /// `Other` forge access).
    #[test]
    fn only_workos_token_kind_is_claim_trusted() {
        assert!(claim_tier_trusted(SenderTokenKind::Workos));
        assert!(!claim_tier_trusted(SenderTokenKind::SelfSigned));
        assert!(!claim_tier_trusted(SenderTokenKind::Other));
        assert!(!claim_tier_trusted(SenderTokenKind::NoToken));
    }

    /// A WorkOS-issuer token that carries `created_by` was not issued by
    /// WorkOS, and its `org_id`/`role` are not WorkOS's.
    #[test]
    fn workos_token_with_created_by_is_not_claim_trusted() {
        use SenderTokenKind::*;
        let login = r#"{"iss":"https://api.workos.com/user_management/client_x","org_id":"org_1","role":"admin"}"#;
        let reminted = r#"{"iss":"https://api.workos.com/user_management/client_x","org_id":"org_1","role":"admin","created_by":"c200aa"}"#;
        assert!(payload_claims_trusted(Workos, login));
        assert!(!payload_claims_trusted(Workos, reminted));
        assert!(!payload_claims_trusted(Workos, "not json"));
        for kind in [SelfSigned, Other, NoToken] {
            assert!(!payload_claims_trusted(kind, login));
        }
    }

    #[test]
    fn claims_parsing_and_classification() {
        let workos = extract_workos_claims(
            r#"{"iss":"https://api.workos.com/user_management/client_x","org_id":"org_1","role":"admin"}"#,
        )
        .unwrap();
        assert!(workos.is_workos_token());
        assert!(!workos.is_self_signed_token());
        assert_eq!(workos.org_id.as_deref(), Some("org_1"));

        let service = extract_workos_claims(
            r#"{"iss":"localhost","token_type":"service","service_name":"ci"}"#,
        )
        .unwrap();
        assert!(service.is_self_signed_token());
        assert!(service.is_service_token());
        assert!(!service.is_workos_token());

        // Missing iss → trusted by NEITHER classification
        let no_iss = extract_workos_claims(r#"{"org_id":"org_1"}"#).unwrap();
        assert!(!no_iss.is_workos_token());
        assert!(!no_iss.is_self_signed_token());

        assert!(extract_workos_claims("not json").is_none());
    }

    /// SECURITY: the scoped-token connect admission must hinge on the
    /// server-injected `created_by` claim — `db`/`db_identity`/`scope` are
    /// caller-settable via `POST /v1/identity`, so a token carrying all of
    /// them but minted by anyone other than the registered admin service is
    /// a forgery and must be refused. Locks every rejection branch so a
    /// refactor can't silently widen the admit.
    #[test]
    fn scoped_db_token_admission() {
        use spacetimedb::Identity;
        let module = Identity::from_hex(
            "c2005feb39858549a9969b7a9f1137c504545c37a772beaa9185012af2e727d8").unwrap();
        let admin = Identity::from_hex(
            "c2009d6771f669c58c3327e2fe67c26ecb57b4c9ff496102564d56b8a5164b7f").unwrap();
        let attacker = Identity::from_hex(
            "c200000000000000000000000000000000000000000000000000000000000001").unwrap();
        let genuine: serde_json::Value = serde_json::json!({
            "scope": "read",
            "db_identity": format!("0x{}", module.to_hex()),
            "created_by": admin.to_hex().to_string(),
        });

        // The genuine token: self-signed, right db, minted by the admin service.
        assert!(scoped_db_claims_admit(SenderTokenKind::SelfSigned, &genuine, module, admin));
        // temporal:read is the other mintable scope.
        let mut t = genuine.clone();
        t["scope"] = "temporal:read".into();
        assert!(scoped_db_claims_admit(SenderTokenKind::SelfSigned, &t, module, admin));

        // Forgery: identical claims, but /v1/identity stamped the FORGER as
        // created_by (the claim is reserved — a supplied value is stripped).
        let mut forged = genuine.clone();
        forged["created_by"] = attacker.to_hex().to_string().into();
        assert!(!scoped_db_claims_admit(SenderTokenKind::SelfSigned, &forged, module, admin));

        // Replay against a different database.
        assert!(!scoped_db_claims_admit(SenderTokenKind::SelfSigned, &genuine, admin, admin));

        // Scope escalation / junk scopes: fail closed.
        for bad in ["write", "temporal:admin", "read,write", ""] {
            let mut s = genuine.clone();
            s["scope"] = bad.into();
            assert!(!scoped_db_claims_admit(SenderTokenKind::SelfSigned, &s, module, admin));
        }
        // Missing claims: fail closed.
        for k in ["scope", "db_identity", "created_by"] {
            let mut m = genuine.clone();
            m.as_object_mut().unwrap().remove(k);
            assert!(!scoped_db_claims_admit(SenderTokenKind::SelfSigned, &m, module, admin));
        }
        // Wrong token kind — even with perfect claims.
        for kind in [SenderTokenKind::Workos, SenderTokenKind::Other, SenderTokenKind::NoToken] {
            assert!(!scoped_db_claims_admit(kind, &genuine, module, admin));
        }
    }

    #[test]
    fn scope_matching() {
        assert!(has_scope("launcher:upload,project:core", "launcher:upload"));
        assert!(has_scope("launcher:upload, project:core", "project:core"));
        assert!(!has_scope("launcher:upload", "asset:upload"));
        assert!(!has_scope("", "asset:upload"));
    }
}

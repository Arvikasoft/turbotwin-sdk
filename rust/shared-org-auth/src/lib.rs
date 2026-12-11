//! Shared org-level auth for TurboTwin SpacetimeDB modules.
//!
//! The connection gate and a Reader/Writer RBAC table for org-level modules
//! (multiplayer, assets, agent-memory, customer Server Modules).
//!
//! # Trust model
//!
//! The server does not gate connections: `client_connected` (which also runs
//! before every HTTP `/call`) is the only gate, so call
//! `verify_org_membership` there. On a self-signed token (issuer `localhost`)
//! the server sets `created_by` to the minter's identity; the other claims
//! come from the minter, so the gate trusts `created_by` alone.
//!
//! The admin seat (`org_module_service_config`) is filled from the lifecycle
//! `init` with the publishing owner ([`seed_admin_on_init`]). On
//! org-provisioned modules it holds the org identity, which also mints every
//! token the org hands its services. A Server Module's publisher holds it
//! until Bootstrap hands it to the org identity. Only
//! `transfer_org_admin_service`, called by the current admin, moves it.
//!
//! # Behavior of `verify_org_membership()`
//!
//! 1. a known `org_module_user`, or the admin itself: allowed
//! 2. no admin seat, no JWT, no `workos_org_config` yet, or an unparseable
//!    JWT: rejected
//! 3. self-signed: allowed iff `created_by` is the admin and the token is not
//!    scoped to another database (`db_identity`, when present, names this one;
//!    `db` without `db_identity` is refused). Other claims never admit.
//! 4. WorkOS: allowed iff `org_id` matches `workos_org_config` and the token
//!    carries no `created_by` (a WorkOS login never does)
//! 5. any other issuer: rejected

use spacetimedb::{Identity, ReducerContext, SpacetimeType, Table, Timestamp};

// ============================================================================
// ROLE ENUM
// ============================================================================

/// Role levels for org-level module access.
#[derive(SpacetimeType, Clone, Copy, Debug, PartialEq, Eq)]
pub enum OrgModuleRole {
    /// Can subscribe to tables and read data
    Reader = 0,
    /// Can call reducers that modify state (includes Reader permissions)
    Writer = 1,
}

// ============================================================================
// TABLES
// ============================================================================

/// Stores the expected WorkOS org_id for this module.
/// Set during provisioning. Private table — not visible to clients.
#[spacetimedb::table(accessor = workos_org_config)]
pub struct WorkosOrgConfig {
    /// Always 0 (singleton)
    #[primary_key]
    pub id: u32,
    /// Expected WorkOS organization ID (e.g., "org_01XYZ...")
    pub workos_org_id: String,
    /// When this config was set
    pub configured_at: Timestamp,
}

/// Per-module user table. Maps identities to roles.
///
/// This table is public so clients can see who has access.
/// Only the admin service (via `set_module_user_role`) can modify it.
#[spacetimedb::table(public, accessor = org_module_user)]
pub struct OrgModuleUser {
    #[primary_key]
    pub identity: Identity,
    pub role: OrgModuleRole,
}

/// Singleton table storing the admin service identity.
///
/// The seat is seeded at `init` by `seed_admin_on_init` and moved only by
/// `transfer_org_admin_service`, called by the current admin;
/// `register_org_admin_service` never writes it.
/// Private table: not visible to clients.
#[spacetimedb::table(accessor = org_module_service_config)]
pub struct OrgModuleServiceConfig {
    #[primary_key]
    pub id: u32, // Always 0 (singleton)
    pub admin_identity: Identity,
}

/// Who MINTED the registered admin's token — the server-injected `created_by`
/// claim. `Identity::ZERO` for a seat seeded at `init`. Recorded for audits;
/// the seat rule does not read it: once seated, only
/// `transfer_org_admin_service` moves the seat. Private, singleton.
#[spacetimedb::table(accessor = org_module_admin_lineage)]
pub struct OrgModuleAdminLineage {
    #[primary_key]
    pub id: u32, // Always 0 (singleton)
    pub minted_by: Identity,
}

// ============================================================================
// VERIFICATION
// ============================================================================

// JWT claim helpers live in the shared-jwt-claims crate; re-exported so
// existing `shared_org_auth::get_claims_*` callers keep working.
pub use shared_jwt_claims::{
    caller_claims_trusted, claim_tier_trusted, get_claims_org_id, get_claims_role,
    get_claims_scope, get_claims_token_type, get_jwt_claims, has_scope, sender_token_kind,
    SenderTokenKind,
};

/// Verify the connecting identity is authorized for this org-level module.
/// The rules are in the crate docs; `admission` is the decision itself.
pub fn verify_org_membership(ctx: &ReducerContext) -> Result<(), String> {
    let sender = ctx.sender();
    let admin = admin_identity(ctx);
    if admin.is_none() {
        log::warn!(
            "[org-auth] no admin seat on this database: refusing {:?}. Seat it from init \
             (seed_admin_on_init) and publish a fresh database",
            sender
        );
    }
    let config = ctx.db.workos_org_config().id().find(0);
    let claims = get_jwt_claims(ctx);
    admission(&Admission {
        is_module_user: ctx.db.org_module_user().identity().find(sender).is_some(),
        is_admin: admin == Some(sender),
        admin,
        workos_org_id: config.as_ref().map(|c| c.workos_org_id.as_str()),
        this_db: ctx.database_identity(),
        kind: sender_token_kind(ctx),
        claims: claims.as_ref(),
    })
}

/// Everything the connect gate reads, gathered so [`admission`] stays pure.
struct Admission<'a> {
    is_module_user: bool,
    is_admin: bool,
    /// The admin seat. `None` admits no one but a module user.
    admin: Option<Identity>,
    workos_org_id: Option<&'a str>,
    this_db: Identity,
    /// `NoToken` when the connection carries no JWT.
    kind: SenderTokenKind,
    /// The JWT payload; `None` when absent or unparseable.
    claims: Option<&'a serde_json::Value>,
}

fn admission(a: &Admission) -> Result<(), String> {
    if a.is_module_user || a.is_admin {
        return Ok(());
    }
    let Some(admin) = a.admin else {
        return Err("Connection rejected: this database has no admin seat".to_string());
    };
    if a.kind == SenderTokenKind::NoToken {
        return Err("Connection rejected: no token".to_string());
    }
    let Some(expected) = a.workos_org_id else {
        return Err("Connection rejected: this org module is not configured yet".to_string());
    };
    let Some(claims) = a.claims else {
        return Err("Connection rejected: unparseable JWT".to_string());
    };
    match a.kind {
        SenderTokenKind::SelfSigned => {
            // `created_by` is the only claim the caller cannot choose. A
            // database-scoped token must name this database by identity: a
            // module cannot resolve its own name, so `db` alone is refused.
            let this_db_only = match claims.get("db_identity") {
                Some(_) => identity_claim(claims, "db_identity") == Some(a.this_db),
                None => claims.get("db").is_none(),
            };
            if identity_claim(claims, "created_by") == Some(admin) && this_db_only {
                Ok(())
            } else {
                Err("Connection rejected: self-signed token not minted by this org for this database"
                    .to_string())
            }
        }
        SenderTokenKind::Workos => {
            // A WorkOS login never carries `created_by`; a token that does was
            // re-signed by the server and is not a login.
            if claims.get("created_by").is_some() {
                return Err("Connection rejected: WorkOS token carries created_by".to_string());
            }
            match claims.get("org_id").and_then(|v| v.as_str()) {
                Some(org_id) if org_id == expected => Ok(()),
                Some(org_id) => Err(format!(
                    "Connection rejected: JWT org_id '{}' != expected '{}'",
                    org_id, expected
                )),
                None => Err(
                    "Connection rejected: JWT carries no org_id claim for this org module".to_string(),
                ),
            }
        }
        SenderTokenKind::Other | SenderTokenKind::NoToken => {
            Err("Connection rejected: untrusted token issuer".to_string())
        }
    }
}

// ============================================================================
// HELPER FUNCTIONS
// ============================================================================

/// The registered admin service identity (the admin seat), if any.
fn admin_identity(ctx: &ReducerContext) -> Option<Identity> {
    ctx.db.org_module_service_config().id().find(0).map(|c| c.admin_identity)
}

/// Check if the caller is the registered admin service.
pub fn is_service_caller(ctx: &ReducerContext) -> bool {
    admin_identity(ctx) == Some(ctx.sender())
}

/// `true` iff the caller's token is self-signed and was minted by the
/// registered admin (the server-injected `created_by`). `false` with no seat.
/// Use it to trust a claim (such as a `scope`) only on tokens the org issued.
pub fn caller_minted_by_admin(ctx: &ReducerContext) -> bool {
    sender_token_kind(ctx) == SenderTokenKind::SelfSigned
        && admin_identity(ctx).is_some_and(|admin| caller_minted_by(ctx) == Some(admin))
}

/// Seat the database owner as admin if no seat exists. Call it from the
/// lifecycle `#[spacetimedb::reducer(init)]` only: there `ctx.sender()` is the
/// owner. Infallible, so it cannot fail a publish. Only
/// `transfer_org_admin_service` moves the seat afterwards.
pub fn seed_admin_on_init(ctx: &ReducerContext) {
    if admin_identity(ctx).is_some() {
        return;
    }
    ctx.db.org_module_service_config().insert(OrgModuleServiceConfig {
        id: 0,
        admin_identity: ctx.sender(),
    });
    record_admin_lineage(ctx, Some(Identity::ZERO));
    log::info!("[org-auth] Admin seat seeded with the owner: {:?}", ctx.sender());
}

/// Require the caller to be the registered admin service.
pub fn require_service_caller(ctx: &ReducerContext) -> Result<(), String> {
    if !is_service_caller(ctx) {
        return Err("This operation requires admin service credentials".to_string());
    }
    Ok(())
}

/// Get the role of a user by their identity.
pub fn get_user_role(ctx: &ReducerContext, identity: &Identity) -> Option<OrgModuleRole> {
    ctx.db.org_module_user().identity().find(identity).map(|u| u.role)
}

/// Check if the caller has any role (Reader or Writer).
pub fn is_reader(ctx: &ReducerContext) -> bool {
    get_user_role(ctx, &ctx.sender()).is_some()
}

// ============================================================================
// MANAGEMENT REDUCERS
// ============================================================================

/// Re-register the admin service identity: a no-op for the current admin
/// that records its token's minter, refused for anyone else ([`may_take_seat`]).
///
/// The org module calls this after deploying an org-level module, and
/// Bootstrap calls it to prove the org identity holds a Server Module's seat.
#[spacetimedb::reducer]
pub fn register_org_admin_service(ctx: &ReducerContext) -> Result<(), String> {
    // The org module re-registers with its self-signed STDB service token (the
    // hourly sync, token rotation), and Bootstrap calls this to prove the org
    // holds a Server Module's seat. Only the current admin gets through, and
    // this never writes the seat (`may_take_seat`). The token check comes
    // first: only self-signed tokens (issuer "localhost") and tokenless local
    // `spacetime call`s pass; human WorkOS tokens AND unknown issuers are
    // rejected so an authenticated org member cannot seize the trusted admin
    // identity. Keying on the self-signed allowlist — not a WorkOS denylist —
    // stays closed if the AuthKit custom domain ever changes the human-token
    // issuer, and legacy service tokens (minted before `token_type` existed)
    // still pass because they are self-signed.
    shared_jwt_claims::require_self_signed_or_no_token(ctx, "register_org_admin_service")?;

    let minted_by = caller_minted_by(ctx);
    let seat = admin_identity(ctx);
    match may_take_seat(seat, ctx.sender()) {
        Ok(()) => {
            record_admin_lineage(ctx, minted_by);
            Ok(())
        }
        Err(e) => {
            log::warn!(
                "[org-auth] register_org_admin_service: {:?} refused (seat {:?}): {}",
                ctx.sender(),
                seat,
                e
            );
            Err(e.to_string())
        }
    }
}

/// Whether `caller` may re-register as the admin: only the current admin may.
/// It never seats anyone. The decision of `register_org_admin_service`, kept
/// pure.
///
/// A self-signed token proves nothing about its holder, so a held seat moves
/// only when the current admin calls `transfer_org_admin_service`, and an
/// empty seat is taken by no one: it is seeded at `init`
/// ([`seed_admin_on_init`]), or the database is never seated.
fn may_take_seat(seat: Option<Identity>, caller: Identity) -> Result<(), &'static str> {
    match seat {
        Some(admin) if admin == caller => Ok(()),
        Some(_) => Err("admin service already registered; the current admin must call \
                        transfer_org_admin_service"),
        None => Err("this database has no admin seat: it is seeded only at init (seed_admin_on_init)"),
    }
}

/// Hand the admin seat to `new_identity`. Current admin only: the one way a
/// held seat moves. The successor's minter is recorded on its first
/// re-registration.
#[spacetimedb::reducer]
pub fn transfer_org_admin_service(ctx: &ReducerContext, new_identity: Identity) -> Result<(), String> {
    require_service_caller(ctx)?;
    ctx.db.org_module_service_config().id().delete(0);
    ctx.db.org_module_service_config().insert(OrgModuleServiceConfig {
        id: 0,
        admin_identity: new_identity,
    });
    ctx.db.org_module_admin_lineage().id().delete(0);
    log::info!(
        "[org-auth] Admin service transferred: {:?} -> {:?}",
        ctx.sender(),
        new_identity
    );
    Ok(())
}

/// The server-injected `created_by` claim of the caller's token, if any.
fn caller_minted_by(ctx: &ReducerContext) -> Option<Identity> {
    identity_claim(&shared_jwt_claims::get_jwt_claims(ctx)?, "created_by")
}

/// A claim holding an identity hex (optionally `0x`-prefixed).
fn identity_claim(claims: &serde_json::Value, key: &str) -> Option<Identity> {
    let hex = claims.get(key)?.as_str()?;
    Identity::from_hex(hex.strip_prefix("0x").unwrap_or(hex)).ok()
}

/// Insert-if-absent: who minted the CURRENT admin's token (see
/// `OrgModuleAdminLineage`).
fn record_admin_lineage(ctx: &ReducerContext, minted_by: Option<Identity>) {
    let Some(minted_by) = minted_by else { return };
    if ctx.db.org_module_admin_lineage().id().find(0).is_none() {
        ctx.db.org_module_admin_lineage().insert(OrgModuleAdminLineage { id: 0, minted_by });
    }
}

/// Set a user's role in this module. Requires admin service credentials.
///
/// Called by the org module to register agent/service identities.
/// Creates the user if they don't exist, updates if they do.
#[spacetimedb::reducer]
pub fn set_org_module_user_role(
    ctx: &ReducerContext,
    target_identity: Identity,
    role: OrgModuleRole,
) -> Result<(), String> {
    require_service_caller(ctx)?;

    if let Some(mut user) = ctx.db.org_module_user().identity().find(&target_identity) {
        user.role = role;
        ctx.db.org_module_user().identity().update(user);
        log::info!(
            "[org-auth] Updated user {:?} to role {:?}",
            target_identity,
            role
        );
    } else {
        ctx.db.org_module_user().insert(OrgModuleUser {
            identity: target_identity,
            role,
        });
        log::info!(
            "[org-auth] Created user {:?} with role {:?}",
            target_identity,
            role
        );
    }

    Ok(())
}

/// Remove a user from this module. Requires admin service credentials.
#[spacetimedb::reducer]
pub fn remove_org_module_user(
    ctx: &ReducerContext,
    target_identity: Identity,
) -> Result<(), String> {
    require_service_caller(ctx)?;

    if !ctx.db.org_module_user().identity().delete(&target_identity) {
        return Err(format!("User not found: {:?}", target_identity));
    }

    log::info!("[org-auth] Removed user {:?}", target_identity);
    Ok(())
}

// ============================================================================
// CONFIGURATION REDUCER
// ============================================================================

/// Set the WorkOS org_id for this module.
/// Called by the platform during provisioning, by the org module's hourly role
/// sync, and by its bootstrap procedure for customer Server Modules.
/// First-call-wins: the same org id again is a no-op (`Ok`), another org id is
/// refused with "WorkOS org_id already configured" (`transfer_workos_org_id`
/// re-points).
///
/// Only the admin may call it. `expected_caller_hex` must also match
/// `ctx.sender().to_hex()`; the platform passes the org's STDB identity hex in
/// the body.
#[spacetimedb::reducer]
pub fn set_workos_org_id(
    ctx: &ReducerContext,
    workos_org_id: String,
    expected_caller_hex: String,
) -> Result<(), String> {
    if workos_org_id.is_empty() {
        return Err("workos_org_id cannot be empty".to_string());
    }
    if expected_caller_hex.is_empty() {
        return Err("expected_caller_hex cannot be empty".to_string());
    }
    require_service_caller(ctx)?;

    let caller_hex = ctx.sender().to_hex().to_string();
    let expected_normalized = normalize_identity_hex(&expected_caller_hex);
    let caller_normalized = normalize_identity_hex(&caller_hex);
    if caller_normalized != expected_normalized {
        return Err(format!(
            "caller identity mismatch: expected {}, got {}",
            expected_normalized, caller_normalized
        ));
    }

    let configured = ctx.db.workos_org_config().id().find(0).map(|c| c.workos_org_id);
    if !set_org_id_needed(configured.as_deref(), &workos_org_id)? {
        return Ok(());
    }

    ctx.db.workos_org_config().insert(WorkosOrgConfig {
        id: 0,
        workos_org_id: workos_org_id.clone(),
        configured_at: ctx.timestamp,
    });

    log::info!("[OrgAuth] WorkOS org_id configured: {}", workos_org_id);
    Ok(())
}

/// Re-point this module's WorkOS org gate at a different organization.
///
/// `set_workos_org_id` is deliberately first-call-wins, which makes a
/// re-affiliated database (moved to a NEW org whose users carry a different
/// JWT `org_id`) permanently reject every login of its new org. This is the
/// guarded updater for exactly that move: only the REGISTERED ADMIN SERVICE
/// may call it (the current admin first hands the seat to the destination
/// org's identity with `transfer_org_admin_service`, which then re-points the
/// gate — mirroring shared-auth's `transfer_admin_service` precedent).
/// Idempotent.
#[spacetimedb::reducer]
pub fn transfer_workos_org_id(
    ctx: &ReducerContext,
    new_workos_org_id: String,
) -> Result<(), String> {
    require_service_caller(ctx)?;

    if new_workos_org_id.is_empty() {
        return Err("new_workos_org_id cannot be empty".to_string());
    }

    let Some(existing) = ctx.db.workos_org_config().id().find(0) else {
        return Err(
            "WorkOS org_id not configured yet — use set_workos_org_id for first configuration"
                .to_string(),
        );
    };

    if existing.workos_org_id == new_workos_org_id {
        return Ok(());
    }

    log::info!(
        "[OrgAuth] WorkOS org_id transferred: {} -> {}",
        existing.workos_org_id,
        new_workos_org_id
    );
    ctx.db.workos_org_config().id().update(WorkosOrgConfig {
        workos_org_id: new_workos_org_id,
        ..existing
    });
    Ok(())
}

/// Normalize an identity hex string for comparison: trim whitespace, strip an
/// optional `0x`/`0X` prefix, lowercase. Hex-validity is the caller's
/// responsibility — in practice every callsite passes `Identity::to_hex()`
/// output, which is already canonical.
fn normalize_identity_hex(s: &str) -> String {
    let trimmed = s.trim();
    let stripped = trimmed
        .strip_prefix("0x")
        .or_else(|| trimmed.strip_prefix("0X"))
        .unwrap_or(trimmed);
    stripped.to_ascii_lowercase()
}

/// `set_workos_org_id`'s decision: `Ok(true)` = store `requested`, `Ok(false)` =
/// it is stored already (a no-op). Another org's id keeps the old refusal text,
/// which callers match on.
fn set_org_id_needed(configured: Option<&str>, requested: &str) -> Result<bool, String> {
    match configured {
        None => Ok(true),
        Some(c) if c == requested => Ok(false),
        Some(_) => Err("WorkOS org_id already configured".to_string()),
    }
}

#[cfg(test)]
mod tests {
    use super::{admission, may_take_seat, normalize_identity_hex, set_org_id_needed, Admission, Identity, SenderTokenKind};

    /// The hourly push re-sends the org's own id: that is a no-op, not an error
    /// (each error was an HTTP 530 and an ERROR line on the server). Another
    /// org's id is still refused: first-call-wins, re-pointing is
    /// `transfer_workos_org_id`'s job.
    #[test]
    fn set_workos_org_id_is_a_no_op_for_the_same_org_and_refuses_another() {
        assert_eq!(set_org_id_needed(None, ORG), Ok(true));
        assert_eq!(set_org_id_needed(Some(ORG), ORG), Ok(false));
        assert_eq!(set_org_id_needed(Some(ORG), "org_B"), Err("WorkOS org_id already configured".to_string()));
    }

    const ORG: &str = "org_A";

    #[test]
    fn who_may_take_the_admin_seat() {
        let id = |n: u8| Identity::from_byte_array([n; 32]);
        let (admin, caller) = (id(1), id(2));

        // The admin re-registers (token rotation, the hourly sync, Bootstrap).
        assert_eq!(may_take_seat(Some(admin), admin), Ok(()));
        // Anyone else is refused, whoever minted their token: a held seat
        // moves only by `transfer_org_admin_service`.
        assert!(may_take_seat(Some(admin), caller).is_err());
        // An empty seat is taken by nobody; only `init` seeds one.
        assert!(may_take_seat(None, caller).is_err());
    }

    /// Every caller class, against a seated and an unseated database, with
    /// the org configured, unconfigured, and as a module user or the admin.
    /// An unseated database admits no one but a module user.
    #[test]
    fn admission_by_caller_class() {
        use serde_json::json;
        use SenderTokenKind::*;
        let id = |n: u8| Identity::from_byte_array([n; 32]);
        let (admin, this_db, other_db, platform, forger) = (id(1), id(2), id(3), id(4), id(5));
        let hex = |i: Identity| i.to_hex().to_string();

        // (caller class, token kind, claims, admitted when seated). Unseated: never.
        let cases = [
            ("WorkOS, matching org_id", Workos, Some(json!({"org_id": ORG})), true),
            ("WorkOS, other org_id", Workos, Some(json!({"org_id": "org_B"})), false),
            ("WorkOS, no org_id", Workos, Some(json!({})), false),
            ("WorkOS carrying created_by", Workos,
                Some(json!({"org_id": ORG, "created_by": hex(admin)})), false),
            ("self-minted token_type service", SelfSigned,
                Some(json!({"token_type": "service", "created_by": hex(forger)})), false),
            ("self-minted org_service", SelfSigned,
                Some(json!({"token_type": "org_service", "created_by": hex(forger)})), false),
            ("self-minted, no org_id", SelfSigned,
                Some(json!({"created_by": hex(forger)})), false),
            ("self-minted matching org_id", SelfSigned,
                Some(json!({"org_id": ORG, "created_by": hex(forger)})), false),
            ("self-minted other org_id", SelfSigned,
                Some(json!({"org_id": "org_B", "created_by": hex(forger)})), false),
            ("self-minted asset:upload scope", SelfSigned,
                Some(json!({"scope": "asset:upload", "created_by": hex(forger)})), false),
            ("self-signed, no created_by", SelfSigned,
                Some(json!({"token_type": "service"})), false),
            ("org-minted service", SelfSigned, Some(json!({"org_id": ORG, "token_type": "service",
                "scope": "asset:upload", "created_by": hex(admin)})), true),
            ("org-minted, slug org_id", SelfSigned, Some(json!({"org_id": "acme",
                "token_type": "service", "created_by": hex(admin)})), true),
            ("org-minted, 0x created_by", SelfSigned,
                Some(json!({"created_by": format!("0x{}", hex(admin))})), true),
            ("org-minted, scoped to this db", SelfSigned, Some(json!({"db": "acme-mp",
                "db_identity": format!("0x{}", hex(this_db)), "scope": "read",
                "created_by": hex(admin)})), true),
            ("org-minted, scoped to another db", SelfSigned, Some(json!({"db": "acme-p-core",
                "db_identity": hex(other_db), "scope": "temporal:read",
                "created_by": hex(admin)})), false),
            ("org-minted, db without db_identity", SelfSigned,
                Some(json!({"db": "acme-mp", "created_by": hex(admin)})), false),
            ("org-minted, junk db_identity", SelfSigned,
                Some(json!({"db_identity": "nope", "created_by": hex(admin)})), false),
            ("platform-minted, matching org_id", SelfSigned, Some(json!({"org_id": ORG,
                "token_type": "service", "scope": "mp:offload", "created_by": hex(platform)})),
                false),
            ("other issuer, matching org_id", Other, Some(json!({"org_id": ORG})), false),
            ("other issuer, no org_id", Other, Some(json!({})), false),
            ("other issuer, token_type service", Other,
                Some(json!({"token_type": "service", "org_id": "org_B"})), false),
            ("no JWT", NoToken, None, false),
            ("unparseable JWT", SelfSigned, None, false),
        ];

        for (class, kind, claims, seated_ok) in &cases {
            for (seat, want) in [(Some(admin), *seated_ok), (None, false)] {
                let check = |workos_org_id, is_module_user, is_admin| {
                    admission(&Admission {
                        is_module_user,
                        is_admin,
                        admin: seat,
                        workos_org_id,
                        this_db,
                        kind: *kind,
                        claims: claims.as_ref(),
                    })
                };
                let mode = if seat.is_some() { "seated" } else { "unseated" };

                let got = check(Some(ORG), false, false);
                assert_eq!(got.is_ok(), want, "{class} ({mode}): {got:?}");
                if let Err(e) = &got {
                    assert!(e.starts_with("Connection rejected"), "{class} ({mode}): {e}");
                }
                // Before `set_workos_org_id` no database admits anyone but a
                // module user or the admin.
                let unconfigured = check(None, false, false);
                assert!(unconfigured.is_err(), "{class} ({mode}), unconfigured");
                for org in [Some(ORG), None] {
                    assert!(check(org, true, false).is_ok(), "{class} ({mode}), module user");
                    if seat.is_some() {
                        assert!(check(org, false, true).is_ok(), "{class} ({mode}), admin");
                    }
                }
            }
        }
    }

    #[test]
    fn an_unseated_database_admits_only_module_users() {
        use serde_json::json;
        use SenderTokenKind::*;
        let id = |n: u8| Identity::from_byte_array([n; 32]);
        let claims = [
            (Workos, Some(json!({"org_id": ORG}))),
            (SelfSigned, Some(json!({"token_type": "service", "org_id": ORG, "created_by": id(5).to_hex().to_string()}))),
            (SelfSigned, Some(json!({"created_by": id(5).to_hex().to_string()}))),
            (NoToken, None),
        ];
        for (kind, c) in &claims {
            for (workos_org_id, is_module_user) in [(Some(ORG), false), (None, false), (Some(ORG), true)] {
                let got = admission(&Admission {
                    is_module_user,
                    is_admin: false,
                    admin: None,
                    workos_org_id,
                    this_db: id(2),
                    kind: *kind,
                    claims: c.as_ref(),
                });
                assert_eq!(got.is_ok(), is_module_user, "{kind:?} {c:?} config={workos_org_id:?}: {got:?}");
            }
        }
    }

    #[test]
    fn trim_then_strip_then_lowercase() {
        for (input, want) in [
            // Canonical hex passes unchanged.
            ("abcdef0123456789", "abcdef0123456789"),
            ("ABCDEF0123456789", "abcdef0123456789"),
            // The only row of the lowercase `0x` arm; the other prefixed rows use `0X`.
            ("0xabcdef0123456789", "abcdef0123456789"),
            ("0XABCDEF0123456789", "abcdef0123456789"),
            ("  abcdef0123456789  ", "abcdef0123456789"),
            ("  0XAbCdEf01  ", "abcdef01"),
        ] {
            assert_eq!(normalize_identity_hex(input), want, "{input:?}");
        }
    }

    #[test]
    fn empty_stays_empty() {
        assert_eq!(normalize_identity_hex(""), "");
        assert_eq!(normalize_identity_hex("   "), "");
    }

    #[test]
    fn caller_match_canonical_to_hex_output() {
        // What the production code actually compares: ctx.sender().to_hex()
        // (no 0x, lowercase, no whitespace) against caller-supplied hex
        // that may have any combination of those.
        let canonical = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
        let user_supplied = "  0X0123456789ABCDEF0123456789abcdef0123456789ABCDEF0123456789abcdef  ";
        assert_eq!(
            normalize_identity_hex(canonical),
            normalize_identity_hex(user_supplied)
        );
    }
}

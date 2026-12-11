# shared-org-auth

Connection gate and Reader/Writer RBAC for TurboTwin org-level SpacetimeDB modules.

## Purpose

The server does not gate connections to a database: any authenticated identity
can open one, and HTTP `/call` runs `client_connected` before the reducer. So
the module's `client_connected` is the only gate, and `verify_org_membership`
is what it calls.

On a self-signed token (issuer `localhost`) the server sets `created_by` to
the minter's identity. The other claims come from the minter, so the gate
trusts `created_by` alone.

## Tables

| Table | Visibility | Fields | Description |
|-------|-----------|--------|-------------|
| `workos_org_config` | Private | `id` (PK, singleton=0), `workos_org_id`, `configured_at` | The WorkOS org whose members may connect |
| `org_module_service_config` | Private | `id` (PK, singleton=0), `admin_identity` | The admin seat |
| `org_module_admin_lineage` | Private | `id` (PK, singleton=0), `minted_by` | `created_by` of the admin's token, recorded for audits; the seat rule does not read it |
| `org_module_user` | Public | `identity` (PK), `role` | Identities the admin registered, with their `OrgModuleRole` |

## `verify_org_membership(ctx) -> Result<(), String>`

Every rejection message starts with `Connection rejected`.

1. A known `org_module_user`, or the admin itself: allowed.
2. No admin seat, no JWT, no `workos_org_config` yet, or an unparseable JWT:
   rejected.
3. Self-signed token: allowed only if `created_by` is the admin identity and
   the token is not scoped to another database (`db_identity`, when present,
   must name this database; `db` without `db_identity` is refused).
   `token_type`, `org_id` and `scope` never admit.
4. WorkOS token: allowed only if `org_id` matches `workos_org_config` and the
   token carries no `created_by`.
5. Any other issuer: rejected.

A database with no admin seat admits no one but its `org_module_user` rows
(logged as a warning). A seat is seeded only at `init`, so a module must call
`seed_admin_on_init` there; a database published without it must be published
again with `--clear` (or as a new database) once it does.

## Reducers

| Reducer | Access | Description |
|---------|--------|-------------|
| `set_workos_org_id(workos_org_id, expected_caller_hex)` | Admin; first call wins | Set the WorkOS org. `expected_caller_hex` must equal the caller's identity. Rejects if already configured. |
| `transfer_workos_org_id(new_workos_org_id)` | Admin | Re-point the gate at another WorkOS org (a database moved to a new org). |
| `register_org_admin_service` | Self-signed / tokenless | Re-register the current admin (a no-op that records its token's minter); refused for anyone else, and on a database with no seat. A held seat moves only by `transfer_org_admin_service`. |
| `transfer_org_admin_service(new_identity)` | Admin | Hand the seat to another identity: the only way a held seat moves. |
| `set_org_module_user_role(target_identity, role)` | Admin | Create or update an `org_module_user`. |
| `remove_org_module_user(target_identity)` | Admin | Delete an `org_module_user`. |

## Helper functions

| Function | Description |
|----------|-------------|
| `verify_org_membership(ctx)` | The connection gate (above) |
| `seed_admin_on_init(ctx)` | Seat the database owner if no seat exists. Call from a lifecycle `#[spacetimedb::reducer(init)]`: every module that uses `verify_org_membership` needs it, because a database with no seat admits only its module users. Only `transfer_org_admin_service` moves the seat afterwards. A Server Module calls it too: it is published with its own Server Module token, and Bootstrap (and the org's hourly re-run of it) hands the seat to the org identity. |
| `caller_minted_by_admin(ctx)` | `true` iff the caller's token is self-signed and `created_by` is the admin. Use it before trusting a claim such as `scope`. |
| `is_service_caller(ctx)` / `require_service_caller(ctx)` | Test / gate on the admin identity |
| `get_user_role(ctx, identity)` | `Option<OrgModuleRole>` for the given identity |
| `is_reader(ctx)` | `true` if the caller has any role |

`OrgModuleRole` is `Reader` (0, subscribe and read) or `Writer` (1, also call
reducers that modify state).

## Modules using shared-org-auth

| Module | Database pattern |
|--------|-----------------|
| Multiplayer | `{org}-mp` |
| Asset | `{org}-assets` |
| Agent Memory | `{org}-agents` |
| Server Modules | customer-named |

Each calls `verify_org_membership(ctx)` from `client_connected`.

## Provisioning

The platform publishes each org-level module with the org's own token, so the
owner, and the seat seeded at `init`, is the org identity. It then calls
`set_workos_org_id` with that token. From then on humans need a WorkOS token
for that org, and services need a token the org identity minted.

A customer Server Module is published with its own token (or the org token),
so its `init` seats that publisher. Bootstrap then makes the org identity hold
the seat: it calls `register_org_admin_service` as the org, and only when that
fails, `transfer_org_admin_service(<org identity>)` as the module and
`register_org_admin_service` as the org again. A refusal stops the run before
any configuration; otherwise it calls `set_workos_org_id` as the org. The org
runs Bootstrap again every hour on each Server Module it has not revoked, so a
seated database with no `workos_org_config` (which refuses every WorkOS user)
is configured within the hour. The hourly run fills an empty configuration
only and never re-points one.

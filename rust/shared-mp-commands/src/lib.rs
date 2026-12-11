//! Shared multiplayer command vocabulary for TurboTwin SpacetimeDB modules.
//!
//! These are the types that describe a player/agent command: which action to
//! perform (`CommandType`) and, for the commands that reference a place, what
//! to target (`CommandTarget` / `CommandLocation`), plus the parameters of an
//! effect (`EffectParam`).
//!
//! They live in this standalone crate (not inside the multiplayer module) so a
//! customer module can speak the exact same command vocabulary. Concretely, a
//! customer module's `script_action` storage can mirror the multiplayer module's
//! `PlayerCommandEvent` field-for-field, so an onboarding agent forwards a
//! stored command to the matching `cmd_*` reducer with no translation step.
//!
//! `SpacetimeType` is structural, so both modules independently emit a
//! byte-identical wire shape from these definitions: a single source of truth.
//!
//! ## Additive growth
//!
//! `CommandType` is intentionally an all-unit enum (the per-command arguments
//! live in flat optional columns on the consuming table, not inside the enum).
//! Appending a unit variant keeps the enum's layout size/alignment unchanged, so
//! it is an additive, non-breaking schema change for any table that stores a
//! `CommandType` column. Keep new variants at the end.

use spacetimedb::SpacetimeType;

/// Type of player command sent via the event channel.
#[derive(SpacetimeType, Clone, Copy, Debug, PartialEq, Eq)]
pub enum CommandType {
    HighlightTwin,
    HighlightGeo,
    FlyToTwin,
    FlyToLocation,
    LookAtTwin,
    LookAtLocation,
    FlyAndLookAt,
    OrbitTwin,
    FollowTwin,
    StopCamera,
    SelectTwins,
    ClearSelection,
    SetTransparency,
    /// Fly the camera smoothly through an ordered list of waypoints (a spline
    /// fly-through). The waypoints live in the consuming table's `path` column
    /// (a `Vec<CommandLocation>`); `latitude`/`longitude`/`altitude` mirror the
    /// first waypoint so a client that ignores `path` still flies to the start.
    FlyAlongPath,
    /// Switch the trainee's camera navigation mode. The mode string lives in the
    /// consuming table's `camera_mode` column (`freeFly` / `orbit` / `walk`);
    /// the client maps it to its own camera modes. Sets the mode the trainee is
    /// in whenever input control is theirs — the orientation step lock still
    /// governs WHEN they have control.
    SetCameraMode,
    /// Turn ON the relationship-line visuals for the twins in `twin_ids` (empty =
    /// every twin in the scene). A command pair with `HideRelationships`, like
    /// `SelectTwins` / `ClearSelection`. No extra columns — reuses `twin_ids`.
    ShowRelationships,
    /// Turn OFF the relationship-line visuals for the twins in `twin_ids` (empty =
    /// all). The off half of the `ShowRelationships` pair.
    HideRelationships,
    /// Show an info panel for a single twin: a chosen set of its property and
    /// telemetry names. Property names ride the consuming table's `property_names`
    /// column; telemetry names ride its `telemetry_names` column. One twin
    /// (`twin_ids[0]`); the client renders the live values for those names.
    ShowTwinInfo,
    /// Play a one-shot effect the app defines (a dust burst, a sound, a camera
    /// shake). The effect's name rides the consuming table's `effect_name`
    /// column and is the effect's id; numeric parameters ride `effect_params`.
    /// Where it plays: `latitude`/`longitude`/`altitude`, or the one twin in
    /// `twin_ids`, or neither. `message` is a caption. No duration, no stop.
    PlayEffect,
}

/// One numeric parameter of a `PlayEffect` command, by name. The client passes
/// it to the effect's parameter of the same name and ignores names it does not
/// know.
#[derive(SpacetimeType, Clone, Debug, PartialEq)]
pub struct EffectParam {
    pub name: String,
    pub value: f32,
}

/// Geo-coordinate payload for CommandTarget::Location.
#[derive(SpacetimeType, Clone, Debug, PartialEq)]
pub struct CommandLocation {
    pub latitude: f64,
    pub longitude: f64,
    pub altitude: Option<f64>,
}

/// Target for commands that reference either a twin or a geo-coordinate.
#[derive(SpacetimeType, Clone, Debug, PartialEq)]
pub enum CommandTarget {
    /// Reference a twin by ID.
    Twin(String),
    /// Reference a WGS84 geo-coordinate.
    Location(CommandLocation),
}

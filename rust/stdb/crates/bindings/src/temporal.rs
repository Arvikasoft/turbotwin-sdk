//! Types and utilities for reading historical table state in [procedures](crate::procedure).
//!
//! Access a [`TemporalClient`] via [`crate::ProcedureContext::temporal`].
//!
//! The temporal host calls run under module authority BY DESIGN — there are no
//! per-caller gates on them. The procedure body IS the gate: check
//! [`sender`](crate::ProcedureContext::sender) against the module's own tables
//! before querying, and shape/filter what you return. For [`TemporalClient::window`],
//! the choice of event-time column is procedure policy too: a procedure should
//! allow exactly the column(s) it curates and refuse everything else in its body.
//!
//! **Only procedures can call the temporal ABI — reducers can NEVER.** Every other
//! WASM instance kind links the temporal imports as stubs that trap when called:
//! temporal reads are non-deterministic across replicas and replay, and reducers
//! must stay deterministic.
//!
//! A procedure can also authorize *replay sessions*: declare [`ReplayGrant`] as the
//! procedure's return type, and a client may name that procedure when starting a
//! replay session. The host invokes it with the session caller as
//! [`sender`](crate::ProcedureContext::sender); the returned grant bounds the
//! session to one table and an inclusive time window (any procedure failure denies
//! the session). See [`ReplayGrant`] for details.

use crate::rt::read_bytes_source_as;
use spacetimedb_lib::de::DeserializeOwned;
use spacetimedb_lib::Timestamp;

pub use spacetimedb_lib::ReplayGrant;

/// Allows reading historical table state via [`TemporalClient::as_of`]
/// and [`TemporalClient::window`].
///
/// Access a `TemporalClient` from within [procedures](crate::procedure)
/// via [`ProcedureContext::temporal`](crate::ProcedureContext::temporal).
#[non_exhaustive]
pub struct TemporalClient {}

impl TemporalClient {
    /// Read the full state of the table named `table_name` as it was at `as_of`.
    ///
    /// Returns `(effective, rows)`, where `effective` is the timestamp actually
    /// answered (clamped to the latest available commit if `as_of` is in the future),
    /// and `rows` is every row of the table at that time, decoded as `Row`.
    /// `Row` must match the table's *current* row type; rows written under older
    /// schema epochs are widened by the host before being returned.
    ///
    /// A result over the server's temporal row budget (1M rows) is an error, not cut rows.
    ///
    /// # Example
    ///
    /// ```no_run
    /// # use spacetimedb::{procedure, ProcedureContext, Timestamp};
    /// # #[derive(spacetimedb::SpacetimeType)]
    /// # struct Reading { sensor: u32, value: f64 }
    /// # #[procedure]
    /// # fn history(ctx: &mut ProcedureContext, at: Timestamp) {
    /// // The procedure body is the permission gate: check `ctx.sender()` first!
    /// match ctx.temporal().as_of::<Reading>("reading", at) {
    ///     Ok((effective, rows)) => log::info!("{} rows as of {effective}", rows.len()),
    ///     Err(err) => log::error!("temporal query failed: {err}"),
    /// }
    /// # }
    /// ```
    pub fn as_of<Row: DeserializeOwned + 'static>(
        &self,
        table_name: &str,
        as_of: Timestamp,
    ) -> Result<(Timestamp, Vec<Row>), Error> {
        match spacetimedb_bindings_sys::procedure::temporal_as_of(table_name, as_of.to_micros_since_unix_epoch()) {
            Ok((effective_source, rows_source)) => {
                let effective_micros = read_bytes_source_as::<u64>(effective_source);
                let rows = read_bytes_source_as::<Vec<Row>>(rows_source);
                Ok((Timestamp::from_micros_since_unix_epoch(effective_micros as i64), rows))
            }
            Err(err_source) => {
                let message = read_bytes_source_as::<String>(err_source);
                Err(Error { message })
            }
        }
    }

    /// Read a window `[ts_min, ts_max]` of the history of the table named `table_name`.
    ///
    /// `for_col` of `None` windows over system time (the commit timestamps);
    /// `Some(col)` windows over the event-time column `col` of the table.
    /// An unknown column fails the query (fail closed). Which columns a procedure
    /// exposes is PROCEDURE POLICY — check the requested column in the procedure
    /// body before calling this.
    ///
    /// `mode` selects how rows resolve within the window: [`WindowMode::Sample`]
    /// reconstructs the full table state at `n` evenly spaced points,
    /// [`WindowMode::All`] returns every discrete version change in the window.
    ///
    /// Returns `(timestamp, row)` pairs, one per returned row, where `timestamp`
    /// is the system time (or event time for `Some(col)`) that row resolved at.
    /// Semantics are identical to the raw temporal SQL lane's `SAMPLE`/`ALL`/
    /// `FOR <col>` — including its caveats: event-time windows are epoch-blind
    /// and trust the column to be monotone.
    ///
    /// A result over the server's temporal row budget (1M rows) is an error, not cut rows.
    pub fn window<Row: DeserializeOwned + 'static>(
        &self,
        table_name: &str,
        for_col: Option<&str>,
        ts_min: Timestamp,
        ts_max: Timestamp,
        mode: WindowMode,
    ) -> Result<Vec<(Timestamp, Row)>, Error> {
        let (mode_raw, sample_points) = match mode {
            WindowMode::All => (0, 0),
            WindowMode::Sample(n) => (1, n),
        };
        match spacetimedb_bindings_sys::procedure::temporal_window(
            table_name,
            for_col,
            ts_min.to_micros_since_unix_epoch(),
            ts_max.to_micros_since_unix_epoch(),
            mode_raw,
            sample_points,
        ) {
            Ok((timestamps_source, rows_source)) => {
                let timestamps = read_bytes_source_as::<Vec<i64>>(timestamps_source);
                let rows = read_bytes_source_as::<Vec<Row>>(rows_source);
                // The host writes one timestamp per row; a mismatch is host corruption.
                assert_eq!(
                    timestamps.len(),
                    rows.len(),
                    "temporal window returned mismatched timestamp/row counts"
                );
                Ok(timestamps
                    .into_iter()
                    .map(Timestamp::from_micros_since_unix_epoch)
                    .zip(rows)
                    .collect())
            }
            Err(err_source) => {
                let message = read_bytes_source_as::<String>(err_source);
                Err(Error { message })
            }
        }
    }
}

/// How [`TemporalClient::window`] resolves rows within its time range.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum WindowMode {
    /// Reconstruct the full table state at `n` evenly spaced points in the window.
    Sample(u32),
    /// Every discrete version change within the window.
    All,
}

/// An error that may arise from a temporal query.
#[derive(Clone, Debug)]
pub struct Error {
    /// A string message describing the error.
    message: String,
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        let Error { message } = self;
        f.write_str(message)
    }
}

impl std::error::Error for Error {}

// fork: appended at the end of the file, so no line above moves (panic locations are
// in the module wasm bytes).
impl Error {
    /// The history floor F when this error is the retention marker
    /// (`history begins at <F>; this database's retention setting removed the older history`):
    /// the history of the time asked for expired. `None` for every other error.
    pub fn history_floor(&self) -> Option<Timestamp> {
        let (_, floor) = self
            .message
            .strip_suffix("; this database's retention setting removed the older history")?
            .rsplit_once(": history begins at ")?;
        Some(Timestamp::from_micros_since_unix_epoch(floor.parse().ok()?))
    }
}

#[cfg(test)]
mod history_floor_tests {
    use super::*;

    fn err(message: &str) -> Error {
        Error {
            message: message.to_owned(),
        }
    }

    #[test]
    fn the_retention_marker_gives_the_floor() {
        let as_of =
            "AS OF 101000000: history begins at 200000000; this database's retention setting removed the older history";
        assert_eq!(
            err(as_of).history_floor(),
            Some(Timestamp::from_micros_since_unix_epoch(200_000_000))
        );
        let window =
            "BETWEEN 1 AND 2: history begins at 5; this database's retention setting removed the older history";
        assert_eq!(
            err(window).history_floor(),
            Some(Timestamp::from_micros_since_unix_epoch(5))
        );
    }

    #[test]
    fn other_errors_give_no_floor() {
        assert_eq!(err("Table 'x' not found").history_floor(), None);
        assert_eq!(err("AS OF 1: history begins at 5").history_floor(), None);
    }
}

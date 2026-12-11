"""turbotwin.watch — cursor-based polling generator over ``/sql``, a port of
the pattern behind the TurboTwin MCP server's ``poll_table_changes`` tool,
adapted from "diff two snapshots on demand" (a stateless MCP tool call) to a
"live-update generator in a running process" (this package's actual shape),
using a monotonic high-water column instead of a full row-hash snapshot diff
(cheaper: one ``WHERE cursor > last_seen`` query instead of re-fetching and
re-hashing the whole table every poll).

Energy-cap rationale for the interval floor: per-org databases meter energy,
and a tight
``watch()`` loop is a real budget cost, not merely a rate limit some server
enforces on your behalf -- there is no server-side guardrail here, only this
client's own default. Hence: default interval 2s, a hard floor of 1s
regardless of what ``poll=`` asks for, and exponential backoff (doubling,
capped) on ``/sql`` errors so a struggling connection gets hit *less*
often, not hammered every second while it's already failing.

This module intentionally does not import ``turbotwin.client`` (avoids a
needless import-time coupling in either direction): ``watch()`` only calls
``conn.schema`` and ``conn.sql(...)``, so any object exposing that duck-typed
surface works, and ``client.py`` imports this module (not the other way
around) to implement ``Connection.watch()``.
"""
from __future__ import annotations

import time
from typing import Any, Callable, Dict, Iterator, Optional, Protocol

from .exceptions import TurbotwinError

__all__ = ["WatchError", "MIN_POLL_INTERVAL", "DEFAULT_POLL_INTERVAL", "DEFAULT_MAX_BACKOFF", "watch"]

# A tight polling loop is a real energy-budget cost against a per-org
# database (PROJECT-TENANCY energy cap; depleted = dark by design), not just
# a rate limit -- so this floor is enforced unconditionally, independent of
# whatever `poll=` the caller asks for.
MIN_POLL_INTERVAL = 1.0
DEFAULT_POLL_INTERVAL = 2.0
DEFAULT_MAX_BACKOFF = 60.0


class WatchError(TurbotwinError):
    """No usable cursor column could be determined (and none was given
    explicitly), or the named table doesn't exist in the schema."""


class _Watchable(Protocol):
    """Duck-typed subset of ``Connection`` that ``watch()`` needs."""

    @property
    def schema(self) -> Any: ...

    def sql(self, query: str) -> Any: ...


def _default_cursor_column(conn: "_Watchable", table: str) -> str:
    try:
        table_def = conn.schema.table(table)
    except KeyError:
        raise WatchError(f"table {table!r} not found in the module schema; pass cursor=<column name> explicitly.") from None
    if len(table_def.primary_key) == 1 and table_def.primary_key[0] in table_def.sequence_columns:
        return table_def.primary_key[0]
    raise WatchError(
        f"table {table!r} has no single auto_inc primary key to use as a default "
        "high-water cursor. Pass cursor=<column name> explicitly (e.g. a "
        "monotonic timestamp/sequence column)."
    )


def _literal(value: Any) -> str:
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        return repr(value)
    # Best-effort string literal -- watch() targets your own schema's cursor
    # column, not arbitrary user input, so this is not a general SQL escaper.
    return "'" + str(value).replace("'", "''") + "'"


def watch(
    conn: "_Watchable",
    table: str,
    poll: float = DEFAULT_POLL_INTERVAL,
    cursor: Optional[str] = None,
    *,
    max_backoff: float = DEFAULT_MAX_BACKOFF,
    sleeper: Callable[[float], None] = time.sleep,
) -> Iterator[Dict[str, Any]]:
    """Poll ``table`` for rows newer than a high-water mark on ``cursor``,
    yielding each row (decoded to a dict) as it's discovered, oldest first.

    ``cursor`` defaults to the table's single auto_inc primary key; tables
    without one (composite/no PK, or a PK with no backing sequence) must pass
    ``cursor=`` explicitly (e.g. a monotonic ``event_time`` column) -- this
    raises ``WatchError`` up front rather than silently picking an unordered
    column.

    The very first poll fetches every existing row (ordered by ``cursor``
    ascending) as a starting baseline; every poll after that only fetches
    rows past the last-seen cursor value. ``poll`` is the interval between
    polls in seconds -- see the module docstring for why a 1s floor is
    enforced regardless of what's requested here. On a ``/sql`` error the
    generator backs off exponentially (doubling, capped at ``max_backoff``)
    and keeps retrying indefinitely rather than raising -- a transient error
    should not kill a long-running watch loop; a *permanent* one (e.g. a typo'd
    table/column name) will keep erroring and backing off forever, which is
    visible in logs/behavior rather than a silent hang. ``sleeper`` is
    injectable so tests never actually sleep.
    """
    interval = max(poll, MIN_POLL_INTERVAL)
    base_interval = interval
    cursor_column = cursor or _default_cursor_column(conn, table)

    high_water: Optional[Any] = None
    while True:
        try:
            if high_water is None:
                query = f"SELECT * FROM {table} ORDER BY {cursor_column} ASC"
            else:
                query = (
                    f"SELECT * FROM {table} WHERE {cursor_column} > {_literal(high_water)} "
                    f"ORDER BY {cursor_column} ASC"
                )
            rows = conn.sql(query)
        except Exception:
            sleeper(interval)
            interval = min(interval * 2, max_backoff)
            continue

        interval = base_interval  # a successful poll resets backoff
        for row in rows:
            if cursor_column not in row:
                raise WatchError(
                    f"cursor column {cursor_column!r} not present in a row from table {table!r} "
                    f"(got columns {sorted(row)}); pass the right cursor= explicitly."
                )
            high_water = row[cursor_column]
            yield row

        sleeper(interval)

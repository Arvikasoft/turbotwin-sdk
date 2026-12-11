"""Hermetic tests for turbotwin.watch -- a fake `conn` (duck-typed: `.schema`
+ `.sql()`) and an injected `sleeper` so no test ever actually sleeps."""
import unittest

from turbotwin.client import Rows
from turbotwin.schema import ModuleSchema, TableDef
from turbotwin.sats import AlgebraicType, ProductField, ProductType, Typespace
from turbotwin.watch import MIN_POLL_INTERVAL, WatchError, watch


def _table_def(name, columns, pk=(), sequence_columns=frozenset()):
    row_type = ProductType(tuple(ProductField(c, AlgebraicType.u64()) for c in columns))
    return TableDef(name=name, row_type=row_type, primary_key=pk, sequence_columns=sequence_columns)


class _StopTest(BaseException):
    """A deliberately non-`Exception` sentinel: `watch()`'s error-backoff
    handler only catches `Exception`, so raising this from the fake `.sql()`
    lets a test stop an otherwise-infinite `watch()` generator at a known
    point, instead of the generator retrying forever inside a single
    `next()` call (which is what actually happens on a real transient
    error -- see the module docstring's "keeps retrying indefinitely"
    contract, and `BackoffTests` below for testing THAT behavior over a
    bounded number of cycles)."""


class _FakeConn:
    """`.sql()` pops one pre-programmed Rows-or-exception per call, in order."""

    def __init__(self, schema, responses):
        self.schema = schema
        self._responses = list(responses)
        self.queries = []

    def sql(self, query):
        self.queries.append(query)
        item = self._responses.pop(0)
        if isinstance(item, BaseException):
            raise item
        return item


def _rows(dicts, columns=None):
    cols = columns or (list(dicts[0].keys()) if dicts else [])
    return Rows(list(dicts), cols, [])


class _Sleeper:
    def __init__(self):
        self.calls = []

    def __call__(self, seconds):
        self.calls.append(seconds)


class DefaultCursorTests(unittest.TestCase):
    def test_single_auto_inc_pk_used_by_default(self):
        schema = ModuleSchema(
            version=10,
            typespace=Typespace(()),
            tables={"events": _table_def("events", ["id", "value"], pk=("id",), sequence_columns=frozenset({"id"}))},
        )
        conn = _FakeConn(schema, [_rows([{"id": 1, "value": 10}])])
        sleeper = _Sleeper()
        gen = watch(conn, "events", sleeper=sleeper)
        first = next(gen)
        self.assertEqual(first, {"id": 1, "value": 10})
        self.assertEqual(conn.queries[0], "SELECT * FROM events ORDER BY id ASC")

    def test_pk_without_sequence_requires_explicit_cursor(self):
        schema = ModuleSchema(
            version=10,
            typespace=Typespace(()),
            tables={"widgets": _table_def("widgets", ["id", "value"], pk=("id",))},  # no sequence_columns
        )
        conn = _FakeConn(schema, [])
        with self.assertRaises(WatchError):
            next(watch(conn, "widgets", sleeper=_Sleeper()))

    def test_unknown_table_raises_watch_error(self):
        schema = ModuleSchema(version=10, typespace=Typespace(()), tables={})
        conn = _FakeConn(schema, [])
        with self.assertRaises(WatchError):
            next(watch(conn, "nope", sleeper=_Sleeper()))

    def test_explicit_cursor_bypasses_default_lookup_entirely(self):
        schema = ModuleSchema(version=10, typespace=Typespace(()), tables={})  # table not even in schema
        conn = _FakeConn(schema, [_rows([{"event_time": 5, "v": 1}])])
        gen = watch(conn, "telemetry", cursor="event_time", sleeper=_Sleeper())
        first = next(gen)
        self.assertEqual(first["event_time"], 5)
        self.assertEqual(conn.queries[0], "SELECT * FROM telemetry ORDER BY event_time ASC")


class PollLoopTests(unittest.TestCase):
    def _schema(self):
        return ModuleSchema(
            version=10,
            typespace=Typespace(()),
            tables={"events": _table_def("events", ["id", "value"], pk=("id",), sequence_columns=frozenset({"id"}))},
        )

    def test_baseline_then_high_water_query(self):
        conn = _FakeConn(
            self._schema(),
            [
                _rows([{"id": 1, "value": 10}, {"id": 2, "value": 20}]),
                _rows([{"id": 3, "value": 30}]),
            ],
        )
        sleeper = _Sleeper()
        gen = watch(conn, "events", sleeper=sleeper)
        seen = [next(gen), next(gen), next(gen)]
        self.assertEqual(seen, [{"id": 1, "value": 10}, {"id": 2, "value": 20}, {"id": 3, "value": 30}])
        self.assertEqual(conn.queries[0], "SELECT * FROM events ORDER BY id ASC")
        self.assertEqual(conn.queries[1], "SELECT * FROM events WHERE id > 2 ORDER BY id ASC")

    def test_poll_interval_floor_enforced(self):
        # poll=0.1 is below MIN_POLL_INTERVAL; the empty first batch yields no
        # rows, so the only observable effect is the sleep between polls.
        conn = _FakeConn(self._schema(), [_rows([]), _StopTest()])
        sleeper = _Sleeper()
        gen = watch(conn, "events", poll=0.1, sleeper=sleeper)
        with self.assertRaises(_StopTest):
            next(gen)
        self.assertEqual(sleeper.calls, [MIN_POLL_INTERVAL])

    def test_string_cursor_value_is_quoted_and_escaped(self):
        schema = ModuleSchema(
            version=10,
            typespace=Typespace(()),
            tables={"logs": _table_def("logs", ["ts", "msg"])},
        )
        conn = _FakeConn(
            schema,
            [
                Rows([{"ts": "2026-01-01T00:00:00'x", "msg": "hi"}], ["ts", "msg"], []),
                _StopTest(),
            ],
        )
        sleeper = _Sleeper()
        gen = watch(conn, "logs", cursor="ts", sleeper=sleeper)
        first = next(gen)
        self.assertEqual(first["ts"], "2026-01-01T00:00:00'x")
        with self.assertRaises(_StopTest):
            next(gen)
        # The quote in the row value is doubled, so row data cannot end the literal.
        self.assertEqual(conn.queries[1], "SELECT * FROM logs WHERE ts > '2026-01-01T00:00:00''x' ORDER BY ts ASC")

    def test_missing_cursor_column_in_row_raises(self):
        schema = ModuleSchema(
            version=10,
            typespace=Typespace(()),
            tables={"events": _table_def("events", ["id", "value"], pk=("id",), sequence_columns=frozenset({"id"}))},
        )
        conn = _FakeConn(schema, [Rows([{"other": 1}], ["other"], [])])
        with self.assertRaises(WatchError):
            next(watch(conn, "events", sleeper=_Sleeper()))


class BackoffTests(unittest.TestCase):
    def _schema(self):
        return ModuleSchema(
            version=10,
            typespace=Typespace(()),
            tables={"events": _table_def("events", ["id"], pk=("id",), sequence_columns=frozenset({"id"}))},
        )

    def test_exponential_backoff_on_repeated_errors_capped_at_max_backoff(self):
        conn = _FakeConn(
            self._schema(),
            [
                RuntimeError("boom1"),
                RuntimeError("boom2"),
                RuntimeError("boom3"),
                _rows([{"id": 1}]),
            ],
        )
        sleeper = _Sleeper()
        gen = watch(conn, "events", poll=2.0, max_backoff=6.0, sleeper=sleeper)
        first = next(gen)
        self.assertEqual(first, {"id": 1})
        # 2.0 -> 4.0 -> 6.0 (capped: doubling would be 8.0 uncapped). The
        # generator suspends at `yield` on the row that finally succeeds, so
        # the *next* (post-batch) sleep isn't observed until a second
        # next(gen) call -- not asserted here, see the reset test below.
        self.assertEqual(sleeper.calls, [2.0, 4.0, 6.0])

    def test_backoff_resets_to_base_interval_after_a_success(self):
        conn = _FakeConn(
            self._schema(),
            [
                RuntimeError("boom"),
                _rows([{"id": 1}]),
                RuntimeError("boom again"),
                _rows([{"id": 2}]),
            ],
        )
        sleeper = _Sleeper()
        gen = watch(conn, "events", poll=2.0, sleeper=sleeper)
        self.assertEqual(next(gen), {"id": 1})
        # One error backoff sleep(2.0) happened before the first success.
        self.assertEqual(sleeper.calls, [2.0])
        self.assertEqual(next(gen), {"id": 2})
        # Resuming after the first yield: the post-batch sleep uses the
        # already-reset base interval (2.0, not a stale backoff value), then
        # the second error's backoff sleep is *also* 2.0 -- proving the
        # backoff multiplier was reset by the intervening success rather than
        # continuing to climb (4.0 -> 8.0) across it.
        self.assertEqual(sleeper.calls, [2.0, 2.0, 2.0])


if __name__ == "__main__":
    unittest.main()

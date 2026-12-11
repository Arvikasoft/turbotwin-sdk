"""turbotwin.sats — the SATS JSON codec.

SpacetimeDB's HTTP API speaks "SATS JSON": a JSON encoding of the Algebraic
Type System (SATS) values used throughout SpacetimeDB (reducer/procedure
arguments, `/sql` rows, `/schema` type descriptions). SATS JSON is **not
self-describing** — the same JSON shape (e.g. a bare `5`, or `{"x": 1}`) means
different things depending on the *declared* `AlgebraicType`. This module is
therefore a small recursive interpreter over an `AlgebraicType` (optionally
resolved through a `Typespace`, for `Ref`-indirected / recursive types), not a
`json.dumps` wrapper.

Ground truth (the SpacetimeDB source, paths relative to its repository):
  - `crates/sats/src/ser/serde.rs` — value -> JSON encode rules.
  - `crates/sats/src/de/serde.rs` — JSON -> value decode rules (in
    particular `VariantVisitor`, ~line 291-315: a sum's variant key may be a
    name, a `u8` tag, or a stringified `u8` tag).
  - `crates/sats/src/sum_type.rs`, `product_type.rs` — the `some`/`none`
    option tags and the magic `__identity__` / `__connection_id__` /
    `__timestamp_micros_since_unix_epoch__` / `__time_duration_micros__`
    newtype-product tags used to recognize the "special" wrapper types.
  - `crates/lib/src/scheduler.rs` — `ScheduleAt = { Interval(TimeDuration)
    | Time(Timestamp) }` (note: PascalCase tags, unlike `Option`'s lowercase
    `some`/`none` — verified in `sum_type.rs`'s `SCHEDULE_AT_*_TAG` consts).
  - `crates/lib/src/db/raw_def/v10.rs` (+ `sats/src/algebraic_type.rs`,
    `product_type.rs`, `sum_type.rs`, `array_type.rs`) — the shape of
    `AlgebraicType`/`ProductType`/`SumType`/`Typespace` that `/schema` (V10)
    describes a module with. `schema.py` parses that wire format into the
    small type-model classes below.

Design notes (decisions made while porting, not literally spelled out in any
one source file):

  - **Sum decode** accepts three key forms per `de/serde.rs`'s `VariantVisitor`
    (name / int tag / stringified int tag) *and* a 2-element positional
    `[tag_or_name, value]` sequence. The sequence form matters because a bare
    `AlgebraicValue` (e.g. an enum-typed `/sql` column) carries no variant
    *names*, only a numeric tag (`SumValue { tag: u8, .. }` in
    `crates/sats/src/sum_value.rs`) — so raw query results serialize sums
    as `[tag, value]`, while a client-authored value (e.g. a reducer argument)
    naturally uses the named `{"variant": value}` form. The codec accepts
    both on decode; the *encoder* always emits the named form when the
    variant has a name (matching how a real Rust enum value serializes).
  - **`Option`** gets bespoke handling (Python `None` <-> `{"some": v}` /
    `{"none": []}`) because Python has no tagged-union type for `None` to
    naturally round-trip through the generic sum path. A bare JSON `null` is
    also accepted on decode as a bonus: `de/serde.rs`'s `EnumVisitor::visit_unit`
    treats `null` as `None` too when the sum `is_option()` — this is not
    load-bearing for anything in this package (the documented wire form is
    `{"none": []}`), but it's free ground-truth-consistent leniency.
  - **`ScheduleAt` needs no bespoke code.** Its two variants' types
    (`TimeDuration`, `Timestamp`) are themselves the special wrapper products,
    which are auto-detected by `product_wrapper_kind()` regardless of where
    they appear in the type tree. So the *generic* custom-sum path already
    produces `{"Interval": timedelta(...)}` / `{"Time": datetime(...)}` for
    free. (This actually also means: a user-defined enum with a `Timestamp`-
    or `TimeDuration`-typed variant gets the same ergonomic treatment, which
    is a feature, not a bug.)
  - **Generic (non-Option) sums** decode to a single-key
    `{"variant_name": decoded_payload}` dict — the closest thing Python has to
    a tagged union without a bespoke class per enum. This is symmetric
    (encode accepts the same shape back) and wire-transparent for a unit
    variant: `{"small": []}` <-> Python `{"small": []}`.
  - **Products** encode named (`{"field": value, ...}`) when every element
    has a name (matching a real Rust struct's `Serialize`), else positional
    (`[value, ...]`) — matching a Rust tuple struct. Decode accepts *either*
    shape regardless of the type's own convention, since both are
    valid on the wire.
  - **`/call` argument lists are positional by HTTP-route convention**, not
    because of the generic product rule above (the outer reducer/procedure
    parameter list is a bare JSON array on the wire even when every parameter
    has a name). `encode_call_args()` is the dedicated helper for that; the
    generic `encode_value()`/`decode_value()` pair is for values (including
    nested struct-typed fields *within* one of those arguments).
  - **Bytes are hex strings.** There is no dedicated "Bytes" `AlgebraicType`;
    `Vec<u8>` / `Box<[u8]>` / `[u8; N]` all specialize their (de)serialize to
    `serialize_bytes`/`deserialize_bytes` (`crates/sats/src/de/impls.rs`
    ~line 198-211), which is hex-string-on-JSON. So `AlgebraicType::Array`
    whose element type is `U8` is treated as bytes, not a JSON array of
    small ints.
  - **Never emit a float for an integer-typed field.** Python's `json.dumps`
    already never emits scientific/decimal notation for a Python `int`, so
    the encoder's whole job here is to make sure the *value* reaching
    `json.dumps` is a Python `int` (and in-range for the declared width) —
    never a `float`, even an integral one like `1e6`.
"""
from __future__ import annotations

import dataclasses
import datetime
import math
from typing import Any, Iterable, Optional, Sequence, Tuple, Union

from .exceptions import TurbotwinError

__all__ = [
    "AlgebraicType",
    "ProductType",
    "ProductField",
    "SumType",
    "SumVariant",
    "Typespace",
    "EMPTY_TYPESPACE",
    "SatsCodecError",
    "Identity",
    "ConnectionId",
    "encode_value",
    "decode_value",
    "encode_call_args",
    "decode_sql_row",
    "product_wrapper_kind",
]


# ---------------------------------------------------------------------------
# Errors
# ---------------------------------------------------------------------------


class SatsCodecError(TurbotwinError):
    """Raised on any encode/decode mismatch. Carries the JSON-ish path to the
    offending value, e.g. ``args[2].pose.rotation.w: expected f32, got str``.
    """

    def __init__(self, path: str, message: str):
        self.path = path
        self.message = message
        super().__init__(f"{path}: {message}")


def _field(path: str, name: str) -> str:
    return f"{path}.{name}"


def _index(path: str, i: int) -> str:
    return f"{path}[{i}]"


def _typename(value: Any) -> str:
    if value is None:
        return "null"
    if isinstance(value, bool):
        return "bool"
    if isinstance(value, int):
        return "int"
    if isinstance(value, float):
        return "float"
    if isinstance(value, str):
        return "str"
    if isinstance(value, (list, tuple)):
        return "array"
    if isinstance(value, dict):
        return "object"
    return type(value).__name__


# ---------------------------------------------------------------------------
# Type model — a small, direct mirror of AlgebraicType/ProductType/SumType
# (crates/sats/src/{algebraic_type,product_type,sum_type,array_type}.rs).
#
# `schema.py` builds these from the live `/schema` response; this module's own
# tests build them by hand.
# ---------------------------------------------------------------------------


@dataclasses.dataclass(frozen=True)
class ProductField:
    """One element of a `ProductType`: an optional name and its type."""

    name: Optional[str]
    type: "AlgebraicType"


@dataclasses.dataclass(frozen=True)
class ProductType:
    elements: Tuple[ProductField, ...] = ()

    @property
    def all_named(self) -> bool:
        """True iff every element has a name (a Rust struct, not a tuple
        struct). Vacuously False for zero elements, matching the unit type's
        positional (`[]`) encoding."""
        return len(self.elements) > 0 and all(e.name is not None for e in self.elements)


@dataclasses.dataclass(frozen=True)
class SumVariant:
    """One variant of a `SumType`: an optional name and its payload type."""

    name: Optional[str]
    type: "AlgebraicType"


@dataclasses.dataclass(frozen=True)
class SumType:
    variants: Tuple[SumVariant, ...] = ()


# Bit width / signedness for each fixed-width integer AlgebraicType kind.
_INT_KINDS = {
    "I8": (True, 8),
    "U8": (False, 8),
    "I16": (True, 16),
    "U16": (False, 16),
    "I32": (True, 32),
    "U32": (False, 32),
    "I64": (True, 64),
    "U64": (False, 64),
    "I128": (True, 128),
    "U128": (False, 128),
    "I256": (True, 256),
    "U256": (False, 256),
}
_FLOAT_KINDS = {"F32", "F64"}


@dataclasses.dataclass(frozen=True)
class AlgebraicType:
    """A minimal tagged union mirroring the Rust `AlgebraicType` enum.

    Constructed via the `AlgebraicType.<kind>()` staticmethods below rather
    than the bare dataclass constructor, e.g. `AlgebraicType.u64()`,
    `AlgebraicType.product([...])`, `AlgebraicType.option(inner)`.
    """

    kind: str
    product: Optional[ProductType] = None
    sum: Optional[SumType] = None
    elem: Optional["AlgebraicType"] = None
    ref: Optional[int] = None

    # -- primitive constructors ---------------------------------------------
    @staticmethod
    def bool() -> "AlgebraicType":
        return AlgebraicType("Bool")

    @staticmethod
    def string() -> "AlgebraicType":
        return AlgebraicType("String")

    @staticmethod
    def i8() -> "AlgebraicType":
        return AlgebraicType("I8")

    @staticmethod
    def u8() -> "AlgebraicType":
        return AlgebraicType("U8")

    @staticmethod
    def i16() -> "AlgebraicType":
        return AlgebraicType("I16")

    @staticmethod
    def u16() -> "AlgebraicType":
        return AlgebraicType("U16")

    @staticmethod
    def i32() -> "AlgebraicType":
        return AlgebraicType("I32")

    @staticmethod
    def u32() -> "AlgebraicType":
        return AlgebraicType("U32")

    @staticmethod
    def i64() -> "AlgebraicType":
        return AlgebraicType("I64")

    @staticmethod
    def u64() -> "AlgebraicType":
        return AlgebraicType("U64")

    @staticmethod
    def i128() -> "AlgebraicType":
        return AlgebraicType("I128")

    @staticmethod
    def u128() -> "AlgebraicType":
        return AlgebraicType("U128")

    @staticmethod
    def i256() -> "AlgebraicType":
        return AlgebraicType("I256")

    @staticmethod
    def u256() -> "AlgebraicType":
        return AlgebraicType("U256")

    @staticmethod
    def f32() -> "AlgebraicType":
        return AlgebraicType("F32")

    @staticmethod
    def f64() -> "AlgebraicType":
        return AlgebraicType("F64")

    # -- compound constructors -----------------------------------------------
    @staticmethod
    def ref(index: int) -> "AlgebraicType":
        return AlgebraicType("Ref", ref=index)

    @staticmethod
    def array(elem: "AlgebraicType") -> "AlgebraicType":
        return AlgebraicType("Array", elem=elem)

    @staticmethod
    def bytes_() -> "AlgebraicType":
        """`Vec<u8>` / `Box<[u8]>` — an `Array` of `U8`, hex-string on the wire."""
        return AlgebraicType.array(AlgebraicType.u8())

    @staticmethod
    def product(fields: Sequence[ProductField]) -> "AlgebraicType":
        return AlgebraicType("Product", product=ProductType(tuple(fields)))

    @staticmethod
    def sum(variants: Sequence[SumVariant]) -> "AlgebraicType":
        return AlgebraicType("Sum", sum=SumType(tuple(variants)))

    @staticmethod
    def unit() -> "AlgebraicType":
        """The zero-element product; encodes as `[]`."""
        return AlgebraicType.product(())

    @staticmethod
    def option(inner: "AlgebraicType") -> "AlgebraicType":
        return AlgebraicType.sum(
            [
                SumVariant(OPTION_SOME_TAG, inner),
                SumVariant(OPTION_NONE_TAG, AlgebraicType.unit()),
            ]
        )

    # -- special wrapper constructors ----------------------------------------
    @staticmethod
    def identity() -> "AlgebraicType":
        return AlgebraicType.product([ProductField(IDENTITY_TAG, AlgebraicType.u256())])

    @staticmethod
    def connection_id() -> "AlgebraicType":
        return AlgebraicType.product([ProductField(CONNECTION_ID_TAG, AlgebraicType.u128())])

    @staticmethod
    def timestamp() -> "AlgebraicType":
        return AlgebraicType.product([ProductField(TIMESTAMP_TAG, AlgebraicType.i64())])

    @staticmethod
    def time_duration() -> "AlgebraicType":
        return AlgebraicType.product([ProductField(TIME_DURATION_TAG, AlgebraicType.i64())])

    @staticmethod
    def schedule_at() -> "AlgebraicType":
        return AlgebraicType.sum(
            [
                SumVariant(SCHEDULE_AT_INTERVAL_TAG, AlgebraicType.time_duration()),
                SumVariant(SCHEDULE_AT_TIME_TAG, AlgebraicType.timestamp()),
            ]
        )

    # -- introspection --------------------------------------------------------
    def is_bytes(self) -> bool:
        return self.kind == "Array" and self.elem is not None and self.elem.kind == "U8"


@dataclasses.dataclass(frozen=True)
class Typespace:
    """An ordered list of `AlgebraicType`s that `AlgebraicType.Ref(i)` indexes
    into — mirrors `crates/sats/src/typespace.rs`'s `Typespace`."""

    types: Tuple[AlgebraicType, ...] = ()

    def resolve(self, ty: AlgebraicType) -> AlgebraicType:
        """Follow a (possibly chained) `Ref` to its underlying type."""
        seen = set()
        while ty.kind == "Ref":
            if ty.ref in seen:
                raise SatsCodecError("<typespace>", f"cyclic AlgebraicTypeRef chain at index {ty.ref}")
            seen.add(ty.ref)
            if ty.ref is None or not (0 <= ty.ref < len(self.types)):
                raise SatsCodecError("<typespace>", f"AlgebraicTypeRef {ty.ref} is out of range")
            ty = self.types[ty.ref]
        return ty


EMPTY_TYPESPACE = Typespace(())


# ---------------------------------------------------------------------------
# Special wrapper tags (ground truth: product_type.rs / sum_type.rs / scheduler.rs)
# ---------------------------------------------------------------------------

IDENTITY_TAG = "__identity__"
CONNECTION_ID_TAG = "__connection_id__"
TIMESTAMP_TAG = "__timestamp_micros_since_unix_epoch__"
TIME_DURATION_TAG = "__time_duration_micros__"

OPTION_SOME_TAG = "some"
OPTION_NONE_TAG = "none"

# Note the casing: PascalCase, unlike Option's lowercase some/none.
SCHEDULE_AT_INTERVAL_TAG = "Interval"
SCHEDULE_AT_TIME_TAG = "Time"


def _is_newtype(pt: ProductType, tag: str, elem_kind: str) -> bool:
    return len(pt.elements) == 1 and pt.elements[0].name == tag and pt.elements[0].type.kind == elem_kind


def product_wrapper_kind(pt: ProductType) -> Optional[str]:
    """Recognize the special single-field wrapper products. Returns one of
    "identity" / "connection_id" / "timestamp" / "time_duration", or None."""
    if _is_newtype(pt, IDENTITY_TAG, "U256"):
        return "identity"
    if _is_newtype(pt, CONNECTION_ID_TAG, "U128"):
        return "connection_id"
    if _is_newtype(pt, TIMESTAMP_TAG, "I64"):
        return "timestamp"
    if _is_newtype(pt, TIME_DURATION_TAG, "I64"):
        return "time_duration"
    return None


def _is_option(st: SumType) -> Optional[AlgebraicType]:
    """If `st` is `{ some(T), none }` in that order, return `T`; else None."""
    if (
        len(st.variants) == 2
        and st.variants[0].name == OPTION_SOME_TAG
        and st.variants[1].name == OPTION_NONE_TAG
        and st.variants[1].type.kind == "Product"
        and len(st.variants[1].type.product.elements) == 0
    ):
        return st.variants[0].type
    return None


# ---------------------------------------------------------------------------
# Ergonomic wrapper value types
# ---------------------------------------------------------------------------


class Identity:
    """A SpacetimeDB `Identity` (256-bit). Ergonomic wrapper over the raw
    `__identity__` u256; converts to/from a 64-char hex string."""

    __slots__ = ("value",)

    def __init__(self, value: int):
        self.value = value

    @classmethod
    def from_hex(cls, s: str) -> "Identity":
        s = s[2:] if s.lower().startswith("0x") else s
        return cls(int(s, 16))

    def hex(self) -> str:
        return f"{self.value:064x}"

    def __int__(self) -> int:
        return self.value

    def __eq__(self, other: object) -> bool:
        return isinstance(other, Identity) and self.value == other.value

    def __hash__(self) -> int:
        return hash(self.value)

    def __repr__(self) -> str:
        return f"Identity({self.hex()})"

    def __str__(self) -> str:
        return self.hex()


class ConnectionId:
    """A SpacetimeDB `ConnectionId` (128-bit). Ergonomic wrapper over the raw
    `__connection_id__` u128; converts to/from a 32-char hex string."""

    __slots__ = ("value",)

    def __init__(self, value: int):
        self.value = value

    @classmethod
    def from_hex(cls, s: str) -> "ConnectionId":
        s = s[2:] if s.lower().startswith("0x") else s
        return cls(int(s, 16))

    def hex(self) -> str:
        return f"{self.value:032x}"

    def __int__(self) -> int:
        return self.value

    def __eq__(self, other: object) -> bool:
        return isinstance(other, ConnectionId) and self.value == other.value

    def __hash__(self) -> int:
        return hash(self.value)

    def __repr__(self) -> str:
        return f"ConnectionId({self.hex()})"

    def __str__(self) -> str:
        return self.hex()


_UNIX_EPOCH = datetime.datetime(1970, 1, 1, tzinfo=datetime.timezone.utc)
_ONE_MICROSECOND = datetime.timedelta(microseconds=1)


# ---------------------------------------------------------------------------
# Leaf encode/decode
# ---------------------------------------------------------------------------


def _encode_bool(value: Any, path: str) -> Any:
    if not isinstance(value, bool):
        raise SatsCodecError(path, f"expected bool, got {_typename(value)}")
    return value


def _decode_bool(value: Any, path: str) -> Any:
    if not isinstance(value, bool):
        raise SatsCodecError(path, f"expected bool, got {_typename(value)}")
    return value


def _encode_string(value: Any, path: str) -> Any:
    if not isinstance(value, str):
        raise SatsCodecError(path, f"expected string, got {_typename(value)}")
    return value


def _decode_string(value: Any, path: str) -> Any:
    if not isinstance(value, str):
        raise SatsCodecError(path, f"expected string, got {_typename(value)}")
    return value


def _int_bounds(kind: str) -> Tuple[int, int]:
    signed, bits = _INT_KINDS[kind]
    lo = -(1 << (bits - 1)) if signed else 0
    hi = (1 << (bits - 1)) - 1 if signed else (1 << bits) - 1
    return lo, hi


def _encode_int(value: Any, kind: str, path: str) -> int:
    # bool is an int subclass in Python — never accept it for an int field.
    if isinstance(value, bool) or not isinstance(value, int):
        raise SatsCodecError(path, f"expected {kind.lower()}, got {_typename(value)}")
    lo, hi = _int_bounds(kind)
    if not (lo <= value <= hi):
        raise SatsCodecError(path, f"{kind.lower()} out of range: {value} not in [{lo}, {hi}]")
    return value


def _decode_int(value: Any, kind: str, path: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise SatsCodecError(path, f"expected {kind.lower()}, got {_typename(value)}")
    lo, hi = _int_bounds(kind)
    if not (lo <= value <= hi):
        raise SatsCodecError(path, f"{kind.lower()} out of range: {value} not in [{lo}, {hi}]")
    return value


def _check_finite(value: float, path: str) -> None:
    if math.isnan(value) or math.isinf(value):
        raise SatsCodecError(path, f"NaN/Infinity is not valid JSON: got {value!r}")


def _encode_float(value: Any, kind: str, path: str) -> Any:
    # f32/f64 accept ints (they're widened losslessly for any value that
    # matters); keep the value's own Python type otherwise so an int input
    # stays a plain JSON integer literal rather than growing a ".0".
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise SatsCodecError(path, f"expected {kind.lower()}, got {_typename(value)}")
    if isinstance(value, float):
        _check_finite(value, path)
    return value


def _decode_float(value: Any, kind: str, path: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise SatsCodecError(path, f"expected {kind.lower()}, got {_typename(value)}")
    if isinstance(value, float):
        _check_finite(value, path)
    return float(value)


def _encode_bytes(value: Any, path: str) -> str:
    if isinstance(value, (bytes, bytearray)):
        return bytes(value).hex()
    if isinstance(value, str):
        try:
            bytes.fromhex(value)
        except ValueError as e:
            raise SatsCodecError(path, f"expected bytes or a hex string, got invalid hex: {e}") from e
        return value
    raise SatsCodecError(path, f"expected bytes (or a hex string), got {_typename(value)}")


def _decode_bytes(value: Any, path: str) -> bytes:
    if not isinstance(value, str):
        raise SatsCodecError(path, f"expected a hex string for bytes, got {_typename(value)}")
    try:
        return bytes.fromhex(value)
    except ValueError as e:
        raise SatsCodecError(path, f"invalid hex string: {e}") from e


# ---------------------------------------------------------------------------
# Array
# ---------------------------------------------------------------------------


def _encode_array(value: Any, elem_ty: AlgebraicType, typespace: Typespace, path: str) -> Any:
    if isinstance(value, (str, bytes, bytearray)) or not isinstance(value, Iterable):
        raise SatsCodecError(path, f"expected an array, got {_typename(value)}")
    items = list(value)
    return [encode_value(v, elem_ty, typespace, _index(path, i)) for i, v in enumerate(items)]


def _decode_array(value: Any, elem_ty: AlgebraicType, typespace: Typespace, path: str) -> Any:
    if not isinstance(value, list):
        raise SatsCodecError(path, f"expected an array, got {_typename(value)}")
    return [decode_value(v, elem_ty, typespace, _index(path, i)) for i, v in enumerate(value)]


# ---------------------------------------------------------------------------
# Product
# ---------------------------------------------------------------------------


def _encode_product(value: Any, pt: ProductType, typespace: Typespace, path: str) -> Any:
    if isinstance(value, dict):
        if not pt.all_named:
            raise SatsCodecError(path, "product type has unnamed field(s); pass a list/tuple, not an object")
        names = {f.name for f in pt.elements}
        missing = [f.name for f in pt.elements if f.name not in value]
        if missing:
            raise SatsCodecError(path, f"missing required field(s): {', '.join(missing)}")
        extra = sorted(set(value) - names)
        if extra:
            raise SatsCodecError(path, f"unknown field(s): {', '.join(extra)}")
        return {f.name: encode_value(value[f.name], f.type, typespace, _field(path, f.name)) for f in pt.elements}
    if isinstance(value, (list, tuple)):
        if len(value) != len(pt.elements):
            raise SatsCodecError(path, f"expected {len(pt.elements)} element(s), got {len(value)}")
        if pt.all_named:
            return {
                f.name: encode_value(v, f.type, typespace, _field(path, f.name)) for f, v in zip(pt.elements, value)
            }
        return [
            encode_value(v, f.type, typespace, _index(path, i)) for i, (f, v) in enumerate(zip(pt.elements, value))
        ]
    raise SatsCodecError(path, f"expected an object or array for a product type, got {_typename(value)}")


def _decode_product(value: Any, pt: ProductType, typespace: Typespace, path: str) -> Any:
    if isinstance(value, dict):
        if not pt.all_named:
            raise SatsCodecError(path, "product type has unnamed field(s); expected an array, got an object")
        missing = [f.name for f in pt.elements if f.name not in value]
        if missing:
            raise SatsCodecError(path, f"missing required field(s): {', '.join(missing)}")
        return {
            f.name: decode_value(value[f.name], f.type, typespace, _field(path, f.name)) for f in pt.elements
        }
    if isinstance(value, (list, tuple)):
        if len(value) != len(pt.elements):
            raise SatsCodecError(path, f"expected {len(pt.elements)} element(s), got {len(value)}")
        if pt.all_named:
            return {
                f.name: decode_value(v, f.type, typespace, _field(path, f.name)) for f, v in zip(pt.elements, value)
            }
        return [
            decode_value(v, f.type, typespace, _index(path, i)) for i, (f, v) in enumerate(zip(pt.elements, value))
        ]
    raise SatsCodecError(path, f"expected an object or array for a product type, got {_typename(value)}")


# ---------------------------------------------------------------------------
# Sum (variant resolution shared by generic sums, Option and ScheduleAt)
# ---------------------------------------------------------------------------


def _resolve_variant(key: Any, st: SumType, path: str) -> Tuple[int, SumVariant]:
    """Resolve a wire variant key to (index, variant). Accepts a name, an int
    tag, or a stringified int tag — mirroring `de/serde.rs`'s `VariantVisitor`."""
    if isinstance(key, str):
        for i, v in enumerate(st.variants):
            if v.name is not None and v.name == key:
                return i, v
        if key.lstrip("-").isdigit():
            tag = int(key)
            if 0 <= tag < len(st.variants):
                return tag, st.variants[tag]
    elif isinstance(key, int) and not isinstance(key, bool):
        if 0 <= key < len(st.variants):
            return key, st.variants[key]
    names = [v.name for v in st.variants if v.name is not None]
    expected = ", ".join(repr(n) for n in names) if names else f"a tag in [0, {len(st.variants)})"
    raise SatsCodecError(path, f"unknown variant {key!r}, expected one of {expected}")


def _sum_kv(value: Any, path: str) -> Tuple[Any, Any]:
    """Extract (key, payload) from either the named `{"k": v}` or the
    positional `[k, v]` wire form for a sum value."""
    if isinstance(value, dict):
        if len(value) != 1:
            raise SatsCodecError(path, f"expected a single-key object for a sum type, got {len(value)} key(s)")
        (key, payload), = value.items()
        return key, payload
    if isinstance(value, (list, tuple)) and len(value) == 2:
        return value[0], value[1]
    raise SatsCodecError(path, "expected {'variant': value} (or a 2-element [tag, value]) for a sum type")


def _encode_sum(value: Any, st: SumType, typespace: Typespace, path: str) -> Any:
    key, payload = _sum_kv(value, path)
    idx, variant = _resolve_variant(key, st, path)
    out_key = variant.name if variant.name is not None else str(idx)
    return {out_key: encode_value(payload, variant.type, typespace, _field(path, out_key))}


def _decode_sum(value: Any, st: SumType, typespace: Typespace, path: str) -> Any:
    key, payload = _sum_kv(value, path)
    idx, variant = _resolve_variant(key, st, path)
    out_key = variant.name if variant.name is not None else str(idx)
    return {out_key: decode_value(payload, variant.type, typespace, _field(path, out_key))}


def _encode_option(value: Any, inner_ty: AlgebraicType, typespace: Typespace, path: str) -> Any:
    if value is None:
        return {OPTION_NONE_TAG: []}
    return {OPTION_SOME_TAG: encode_value(value, inner_ty, typespace, path)}


def _decode_option(value: Any, inner_ty: AlgebraicType, typespace: Typespace, path: str) -> Any:
    if value is None:
        # Bonus leniency: de/serde.rs's EnumVisitor::visit_unit treats a bare
        # `null` as `None` for an Option sum too (not the documented
        # wire form, but ground-truth-consistent and free to support).
        return None
    st = SumType((SumVariant(OPTION_SOME_TAG, inner_ty), SumVariant(OPTION_NONE_TAG, AlgebraicType.unit())))
    key, payload = _sum_kv(value, path)
    idx, _variant = _resolve_variant(key, st, path)
    if idx == 1:
        return None
    return decode_value(payload, inner_ty, typespace, path)


# ---------------------------------------------------------------------------
# Special wrapper products (Identity / ConnectionId / Timestamp / TimeDuration)
# ---------------------------------------------------------------------------


def _unwrap_newtype(value: Any, tag: str, path: str) -> Any:
    """A single-field product decodes both named (`{tag: v}`) and positional
    (`[v]`) — same rule as any other product, just specialized for the
    exactly-one-field wrapper types."""
    if isinstance(value, dict):
        if tag not in value:
            raise SatsCodecError(path, f"expected an object with key {tag!r}, got keys {sorted(value)}")
        return value[tag]
    if isinstance(value, (list, tuple)):
        if len(value) != 1:
            raise SatsCodecError(path, f"expected a 1-element array, got {len(value)} element(s)")
        return value[0]
    raise SatsCodecError(path, f"expected {{'{tag}': ...}} or a 1-element array, got {_typename(value)}")


def _encode_identity(value: Any, path: str) -> Any:
    if isinstance(value, Identity):
        n = value.value
    elif isinstance(value, str):
        try:
            n = Identity.from_hex(value).value
        except ValueError as e:
            raise SatsCodecError(path, f"expected an Identity hex string, got {value!r}") from e
    elif isinstance(value, int) and not isinstance(value, bool):
        n = value
    elif isinstance(value, dict) and IDENTITY_TAG in value:
        return _encode_identity(value[IDENTITY_TAG], _field(path, IDENTITY_TAG))
    else:
        raise SatsCodecError(path, f"expected an Identity (hex string, int, or Identity), got {_typename(value)}")
    # The live server (2.9, verified 2026-09-14 on a reducer arg) REFUSES the u256 as a
    # JSON number and takes the same "0x…" hex string its own /sql output uses.
    return {IDENTITY_TAG: f"0x{n:064x}"}


def _decode_identity(value: Any, path: str) -> Identity:
    raw = _unwrap_newtype(value, IDENTITY_TAG, path)
    # Live /sql serves the u256 as a "0x…" hex string, not an int.
    if isinstance(raw, str):
        try:
            return Identity.from_hex(raw)
        except ValueError as e:
            raise SatsCodecError(_field(path, IDENTITY_TAG), f"invalid Identity hex: {raw!r}") from e
    return Identity(_decode_int(raw, "U256", _field(path, IDENTITY_TAG)))


def _encode_connection_id(value: Any, path: str) -> Any:
    if isinstance(value, ConnectionId):
        n = value.value
    elif isinstance(value, str):
        try:
            n = ConnectionId.from_hex(value).value
        except ValueError as e:
            raise SatsCodecError(path, f"expected a ConnectionId hex string, got {value!r}") from e
    elif isinstance(value, int) and not isinstance(value, bool):
        n = value
    elif isinstance(value, dict) and CONNECTION_ID_TAG in value:
        return {CONNECTION_ID_TAG: _encode_int(value[CONNECTION_ID_TAG], "U128", _field(path, CONNECTION_ID_TAG))}
    else:
        raise SatsCodecError(path, f"expected a ConnectionId (hex string, int, or ConnectionId), got {_typename(value)}")
    return {CONNECTION_ID_TAG: _encode_int(n, "U128", _field(path, CONNECTION_ID_TAG))}


def _decode_connection_id(value: Any, path: str) -> ConnectionId:
    raw = _unwrap_newtype(value, CONNECTION_ID_TAG, path)
    # Same hex-string wire shape as Identity (see _decode_identity).
    if isinstance(raw, str):
        try:
            return ConnectionId.from_hex(raw)
        except ValueError as e:
            raise SatsCodecError(_field(path, CONNECTION_ID_TAG), f"invalid ConnectionId hex: {raw!r}") from e
    return ConnectionId(_decode_int(raw, "U128", _field(path, CONNECTION_ID_TAG)))


def _timestamp_like_to_micros(value: Any, path: str) -> int:
    if isinstance(value, datetime.datetime):
        dt = value if value.tzinfo is not None else value.replace(tzinfo=datetime.timezone.utc)
        return round((dt - _UNIX_EPOCH) / _ONE_MICROSECOND)
    if isinstance(value, int) and not isinstance(value, bool):
        return value
    if isinstance(value, dict) and TIMESTAMP_TAG in value:
        return _timestamp_like_to_micros(value[TIMESTAMP_TAG], path)
    raise SatsCodecError(path, f"expected a datetime.datetime or int micros, got {_typename(value)}")


def _encode_timestamp(value: Any, path: str) -> Any:
    micros = _timestamp_like_to_micros(value, path)
    return {TIMESTAMP_TAG: _encode_int(micros, "I64", _field(path, TIMESTAMP_TAG))}


def _decode_timestamp(value: Any, path: str) -> datetime.datetime:
    raw = _unwrap_newtype(value, TIMESTAMP_TAG, path)
    micros = _decode_int(raw, "I64", _field(path, TIMESTAMP_TAG))
    return _UNIX_EPOCH + datetime.timedelta(microseconds=micros)


def _time_duration_like_to_micros(value: Any, path: str) -> int:
    if isinstance(value, datetime.timedelta):
        return round(value / _ONE_MICROSECOND)
    if isinstance(value, int) and not isinstance(value, bool):
        return value
    if isinstance(value, dict) and TIME_DURATION_TAG in value:
        return _time_duration_like_to_micros(value[TIME_DURATION_TAG], path)
    raise SatsCodecError(path, f"expected a datetime.timedelta or int micros, got {_typename(value)}")


def _encode_time_duration(value: Any, path: str) -> Any:
    micros = _time_duration_like_to_micros(value, path)
    return {TIME_DURATION_TAG: _encode_int(micros, "I64", _field(path, TIME_DURATION_TAG))}


def _decode_time_duration(value: Any, path: str) -> datetime.timedelta:
    raw = _unwrap_newtype(value, TIME_DURATION_TAG, path)
    micros = _decode_int(raw, "I64", _field(path, TIME_DURATION_TAG))
    return datetime.timedelta(microseconds=micros)


# ---------------------------------------------------------------------------
# Top-level recursive encode / decode
# ---------------------------------------------------------------------------


def encode_value(value: Any, ty: AlgebraicType, typespace: Typespace = EMPTY_TYPESPACE, path: str = "value") -> Any:
    """Encode a Python value into SATS JSON per the declared `ty`."""
    ty = typespace.resolve(ty)

    if ty.kind == "Product":
        pt = ty.product
        wrapper = product_wrapper_kind(pt)
        if wrapper == "identity":
            return _encode_identity(value, path)
        if wrapper == "connection_id":
            return _encode_connection_id(value, path)
        if wrapper == "timestamp":
            return _encode_timestamp(value, path)
        if wrapper == "time_duration":
            return _encode_time_duration(value, path)
        return _encode_product(value, pt, typespace, path)

    if ty.kind == "Sum":
        st = ty.sum
        inner = _is_option(st)
        if inner is not None:
            return _encode_option(value, inner, typespace, path)
        return _encode_sum(value, st, typespace, path)

    if ty.kind == "Array":
        if ty.is_bytes():
            return _encode_bytes(value, path)
        return _encode_array(value, ty.elem, typespace, path)

    if ty.kind == "Bool":
        return _encode_bool(value, path)
    if ty.kind == "String":
        return _encode_string(value, path)
    if ty.kind in _INT_KINDS:
        return _encode_int(value, ty.kind, path)
    if ty.kind in _FLOAT_KINDS:
        return _encode_float(value, ty.kind, path)

    raise SatsCodecError(path, f"unsupported AlgebraicType kind {ty.kind!r}")


def decode_value(value: Any, ty: AlgebraicType, typespace: Typespace = EMPTY_TYPESPACE, path: str = "value") -> Any:
    """Decode a SATS JSON value into an ergonomic Python value per `ty`."""
    ty = typespace.resolve(ty)

    if ty.kind == "Product":
        pt = ty.product
        wrapper = product_wrapper_kind(pt)
        if wrapper == "identity":
            return _decode_identity(value, path)
        if wrapper == "connection_id":
            return _decode_connection_id(value, path)
        if wrapper == "timestamp":
            return _decode_timestamp(value, path)
        if wrapper == "time_duration":
            return _decode_time_duration(value, path)
        return _decode_product(value, pt, typespace, path)

    if ty.kind == "Sum":
        st = ty.sum
        inner = _is_option(st)
        if inner is not None:
            return _decode_option(value, inner, typespace, path)
        return _decode_sum(value, st, typespace, path)

    if ty.kind == "Array":
        if ty.is_bytes():
            return _decode_bytes(value, path)
        return _decode_array(value, ty.elem, typespace, path)

    if ty.kind == "Bool":
        return _decode_bool(value, path)
    if ty.kind == "String":
        return _decode_string(value, path)
    if ty.kind in _INT_KINDS:
        return _decode_int(value, ty.kind, path)
    if ty.kind in _FLOAT_KINDS:
        return _decode_float(value, ty.kind, path)

    raise SatsCodecError(path, f"unsupported AlgebraicType kind {ty.kind!r}")


# ---------------------------------------------------------------------------
# High-level helpers for the two shapes the HTTP API actually uses
# ---------------------------------------------------------------------------


def encode_call_args(
    args: Union[Sequence[Any], dict],
    params: ProductType,
    typespace: Typespace = EMPTY_TYPESPACE,
) -> list:
    """Encode reducer/procedure arguments as the positional JSON array
    `POST /v1/database/{db}/call/{name}` expects. This is an HTTP-route-level
    convention (args are *always* a bare array on the wire, even when every
    parameter has a name) — distinct from the generic product encoding rule
    used for values nested *within* an argument.

    Accepts either a `{name: value}` mapping (kwargs-shaped, matching the
    `client.py` surface) or a positional sequence.
    """
    if isinstance(args, dict):
        by_name = {f.name for f in params.elements if f.name is not None}
        missing = [f.name for f in params.elements if f.name not in args]
        if missing:
            raise SatsCodecError("args", f"missing required argument(s): {', '.join(missing)}")
        extra = sorted(set(args) - by_name)
        if extra:
            raise SatsCodecError("args", f"unknown argument(s): {', '.join(extra)}")
        return [
            encode_value(args[f.name], f.type, typespace, _index("args", i)) for i, f in enumerate(params.elements)
        ]

    values = list(args)
    if len(values) != len(params.elements):
        raise SatsCodecError("args", f"expected {len(params.elements)} argument(s), got {len(values)}")
    return [
        encode_value(v, f.type, typespace, _index("args", i)) for i, (f, v) in enumerate(zip(params.elements, values))
    ]


def decode_sql_row(
    row: Sequence[Any],
    row_type: ProductType,
    typespace: Typespace = EMPTY_TYPESPACE,
    path: str = "row",
) -> dict:
    """Decode one positional `/sql` result row into a `{column_name: value}`
    dict. `/sql` rows never carry field names on the wire (a bare
    `ProductValue` serializes positionally); the statement's own
    `SqlStmtResult.schema: ProductType` is what supplies the column names.
    """
    if len(row) != len(row_type.elements):
        raise SatsCodecError(path, f"expected {len(row_type.elements)} column(s), got {len(row)}")
    out: dict = {}
    for i, (field, value) in enumerate(zip(row_type.elements, row)):
        name = field.name if field.name is not None else str(i)
        out[name] = decode_value(value, field.type, typespace, _index(path, i))
    return out

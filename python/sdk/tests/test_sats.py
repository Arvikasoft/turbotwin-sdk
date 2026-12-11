"""Hermetic tests for turbotwin.sats — no live server. Run
`python -m unittest discover` from the package root."""
import datetime
import unittest

from turbotwin.sats import (
    AlgebraicType,
    ConnectionId,
    Identity,
    ProductField,
    ProductType,
    SatsCodecError,
    SumVariant,
    Typespace,
    decode_sql_row,
    decode_value,
    encode_call_args,
    encode_value,
)


class PrimitiveRoundTripTests(unittest.TestCase):
    def test_bool(self):
        self.assertIs(encode_value(True, AlgebraicType.bool()), True)
        self.assertIs(decode_value(True, AlgebraicType.bool()), True)

    def test_bool_rejects_non_bool(self):
        with self.assertRaises(SatsCodecError):
            encode_value(1, AlgebraicType.bool())
        with self.assertRaises(SatsCodecError):
            decode_value("true", AlgebraicType.bool())

    def test_string(self):
        self.assertEqual(encode_value("dtmi:x", AlgebraicType.string()), "dtmi:x")
        self.assertEqual(decode_value("dtmi:x", AlgebraicType.string()), "dtmi:x")

    def test_int_round_trip(self):
        self.assertEqual(encode_value(42, AlgebraicType.u32()), 42)
        self.assertEqual(decode_value(42, AlgebraicType.u32()), 42)
        self.assertIsInstance(decode_value(42, AlgebraicType.u32()), int)

    def test_int_rejects_bool(self):
        # bool is an int subclass in Python; must not silently pass as 0/1.
        with self.assertRaises(SatsCodecError):
            encode_value(True, AlgebraicType.u8())
        with self.assertRaises(SatsCodecError):
            decode_value(False, AlgebraicType.u8())

    def test_unsigned_rejects_negative(self):
        with self.assertRaises(SatsCodecError):
            encode_value(-1, AlgebraicType.u8())

    def test_u8_range(self):
        encode_value(255, AlgebraicType.u8())
        with self.assertRaises(SatsCodecError):
            encode_value(256, AlgebraicType.u8())

    def test_i8_range(self):
        encode_value(-128, AlgebraicType.i8())
        encode_value(127, AlgebraicType.i8())
        with self.assertRaises(SatsCodecError):
            encode_value(-129, AlgebraicType.i8())
        with self.assertRaises(SatsCodecError):
            encode_value(128, AlgebraicType.i8())

    def test_big_ints_u128_u256_i128_i256(self):
        big_u256 = (1 << 256) - 1
        self.assertEqual(encode_value(big_u256, AlgebraicType.u256()), big_u256)
        self.assertEqual(decode_value(big_u256, AlgebraicType.u256()), big_u256)
        self.assertIsInstance(decode_value(big_u256, AlgebraicType.u256()), int)

        big_u128 = (1 << 128) - 1
        self.assertEqual(encode_value(big_u128, AlgebraicType.u128()), big_u128)

        neg_i128 = -(1 << 127)
        self.assertEqual(encode_value(neg_i128, AlgebraicType.i128()), neg_i128)
        with self.assertRaises(SatsCodecError):
            encode_value(1 << 256, AlgebraicType.u256())  # one past max

    def test_float_accepts_int(self):
        # f32/f64 must accept ints (and keep them as plain JSON integers).
        self.assertEqual(encode_value(5, AlgebraicType.f64()), 5)
        self.assertIsInstance(encode_value(5, AlgebraicType.f64()), int)
        self.assertEqual(decode_value(5, AlgebraicType.f32()), 5.0)

    def test_float_round_trip(self):
        self.assertEqual(encode_value(1.5, AlgebraicType.f32()), 1.5)
        self.assertEqual(decode_value(1.5, AlgebraicType.f32()), 1.5)

    def test_float_rejects_nan_and_infinity(self):
        with self.assertRaises(SatsCodecError):
            encode_value(float("nan"), AlgebraicType.f64())
        with self.assertRaises(SatsCodecError):
            encode_value(float("inf"), AlgebraicType.f64())
        with self.assertRaises(SatsCodecError):
            decode_value(float("-inf"), AlgebraicType.f64())

    def test_float_never_a_million_as_int_becomes_int_json(self):
        # The historical deploy-smoke lesson: 1e6 as a *float* is illegal for an
        # int column; passing it as a plain int must never re-surface as a float.
        with self.assertRaises(SatsCodecError):
            encode_value(1e6, AlgebraicType.u32())  # float given for an int field
        self.assertEqual(encode_value(1_000_000, AlgebraicType.u32()), 1_000_000)


class BytesTests(unittest.TestCase):
    def test_encode_from_bytes_and_bytearray(self):
        self.assertEqual(encode_value(b"\x01\xab", AlgebraicType.bytes_()), "01ab")
        self.assertEqual(encode_value(bytearray(b"\x00\xff"), AlgebraicType.bytes_()), "00ff")

    def test_encode_passthrough_hex_string(self):
        self.assertEqual(encode_value("01ab", AlgebraicType.bytes_()), "01ab")

    def test_decode_to_bytes(self):
        self.assertEqual(decode_value("01ab", AlgebraicType.bytes_()), b"\x01\xab")

    def test_bytes_is_not_a_plain_array(self):
        # Array<U8> is bytes-on-the-wire, never a JSON array of small ints.
        with self.assertRaises(SatsCodecError):
            decode_value([1, 2, 3], AlgebraicType.bytes_())

    def test_invalid_hex_raises(self):
        with self.assertRaises(SatsCodecError):
            decode_value("zz", AlgebraicType.bytes_())


class ArrayTests(unittest.TestCase):
    def test_array_of_ints(self):
        ty = AlgebraicType.array(AlgebraicType.u32())
        self.assertEqual(encode_value([1, 2, 3], ty), [1, 2, 3])
        self.assertEqual(decode_value([1, 2, 3], ty), [1, 2, 3])

    def test_array_rejects_string(self):
        ty = AlgebraicType.array(AlgebraicType.u32())
        with self.assertRaises(SatsCodecError):
            encode_value("123", ty)  # iterable-of-chars is not an array of u32


class ProductTests(unittest.TestCase):
    def _pose_type(self):
        return AlgebraicType.product(
            [
                ProductField("x", AlgebraicType.f32()),
                ProductField("y", AlgebraicType.f32()),
            ]
        )

    def test_named_product_encode_from_dict(self):
        ty = self._pose_type()
        self.assertEqual(encode_value({"x": 1.0, "y": 2.0}, ty), {"x": 1.0, "y": 2.0})

    def test_named_product_encode_from_sequence(self):
        ty = self._pose_type()
        self.assertEqual(encode_value([1.0, 2.0], ty), {"x": 1.0, "y": 2.0})

    def test_named_product_decode_accepts_object_or_array(self):
        ty = self._pose_type()
        self.assertEqual(decode_value({"x": 1.0, "y": 2.0}, ty), {"x": 1.0, "y": 2.0})
        self.assertEqual(decode_value([1.0, 2.0], ty), {"x": 1.0, "y": 2.0})

    def test_positional_product_for_unnamed_fields(self):
        ty = AlgebraicType.product([ProductField(None, AlgebraicType.u8()), ProductField(None, AlgebraicType.bool())])
        self.assertEqual(encode_value([1, True], ty), [1, True])
        self.assertEqual(decode_value([1, True], ty), [1, True])

    def test_missing_field_raises(self):
        ty = self._pose_type()
        with self.assertRaises(SatsCodecError):
            encode_value({"x": 1.0}, ty)

    def test_unknown_field_raises(self):
        ty = self._pose_type()
        with self.assertRaises(SatsCodecError):
            encode_value({"x": 1.0, "y": 2.0, "z": 3.0}, ty)

    def test_unit_type_encodes_as_empty_array(self):
        self.assertEqual(encode_value([], AlgebraicType.unit()), [])
        self.assertEqual(decode_value([], AlgebraicType.unit()), [])

    def test_nested_product_path_in_error(self):
        # args[2].pose.rotation.w: expected f32, got str
        # ("args[2]" is the 3rd *positional* argument — here a "transform"
        # struct — which itself nests a "pose" field, the path the
        # error should carry.)
        rotation = AlgebraicType.product([ProductField("w", AlgebraicType.f32())])
        pose = AlgebraicType.product([ProductField("rotation", rotation)])
        transform = AlgebraicType.product([ProductField("pose", pose)])
        params = ProductType(
            (
                ProductField("twin_id", AlgebraicType.string()),
                ProductField("dtmi", AlgebraicType.string()),
                ProductField("transform", transform),
            )
        )
        with self.assertRaises(SatsCodecError) as ctx:
            encode_call_args(
                {"twin_id": "x", "dtmi": "dtmi:x", "transform": {"pose": {"rotation": {"w": "oops"}}}},
                params,
            )
        self.assertEqual(ctx.exception.path, "args[2].pose.rotation.w")
        self.assertIn("expected f32, got str", str(ctx.exception))


class SumTests(unittest.TestCase):
    def _size_type(self):
        return AlgebraicType.sum(
            [
                SumVariant("small", AlgebraicType.unit()),
                SumVariant("medium", AlgebraicType.unit()),
                SumVariant("large", AlgebraicType.unit()),
            ]
        )

    def test_encode_always_emits_name_form(self):
        ty = self._size_type()
        self.assertEqual(encode_value({"small": []}, ty), {"small": []})
        # Encoding by int tag or stringified tag still resolves to the name.
        self.assertEqual(encode_value({0: []}, ty), {"small": []})
        self.assertEqual(encode_value({"1": []}, ty), {"medium": []})

    def test_decode_accepts_name_form(self):
        ty = self._size_type()
        self.assertEqual(decode_value({"small": []}, ty), {"small": []})

    def test_decode_accepts_int_tag_form(self):
        ty = self._size_type()
        self.assertEqual(decode_value({0: []}, ty), {"small": []})
        self.assertEqual(decode_value({2: []}, ty), {"large": []})

    def test_decode_accepts_stringified_int_tag_form(self):
        ty = self._size_type()
        self.assertEqual(decode_value({"1": []}, ty), {"medium": []})

    def test_decode_accepts_two_element_sequence_form(self):
        # Raw AlgebraicValue (e.g. a /sql column) has no variant names, only a
        # numeric tag: SumValue { tag: u8, value } serializes as [tag, value].
        ty = self._size_type()
        self.assertEqual(decode_value([0, []], ty), {"small": []})
        self.assertEqual(decode_value(["large", []], ty), {"large": []})

    def test_unknown_variant_matches_server_error_text_shape(self):
        # Live-verified 2026-07-22: server 400 on {"Small": []} said
        # "unknown variant 'Small', expected one of 'small', 'medium', 'large'".
        ty = self._size_type()
        with self.assertRaises(SatsCodecError) as ctx:
            encode_value({"Small": []}, ty)
        msg = str(ctx.exception)
        self.assertIn("'Small'", msg)
        self.assertIn("'small'", msg)
        self.assertIn("'medium'", msg)
        self.assertIn("'large'", msg)

    def test_sum_with_payload(self):
        ty = AlgebraicType.sum(
            [SumVariant("ok", AlgebraicType.u32()), SumVariant("err", AlgebraicType.string())]
        )
        self.assertEqual(encode_value({"ok": 5}, ty), {"ok": 5})
        self.assertEqual(decode_value({"err": "boom"}, ty), {"err": "boom"})


class OptionTests(unittest.TestCase):
    def test_none_encodes_to_none_tag(self):
        ty = AlgebraicType.option(AlgebraicType.u32())
        self.assertEqual(encode_value(None, ty), {"none": []})

    def test_value_encodes_to_some_tag(self):
        ty = AlgebraicType.option(AlgebraicType.u32())
        self.assertEqual(encode_value(5, ty), {"some": 5})

    def test_decode_some_and_none(self):
        ty = AlgebraicType.option(AlgebraicType.u32())
        self.assertEqual(decode_value({"some": 5}, ty), 5)
        self.assertIsNone(decode_value({"none": []}, ty))

    def test_decode_accepts_bare_null_bonus(self):
        ty = AlgebraicType.option(AlgebraicType.u32())
        self.assertIsNone(decode_value(None, ty))

    def test_option_of_option(self):
        ty = AlgebraicType.option(AlgebraicType.option(AlgebraicType.u8()))
        self.assertEqual(encode_value(None, ty), {"none": []})
        self.assertEqual(encode_value(5, ty), {"some": {"some": 5}})
        self.assertIsNone(decode_value({"none": []}, ty))
        self.assertEqual(decode_value({"some": {"some": 5}}, ty), 5)
        self.assertIsNone(decode_value({"some": {"none": []}}, ty))

    def test_option_in_product(self):
        ty = AlgebraicType.product([ProductField("nickname", AlgebraicType.option(AlgebraicType.string()))])
        self.assertEqual(encode_value({"nickname": None}, ty), {"nickname": {"none": []}})
        self.assertEqual(encode_value({"nickname": "Bob"}, ty), {"nickname": {"some": "Bob"}})
        self.assertEqual(decode_value({"nickname": {"none": []}}, ty), {"nickname": None})
        self.assertEqual(decode_value({"nickname": {"some": "Bob"}}, ty), {"nickname": "Bob"})


class WrapperTests(unittest.TestCase):
    def test_identity_hex_round_trip(self):
        ty = AlgebraicType.identity()
        n = 0x1234ABCD
        hex_str = f"{n:064x}"
        wire = encode_value(hex_str, ty)
        # "0x…" hex, never a JSON number: the live server refuses the decimal u256
        # in reducer args and serves identities as 0x-hex itself.
        self.assertEqual(wire, {"__identity__": "0x" + hex_str})
        self.assertEqual(encode_value(n, ty), wire)
        self.assertEqual(encode_value({"__identity__": n}, ty), wire)
        decoded = decode_value(wire, ty)
        self.assertIsInstance(decoded, Identity)
        self.assertEqual(decoded.hex(), hex_str)
        self.assertEqual(int(decoded), n)

    def test_identity_accepts_0x_prefix_and_object(self):
        ty = AlgebraicType.identity()
        self.assertEqual(encode_value("0x" + "ab" * 32, ty), {"__identity__": "0x" + "ab" * 32})

    def test_identity_positional_decode(self):
        ty = AlgebraicType.identity()
        decoded = decode_value([42], ty)
        self.assertEqual(int(decoded), 42)

    def test_identity_decodes_hex_string_wire_shape(self):
        # Live /sql serves Identity as a positional product wrapping a "0x…"
        # hex STRING — pin both spellings.
        ty = AlgebraicType.identity()
        h = "0x" + "c2" * 32
        for wire in ([h], {"__identity__": h}):
            decoded = decode_value(wire, ty)
            self.assertIsInstance(decoded, Identity)
            self.assertEqual(decoded.hex(), "c2" * 32)

    def test_connection_id_decodes_hex_string_wire_shape(self):
        ty = AlgebraicType.connection_id()
        decoded = decode_value(["0x" + "ab" * 16], ty)
        self.assertIsInstance(decoded, ConnectionId)
        self.assertEqual(decoded.hex(), "ab" * 16)

    def test_connection_id_round_trip(self):
        ty = AlgebraicType.connection_id()
        n = 0xDEADBEEF
        wire = encode_value(f"{n:032x}", ty)
        self.assertEqual(wire, {"__connection_id__": n})
        decoded = decode_value(wire, ty)
        self.assertIsInstance(decoded, ConnectionId)
        self.assertEqual(int(decoded), n)

    def test_timestamp_datetime_round_trip(self):
        ty = AlgebraicType.timestamp()
        dt = datetime.datetime(2026, 7, 25, 12, 0, 0, tzinfo=datetime.timezone.utc)
        epoch = datetime.datetime(1970, 1, 1, tzinfo=datetime.timezone.utc)
        expected_micros = round((dt - epoch) / datetime.timedelta(microseconds=1))
        wire = encode_value(dt, ty)
        self.assertEqual(wire, {"__timestamp_micros_since_unix_epoch__": expected_micros})
        decoded = decode_value(wire, ty)
        self.assertEqual(decoded, dt)

    def test_timestamp_naive_datetime_treated_as_utc(self):
        ty = AlgebraicType.timestamp()
        dt = datetime.datetime(1970, 1, 1, 0, 0, 1)
        wire = encode_value(dt, ty)
        self.assertEqual(wire, {"__timestamp_micros_since_unix_epoch__": 1_000_000})

    def test_time_duration_timedelta_round_trip(self):
        ty = AlgebraicType.time_duration()
        td = datetime.timedelta(seconds=90)
        wire = encode_value(td, ty)
        self.assertEqual(wire, {"__time_duration_micros__": 90_000_000})
        decoded = decode_value(wire, ty)
        self.assertEqual(decoded, td)

    def test_wrapper_raw_int_micros_also_accepted(self):
        ty = AlgebraicType.time_duration()
        self.assertEqual(encode_value(5_000_000, ty), {"__time_duration_micros__": 5_000_000})


class ScheduleAtTests(unittest.TestCase):
    """ScheduleAt needs no bespoke code: it's a 2-variant sum whose payload
    types (TimeDuration, Timestamp) are auto-detected wrapper products, so the
    generic sum path already produces ergonomic datetime/timedelta payloads."""

    def test_interval_variant(self):
        ty = AlgebraicType.schedule_at()
        td = datetime.timedelta(seconds=5)
        wire = encode_value({"Interval": td}, ty)
        self.assertEqual(wire, {"Interval": {"__time_duration_micros__": 5_000_000}})
        decoded = decode_value(wire, ty)
        self.assertEqual(decoded, {"Interval": td})

    def test_time_variant(self):
        ty = AlgebraicType.schedule_at()
        dt = datetime.datetime(2026, 1, 1, tzinfo=datetime.timezone.utc)
        wire = encode_value({"Time": dt}, ty)
        decoded = decode_value(wire, ty)
        self.assertEqual(decoded, {"Time": dt})

    def test_tag_casing_is_pascal_not_option_style(self):
        # SpacetimeDB's ScheduleAt tags are "Interval"/"Time", unlike
        # Option's lowercase "some"/"none".
        ty = AlgebraicType.schedule_at()
        with self.assertRaises(SatsCodecError):
            encode_value({"interval": datetime.timedelta(seconds=1)}, ty)


class TypespaceTests(unittest.TestCase):
    def test_ref_resolution(self):
        pose_ty = AlgebraicType.product([ProductField("x", AlgebraicType.f32()), ProductField("y", AlgebraicType.f32())])
        typespace = Typespace((pose_ty,))
        wrapper = AlgebraicType.product([ProductField("pose", AlgebraicType.ref(0))])
        value = {"pose": {"x": 1.0, "y": 2.0}}
        self.assertEqual(encode_value(value, wrapper, typespace), value)
        self.assertEqual(decode_value(value, wrapper, typespace), value)

    def test_ref_out_of_range_raises(self):
        typespace = Typespace(())
        with self.assertRaises(SatsCodecError):
            encode_value(1, AlgebraicType.ref(0), typespace)

    def test_cyclic_ref_raises_rather_than_hangs(self):
        typespace = Typespace((AlgebraicType.ref(0),))
        with self.assertRaises(SatsCodecError):
            decode_value(1, AlgebraicType.ref(0), typespace)


class CallArgsAndSqlRowTests(unittest.TestCase):
    def test_encode_call_args_from_kwargs_dict(self):
        params = ProductType((ProductField("twin_id", AlgebraicType.string()), ProductField("dtmi", AlgebraicType.string())))
        self.assertEqual(
            encode_call_args({"twin_id": "x", "dtmi": "dtmi:x"}, params),
            ["x", "dtmi:x"],
        )

    def test_encode_call_args_from_positional_sequence(self):
        params = ProductType((ProductField("twin_id", AlgebraicType.string()), ProductField("dtmi", AlgebraicType.string())))
        self.assertEqual(encode_call_args(["x", "dtmi:x"], params), ["x", "dtmi:x"])

    def test_encode_call_args_missing_kwarg_raises(self):
        params = ProductType((ProductField("twin_id", AlgebraicType.string()),))
        with self.assertRaises(SatsCodecError):
            encode_call_args({}, params)

    def test_encode_call_args_wrong_positional_count_raises(self):
        params = ProductType((ProductField("a", AlgebraicType.u8()), ProductField("b", AlgebraicType.u8())))
        with self.assertRaises(SatsCodecError):
            encode_call_args([1], params)

    def test_decode_sql_row_uses_schema_for_column_names(self):
        row_type = ProductType(
            (ProductField("twin_id", AlgebraicType.string()), ProductField("count", AlgebraicType.u32()))
        )
        self.assertEqual(decode_sql_row(["x", 3], row_type), {"twin_id": "x", "count": 3})

    def test_decode_sql_row_with_enum_column_as_positional_tag(self):
        # /sql serializes a bare AlgebraicValue::Sum as [tag, value] (no names).
        size_ty = AlgebraicType.sum(
            [SumVariant("small", AlgebraicType.unit()), SumVariant("large", AlgebraicType.unit())]
        )
        row_type = ProductType((ProductField("id", AlgebraicType.u32()), ProductField("size", size_ty)))
        self.assertEqual(decode_sql_row([1, [1, []]], row_type), {"id": 1, "size": {"large": []}})


if __name__ == "__main__":
    unittest.main()

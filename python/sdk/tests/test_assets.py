"""Hermetic tests for turbotwin.assets -- an in-memory fake of the asset
module's reducers/procedures/views (no live server, no blob storage)."""
import os
import tempfile
import unittest
from unittest import mock

from turbotwin import assets
from turbotwin.assets import AssetError, download_asset, request_ingestion, upload_asset
from turbotwin.http import ProcedureError, ReducerError

HASH = "ab" * 32


class _Ns:
    def __init__(self, fake, kind):
        self._fake, self._kind = fake, kind

    def __getattr__(self, name):
        impl = getattr(self._fake, f"{self._kind}_{name}")

        def call(**kwargs):
            self._fake.calls.append((name, kwargs))
            return impl(**kwargs)

        return call


class _FakeAssetModule:
    """Emulates the module's HTTP-visible behaviour: domain failures write
    nothing and still return 200 (their error lives on an invisible event
    row); scope/auth failures raise like a 530."""

    def __init__(self, owner="", admin=True, grants=("mine-a",), held=(), legacy_root=False):
        self.calls = []
        self.owner, self.admin, self.grants = owner, admin, set(grants)
        self.held = set(held)  # blob paths some row references: answered exists
        self.legacy_root = legacy_root  # ALLOW_LEGACY_ROOT_WRITES: register_file takes root paths
        self.assets, self.renditions, self.versions, self.files = [], [], [], []
        self.ingestions = []
        self.reducers = _Ns(self, "r")
        self.procedures = _Ns(self, "p")

    def _next(self, rows, key):
        return max((r[key] for r in rows), default=0) + 1

    # -- reducers ----------------------------------------------------------
    def r_create_asset(self, request_id, name, scope, category, description, tags, thumbnail_url, format):
        if any(a["scope"] == scope and a["name"].lower() == name.lower() for a in self.assets):
            return  # name taken: error only on the event row
        self.assets.append({"asset_id": self._next(self.assets, "asset_id"), "scope": scope, "name": name})

    def r_create_rendition(self, request_id, asset_id, format, category, source_rendition_id):
        if not any(r["asset_id"] == asset_id and r["format"] == format for r in self.renditions):
            self.renditions.append(
                {"rendition_id": self._next(self.renditions, "rendition_id") + 10, "asset_id": asset_id,
                 "format": format, "current_version_id": None}
            )

    def r_create_rendition_version(self, request_id, rendition_id, release_notes):
        asset_id = next(r["asset_id"] for r in self.renditions if r["rendition_id"] == rendition_id)
        self.versions.append(
            {"version_id": self._next(self.versions, "version_id") + 100, "asset_id": asset_id,
             "rendition_id": rendition_id, "status": "Draft"}
        )

    def r_register_file(self, request_id, version_id, filename, relative_path, is_primary, size_bytes, hash,
                        content_type, blob_path, chunk_size, chunk_count):
        if self.owner and not self.legacy_root and not blob_path.startswith(f"{self.owner}/"):
            return  # validate_write_path refusal: event row only
        self.files.append({"file_id": self._next(self.files, "file_id") + 1000, "version_id": version_id,
                           "is_primary": is_primary, "blob_path": blob_path})

    def r_finalize_publish(self, version_id):
        v = next(v for v in self.versions if v["version_id"] == version_id)
        v["status"] = "Published"

    # -- procedures --------------------------------------------------------
    def p_admin_list_assets(self):
        if not self.admin:
            raise ProcedureError("Admin or Uploader role required")
        return {"assets": list(self.assets)}

    def p_get_asset_detail(self, asset_id):
        asset = next(a for a in self.assets if a["asset_id"] == asset_id)
        return {
            "asset": asset,
            "renditions": [r for r in self.renditions if r["asset_id"] == asset_id],
            "versions": [v for v in self.versions if v["asset_id"] == asset_id],
            "files": [f for f in self.files if any(
                v["version_id"] == f["version_id"] and v["asset_id"] == asset_id for v in self.versions)],
        }

    def p_get_asset_upload_url(self, blob_path):
        if blob_path in self.held:
            return {"exists": True, "blob_path": blob_path, "blob_owner": self.owner}
        return {"url": f"https://blob.example/{blob_path}?sig=w", "blob_path": blob_path,
                "expires_in": 900, "blob_owner": self.owner}

    def p_get_asset_download_url(self, asset_id, format):
        return {"url": "https://blob.example/whole/abc.glb?sig=r", "expires_in": 900}

    def p_get_blob_download_url(self, blob_path):
        return {"url": f"https://blob.example/{blob_path}?sig=r", "expires_in": 900}

    def p_request_asset_ingestion(self, **kwargs):
        if kwargs["scope"] not in self.grants:
            raise ProcedureError("Write access to scope required")
        self.ingestions.append(kwargs)
        return {"queued": True}

    # -- /sql --------------------------------------------------------------
    def sql(self, query):
        self.calls.append(("sql", query))
        # A minted scoped token is a fresh identity: sender-filtered my_* views
        # come back empty, never 403. Nothing in the chain may rely on /sql.
        if query.startswith("SELECT * FROM my_"):
            return []
        raise AssertionError(f"unexpected sql {query!r}")

    def names(self):
        return [c[0] if c[0] != "sql" else "sql" for c in self.calls]

    def args(self, name):
        return [kw for n, kw in self.calls if n == name]


class _Resp:
    def __init__(self, status=201, chunks=(), text=""):
        self.status_code, self._chunks, self.text = status, chunks, text

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        return False

    def iter_content(self, size):
        for c in self._chunks:
            if isinstance(c, Exception):
                raise c
            yield c


class _UploadCase(unittest.TestCase):
    def setUp(self):
        fd, self.path = tempfile.mkstemp(suffix=".GLB")
        os.write(fd, b"x" * 1234)
        os.close(fd)
        self.addCleanup(os.remove, self.path)
        patcher = mock.patch.object(assets, "_blake3_file", return_value=HASH)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.puts = []

        def fake_put(url, data, headers, timeout):
            self.puts.append({"url": url, "data_is_file": hasattr(data, "read"), "headers": headers,
                              "body": data.read()})
            return _Resp(201)

        put_patch = mock.patch.object(assets.requests, "put", side_effect=fake_put)
        self.put_mock = put_patch.start()
        self.addCleanup(put_patch.stop)


class UploadNewAssetTests(_UploadCase):
    def test_chain_order_and_args(self):
        fake = _FakeAssetModule()
        res = upload_asset(fake, self.path, scope="mine-a", name="Truck")

        # Only the writes are ordered; the read-backs may change. The presign stays
        # in: it must come before register_file.
        writes = ["create_asset", "create_rendition", "create_rendition_version", "get_asset_upload_url",
                  "register_file", "finalize_publish"]
        self.assertEqual([n for n in fake.names() if n in writes], writes)
        created = fake.args("create_asset")[0]
        # The schema's camelCase variant name: the server refuses the Rust name "Model3D".
        self.assertEqual((created["name"], created["scope"], created["category"]), ("Truck", "mine-a", {"model3D": []}))
        self.assertEqual(fake.args("create_rendition")[0]["category"], {"model3D": []})
        self.assertEqual(fake.args("create_rendition")[0]["format"], "glb")  # from the extension, lowercased
        self.assertEqual(fake.args("get_asset_upload_url")[0], {"blob_path": f"whole/{HASH}.glb"})
        reg = fake.args("register_file")[0]
        self.assertEqual(reg["version_id"], res.version_id)
        self.assertEqual((reg["size_bytes"], reg["hash"], reg["is_primary"]), (1234, HASH, True))
        self.assertEqual((reg["chunk_size"], reg["chunk_count"]), (0, 0))
        self.assertEqual(reg["blob_path"], f"whole/{HASH}.glb")
        self.assertEqual(fake.args("finalize_publish"), [{"version_id": res.version_id}])
        self.assertEqual(res.asset_id, 1)
        self.assertEqual(res.file_id, fake.files[0]["file_id"])
        self.assertEqual(fake.versions[0]["status"], "Published")

    def test_put_streams_the_file_with_explicit_length(self):
        upload_asset(_FakeAssetModule(), self.path, scope="mine-a")
        (put,) = self.puts
        self.assertTrue(put["data_is_file"])  # a file object, not the bytes
        self.assertEqual(put["body"], b"x" * 1234)
        self.assertEqual(put["headers"]["Content-Length"], "1234")
        self.assertEqual(put["headers"]["x-ms-blob-type"], "BlockBlob")

    def test_owned_blob_path_when_module_has_an_owner(self):
        fake = _FakeAssetModule(owner="acme")
        res = upload_asset(fake, self.path, scope="mine-a")
        self.assertEqual(
            fake.args("get_asset_upload_url"),
            [{"blob_path": f"whole/{HASH}.glb"}, {"blob_path": f"acme/whole/{HASH}.glb"}],
        )
        self.assertEqual(res.blob_path, f"acme/whole/{HASH}.glb")
        self.assertTrue(self.puts[0]["url"].startswith(f"https://blob.example/acme/whole/{HASH}.glb"))

    def test_a_path_answered_exists_is_registered_without_a_put(self):
        # No PUT for a path some row references, and the upload carries on as usual.
        fake = _FakeAssetModule(held={f"whole/{HASH}.glb"})
        res = upload_asset(fake, self.path, scope="mine-a", name="Truck")
        self.assertEqual(self.puts, [])
        self.assertEqual(res.blob_path, f"whole/{HASH}.glb")
        self.assertEqual(fake.args("register_file")[0]["blob_path"], f"whole/{HASH}.glb")
        self.assertEqual(fake.args("finalize_publish"), [{"version_id": res.version_id}])
        self.assertEqual(fake.versions[0]["status"], "Published")

    def test_an_owned_path_answered_exists_is_skipped_too(self):
        fake = _FakeAssetModule(owner="acme", held={f"acme/whole/{HASH}.glb"})
        res = upload_asset(fake, self.path, scope="mine-a")
        self.assertEqual(
            fake.args("get_asset_upload_url"),
            [{"blob_path": f"whole/{HASH}.glb"}, {"blob_path": f"acme/whole/{HASH}.glb"}],
        )
        self.assertEqual(self.puts, [])
        self.assertEqual(res.blob_path, f"acme/whole/{HASH}.glb")
        self.assertEqual(fake.args("register_file")[0]["blob_path"], f"acme/whole/{HASH}.glb")

    def test_a_root_path_answered_exists_is_registered_as_it_is(self):
        # The exists answer ends the presign: no second ask under the owner, and the
        # root path the module references is the one registered.
        fake = _FakeAssetModule(owner="acme", held={f"whole/{HASH}.glb"}, legacy_root=True)
        res = upload_asset(fake, self.path, scope="mine-a")
        self.assertEqual(fake.args("get_asset_upload_url"), [{"blob_path": f"whole/{HASH}.glb"}])
        self.assertEqual(self.puts, [])
        self.assertEqual(res.blob_path, f"whole/{HASH}.glb")
        self.assertEqual(fake.args("register_file")[0]["blob_path"], f"whole/{HASH}.glb")

    def test_a_refusal_of_the_write_url_still_fails_whatever_its_text(self):
        # Only an exists answer skips the upload: no write access or a missing broker fails it.
        for message in (
            "Writer access required",
            "infra broker not configured (set_infra_broker_config)",
        ):
            fake = _FakeAssetModule()

            def refuse(blob_path, message=message):
                raise ProcedureError(message)

            fake.p_get_asset_upload_url = refuse
            with self.assertRaises(ProcedureError) as ctx:
                upload_asset(fake, self.path, scope="mine-a")
            self.assertEqual(str(ctx.exception), message)
            self.assertEqual(self.puts, [])
            self.assertNotIn("register_file", fake.names())

    def test_an_answer_with_neither_url_nor_exists_fails(self):
        fake = _FakeAssetModule()
        fake.p_get_asset_upload_url = lambda blob_path: {"blob_path": blob_path, "blob_owner": ""}
        with self.assertRaisesRegex(AssetError, "neither a url nor exists"):
            upload_asset(fake, self.path, scope="mine-a")
        self.assertEqual(self.puts, [])
        self.assertNotIn("register_file", fake.names())

    def test_existing_name_is_an_error_not_a_silent_new_version(self):
        fake = _FakeAssetModule()
        fake.assets.append({"asset_id": 5, "scope": "mine-a", "name": "truck.glb"})
        with self.assertRaises(AssetError) as ctx:
            upload_asset(fake, self.path, scope="mine-a", name="Truck.GLB ")
        self.assertIn("asset_id=5", str(ctx.exception))
        self.assertNotIn("create_asset", fake.names())

    def test_admin_without_grant_finds_its_asset_via_admin_list(self):
        fake = _FakeAssetModule(admin=True, grants=())
        res = upload_asset(fake, self.path, scope="mine-a", name="Truck")
        self.assertEqual(res.asset_id, 1)
        self.assertNotIn("sql", fake.names())

    def test_non_admin_fails_before_any_write_even_when_sql_answers_empty(self):
        # The scoped-token case: /sql would answer [] for my_asset, not 403.
        fake = _FakeAssetModule(admin=False)
        with self.assertRaises(AssetError) as ctx:
            upload_asset(fake, self.path, scope="mine-a")
        self.assertIn("asset_id=", str(ctx.exception))
        self.assertNotIn("create_asset", fake.names())
        self.assertNotIn("sql", fake.names())

    def test_non_admin_new_version_by_id_still_works(self):
        fake = _FakeAssetModule(admin=False)
        fake.assets.append({"asset_id": 5, "scope": "mine-a", "name": "truck.glb"})
        self.assertEqual(upload_asset(fake, self.path, asset_id=5).asset_id, 5)

    def test_scope_required_for_a_new_asset(self):
        with self.assertRaises(ValueError):
            upload_asset(_FakeAssetModule(), self.path)

    def test_a_file_name_the_module_refuses_raises_before_the_wire(self):
        # The same vectors as the asset module's own test.
        for good in ["x.glb", "x..y.glb", "my model.glb", ".hidden", "con\u0131n$", "COM10.pak", "console.log"]:
            self.assertTrue(assets.is_plain_file_name(good), good)
        for bad in ["", ".", "..", "a/b.glb", "a\\b.glb", "a:b.glb", "x\n.glb", "x\u0085.glb", "x.glb.", "x.glb ",
                    "NUL", "nul.glb", "com1.pak", "COM0", "LPT\u00b9", "aux .txt", "CONIN$", "conout$.log"]:
            self.assertFalse(assets.is_plain_file_name(bad), bad)

        bad_path = os.path.join(tempfile.mkdtemp(), "scan 12:30.glb")
        fake = _FakeAssetModule()
        with self.assertRaises(ValueError):
            upload_asset(fake, bad_path, scope="mine-a")
        self.assertEqual(fake.calls, [])
        self.assertEqual(self.puts, [])

    def test_register_file_refused_silently_raises_and_skips_finalize(self):
        fake = _FakeAssetModule(owner="acme")
        # No blob_owner in the answer: the root path is registered and the owned module refuses it.
        fake.p_get_asset_upload_url = lambda blob_path: {"url": "https://b/x", "blob_path": "whole/x.glb"}
        with self.assertRaises(AssetError):
            upload_asset(fake, self.path, scope="mine-a")
        self.assertNotIn("finalize_publish", fake.names())

    def test_failed_put_raises_before_register(self):
        fake = _FakeAssetModule()
        self.put_mock.side_effect = lambda *a, **k: _Resp(403, text="AuthenticationFailed")
        with self.assertRaises(AssetError) as ctx:
            upload_asset(fake, self.path, scope="mine-a")
        self.assertIn("403", str(ctx.exception))
        self.assertNotIn("register_file", fake.names())

    def test_reducer_abort_propagates(self):
        fake = _FakeAssetModule()

        def refuse(**kw):
            raise ReducerError("Write access to scope 'other' required")

        fake.r_create_asset = refuse
        with self.assertRaises(ReducerError):
            upload_asset(fake, self.path, scope="other")


class UploadNewVersionTests(_UploadCase):
    def test_new_version_of_existing_asset_reuses_rendition(self):
        fake = _FakeAssetModule()
        fake.assets.append({"asset_id": 7, "scope": "mine-a", "name": "Truck"})
        fake.renditions.append({"rendition_id": 70, "asset_id": 7, "format": "glb", "current_version_id": 700})
        fake.versions.append({"version_id": 700, "asset_id": 7, "rendition_id": 70, "status": "Published"})

        res = upload_asset(fake, self.path, asset_id=7)

        self.assertNotIn("create_asset", fake.names())
        self.assertNotIn("sql", fake.names())
        self.assertEqual(res.asset_id, 7)
        self.assertEqual(res.rendition_id, 70)
        self.assertEqual(len(fake.renditions), 1)
        self.assertGreater(res.version_id, 700)
        self.assertEqual(fake.args("create_rendition_version")[0]["rendition_id"], 70)
        self.assertEqual(fake.args("finalize_publish"), [{"version_id": res.version_id}])

    def test_version_not_written_raises(self):
        fake = _FakeAssetModule()
        fake.assets.append({"asset_id": 7, "scope": "mine-a", "name": "Truck"})
        fake.r_create_rendition_version = lambda **kw: None  # refused: event row only
        with self.assertRaises(AssetError):
            upload_asset(fake, self.path, asset_id=7)
        self.put_mock.assert_not_called()


class Blake3Tests(unittest.TestCase):
    def test_missing_blake3_names_the_extra(self):
        with mock.patch.dict("sys.modules", {"blake3": None}):
            with self.assertRaises(ImportError) as ctx:
                assets._blake3_file(__file__)
        self.assertIn("turbotwin[assets]", str(ctx.exception))


class DownloadTests(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()

    def test_current_version_streams_to_file(self):
        fake = _FakeAssetModule()
        with mock.patch.object(assets.requests, "get", return_value=_Resp(200, [b"ab", b"cd"])) as get:
            path = download_asset(fake, 7, self.dir, format="GLB")
        self.assertEqual(fake.args("get_asset_download_url"), [{"asset_id": 7, "format": "glb"}])
        self.assertTrue(get.call_args.kwargs["stream"])
        self.assertEqual(path, os.path.join(self.dir, "asset-7.glb"))
        with open(path, "rb") as f:
            self.assertEqual(f.read(), b"abcd")

    def test_source_rendition_when_no_format(self):
        fake = _FakeAssetModule()
        with mock.patch.object(assets.requests, "get", return_value=_Resp(200, [b"x"])):
            download_asset(fake, 7, self.dir)
        self.assertEqual(fake.args("get_asset_download_url"), [{"asset_id": 7, "format": None}])

    def test_pinned_version_presigns_its_primary_blob(self):
        fake = _FakeAssetModule()
        fake.assets.append({"asset_id": 7, "scope": "mine-a", "name": "T"})
        fake.versions.append({"version_id": 700, "asset_id": 7, "rendition_id": 70, "status": "Published"})
        fake.files += [
            {"file_id": 1, "version_id": 700, "is_primary": False, "blob_path": "acme/whole/lod1.glb"},
            {"file_id": 2, "version_id": 700, "is_primary": True, "blob_path": "acme/whole/main.glb"},
        ]
        with mock.patch.object(assets.requests, "get", return_value=_Resp(200, [b"x"])):
            path = download_asset(fake, 7, self.dir, version_id=700)
        self.assertEqual(fake.args("get_blob_download_url"), [{"blob_path": "acme/whole/main.glb"}])
        self.assertTrue(path.endswith("asset-7-v700.glb"))

    def test_interrupted_transfer_removes_partial_file(self):
        fake = _FakeAssetModule()
        resp = _Resp(200, [b"ab", OSError("connection reset")])
        with mock.patch.object(assets.requests, "get", return_value=resp):
            with self.assertRaises(OSError):
                download_asset(fake, 7, self.dir)
        self.assertEqual(os.listdir(self.dir), [])

    def test_http_error_raises(self):
        with mock.patch.object(assets.requests, "get", return_value=_Resp(404, text="BlobNotFound")):
            with self.assertRaises(AssetError):
                download_asset(_FakeAssetModule(), 7, self.dir)


class IngestionTests(unittest.TestCase):
    def _fake(self):
        fake = _FakeAssetModule()
        fake.assets.append({"asset_id": 7, "scope": "mine-a", "name": "T"})
        return fake

    def test_lod_bake_request_args(self):
        fake = self._fake()
        rid = request_ingestion(fake, 7, 70, "lod_bake", lod_spec="1.0:2048,0.25:1024")
        (req,) = fake.ingestions
        self.assertEqual(req["request_id"], rid)
        self.assertEqual(
            {k: req[k] for k in ("format", "scope", "converter", "asset_id", "source_rendition_id", "operation", "lod_spec", "geo_origin", "source_url", "target_module")},
            {"format": "glb", "scope": "mine-a", "converter": "blender", "asset_id": 7, "source_rendition_id": 70,
             "operation": "lod_bake", "lod_spec": "1.0:2048,0.25:1024", "geo_origin": "", "source_url": "", "target_module": ""},
        )

    def test_tile_mesh_targets_3dtiles_and_convert_sends_empty_operation(self):
        fake = self._fake()
        request_ingestion(fake, 7, 70, "tile_mesh", geo_origin="-110.5,31.4,1500")
        request_ingestion(fake, 7, 70, "convert", format="USD")
        self.assertEqual([(r["operation"], r["format"]) for r in fake.ingestions], [("tile_mesh", "3dtiles"), ("", "usd")])
        self.assertEqual(fake.ingestions[0]["geo_origin"], "-110.5,31.4,1500")

    def test_inspect_carries_the_source_format(self):
        fake = self._fake()
        fake.renditions.append({"rendition_id": 70, "asset_id": 7, "format": "zip", "current_version_id": 100})
        request_ingestion(fake, 7, 70, "inspect")
        (req,) = fake.ingestions
        self.assertEqual((req["operation"], req["format"], req["geo_origin"]), ("inspect", "zip", ""))

    def test_bad_arguments_raise_before_the_wire(self):
        fake = self._fake()
        with self.assertRaises(ValueError):
            request_ingestion(fake, 7, 70, "explode")
        with self.assertRaises(ValueError):
            request_ingestion(fake, 7, 70, "convert")
        self.assertEqual(fake.ingestions, [])

    def test_module_refusal_surfaces_as_procedure_error(self):
        fake = self._fake()
        fake.grants = set()
        with self.assertRaises(ProcedureError):
            request_ingestion(fake, 7, 70, "lod_bake")


if __name__ == "__main__":
    unittest.main()

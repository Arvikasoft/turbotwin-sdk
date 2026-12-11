/**
 * Mocked-orchestration test for asset-tools (the
 * local half, plus download and ingestion). Drives upload / download /
 * ingestion / link against a fake asset/core connection with the HTTP (blob
 * PUT/GET) layer stubbed, asserting the reducer/procedure chain,
 * object-parameter usage, content-addressed blob path, streamed transfers,
 * and the AssetModule enum on links. No live cloud needed.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { blake3 } from 'hash-wasm';
import { z } from 'zod';
import {
  uploadAssetOnConnection,
  downloadAssetOnConnection,
  linkModelAssetOnConnection,
  linkTwinAssetOnConnection,
  createAssetTools,
} from '../src/tools/asset-tools.ts';
import { withSql } from './fake-conn.mjs';

function tmpDir() {
  return fs.mkdtempSync(path.join(os.tmpdir(), 'tt-asset-test-'));
}

function tmpFile(name, bytes) {
  const p = path.join(tmpDir(), name);
  fs.writeFileSync(p, bytes);
  return p;
}

/** Drain a fetch body (a stream / async iterable) to one Buffer. */
async function drain(body) {
  const chunks = [];
  for await (const c of body) chunks.push(Buffer.from(c));
  return Buffer.concat(chunks);
}

/** Run fn with globalThis.fetch replaced. */
async function withFetch(fake, fn) {
  const orig = globalThis.fetch;
  globalThis.fetch = fake;
  try {
    return await fn();
  } finally {
    globalThis.fetch = orig;
  }
}

/**
 * Minimal fake of a generated table accessor with onInsert/iter/_emit. With `subs`, an event row
 * reaches the client only while a subscription is applied (`subs.live`), as on a connection with
 * no standing subscription of the table.
 */
function fakeTable(subs) {
  const handlers = new Set();
  const rows = [];
  return {
    _emit(row) {
      if (subs && subs.live === 0) return;
      rows.push(row);
      for (const h of handlers) h(undefined, row);
    },
    onInsert(h) {
      handlers.add(h);
    },
    removeOnInsert(h) {
      handlers.delete(h);
    },
    iter() {
      return rows;
    },
  };
}

/** Fake asset DbConnection that emits `*_event` rows keyed by request_id. */
function makeFakeAssetConn() {
  const calls = {};
  const subs = { live: 0 };
  const db = {
    asset_created_event: fakeTable(subs),
    asset_rendition_created_event: fakeTable(subs),
    asset_version_created_event: fakeTable(subs),
    asset_file_registered_event: fakeTable(subs),
    my_asset_rendition: fakeTable(), // empty → forces the create-rendition path
    my_asset: fakeTable(),
    my_asset_file: fakeTable(),
    my_asset_ingestion_requests: fakeTable(),
  };
  let next = 100n;
  const record = (name, args) => {
    (calls[name] ??= []).push(args);
  };

  const reducers = {
    async createAsset(args) {
      record('createAsset', args);
      db.asset_created_event._emit({ requestId: args.requestId, assetId: (next += 1n) });
    },
    async createRendition(args) {
      record('createRendition', args);
      db.asset_rendition_created_event._emit({ requestId: args.requestId, renditionId: (next += 1n) });
    },
    async createRenditionVersion(args) {
      record('createRenditionVersion', args);
      db.asset_version_created_event._emit({ requestId: args.requestId, versionId: (next += 1n) });
    },
    async registerFile(args) {
      record('registerFile', args);
      db.asset_file_registered_event._emit({ requestId: args.requestId, fileId: (next += 1n) });
    },
    async finalizePublish(args) {
      record('finalizePublish', args);
    },
  };

  const procedures = {
    async getAssetUploadUrl(args) {
      record('getAssetUploadUrl', args);
      return JSON.stringify({ success: true, data: { url: 'https://blob.example/put?sig=x', blob_path: args.blobPath, expires_in: 900 } });
    },
    async getAssetDownloadUrl(args) {
      record('getAssetDownloadUrl', args);
      return JSON.stringify({ success: true, data: { url: 'https://blob.example/whole/abc.glb?sig=r', expires_in: 900 } });
    },
    async getBlobDownloadUrl(args) {
      record('getBlobDownloadUrl', args);
      return JSON.stringify({ success: true, data: { url: `https://blob.example/${args.blobPath}?sig=r`, expires_in: 900 } });
    },
    async requestAssetIngestion(args) {
      record('requestAssetIngestion', args);
      return JSON.stringify({ success: true, data: { queued: true } });
    },
  };

  return {
    identity: { toHexString: () => 'deadbeef' },
    // Applies a moment later, as on a real connection: a reducer called before that loses its event.
    subscriptionBuilder() {
      let applied = () => {};
      const b = {
        onApplied: (f) => ((applied = f), b),
        onError: () => b,
        subscribe: () => {
          let on = false;
          setTimeout(() => ((on = true), (subs.live += 1), applied()), 1);
          return { unsubscribe: () => on && ((on = false), (subs.live -= 1)) };
        },
      };
      return b;
    },
    db,
    reducers,
    procedures,
    calls,
  };
}

test('upload_asset drives the full reducer/procedure chain with object params', async () => {
  const conn = makeFakeAssetConn();
  const bytes = new Uint8Array([1, 2, 3, 4, 5]);
  const expectedHash = await blake3(bytes);

  // Stub the blob PUT; drain the streamed body inside the call, as undici does.
  let put = null;
  const res = await withFetch(
    async (url, init) => {
      put = { url, init, sent: await drain(init.body) };
      return { ok: true, status: 200, text: async () => '' };
    },
    () =>
      uploadAssetOnConnection(conn, {
        filePath: tmpFile('haultruck_CAT_777.glb', bytes),
        name: 'HaulTruck',
        scope: 'test-project',
        format: 'glb',
      }),
  );

  // Content-addressed blob path.
  assert.equal(res.hash, expectedHash);
  assert.equal(res.blobPath, `whole/${expectedHash}.glb`);

  // Each reducer/procedure got exactly ONE object argument (positional args
  // silently fail on the 2.x SDK — this guards the object-parameter contract).
  for (const name of ['createAsset', 'createRendition', 'createRenditionVersion', 'registerFile', 'finalizePublish', 'getAssetUploadUrl']) {
    assert.equal(conn.calls[name]?.length, 1, `${name} called exactly once`);
  }

  const createAsset = conn.calls.createAsset[0];
  assert.equal(createAsset.name, 'HaulTruck');
  assert.equal(createAsset.scope, 'test-project');
  assert.deepEqual(createAsset.category, { tag: 'Model3D' });

  const createRendition = conn.calls.createRendition[0];
  assert.equal(createRendition.assetId, res.assetId);
  assert.equal(createRendition.format, 'glb');
  assert.deepEqual(createRendition.category, { tag: 'Model3D' });

  assert.equal(conn.calls.createRenditionVersion[0].renditionId, res.renditionId);

  // Presign asked for the content-addressed path.
  assert.equal(conn.calls.getAssetUploadUrl[0].blobPath, `whole/${expectedHash}.glb`);

  // Blob PUT: right URL, BlockBlob header, the file STREAMED (not a buffer)
  // with an explicit length — Put Blob rejects chunked transfer encoding.
  assert.equal(put.url, 'https://blob.example/put?sig=x');
  assert.equal(put.init.method, 'PUT');
  assert.equal(put.init.headers['x-ms-blob-type'], 'BlockBlob');
  assert.equal(put.init.headers['content-length'], '5');
  assert.equal(put.init.duplex, 'half');
  assert.ok(!(put.init.body instanceof Uint8Array), 'body is a stream, not a buffer');
  assert.deepEqual(new Uint8Array(put.sent), bytes);

  const registerFile = conn.calls.registerFile[0];
  assert.equal(registerFile.versionId, res.versionId);
  assert.equal(registerFile.isPrimary, true);
  assert.equal(registerFile.hash, expectedHash);
  assert.equal(registerFile.blobPath, `whole/${expectedHash}.glb`);
  assert.equal(registerFile.sizeBytes, BigInt(bytes.byteLength));
  assert.equal(registerFile.chunkSize, 0);

  assert.equal(conn.calls.finalizePublish[0].versionId, res.versionId);

  // Returned ids are the emitted ones (monotonic from 100n).
  assert.ok(res.assetId < res.renditionId && res.renditionId < res.versionId && res.versionId < res.fileId);
});

test('upload_asset surfaces a blob PUT failure', async () => {
  const conn = makeFakeAssetConn();
  await withFetch(
    async () => ({ ok: false, status: 403, text: async () => 'AuthenticationFailed' }),
    () =>
      assert.rejects(
        () => uploadAssetOnConnection(conn, { filePath: tmpFile('x.glb', new Uint8Array([9])), name: 'x', scope: 's', format: 'glb' }),
        /blob PUT failed: 403/,
      ),
  );
});

// A path some row of the asset module references gets no write URL
// unless the caller is Admin or Uploader; the module answers `exists` instead.
// Paths are content-addressed, so the stored blob is these very bytes: no PUT,
// and the upload carries on to register_file.
test('upload_asset skips the PUT for a path the module answers exists and registers it as usual', async () => {
  const conn = makeFakeAssetConn();
  const bytes = new Uint8Array([1, 2, 3, 4, 5]);
  const expectedHash = await blake3(bytes);
  conn.procedures.getAssetUploadUrl = async (args) => {
    (conn.calls.getAssetUploadUrl ??= []).push(args);
    return JSON.stringify({ success: true, data: { exists: true, blob_path: args.blobPath, blob_owner: 'acme' } });
  };

  const res = await withFetch(
    async () => {
      throw new Error('the stored blob must not be uploaded again');
    },
    () => uploadAssetOnConnection(conn, { filePath: tmpFile('dup.glb', bytes), name: 'Dup', scope: 'test-project', format: 'glb' }),
  );

  assert.equal(res.blobPath, `whole/${expectedHash}.glb`);
  assert.equal(conn.calls.getAssetUploadUrl.length, 1);
  const registerFile = conn.calls.registerFile[0];
  assert.equal(registerFile.versionId, res.versionId);
  assert.equal(registerFile.blobPath, `whole/${expectedHash}.glb`);
  assert.equal(registerFile.hash, expectedHash);
  assert.equal(registerFile.sizeBytes, BigInt(bytes.byteLength));
  assert.equal(conn.calls.finalizePublish[0].versionId, res.versionId, 'the version is published');
});

// Only an `exists` answer skips the upload. Any refusal of the write URL (no write
// access, a missing broker) still fails it, and so does an answer with no url and
// no exists.
test('upload_asset still fails when the write URL is refused', async () => {
  for (const error of ['Writer access required', 'infra broker not configured (set_infra_broker_config)']) {
    const conn = makeFakeAssetConn();
    conn.procedures.getAssetUploadUrl = async () => JSON.stringify({ success: false, error });
    await withFetch(
      async () => {
        throw new Error('nothing may be uploaded');
      },
      () =>
        assert.rejects(
          () => uploadAssetOnConnection(conn, { filePath: tmpFile('x.glb', new Uint8Array([9])), name: 'x', scope: 's', format: 'glb' }),
          (err) => err.message === error,
        ),
    );
    assert.equal(conn.calls.registerFile, undefined, `${error}: nothing is registered`);
  }
});

test('upload_asset fails on an answer with neither a url nor exists', async () => {
  const conn = makeFakeAssetConn();
  conn.procedures.getAssetUploadUrl = async (args) => JSON.stringify({ success: true, data: { blob_path: args.blobPath } });
  await withFetch(
    async () => {
      throw new Error('nothing may be uploaded');
    },
    () =>
      assert.rejects(
        () => uploadAssetOnConnection(conn, { filePath: tmpFile('y.glb', new Uint8Array([8])), name: 'y', scope: 's', format: 'glb' }),
        /neither a url nor exists/,
      ),
  );
  assert.equal(conn.calls.registerFile, undefined);
});

// get_asset_upload_url's owner contract, as the web app and the Python SDK
// follow it: the answer names the org's `blob_owner`, a root answer is presigned
// once more with the owned path `{owner}/whole/...`, and the PUT and register_file
// use the path that answer names.
function presignWithOwner(conn, owner, extra = () => ({})) {
  conn.procedures.getAssetUploadUrl = async (args) => {
    (conn.calls.getAssetUploadUrl ??= []).push(args);
    const data = { url: `https://blob.example/${args.blobPath}?sig=w`, blob_path: args.blobPath, blob_owner: owner, expires_in: 900, ...extra(args) };
    return JSON.stringify({ success: true, data });
  };
}

const okPut =
  (puts = []) =>
  async (url, init) => {
    puts.push(url);
    await drain(init.body);
    return { ok: true, status: 200, text: async () => '' };
  };

test("upload_asset learns the org's blob owner and uploads to the owned path, presigning once more", async () => {
  const conn = makeFakeAssetConn();
  presignWithOwner(conn, 'acme');
  const bytes = new Uint8Array([1, 2, 3]);
  const hash = await blake3(bytes);
  const puts = [];

  const res = await withFetch(okPut(puts), () =>
    uploadAssetOnConnection(conn, { filePath: tmpFile('mill.glb', bytes), name: 'Mill', scope: 's', format: 'glb' }),
  );

  assert.deepEqual(
    conn.calls.getAssetUploadUrl.map((a) => a.blobPath),
    [`whole/${hash}.glb`, `acme/whole/${hash}.glb`],
  );
  assert.deepEqual(puts, [`https://blob.example/acme/whole/${hash}.glb?sig=w`]);
  assert.equal(conn.calls.registerFile[0].blobPath, `acme/whole/${hash}.glb`);
  assert.equal(res.blobPath, `acme/whole/${hash}.glb`);
});

test('a later upload on the same connection presigns the owned path at once', async () => {
  const conn = makeFakeAssetConn();
  presignWithOwner(conn, 'acme');
  await withFetch(okPut(), () => uploadAssetOnConnection(conn, { filePath: tmpFile('a.glb', new Uint8Array([1])), name: 'A', scope: 's', format: 'glb' }));
  conn.calls.getAssetUploadUrl = [];
  const bytes = new Uint8Array([2]);
  const hash = await blake3(bytes);

  await withFetch(okPut(), () => uploadAssetOnConnection(conn, { filePath: tmpFile('b.glb', bytes), name: 'B', scope: 's', format: 'glb' }));

  assert.deepEqual(
    conn.calls.getAssetUploadUrl.map((a) => a.blobPath),
    [`acme/whole/${hash}.glb`],
  );
  assert.equal(conn.calls.registerFile[1].blobPath, `acme/whole/${hash}.glb`);
});

test('an exists answer on the owned presign skips the PUT and registers the owned path', async () => {
  const conn = makeFakeAssetConn();
  presignWithOwner(conn, 'acme', (args) => (args.blobPath.startsWith('acme/') ? { exists: true, url: undefined } : {}));
  const bytes = new Uint8Array([7, 7]);
  const hash = await blake3(bytes);

  const res = await withFetch(
    async () => {
      throw new Error('the stored blob must not be uploaded again');
    },
    () => uploadAssetOnConnection(conn, { filePath: tmpFile('dup.glb', bytes), name: 'Dup', scope: 's', format: 'glb' }),
  );

  assert.equal(conn.calls.getAssetUploadUrl.length, 2);
  assert.equal(conn.calls.registerFile[0].blobPath, `acme/whole/${hash}.glb`);
  assert.equal(res.blobPath, `acme/whole/${hash}.glb`);
});

test('a rendition gets the category of its format, as the launcher and the webclient give it', async () => {
  for (const [format, tag] of [
    ['glb', 'Model3D'],
    ['usdz', 'Model3D'],
    ['ifc', 'Bim'],
    ['BIM', 'Bim'],
    ['pak', 'Pak'],
    ['png', 'Icon'],
    ['webp', 'Icon'],
  ]) {
    const conn = makeFakeAssetConn();
    await withFetch(okPut(), () => uploadAssetOnConnection(conn, { filePath: tmpFile(`x.${format}`, new Uint8Array([3])), name: 'x', scope: 's', format }));
    assert.deepEqual(conn.calls.createRendition[0].category, { tag }, format);
    assert.deepEqual(conn.calls.createAsset[0].category, { tag: 'Model3D' }, `${format}: the asset itself stays Model3D, as in the webclient`);
  }
});

test('upload_asset with assetId publishes a new version of the existing rendition', async () => {
  const conn = makeFakeAssetConn();
  conn.db.my_asset_rendition._emit({ renditionId: 8n, assetId: 7n, format: 'GLB' });

  const res = await withFetch(
    async (_url, init) => {
      await drain(init.body);
      return { ok: true, status: 200, text: async () => '' };
    },
    () => uploadAssetOnConnection(conn, { filePath: tmpFile('road.glb', new Uint8Array([4, 2])), assetId: 7n, name: 'ignored', format: 'glb' }),
  );

  assert.equal(conn.calls.createAsset, undefined, 'no new asset');
  assert.equal(conn.calls.createRendition, undefined, 'reuses the (asset, glb) rendition');
  assert.equal(res.assetId, 7n);
  assert.equal(res.renditionId, 8n);
  assert.equal(conn.calls.createRenditionVersion[0].renditionId, 8n);
  assert.equal(conn.calls.finalizePublish[0].versionId, res.versionId);
});

test('upload_asset tool refuses a file name that the module refuses, before it uploads', async () => {
  const conn = makeFakeAssetConn();
  const [upload] = createAssetTools({ connections: { asset: conn } });
  const out = JSON.parse((await upload.handler({ path: tmpFile('scan 12:30.glb', new Uint8Array([1])), scope: 'p' })).content[0].text);
  assert.match(out.error, /Nothing was uploaded/);
  assert.equal(conn.calls.createAsset, undefined);
  assert.equal(conn.calls.createRenditionVersion, undefined);
});

test('upload_asset tool refuses a new asset without a scope', async () => {
  const conn = makeFakeAssetConn();
  const [upload] = createAssetTools({ connections: { asset: conn } });
  const out = JSON.parse((await upload.handler({ path: tmpFile('a.glb', new Uint8Array([1])) })).content[0].text);
  assert.match(out.error, /scope/);
  assert.equal(conn.calls.createAsset, undefined);
});

test('download_asset streams the current version to a temp file', async () => {
  const conn = makeFakeAssetConn();
  const bytes = new Uint8Array([7, 7, 7]);
  let got = null;
  const res = await withFetch(
    async (url) => {
      got = url;
      return new Response(bytes);
    },
    () => downloadAssetOnConnection(conn, { assetId: 42n, format: 'GLB' }),
  );

  assert.deepEqual(conn.calls.getAssetDownloadUrl[0], { assetId: 42n, format: 'glb' });
  assert.equal(got, 'https://blob.example/whole/abc.glb?sig=r');
  assert.equal(path.basename(res.path), 'asset-42.glb');
  assert.ok(res.path.startsWith(os.tmpdir()));
  assert.equal(res.sizeBytes, 3);
  assert.deepEqual(new Uint8Array(fs.readFileSync(res.path)), bytes);
});

test("download_asset with versionId presigns that version's primary blob into destDir", async () => {
  const conn = makeFakeAssetConn();
  conn.db.my_asset_file._emit({ versionId: 5n, isPrimary: false, blobPath: 'whole/lod1.glb', filename: 'lod1.glb' });
  conn.db.my_asset_file._emit({ versionId: 5n, isPrimary: true, blobPath: 'whole/v5.glb', filename: '../../escape.glb' });
  const dir = path.join(tmpDir(), 'nested');

  const res = await withFetch(
    async () => new Response(new Uint8Array([1])),
    () => downloadAssetOnConnection(conn, { assetId: 42n, versionId: 5n, destDir: dir }),
  );

  assert.deepEqual(conn.calls.getBlobDownloadUrl[0], { blobPath: 'whole/v5.glb' });
  assert.equal(conn.calls.getAssetDownloadUrl, undefined);
  assert.equal(res.path, path.join(dir, 'asset-42-v5.glb'), 'named from ids, not the stored filename');
});

test('download_asset removes the partial file when the stream breaks', async () => {
  const conn = makeFakeAssetConn();
  const dir = tmpDir();
  const body = new ReadableStream({
    start(c) {
      c.enqueue(new Uint8Array([1, 2]));
      c.error(new Error('connection reset'));
    },
  });
  await withFetch(
    async () => new Response(body),
    () => assert.rejects(() => downloadAssetOnConnection(conn, { assetId: 42n, destDir: dir }), /connection reset/),
  );
  assert.deepEqual(fs.readdirSync(dir), []);

  await withFetch(
    async () => new Response('missing', { status: 404 }),
    () => assert.rejects(() => downloadAssetOnConnection(conn, { assetId: 42n, destDir: dir }), /blob GET failed: 404/),
  );
});

test("request_ingestion queues a rendition-mode job with the asset's own scope", async () => {
  const conn = makeFakeAssetConn();
  conn.db.my_asset._emit({ assetId: 7n, scope: 'pit-project' });
  const tools = createAssetTools({ connections: { asset: conn } });
  const request = tools.find((t) => t.name === 'request_ingestion');

  const out = JSON.parse((await request.handler({ asset_id: '7', rendition_id: 8, operation: 'lod_bake' })).content[0].text);
  const call = conn.calls.requestAssetIngestion[0];
  assert.equal(out.request_id, call.requestId.toString());
  assert.deepEqual(
    { ...call, requestId: undefined },
    {
      requestId: undefined,
      sourceUrl: '',
      targetModule: '',
      format: 'glb',
      scope: 'pit-project',
      converter: 'blender',
      assetId: 7n,
      sourceRenditionId: 8n,
      operation: 'lod_bake',
      lodSpec: '',
      geoOrigin: '',
    },
  );

  await request.handler({ asset_id: 7, rendition_id: 8, operation: 'tile_mesh', geo_origin: '1,2,3' });
  assert.equal(conn.calls.requestAssetIngestion[1].format, '3dtiles');
  assert.equal(conn.calls.requestAssetIngestion[1].geoOrigin, '1,2,3');

  // A plain conversion sends operation "" (as the webclient does) and needs a format.
  await request.handler({ asset_id: 7, rendition_id: 8, operation: 'convert', format: 'GLB' });
  assert.equal(conn.calls.requestAssetIngestion[2].operation, '');
  assert.equal(conn.calls.requestAssetIngestion[2].format, 'glb');
  await assert.rejects(() => request.handler({ asset_id: 7, rendition_id: 8, operation: 'convert' }), /needs a target format/);
  await assert.rejects(() => request.handler({ asset_id: 99, rendition_id: 8, operation: 'lod_bake' }), /not visible in my_asset/);
  assert.equal(conn.calls.requestAssetIngestion.length, 3);
});

test('request_ingestion surfaces a failure envelope', async () => {
  const conn = makeFakeAssetConn();
  conn.db.my_asset._emit({ assetId: 7n, scope: 's' });
  conn.procedures.requestAssetIngestion = async () => JSON.stringify({ success: false, error: "Writer access to scope 's' required" });
  const request = createAssetTools({ connections: { asset: conn } }).find((t) => t.name === 'request_ingestion');
  await assert.rejects(() => request.handler({ asset_id: 7, rendition_id: 8, operation: 'lod_bake' }), /Writer access/);
});

test("ingestion_status reads the caller's request row", async () => {
  const conn = makeFakeAssetConn();
  conn.db.my_asset_ingestion_requests._emit({
    requestId: 123456789012345678901234567890n,
    status: { tag: 'Building' },
    progressStage: 'decimate',
    progressPct: 40,
    error: undefined,
    operation: 'lod_bake',
    format: 'glb',
    assetId: 7n,
    updatedAt: { toDate: () => new Date('2026-10-01T00:00:00Z') },
  });
  const status = createAssetTools({ connections: { asset: conn } }).find((t) => t.name === 'ingestion_status');

  const out = JSON.parse((await status.handler({ request_id: '123456789012345678901234567890' })).content[0].text);
  assert.deepEqual(out, {
    request_id: '123456789012345678901234567890',
    status: 'Building',
    progress_stage: 'decimate',
    progress_pct: 40,
    error: null,
    operation: 'lod_bake',
    format: 'glb',
    asset_id: '7',
    updated_at: '2026-10-01T00:00:00.000Z',
  });

  const missing = JSON.parse((await status.handler({ request_id: '1' })).content[0].text);
  assert.match(missing.error, /No ingestion request 1/);
});

/** A fake core connection. The legacy `set*Asset` reducers are stubbed only so
 *  the "must not write the legacy row" assertions below can catch a call. */
function fakeCore(calls) {
  return {
    reducers: {
      async setModelAsset(a) {
        calls.setModelAsset = a;
      },
      async setTwinAsset(a) {
        calls.setTwinAsset = a;
      },
      async setModelAssetBindingScoped(a) {
        calls.setModelAssetBindingScoped = a;
      },
      async setTwinAssetBindingScoped(a) {
        calls.setTwinAssetBindingScoped = a;
      },
    },
  };
}

// Links go to the format-FREE binding and NEVER the legacy row — a legacy
// write makes core's sync_*_binding re-collapse the binding onto it, which is
// how agent-driven bulk linking would revert hand-moved bindings.
test('link_* writes the format-free binding', async () => {
  const calls = {};
  const core = fakeCore(calls);

  await linkModelAssetOnConnection(core, 'dtmi:com:example:HaulTruck;1', 42n, 'demo');
  assert.equal(calls.setModelAsset, undefined, 'must not write the legacy row');
  const mb = calls.setModelAssetBindingScoped;
  assert.equal(mb.dtmi, 'dtmi:com:example:HaulTruck;1');
  assert.equal(mb.assetScope, 'demo');
  assert.equal(mb.assetModuleAssetId, 42n);
  assert.equal(mb.assetPath, '#42'); // reducer rejects empty
  assert.equal(mb.format, undefined, 'a binding is format-free');

  await linkTwinAssetOnConnection(core, 'truck-01', 7n, '');
  assert.equal(calls.setTwinAsset, undefined, 'must not write the legacy row');
  assert.equal(calls.setTwinAssetBindingScoped.twinId, 'truck-01');
  assert.equal(calls.setTwinAssetBindingScoped.assetModuleAssetId, 7n);
  assert.equal(calls.setTwinAssetBindingScoped.assetScope, '');
});

test('asset tools take u64/u128 ids as decimal strings, never as JSON numbers', async () => {
  const conn = makeFakeAssetConn();
  const tools = createAssetTools({ connections: { asset: conn } });
  const idFields = {
    upload_asset: ['asset_id'],
    download_asset: ['asset_id', 'version_id'],
    request_ingestion: ['asset_id', 'rendition_id'],
    ingestion_status: ['request_id'],
    link_model_asset: ['asset_id'],
    link_twin_asset: ['asset_id'],
    delete_asset: ['asset_id'],
  };
  for (const [name, fields] of Object.entries(idFields)) {
    const tool = tools.find((t) => t.name === name);
    const props = z.toJSONSchema(tool.inputSchema, { io: 'input' }).properties;
    for (const f of fields) {
      // A schema that also offers `number` lets the client send the id as one, and
      // JSON.parse has already rounded it (2^64-1 -> 2^64) before any schema runs.
      assert.equal(props[f].type, 'string', `${name}.${f} must advertise a string only`);
      const num = tool.inputSchema.shape[f].safeParse(JSON.parse('18446744073709551615'));
      assert.equal(num.success, false, `${name}.${f} accepted a JSON number`);
      assert.match(num.error.issues[0].message, /2\^53/, `${name}.${f} must tell the client why a number is refused`);
      assert.equal(tool.inputSchema.shape[f].safeParse('12abc').success, false, `${name}.${f} accepted a non-decimal id`);
    }
  }

  conn.db.my_asset_ingestion_requests._emit({ requestId: 18446744073709551615n, status: { tag: 'Pending' }, assetId: 7n, format: 'glb' });
  const status = tools.find((t) => t.name === 'ingestion_status');
  // As the MCP SDK does: parse the arguments with the tool's schema, then call the handler.
  const args = status.inputSchema.parse({ request_id: ' 18446744073709551615 ' });
  const out = JSON.parse((await status.handler(args)).content[0].text);
  assert.equal(out.request_id, '18446744073709551615');
  assert.equal(out.status, 'Pending');
});

function deleteAssetSetup({ twinBindings = [], modelBindings = [], envelope } = {}) {
  const deleted = [];
  const asset = {
    procedures: {
      async deleteAsset(a) {
        deleted.push(a);
        return JSON.stringify(envelope ?? { success: true, data: { deletedVersions: 2, freedChunks: 5 } });
      },
    },
  };
  const table = (rows) => ({ iter: () => rows });
  // The core reads the bindings one-off: the fake's tables stand for the database.
  const core = withSql({ db: { twin_asset_binding: table(twinBindings), model_asset_binding: table(modelBindings) } });
  const tool = createAssetTools({ connections: { asset, core } }).find((t) => t.name === 'delete_asset');
  return { tool, deleted };
}

const moduleBinding = (extra) => ({ assetSource: { tag: 'AssetModule' }, ...extra });

test('delete_asset refuses while a twin or model binding references the asset, and does not call the procedure', async () => {
  const { tool, deleted } = deleteAssetSetup({
    twinBindings: [moduleBinding({ twinId: 'truck-01', assetModuleAssetId: 42n }), moduleBinding({ twinId: 'other', assetModuleAssetId: 7n })],
    modelBindings: [moduleBinding({ dtmi: 'dtmi:com:example:HaulTruck;1', assetModuleAssetId: 42n })],
  });
  const out = JSON.parse((await tool.handler({ asset_id: '42' })).content[0].text);
  assert.match(out.error, /still referenced/);
  assert.deepEqual(out.referenced_by, { twin_ids: ['truck-01'], model_dtmis: ['dtmi:com:example:HaulTruck;1'] });
  assert.equal(deleted.length, 0);
});

test('delete_asset calls deleteAsset with the id when nothing references it and returns the result', async () => {
  const { tool, deleted } = deleteAssetSetup({ twinBindings: [moduleBinding({ twinId: 'other', assetModuleAssetId: 7n })] });
  const out = JSON.parse((await tool.handler({ asset_id: '42' })).content[0].text);
  assert.deepEqual(deleted, [{ assetId: 42n }]);
  assert.equal(out.deleted, true);
  assert.equal(out.asset_id, '42');
  assert.equal(out.deletedVersions, 2);
});

test("delete_asset returns the procedure's refusal (no Admin, no Writer of the scope) as an error", async () => {
  const { tool } = deleteAssetSetup({ envelope: { success: false, error: "Writer access to scope 'proj' required" } });
  await assert.rejects(() => tool.handler({ asset_id: '42' }), /Writer access to scope 'proj' required/);
});

test('delete_asset deletes nothing when the core module is not connected', async () => {
  const deleted = [];
  const asset = { procedures: { deleteAsset: async (a) => deleted.push(a) } };
  const tool = createAssetTools({ connections: { asset } }).find((t) => t.name === 'delete_asset');
  const out = JSON.parse((await tool.handler({ asset_id: '42' })).content[0].text);
  assert.match(out.error, /switch_project/);
  assert.equal(deleted.length, 0);
});

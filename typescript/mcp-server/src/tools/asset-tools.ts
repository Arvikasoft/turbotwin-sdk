/**
 * Asset tools — the MCP surface for 3D-asset byte ingestion.
 *
 * `upload_asset` follows the web app's SAS-direct upload: create_asset →
 * reuse-or-create_rendition → create_rendition_version →
 * get_asset_upload_url (broker-minted write SAS) → blob PUT ({owner}/whole/{blake3}.{ext},
 * BlockBlob) → register_file(primary) → finalize_publish. Ids come back via the
 * asset module's `*_event` tables keyed by `request_id` (awaitAssetEvent). The
 * file is hashed and PUT as a stream from disk and never enters model context.
 * With `asset_id` it skips create_asset and publishes a new version.
 *
 * `download_asset` presigns a read URL (get_asset_download_url, or
 * get_blob_download_url for a pinned version) and streams the GET to disk.
 * `request_ingestion` / `ingestion_status` start a convert / LOD bake / mesh
 * tiling job (request_asset_ingestion, over this WS connection so the admin
 * gate sees the caller) and read it back from `my_asset_ingestion_requests`.
 *
 * `link_model_asset` / `link_twin_asset` are thin wrappers over the CORE
 * `set_model_asset_binding` / `set_twin_asset_binding` reducers that fix
 * `asset_source = AssetModule` + `Some(asset_id)` so the agent can't get the
 * enum wrong. bevy resolves (dtmi|twin) → asset_id, picks a format from that
 * asset's renditions, and mints its own read SAS via get_blob_download_urls
 * from the blob paths of the my_asset_file view — the upload path sets no
 * download_url.
 */
import { z } from 'zod';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { Readable } from 'node:stream';
import { pipeline } from 'node:stream/promises';
import { createBLAKE3 } from 'hash-wasm';
import { decimalIdArg, isPlainFileName, PLAIN_FILE_NAME_RULE, readSnapshot } from '@turbotwin/sdk';
import type { ToolContext, McpToolDef } from './types.js';
import { textResult, procedureJson, ensureNeeds } from './types.js';

// The generated asset/core DbConnection has no uniform static shape for dynamic
// table accessors + reducer/procedure maps — same reason assetUploadDirect.ts
// types its connection loosely.
type AnyConnection = any;

const EVENT_TIMEOUT_MS = 30_000;

function randomU128(): bigint {
  const buf = new BigUint64Array(2);
  globalThis.crypto.getRandomValues(buf);
  return (buf[1] << 64n) | buf[0];
}

/** Table accessor on a generated DbConnection, trying snake- then camel-case. */
function accessorFor(conn: AnyConnection, tableName: string): AnyConnection {
  return conn.db?.[tableName] ?? conn.db?.[tableName.replace(/_([a-z])/g, (_: string, c: string) => c.toUpperCase())];
}

interface EventRow {
  requestId: bigint;
  error?: string | null;
  [key: string]: any;
}

/**
 * Call a reducer that reports its result through an asset-module `*_event` row
 * and await that row (port of assetUploadDirect.ts::awaitAssetEvent). Opens a
 * per-call subscription filtered by `request_id AND requested_by`, registers
 * the on_insert handler, checks rows already cached, and tears down on settle.
 * The reducer promise returned by `call` is consumed here — a wire rejection
 * rejects the await immediately (no floating promise).
 */
async function awaitAssetEvent(conn: AnyConnection, tableName: string, call: (requestId: bigint) => Promise<unknown> | void): Promise<EventRow> {
  const requestId = randomU128();
  const identityHex: string | undefined = conn.identity?.toHexString?.();
  const accessor = accessorFor(conn, tableName);
  if (!accessor) {
    throw new Error(`asset event table '${tableName}' not found on connection`);
  }

  return new Promise<EventRow>((resolve, reject) => {
    let settled = false;
    let timer: ReturnType<typeof setTimeout> | null = null;
    let subscription: AnyConnection = null;

    const finish = (action: () => void) => {
      if (settled) return;
      settled = true;
      if (timer) clearTimeout(timer);
      try {
        accessor.removeOnInsert?.(handler);
      } catch {
        /* empty */
      }
      try {
        subscription?.unsubscribe?.();
      } catch {
        /* empty */
      }
      action();
    };

    const handler = (_ctx: unknown, row: EventRow) => {
      if (row.requestId !== requestId) return;
      finish(() => {
        if (row.error) reject(new Error(row.error));
        else resolve(row);
      });
    };

    timer = setTimeout(() => finish(() => reject(new Error(`timed out waiting for ${tableName}`))), EVENT_TIMEOUT_MS);

    try {
      accessor.onInsert?.(handler);
      const fire = () => {
        if (settled) return;
        const fired = call(requestId);
        // Surface a wire-level reducer rejection instead of waiting out the timeout.
        if (fired && typeof (fired as Promise<unknown>).then === 'function') {
          (fired as Promise<unknown>).catch((err) => finish(() => reject(err instanceof Error ? err : new Error(String(err)))));
        }
        // A row may already be cached if the event landed between the reducer call
        // and handler registration on a shared (manager) subscription.
        const existing = Array.from(accessor.iter?.() ?? []) as EventRow[];
        const match = existing.find((r) => r.requestId === requestId);
        if (match) handler(undefined, match);
      };
      if (identityHex && conn.subscriptionBuilder) {
        // The reducer runs once the per-call subscription applied: a row it emits earlier never reaches
        // a client with no standing subscription of the table.
        subscription = conn
          .subscriptionBuilder()
          .onApplied(() => {
            try {
              fire();
            } catch (err) {
              finish(() => reject(err instanceof Error ? err : new Error(String(err))));
            }
          })
          .onError((_c: unknown, err: unknown) =>
            finish(() => reject(new Error(`${tableName} not subscribed: ${err instanceof Error ? err.message : String(err)}`))),
          )
          .subscribe([`SELECT * FROM ${tableName} WHERE request_id = ${requestId.toString()} AND requested_by = x'${identityHex}'`]);
      } else {
        fire();
      }
    } catch (err) {
      finish(() => reject(err instanceof Error ? err : new Error(String(err))));
    }
  });
}

export interface UploadAssetParams {
  /** Local file; its basename drives the blob extension + AssetFile.filename. */
  filePath: string;
  /** Existing asset to publish a new version of; omitted = create a new asset. */
  assetId?: bigint;
  /** Display name for a new asset. */
  name: string;
  /** Asset scope for a new asset (project/org slug the caller can write). */
  scope?: string;
  /** Rendition format string (e.g. "glb") — which format a client loads is its
   *  own choice; the twin/model link itself is format-free. */
  format: string;
  /** MIME type stored on the blob + AssetFile (default application/octet-stream). */
  contentType?: string;
}

export interface UploadAssetResult {
  assetId: bigint;
  renditionId: bigint;
  versionId: bigint;
  fileId: bigint;
  hash: string;
  blobPath: string;
}

/** A rendition's category from its format: the launcher's `category_for_format`,
 *  as the webclient's `publishRenditionFile` uses it. The module stores what the
 *  caller passes, and nothing changes it later. */
export function categoryForFormat(format: string): 'Pak' | 'Icon' | 'Bim' | 'Model3D' {
  const f = format.toLowerCase();
  if (f === 'pak') return 'Pak';
  if (['icon', 'png', 'jpg', 'jpeg', 'svg', 'webp'].includes(f)) return 'Icon';
  if (f === 'ifc' || f === 'bim') return 'Bim';
  return 'Model3D';
}

/** `{owner}/whole/{name}`, or the legacy root `whole/{name}` while the module
 *  reports no owner (the web app builds the same path). */
export function ownedWholePath(owner: string, name: string): string {
  return owner ? `${owner}/whole/${name}` : `whole/${name}`;
}

/** `blob_owner` per connection: stable for the life of the database, so it is
 *  learned from the first presign and sent with every later one. */
const blobOwners = new WeakMap<object, string>();

/**
 * A write SAS for `{owner}/whole/{name}`: get_asset_upload_url's owner contract,
 * as the web app and the Python SDK (`_presign_upload`) follow it. The first presign on a
 * connection goes out without the owner; when the answer names one, it is
 * presigned once more with the owned path rather than spend the upload on a root
 * path, and later uploads on that connection ask for the owned path at once.
 *
 * `url` is null when the module answers `exists`: a row of the asset
 * module already references the path, so it signs no write for it. Paths are
 * content-addressed, so what is stored is these very bytes: skip the PUT and
 * register `blobPath` as it is.
 */
async function presignWholeUpload(conn: AnyConnection, name: string): Promise<{ url: string | null; blobPath: string }> {
  type Presign = { url?: string; exists?: boolean; blob_path?: string; blob_owner?: string };
  const presign = (blobPath: string) => procedureJson<Presign>(() => conn.procedures.getAssetUploadUrl({ blobPath }));
  let asked = ownedWholePath(blobOwners.get(conn) ?? '', name);
  let up = await presign(asked);
  const owner = up.blob_owner ?? '';
  blobOwners.set(conn, owner);
  if (up.exists === true) return { url: null, blobPath: up.blob_path ?? asked };
  if (owner && !(up.blob_path ?? asked).startsWith(`${owner}/`)) {
    asked = ownedWholePath(owner, name);
    up = await presign(asked);
    if (up.exists === true) return { url: null, blobPath: up.blob_path ?? asked };
  }
  if (!up.url) throw new Error('get_asset_upload_url answered neither a url nor exists');
  return { url: up.url, blobPath: up.blob_path ?? asked };
}

/**
 * Upload one whole file into the asset module as a published primary rendition,
 * SAS-direct via the broker. Creates a fresh asset (or takes `assetId`), reuses
 * or creates its `(asset_id, format)` rendition slot, cuts a new version, PUTs
 * the file to the broker-minted write SAS, registers it, and finalizes. Exported
 * for the mocked-orchestration unit test and the live E2E script.
 */
export async function uploadAssetOnConnection(conn: AnyConnection, params: UploadAssetParams): Promise<UploadAssetResult> {
  const { filePath, name, scope, format } = params;
  const contentType = params.contentType ?? 'application/octet-stream';
  const filename = path.basename(filePath);
  const sizeBytes = fs.statSync(filePath).size;

  const hasher = await createBLAKE3();
  for await (const chunk of fs.createReadStream(filePath)) hasher.update(chunk);
  const hash = hasher.digest('hex');
  const ext = (filename.split('.').pop() ?? 'bin').toLowerCase();

  let assetId = params.assetId;
  if (assetId === undefined) {
    if (!scope) throw new Error('scope is required to create a new asset');
    const created = await awaitAssetEvent(conn, 'asset_created_event', (requestId) =>
      conn.reducers.createAsset({
        requestId,
        name,
        scope,
        category: { tag: 'Model3D' },
        description: '',
        tags: '',
        thumbnailUrl: undefined,
        format: undefined,
      }),
    );
    assetId = BigInt(created.assetId);
  }

  // Reuse an existing (asset_id, format) rendition slot as a new version —
  // mirrors the launcher's resolve_or_create_rendition (no-op for a fresh asset).
  const renditions = accessorFor(conn, 'my_asset_rendition');
  const existing = (
    Array.from(renditions?.iter?.() ?? []) as Array<{
      renditionId: bigint;
      assetId: bigint;
      format: string;
    }>
  ).find((r) => BigInt(r.assetId) === assetId && r.format.toLowerCase() === format.toLowerCase());

  const rendition =
    existing ??
    (await awaitAssetEvent(conn, 'asset_rendition_created_event', (requestId) =>
      conn.reducers.createRendition({
        requestId,
        assetId,
        format,
        category: { tag: categoryForFormat(format) },
        sourceRenditionId: undefined,
      }),
    ));
  const renditionId = BigInt(rendition.renditionId);

  const version = await awaitAssetEvent(conn, 'asset_version_created_event', (requestId) =>
    conn.reducers.createRenditionVersion({
      requestId,
      renditionId,
      releaseNotes: 'MCP upload_asset',
    }),
  );
  const versionId = BigInt(version.versionId);

  // The org's owned path (`{owner}/whole/...`), or no PUT at all when the module
  // answers `exists`: presignWholeUpload.
  const { url, blobPath } = await presignWholeUpload(conn, `${hash}.${ext}`);
  if (url) {
    const put = await fetch(url, {
      method: 'PUT',
      headers: {
        'x-ms-blob-type': 'BlockBlob',
        'content-type': contentType,
        // Put Blob rejects chunked transfer encoding; undici sends this length.
        'content-length': String(sizeBytes),
      },
      // One Put Blob request, so Azure's 5000 MiB Put Blob cap is the largest file this
      // uploads, with no resume. Put Block + Put Block List would lift both.
      body: fs.createReadStream(filePath),
      duplex: 'half',
    });
    if (!put.ok) {
      throw new Error(`blob PUT failed: ${put.status} ${await put.text().catch(() => '')}`);
    }
  }

  const registered = await awaitAssetEvent(conn, 'asset_file_registered_event', (requestId) =>
    conn.reducers.registerFile({
      requestId,
      versionId,
      filename,
      relativePath: filename,
      isPrimary: true,
      sizeBytes: BigInt(sizeBytes),
      hash,
      contentType,
      blobPath,
      chunkSize: 0,
      chunkCount: 0,
    }),
  );
  const fileId = BigInt(registered.fileId);

  await conn.reducers.finalizePublish({ versionId });

  return { assetId, renditionId, versionId, fileId, hash, blobPath };
}

/** Rows of a subscribed table/view in the connection's client cache. */
function cachedRows(conn: AnyConnection, tableName: string): any[] {
  return Array.from(accessorFor(conn, tableName)?.iter?.() ?? []);
}

export interface DownloadAssetParams {
  assetId: bigint;
  /** Rendition format to fetch (e.g. "glb"); omitted = the source rendition. */
  format?: string;
  /** A specific version's primary file instead of the rendition's current one. */
  versionId?: bigint;
  /** Directory to write into; omitted = a fresh temp dir. */
  destDir?: string;
}

/**
 * Download an asset rendition's primary file to disk. Presigns a read URL —
 * get_asset_download_url for the current version, get_blob_download_url for a
 * pinned version's primary file (looked up in `my_asset_file`) — and streams
 * the GET to the file. A failed transfer removes the partial file.
 */
export async function downloadAssetOnConnection(conn: AnyConnection, params: DownloadAssetParams): Promise<{ path: string; sizeBytes: number }> {
  const { assetId, format, versionId } = params;
  let url: string;
  if (versionId !== undefined) {
    const file = cachedRows(conn, 'my_asset_file').find((f) => BigInt(f.versionId) === versionId && f.isPrimary);
    if (!file) throw new Error(`version ${versionId} has no primary file visible in my_asset_file`);
    ({ url } = await procedureJson<{ url: string }>(() => conn.procedures.getBlobDownloadUrl({ blobPath: file.blobPath })));
  } else {
    ({ url } = await procedureJson<{ url: string }>(() => conn.procedures.getAssetDownloadUrl({ assetId, format: format?.toLowerCase() })));
  }
  // Named from ids + the blob's extension, never the uploader-written
  // AssetFile.filename, so a stored name cannot pick the directory.
  const filename = `asset-${assetId}${versionId !== undefined ? `-v${versionId}` : ''}${path.extname(new URL(url).pathname)}`;

  const res = await fetch(url);
  if (!res.ok || !res.body) {
    throw new Error(`blob GET failed: ${res.status} ${await res.text().catch(() => '')}`);
  }
  const dir = params.destDir ?? fs.mkdtempSync(path.join(os.tmpdir(), 'tt-asset-'));
  fs.mkdirSync(dir, { recursive: true });
  const dest = path.join(dir, filename);
  try {
    await pipeline(Readable.fromWeb(res.body), fs.createWriteStream(dest));
  } catch (err) {
    fs.rmSync(dest, { force: true });
    throw err;
  }
  return { path: dest, sizeBytes: fs.statSync(dest).size };
}

/** Target format each re-processing operation produces (convert takes one). */
const OPERATION_FORMAT: Record<string, string> = { lod_bake: 'glb', tile_mesh: '3dtiles' };

export interface RequestIngestionParams {
  assetId: bigint;
  /** Source rendition to process (must belong to `assetId`). */
  renditionId: bigint;
  operation: 'convert' | 'lod_bake' | 'tile_mesh';
  /** Target format; required for `convert`. */
  format?: string;
  /** LOD ladder for lod_bake; empty = the bake's default. */
  lodSpec?: string;
  /** "lon,lat,h" for tile_mesh; empty = a local tileset. */
  geoOrigin?: string;
}

/**
 * Queue a processing job on an existing rendition via request_asset_ingestion,
 * the same rendition-mode call the webclient makes. Scope comes from the
 * cached `my_asset` row (the procedure requires the asset's own scope).
 * Returns the request id to poll in `my_asset_ingestion_requests`.
 */
export async function requestIngestionOnConnection(conn: AnyConnection, params: RequestIngestionParams): Promise<bigint> {
  const { assetId, renditionId, operation } = params;
  const asset = cachedRows(conn, 'my_asset').find((a) => BigInt(a.assetId) === assetId);
  if (!asset) throw new Error(`asset ${assetId} not visible in my_asset`);
  const format = operation === 'convert' ? params.format : OPERATION_FORMAT[operation];
  if (!format) throw new Error(`${operation} needs a target format`);

  const requestId = randomU128();
  await procedureJson(() =>
    conn.procedures.requestAssetIngestion({
      requestId,
      sourceUrl: '',
      targetModule: '',
      format: format.toLowerCase(),
      scope: asset.scope,
      converter: 'blender',
      assetId,
      sourceRenditionId: renditionId,
      // The webclient sends "" for a plain conversion.
      operation: operation === 'convert' ? '' : operation,
      lodSpec: params.lodSpec ?? '',
      geoOrigin: params.geoOrigin ?? '',
    }),
  );
  return requestId;
}

/**
 * Link a DTDL model to an asset by writing the format-free
 * `model_asset_binding` (core `set_model_asset_binding`), the only binding
 * surface: the core module has no per-format `model_asset` / `twin_asset`
 * tables.
 */
export async function linkModelAssetOnConnection(core: AnyConnection, dtmi: string, assetId: bigint, assetScope: string): Promise<void> {
  // asset_path is display-only for AssetModule rows (resolution uses the id +
  // its renditions) but the reducer rejects an empty string — mirror the
  // webclient's `#<id>` fallback. The scoped reducer refuses an asset of
  // another project's scope.
  await core.reducers.setModelAssetBindingScoped({
    dtmi,
    assetPath: `#${assetId.toString()}`,
    assetModuleAssetId: assetId,
    assetScope,
  });
}

/** Link a single twin to an asset; see [`linkModelAssetOnConnection`] for the
 *  rationale. */
export async function linkTwinAssetOnConnection(core: AnyConnection, twinId: string, assetId: bigint, assetScope: string): Promise<void> {
  await core.reducers.setTwinAssetBindingScoped({
    twinId,
    assetPath: `#${assetId.toString()}`,
    assetModuleAssetId: assetId,
    assetScope,
  });
}

/**
 * The scope of an asset, from the asset connection's `my_asset` cache, else
 * from `get_asset_detail` (which also answers for assets the grant-filtered
 * views hide from an admin or service token). Throws when the asset does not
 * exist: the link would be a dangling binding.
 */
export async function assetScopeOf(asset: AnyConnection | undefined, assetId: bigint): Promise<string> {
  const cached = asset?.db?.myAsset
    ? (Array.from(asset.db.myAsset.iter()) as Array<{ assetId: bigint; scope: string }>).find((a) => a.assetId === assetId)
    : undefined;
  if (cached) return cached.scope;
  if (!asset?.procedures?.getAssetDetail) throw new Error(`asset ${assetId} is not in the asset cache and the asset module is not connected`);
  const raw = await asset.procedures.getAssetDetail({ assetId });
  const env = JSON.parse(typeof raw === 'string' ? raw : JSON.stringify(raw));
  const scope = env?.data?.asset?.scope ?? env?.asset?.scope;
  if (typeof scope !== 'string' || !scope) throw new Error(`asset ${assetId} not found in the asset module (${env?.error ?? 'no scope in get_asset_detail'})`);
  return scope;
}

/**
 * What in the connected project's core database points at an asset: twins in
 * `twin_asset_binding` and model DTMIs in `model_asset_binding` (the check the
 * webclient's Assets page makes before it deletes). There is no foreign key
 * across the asset and core databases, so a delete would strand these rows.
 * Read one-off, never from the cache: an empty cache must not pass a bound asset.
 * Returns `null` when the core database lacks the binding tables.
 *
 * Both tables are read whole (one row per bound twin or model), because
 * `asset_module_asset_id` is an Option and the server's SQL takes no literal for an
 * Option column. The tables hold one small row per binding, so the read stays cheap.
 */
export async function assetReferencesOnCore(core: AnyConnection, assetId: bigint): Promise<{ twinIds: string[]; dtmis: string[] } | null> {
  const { db } = await readSnapshot(core, { twin_asset_binding: null, model_asset_binding: null });
  const twins = db.twin_asset_binding as AnyConnection;
  const models = db.model_asset_binding as AnyConnection;
  if (!twins || !models) return null;
  const hits = (b: AnyConnection) => b.assetSource?.tag === 'AssetModule' && b.assetModuleAssetId != null && BigInt(b.assetModuleAssetId) === assetId;
  return {
    twinIds: (Array.from(twins.iter()) as AnyConnection[]).filter(hits).map((b) => b.twinId as string),
    dtmis: (Array.from(models.iter()) as AnyConnection[]).filter(hits).map((b) => b.dtmi as string),
  };
}

export function createAssetTools(ctx: ToolContext): McpToolDef[] {
  const assetConn = (): AnyConnection => (ctx.connections as Record<string, AnyConnection>).asset;
  const noAsset = () =>
    textResult(
      JSON.stringify(
        {
          error: 'Asset module not connected. Run switch_org for a provisioned org (its {org}-assets database) first. Check get_connection_status.',
        },
        null,
        2,
      ),
    );
  const optId = (v: unknown) => (v === undefined || v === null || v === '' ? undefined : BigInt(v as string));

  return [
    {
      name: 'upload_asset',
      description:
        "Upload a local 3D asset file (GLB/GLTF/USD/…) into the current org's asset module as a published primary rendition, then it can be linked to a model/twin. An org admin, or a Writer of the asset's project, can delete it afterwards with delete_asset. Streams the file from `path` (never into model context), BLAKE3-hashes it, stores it content-addressed in the org's own storage folder ({owner}/whole/{hash}.{ext}) via a short-lived signed upload URL, and drives the create_asset→rendition→version→register_file→finalize_publish chain. With `asset_id` it publishes a new version of that asset instead of creating one. Requires the asset module connected (run switch_org for a provisioned org first). Returns the asset/rendition/version/file ids + hash. Conversion is request_ingestion, not this tool.",
      inputSchema: z.object({
        path: z.string().describe('Absolute path to the asset file on the local filesystem (bytes never enter model context)'),
        asset_id: decimalIdArg.optional().describe('Existing asset to publish a new version of (same format = same rendition). Omit to create a new asset.'),
        scope: z
          .string()
          .optional()
          .describe(
            'Asset scope the caller can write — the project/org slug (e.g. "my-project"). Required for a new asset; ignored with asset_id. Reserved "turbotwin" is Admin/Uploader-only.',
          ),
        name: z.string().optional().describe('Display name for a new asset (defaults to the filename)'),
        format: z
          .string()
          .optional()
          .describe('Rendition format string (e.g. "glb"); each client picks the rendition it can render. Defaults to the file extension.'),
        content_type: z.string().optional().describe('MIME type for the blob PUT + AssetFile (default application/octet-stream)'),
      }),
      handler: async (args) => {
        const conn = assetConn();
        if (!conn) return noAsset();
        const filePath = args.path as string | undefined;
        if (!filePath) return textResult(JSON.stringify({ error: '`path` is required.' }, null, 2));
        if (!fs.existsSync(filePath)) return textResult(JSON.stringify({ error: `File not found: ${filePath}` }, null, 2));

        const filename = path.basename(filePath);
        // The module refuses such a name only after the upload.
        if (!isPlainFileName(filename)) {
          return textResult(
            JSON.stringify({ error: `The file name "${filename}" must have ${PLAIN_FILE_NAME_RULE}. Rename the file. Nothing was uploaded.` }, null, 2),
          );
        }
        const format = ((args.format as string | undefined) ?? filename.split('.').pop() ?? 'bin').toLowerCase();
        const scope = args.scope as string | undefined;
        const assetId = optId(args.asset_id);
        if (assetId === undefined && !scope) {
          return textResult(JSON.stringify({ error: '`scope` is required to create a new asset (or pass asset_id for a new version).' }, null, 2));
        }

        // A new version reuses the asset's rendition of that format: without the view it would make a second one.
        const note = assetId === undefined ? undefined : await ensureNeeds(ctx, { asset: ['my_asset_rendition'] });
        if (note) return textResult(JSON.stringify({ error: `${note} Nothing was uploaded.` }, null, 2));

        const res = await uploadAssetOnConnection(conn, {
          filePath,
          assetId,
          name: (args.name as string | undefined) ?? filename,
          scope,
          format,
          contentType: args.content_type as string | undefined,
        });

        return textResult(
          JSON.stringify(
            {
              uploaded: true,
              asset_id: res.assetId.toString(),
              rendition_id: res.renditionId.toString(),
              version_id: res.versionId.toString(),
              file_id: res.fileId.toString(),
              hash: res.hash,
              blob_path: res.blobPath,
              format,
              scope,
              note: 'Link it with link_model_asset / link_twin_asset. The 3D viewer fetches its own signed download URL at load — no download_url is set here.',
            },
            null,
            2,
          ),
        );
      },
    },
    {
      name: 'delete_asset',
      description:
        "Delete an asset with all its renditions, versions and files. An org admin can delete each asset, and a Writer of the project an asset belongs to (its scope) can delete that asset; an asset of the org-shared scope takes an org admin. Anyone else gets the asset module's refusal. Refuses, and deletes nothing, while a twin or model of the connected project still points at the asset (the answer names them: re-point or unlink them first). Only the connected project's core module is checked, so an asset of the org's other projects or the org-shared scope may be linked from a project this session cannot see. Requires the asset module and the core module connected (switch_org, then switch_project). Cannot be undone. Returns the module's counts of deleted versions and freed chunks.",
      inputSchema: z.object({
        asset_id: decimalIdArg.describe('The asset id to delete'),
      }),
      handler: async (args) => {
        const conn = assetConn();
        if (!conn) return noAsset();
        const core = (ctx.connections as Record<string, AnyConnection>).core;
        if (!core) {
          return textResult(
            JSON.stringify(
              { error: 'Core module not connected, so the references to the asset cannot be checked. Run switch_project first. Nothing was deleted.' },
              null,
              2,
            ),
          );
        }
        const assetId = BigInt(args.asset_id as string);
        const refs = await assetReferencesOnCore(core, assetId);
        if (!refs) {
          return textResult(
            JSON.stringify(
              { error: 'The core module has no asset binding tables, so the references to the asset cannot be checked. Nothing was deleted.' },
              null,
              2,
            ),
          );
        }
        if (refs.twinIds.length + refs.dtmis.length > 0) {
          return textResult(
            JSON.stringify(
              {
                error: `Asset ${assetId} is still referenced; nothing was deleted. Unlink or re-point these first.`,
                referenced_by: { twin_ids: refs.twinIds, model_dtmis: refs.dtmis },
              },
              null,
              2,
            ),
          );
        }
        const data = await procedureJson<Record<string, unknown>>(() => conn.procedures.deleteAsset({ assetId }));
        return textResult(JSON.stringify({ deleted: true, asset_id: assetId.toString(), ...data }, null, 2));
      },
    },
    {
      name: 'download_asset',
      description:
        "Download an asset's file to the local filesystem (bytes never enter model context): the primary file of the rendition's current version, or of `version_id`. Streams it via a short-lived signed URL. Returns the local path + size. Requires the asset module connected (switch_org first).",
      inputSchema: z.object({
        asset_id: decimalIdArg.describe('The asset id'),
        format: z
          .string()
          .optional()
          .describe('Rendition format to fetch (e.g. "glb", "usd"). Defaults to the source rendition (the originally uploaded file).'),
        version_id: decimalIdArg.optional().describe('A specific version id (from upload_asset or my_asset_version) instead of the current version'),
        dest_dir: z.string().optional().describe('Directory to write into (created if missing). Defaults to a new temp directory.'),
      }),
      handler: async (args) => {
        const conn = assetConn();
        if (!conn) return noAsset();
        const assetId = BigInt(args.asset_id as string);
        const versionId = optId(args.version_id);
        // Only a pinned version is looked up in my_asset_file.
        const note = versionId === undefined ? undefined : await ensureNeeds(ctx, { asset: ['my_asset_file'] });
        if (note) return textResult(JSON.stringify({ error: `${note} Nothing was downloaded.` }, null, 2));
        const res = await downloadAssetOnConnection(conn, {
          assetId,
          format: args.format as string | undefined,
          versionId,
          destDir: args.dest_dir as string | undefined,
        });
        return textResult(
          JSON.stringify(
            {
              downloaded: true,
              asset_id: assetId.toString(),
              path: res.path,
              size_bytes: res.sizeBytes,
            },
            null,
            2,
          ),
        );
      },
    },
    {
      name: 'request_ingestion',
      description:
        "Queue a cloud processing job on an existing rendition: `convert` to another format, `lod_bake` (glb → LOD chain as a new version of the same rendition), or `tile_mesh` (glb → 3dtiles rendition). The job runs asynchronously (minutes) and can fail; poll ingestion_status with the returned request_id. Needs write access to the asset's scope. Requires the asset module connected (switch_org first).",
      inputSchema: z.object({
        asset_id: decimalIdArg.describe('The asset id'),
        rendition_id: decimalIdArg.describe(
          'Source rendition id (upload_asset returns it; or my_asset_rendition). lod_bake and tile_mesh need a glb rendition with a published version.',
        ),
        operation: z.enum(['convert', 'lod_bake', 'tile_mesh']).describe('convert | lod_bake | tile_mesh'),
        format: z.string().optional().describe('Target format for convert: "glb" (the only format the converter delivers); ignored otherwise'),
        lod_spec: z.string().optional().describe('lod_bake ladder "ratio:maxTex[:maxMB],…" (e.g. "1.0:2048,0.25:1024,0.05:512"); default ladder when omitted'),
        geo_origin: z.string().optional().describe('tile_mesh georeference "lon,lat,h"; omitted = local tileset'),
      }),
      needs: { asset: ['my_asset'] },
      handler: async (args) => {
        const conn = assetConn();
        if (!conn) return noAsset();
        const operation = args.operation as RequestIngestionParams['operation'];
        const requestId = await requestIngestionOnConnection(conn, {
          assetId: BigInt(args.asset_id as string),
          renditionId: BigInt(args.rendition_id as string),
          operation,
          format: args.format as string | undefined,
          lodSpec: args.lod_spec as string | undefined,
          geoOrigin: args.geo_origin as string | undefined,
        });
        return textResult(
          JSON.stringify(
            {
              queued: true,
              request_id: requestId.toString(),
              operation,
              next: 'Poll ingestion_status with this request_id.',
            },
            null,
            2,
          ),
        );
      },
    },
    {
      name: 'ingestion_status',
      description:
        'Status of a job you queued with request_ingestion: Pending → Building → Completed/Failed, with progress_stage / progress_pct while building and the error on failure. Reads my_asset_ingestion_requests.',
      inputSchema: z.object({
        request_id: decimalIdArg.describe('The request_id returned by request_ingestion'),
      }),
      needs: { asset: ['my_asset_ingestion_requests'] },
      handler: async (args) => {
        const conn = assetConn();
        if (!conn) return noAsset();
        const requestId = BigInt(args.request_id as string);
        const row = cachedRows(conn, 'my_asset_ingestion_requests').find((r) => BigInt(r.requestId) === requestId);
        if (!row) {
          return textResult(JSON.stringify({ error: `No ingestion request ${requestId} of yours in my_asset_ingestion_requests.` }, null, 2));
        }
        return textResult(
          JSON.stringify(
            {
              request_id: requestId.toString(),
              status: row.status?.tag,
              progress_stage: row.progressStage ?? null,
              progress_pct: row.progressPct ?? null,
              error: row.error ?? null,
              operation: row.operation || 'convert',
              format: row.format,
              asset_id: String(row.assetId),
              updated_at: row.updatedAt?.toDate?.().toISOString?.() ?? null,
            },
            null,
            2,
          ),
        );
      },
    },
    {
      name: 'link_model_asset',
      description:
        "Link an uploaded asset to a DTDL model (by DTMI) so every twin of that model renders it. Writes the format-FREE binding via core.set_model_asset_binding_scoped (one row per DTMI), stating the asset's scope: the core refuses an asset scoped to ANOTHER project (only this project's scope or the org-shared one may be linked). Each client then picks the rendition it can render — web takes 3dtiles/glb, Unreal takes the pak. Scale rides the rendition-correction transform, not the link. Requires the core module connected (switch_project first).",
      inputSchema: z.object({
        dtmi: z.string().describe('The model DTMI, e.g. dtmi:com:example:HaulTruck;1'),
        asset_id: decimalIdArg.describe('The asset id returned by upload_asset'),
      }),
      handler: async (args) => {
        const core = (ctx.connections as Record<string, AnyConnection>).core;
        if (!core?.reducers) {
          return textResult(JSON.stringify({ error: 'Core module not connected. Run switch_project first.' }, null, 2));
        }
        const dtmi = args.dtmi as string;
        const assetId = BigInt(args.asset_id as string);
        const assetScope = await assetScopeOf(assetConn(), assetId);
        await linkModelAssetOnConnection(core, dtmi, assetId, assetScope);
        return textResult(
          JSON.stringify(
            {
              linked: true,
              target: 'model',
              dtmi,
              asset_id: assetId.toString(),
              asset_scope: assetScope,
              wrote: 'binding',
            },
            null,
            2,
          ),
        );
      },
    },
    {
      name: 'link_twin_asset',
      description:
        "Link an uploaded asset to a single twin (by twin id), overriding its model-level asset. Writes the format-FREE binding via core.set_twin_asset_binding_scoped (one row per twin), stating the asset's scope: the core refuses an asset scoped to ANOTHER project. Each client picks the rendition it can render. Scale rides the rendition-correction transform, not the link. Requires the core module connected (switch_project first).",
      inputSchema: z.object({
        twin_id: z.string().describe('The target twin id'),
        asset_id: decimalIdArg.describe('The asset id returned by upload_asset'),
      }),
      handler: async (args) => {
        const core = (ctx.connections as Record<string, AnyConnection>).core;
        if (!core?.reducers) {
          return textResult(JSON.stringify({ error: 'Core module not connected. Run switch_project first.' }, null, 2));
        }
        const twinId = args.twin_id as string;
        const assetId = BigInt(args.asset_id as string);
        const assetScope = await assetScopeOf(assetConn(), assetId);
        await linkTwinAssetOnConnection(core, twinId, assetId, assetScope);
        return textResult(
          JSON.stringify(
            {
              linked: true,
              target: 'twin',
              twin_id: twinId,
              asset_id: assetId.toString(),
              asset_scope: assetScope,
              wrote: 'binding',
            },
            null,
            2,
          ),
        );
      },
    },
  ];
}

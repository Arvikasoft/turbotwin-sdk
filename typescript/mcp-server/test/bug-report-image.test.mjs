/**
 * attach_bug_report_image: the content sniff refuses non-images before any
 * network call, the slot and extension sent come from the cache and the bytes,
 * and the procedure → PUT → reducer chain uses object parameters.
 *
 * Run: npm test
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import * as fs from 'node:fs';
import * as os from 'node:os';
import * as path from 'node:path';
import { attachBugReportImage, sniffImageExt, MAX_IMAGE_BYTES } from '../src/tools/bug-report-tools.ts';

const PNG = Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0, 0, 0, 13]);
const JPG = Buffer.from([0xff, 0xd8, 0xff, 0xe0, 0, 16, 0x4a, 0x46, 0x49, 0x46, 0, 1]);
const WEBP = Buffer.from('RIFF\0\0\0\0WEBPVP8 ', 'latin1');
const GIF = Buffer.from('GIF89a\0\0\0\0\0\0', 'latin1');

function tmpFile(name, bytes) {
  const p = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'tt-bugimg-')), name);
  fs.writeFileSync(p, bytes);
  return p;
}

/** Fake bug-report connection; records every call. */
function fakeConn(attachments = []) {
  const calls = [];
  return {
    calls,
    db: { my_bug_report_attachments: { iter: () => attachments } },
    procedures: {
      requestImageUploadUrl: async (a) => {
        calls.push(['presign', a]);
        const filename = `image-${a.imageIndex}.${a.ext}`;
        return JSON.stringify({ success: true, data: { url: 'https://blob.test/put', blob_path: `s/o/${a.bugReportId}/${filename}`, filename } });
      },
    },
    reducers: {
      registerImageAttachment: async (a) => {
        calls.push(['register', a]);
      },
    },
  };
}

async function withFetch(fake, fn) {
  const orig = globalThis.fetch;
  globalThis.fetch = fake;
  try {
    return await fn();
  } finally {
    globalThis.fetch = orig;
  }
}

test('sniffImageExt knows the four accepted types and nothing else', () => {
  assert.equal(sniffImageExt(PNG), 'png');
  assert.equal(sniffImageExt(JPG), 'jpg');
  assert.equal(sniffImageExt(WEBP), 'webp');
  assert.equal(sniffImageExt(GIF), 'gif');
  assert.equal(sniffImageExt(Buffer.from('{"access_token": "x"}')), null);
  assert.equal(sniffImageExt(Buffer.from('RIFF\0\0\0\0WAVEfmt ', 'latin1')), null);
  assert.equal(sniffImageExt(Buffer.alloc(0)), null);
});

test('a non-image named .png is refused before any network call', async () => {
  const conn = fakeConn();
  const file = tmpFile('credentials.png', '{"access_token": "secret"}');
  let fetched = false;
  await withFetch(
    async () => ((fetched = true), new Response(null)),
    () => assert.rejects(attachBugReportImage(conn, { reportId: 7n, filePath: file }), /not a PNG, JPEG, WebP or GIF/),
  );
  assert.equal(fetched, false);
  assert.deepEqual(conn.calls, []);
});

test('an oversized file is refused before it is read', async () => {
  const conn = fakeConn();
  const file = tmpFile('big.png', Buffer.concat([PNG, Buffer.alloc(MAX_IMAGE_BYTES)]));
  await assert.rejects(attachBugReportImage(conn, { reportId: 7n, filePath: file }), /image must be 1 byte to/);
  assert.deepEqual(conn.calls, []);
});

test('uploads to the first free slot with the sniffed extension, then registers', async () => {
  // Slot 1 of report 7 is taken; slot 2 of another report must not count.
  const conn = fakeConn([
    { bugReportId: 7n, filename: 'image-1.png' },
    { bugReportId: 8n, filename: 'image-2.png' },
    { bugReportId: 7n, filename: 'screenshot.png' },
  ]);
  const file = tmpFile('shot.png', JPG); // JPEG bytes under a .png name
  const puts = [];
  const r = await withFetch(
    async (url, init) => (puts.push({ url, init }), new Response(null, { status: 201 })),
    () => attachBugReportImage(conn, { reportId: 7n, filePath: file }),
  );
  assert.deepEqual(conn.calls[0], ['presign', { bugReportId: 7n, imageIndex: 2, ext: 'jpg' }]);
  assert.equal(puts.length, 1);
  assert.equal(puts[0].url, 'https://blob.test/put');
  assert.equal(puts[0].init.headers['content-type'], 'image/jpeg');
  assert.equal(puts[0].init.headers['x-ms-blob-type'], 'BlockBlob');
  assert.deepEqual(Buffer.from(puts[0].init.body), JPG);
  assert.deepEqual(conn.calls[1], ['register', { bugReportId: 7n, filename: 'image-2.jpg', blobPath: 's/o/7/image-2.jpg', size: JPG.length }]);
  assert.equal(r.filename, 'image-2.jpg');
  assert.equal(r.sizeBytes, JPG.length);
});

test('a full report needs an explicit slot; a failed PUT registers nothing', async () => {
  const full = fakeConn([1, 2, 3, 4, 5].map((n) => ({ bugReportId: 7n, filename: `image-${n}.png` })));
  const file = tmpFile('a.png', PNG);
  await assert.rejects(attachBugReportImage(full, { reportId: 7n, filePath: file }), /already has 5 images/);

  const conn = fakeConn();
  await withFetch(
    async () => new Response('denied', { status: 403 }),
    () => assert.rejects(attachBugReportImage(conn, { reportId: 7n, filePath: file, imageIndex: 3 }), /image upload failed: 403/),
  );
  assert.deepEqual(
    conn.calls.map((c) => c[0]),
    ['presign'],
  );
});

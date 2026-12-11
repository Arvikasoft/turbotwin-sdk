/**
 * Bug-report helpers: the pieces every web client shares.
 *
 * Pins the presign envelope parser (success, failure, double-encoded,
 * non-http url), the image pre-validation (extension not MIME, size bounds),
 * the session-log ring buffer (console capture, header, truncation), and the
 * attachment recipe order (presign -> PUT -> register, with the server's
 * blob_path echoed verbatim).
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  formatConsoleArgs,
  parseUploadUrlEnvelope,
  validateImageFile,
  imageExtension,
  installSessionLog,
  getSessionLogText,
  buildSystemInfoText,
  noteConnectionState,
  uploadReportAttachment,
  uploadReportImage,
  type BugReportConnectionLike,
} from './bug-report';

const okEnvelope = JSON.stringify({
  success: true,
  data: { url: 'https://blob.example/x?sig=1', blob_path: 'org/1/image-1.png', filename: 'image-1.png', expires_in: 900 },
});

test('parseUploadUrlEnvelope: accepts the success envelope, also double-encoded', () => {
  const direct = parseUploadUrlEnvelope(okEnvelope);
  assert.equal(direct.url, 'https://blob.example/x?sig=1');
  assert.equal(direct.blobPath, 'org/1/image-1.png');
  assert.equal(direct.filename, 'image-1.png');
  assert.deepEqual(parseUploadUrlEnvelope(JSON.stringify(okEnvelope)), direct);
});

test('parseUploadUrlEnvelope: surfaces the server error, rejects garbage and relative urls', () => {
  assert.throws(() => parseUploadUrlEnvelope('{"success":false,"error":"only the reporter can upload"}'), /only the reporter/);
  assert.throws(() => parseUploadUrlEnvelope('{"success":false}'), /refused/);
  assert.throws(() => parseUploadUrlEnvelope('not json'), /Unexpected reply/);
  assert.throws(() => parseUploadUrlEnvelope('{"foo":1}'), /Unexpected reply/);
  assert.throws(
    () => parseUploadUrlEnvelope('{"success":true,"data":{"url":"/index.html","blob_path":"p","filename":"f"}}'),
    /Unexpected reply/,
  );
});

test('validateImageFile: judges by extension and size, never by MIME', () => {
  assert.equal(validateImageFile({ name: 'Shot.PNG', size: 10 }), null);
  assert.equal(imageExtension('a.b.JPEG'), 'jpeg');
  assert.equal(imageExtension('noext'), null);
  assert.equal(imageExtension('trailing.'), null);
  assert.match(validateImageFile({ name: 'doc.pdf', size: 10 }) ?? '', /not a supported image/);
  assert.match(validateImageFile({ name: 'empty.png', size: 0 }) ?? '', /empty/);
  assert.match(validateImageFile({ name: 'huge.png', size: 15 * 1024 * 1024 + 1 }) ?? '', /15MB/);
});

test('formatConsoleArgs: devtools substitution, %c styles dropped, leftovers appended', () => {
  assert.equal(
    formatConsoleArgs(['%cℹ️ INFO%c Connecting to SpacetimeDB WS...', 'color: #fff; background: #007bff', 'color: #007bff']),
    'ℹ️ INFO Connecting to SpacetimeDB WS...',
  );
  assert.equal(formatConsoleArgs(['set %s for %s', 'Sam', 'x@y', 'extra']), 'set Sam for x@y extra');
  assert.equal(formatConsoleArgs(['%d%% of %o', 42.9, { k: 1 }]), '42% of {"k":1}');
  assert.equal(formatConsoleArgs(['plain', 1, true]), 'plain 1 true');
  assert.equal(formatConsoleArgs(['%s missing']), '%s missing');
});

test('session log: captures console output under a header, truncates long args', () => {
  installSessionLog({ appName: 'Test app', build: 'abc123' });
  installSessionLog(); // idempotent
  noteConnectionState('turbotwin-bug-report', 'connected');
  console.warn('hello', { a: 1 }, 'x'.repeat(5000));
  const text = getSessionLogText();
  assert.match(text, /^=== Test app session log ===\n/);
  assert.match(text, /App: Test app\nBuild: abc123/);
  assert.match(text, /WARN {2}hello \{"a":1\} x+…\[truncated\]/);
  assert.match(buildSystemInfoText(), /Connections: turbotwin-bug-report=connected \d+s ago/);
});

function fakeConn(calls: string[]): BugReportConnectionLike {
  return {
    procedures: {
      requestAttachmentUploadUrl: async (a) => {
        calls.push(`presign:${a.kind.tag}:${a.bugReportId}`);
        return okEnvelope;
      },
      requestImageUploadUrl: async (a) => {
        calls.push(`presign:image${a.imageIndex}.${a.ext}`);
        return okEnvelope;
      },
    },
    reducers: {
      registerAttachment: (a) => calls.push(`register:${a.kind.tag}:${a.blobPath}:${a.size}`),
      registerImageAttachment: (a) => calls.push(`register:${a.filename}:${a.blobPath}:${a.size}`),
    },
  };
}

test('uploadReportAttachment / uploadReportImage: presign -> PUT -> register, blob_path verbatim', async () => {
  const calls: string[] = [];
  const conn = fakeConn(calls);
  const fetchImpl = async (url: string, init: RequestInit) => {
    const h = init.headers as Record<string, string>;
    calls.push(`put:${url}:${init.method}:${h['Content-Type']}:${h['x-ms-blob-type']}`);
    return { ok: true, status: 201 };
  };
  await uploadReportAttachment(conn, 7n, 'Log', new Blob(['abc']), 'text/plain', { fetchImpl });
  const file = new File([new Uint8Array(4)], 'Shot.PNG', { type: '' });
  await uploadReportImage(conn, 7n, 1, file, { fetchImpl });
  assert.deepEqual(calls, [
    'presign:Log:7',
    'put:https://blob.example/x?sig=1:PUT:text/plain:BlockBlob',
    'register:Log:org/1/image-1.png:3',
    'presign:image1.png',
    'put:https://blob.example/x?sig=1:PUT:image/png:BlockBlob',
    'register:image-1.png:org/1/image-1.png:4',
  ]);
});

test('upload: a failed PUT never registers the attachment', async () => {
  const calls: string[] = [];
  const conn = fakeConn(calls);
  await assert.rejects(
    uploadReportAttachment(conn, 1n, 'Screenshot', new Blob(['x']), 'image/png', {
      fetchImpl: async () => ({ ok: false, status: 403 }),
    }),
    /HTTP 403/,
  );
  assert.deepEqual(calls, ['presign:Screenshot:1']);
  await assert.rejects(uploadReportImage(conn, 1n, 1, new File(['x'], 'bad.pdf')), /not a supported image/);
});

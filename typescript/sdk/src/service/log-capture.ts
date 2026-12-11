/**
 * Log Capture — intercepts stdout/stderr into a ring buffer for reporting.
 *
 * Delta-based: `getLogDelta()` returns only NEW lines since last call.
 * The server appends and truncates to 100 lines.
 *
 * Usage:
 *   initLogCapture();           // start intercepting (idempotent)
 *   getLogDelta();              // get new lines since last delta call (JSON)
 *   getLogSnapshot();           // get all lines (JSON) — for inspection only
 *   stopLogCapture();           // restore original streams
 */

export interface LogLine {
  ts: string;
  level: 'stdout' | 'stderr';
  msg: string;
}

const DEFAULT_MAX_LINES = 100;

const REDACTED = '[REDACTED]';

// What a chunk ships as when its redaction throws: nothing of the chunk.
const WITHHELD = '[log line withheld: its redaction failed]';

// ANSI escape sequences (colours, cursor moves). They go first: a colour code between a
// name and its value would hide the pair from every rule below, and the dashboard shows
// the codes as noise.
// oxlint-disable-next-line no-control-regex -- ESC opens an ANSI sequence
const ANSI = /\u001b\[[0-9;?:]*[ -/]*[@-~]/g;

// The deepest JSON inside JSON that is parsed, as backslashes in front of a quote: 5 levels
// (1, 3, 7, 15, 31). A value nested deeper falls to OPEN_QUOTE, which masks the rest of the line.
// The cap bounds the work: each depth that never closes scans to the end of the text once.
const MAX_QUOTE_DEPTH = 31;
// A quote that never closes, with a word after it: to the end of the line.
const OPEN_QUOTE = /\\*["'][^\s"',}][^\r\n]*/y;
// A bare word.
const BARE_WORD = /[^\s"',}]+/y;
// A value that opens a bracket, alone or after a type or variant name: [..], {..}, Some(..), Secret { .. }.
// The name is capped: a plural name masks nothing without a bracket, so an unbounded name run
// would be scanned again from every `tokens:` inside it (quadratic).
const GROUP_START = /(?:[a-z_][a-z0-9_:]{0,127})?[([]|(?:[a-z_][a-z0-9_:]{0,127} ?)?\{/iy;

// A secret name and its separator, in JSON, log or env output. The value after it is
// masked, the name stays.
//  - A name may carry any prefix (OPENAI_API_KEY, DB_PASSWORD, client_secret, AccountKey,
//    SECRET_KEY) but must end at a word boundary, so token_count or password_reset_url stay.
//  - A plural (tokens, api_keys, passwords) is group 1. It is masked only when its value
//    is a list, a map or a quoted string: "max_tokens=100" and "tokens: 3" are counts.
//  - pass, pw and key count only as a whole name, so primary_key, monkey, keyboard and
//    bypass stay. A hyphen or a dot ends a word, so sort-key and cache.key are masked.
//  - Cookie and Set-Cookie are group 2: their value is the whole header.
//  - The name may sit in quotes, or in quotes escaped inside a JSON string (\"password\":\"x\").
const SECRET_NAME = new RegExp(
  String.raw`\b(?:[a-z0-9_]*(?:token|api[_-]?key|secret|passw(?:or)?d|pwd|passphrase|credential|connection[_-]?string|(?:secret|private|encryption|signing|access|shared[_-]?access|master|account)[_-]?key)(s)?|pass|pw|key|((?:set-)?cookie))\b\\*["']?[ \t]*[:=]`,
  'gi',
);

/**
 * The end of the bracket group that opens at text[open]. Strings are skipped, and so is
 * a backslash with the character after it. The end of the text if the group never closes.
 */
function groupEnd(text: string, open: number): number {
  let depth = 0;
  let quote = '';
  for (let i = open; i < text.length; i++) {
    const c = text[i];
    if (c === '\\') i++;
    else if (quote) {
      if (c === quote) quote = '';
    } else if (c === '"' || c === "'") quote = c;
    else if (c === '(' || c === '[' || c === '{') depth++;
    else if ((c === ')' || c === ']' || c === '}') && --depth === 0) return i + 1;
  }
  return text.length;
}

/**
 * The end of the quoted value that starts at text[at]: "...", '...', or "..." inside a JSON
 * string, where the quotes carry backslashes (\"...\"). `at` itself if there is no such value
 * or its quote never closes.
 *
 * A backslash escapes the next character, so an escaped quote does not end the value. Inside a
 * JSON string the value ends at the quote with as many backslashes as the opening one had; an
 * escaped quote inside it has more (2n + 1). This is a loop, not a regex: a regex keeps one
 * backtrack entry per character, and a value of some 10 MB overflows its stack.
 */
function quotedEnd(text: string, at: number): number {
  let open = at;
  while (text[open] === '\\') open++;
  const depth = open - at; // backslashes in front of the opening quote
  const quote = text[open];
  if (depth > MAX_QUOTE_DEPTH || (quote !== '"' && (quote !== "'" || depth > 0))) return at;
  let i = open + 1;
  if (depth === 0) {
    for (; i < text.length; i++) {
      if (text[i] === '\\') i++;
      else if (text[i] === quote) return i + 1;
    }
    return at;
  }
  while (i < text.length) {
    if (text[i] === '"') return at; // no backslash in front: the string around this value ended first
    if (text[i] !== '\\') {
      i++;
      continue;
    }
    const run = i;
    while (text[i] === '\\') i++;
    if (text[i] === '"') {
      if (i - run === depth) return i + 1;
      i++; // an escaped quote of the value inside
    }
  }
  return at;
}

/** The end of the line that `at` is on. */
function lineEnd(text: string, at: number): number {
  let end = at;
  while (end < text.length && text[end] !== '\r' && text[end] !== '\n') end++;
  return end;
}

/** The end of the secret value that starts at `at`; `at` itself if there is nothing to mask. */
function valueEnd(text: string, at: number, kind: 'secret' | 'plural' | 'header'): number {
  GROUP_START.lastIndex = at;
  const group = GROUP_START.exec(text);
  const groupStop = group ? groupEnd(text, at + group[0].length - 1) : at;
  const quoted = quotedEnd(text, at);
  // A Cookie value: the quoted value, or else the whole line, or the bracket group if that reaches further.
  if (kind === 'header') return quoted > at ? quoted : Math.max(groupStop, lineEnd(text, at));
  if (groupStop > at) return groupStop;
  if (quoted > at) return quoted;
  OPEN_QUOTE.lastIndex = at;
  const open = OPEN_QUOTE.exec(text);
  if (open) return at + open[0].length;
  if (kind === 'plural') return at; // a bare word after a plural name is a count
  BARE_WORD.lastIndex = at;
  const word = BARE_WORD.exec(text);
  return word ? at + word[0].length : at;
}

/** Mask the value of every secret name. A value that opens a bracket is masked to the closing one, over lines. */
function maskSecretNames(text: string): string {
  let out = '';
  let done = 0; // text[0, done) is in `out`
  for (const m of text.matchAll(SECRET_NAME)) {
    const sep = m.index + m[0].length; // just past the ':' or '='
    if (m.index < done) continue; // inside a value that is masked already
    if (text[sep - 1] === ':' && text[sep] === ':') continue; // a path (key::decode), not a name
    let at = sep;
    while (text[at] === ' ' || text[at] === '\t') at++;
    const end = valueEnd(text, at, m[2] ? 'header' : m[1] ? 'plural' : 'secret');
    if (end === at) continue;
    out += text.slice(done, at) + REDACTED;
    done = end;
  }
  return out + text.slice(done);
}

/**
 * Mask secrets before a line is buffered/shipped to the org module.
 *
 * Log lines are forwarded verbatim to the org module (reportServiceLogs) and
 * shown in the deployment dashboard, so any accidental print of a token would
 * become a durable leak. This is best-effort defense-in-depth: callers should
 * still never log secrets directly. turbotwin-connector's `redact_secrets`
 * applies the same rules: keep the two in step.
 *
 * `msg` may hold several lines (one write). ANSI colour codes are dropped. No
 * rule reaches past the end of its line except a value that opens a bracket or
 * a quote, which is masked to the closing one wherever that is.
 */
export function redactSecrets(msg: string): string {
  return (
    maskSecretNames(
      msg
        .replace(ANSI, '')
        // Authorization / Proxy-Authorization: <scheme> <credential> (Bearer,
        // Basic, token, ...), in a header or fetch error spillage.
        .replace(/(authorization\\*["']?[ \t]*[:=][ \t]*\\*["']?[ \t]*(?:[a-z]+[ \t]+)?)[^\s"',}\\]+/gi, `$1${REDACTED}`)
        .replace(/(\bbearer[ \t]+)[A-Za-z0-9._\-+/=]{16,}/gi, `$1${REDACTED}`),
    )
      // The password in a URL: scheme://user:password@host (mqtt, postgres, opc.tcp).
      .replace(/(\b[a-z][a-z0-9+.-]*:\/\/[^\s:/@]+:)[^\s@/]+@/gi, `$1${REDACTED}@`)
      // Bare OpenAI keys (sk-..., sk-proj-...) printed without a field name.
      .replace(/\bsk-[A-Za-z0-9_-]{16,}/g, REDACTED)
      // JWTs (three base64url segments) appearing bare in the stream.
      .replace(/\beyJ[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+\.[A-Za-z0-9_-]+/g, REDACTED)
      // Azure SAS signature query param (?...&sig=<hmac>) — the secret part of a
      // blob/queue SAS URL, not caught by the token/secret field-name patterns.
      .replace(/(\bsig=)[^\s&"',}]+/gi, `$1${REDACTED}`)
  );
}

/**
 * `redactSecrets` for the capture hook. A chunk that cannot be redacted ships as a placeholder,
 * never as it was, and the host's own write goes on: the hook must not throw into process.stdout.
 */
export function redactChunk(chunk: string, redact: (msg: string) => string = redactSecrets): string {
  try {
    return redact(chunk);
  } catch {
    return WITHHELD;
  }
}

let buffer: LogLine[] = [];
let pending: LogLine[] = [];
let maxLines = DEFAULT_MAX_LINES;
let originalStdoutWrite: typeof process.stdout.write | null = null;
let originalStderrWrite: typeof process.stderr.write | null = null;
let initialized = false;

function pushLine(level: 'stdout' | 'stderr', chunk: string): void {
  // Mask the whole chunk, then split it: a value that a secret name opens (a
  // pretty-printed array) can run over the lines of one write.
  const lines = redactChunk(chunk).split('\n');
  for (const raw of lines) {
    const msg = raw.trimEnd();
    if (!msg) continue;
    const line: LogLine = { ts: new Date().toISOString(), level, msg };
    buffer.push(line);
    pending.push(line);
  }
  // Trim ring buffer
  if (buffer.length > maxLines) {
    buffer = buffer.slice(buffer.length - maxLines);
  }
  // Bound `pending` too: it is drained only by getLogDelta(), which never runs
  // when reporting is armed but never started (no serviceId, or no org module).
  // The org module keeps only the last 100 lines anyway, so dropping oldest is free.
  if (pending.length > maxLines) {
    pending = pending.slice(pending.length - maxLines);
  }
}

/**
 * Start capturing stdout/stderr into the ring buffer.
 * Safe to call multiple times — only installs hooks once.
 */
export function initLogCapture(max: number = DEFAULT_MAX_LINES): void {
  if (initialized) return;
  maxLines = max;

  originalStdoutWrite = process.stdout.write.bind(process.stdout);
  originalStderrWrite = process.stderr.write.bind(process.stderr);

  process.stdout.write = function (chunk: unknown, ...args: unknown[]): boolean {
    const str = typeof chunk === 'string' ? chunk : Buffer.isBuffer(chunk) ? chunk.toString() : String(chunk);
    pushLine('stdout', str);
    return originalStdoutWrite!(chunk as string, ...(args as [BufferEncoding?, ((err?: Error) => void)?]));
  } as typeof process.stdout.write;

  process.stderr.write = function (chunk: unknown, ...args: unknown[]): boolean {
    const str = typeof chunk === 'string' ? chunk : Buffer.isBuffer(chunk) ? chunk.toString() : String(chunk);
    pushLine('stderr', str);
    return originalStderrWrite!(chunk as string, ...(args as [BufferEncoding?, ((err?: Error) => void)?]));
  } as typeof process.stderr.write;

  initialized = true;
}

/**
 * Get new log lines since last delta call, as JSON.
 * Returns "[]" if nothing new. Clears the pending buffer.
 */
export function getLogDelta(): string {
  if (pending.length === 0) return '';
  const json = JSON.stringify(pending);
  pending = [];
  return json;
}

/**
 * Get the full ring buffer as a JSON string (for inspection/debugging).
 */
export function getLogSnapshot(): string {
  return JSON.stringify(buffer);
}

/**
 * Get the raw log lines (for inspection).
 */
export function getLogLines(): readonly LogLine[] {
  return buffer;
}

/**
 * Stop capturing and restore original stdout/stderr writers.
 */
export function stopLogCapture(): void {
  if (!initialized) return;
  if (originalStdoutWrite) {
    process.stdout.write = originalStdoutWrite;
    originalStdoutWrite = null;
  }
  if (originalStderrWrite) {
    process.stderr.write = originalStderrWrite;
    originalStderrWrite = null;
  }
  initialized = false;
}

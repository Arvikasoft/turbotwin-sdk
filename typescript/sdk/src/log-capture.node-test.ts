/**
 * Service log redaction: lines ship to the org module and the services
 * dashboard, so an env dump or a client config print must not carry a secret.
 * The connector's Rust log reporter redacts the same lists.
 *
 * A value that opens a bracket after a secret name is masked to its closing
 * bracket, over several lines when it takes them (a pretty-printed `{:#?}` or
 * util.inspect value). That works inside ONE write (SDK) or ONE event
 * (connector), which is how a console.log or a tracing event carries it. Known
 * gap: lines of one value that a writer sends as separate writes are masked
 * only in the write that holds the name (a test at the end keeps it visible).
 *
 * Edge cases, decided (SECRET_NAME in service/log-capture.ts):
 *  - pass, pw and key are secrets as a whole name. A field called key is masked
 *    whatever it holds ({"key":"user-1"}, "cache key=3fa9c0"). A hyphen or a dot
 *    ends a word, so sort-key, cache.key, low-pass and the prose "tests pass: ok"
 *    are masked too. An underscore joins words: primary_key=3 and low_pass=0.5
 *    are other names and stay, and so does DB_PASS=x (not masked, as before).
 *  - A plural name (tokens, api_keys, secrets) is masked for a list, a map or a
 *    quoted value, so max_tokens=100 and "tokens: 3" stay. API_KEYS=a,b (a bare
 *    value) is not masked. A map under tokens ({ prompt: 12 }) and a count that
 *    is printed as a string ("max_tokens":"100") are.
 *  - Cookie and Set-Cookie: a quoted value, or the rest of the line; a value that
 *    opens a bracket is masked to its closing bracket where that is further.
 *  - JSON inside JSON: a value ends at the quote that has as many backslashes as
 *    the one that opened it (an escaped quote inside has more). Nesting deeper
 *    than 5 levels (more than 31 backslashes) is not parsed: the rest of the
 *    line is masked.
 *  - A type or variant name of more than 128 characters in front of a bracket is
 *    not read as one: only the word is masked.
 *  - The Authorization credential stops at a backslash: "Basic abc\def" keeps
 *    "\def" (base64 and JWTs have none).
 *  - The two redactors differ on exotic Unicode only: U+0085 is whitespace for
 *    Rust, U+FEFF for JS, and Rust's case-insensitive match also folds U+017F and
 *    U+212A. The lists below avoid those characters.
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import { getLogDelta, initLogCapture, redactChunk, redactSecrets, stopLogCapture } from './service/log-capture';

const raw = String.raw;

// Rust `{:#?}` of a struct: the value of a secret name sits on the lines below it.
const RUST_PRETTY = `Config {
    user: "bob",
    api_key: Some(
        "abc123-first",
    ),
    tokens: [
        "t0k3n-one",
        "t0k3n-two",
    ],
    password: "hunter2",
}`;

// util.inspect of an object that breaks over lines (console.log of a long object).
const INSPECT_PRETTY = `{
  user: 'bob',
  apiKeys: [
    'k-one-9f2',
    'k-two-7a1'
  ],
  host: 'db1'
}`;

// A value whose own lines carry no secret name: only the name above them marks it.
const NESTED_DEBUG = `Client {
    base: "https://x.example",
    credentials: Credentials {
        user: "svc",
        value: "v4lue-9f2",
    },
    secret: Secret {
        inner: "in-9f2",
    },
}`;

const MUST_REDACT: [input: string, secret: string][] = [
  ['OPENAI_API_KEY=sk-abc123def456ghi789', 'sk-abc123def456ghi789'], // gitleaks:allow (planted fake)
  ['DB_PASSWORD=hunter2', 'hunter2'],
  ['client_secret=xyz', 'xyz'],
  ['AccountKey=abc==;', 'abc=='],
  ['key in prose sk-proj-abcdefghijklmnop1234 here', 'sk-proj-abcdefghijklmnop1234'],
  ['AZURE_STORAGE_CONNECTION_STRING=DefaultEndpointsProtocol=https;AccountKey=Zm9vYmFy', 'Zm9vYmFy'],
  ['accessToken: abc', 'abc'],
  ['PASSWD=x', '=x'],
  ['SPACETIMEDB_TOKEN=abc', 'abc'],
  ['password=hunter2', 'hunter2'],
  ['access_token=abc', 'abc'],
  ['Authorization: Bearer abcdefghijklmnopqrstuvwxyz', 'abcdefghijklmnopqrstuvwxyz'],
  ['token eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiJ4In0.c2lnbmF0dXJl', 'eyJhbGciOiJIUzI1NiJ9'],
  ['GET https://x.blob.core.windows.net/c/b?sv=1&sig=abc%2Fdef&se=2', 'abc%2Fdef'],
  // Single-quoted values, as util.inspect prints them (console.log(obj)).
  ["{ password: 'hunter2' }", 'hunter2'],
  ["{'apiKey': 'k3y-value'}", 'k3y-value'],
  ["password='hunter2'", 'hunter2'],
  // Quoted values with spaces.
  ['password="correct horse battery staple"', 'horse'],
  ['{"password": "correct horse battery"}', 'horse'],
  // A Rust Debug of an Option.
  ['token: Some("abc123SECRET")', 'abc123SECRET'],
  // Credentials in a URL.
  ['mqtt://user:s3cretpw@broker:1883', 's3cretpw'],
  ['postgres://app:pgpass99@db/x', 'pgpass99'],
  ['opc.tcp://op:opcpw77@plc:4840', 'opcpw77'],
  // Authorization schemes other than Bearer.
  ['Authorization: Basic dXNlcjpwYXNz', 'dXNlcjpwYXNz'],
  ['Authorization: token ghp_abcdef123', 'ghp_abcdef123'], // gitleaks:allow (planted fake)
  ['Proxy-Authorization: Basic cHJveHk6cHc=', 'cHJveHk6cHc='],
  // Names that end in _KEY, and PWD / PASSPHRASE.
  ['SECRET_KEY=django123', 'django123'],
  ['PRIVATE_KEY=pk_abc', 'pk_abc'],
  ['AWS_SECRET_ACCESS_KEY=awsabc/123', 'awsabc/123'],
  ['Endpoint=sb://x/;SharedAccessKeyName=Root;SharedAccessKey=sas123=', 'sas123='],
  ['PWD=pw123', 'pw123'],
  ['PASSPHRASE=opensesame', 'opensesame'],
  // A plural name with a list or a map: tokens: [..].
  ['session { user: "bob", tokens: ["tk-one-9f2", "tk-two-7a1"] }', 'tk-two-7a1'],
  ['{"user":"bob","tokens":["tk-one-9f2","tk-two-7a1"]}', 'tk-two-7a1'],
  ["{ user: 'bob', tokens: [ 'tk-one-9f2', 'tk-two-7a1' ] }", 'tk-two-7a1'],
  ['api_keys: ["key-one-9f2", "key-two-7a1"]', 'key-two-7a1'],
  ['passwords=["hunter2","letmein"]', 'letmein'],
  ['secrets: {"db": "s3cr3t-db-9f2"}', 's3cr3t-db-9f2'],
  ['api_key: ["key-one-9f2", "key-two-7a1"]', 'key-two-7a1'],
  ['token: [[1, "t0k3n-9f2"], [2, "t0k3n-7a1"]]', 't0k3n-7a1'],
  // Colour codes between the name, the separator and the value.
  ['\x1b[1mpassword\x1b[0m=hunter2', 'hunter2'],
  ['\x1b[3mapi_key\x1b[0m\x1b[2m=\x1b[0m"k3y-9f2"', 'k3y-9f2'],
  ['token:\x1b[32m abc123\x1b[0m', 'abc123'],
  ['\x1b[33mclient_secret\x1b[0m: \x1b[31m"s3cr3t-9f2"\x1b[0m', 's3cr3t-9f2'],
  // JSON inside JSON: a backslash before the quotes of the name and of the value.
  [raw`{"msg":"request","body":"{\"password\":\"hunter2\"}"}`, 'hunter2'],
  [raw`{"log":"{\"apiKey\":\"k3y-9f2\",\"user\":\"bob\"}\n","stream":"stdout"}`, 'k3y-9f2'],
  [raw`{"headers":"{\"authorization\":\"Basic dXNlcjpwdw==\"}"}`, 'dXNlcjpwdw=='],
  [raw`{"body":"{\"tokens\":[\"t-one-9f2\",\"t-two-7a1\"]}"}`, 't-two-7a1'],
  [raw`{"headers":"{\"cookie\":\"session=abc123; theme=dark\"}"}`, 'theme=dark'],
  // ... with an escaped quote inside the inner value, one level and two levels deep.
  [raw`{"body":"{\"password\":\"pa\\\"ss-tail9\"}"}`, 'ss-tail9'],
  [raw`{"body":"{\"token\":\"abc\\\"tail9\",\"user\":\"bob\"}"}`, 'tail9'],
  [raw`{"a":"{\"b\":\"{\\\"password\\\":\\\"pa\\\\\\\"ss-tail9\\\"}\"}"}`, 'ss-tail9'],
  // A plural name with a quoted value: no count, a secret in a string.
  [raw`{"secrets":"s3cr3t-9f2"}`, 's3cr3t-9f2'],
  ["passwords='hunter2'", 'hunter2'],
  ['API_KEYS="k1-9f2,k2-7a1"', 'k2-7a1'],
  [raw`{"body":"{\"tokens\":\"t-one-9f2,t-two-7a1\"}"}`, 't-two-7a1'],
  ['tokens="abc def', 'def'], // a quote that never closes
  [raw`{"max_tokens":"100"}`, '100'], // a count printed as a string is masked too (on purpose)
  // pass, pw and key as whole names (a prefix or a suffix makes another name: see MUST_KEEP).
  ['smtp login failed for user=bob pass=hunter2', 'hunter2'],
  ['db connect pw=hunter2 host=db1', 'hunter2'],
  ['{"pw":"hunter2"}', 'hunter2'],
  ['{"pass": "hunter2"}', 'hunter2'],
  ['GET /v1/data?key=abc123&alt=json', 'abc123'],
  ["{ key: 'abc123', other: 1 }", 'abc123'],
  ['{"key":"abc123"}', 'abc123'],
  ['KEY=abc123', 'abc123'],
  // A hyphen or a dot ends a word, so these are whole names too (masked on purpose).
  ['sort-key: 7a1x', '7a1x'],
  ['cache.key=abc123', 'abc123'],
  ['low-pass=0.5', '0.5'],
  ['tests pass: green today', 'green'],
  // Cookie and Set-Cookie: the whole header value, like Authorization.
  ['Cookie: session=abc123; theme=dark', 'theme=dark'],
  ['COOKIE: session=abc123; theme=dark', 'theme=dark'],
  ['Set-Cookie: sid=abc123; Path=/; HttpOnly', 'HttpOnly'],
  ['{"cookie":"session=abc123; theme=dark","host":"x"}', 'theme=dark'],
  ["{ cookie: 'session=abc123; theme=dark', host: 'x' }", 'theme=dark'],
  ['cookie=session=abc123; theme=dark', 'theme=dark'],
  // A Cookie value that opens a bracket (a Debug or inspect print): all of it, over the lines.
  ['cookie: Some(\n    "sid=abc123tail9",\n)', 'abc123tail9'],
  ['cookie: [\n  "sid=abc123tail9"\n]', 'abc123tail9'],
  ['cookie: Secret {\n    value: "sid=abc123tail9",\n}', 'abc123tail9'],
  ['Set-Cookie: Some(\n    "sid=abc123tail9; Path=/",\n)', 'abc123tail9'],
  // A bracket inside a cookie name is no group: the whole line.
  ['Cookie: user[name]=bob9f2; user[id]=7a1x', '7a1x'],
  // An escaped quote inside a quoted value does not end it.
  [raw`password="pa\"ss-tail9"`, 'ss-tail9'],
  [raw`{"password":"abc\"tail9"}`, 'tail9'],
  [raw`{ password: 'it\'s-tail9' }`, 'tail9'],
  [raw`token: Some("abc\"tail9")`, 'tail9'],
  [raw`password="abc\\" tail=9`, 'abc'],
  // A quote that never closes masks the rest of its line.
  ['password="hunter2 and more', 'and more'],
  // A quoted value that runs over lines (a key printed from an env file).
  ['SIGNING_KEY="first-line\nsecond-line-9f2"', 'second-line-9f2'],
  // A word boundary is an ASCII one: a letter of another script right before a key does not hide it.
  ['令牌Bearer abcdefghijklmnopqrstuvwxyz', 'abcdefghijklmnopqrstuvwxyz'],
  ['令牌sk-abcdefghijklmnopqrstuvwxyz', 'abcdefghijklmnopqrstuvwxyz'],
  ['令牌 token=abc123', 'abc123'],
  // A value that opens a bracket is masked to the closing bracket, over lines.
  [RUST_PRETTY, 'abc123-first'],
  [RUST_PRETTY, 't0k3n-two'],
  [RUST_PRETTY, 'hunter2'],
  [INSPECT_PRETTY, 'k-one-9f2'],
  [INSPECT_PRETTY, 'k-two-7a1'],
  [NESTED_DEBUG, 'v4lue-9f2'],
  [NESTED_DEBUG, 'in-9f2'],
  ['tokens: [\n  "t0k3n-one",\n  "t0k3n-two"', 't0k3n-two'], // cut off before the closing bracket
  ['Config { password: Secret { inner: "in-9f2" } }', 'in-9f2'],
];

const MUST_KEEP = [
  'max_tokens=1000',
  'prompt_tokens: 12',
  'token_count=3',
  'tokenType=service',
  'Token refreshed: expires in 3600s',
  'credentials: loaded 3',
  'password_reset_url=https://x',
  'secretary=bob',
  'task-sk-runner',
  'passphrase_hint_shown=true',
  'mqtt://broker.local:1883/topic',
  'Authorization header missing',
  // Look-alikes of the new names: only the whole name is a secret.
  'primary_key=3',
  'sort_key=7 partition_key=a',
  'monkey=1',
  'keyboard=us',
  'key_id=7',
  'keys_loaded=3',
  'passed=true',
  'bypass=on',
  'pass_through=true',
  'low_pass=0.5',
  'pwned=false',
  // A plural name with a plain value is a count, not a list of secrets.
  'max_tokens=100',
  'total_tokens: 17',
  'tokens: 3',
  'usage: {"prompt_tokens":12,"completion_tokens":5,"total_tokens":17}',
  // Cookie as another word, or as prose.
  'cookie_count=3',
  'cookies: 3',
  'Cookie header missing',
  'Set-Cookie header ignored',
  // `::` is a path, not a name and its value.
  'failed in key::decode: bad length',
  'turbotwin_connector::pass::check ok',
  // JSON and Debug output with harmless names.
  '{"name":"x","count":3,"ok":true}',
  raw`{"log":"{\"user\":\"bob\",\"count\":3}\n","stream":"stdout"}`,
  'Config { user: "bob", hosts: ["a", "b"] }',
  // A name at the end of a line does not mask the next line, and a lone quote after it is no value.
  'enter password:\nplease retry',
  "unexpected 'token:' in config",
];

// A line with colour codes ships without them: [input, shipped].
const COLOUR_KEEP: [input: string, shipped: string][] = [
  ['\x1b[32mINFO\x1b[0m max_tokens=100', 'INFO max_tokens=100'],
  ['\x1b[3mprimary_key\x1b[0m\x1b[2m=\x1b[0m3', 'primary_key=3'],
  ['\x1b[1;34mname\x1b[0m: demo', 'name: demo'],
];

const title = (input: string) => JSON.stringify(input).slice(0, 80);

for (const [input, secret] of MUST_REDACT) {
  test(`redacts ${title(input)} (${secret})`, () => {
    const out = redactSecrets(input);
    assert.ok(out.includes('[REDACTED]'), out);
    assert.ok(!out.includes(secret), out);
  });
}

for (const input of MUST_KEEP) {
  test(`keeps ${title(input)}`, () => {
    assert.equal(redactSecrets(input), input);
  });
}

for (const [input, shipped] of COLOUR_KEEP) {
  test(`ships ${title(input)} without the colour codes`, () => {
    assert.equal(redactSecrets(input), shipped);
  });
}

test('a quoted JSON value loses both quotes', () => {
  assert.equal(redactSecrets('{"apiKey":"x"}'), '{"apiKey":[REDACTED]}');
});

test('only the value is masked, to its own end', () => {
  // The value of a name inside a JSON string ends at its own closing quote.
  assert.equal(
    redactSecrets(raw`{"body":"{\"password\":\"hunter2\",\"user\":\"bob\"}"}`),
    raw`{"body":"{\"password\":[REDACTED],\"user\":\"bob\"}"}`,
  );
  // An even number of backslashes before a quote escapes the backslashes, not the quote.
  assert.equal(redactSecrets(raw`password="abc\\" user=bob`), 'password=[REDACTED] user=bob');
  assert.equal(redactSecrets("{ cookie: 'a=b; c=d', host: 'x' }"), "{ cookie: [REDACTED], host: 'x' }");
});

test('a JSON value ends at its own closing quote, not at an escaped one', () => {
  assert.equal(
    redactSecrets(raw`{"body":"{\"token\":\"abc\\\"tail9\",\"user\":\"bob\"}"}`),
    raw`{"body":"{\"token\":[REDACTED],\"user\":\"bob\"}"}`,
  );
  // Two levels deep: the quotes carry 3 backslashes, an escaped quote inside carries 7.
  assert.equal(
    redactSecrets(raw`{"a":"{\"b\":\"{\\\"password\\\":\\\"pa\\\\\\\"ss-tail9\\\",\\\"user\\\":\\\"bob\\\"}\"}"}`),
    raw`{"a":"{\"b\":\"{\\\"password\\\":[REDACTED],\\\"user\\\":\\\"bob\\\"}\"}"}`,
  );
});

test('JSON nested deeper than 5 levels is not parsed: the rest of the line is masked', () => {
  const quotes = (n: number) => '\\'.repeat(n);
  // 31 backslashes are the last level that is parsed: the value ends at its own closing quote.
  assert.equal(redactSecrets(`token=${quotes(31)}"hunter2${quotes(31)}" tail=1`), 'token=[REDACTED] tail=1');
  assert.equal(redactSecrets(`token=${quotes(40)}"hunter2${quotes(40)}" tail=1\nnext=2`), 'token=[REDACTED]\nnext=2');
});

test('a Cookie header is masked to the end of its line, not of the text', () => {
  assert.equal(redactSecrets('Cookie: sid=abc123; theme=dark\nHost: example.test'), 'Cookie: [REDACTED]\nHost: example.test');
});

test('a Cookie value that opens a bracket is masked to the closing bracket, and the lines after it stay', () => {
  assert.equal(
    redactSecrets('cookie: Some(\n    "sid=abc123tail9",\n)\nHost: example.test'),
    'cookie: [REDACTED]\nHost: example.test',
  );
});

test('a pretty-printed Rust value keeps its other fields', () => {
  assert.equal(
    redactSecrets(RUST_PRETTY),
    `Config {
    user: "bob",
    api_key: [REDACTED],
    tokens: [REDACTED],
    password: [REDACTED],
}`,
  );
});

test('a util.inspect value keeps its other fields', () => {
  assert.equal(
    redactSecrets(INSPECT_PRETTY),
    `{
  user: 'bob',
  apiKeys: [REDACTED],
  host: 'db1'
}`,
  );
});

test('the capture masks a value that spans the lines of one write, and ships no colour codes', () => {
  initLogCapture();
  try {
    getLogDelta(); // drop what an earlier write left pending
    process.stdout.write(`${INSPECT_PRETTY}\n`);
    process.stdout.write('\x1b[32mINFO\x1b[0m started max_tokens=100\n');
    const lines: { msg: string }[] = JSON.parse(getLogDelta());
    assert.deepEqual(
      lines.map((l) => l.msg),
      ['{', "  user: 'bob',", '  apiKeys: [REDACTED],', "  host: 'db1'", '}', 'INFO started max_tokens=100'],
    );
  } finally {
    stopLogCapture();
  }
});

// Known gap, kept visible: a value that its writer sends as separate writes is masked only in the
// write that holds the name. Carrying state across writes would change this test.
test('lines of one value sent as separate writes are masked only in the write with the name', () => {
  initLogCapture();
  try {
    getLogDelta();
    process.stdout.write('tokens: [\n');
    process.stdout.write('  "t0k3n-one",\n');
    process.stdout.write(']\n');
    const lines: { msg: string }[] = JSON.parse(getLogDelta());
    assert.deepEqual(
      lines.map((l) => l.msg),
      ['tokens: [REDACTED]', '  "t0k3n-one",', ']'],
    );
  } finally {
    stopLogCapture();
  }
});

// A line can carry text from outside, so no input may make the redaction slow. The first two inputs
// took seconds before GROUP_START capped its name run; the last one would without MAX_QUOTE_DEPTH.
// The bound is far above the time of a linear pass (milliseconds) and far below that of a quadratic one.
const SLOW_INPUTS: [name: string, input: string][] = [
  ['a plural name repeated without a space', 'tokens:'.repeat(20_000)],
  ['a long plural name repeated', 'credentials:'.repeat(12_000)],
  ['a name repeated', 'token:'.repeat(20_000)],
  ['Cookie repeated', 'Cookie: '.repeat(20_000)],
  ['an open bracket after a name, repeated', 'secret: Some('.repeat(20_000)],
  ['an open quote after a name, repeated', 'password="'.repeat(20_000)],
  ['a quote behind 100k backslashes', `token=\\"${'\\'.repeat(100_000)}`],
  // Every line opens a JSON value one level deeper than the last: none closes, so each scan would run to the end.
  ['2000 lines, each one level deeper', Array.from({ length: 2000 }, (_, i) => `token=${'\\'.repeat(i + 1)}"x`).join('\n')],
  ['a quoted value of 2 MB', `{"key":"${'x'.repeat(2_000_000)}","user":"bob"}`],
];

for (const [name, input] of SLOW_INPUTS) {
  test(`takes linear time on ${name}`, () => {
    const start = performance.now();
    redactSecrets(input);
    const ms = performance.now() - start;
    assert.ok(ms < 1500, `${ms.toFixed(0)} ms for ${input.length} characters`);
  });
}

// A regex for a quoted value keeps a backtrack entry per character: it threw RangeError (stack) at about 10 MB.
test('a quoted value of 12 MB is masked, without a stack overflow', () => {
  const big = 'x'.repeat(12_000_000);
  assert.equal(redactSecrets(`{"key":"${big}","user":"bob"}`), '{"key":[REDACTED],"user":"bob"}');
  assert.equal(
    redactSecrets(raw`{"b":"{\"key\":\"${big}\",\"user\":\"bob\"}"}`),
    raw`{"b":"{\"key\":[REDACTED],\"user\":\"bob\"}"}`,
  );
});

test('a chunk whose redaction throws ships as a placeholder, never as it was', () => {
  const out = redactChunk('password=hunter2', () => {
    throw new RangeError('boom');
  });
  assert.ok(out.length > 0 && !out.includes('hunter2'), out);
  assert.equal(redactChunk('password=hunter2'), 'password=[REDACTED]');
});

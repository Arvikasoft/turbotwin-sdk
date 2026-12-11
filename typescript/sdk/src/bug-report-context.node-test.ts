/**
 * App context providers and redactors on the bug report. Own file because the
 * session-log install and the provider/redactor maps are per module instance.
 * Every test removes what it registered (set*(name, null)).
 */
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  installSessionLog,
  buildSystemInfoText,
  getSessionLogText,
  setReportContext,
  setReportRedactor,
  redactReportText,
} from './bug-report';

installSessionLog({ appName: 'Ctx app', build: 'b1' });

test('provider lines follow the built-in lines, in registration order, in both outputs', () => {
  setReportContext('Match', () => 'm-42');
  setReportContext('Move', () => '7');
  try {
    for (const text of [buildSystemInfoText(), getSessionLogText()]) {
      const build = text.indexOf('Build: b1');
      const match = text.indexOf('\nMatch: m-42\n');
      const move = text.search(/^Move: 7$/m);
      assert.ok(build >= 0 && match > build && move > match, text);
    }
  } finally {
    setReportContext('Match', null);
    setReportContext('Move', null);
  }
});

test('a failing provider is noted, empty ones add nothing, the rest still lands', () => {
  setReportContext('Bad', () => {
    throw new Error('boom');
  });
  setReportContext('Undef', () => undefined);
  setReportContext('Empty', () => '');
  setReportContext('Good', () => 'yes');
  try {
    const text = buildSystemInfoText();
    assert.match(text, /^Bad: <context provider failed: boom>$/m);
    assert.match(text, /^Good: yes$/m);
    assert.match(text, /^App: Ctx app$/m);
    assert.doesNotMatch(text, /^(Undef|Empty):/m);
  } finally {
    for (const n of ['Bad', 'Undef', 'Empty', 'Good']) setReportContext(n, null);
  }
});

test('a multiline value collapses to one line and a long one is clipped', () => {
  setReportContext('Multi', () => 'a\nb\r\nc');
  setReportContext('Long', () => 'x'.repeat(5000));
  try {
    const text = buildSystemInfoText();
    assert.match(text, /^Multi: a b c$/m);
    assert.match(text, /^Long: x{2000}…\[truncated\]$/m);
  } finally {
    setReportContext('Multi', null);
    setReportContext('Long', null);
  }
});

test('built-in and malformed names are refused; same name replaces; null removes', () => {
  assert.throws(() => setReportContext('Build', () => 'x'));
  assert.throws(() => setReportContext('URL', () => 'x'));
  assert.throws(() => setReportContext('A\nBuild', () => 'x'));
  assert.throws(() => setReportContext('A:B', () => 'x'));
  assert.throws(() => setReportContext('', () => 'x'));
  setReportContext('Match', () => 'one');
  setReportContext('Match', () => 'two');
  assert.match(buildSystemInfoText(), /^Match: two$/m);
  assert.doesNotMatch(buildSystemInfoText(), /Match: one/);
  setReportContext('Match', null);
  assert.doesNotMatch(buildSystemInfoText(), /^Match:/m);
});

test('redactors cover the description, system info with provider output, and console lines, in order', () => {
  setReportContext('Contact', () => 'player@example.com');
  setReportRedactor('emails', (t) => t.replace(/[^\s@]+@[^\s@]+/g, '<email>'));
  setReportRedactor('then', (t) => t.replace(/<email>/g, '<EMAIL>'));
  try {
    console.log('signed in as other@example.com');
    assert.equal(redactReportText('mail me at a@b.c'), 'mail me at <EMAIL>');
    assert.match(buildSystemInfoText(), /^Contact: <EMAIL>$/m);
    const log = getSessionLogText();
    assert.match(log, /^Contact: <EMAIL>$/m);
    assert.match(log, /signed in as <EMAIL>$/m);
    assert.doesNotMatch(log, /example\.com/);
  } finally {
    setReportContext('Contact', null);
    setReportRedactor('emails', null);
    setReportRedactor('then', null);
  }
});

test('a failing redactor fails closed', () => {
  setReportContext('Secret', () => 'hunter2');
  setReportRedactor('throws', () => {
    throw new Error('nope');
  });
  try {
    assert.equal(redactReportText('hunter2'), '[redaction failed: throws]');
    assert.equal(buildSystemInfoText(), '[redaction failed: throws]');
    assert.equal(getSessionLogText(), '[redaction failed: throws]');
    setReportRedactor('throws', null);
    setReportRedactor('nonstring', (() => 42) as unknown as (t: string) => string);
    assert.equal(redactReportText('hunter2'), '[redaction failed: nonstring]');
    assert.doesNotMatch(buildSystemInfoText(), /hunter2/);
  } finally {
    setReportContext('Secret', null);
    setReportRedactor('throws', null);
    setReportRedactor('nonstring', null);
  }
});

test('with nothing registered the output is unchanged', () => {
  const s = 'any text\nwith lines a@b.c';
  assert.equal(redactReportText(s), s);
  assert.doesNotMatch(buildSystemInfoText(), /redaction failed|context provider/);
});

test('a provider that throws an unformattable value is still noted', () => {
  setReportContext('NullProto', () => {
    throw Object.create(null);
  });
  setReportContext('SymMsg', () => {
    const e = new Error('x');
    (e as unknown as { message: unknown }).message = Symbol('s');
    throw e;
  });
  try {
    for (const text of [buildSystemInfoText(), getSessionLogText()]) {
      assert.match(text, /^NullProto: <context provider failed: unknown error>$/m);
      assert.match(text, /^SymMsg: <context provider failed: Symbol\(s\)>$/m);
    }
  } finally {
    setReportContext('NullProto', null);
    setReportContext('SymMsg', null);
  }
});

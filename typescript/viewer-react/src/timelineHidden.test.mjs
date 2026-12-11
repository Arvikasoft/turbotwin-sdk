// Unit tests for timelineHidden.ts (viewer development-schedule slider).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  timelineRange,
  hiddenAt,
  DAY_MS,
  parseTimelinePin,
  timelineDate,
  fmtDay,
} from './timelineHidden.ts';

const d = (iso) => Date.parse(iso);

const TWINS = [
  { twinId: 'a', plannedStart: d('2026-01-01'), plannedEnd: d('2026-03-01') },
  { twinId: 'b', plannedStart: d('2026-06-01'), plannedEnd: d('2026-07-01') },
  { twinId: 'c', plannedStart: d('2027-01-01') }, // open-ended
];

test('timelineRange spans min start .. max end (end can exceed the last start)', () => {
  assert.deepEqual(timelineRange(TWINS), [d('2026-01-01'), d('2027-01-01')]);
  assert.deepEqual(
    timelineRange([{ twinId: 'a', plannedStart: d('2026-01-01'), plannedEnd: d('2030-01-01') }]),
    [d('2026-01-01'), d('2030-01-01')],
  );
});

test('timelineRange: none scheduled -> null; single instant -> a one-day span', () => {
  assert.equal(timelineRange([]), null);
  assert.equal(timelineRange([{ twinId: 'x', plannedStart: NaN }]), null);
  const t = d('2026-05-05');
  assert.deepEqual(timelineRange([{ twinId: 'x', plannedStart: t }]), [t, t + DAY_MS]);
});

test('hiddenAt hides the not-yet-started (strictly before plannedStart)', () => {
  assert.deepEqual(hiddenAt(TWINS, d('2025-12-31')), ['a', 'b', 'c']);
  assert.deepEqual(hiddenAt(TWINS, d('2026-01-01')), ['b', 'c']); // start is inclusive
  assert.deepEqual(hiddenAt(TWINS, d('2026-02-01')), ['b', 'c']);
});

test('hiddenAt hides again once plannedEnd is reached (end is exclusive)', () => {
  // 'a' ran 2026-01-01..2026-03-01: gone from March onwards.
  assert.deepEqual(hiddenAt(TWINS, d('2026-02-28')), ['b', 'c']);
  assert.deepEqual(hiddenAt(TWINS, d('2026-03-01')), ['a', 'b', 'c']); // end exactly equal
  assert.deepEqual(hiddenAt(TWINS, d('2026-06-15')), ['a', 'c']);
  assert.deepEqual(hiddenAt(TWINS, d('2027-06-01')), ['a', 'b']); // only open-ended 'c' left
});

test('hiddenAt: no plannedEnd means visible forever after the start', () => {
  const open = [{ twinId: 'c', plannedStart: d('2027-01-01') }];
  assert.deepEqual(hiddenAt(open, d('2027-01-01')), []);
  assert.deepEqual(hiddenAt(open, d('2999-01-01')), []);
});

test('superseding versions: exactly one is visible when end equals the next start', () => {
  const pit = [
    { twinId: 'y1', plannedStart: d('2026-01-01'), plannedEnd: d('2028-01-01') },
    { twinId: 'y3', plannedStart: d('2028-01-01'), plannedEnd: d('2030-01-01') },
    { twinId: 'y5', plannedStart: d('2030-01-01') },
  ];
  const visibleAt = (at) => {
    const hidden = hiddenAt(pit, at);
    return pit.map((t) => t.twinId).filter((id) => !hidden.includes(id));
  };
  assert.deepEqual(visibleAt(d('2027-01-01')), ['y1']);
  assert.deepEqual(visibleAt(d('2029-01-01')), ['y3']);
  assert.deepEqual(visibleAt(d('2031-01-01')), ['y5']);
});

test('timelineDate: nothing pinned opens on today, not on "show all"', () => {
  // The old default was Clear: every superseded and future version on screen.
  const today = d('2026-10-01T09:30:00Z');
  assert.equal(timelineDate(null, today), today);
  assert.equal(timelineDate(d('2030-01-01'), today), d('2030-01-01'));
  assert.equal(timelineDate('all', today), null);
});

test('parseTimelinePin round-trips what the hook stores, and junk means today', () => {
  const ms = d('2031-06-15');
  assert.equal(parseTimelinePin(String(ms)), ms);
  assert.equal(parseTimelinePin('all'), 'all');
  assert.equal(parseTimelinePin(null), null); // nothing stored
  assert.equal(parseTimelinePin(''), null); // Number('') would be 0 = 1970
  assert.equal(parseTimelinePin('  '), null);
  assert.equal(parseTimelinePin('yesterday'), null);
  assert.equal(parseTimelinePin('Infinity'), null);
});

test('fmtDay is the UTC calendar day', () => {
  assert.equal(fmtDay(d('2026-10-01T23:59:59Z')), '2026-10-01');
});

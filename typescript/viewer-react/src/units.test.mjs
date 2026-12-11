// Unit tests for units.ts (measure readout formatting).
// Run: `npm test` (Vitest).
import { test } from 'vite-plus/test';
import assert from 'node:assert/strict';
import {
  fmtArea,
  fmtLength,
  fromDisplayLength,
  fromDisplaySpeed,
  lengthUnit,
  speedUnit,
  toDisplayLength,
  toDisplaySpeed,
} from './units.ts';

const T = ' ';

test('fmtLength: metres and feet, two decimals', () => {
  assert.equal(fmtLength(42.1, 'metric'), `42.10${T}m`);
  assert.equal(fmtLength(0), `0.00${T}m`);
  assert.equal(fmtLength(0.3048, 'imperial'), `1.00${T}ft`);
  assert.equal(fmtLength(100, 'imperial'), `328.08${T}ft`);
});

test('fmtArea: m² / ha and ft² / ac, as the viewer labels', () => {
  assert.equal(fmtArea(120.5, 'metric'), `120.5${T}m²`);
  assert.equal(fmtArea(12_500, 'metric'), `1.25${T}ha`);
  assert.equal(fmtArea(100, 'imperial'), `1076${T}ft²`);
  assert.equal(fmtArea(43_560 * 0.3048 * 0.3048 * 2.5, 'imperial'), `2.50${T}ac`);
});

test('display-unit fields round-trip to metres and m/s', () => {
  assert.equal(lengthUnit('metric'), 'm');
  assert.equal(lengthUnit('imperial'), 'ft');
  assert.ok(Math.abs(toDisplayLength(1.6, 'imperial') - 5.249) < 1e-3);
  assert.ok(Math.abs(fromDisplayLength(toDisplayLength(6.7, 'imperial'), 'imperial') - 6.7) < 1e-9);
  assert.equal(toDisplayLength(4, 'metric'), 4);
  assert.equal(speedUnit('metric'), 'km/h');
  assert.equal(speedUnit('imperial'), 'mph');
  assert.ok(Math.abs(toDisplaySpeed(40 / 3.6, 'metric') - 40) < 1e-9);
  assert.ok(Math.abs(toDisplaySpeed(fromDisplaySpeed(25, 'imperial'), 'imperial') - 25) < 1e-9);
  assert.ok(Math.abs(fromDisplaySpeed(36, 'metric') - 10) < 1e-9);
});

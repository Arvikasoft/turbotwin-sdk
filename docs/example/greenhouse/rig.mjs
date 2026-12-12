// Convert this example's Sculta export to an articulated TurboTwin asset.
// Input is the unmodified model.glb from model.sculta. No SDK or network required.
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';

const source = readFileSync('model.glb');
assert.equal(source.toString('ascii', 0, 4), 'glTF');
assert.equal(source.readUInt32LE(4), 2);
assert.equal(source.readUInt32LE(8), source.length);
const end = 20 + source.readUInt32LE(12);
const doc = JSON.parse(source.toString('utf8', 20, end));
const bin = source.subarray(end + 8);
assert.equal(source.toString('ascii', end + 4, end + 8), 'BIN\0');
assert.equal(bin.length % 4, 0);
assert.equal(doc.buffers.length, 1);
assert.equal(doc.scenes.length, 1);
assert.ok(!doc.animations);
const scene = doc.scenes[0];
assert.ok(scene.nodes.every(i => Object.keys(doc.nodes[i]).every(k => ['mesh', 'name', 'translation', 'rotation', 'scale'].includes(k))));
const byName = new Map(scene.nodes.map(i => [doc.nodes[i].name, i]));
assert.equal(byName.size, 36);
const node = (name, children, translation) => doc.nodes.push({ name, children, translation }) - 1;
const grouped = new Set();
const zones = [];
const open = -55 * Math.PI / 360; // Half angle around the glTF X axis.
const samples = Buffer.alloc(40);
[0, 1, 0, 0, 0, 1, Math.sin(open), 0, 0, Math.cos(open)].forEach((v, i) => samples.writeFloatLE(v, 4 * i));
const view = doc.bufferViews.push({buffer: 0, byteOffset: bin.length, byteLength: samples.length}) - 1;
const input = doc.accessors.push({bufferView: view, byteOffset: 0, componentType: 5126, count: 2, type: 'SCALAR', min: [0], max: [1]}) - 1;
const output = doc.accessors.push({bufferView: view, byteOffset: 8, componentType: 5126, count: 2, type: 'VEC4'}) - 1;
doc.animations = [];
scene.extras = {};
for (const [letter, x] of [['A', -2], ['B', 2]]) {
  const part = suffix => {
    const id = byName.get(letter + suffix);
    assert.ok(id !== undefined, 'Missing Sculta part ' + letter + suffix);
    grouped.add(id);
    return id;
  };
  // Sculta's Z-up (x, y, z) becomes glTF (x, z, -y). Keep the hinge fixed.
  const hinge = [x, 3.87, 0];
  const lid = ['VentEdge', 'VentFrame', 'VentPane'].map(part);
  for (const id of lid) doc.nodes[id].translation = hinge.map((v, i) => (doc.nodes[id].translation?.[i] ?? 0) - v);
  const pivot = node('Vent' + letter, lid, hinge);
  zones.push(node('Zone' + letter, [...['Beds', 'Soil', 'Greens', 'Crown', 'Jambs', 'Hinge'].map(part), pivot]));
  const name = 'vent_' + letter.toLowerCase();
  doc.animations.push({
    name: 'dof.' + name,
    samplers: [{input, output, interpolation: 'LINEAR'}],
    channels: [{sampler: 0, target: {node: pivot, path: 'rotation'}}],
  });
  scene.extras['tt:dof:' + name] = {kind: 'position', min: 0, max: 1, default: 0, unit: ''};
}
scene.nodes = [node('Greenhouse', [...scene.nodes.filter(i => !grouped.has(i)), ...zones])];
doc.buffers[0].byteLength = bin.length + samples.length;
const json = Buffer.from(JSON.stringify(doc));
const padded = Buffer.concat([json, Buffer.alloc((4 - json.length % 4) % 4, 32)]);
const header = Buffer.from(source.subarray(0, 20));
const binaryHeader = Buffer.from(source.subarray(end, end + 8));
header.writeUInt32LE(28 + padded.length + doc.buffers[0].byteLength, 8);
header.writeUInt32LE(padded.length, 12);
binaryHeader.writeUInt32LE(doc.buffers[0].byteLength, 0);
writeFileSync('greenhouse.glb', Buffer.concat([header, padded, binaryHeader, bin, samples]));
console.log('Created greenhouse.glb with ZoneA, ZoneB, dof.vent_a and dof.vent_b');

// checks the WebAssembly build against tests/golden.json. the native test suite
// checks itself against the same file, so if both pass, the browser gives the
// same answers as the command line.
//
// after a deliberate change to the maths, refresh the file with
//   UPDATE_GOLDEN=1 npm run test:simulator
// and the native tests will say whether they agree.

import assert from 'node:assert/strict';
import { readFile, writeFile } from 'node:fs/promises';
import test from 'node:test';

import createModule from '../../viewer/wasm/rti.mjs';

const golden = new URL('../../tests/golden.json', import.meta.url);

const CASES = [
  { layout: 2, voxel: 0.1, method: 3, noise: 0.5, seed: 1, people: [[0.6, 1.3]] },
  { layout: 2, voxel: 0.1, method: 3, noise: 0, seed: 1, people: [[0.5, 0.5], [1.5, 1.4]] },
  { layout: 2, voxel: 0.1, method: 3, noise: 1, seed: 7, people: [] },
  { layout: 1, voxel: 0.125, method: 2, noise: 0.5, seed: 2, people: [[1.2, 0.8]] },
  { layout: 1, voxel: 0.2, method: 1, noise: 0.5, seed: 3, people: [[1.2, 0.8]] },
  { layout: 0, voxel: 0.2, method: 0, noise: 0, seed: 1, people: [[1, 1]] },
];

const module = await createModule();
const read = (pointer, length) => Array.from(module.HEAPF64.subarray(pointer / 8, pointer / 8 + length));
const sum = (values) => values.reduce((a, b) => a + b, 0);

function solve({ layout, voxel, method, noise, seed, people }) {
  const voxels = module._rti_configure(layout, voxel);
  const buffer = module._malloc(Math.max(1, people.length) * 16);
  module.HEAPF64.set(people.flat(), buffer / 8);
  const found = module._rti_solve(buffer, people.length, method, noise, seed);
  module._free(buffer);
  const flat = read(module._rti_targets(), found * 2);
  return {
    measurement_sum: sum(read(module._rti_measurements(), module._rti_link_count())),
    image_sum: sum(read(module._rti_image(), voxels)),
    targets: Array.from({ length: found }, (_, i) => flat.slice(2 * i, 2 * i + 2)),
  };
}

if (process.env.UPDATE_GOLDEN) {
  const results = CASES.map((c) => ({ ...c, ...solve(c) }));
  await writeFile(golden, `[\n${results.map((r) => `  ${JSON.stringify(r)}`).join(',\n')}\n]\n`);
}

const close = (actual, expected, tolerance, what) =>
  assert.ok(Math.abs(actual - expected) <= tolerance, `${what}: ${actual} is not close to ${expected}`);

test('the browser build matches the shared values', async (t) => {
  const cases = JSON.parse(await readFile(golden, 'utf8'));
  assert.equal(cases.length, CASES.length);
  for (const [i, expected] of cases.entries()) {
    await t.test(`case ${i}`, () => {
      const actual = solve(expected);
      close(actual.measurement_sum, expected.measurement_sum, 1e-6, 'measurements');
      close(actual.image_sum, expected.image_sum, 1e-4, 'image');
      assert.equal(actual.targets.length, expected.targets.length);
      actual.targets.forEach((target, j) => {
        close(target[0], expected.targets[j][0], 1e-6, 'x');
        close(target[1], expected.targets[j][1], 1e-6, 'y');
      });
    });
  }
});

test('people are found where they were put', () => {
  const { targets } = solve(CASES[1]);
  assert.equal(targets.length, 2);
  for (const [x, y] of CASES[1].people) {
    assert.ok(targets.some((t) => Math.hypot(t[0] - x, t[1] - y) < 0.15), `nobody near ${x}, ${y}`);
  }
});

test('solving again and again does not leak memory', () => {
  solve(CASES[0]);
  const before = module.HEAPF64.length;
  for (let i = 0; i < 300; i++) solve({ ...CASES[3], seed: i });
  assert.equal(module.HEAPF64.length, before);
});

// docs/real-walks.csv is written by the desktop program
test('the recorded walks score the same as on the desktop', async () => {
  const text = (path) => readFile(new URL(`../../${path}`, import.meta.url), 'utf8');
  const data = (name) => text(`viewer/data/basement/${name}`);
  const rows = (await text('docs/real-walks.csv')).trim().split(/\r?\n/).map((line) => line.split(','));
  const place = (string) => {
    const bytes = new TextEncoder().encode(`${string}\0`);
    const pointer = module._malloc(bytes.length);
    module.HEAPU8.set(bytes, pointer);
    return pointer;
  };
  for (const walk of ['1', '2', '1']) { // going back to the first must not change it
    const files = await Promise.all([
      data('sensor_coords_basement_m.txt'), data(`basement_listenx_out_${walk}.txt`),
      data('pivot_coords_basement_m.txt'), data(`path_basement_${walk}_f.txt`)]);
    const pointers = files.map(place);
    const scans = module._rti_walk_load(...pointers);
    pointers.forEach((pointer) => module._free(pointer));
    assert.equal(scans, walk === '1' ? 642 : 635);

    const truth = read(module._rti_walk_truth(), scans * 2);
    for (const [method, pointer] of [['tracked', module._rti_walk_tracked()], ['image-only', module._rti_walk_brightest()]]) {
      const answers = read(pointer, scans * 2);
      const errors = Array.from({ length: scans }, (_, i) =>
        Math.hypot(answers[2 * i] - truth[2 * i], answers[2 * i + 1] - truth[2 * i + 1]))
        .filter((e) => !Number.isNaN(e)).sort((a, b) => a - b);
      const [, , count, median] = rows.find((r) => r[0] === walk && r[1] === method);
      assert.equal(errors.length, Number(count));
      close(errors[Math.floor(0.5 * (errors.length - 1))], Number(median), 0.0051, `${method}, walk ${walk}`);
    }
  }
});

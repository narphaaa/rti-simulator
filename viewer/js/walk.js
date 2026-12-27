// the real house page. loads a recorded walk, hands it to the C++ (compiled to
// WebAssembly), and plays the result back.

import { RoomView } from './room.js';
import createModule from '../wasm/rti.mjs';

const HEIGHT = 2.4;      // of the drawn room. the recordings don't say.
const RADIO_HEIGHT = 0.3; // about the height of a plug socket
const TRAIL = 25;        // seconds of path to leave behind
const FROM = 50;         // seconds. everything before this is an empty house.
const DATA = new URL('../data/basement/', import.meta.url);

const read = async (name) => {
  const response = await fetch(new URL(name, DATA));
  if (!response.ok) throw new Error(`${name}: ${response.status}`);
  return response.text();
};

export class WalkSolver {
  static async load() {
    return new WalkSolver(await createModule());
  }

  constructor(module) {
    this.module = module;
  }

  #text(string) {
    const bytes = new TextEncoder().encode(`${string}\0`);
    const pointer = this.module._malloc(bytes.length);
    this.module.HEAPU8.set(bytes, pointer);
    return pointer;
  }

  // the text of the four files. returns everything the C++ worked out.
  solve({ sensors, scans, spots, order }) {
    const m = this.module;
    const texts = [sensors, scans, spots, order].map((text) => this.#text(text));
    const count = m._rti_walk_load(...texts);
    texts.forEach((pointer) => m._free(pointer));

    // copied out, because the memory is reused by the next walk
    const copy = (pointer, each) => m.HEAPF64.slice(pointer / 8, pointer / 8 + count * each);
    const radios = sensors.trim().split('\n').map((line) => line.trim().split(/\s+/).map(Number));
    const links = radios.length * (radios.length - 1) / 2;
    const size = [m._rti_walk_squares_x(), m._rti_walk_squares_y(), 1];
    return {
      count, radios, links, size,
      square: m._rti_walk_square_size(),
      times: copy(m._rti_walk_times(), 1),
      truth: copy(m._rti_walk_truth(), 2),
      tracked: copy(m._rti_walk_tracked(), 2),
      brightest: copy(m._rti_walk_brightest(), 2),
      changes: copy(m._rti_walk_changes(), links),
      images: copy(m._rti_walk_images(), size[0] * size[1]),
    };
  }
}

// how far off each answer was, in metres. NaN while nobody is walking.
export function errorsOf(walk, answers) {
  return Array.from({ length: walk.count }, (_, i) =>
    Math.hypot(answers[2 * i] - walk.truth[2 * i], answers[2 * i + 1] - walk.truth[2 * i + 1]));
}

// the same definitions as src/walk_study.cpp
export function summarise(errors) {
  const sorted = errors.filter((e) => !Number.isNaN(e)).sort((a, b) => a - b);
  return {
    median: sorted[Math.floor(0.5 * (sorted.length - 1))],
    within1m: sorted.filter((e) => e <= 1).length / sorted.length,
  };
}

const clock = (seconds) => `${Math.floor(seconds / 60)}:${String(Math.floor(seconds % 60)).padStart(2, '0')}`;

export async function startWalk(root) {
  const find = (name) => root.querySelector(`[data-walk="${name}"]`);
  const [solver, sensors, spots] = await Promise.all([
    WalkSolver.load(), read('sensor_coords_basement_m.txt'), read('pivot_coords_basement_m.txt')]);
  const walks = {};
  let walk = null;
  let view = null;
  let now = FROM;
  let playing = !matchMedia('(prefers-reduced-motion: reduce)').matches;
  let shown = -1;

  const load = async (number) => {
    if (!walks[number]) {
      const [scans, order] = await Promise.all([
        read(`basement_listenx_out_${number}.txt`), read(`path_basement_${number}_f.txt`)]);
      const started = performance.now();
      walks[number] = solver.solve({ sensors, scans, spots, order });
      walks[number].solveTime = (performance.now() - started) / walks[number].count;
    }
    return walks[number];
  };

  const answers = () => (find('tracker').checked ? walk.tracked : walk.brightest);
  const pair = (list, i) => [list[2 * i], list[2 * i + 1]];

  // the last scan that had arrived by this moment
  const scanAt = (time) => {
    let low = 0;
    let high = walk.count - 1;
    while (low < high) {
      const middle = Math.ceil((low + high) / 2);
      if (walk.times[middle] <= time) low = middle; else high = middle - 1;
    }
    return low;
  };

  const show = () => {
    find('time').value = String(now);
    find('clock').textContent = clock(now);
    const scan = scanAt(now);
    if (scan === shown) return;
    shown = scan;

    const squares = walk.size[0] * walk.size[1];
    const image = walk.images.subarray(scan * squares, (scan + 1) * squares);
    let peak = 0.3; // so that an almost blank image looks almost blank
    for (const value of image) peak = Math.max(peak, value);
    view.setVoxels(0, {
      size: walk.size, voxelSize: walk.square, peak,
      each: (visit) => { for (let i = 0; i < image.length; i++) visit(i, image[i]); },
    });
    view.setLinkLosses(walk.changes.subarray(scan * walk.links, (scan + 1) * walk.links));

    const truth = pair(walk.truth, scan);
    const inside = !Number.isNaN(truth[0]);
    const answer = pair(answers(), scan);
    view.setPeople(0, inside ? [answer, truth] : [answer], 0); // person 0 is drawn in blue
    view.setTargets(0, [answer]);

    const path = { truth: [], answer: [] };
    for (let i = scanAt(Math.max(FROM, now - TRAIL)); i <= scan; i++) {
      if (Number.isNaN(walk.truth[2 * i])) continue;
      path.truth.push(pair(walk.truth, i));
      path.answer.push(pair(answers(), i));
    }
    view.setTrails(0, [{ points: path.truth }, { points: path.answer, found: true }]);
    find('error').textContent = inside ? `${walk.errors[scan].toFixed(2)}m` : 'nobody in';
  };

  const refresh = () => {
    walk.errors = errorsOf(walk, answers());
    const { median, within1m } = summarise(walk.errors);
    find('median').textContent = `${median.toFixed(2)}m`;
    find('within').textContent = `${Math.round(within1m * 100)}%`;
    find('solve').textContent = `${walk.solveTime.toFixed(2)}ms`;
    shown = -1;
    show();
  };

  const choose = async () => {
    const wanted = find('walk').value;
    const loaded = await load(wanted);
    if (find('walk').value !== wanted) return; // changed again while loading
    walk = loaded;
    find('time').max = String(walk.times[walk.count - 1]);
    now = FROM;
    refresh();
  };

  const showPlaying = () => {
    find('play').textContent = playing ? 'pause' : 'play';
  };

  // wait for the results before drawing, so the first picture is a complete one
  walk = await load(find('walk').value);
  view = new RoomView(find('stage'), {
    room: [walk.size[0] * walk.square, walk.size[1] * walk.square, HEIGHT], tile: 0.5, scale: 1.8, loudest: 8, surface: walk.square,
  });
  view.setNodes(walk.radios.map(([x, y]) => [x, y, RADIO_HEIGHT]));
  find('time').min = String(FROM);
  find('links').textContent = String(walk.links);
  await choose();
  showPlaying();

  find('walk').addEventListener('change', () => choose().catch((error) => root.dispatchEvent(
    new CustomEvent('walkerror', { detail: error }))));
  find('tracker').addEventListener('change', refresh);
  find('play').addEventListener('click', () => { playing = !playing; showPlaying(); });
  find('time').addEventListener('input', () => { now = Number(find('time').value); show(); });

  let last = performance.now();
  const tick = (time) => {
    // a hidden tab stops getting frames, so don't leap forward when it's back
    const elapsed = Math.min(0.1, Math.max(0, (time - last) / 1000));
    last = time;
    if (playing) {
      now += elapsed * Number(find('speed').value);
      if (now >= walk.times[walk.count - 1]) now = FROM;
      show();
    }
    requestAnimationFrame(tick);
  };
  requestAnimationFrame(tick);
  root.dataset.ready = 'true';
}

// the live demo: the C++ simulator, compiled to WebAssembly, solving for
// wherever you drag people to.

import { RoomView } from './room.js';
import createModule from '../wasm/rti.mjs';

const ROOM = [2, 2, 2];
const VOXEL = 0.2;
const N = Math.round(ROOM[0] / VOXEL);
const MAX_PEOPLE = 4;
const WALL_GAP = 0.2; // keep people's middles at least this far from a wall
const STARTS = [[0.62, 0.7], [1.42, 1.35], [0.5, 1.55], [1.5, 0.5]];

// wraps the C functions in web/bindings.cpp
export class Simulator {
  static async load() {
    return new Simulator(await createModule());
  }

  constructor(module) {
    this.module = module;
    this.peopleBuffer = module._malloc(MAX_PEOPLE * 2 * 8);
  }

  // look a result up fresh every time: memory can move when it grows
  #read(pointer, length) {
    return this.module.HEAPF64.subarray(pointer / 8, pointer / 8 + length);
  }

  configure(layout, voxelSize) {
    this.voxels = this.module._rti_configure(layout, voxelSize);
    const flat = this.#read(this.module._rti_nodes(), this.module._rti_node_count() * 3);
    this.nodes = [];
    for (let i = 0; i < flat.length; i += 3) this.nodes.push([flat[i], flat[i + 1], flat[i + 2]]);
  }

  solve({ people, method, noise, seed }) {
    this.module.HEAPF64.set(people.flat(), this.peopleBuffer / 8);
    const count = this.module._rti_solve(this.peopleBuffer, people.length, method, noise, seed);
    const flat = this.#read(this.module._rti_targets(), count * 2);
    const targets = [];
    for (let i = 0; i < flat.length; i += 2) targets.push([flat[i], flat[i + 1]]);
    return {
      targets,
      image: this.#read(this.module._rti_image(), this.voxels),
      losses: this.#read(this.module._rti_measurements(), this.module._rti_link_count()),
      lambda: this.module._rti_lambda(),
    };
  }
}

// how many people have a ring within 25cm, and how far off those rings are.
// closest pairs first, which is enough for a readout.
export function score(people, targets) {
  const pairs = people.flatMap((p, i) => targets.map((t, j) => ({ i, j, d: Math.hypot(p[0] - t[0], p[1] - t[1]) })))
    .filter((pair) => pair.d <= 0.25)
    .sort((a, b) => a.d - b.d);
  const usedPeople = new Set();
  const usedTargets = new Set();
  let total = 0;
  for (const { i, j, d } of pairs) {
    if (usedPeople.has(i) || usedTargets.has(j)) continue;
    usedPeople.add(i);
    usedTargets.add(j);
    total += d;
  }
  return {
    found: usedPeople.size,
    extra: targets.length - usedTargets.size,
    error: usedPeople.size ? total / usedPeople.size : null,
  };
}

export async function startDemo(root) {
  const find = (name) => root.querySelector(`[data-demo="${name}"]`);
  const stage = find('stage');
  const simulator = await Simulator.load();
  const view = new RoomView(stage, { room: ROOM });

  let people = STARTS.slice(0, 2).map((p) => [...p]);
  let selected = 0;
  let seed = 1;
  let solveTime = null;

  const updateReadout = (targets, lambda) => {
    const { found, extra, error } = score(people, targets);
    find('found').textContent = people.length ? `${found} of ${people.length}` : 'empty room';
    find('error').textContent = error === null ? '–' : `${Math.round(error * 100)}cm`;
    find('extra').textContent = String(extra);
    find('time').textContent = `${solveTime.toFixed(solveTime < 10 ? 1 : 0)}ms`;
    find('lambda').textContent = lambda > 0 ? lambda.toPrecision(2) : 'not used';
  };

  const solve = () => {
    const started = performance.now();
    const { targets, image, losses, lambda } = simulator.solve({
      people,
      method: Number(find('method').value),
      noise: Number(find('noise').value),
      seed: seed++,
    });
    const elapsed = performance.now() - started;
    solveTime = solveTime === null ? elapsed : solveTime * 0.9 + elapsed * 0.1;

    let peak = 0;
    for (const value of image) peak = Math.max(peak, value);
    // an image this faint is what noise in an empty room looks like, so show
    // it as faint instead of stretching it to full strength. back-projection
    // isn't measured in dB/m and has no natural scale.
    const units = Number(find('method').value) !== 0;
    view.setVoxels(0, {
      size: [N, N, N], voxelSize: VOXEL, peak: units ? Math.max(peak, 0.8) : peak,
      each: (visit) => { for (let i = 0; i < image.length; i++) visit(i, image[i]); },
    });
    view.setLinkLosses(losses);
    view.setTargets(0, targets);
    updateReadout(targets, lambda);
  };

  // however fast the pointer moves, solve at most once per frame
  let queued = false;
  const queueSolve = () => {
    if (queued) return;
    queued = true;
    requestAnimationFrame(() => { queued = false; solve(); });
  };

  const showPeople = () => {
    selected = Math.min(selected, people.length - 1);
    view.setPeople(0, people, selected);
    find('count').textContent = String(people.length);
    find('fewer').disabled = people.length === 0;
    find('more').disabled = people.length === MAX_PEOPLE;
  };
  const move = (i, x, y) => {
    const clamp = (v, size) => Math.min(size - WALL_GAP, Math.max(WALL_GAP, v));
    people[i] = [clamp(x, ROOM[0]), clamp(y, ROOM[1])];
    showPeople();
    queueSolve();
  };

  const configure = () => {
    simulator.configure(Number(find('layout').value), VOXEL);
    view.setNodes(simulator.nodes);
    find('links').textContent = String(simulator.nodes.length * (simulator.nodes.length - 1) / 2);
    solve();
  };

  view.enableDragging({ onGrab: (i) => { selected = i; showPeople(); }, onMove: move });

  // the same thing from the keyboard: arrows move, enter picks the next person
  stage.addEventListener('keydown', (event) => {
    const step = event.shiftKey ? 0.2 : 0.05;
    const moves = { ArrowLeft: [-step, 0], ArrowRight: [step, 0], ArrowUp: [0, step], ArrowDown: [0, -step] };
    if (!people.length) return;
    if (moves[event.key]) {
      event.preventDefault();
      const [dx, dy] = moves[event.key];
      move(selected, people[selected][0] + dx, people[selected][1] + dy);
    } else if (event.key === 'Enter') {
      selected = (selected + 1) % people.length;
      showPeople();
    }
  });

  find('more').addEventListener('click', () => {
    // the free starting spot furthest from everyone already there
    const room = (spot) => Math.min(...people.map((p) => Math.hypot(p[0] - spot[0], p[1] - spot[1])));
    const spot = people.length ? STARTS.reduce((best, s) => (room(s) > room(best) ? s : best)) : STARTS[0];
    people.push([...spot]);
    selected = people.length - 1;
    showPeople();
    solve();
  });
  find('fewer').addEventListener('click', () => { people.pop(); showPeople(); solve(); });
  find('layout').addEventListener('change', configure);
  find('method').addEventListener('change', solve);
  find('noise').addEventListener('input', () => {
    find('noise-value').textContent = `${Number(find('noise').value).toFixed(1)}dB`;
    queueSolve();
  });

  // real sensors never stop reporting, so take fresh noisy measurements a few
  // times a second, but only while the demo is on screen and switched on
  const running = find('running');
  running.checked = !matchMedia('(prefers-reduced-motion: reduce)').matches;
  let onScreen = false;
  new IntersectionObserver(([entry]) => { onScreen = entry.isIntersecting; }).observe(stage);
  setInterval(() => { if (running.checked && onScreen && !document.hidden) solve(); }, 300);

  showPeople();
  configure();
  root.dataset.ready = 'true';
}

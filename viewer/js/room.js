// draws rooms full of voxels with three.js.
//
// used in two places: the live demo imports it, and the simulator pastes it
// into the 3D pages it exports. so it can't import anything except three.

import * as THREE from 'three';
import { OrbitControls } from 'three/addons/controls/OrbitControls.js';

// colours go to the screen exactly as written, with no conversion
THREE.ColorManagement.enabled = false;

const PAPER = 0xF3F1EA;
const INK = 0x111010;
const NODE = 0x4488ff;

const CUTOFF = 0.35; // voxels fainter than this fraction of the peak aren't drawn

// black, blue, cyan, green, yellow, red. the same scale as Visualiser::heat_map
// in the C++. 0 to 1 in, three numbers from 0 to 1 out.
const STOPS = [[0, 0, 0], [0, 0, 1], [0, 1, 1], [0, 1, 0], [1, 1, 0], [1, 0, 0]];

export function heatMap(value) {
  const position = Math.min(1, Math.max(0, value)) * (STOPS.length - 1);
  const lower = Math.min(Math.floor(position), STOPS.length - 2);
  const t = position - lower;
  return STOPS[lower].map((c, i) => c * (1 - t) + STOPS[lower + 1][i] * t);
}

// the simulator has z pointing up, three.js has y pointing up. negating y keeps
// the room the right way round. simply swapping y and z would mirror it.
const toWorld = (x, y, z) => new THREE.Vector3(x, z, -y);

const PERSON = { width: 0.4, depth: 0.3, height: 1.7 };
const SPACING = 1.5; // distance between side-by-side rooms, in room widths

// a sign that floats above a room and always faces the camera
function makeLabel(text) {
  const canvas = document.createElement('canvas');
  canvas.width = 512;
  canvas.height = 128;
  const ctx = canvas.getContext('2d');
  const texture = new THREE.CanvasTexture(canvas);
  texture.minFilter = THREE.LinearFilter;

  const paint = () => {
    ctx.clearRect(0, 0, 512, 128);
    ctx.font = '500 50px "JetBrains Mono", monospace';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    const width = Math.min(ctx.measureText(text).width + 48, 508);
    ctx.fillStyle = 'rgba(17,16,16,0.88)';
    ctx.fillRect((512 - width) / 2, 20, width, 88);
    ctx.strokeStyle = 'rgba(243,241,234,0.15)';
    ctx.lineWidth = 2;
    ctx.strokeRect((512 - width) / 2, 20, width, 88);
    ctx.fillStyle = '#F3F1EA';
    ctx.fillText(text, 256, 66, width - 24);
    texture.needsUpdate = true;
  };
  paint();

  const sprite = new THREE.Sprite(new THREE.SpriteMaterial({ map: texture, transparent: true, depthTest: false }));
  sprite.scale.set(1.6, 0.4, 1);
  sprite.renderOrder = 999;
  return { sprite, paint };
}

export class RoomView {
  // room: [x, y, z] in metres.
  // labels: one per room drawn side by side. '' for no label.
  // tile: distance between the lines on the floor, in metres.
  // scale: how much to enlarge the markers. a sensor drawn for a 2m room is
  // hard to see in a whole house.
  // loudest: the change in dB that turns a link fully blue.
  // surface: height to draw rings and trails at, in metres. raise it to keep
  // them on top of a flat layer of voxels.
  constructor(container, { room, labels = [''], tile = 0.2, scale = 1, loudest = 1.6, surface = 0 }) {
    this.container = container;
    this.room = room;
    this.tile = tile;
    this.scale = scale;
    this.loudest = loudest;
    this.surface = surface;
    this.scene = new THREE.Scene();
    this.scene.background = new THREE.Color(PAPER);
    this.camera = new THREE.PerspectiveCamera(50, 1, 0.1, 100);
    this.renderer = new THREE.WebGLRenderer({ antialias: true });
    this.renderer.outputColorSpace = THREE.LinearSRGBColorSpace;
    this.renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
    container.append(this.renderer.domElement);

    // three.js divides light by pi
    this.scene.add(new THREE.AmbientLight(0xffffff, 0.55 * Math.PI));
    const sun = new THREE.DirectionalLight(0xffffff, 0.6 * Math.PI);
    sun.position.set(5, 10, 5);
    this.scene.add(sun);

    this.panels = labels.map((label, i) => this.#makePanel(label, i));

    this.controls = new OrbitControls(this.camera, this.renderer.domElement);
    this.controls.enableDamping = true;
    this.controls.addEventListener('change', () => this.draw());

    this.resizeObserver = new ResizeObserver(() => this.#resize());
    this.resizeObserver.observe(container);
    this.#resize();
  }

  #makePanel(label, index) {
    const [rx, ry, rz] = this.room;
    const group = new THREE.Group();
    group.position.x = index * rx * SPACING;
    this.scene.add(group);

    const box = new THREE.LineSegments(
      new THREE.EdgesGeometry(new THREE.BoxGeometry(rx, rz, ry)),
      new THREE.LineBasicMaterial({ color: INK, transparent: true, opacity: 0.35 }),
    );
    box.position.copy(toWorld(rx / 2, ry / 2, rz / 2));
    group.add(box);

    const floor = [];
    for (let x = 0; x <= rx + 1e-6; x += this.tile) floor.push(toWorld(x, 0, 0), toWorld(x, ry, 0));
    for (let y = 0; y <= ry + 1e-6; y += this.tile) floor.push(toWorld(0, y, 0), toWorld(rx, y, 0));
    group.add(new THREE.LineSegments(
      new THREE.BufferGeometry().setFromPoints(floor), new THREE.LineBasicMaterial({ color: 0x1a1a1a }),
    ));

    if (label) {
      const { sprite, paint } = makeLabel(label.toUpperCase());
      sprite.position.copy(toWorld(rx / 2, ry / 2, rz + 0.55));
      group.add(sprite);
      // the font may arrive after the first drawing
      document.fonts.load('500 50px "JetBrains Mono"').then(() => { paint(); this.draw(); }, () => {});
    }

    const layer = () => { const g = new THREE.Group(); group.add(g); return g; };
    return { group, voxels: null, nodes: layer(), links: null, people: layer(), targets: layer(), trails: layer() };
  }

  #clear(group) {
    for (const child of [...group.children]) {
      group.remove(child);
      child.traverse((o) => { o.geometry?.dispose(); o.material?.dispose(); });
    }
  }

  // nodes: [[x, y, z], ...]. every pair is joined by a link.
  setNodes(nodes) {
    for (const panel of this.panels) {
      this.#clear(panel.nodes);
      const spheres = new THREE.InstancedMesh(
        new THREE.SphereGeometry(0.05 * this.scale, 16, 16),
        new THREE.MeshPhongMaterial({ color: NODE, emissive: 0x224488 }),
        nodes.length,
      );
      nodes.forEach((n, i) => spheres.setMatrixAt(i, new THREE.Matrix4().setPosition(toWorld(...n))));
      panel.nodes.add(spheres);

      const ends = [];
      for (let a = 0; a < nodes.length; a++) {
        for (let b = a + 1; b < nodes.length; b++) ends.push(toWorld(...nodes[a]), toWorld(...nodes[b]));
      }
      const geometry = new THREE.BufferGeometry().setFromPoints(ends);
      geometry.setAttribute('color', new THREE.BufferAttribute(new Float32Array(ends.length * 4), 4));
      panel.links = new THREE.LineSegments(
        geometry, new THREE.LineBasicMaterial({ vertexColors: true, transparent: true, depthWrite: false }),
      );
      panel.nodes.add(panel.links);
    }
    this.setLinkLosses(null);
  }

  // losses: dB lost on each link, in the same order as the pairs above.
  // links that lost signal turn blue. null draws them all the same.
  setLinkLosses(losses) {
    const links = this.panels[0].links.geometry.attributes.color.count / 2;
    const quiet = Math.min(0.12, 12 / links); // or a few hundred links turn the room grey
    const ink = new THREE.Color(INK);
    const blue = new THREE.Color(NODE);
    const mixed = new THREE.Color();
    for (const panel of this.panels) {
      const colours = panel.links.geometry.attributes.color;
      for (let link = 0; link < links; link++) {
        const level = losses ? Math.min(1, Math.max(0, losses[link] / this.loudest)) : 0;
        mixed.lerpColors(ink, blue, level);
        for (const end of [2 * link, 2 * link + 1]) {
          colours.setXYZW(end, mixed.r, mixed.g, mixed.b, quiet + 0.6 * level * level);
        }
      }
      colours.needsUpdate = true;
    }
    this.draw();
  }

  // draw every voxel above the cutoff. the more it absorbs, the further along
  // the heat map and the more solid it is.
  // each: a function that calls back with (flat index, value) for each voxel
  setVoxels(index, { size, voxelSize, peak, each }) {
    const panel = this.panels[index];
    const [nx, ny, nz] = size;
    const capacity = nx * ny * nz;
    if (panel.voxels?.userData.capacity !== capacity) {
      if (panel.voxels) {
        panel.group.remove(panel.voxels);
        panel.voxels.material.dispose();
        panel.voxels.dispose();
      }
      // a BatchedMesh draws them all in one go, furthest first, which is what
      // makes see-through cubes look right
      const edge = voxelSize * 0.9;
      const mesh = new THREE.BatchedMesh(
        capacity, 24, 36, new THREE.MeshPhongMaterial({ transparent: true, depthWrite: false }),
      );
      const cube = mesh.addGeometry(new THREE.BoxGeometry(edge, edge, edge));
      const matrix = new THREE.Matrix4();
      for (let flat = 0; flat < capacity; flat++) {
        mesh.addInstance(cube);
        const i = flat % nx;
        const j = Math.floor(flat / nx) % ny;
        const k = Math.floor(flat / (nx * ny));
        matrix.setPosition(toWorld((i + 0.5) * voxelSize, (j + 0.5) * voxelSize, (k + 0.5) * voxelSize));
        mesh.setMatrixAt(flat, matrix);
        mesh.setVisibleAt(flat, false);
      }
      mesh.userData = { capacity, shown: [] };
      mesh.frustumCulled = false;
      mesh.perObjectFrustumCulled = false;
      panel.voxels = mesh;
      panel.group.add(mesh);
    }

    const mesh = panel.voxels;
    for (const flat of mesh.userData.shown) mesh.setVisibleAt(flat, false);
    mesh.userData.shown = [];
    if (peak > 0) {
      const colour = new THREE.Vector4();
      each((flat, value) => {
        const level = value / peak;
        if (level <= CUTOFF) return;
        mesh.setColorAt(flat, colour.set(...heatMap(level), 0.3 + 0.65 * level));
        mesh.setVisibleAt(flat, true);
        mesh.userData.shown.push(flat);
      });
    }
    this.draw();
  }

  // outlines showing where people really are
  setPeople(index, people, selected = -1) {
    const { people: layer } = this.panels[index];
    this.#clear(layer);
    people.forEach(([x, y], i) => {
      const shape = new THREE.BoxGeometry(PERSON.width, PERSON.height, PERSON.depth);
      const outline = new THREE.LineSegments(
        new THREE.EdgesGeometry(shape),
        new THREE.LineBasicMaterial({ color: i === selected ? NODE : INK }),
      );
      // invisible, but gives the pointer something solid to grab
      const handle = new THREE.Mesh(shape, new THREE.MeshBasicMaterial({ colorWrite: false, depthWrite: false }));
      handle.userData.person = i;
      const person = new THREE.Group();
      person.add(outline, handle);
      person.position.copy(toWorld(x, y, PERSON.height / 2));
      layer.add(person);
    });
    this.draw();
  }

  // rings on the floor showing where the simulator thinks people are
  setTargets(index, targets) {
    const { targets: layer } = this.panels[index];
    this.#clear(layer);
    for (const [x, y] of targets) {
      const ring = new THREE.Mesh(
        new THREE.RingGeometry(0.25 * this.scale, 0.28 * this.scale, 48),
        new THREE.MeshBasicMaterial({ color: NODE, side: THREE.DoubleSide, depthTest: false, transparent: true }),
      );
      ring.rotation.x = -Math.PI / 2;
      ring.position.copy(toWorld(x, y, this.surface + 0.005));
      if (this.surface > 0) ring.renderOrder = 2;
      layer.add(ring);
    }
    this.draw();
  }

  // lines on the floor showing where people have been.
  // trails: [{ points: [[x, y], ...], found: true for the simulator's answer }]
  setTrails(index, trails) {
    const { trails: layer } = this.panels[index];
    this.#clear(layer);
    for (const { points, found } of trails) {
      if (points.length < 2) continue;
      const line = new THREE.Line(
        new THREE.BufferGeometry().setFromPoints(points.map(([x, y]) => toWorld(x, y, this.surface + 0.01))),
        new THREE.LineBasicMaterial({ color: found ? NODE : INK, depthTest: false, transparent: true }),
      );
      line.renderOrder = 1;
      layer.add(line);
    }
    this.draw();
  }

  // let people be dragged around the first room.
  // onGrab(person), onMove(person, x, y)
  enableDragging({ onGrab, onMove }) {
    const canvas = this.renderer.domElement;
    const raycaster = new THREE.Raycaster();
    const ground = new THREE.Plane(new THREE.Vector3(0, 1, 0), 0);
    const point = new THREE.Vector3();
    let held = null;

    const aim = (event) => {
      const box = canvas.getBoundingClientRect();
      raycaster.setFromCamera(new THREE.Vector2(
        ((event.clientX - box.left) / box.width) * 2 - 1,
        1 - ((event.clientY - box.top) / box.height) * 2,
      ), this.camera);
    };
    const personUnder = (event) => {
      aim(event);
      return raycaster.intersectObjects(this.panels[0].people.children)
        .find((hit) => hit.object.userData.person !== undefined);
    };

    // capture phase, so this gets to decide before OrbitControls sees it
    canvas.addEventListener('pointerdown', (event) => {
      const hit = personUnder(event);
      if (!hit) return;
      event.stopImmediatePropagation();
      canvas.setPointerCapture(event.pointerId);
      // drag along a plane at the height they were grabbed, so they stay
      // under the pointer
      ground.constant = -hit.point.y;
      const centre = hit.object.parent.position;
      held = {
        person: hit.object.userData.person,
        pointer: event.pointerId,
        dx: centre.x - hit.point.x,
        dz: centre.z - hit.point.z,
      };
      canvas.style.cursor = 'grabbing';
      onGrab(held.person);
    }, { capture: true });

    // stop a touch that lands on a person from scrolling the page
    canvas.addEventListener('touchstart', (event) => { if (held) event.preventDefault(); }, { passive: false });

    canvas.addEventListener('pointermove', (event) => {
      if (!held) {
        if (event.pointerType === 'mouse') canvas.style.cursor = personUnder(event) ? 'grab' : '';
        return;
      }
      if (event.pointerId !== held.pointer) return;
      aim(event);
      if (raycaster.ray.intersectPlane(ground, point)) {
        onMove(held.person, point.x + held.dx, -(point.z + held.dz));
      }
    });

    const release = (event) => {
      if (held && event.pointerId === held.pointer) {
        held = null;
        canvas.style.cursor = '';
      }
    };
    canvas.addEventListener('pointerup', release);
    canvas.addEventListener('pointercancel', release);
  }

  #resize() {
    const { clientWidth: width, clientHeight: height } = this.container;
    if (!width || !height) return;
    this.renderer.setSize(width, height);
    this.camera.aspect = width / height;

    // stand far enough back to fit every room, whatever the window's shape.
    // keep the current viewing angle if someone has already turned the room.
    const [rx, ry, rz] = this.room;
    const several = this.panels.length > 1;
    const across = rx * (1 + (this.panels.length - 1) * SPACING);
    const target = new THREE.Vector3(across / 2, rz / 2, -ry / 2);
    const radius = Math.hypot(across, ry, rz) / 2;
    const halfAngle = THREE.MathUtils.degToRad(this.camera.fov / 2);
    const narrowest = Math.min(halfAngle, Math.atan(Math.tan(halfAngle) * this.camera.aspect));
    const direction = this.framed
      ? this.camera.position.clone().sub(this.controls.target).normalize()
      : new THREE.Vector3(...(several ? [3, 2, 4] : [1.3, 1, 1.3])).normalize();
    this.framed = true;
    this.controls.target.copy(target);
    this.camera.position.copy(target).addScaledVector(direction, radius / Math.sin(narrowest) * (several ? 0.9 : 1.05));
    this.camera.updateProjectionMatrix();
    this.controls.update();
    this.draw();
  }

  // draw once on the next frame, however many times it's asked for. nothing
  // runs while the picture isn't changing.
  draw() {
    if (this.pending) return;
    this.pending = requestAnimationFrame(() => {
      this.pending = null;
      // while the room is still gliding to a stop, this asks for another frame
      this.controls.update();
      this.renderer.render(this.scene, this.camera);
    });
  }
}

# 06-visualisation: c++ vectors to 3d browser viewer

at the end of the pipeline we have a solved $\hat{\mathbf{x}}$ vector from the Tikhonov engine. it is an `Eigen::VectorXd` representing a 20×20×20 room. 8,000 floating-point numbers. completely unreadable on its own.

this module covers how those 8,000 numbers get turned into three different human-readable outputs, and why the viewer is a decoupled web frontend instead of native C++ graphics.

---

## three output formats

the `Visualiser` class exposes three output tiers, each useful at a different stage of debugging.

| format | use when | how |
| --- | --- | --- |
| ASCII slice | fastest sanity check while iterating on the solver | `print_slice_z(out, grid, layer)` |
| PPM image | you want a static 2D heatmap to drop into a report | `export_ppm("out.ppm", {&truth, &image}, layer)` |
| Three.js HTML | full 3D interactive view for presentation / writeup | `export_html("out.html", "title", panels, network)` |

### 1. ASCII slice (the debugging tier)

the fastest way to check if the solver is finding anything at all is to print a 2D slice directly to the terminal. `print_slice_z` walks a fixed layer of the voxel grid and maps each value to one of ten characters: ` .:-=+*#%@`. higher attenuation gets the denser character.

it looks like this (real output from `rti-simulator run`):

```
+--------------------+
|        .           |
|                  . |
|                ....|
|                ....|
|      ......    ... |
|     ..:::::..      |
|     .:--==-::.     |
|     .:=+**+=:.   ..|
|     .-+*%%#+-.. ...|
|     .-+#@@%*=:.....|
|     .-+#@@#*=:.  ..|
|      :=*##*+-.     |
|      .:==+=-:.     |
|..     ..::::..     |
|.....       ..      |
|......              |
|.....               |
|.....               |
|.....               |
|.....               |
+--------------------+
```

that's the reconstructed image of a person standing dead-centre in the 2×2×2m room, sliced at mid-height, with 0.5dB of noise. `@` is the peak. the dots in the corners are noise. no GPU required.

### 2. PPM heatmap (the report tier)

PPM (Portable Pixmap Format) is about the simplest image format in existence. the file is a short text header:

```
P6
804 400
255
```

one magic number, the width and height, and the max colour value. then three bytes for every pixel: red, green, blue. you can write it with `std::ofstream` alone. no image library, no PNG encoder, no zlib. (there's also a `P3` version with the numbers written out as text, which is easier to read but several times bigger.)

the mapping from attenuation to pixel colour:

1. find the peak value across everything being drawn
2. for each voxel in the slice, compute `t = value / peak`
3. map `t ∈ [0,1]` along a heat map: black → blue → cyan → green → yellow → red
4. write the three bytes

each voxel becomes a 20×20 pixel block. truth and reconstruction are drawn side by side on the same scale, so you can eyeball-diff them in one glance.

### 3. three.js HTML (the presentation tier)

the PPM is fine for a static slice, but RTI is fundamentally volumetric — a single slice doesn't do it justice. for the real 3D view, `export_html` writes a fully self-contained HTML file.

"self-contained" is the critical word. the file loads the Three.js library from a CDN, but **all of the voxel data is inside the HTML**. no fetching, no backend, no CORS. you can email the file or drop it on any static host and it just works.

the page has three parts:

1. a template, `web/page-template.html`, with gaps to fill in
2. the scene as JSON: the room size, the nodes, and an `[index, value]` pair for each voxel over 35% of the peak
3. the drawing code, `viewer/js/room.js`, pasted in

the C++ never writes any JavaScript. it fills in the data, and the same drawing code turns it into a picture every time:

```cpp
std::string page = embedded_template();
replace_once(page, "{{TITLE}}", escape_html(title));
replace_once(page, "{{HEADING}}", escape_html(title));
replace_once(page, "{{ROOM_JS}}", embedded_room_js());
replace_once(page, "{{DATA}}", json);
```

`embedded_template()` and `embedded_room_js()` come from a header that CMake generates by turning those two files into byte arrays. so the finished program is a single file that doesn't need to find anything at run time.

`room.js` then does this on load:

1. creates a Three.js `Scene` with an ambient + directional light, a wireframe of the room and a grid on the floor
2. adds a see-through cube for each voxel, coloured and opacity-scaled from its value, and drawn from back to front so that they blend correctly
3. adds blue spheres at each node, lines for every link, and a blue ring on the floor around each person that was found
4. attaches `OrbitControls` so you can click-drag to rotate and scroll to zoom

one trap: the simulator has $z$ pointing up, and Three.js has $y$ pointing up. swapping the two looks right, but it turns the room into its mirror image. one axis has to be negated as well.

---

## why decouple the viewer at all?

the classic beginner move is to write the renderer directly inside the solver class. `Reconstructor::draw()` calls into OpenGL, allocates VBOs, manages shaders, handles window resize events. six weeks later you can't test the solver without a graphics card and the class has grown to 2000 lines.

i explicitly did not do this. the C++ math core (`rti-core` in CMake) has no knowledge of rendering. it exports flat data, and a separate frontend visualises it. the benefits:

1. **testability.** i can run the whole reconstruction pipeline on a headless server with zero display. the test suite doesn't need a GPU.
2. **portability.** the HTML file runs on any browser — laptop, phone, Chromebook, uni library terminal. no install, no permissions.
3. **separation of concerns.** if i ever want to swap Three.js for Plotly or Babylon.js, i only change `room.js`. the solver doesn't even notice.
4. **reuse.** the live demo on the website draws its room with the same `room.js`.

this is the classic **presentation/logic separation** pattern from software engineering. the maths engine produces pure data, and the view consumes it. if you're asked about architectural patterns in an interview, this is the exact example to reach for.

---

## the rendering pipeline (data → pixels)

for completeness, here is the full chain of transformations a single voxel's attenuation value goes through before you see it on screen:

```
Eigen::VectorXd x              (solver output, 8,000 doubles)
      ↓ to_grid()
VoxelGrid                       (same values, 3D indexed)
      ↓ export_html()
[index, value] pairs            (JSON inside the page, bright voxels only)
      ↓ room.js: setVoxels()
position, colour, opacity       (one instance of a cube each)
      ↓ WebGL
pixels on screen                (what you actually see)
```

the first two steps happen in C++, once. the rest happens in the browser. no server in the loop, no roundtrip, no state.

---

## the live demo

the website goes one step further and runs the C++ itself. Emscripten compiles the same source files to WebAssembly, and `web/bindings.cpp` exposes a few plain functions to JavaScript. when you drag a person:

1. JavaScript writes their position into the WebAssembly memory
2. `rti_solve` simulates new measurements, reconstructs and finds people
3. JavaScript reads the image straight out of the same memory and hands it to `room.js`

the whole module is about 110KB. see `web/README.md` for how to build it.

---

## output files

`rti-simulator run --scene two_people --out results` writes:

- `results/two_people.html` — ground truth and reconstruction, side by side in 3D
- `results/two_people.ppm` — the same two as a slice at mid-height

the website is the `viewer/` folder, which vercel serves as it is.

this is the full end-to-end simulator. next up in the syllabus: the critical evaluation folder — where the whole architecture gets torn apart.

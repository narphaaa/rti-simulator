# the browser build

`viewer/` is the whole website and is served as it is, with no build step. most of it is plain HTML. the live demo (`viewer/demo.html`) and the real house (`viewer/real.html`) also run the C++ itself, compiled to WebAssembly.

| file | what it is |
| --- | --- |
| `web/bindings.cpp` | the functions JavaScript can call |
| `viewer/wasm/rti.mjs`, `rti.wasm` | the compiled result, committed so the site needs no build |
| `viewer/js/live.js` | the demo: controls, dragging, the solve loop |
| `viewer/js/walk.js` | the real house: loads a recording, plays it back |
| `viewer/data/basement/` | the recordings. the desktop program reads the same files |
| `viewer/js/room.js` | draws a room with three.js. the C++ also pastes it into the 3D pages it exports |
| `web/page-template.html` | the page the C++ exports |

## rebuilding the WebAssembly

needed after changing anything in `src/` that the site uses. install [Emscripten](https://emscripten.org/docs/getting_started/downloads.html), then from the project folder:

```bash
emcmake cmake -S . -B build-web -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
cp build-web/rti.mjs build-web/rti.wasm viewer/wasm/
```

## testing

needs Node 22 or newer.

```bash
cd web
npm ci
npx playwright install chromium
npm test
```

- `test:simulator` runs the committed WebAssembly and checks it against `tests/golden.json`. the native tests check the same file, so the demo is known to agree with the desktop program.
- `test:site` opens every page in a real browser and uses the demo and the real house page. the site loads three.js from a CDN, and the tests use the same files from npm instead, so they work offline.

if a change to the maths is meant to change the answers, refresh the shared values with `UPDATE_GOLDEN=1 npm run test:simulator`.

## trying it locally

browsers won't load WebAssembly from a `file://` page, so serve the folder:

```bash
python3 -m http.server -d viewer
```

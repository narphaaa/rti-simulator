# RTI 3D Volumetric Simulator

a C++ simulator for 3D radio tomographic imaging (RTI) - reconstructing images of objects in a room by analysing how radio signals attenuate between pairs of wireless sensor nodes.

think of it like a CT scan, but with WiFi signals instead of X-rays.

**[try the live demo](https://0xnath-rti.vercel.app/demo.html)**: drag people around a room and watch the simulator find them. it's this C++, compiled to WebAssembly.

**[watch it follow a real person](https://0xnath-rti.vercel.app/real.html)**: ten real radios in a real house, from recordings by the University of Utah.

## what it does

- simulates a network of wireless sensor nodes placed around a 3D space
- models how radio signals attenuate when passing through objects (people, walls)
- reconstructs a 3D voxel image of the environment from signal measurements
- finds the people in that image and scores the answer against the truth
- follows a real person around a house, from recorded radio measurements
- visualises the result in the terminal, as 2D images, and in interactive 3D

## on real radios

[![following a person around a basement](docs/real-house.png)](https://0xnath-rti.vercel.app/real.html)

someone walks around a basement with 10 radios in it. the black box is where they really are, and the blue one is where the radios say. the settings were chosen on one recording, and these are the results on a different one:

<!-- results:walks -->
| method | median error | 90th percentile | within 1m | median on walk 1, used for tuning |
| --- | --- | --- | --- | --- |
| guess the middle of the house | 2.51m | 3.81m | 13% | 2.51m |
| the example program published with the data | 1.01m | 2.74m | 49% | 1.07m |
| this solver, one image at a time | 0.83m | 2.44m | 57% | 0.78m |
| this solver, with the tracker | 0.62m | 1.64m | 74% | 0.63m |
<!-- /results:walks -->

real signals bounce off walls, so about one image in five points more than 2m away from the person. the tracker fixes most of that by remembering where they were. [docs/06-real-measurements.md](docs/06-real-measurements.md) explains how it works and what it still can't do.

## in simulation

one person standing at a random spot in a 2m room, 500 times over, with 0.5dB of noise on every link. "found" means the answer was within 0.25m.

<!-- results:summary -->
| sensors and method | found | median error | 90th percentile | false targets |
| --- | --- | --- | --- | --- |
| guess the middle of the room | 7% | 0.628m | 0.818m | – |
| 8 in the corners, tikhonov | 14% | 1.399m | 1.936m | 2.47 |
| 24 in three rings, tikhonov | 95% | 0.121m | 0.351m | 2.80 |
| 8 in the corners, smooth | 21% | 0.868m | 1.639m | 1.62 |
| 24 in three rings, smooth | 99% | 0.075m | 0.144m | 0.06 |
<!-- /results:summary -->

always guessing the middle of the room is the score to beat, and with eight corner nodes the typical error is worse than that. 24 of their 28 links run along the walls, floor and ceiling, where nobody stands. moving the nodes matters more than changing the maths.

![location error across the floor for both layouts](docs/error-map.svg)

these are simulated, straight-line numbers. real radio also reflects and bends, which is why the real house is harder. [docs/results.md](docs/results.md) has noise, crowds, empty rooms and resolution.

## the maths

the core problem is an inverse problem: given signal measurements **y** and a weight matrix **W**, recover the attenuation image **x**:

```
y = Wx + noise
```

solved using Tikhonov regularisation:

```
x = (W^T W + lambda * I)^{-1} W^T y
  = W^T (W W^T + lambda * I)^{-1} y
```

both lines give the same answer. the first needs a voxels x voxels matrix, the second only links x links, which is why a new image takes well under a millisecond even at 32,768 voxels. lambda is chosen from the data by cross-validation.

the `smooth` method goes one step further and assumes that nearby voxels look alike, because people are bigger than voxels.

weight matrix W is computed using Siddon's ray-voxel intersection algorithm (Medical Physics, 1985). the derivations are in [docs/math-appendix.md](docs/math-appendix.md).

## building

requires CMake 3.24+, a C++17 compiler and git. the libraries are downloaded automatically the first time.

```bash
git clone https://github.com/narphaaa/rti-simulator
cd rti-simulator
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel

./build/rti-simulator                                      # every built-in scene
./build/rti-simulator run --scene two_people --out results # one scene, with a 3D page
./build/rti-simulator walk                                 # the real recordings
./build/rti-simulator help                                 # everything else
```

on Windows with Visual Studio, build with `cmake --build build --config Release` and the program is in `build\Release`.

## testing

```bash
ctest --test-dir build --output-on-failure           # add -C Release with Visual Studio
ctest --test-dir build --output-on-failure -LE slow  # skip the 10 second one
```

the browser build and the website have their own tests, described in [web/README.md](web/README.md). every push runs all of it on Linux, macOS and Windows.

## dependencies

- [Eigen](https://eigen.tuxfamily.org/) - linear algebra (matrices, solvers)
- [nlohmann/json](https://github.com/nlohmann/json) - scene configuration files
- [Catch2](https://github.com/catchorg/Catch2) - tests only

the recordings in `viewer/data/basement` are by Neal Patwari, University of Utah, and have [their own licence](viewer/data/basement/README.md) (GPL v3).

## project structure

```
src/
  voxel_grid.cpp/h    - 3D voxel grid representation
  node.cpp/h          - sensor nodes, radio links and layouts
  scene.cpp/h         - what's in the room, and exact path loss through it
  scene_json.cpp      - loading and saving scenes
  random.h            - random numbers that match on every platform
  forward_model.cpp/h - signal propagation (Siddon's algorithm)
  reconstructor.cpp/h - inverse problem solver (four methods)
  evaluation.cpp/h    - finding people and scoring the answer
  study.cpp/h         - accuracy over hundreds of random scenes
  recording.cpp/h     - reads measurements from real radios
  tracker.cpp/h       - follows someone from scan to scan (Bayes filter)
  walk.cpp/h          - the real house, from raw readings to positions
  walk_study.cpp      - scores the real house
  visualiser.cpp/h    - ASCII, PPM image, and 3D HTML output
  cli.cpp/h, main.cpp - the command line program

tests/                - unit, integration and regression tests
web/                  - WebAssembly bindings and browser tests
viewer/               - the website, including the live demo and the recordings
scenes/               - JSON scene configuration files
tools/                - copies measured results into the docs

docs/
  results.md            - every measured number, and how to reproduce it
  01-analysis.md        - problem definition, research, requirements
  02-design.md          - architecture, algorithms, class design
  03-development-log.md - iterative build diary
  04-testing.md         - test plans and results
  05-evaluation.md      - requirements check, performance, reflection
  06-real-measurements.md - the same solver on real radios
  math-appendix.md      - full mathematical derivations
  references.md         - papers, books, resources

learning/             - the maths from A-level upwards
portfolio/            - write-ups of each part
```

## author

nathan pang

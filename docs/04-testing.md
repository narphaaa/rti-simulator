# Testing

## 1. test plan

testing is structured in five layers:

1. **unit tests**: verify individual components against hand calculations or a slower, simpler method
2. **integration tests**: run the whole program (scene -> measurements -> reconstruction -> detection) and check what comes out
3. **regression tests**: re-run the published study and fail if any number in the docs has drifted
4. **cross-platform tests**: check that the browser build gives the same answers as the native one
5. **browser tests**: open every page of the website and use the live demo

the native tests use [Catch2](https://github.com/catchorg/Catch2) and live in `tests/`. the browser ones use Node's test runner and Playwright and live in `web/test/`.

```bash
ctest --test-dir build --output-on-failure
```

GitHub Actions runs all of them on every push, with GCC and Clang on Linux, Apple Clang on macOS and MSVC on Windows. a separate job repeats the native tests with address and undefined behaviour sanitizers, which catch memory errors that otherwise go unnoticed.

## 2. unit tests

each table row is a real test. the names in the source are close to the descriptions here.

### 2.1 voxel grid (`tests/test_voxel_grid.cpp`)

| test | expected |
| --- | --- |
| 2m room at 0.1m and 0.2m | 8,000 and 1,000 voxels |
| 1.05m room at 0.15m | 7 voxels a side, not 8 (floating point makes 1.05 / 0.15 slightly more than 7) |
| rooms that don't divide evenly | round up, so nothing is cut off |
| flat index -> 3D -> flat index | unchanged, for every voxel |
| outside the grid, or an impossible grid | exception |

### 2.2 nodes and links (`tests/test_node.cpp`)

| test | expected |
| --- | --- |
| every pair linked once | N(N-1)/2 links, no duplicates |
| layouts | cube8: 28 links, ring16: 120, ring24: 276 |
| links that cross the room | cube8: 4 of 28, ring24: 144 of 276 |

### 2.3 scenes (`tests/test_scene.cpp`)

| test | expected |
| --- | --- |
| loss on the corner-to-corner link through a person in the centre | 2.078 dB, worked out by hand |
| overlapping obstacles | the densest one counts |
| drawing a person onto voxels | the total absorber is preserved at any resolution |
| a 0.15m wall on 0.2m voxels | still there |
| save, then load | identical scene |
| broken scene files | an error that names the file |

### 2.4 forward model (`tests/test_forward_model.cpp`)

| test | expected |
| --- | --- |
| the worked example in `learning/02-forward-model.md` | 0.707, 1.414, 0.707 |
| Siddon's algorithm against walking along the ray in tiny steps | same lengths, for random rays |
| each row of W | adds up to the length of its link |
| voxel model against exact geometry | the gap closes as voxels shrink |
| noise | right spread, average of zero |
| the same seed | the same noise on every platform |

### 2.5 reconstruction (`tests/test_reconstructor.cpp`)

| test | expected |
| --- | --- |
| Tikhonov and smooth against their textbook formulas | equal to within rounding |
| least squares | matches the pseudoinverse |
| Tikhonov as lambda goes to 0 | approaches least squares |
| automatic lambda | has the lowest cross-validation score, and rises with noise |
| no signal | an empty image from every method |

### 2.6 detection (`tests/test_evaluation.cpp`)

| test | expected |
| --- | --- |
| a perfect image | people located exactly |
| two people joined by a faint bridge | still two people |
| empty or very faint images | nobody |
| pairing targets with people | the best overall pairing, not the first one found |

### 2.7 recordings (`tests/test_recording.cpp`)

| test | expected |
| --- | --- |
| readings that spell out their own channel, transmitter and receiver | each one lands in the right place |
| lost packets | the last good reading |
| broken files | an error, never a wrong answer |
| the route | the right position at, between and outside the marked spots |

### 2.8 tracker (`tests/test_tracker.cpp`)

| test | expected |
| --- | --- |
| the prediction step against a direct 2D blur | equal to within rounding |
| the probabilities | always add up to 1, including next to walls |
| one false image, 5m away | the answer moves less than 0.5m |
| evidence that keeps coming | the tracker changes its mind |

### 2.9 the real house (`tests/test_walk.cpp`)

| test | expected |
| --- | --- |
| a link that gets stronger or weaker by 6dB | counts as 6dB either way |
| cutting a recording short | the earlier answers don't change, so nothing looks into the future |
| the published example, rewritten | the same errors as the original Python |
| the table in `06-real-measurements.md` | reproduced exactly |

## 3. integration tests

`tests/test_cli.cpp` runs the program the way a user would: every built-in scene, saved pages and images, the study, bad options and missing files. it includes a person behind a concrete wall, which has to be found.

`tests/test_study.cpp` checks accuracy: with the default setup, at least 93% of 60 random people must be found, with a median error under 0.10m.

## 4. regression test

"the published results can be reproduced" re-runs the study and compares it with `docs/results.csv`. the tables in the docs are copied out of that file by `tools/update_docs.py`, and `--check` fails if one is out of date. so the numbers in the docs can't quietly stop being true.

## 5. browser tests

- the WebAssembly build has to match `tests/golden.json`, the same file that the native tests check
- solving hundreds of times mustn't leak memory
- the recorded walks have to score the same in the browser as on the desktop
- the demo has to work with a mouse and a keyboard, with every layout and method
- the real house page has to show the published numbers, play, pause, jump around, and say so if a recording doesn't load
- no page may log an error, have a missing file or overflow on a phone

## 6. results

all tests pass. the accuracy results are in [results.md](results.md).

## 7. what the first round of testing got wrong

version 1 (april 2026) had no automated tests. this document listed checks that had been done by eye, and a few conclusions drawn from them were wrong:

| claim | what was really happening |
| --- | --- |
| 0.025m localisation accuracy | the person stood in the exact centre of a symmetric layout, where an unweighted average of the room also gives the right answer. at random positions the same program had a median error of 0.61m, slightly worse than always guessing the middle |
| a person behind a wall can't be found (1.972m error), because the wall dominates | the wall was thinner than a voxel and fell between voxel centres, so it was never drawn. nothing was detected, and the empty answer was scored as if it were at (0, 0, 0). 1.972m is just the distance from there to the person |
| two people detected, 0.114m error | the error was measured from the average position of both people, so it says nothing about telling them apart |
| noise averages to zero | negative readings were clipped to zero, so it didn't |

the lesson is that a test on one convenient scene says very little. every accuracy figure now comes from hundreds of random ones, next to the score for a blind guess.

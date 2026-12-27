# Evaluation

## 1. does it meet the requirements?

### functional requirements

| id | requirement | met? | evidence |
|---|---|---|---|
| F1 | 3D voxel grid with configurable resolution | ✓ | tested from 0.0625m to 0.4m, `--voxel` on the command line |
| F2 | sensor nodes at arbitrary positions | ✓ | three layouts + custom placement |
| F3 | signal propagation simulation | ✓ | exact path loss through the scene, checked against a hand calculation |
| F4 | weight matrix via ray-voxel intersection | ✓ | Siddon's algorithm, checked against stepping along each ray |
| F5 | configurable noise | ✓ | Gaussian noise with tuneable std deviation, tested to be unbiased |
| F6 | 3D reconstruction from measurements | ✓ | four methods implemented |
| F7 | multiple reconstruction algorithms | ✓ | back-projection, least-squares, Tikhonov, smooth |
| F8 | quantitative accuracy metrics | ✓ | people found, distance error, false targets, image correlation |
| F9 | 2D slice images | ✓ | PPM export with heat map |
| F10 | interactive 3D visualisation | ✓ | HTML/Three.js viewer with orbit controls |
| F11 | JSON scene I/O | ✓ | save and load verified |
| F12 | preset test scenes | ✓ | 5 presets: empty, centre, corner, two people, wall |

### non-functional requirements

| id | requirement | met? | evidence |
|---|---|---|---|
| NF1 | builds on Linux with standard C++ | ✓ | GCC and Clang with warnings as errors, plus macOS and Windows |
| NF2 | reconstruction under 60 seconds | ✓ | under a millisecond per image, about 0.2 seconds of setup at 32,768 voxels |
| NF3 | every line documented | mostly | every file and every non-obvious step is explained. a comment on literally every line turned out to hide the useful ones |
| NF4 | modular architecture | ✓ | separate modules, each with its own test file |
| NF5 | header-only dependencies | ✓ | Eigen, nlohmann/json, downloaded by CMake |

**16 of the 17 requirements are met in full, and NF3 in spirit.**

### success criteria

| criterion | met? | evidence |
|---|---|---|
| locate a person to within 0.2m from clean measurements | ✓ | median 0.071m and 90th percentile 0.137m, at random positions |
| degrade gracefully with noise | partly | steady up to 0.5dB, then falls quickly: 85% found at 1dB, 41% at 2dB |
| tell one person from two | mostly | both found in 84% of random scenes |
| maths explained from first principles | ✓ | `math-appendix.md` and `learning/` |
| working 3D visualisation | ✓ | exported pages, and a live demo in the browser |

## 2. performance analysis

### reconstruction speed

| voxels | setup, once per room | per image | textbook formula, per image |
|---|---|---|---|
| 1,000 | 26ms | 0.02ms | 66ms |
| 4,096 | 37ms | 0.03ms | 5.0s |
| 32,768 | 181ms | 0.04ms | needs an 8.6GB matrix |

version 1 solved the textbook formula directly, so it was stuck at 1,000 voxels, and this document said that going further needed an iterative solver. it doesn't. rearranging the formula swaps the voxels x voxels matrix for a links x links one, and the answer is the same to 14 digits. the derivation is in `math-appendix.md`.

### localisation accuracy

with 24 nodes in rings and 0.5dB of noise, a person at a random spot is found 99% of the time, with a median error of 0.075m. with the original 8 corner nodes the best method finds 21%. the full tables are in [results.md](results.md).

### on real measurements

on recordings from 10 real radios in a basement, the solver with a tracker has a median error of 0.62m. the example program published with the data gets 1.01m on the same walk. the settings were chosen on a different walk. [06-real-measurements.md](06-real-measurements.md) has the details.

## 3. limitations

1. **straight-line propagation**: this is the big one. real 2.4GHz signals have Fresnel zones (ellipsoidal beam shapes) and multipath reflections, and people cast blurry shadows instead of sharp ones. the simulated numbers are a best case: in a real house the typical error is 0.62m ([06-real-measurements.md](06-real-measurements.md)).

2. **noise margin**: a person only blocks about 2dB, so 1dB of noise per reading is already a problem. a real deployment would need to average several readings.

3. **resolution comes from links**: going below 0.1m voxels barely helps, because the number of links is what limits the image. more nodes help, smaller voxels don't.

4. **people close together merge**: two people less than about 0.5m apart are reported as one.

5. **tracking is for one person**: the tracker follows a single person through the real recordings. it can't follow two, or say that nobody is there.

6. **no CSI**: the simulator uses RSS (a single signal strength value per link). ESP32s can also report channel state information, which is a value for each sub-carrier.

## 4. future work

if i were to continue this project (and i plan to for the hardware phase):

1. **Fresnel zone weighting**: replace line-based weights with ellipsoidal weights for more physically accurate modelling
2. **multipath**: simulate reflections, to measure how much they hurt
3. **tracking several people**: and noticing when there's nobody
4. **CSI support**: extend the forward model to simulate per-sub-carrier data
5. **my own hardware**: collect ESP32 measurements and run them through the pipeline that now works on the University of Utah's

two things that used to be on this list are done: tracking over time, and running real measurements through the same solver.

## 5. what version 1 got wrong, and what changed

- **testing on one easy scene.** a person in the exact centre made every method look excellent. random positions showed that the corner layout is worse than guessing the middle. this is the most important lesson in the project.
- **no automated tests.** the checks were done by eye, and wrong conclusions survived. there are now over 110 tests, and they run on every push.
- **blaming physics for a bug.** the wall scene "failed" because the wall was never drawn, not because concrete hides people. [04-testing.md](04-testing.md) has the details.
- **testing the solver on its own approximation.** measurements used to be generated with the same voxel matrix that was then inverted, which flatters the result. they now come from the exact geometry.
- **one fixed lambda.** 1.0 was a decent guess for one layout and one noise level. it's now chosen from the data by cross-validation.

## 6. reflection

this project taught me more about the gap between theory and implementation than any textbook could. the maths of RTI looks clean on paper (y = Wx, solve for x), but the reality involves:
- numerical stability (singular matrices, floating point precision)
- computational constraints (O(n^3) doesn't scale, unless n can be made smaller)
- physical limitations (where the links run decides what can be seen)
- engineering trade-offs (resolution vs speed, accuracy vs noise robustness)

the most satisfying moment was when the hand-calculated attenuation for link 0-7 (2.078 dB) matched the simulator output exactly. that calculation is now one of the automated tests.

the most frustrating moment was realising the 8000-voxel grid was too large for direct solve. it forced me to think about computational complexity in a way that textbook problems never do. it also turned out to have a better answer than a faster solver: noticing that the same solution lives in a 28x28 system.

i chose C++ specifically because i wanted to understand memory layout and performance at a lower level than Python allows. the decision to use a flat vector instead of a 3D array is the kind of engineering choice that matters in embedded systems, and it's directly relevant to EIE.

# 04-testing-and-results

the hardest part of a heavy mathematical C++ simulator isn't writing the solver. it's proving the solver actually works. you can't just look at an 8,000-element `Eigen::VectorXd` and know if the inverse problem found the simulated human.

it's also easy to fool yourself. the first version of this project claimed an accuracy of 0.025m. that number was real, and it meant almost nothing.

## how 0.025m fell apart

that test put a person in the exact centre of the room, with nodes in the corners. everything about that scene is symmetric, so any method that treats all sides equally will point at the middle. so would a program that ignored the data completely.

putting the person in 150 random places instead, with the same code:

| | median error |
| --- | --- |
| version 1, with 0.5 dB of noise | 0.61m |
| always guessing the middle of the room | 0.59m |

the fix had to start with a better test. now every method is scored on hundreds of random positions, and a blind guess is always in the table.

## the study

one person, 500 random positions, 0.5 dB of noise. "found" means within 0.25m.

| nodes | method | found | median error | false targets per scan |
| --- | --- | --- | --- | --- |
| none | guess the middle | 7% | 0.628m | – |
| 8 in the corners | tikhonov | 14% | 1.399m | 2.47 |
| 8 in the corners | smooth | 21% | 0.868m | 1.62 |
| 24 in three rings | tikhonov | 95% | 0.121m | 2.80 |
| 24 in three rings | smooth | 99% | 0.075m | 0.06 |

two things stand out.

**the nodes matter more than the maths.** no method rescues the corner layout, because 24 of its 28 links run along the walls, floor and ceiling. the information was never measured.

**"found" can hide a bad method.** Tikhonov with 24 nodes finds 95% of people, which sounds great until you see that it also reports nearly three who don't exist.

## noise

24 nodes, smooth method.

| noise σ (dB) | found | median error |
| --- | --- | --- |
| 0 | 99% | 0.071m |
| 0.5 | 99% | 0.075m |
| 1.0 | 85% | 0.095m |
| 1.5 | 61% | 0.165m |
| 2.0 | 41% | usually nothing detected |

a person only blocks about 2 dB, so at 1 dB the noise is half the size of the signal. **0.5 dB is comfortable and 1 dB is the edge.** on real hardware, the answer would be to average several readings before solving. in an empty room at 0.5 dB, there's one false alarm in about a hundred scans.

## more than one person

| people | everyone found |
| --- | --- |
| 1 | 99% |
| 2 | 84% |
| 3 | 64% |

version 1 measured this with the average position of everybody, which says nothing about telling people apart. now each target is matched with one person, and everyone has to be found for the scene to count.

## the wall that wasn't there

version 1 also reported that a person behind a concrete wall couldn't be found, with an error of 1.972m and a peak value of exactly zero. the write-up blamed the physics: the wall was dominating the signal.

a peak of exactly zero should have been the clue. the wall was 0.15m thick, on 0.2m voxels, and it fell between two voxel centres. so it was never drawn. nothing was detected, and "nothing" was scored as if it were a position at (0, 0, 0). 1.972m is just the distance from that corner to the person.

two things changed:

- a voxel that's 40% covered by an object now gets 40% of its attenuation, so nothing can fall through the gaps
- walls count as part of the calibrated room. RTI measures *change*, and the wall was there before the person was

the person is now found, 7cm from where they really are. a real wall would still make things harder, by weakening the signal and adding reflections. neither is modelled here.

## then, a real house

all of the above is simulated. so i also ran the solver on recordings that the University of Utah made with 10 real radios in a basement, while someone walked a known route.

| method | median error |
| --- | --- |
| guess the middle of the house | 2.51m |
| the example program published with the data | 1.01m |
| my solver, one image at a time | 0.83m |
| my solver, with a tracker | 0.62m |

the settings were chosen on one walk and these numbers are from another, so i wasn't marking my own homework.

the tracker is a Bayes filter. reflections make false bright patches, but a patch on the other side of the house half a second later can't be the same person. it still trails about 2 seconds behind, and it can't tell when nobody is home.

## keeping it true

- over 110 automated tests, run on Linux, macOS and Windows for every change
- the solver is compared with the textbook formula, and Siddon's algorithm with walking along the ray in small steps
- one test re-runs the whole study, and fails if the published table no longer matches
- the tables in the docs are generated from the study's output
- the live demo's WebAssembly has to give the same answers as the native program

## the bottleneck: multipath fading

the simulator works for the linear, line-of-sight, isotropic-noise model. in physical reality, 2.4GHz signals bounce off the floor, ceiling, walls and metal objects. the receiving ESP32 actually measures the constructive-and-destructive interference of dozens of reflected rays, not just the direct path.

if a person stands just outside the direct line of sight between two nodes, their body can block a *bounced* ray that was carrying significant power to the receiver. the measurement drops, but the forward model believes the link was unaffected because the direct ray is clear. the solver then hallucinates attenuation in the wrong voxels.

the current linear matrix $\mathbf{Wx} = \mathbf{y}$ cannot model this. the real fixes, in order of increasing effort:

1. **channel hopping.** measure RSSI across all 13 Wi-Fi channels rapidly and average, smoothing the severe multipath nulls into something more gaussian. the real recordings do this with 8 channels, and i average the strongest half of the readings.
2. **Fresnel zone weighting.** replace Siddon's 1D ray tracing with an ellipsoidal influence region, making $W_{ij}$ a function of how close voxel $j$ is to the major axis of link $i$, not just whether the line hits it.
3. **UWB radios.** switch the physical nodes from ESP32 Wi-Fi to Ultra-Wideband transceivers. UWB's nanosecond pulses let the receiver pick out the first-arriving direct ray, which makes the linear forward model much closer to the truth.

so the simulated numbers above are a best case, and 0.62m is what's left in a real house. they show that the maths works when the physics is simple, and that's the part that had to be right before adding hardware. if that makes sense.

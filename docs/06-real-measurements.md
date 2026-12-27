# Real measurements

everything else in this project makes its own data. this page is about data from real radios in a real house, and whether the same solver survives it.

[watch it](https://0xnath-rti.vercel.app/real.html), or run it:

```bash
./build/rti-simulator walk
```

## the recordings

Neal Patwari, from the University of Utah, put 10 radios around an 8m x 8m area of a house basement and walked a route between spots marked on the floor, one every 8 seconds. each radio measured the signal from every other radio, on 8 channels, about 1.6 times a second. that's 720 readings per scan. there are two walks, along different routes, and because the timing is known the true position is known at every moment.

the files are in [`viewer/data/basement`](../viewer/data/basement/README.md), unchanged, under their own licence.

## a fair test

it's easy to keep adjusting settings until the numbers look good. so every setting was chosen using **walk 1 only**, then fixed, and **walk 2** was scored afterwards.

| method | what it is |
| --- | --- |
| guess the middle | ignores the radios. the score to beat |
| published example | the program that Patwari published with the data, rewritten in C++. a test checks it against the numbers from running the original Python |
| this solver, one image at a time | the brightest square in each image |
| this solver, with the tracker | the same images, plus a memory of where the person was |

## results

walk 2, 508 scans while the person was walking:

<!-- results:walks -->
| method | median error | 90th percentile | within 1m | median on walk 1, used for tuning |
| --- | --- | --- | --- | --- |
| guess the middle of the house | 2.51m | 3.81m | 13% | 2.51m |
| the example program published with the data | 1.01m | 2.74m | 49% | 1.07m |
| this solver, one image at a time | 0.83m | 2.44m | 57% | 0.78m |
| this solver, with the tracker | 0.62m | 1.64m | 74% | 0.63m |
<!-- /results:walks -->

the two walks agree closely, so the settings weren't just fitted to walk 1.

![the basement, two minutes into walk 2](real-house.png)

this moment, two minutes into walk 2, shows why the tracker matters. the image has two bright patches and the brighter one is a reflection, 2.1m from the person. the tracker is 0.28m away, because the person was on the other side a moment ago and nobody walks that fast.

## what had to change for real radios

the solver is the same code: Siddon's algorithm for **W**, and the smooth method. four things around it are different.

1. **the size of a change, not only a drop.** in the simulator a person always weakens a link. in a real house the signal arrives by several routes that can cancel out, and someone who blocks one of them can make the signal *stronger*. so each link is scored by how far it is from its empty-house average, in either direction.
2. **the strongest half of the readings.** each link is measured 16 times per scan: 8 channels, in both directions. weak readings are mostly reflections and jump around by themselves, so the 8 strongest are averaged.
3. **a blurrier prior.** voxels are expected to be alike over 1m instead of 0.3m. real links are affected by people standing near them, not only on them.
4. **a fixed lambda.** cross-validation assumes that the noise on each link is independent. reflections move many links at once, so on walk 1 it trusted the readings too much and the single images got worse (1.04m instead of 0.79m, in the prototype). lambda is set to the average strength of a link instead, which gives the readings and the prior an equal say.

## the tracker

it's a Bayes filter. it keeps a probability for every 0.25m square of the floor, and for each scan:

1. **predict**: blur the probabilities by as far as someone could have walked, at 1m/s
2. **update**: multiply them by how strongly the new image points at each square

the answer is the average position. the maths is in [math-appendix.md](math-appendix.md).

a Kalman filter is the usual choice, but it only ever believes in one place. here there are often two bright patches, and it matters that the second possibility can stay alive until there's enough evidence to choose.

i also tried skipping the image, and scoring each square directly from the link readings. on walk 1 that gave the same accuracy (0.64m), so the simpler design stayed.

## what it still can't do

- **it trails behind.** the answers match where the person was about 2 seconds earlier (0.47m on walk 2) better than where they are now. some of that is the tracker being careful, and some may be the timing of the walk itself.
- **it can't tell when the house is empty.** it always gives a position. on walk 2, about half of the images with someone in them are fainter than the brightest one from the empty house, so a simple threshold doesn't work.
- **one person.** the tracker assumes there's exactly one.
- **one house.** two walks in the same basement. another building would need its own check.
- **it needs an empty house first**, for about 30 seconds.
- **it's flat.** the radios are all at the same height, so there's no 3D information in this data.

0.62m is eight times the simulator's 0.075m. the room is 16 times larger with 45 links instead of 276, and the simulator has no reflections. both numbers are honest, but only one of them is about the real world.

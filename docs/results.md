# Results

every number here is written by the program itself. to reproduce them:

```bash
./build/rti-simulator study --csv docs/results.csv --map docs/error-map.csv
python3 tools/update_docs.py
```

the random numbers are seeded and don't depend on the platform. a test re-runs the study and fails if the published table drifts.

## how it's measured

- a person is a box 0.4m x 0.3m x 1.7m that absorbs 4 dB/m, standing at a random spot in a 2m x 2m x 2m room, with their middle at least 0.25m from the walls
- measurements come from the exact geometry of the scene, not from voxels, so the solver isn't tested on data made with its own approximation
- every scene is seeded. the methods being compared see the same people and the same noise
- **found**: a detected target within 0.25m of the person
- **median error** and **90th percentile**: distance to the closest detected target. "not detected" means that nothing was detected at all in that many cases
- **false targets**: targets that aren't anyone, per scan
- 500 scenes per row. for scale, a true 90% would usually measure between 87% and 93%

unless it says otherwise: 24 nodes in three rings, the smooth method, 0.5dB of noise per link, 0.1m voxels, automatic lambda.

## layout and method

<!-- results:layout -->
| sensors | method | found | median error | 90th percentile | false targets |
| --- | --- | --- | --- | --- | --- |
| none | guess the middle | 7% | 0.628m | 0.818m | – |
| 8 in the corners | back-projection | 21% | 1.360m | 1.935m | 2.93 |
| 8 in the corners | least-squares | 13% | 1.400m | 1.942m | 2.42 |
| 8 in the corners | tikhonov | 14% | 1.399m | 1.936m | 2.47 |
| 8 in the corners | smooth | 21% | 0.868m | 1.639m | 1.62 |
| 16 in two rings | back-projection | 89% | 0.196m | 1.061m | 3.82 |
| 16 in two rings | least-squares | 85% | 0.431m | 1.552m | 2.92 |
| 16 in two rings | tikhonov | 91% | 0.166m | 1.188m | 3.44 |
| 16 in two rings | smooth | 98% | 0.084m | 0.170m | 0.17 |
| 24 in three rings | back-projection | 89% | 0.167m | 0.856m | 3.58 |
| 24 in three rings | least-squares | 95% | 0.138m | 1.304m | 3.35 |
| 24 in three rings | tikhonov | 95% | 0.121m | 0.351m | 2.80 |
| 24 in three rings | smooth | 99% | 0.075m | 0.144m | 0.06 |
<!-- /results:layout -->

"found" is generous to methods with a lot of false targets, because one of several guesses is more likely to land near the person. read the two columns together.

- **8 corner nodes have a bigger typical error than guessing.** 24 of the 28 links lie in the walls, floor and ceiling. the 4 that cross the room all pass through its centre, so a person anywhere else blocks few links or none. for 29% of positions, no link is blocked at all.
- **the smooth method removes nearly all the false targets.** the other methods only fill in voxels that a link touches, which leaves streaks along the links. each streak can look like a person.

![location error across the floor for both layouts](error-map.svg)

## noise

<!-- results:noise -->
| noise | found | median error | 90th percentile | false targets |
| --- | --- | --- | --- | --- |
| 0dB | 99% | 0.071m | 0.137m | 0.03 |
| 0.25dB | 99% | 0.072m | 0.136m | 0.04 |
| 0.5dB | 99% | 0.075m | 0.144m | 0.06 |
| 1dB | 85% | 0.095m | not detected | 0.19 |
| 1.5dB | 61% | 0.165m | not detected | 0.31 |
| 2dB | 41% | not detected | not detected | 0.37 |
| 3dB | 24% | not detected | not detected | 0.46 |
<!-- /results:noise -->

accuracy barely changes up to 0.5dB and then falls quickly. a person only blocks about 2dB on the links that cross them, so 1dB of noise is already half the signal. averaging helps: the mean of four readings has half the noise of one, as long as the errors are independent.

## empty rooms

<!-- results:empty -->
| noise | false targets per scan |
| --- | --- |
| 0.5dB | 0.01 |
| 1dB | 0.07 |
| 2dB | 0.20 |
<!-- /results:empty -->

## several people

here "found" means that everyone in the room was found.

<!-- results:people -->
| people | all found | median error | 90th percentile | false targets |
| --- | --- | --- | --- | --- |
| 1 | 99% | 0.075m | 0.144m | 0.06 |
| 2 | 84% | 0.097m | 0.633m | 0.14 |
| 3 | 64% | 0.130m | not detected | 0.22 |
<!-- /results:people -->

people are placed at least 0.8m apart. they merge when they stand close together, because the detector doesn't report two targets within 0.5m of each other.

## voxel size

<!-- results:resolution -->
| voxel size | voxels | found | median error | 90th percentile |
| --- | --- | --- | --- | --- |
| 0.4m | 125 | 75% | 0.182m | 0.334m |
| 0.2m | 1,000 | 97% | 0.086m | 0.174m |
| 0.1m | 8,000 | 99% | 0.075m | 0.144m |
| 0.0625m | 32,768 | 99% | 0.067m | 0.134m |
<!-- /results:resolution -->

smaller voxels help until about 0.1m. after that, what limits the image is the number of links rather than the grid.

## speed

`rti-simulator bench`, on an i7-14700KF with 24 nodes. setup happens once per room. the textbook column solves the voxels x voxels version of the same formula.

| voxels | setup | per image | textbook, per image |
| --- | --- | --- | --- |
| 1,000 | 26ms | 0.02ms | 66ms |
| 4,096 | 37ms | 0.03ms | 5.0s |
| 8,000 | 44ms | 0.02ms | needs a 0.5GB matrix |
| 32,768 | 181ms | 0.04ms | needs an 8.6GB matrix |

the two agree to within 1 part in 10^14. times vary between machines and runs, so they aren't tested.

## what this doesn't show

these are all simulated. [06-real-measurements.md](06-real-measurements.md) has the results on real radios.

- **radio isn't a straight line.** at 2.4GHz the wavelength is 12cm, so signals bend around people and reflect off everything. none of that is modelled, and it's the main reason real systems do worse.
- **the noise is too well behaved.** it's gaussian and independent between links. real interference comes in bursts and hits many links at once.
- **people aren't boxes.** 4 dB/m is an effective value that makes a straight-line model behave sensibly, not a measured property of the body.
- **calibration is perfect.** the empty room is assumed to be known exactly and to never change.

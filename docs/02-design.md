# Design

## 1. system architecture

the simulator is built as a pipeline of modules, each handling one stage of the RTI process. data flows forward through the pipeline, and each module can be tested independently.

the two sides only meet at the measurements. the solver never sees the scene, and the measurements never touch a voxel.

```
        Scene              NodeNetwork        VoxelGrid
  (what's in the room)   (where nodes are)   (room shape)
          |                 |        |            |
          v                 v        v            v
  +-------------------------+   +-------------------+
  | simulate_measurements   |   |   ForwardModel    |
  | (exact geometry, noise) |   | (Siddon's trace)  |
  +-------------------------+   +-------------------+
          |                              |
          | measurements (y)             | weight matrix (W)
          v                              v
  +-------------------------------------------------+
  |                  Reconstructor                  |
  | (back-projection, least squares, Tikhonov,      |
  |  smooth)                                        |
  +-------------------------------------------------+
          |
          | image (x)
          v
  +-------------------+     +-------------------+
  |    Evaluation     |     |    Visualiser     |
  | (find and score)  |     | (ASCII/PPM/HTML)  |
  +-------------------+     +-------------------+
```

## 2. data flow

1. **input**: room dimensions, voxel size, node positions, obstacle definitions
2. **voxel grid**: 3D space discretised into N voxels, stored as flat vector x
3. **weight matrix**: W computed via Siddon's algorithm (sparse, links x voxels)
4. **measurements**: the exact loss along each link through the scene, plus noise (one value per link)
5. **reconstruction**: x_hat recovered from y using regularised inversion
6. **detection**: people found as peaks on a floor map, and compared with the truth
7. **output**: ASCII slices, PPM images, interactive 3D HTML viewer

## 3. class design

### VoxelGrid
- stores 3D attenuation data as `std::vector<double>` (flat, cache-friendly)
- provides (i,j,k) <-> flat index conversion
- maps directly to column vector x in the reconstruction equation

### Node / Link / NodeNetwork
- Node: sensor position (x, y, z) with ID
- Link: connection between two nodes
- NodeNetwork: manages nodes and auto-generates N*(N-1)/2 unique links
- preset layouts: cube8 (8 corners), ring16 and ring24 (rings of 8 around the walls), custom perimeter

### Scene / Obstacle
- Obstacle: bounding box with attenuation coefficient, either static or moving
- static obstacles (walls, furniture) are there when the network is calibrated, so they cancel out
- Scene: collection of obstacles, with the exact path loss through them
- draws itself onto a VoxelGrid for display and scoring. a voxel that's 40% covered gets 40% of the value
- convenience methods for common objects (person, wall)
- JSON serialisation for reproducible testing

### ForwardModel
- computes weight matrix W using Siddon's ray-voxel intersection algorithm
- W stored as a row-major Eigen::SparseMatrix (over 99% of entries are zero)
- `simulate_measurements` is separate, and uses the scene's exact geometry. generating data with the same W that is then inverted is known as the inverse crime, and makes results look too good

### Reconstructor
- four methods implemented:
  - back-projection: x = W^T * y (fast, blurry)
  - least-squares: the smallest image that fits the data exactly (chases noise)
  - Tikhonov: x = (W^T W + lambda*I)^{-1} W^T y
  - smooth: the same, with a prior that nearby voxels are alike (best)
- lambda chosen automatically with generalised cross-validation

### Evaluation
- floor map: each vertical column added up, giving a top-down view
- people are peaks in the floor map, at least 0.5m apart
- targets are matched one to one with the real people

### Recording / Route
- reads measurements from real radios, and works out where the person really was
- fills in lost packets, and refuses files that don't match their description

### Tracker
- a Bayes filter: a probability for each square of the floor, updated with every image
- knows nothing about radio. it only sees floor maps and how much time has passed

### walk
- the pipeline for a recording: Recording -> link changes -> Reconstructor -> Tracker
- uses the same ForwardModel and Reconstructor as the simulator. only the measurements are different

### Visualiser
- ASCII terminal output (density characters)
- PPM image export (heat map colour mapping)
- HTML/Three.js interactive 3D viewer

## 4. algorithm selection and justification

### why Siddon's algorithm for ray tracing?
Siddon's method (1985) efficiently computes ray-voxel intersections, visiting only O(nx + ny + nz) voxels per ray. alternatives like brute-force checking every voxel would be O(nx * ny * nz). for a 20x20x20 grid, that's 60 vs 8000 operations per link. with 28 links, the difference is 1,680 vs 224,000 operations.

the algorithm works by finding where the ray crosses each grid plane, sorting these crossing points, and stepping through them. each interval between crossings corresponds to the ray being inside one voxel.

### why Tikhonov regularisation?
the core problem y = Wx is underdetermined: 276 equations, 8,000 unknowns. the matrix W^T W is rank-deficient (rank <= 276), so direct inversion fails. Tikhonov adds lambda*I to W^T W, making it positive definite and invertible.

the trade-off controlled by lambda:
- small lambda: trusts measurements, but amplifies noise
- large lambda: faint solution that ignores the measurements
- optimal lambda: balances data fit and solution stability

i chose Tikhonov over other regularisation methods (LASSO, total variation) because:
1. it has a closed-form solution (no iterative optimisation needed)
2. the maths is transparent and explainable
3. it's the standard method in the RTI literature (Wilson & Patwari 2010)

### why a smooth prior as well?
Tikhonov only says "keep every voxel small". it has no idea that voxels have neighbours, so attenuation ends up in streaks along the links. adding a covariance matrix C, where C_ab = exp(-distance(a, b) / 0.3m), says that nearby voxels should be similar. 0.3m is roughly the size of a person. with 24 nodes this takes false targets from 2.80 to 0.06 per scan.

### why the links x links form?
(W^T W + lambda I)^{-1} W^T is exactly equal to W^T (W W^T + lambda I)^{-1}. the first is a voxels x voxels system and the second is links x links. at 32,768 voxels that's an 8.6GB matrix against a 0.6MB one. the links x links matrix is diagonalised once, after which trying another lambda costs almost nothing.

### why 24 nodes in rings?
corner nodes put 24 of 28 links in the walls, floor and ceiling. rings around the walls put 144 of 276 links through the room. see [results.md](results.md) for the comparison.

### why C++ over Python?
1. **performance**: matrix operations on 1000+ voxels benefit from compiled code
2. **memory control**: understanding how data is laid out in memory (flat vector vs 3D array) is essential for EIE
3. **portability**: the same code runs on a desktop and, through WebAssembly, in a browser. ESP32 firmware is written in C and C++ too
4. **demonstrates competence**: choosing the harder language shows technical confidence

### why flat vector storage?
a vector of vectors of vectors scatters data across memory. a flat `std::vector<double>` stores everything contiguously, which means:
- better CPU cache performance (sequential access pattern)
- direct mapping to Eigen vectors for matrix operations
- simpler serialisation for file I/O

## 5. mathematical derivations

### forward model
each link measurement is the line integral of attenuation along the link path:

```
y_i = integral of x(r) dr along link i
```

discretised into voxels:

```
y_i = sum_j (w_ij * x_j)
```

where w_ij is the length of link i that passes through voxel j.

in matrix form: **y = Wx**

### Tikhonov reconstruction
minimise: ||Wx - y||^2 + lambda * ||x||^2

taking the derivative and setting to zero:

```
d/dx [||Wx - y||^2 + lambda * ||x||^2] = 0
2 W^T (Wx - y) + 2 lambda x = 0
(W^T W + lambda I) x = W^T y
x = (W^T W + lambda I)^{-1} W^T y
```

the links x links form follows in `math-appendix.md`.

### weight matrix sparsity
with N nodes, there are N*(N-1)/2 links. a link can't pass through more than about nx + ny + nz voxels, however many there are in total. for 276 links and a 20x20x20 grid, the weight matrix is 276 x 8,000 with 5,736 non-zero entries out of 2.2 million (0.26%). stored densely it would take 17.7MB, and as a sparse matrix it takes about 70KB.

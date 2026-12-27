# glossary: symbols, terms and architecture overview

when you come back to this project in six months (or in an interview, under pressure), you will forget what half the variables stand for. this page is the single reference for every mathematical symbol, term of art, and class name used anywhere in the project.

---

## mathematical symbols

| symbol | name | meaning |
| --- | --- | --- |
| $\mathbf{x}$ | attenuation vector | 1D flat vector of length $N$ holding the attenuation value of every voxel. this is what we want to reconstruct. |
| $\hat{\mathbf{x}}$ | reconstructed $\mathbf{x}$ | the solver's estimate of $\mathbf{x}$. with a "hat" = computed, not true. |
| $\mathbf{y}$ | measurement vector | 1D vector of length $M$. one entry per radio link. $y_i$ is the signal loss on link $i$ in dB. |
| $\Delta y$ | signal change | same as $\mathbf{y}$ in this project — we always work in differential measurements, baseline subtracted. |
| $\mathbf{W}$ | weight matrix | $M \times N$ matrix. $W_{ij}$ = distance link $i$ travels through voxel $j$, in metres. |
| $\mathbf{W}^T$ | transpose | $N \times M$ matrix. used in normal equations and back-projection. |
| $\mathbf{W}^T\mathbf{W}$ | normal matrix | $N \times N$ (voxels × voxels), symmetric positive-semi-definite. appears in the textbook formulas. never built here, because it's huge. |
| $\mathbf{W}\mathbf{W}^T$ | link matrix | $M \times M$ (links × links). gives the same answers as $\mathbf{W}^T\mathbf{W}$ and is far smaller. |
| $\mathbf{C}$ | covariance matrix | how alike two voxels are expected to be: $e^{-\text{distance} / 0.3\text{m}}$. used by the smooth method. |
| $\mathbf{U}, \mathbf{S}$ | eigenvectors, eigenvalues | $\mathbf{W}\mathbf{W}^T = \mathbf{U}\mathbf{S}\mathbf{U}^T$. worked out once per room. |
| $\mathbf{I}$ | identity matrix | ones on the diagonal, zeros everywhere else. |
| $\lambda$ | regularisation strength | scalar. tuning knob for Tikhonov and smooth. higher $\lambda$ = fainter image, lower $\lambda$ = closer to raw least squares. chosen automatically. |
| $\kappa$ | condition number | scalar. measures how much a small change in $\mathbf{y}$ gets amplified in $\mathbf{x}$. we want it low. |
| $n_i$ | noise on link $i$ | scalar. Gaussian with $\mu = 0$ and $\sigma = $ hardware stddev in dB. |
| $\alpha$ | parametric line variable | scalar in $[0, 1]$. used by Siddon's algorithm — $\alpha = 0$ is the start of the link, $\alpha = 1$ is the end. |
| $N$ | number of voxels | total voxel count = $N_x \times N_y \times N_z$. $20^3 = 8000$ by default. |
| $N_x, N_y, N_z$ | per-axis voxel counts | number of voxels along each axis. |
| $M$ | number of link measurements | for $n$ nodes, $M = \binom{n}{2} = n(n-1)/2$. 28 for 8 nodes, 276 for the default 24. |
| $L_i$ | link path | the straight line from node $a$ to node $b$ that defines link $i$. |
| $a(r)$ | continuous attenuation field | the idealised, infinite-precision attenuation at point $r$ in space. we discretise it into $\mathbf{x}$. |
| $\|\mathbf{v}\|_2$ | L2 norm | euclidean length of vector $\mathbf{v}$. $\sqrt{\sum v_i^2}$. |
| $\|\mathbf{v}\|_2^2$ | squared L2 norm | $\sum v_i^2$. used in least squares because the square root is monotonic and squaring removes it. |
| $\nabla_{\mathbf{x}}$ | gradient with respect to $\mathbf{x}$ | vector of partial derivatives. setting it to $\mathbf{0}$ finds a minimum. |
| $i$ | voxel linear index | $i = x + yN_x + zN_xN_y$. integer in $[0, N)$. |

---

## physics terms

| term | meaning |
| --- | --- |
| RSS / RSSI | Received Signal Strength (Indicator). the power of a received radio signal in dBm. what the ESP32 reports. |
| dB / dBm | dB is a ratio on a logarithmic scale, used for losses. dBm is a power, in dB relative to 1 milliwatt. $-30$ dBm means strong, $-90$ dBm means barely-there. |
| Line of Sight (LOS) | a straight unbroken path between two nodes. the forward model assumes all signals travel along LOS only. |
| Path Loss | total power lost along a link, measured in dB. the sum of free-space loss + attenuation from obstacles. |
| Free-Space Path Loss | power loss due purely to distance, following the inverse square law. cancels out in differential measurements. |
| Calibration | measuring the empty room first, so that walls and furniture cancel out. |
| Attenuation | power loss caused by physical matter in the path (bodies, walls, furniture). this is what we care about. |
| Multipath Fading | the chaos caused by a signal bouncing off walls, floors and ceilings and arriving at the receiver in multiple copies that interfere with each other. the biggest real-world enemy of this simulator. |
| Fresnel Zone | the ellipsoidal region of space around a link that actually contributes to signal propagation. strict LOS is a 1D approximation of this. |
| Shadow Fading | signal loss from an obstacle blocking the direct path. the linear model we use assumes all loss is shadow fading. |

---

## mathematical concepts

| concept | meaning |
| --- | --- |
| Ill-Posed Problem | a system where the solution either doesn't exist, isn't unique, or changes wildly with tiny changes in input. our inverse problem is all three. |
| Underdetermined System | more unknowns than equations. $276$ measurements, $8000$ voxels. infinitely many valid solutions. |
| Normal Equations | $\mathbf{W}^T\mathbf{W}\mathbf{x} = \mathbf{W}^T\mathbf{y}$. every $\mathbf{x}$ that solves them has the smallest possible squared error. |
| Least Squares | the method of finding $\mathbf{x}$ that minimises $\|\mathbf{Wx} - \mathbf{y}\|_2^2$. |
| Pseudoinverse | the generalisation of matrix inverse to non-square matrices. with fewer equations than unknowns, like here, $\mathbf{W}^+ = \mathbf{W}^T(\mathbf{W}\mathbf{W}^T)^{-1}$, which gives the smallest exact solution. (the other version, $(\mathbf{W}^T\mathbf{W})^{-1}\mathbf{W}^T$, is for more equations than unknowns.) |
| Regularisation | adding a penalty term to an optimisation to force physically reasonable solutions. |
| Tikhonov Regularisation | aka Ridge Regression. adds $\lambda\|\mathbf{x}\|_2^2$ as the penalty. |
| L1 vs L2 Norm | L1 = sum of absolute values (promotes sparsity). L2 = square root of the sum of squares (keeps every value small). we use L2. |
| Prior | what's assumed about the answer before seeing any data. Tikhonov: voxels are near zero. smooth: that, and nearby voxels are alike. |
| Generalised Cross-Validation | choosing $\lambda$ by how well an image made without one measurement predicts it. |
| Inverse Crime | testing a solver on data made with its own model, which hides the model's errors. |
| Ridge Regression | the statistics name for Tikhonov regularisation. same equation. |
| LASSO | regression with L1 penalty. promotes sparse solutions. not used here because L1 is not differentiable at zero. |
| Conjugate Gradient | iterative solver for $\mathbf{A}\mathbf{x} = \mathbf{b}$. scales to millions of unknowns. not needed here, because the matrix is only links × links. |
| Cholesky Decomposition | factorise $\mathbf{A} = \mathbf{L}\mathbf{L}^T$. the usual fast way to solve symmetric positive-definite systems. has to be redone for every $\lambda$. |
| Eigendecomposition | factorise $\mathbf{A} = \mathbf{U}\mathbf{S}\mathbf{U}^T$. slower than Cholesky, but one is enough for every $\lambda$. this is what `Reconstructor` uses. |

---

## algorithms

| algorithm | what it does | where it's used |
| --- | --- | --- |
| Siddon's Algorithm | finds the exact sequence of voxels a line crosses and the chord length inside each one, using parametric line equations. at most about $N_x + N_y + N_z$ steps. | building the rows of $\mathbf{W}$ in `ForwardModel` |
| Ray Marching | steps along a line in fixed increments (e.g. 1mm) to find intersections. | only in a test, to check Siddon's algorithm |
| Back-Projection | computes $\hat{\mathbf{x}} = \mathbf{W}^T\mathbf{y}$. the quick-and-dirty reconstruction. | `Reconstructor::back_projection()` |
| Tikhonov Solve | computes $\hat{\mathbf{x}} = \mathbf{W}^T(\mathbf{W}\mathbf{W}^T + \lambda\mathbf{I})^{-1}\mathbf{y}$. | `Reconstructor::tikhonov()` |
| Smooth Solve | the same with $\mathbf{C}$: $\hat{\mathbf{x}} = \mathbf{C}\mathbf{W}^T(\mathbf{W}\mathbf{C}\mathbf{W}^T + \lambda\mathbf{I})^{-1}\mathbf{y}$. | `Reconstructor::smooth()` |
| Peak Finding | takes the highest point of the floor map, rules out everything within 0.5m, and repeats. | `find_targets()` |
| Bayes Filter | keeps a probability for every square of the floor. blurs it as time passes, then multiplies by what the new image says. | `Tracker` |
| Matching | pairs targets with real people so that the total distance is smallest. | `match_targets()` |

---

## software components

| class | file | role |
| --- | --- | --- |
| `VoxelGrid` | `voxel_grid.h/.cpp` | holds the discretised room as a flat 1D vector. `get(i, j, k)` and `to_flat_index(i, j, k)` check their bounds. |
| `Node` | `node.h/.cpp` | one ESP32 transceiver: an ID and a position. |
| `NodeNetwork` | `node.h/.cpp` | holds the list of nodes and every link between them. `create_named()` makes the `cube8`, `ring16` and `ring24` layouts. |
| `Scene` | `scene.h/.cpp` | what's really in the room. has presets like `create_two_people()`, exact `path_loss()`, and JSON loading. |
| `ForwardModel` | `forward_model.h/.cpp` | builds $\mathbf{W}$ using Siddon's algorithm. |
| `simulate_measurements` | `forward_model.h/.cpp` | produces $\mathbf{y}$ from the scene's exact geometry, plus noise. |
| `Reconstructor` | `reconstructor.h/.cpp` | the four reconstruction methods and automatic $\lambda$. |
| `find_targets`, `match_targets` | `evaluation.h/.cpp` | turns an image into positions, and scores them. |
| `run_study` | `study.h/.cpp` | accuracy over hundreds of random scenes. |
| `Recording`, `Route` | `recording.h/.cpp` | measurements from real radios, and where the person really was. |
| `Tracker` | `tracker.h/.cpp` | follows one person from image to image. |
| `follow` | `walk.h/.cpp` | the real house: raw readings in, positions out. |
| `Visualiser` | `visualiser.h/.cpp` | writes ASCII slices, PPM images, and self-contained Three.js HTML. |

---

## library / tooling

| name | purpose |
| --- | --- |
| Eigen | header-only C++ linear algebra library. provides `VectorXd`, `MatrixXd`, `SparseMatrix`, `SelfAdjointEigenSolver`, `.transpose()`, etc. |
| nlohmann/json | header-only JSON parser. used to load scene definitions from `scenes/*.json`. |
| CMake | cross-platform build system. also downloads the libraries. |
| Catch2 | C++ test framework. |
| Emscripten | compiles C++ to WebAssembly, for the live demo. |
| C++17 | language standard. needed for structured bindings, `<filesystem>`, etc. |
| Three.js | JavaScript 3D library. loaded from a CDN by the 3D pages. |
| OrbitControls | Three.js extension for mouse-driven camera rotation/zoom. |

---

## architecture diagram

here is the whole data pipeline at a glance.

```
        what's really there                  what the solver knows

      ┌──────────────────────┐          ┌──────────────────────────┐
      │ Scene                │          │ NodeNetwork + VoxelGrid  │
      │ people, walls        │          │ 24 nodes, 8000 voxels    │
      └──────────┬───────────┘          └────────────┬─────────────┘
                 │                                   │
                 ▼                                   ▼
      ┌──────────────────────┐          ┌──────────────────────────┐
      │ simulate_measurements│          │ ForwardModel (once)      │
      │ exact geometry+noise │          │ W, 276 × 8000, sparse    │
      └──────────┬───────────┘          └────────────┬─────────────┘
                 │                                   │
                 │ y (276 × 1)                       ▼
                 │                      ┌──────────────────────────┐
                 │                      │ Reconstructor            │
                 └─────────────────────▶│ setup once, then per y:  │
                                        │  • back-projection       │
                                        │  • least squares         │
                                        │  • tikhonov              │
                                        │  • smooth                │
                                        └────────────┬─────────────┘
                                                     │ x̂ (8000 × 1)
                               ┌─────────────────────┴──────┐
                               ▼                            ▼
                    ┌────────────────────┐       ┌────────────────────┐
                    │ find_targets       │       │ Visualiser         │
                    │ match_targets      │       │ ASCII / PPM / HTML │
                    └────────────────────┘       └────────────────────┘
```

the critical dependency rule: **the two columns only meet at $\mathbf{y}$.** the reconstructor is a strict black box that sees $\mathbf{y}$ and $\mathbf{W}$, never the real scene. the truth only comes back at the very end, for scoring.

---

## interview cheat sheet

if you only remember five equations walking into a viva:

1. **forward model:** $\mathbf{y} = \mathbf{Wx} + \mathbf{n}$
2. **normal equations:** $\mathbf{W}^T\mathbf{Wx} = \mathbf{W}^T\mathbf{y}$
3. **tikhonov solution:** $\hat{\mathbf{x}} = (\mathbf{W}^T\mathbf{W} + \lambda\mathbf{I})^{-1}\mathbf{W}^T\mathbf{y}$
4. **the same thing, small:** $\hat{\mathbf{x}} = \mathbf{W}^T(\mathbf{W}\mathbf{W}^T + \lambda\mathbf{I})^{-1}\mathbf{y}$
5. **voxel index mapping:** $i = x + yN_x + zN_xN_y$

and one sentence: "i discretise the room into voxels, build $\mathbf{W}$ with Siddon's algorithm, simulate noisy measurements from the exact geometry, then recover the voxel attenuation with a regularised inverse that assumes nearby voxels are alike, because infinitely many rooms fit the data."

everything else is a variation on those. if that makes sense.

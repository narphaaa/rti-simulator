# syllabus: radio tomographic imaging (rti) mastery

this is the master syllabus for understanding the radio tomographic imaging (rti) simulator. it is structured like a university module specification, designed specifically to bridge core mathematics and physics knowledge into applied c++ software engineering.

to defend this architecture, you cannot just know the code. you must understand the mathematical limits of the physical model.

work through these modules in order.

---

## module 1: mathematical foundations
**objective:** build the mental scaffolding required to understand n-dimensional linear algebra and multivariate calculus before writing any code.

*   **topics covered:**
    *   3d vector spaces and scalar/dot products ($\mathbf{a} \cdot \mathbf{b}$).
    *   matrix multiplication constraints (why an $m \times p$ matrix can only multiply a $p \times n$ matrix).
    *   the $l_2$-norm (euclidean distance/magnitude) and squared residuals.
    *   partial derivatives and gradients (finding the minimum of a scalar field).
*   **reading:** `00-prerequisites.md`, then `00a-the-as-level-bridge.md` (from GCSE to matrix form) and `00b-the-a-level-bridge.md` (the normal equations)
*   **checkpoint:** can you explain why minimizing a squared function requires setting its first derivative to zero?

## module 2: spatial discretisation & memory architecture
**objective:** understand how continuous physical space is handled by discrete computer memory, and why c++ cache locality dictates algorithm design.

*   **topics covered:**
    *   discretizing continuous volumes into cubic metric voxels (finite integration).
    *   the scattered memory (cpu l1/l2 cache misses) of nested 3d arrays (`vector<vector<vector>>`).
    *   bijective mapping: squashing 3d coordinates $(x,y,z)$ into a 1d linear memory block.
    *   the spatial index formula: $i = x + yN_x + zN_xN_y$.
    *   reverse mapping using integer division and modulo operators.
*   **reading:** `01-voxel-maths.md`
*   **checkpoint:** without looking at the formula, can you derive the 1d index for a voxel given the room dimensions?

## module 3: the physics of rf attenuation (forward model)
**objective:** simulate the physical propagation of 2.4ghz wi-fi signals through physical matter using exact geometric ray-tracing.

*   **topics covered:**
    *   line integrals: $\Delta y = \int a(r)dr$ (continuous loss across a path).
    *   discrete summations: translating the integral into $\Delta y = \sum W_{ij}x_j$.
    *   parametric 3d line equations ($x(\alpha), y(\alpha), z(\alpha)$).
    *   siddon's exact ray-tracing algorithm (calculating intersection lengths without iterative ray-marching).
    *   hardware constraints: adding gaussian noise, and why it must not be clipped at zero.
    *   the inverse crime: why test data mustn't come from the solver's own model.
*   **reading:** `02-forward-model.md`
*   **checkpoint:** why is stepping 1mm at a time along a ray computationally worse than siddon's parametric intersection method?

## module 4: linear algebra & sparse systems
**objective:** cast the physical ray-tracing data into a massive linear system ($\mathbf{y} = \mathbf{Wx}$) and handle the memory architecture of large-scale matrices.

*   **topics covered:**
    *   constructing the weight matrix $\mathbf{W}$ (rows = links, columns = voxels).
    *   dimensionality traps: why an underdetermined system ($28 \times 27{,}000$ in the examples, $276 \times 8{,}000$ by default) has no exact inverse.
    *   sparse vs dense matrices: why storing $99.8\%$ zeros destroys ram.
    *   compressed sparse row (csr) format, and how to ask the c++ `eigen` library for it.
*   **reading:** `03-linear-algebra.md`
*   **checkpoint:** what is the exact physical meaning of a single numerical value stored at $W_{row=5, col=1024}$?

## module 5: inverse problems & regularisation
**objective:** solve the unsolvable matrix. mathematically reverse the physics engine to calculate the 3d room given only noisy 1d sensor data.

*   **topics covered:**
    *   least squares minimization: $\min ||\mathbf{Wx} - \mathbf{y}||_2^2$.
    *   ill-posed matrices: why $(\mathbf{W}^T\mathbf{W})^{-1}$ doesn't exist, and why the pseudoinverse amplifies noise.
    *   tikhonov regularisation (ridge regression): adding a penalty on large values.
    *   the regularized equation: $\mathbf{x} = (\mathbf{W}^T\mathbf{W} + \lambda \mathbf{I})^{-1}\mathbf{W}^T\mathbf{y}$.
    *   the links × links form, which makes high resolutions cheap.
    *   choosing $\lambda$ from the data with cross-validation.
    *   the smooth prior: telling the solver that people are bigger than voxels.
*   **reading:** `04-tikhonov-regularisation.md`
*   **checkpoint:** physically, what happens to the output 3d image if you set lambda ($\lambda$) to $0.0$? what happens if you set it to $1,000,000$?

## module 6: software engineering & visualisation
**objective:** pipeline the floating-point matrix outputs into human-readable 3d graphics by decoupling the c++ backend from a web frontend.

*   **topics covered:**
    *   normalising float scalars into rgb integer bytes ($0-255$) for 2d heatmaps.
    *   thresholding attenuation values to locate solid matter (humans).
    *   exporting 1d vectors back into 3d spatial point clouds.
    *   json serialization and decoupling c++ math libraries from javascript/three.js renderers.
*   **reading:** `05-cpp-control-flow.md`, then `06-visualisation.md`
*   **checkpoint:** why is it bad architectural design to write an opengl renderer directly inside the c++ solver class?

## module 7: tracking & real measurements
**objective:** use time as well as space. follow one person through real, reflection-filled recordings.

*   **topics covered:**
    *   bayes' theorem as a way to combine what you knew with what you just saw.
    *   predict and update: a probability grid over the floor.
    *   testing honestly: choosing settings on one recording and scoring on another.
*   **reading:** `07-tracking.md`, then `../docs/06-real-measurements.md`
*   **checkpoint:** one image points at the far side of the house. why doesn't the tracker believe it, and what would make it change its mind?

## module 8: interview defense & critical evaluation
**objective:** subject the entire project to extreme scrutiny. understand its physical limitations and alternative engineering choices.

*   **topics covered:**
    *   defending c++ over python for inverse sparse problems.
    *   the threat of multipath fading in true enclosed physical spaces.
    *   computational trade-offs: voxel resolution, number of links and solver cost.
*   **reading:** 
    *   `critical-evaluation/core-defenses.md`
    *   `critical-evaluation/maths-you-must-know.md` 
    *   `critical-evaluation/trade-off-questions.md` 
    *   `critical-evaluation/worst-case-scenarios.md` 
*   **checkpoint:** if a senior engineer says "your model assumes a direct line of sight, but wifi bounces. why didn't you model the bounces?", what is your exact, technical defense?

---
*study discipline:* do not move to the next module until you can answer the checkpoint question cleanly, out loud, without reading the notes.
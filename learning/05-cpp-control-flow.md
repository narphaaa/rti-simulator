# 05-cpp-control-flow: from maths to executable

all the previous modules have been maths. module 01 set up voxel memory, 02 derived the forward model, 03 built $\mathbf{W}$, 04 killed the ill-posed inverse problem with Tikhonov. but none of that actually *runs* on its own. the C++ has to tie every stage together into a single executable pipeline.

this module traces a single run of the simulator end-to-end, so you can look at `run_scene` in `src/cli.cpp` and know exactly which mathematical stage you are standing in at every line. if that makes sense.

---

## the parts (quick recap)

| part | responsibility | key state |
| --- | --- | --- |
| `Scene` | what's really in the room | a list of boxes, static or moving |
| `NodeNetwork` | where the ESP32 nodes are | node coordinates and every link between them |
| `simulate_measurements` | the pretend real world | nothing, it's a function |
| `VoxelGrid` | discretised 3D room | flat `std::vector<double>` of attenuation |
| `ForwardModel` | what the solver believes about radio | the sparse weight matrix $\mathbf{W}$ |
| `Reconstructor` | inverse solver | the eigenvectors and eigenvalues of $\mathbf{W}\mathbf{W}^T$ |
| `find_targets` | turns an image into "someone is here" | nothing, it's a function |
| `Visualiser` | output layer | nothing, it writes text, PPM images and HTML |

the most important thing is who *can't* see whom. `ForwardModel` and `Reconstructor` never see the `Scene`. that's by design. if the inverse solver could peek at the scene, the whole experiment would be cheating.

---

## the execution pipeline

here is what happens when you run `./build/rti-simulator run --scene two_people`, in order.

### stage 1: set up the room

```cpp
const auto network = NodeNetwork::create_named(
    s.layout, scene.get_room_x(), scene.get_room_y(), scene.get_room_z());
```

this places the nodes. the default layout is `ring24`: three rings of 8 around the walls, giving $\binom{24}{2} = 276$ links. an empty voxel grid the size of the room is made as well. at 0.1m that's 8,000 doubles, or 64KB, in one contiguous block.

### stage 2: build the forward model (the physics)

```cpp
ForwardModel(run.truth, network)
```

the constructor loops over every link, runs Siddon's algorithm between its two nodes, and fills in one row of $\mathbf{W}$. the result is $276 \times 8000$ with 5,736 non-zero entries, stored as a sparse matrix.

**critical:** $\mathbf{W}$ depends only on the *geometry* (room dimensions, voxel size, node positions). the grid is passed in for its shape, and its contents are ignored. so it only needs to be built once, however many scenes run through it.

### stage 3: prepare the solver

```cpp
const Reconstructor reconstructor(ForwardModel(run.truth, network), run.truth);
```

everything slow that depends only on geometry happens here, once:

1. work out $\mathbf{W}\mathbf{W}^T$ and split it into eigenvectors and eigenvalues, for Tikhonov
2. blur each row of $\mathbf{W}$ to get $\mathbf{C}\mathbf{W}^T$, and do the same for the smooth method

this is the most important architectural choice in the whole project. setup takes about 44ms, and after that an image takes about 0.02ms.

### stage 4: take measurements

```cpp
const auto y = simulate_measurements(scene, network, s.noise, random);
```

for every link, this adds up the exact length inside each box times its attenuation, takes away what the empty room already had, and adds noise. no voxels are involved.

a person is a $0.4\text{m} \times 0.3\text{m} \times 1.7\text{m}$ box with an attenuation of 4 dB/m.

### stage 5: reconstruct

```cpp
run.image = reconstructor.to_grid(reconstructor.reconstruct(s.method, y, s.lambda));
```

$\mathbf{y}$ goes in and an estimate $\hat{\mathbf{x}}$ of all 8,000 voxels comes out. unless `--lambda` was given, $\lambda$ is chosen from the data.

### stage 6: find the people

```cpp
run.targets = find_targets(run.image, detection);
```

an image isn't an answer yet. this adds up each vertical column to get a floor map, takes the highest peak, rules out everything within 0.5m of it, and repeats until what's left is weak. if the brightest voxel in the whole image is under 0.4 dB/m, the room is empty.

only now is the result compared with the truth. `match_targets` pairs the targets up with the real people and reports how many were found and how far off they were. it happens after the solver has finished, so nothing leaks back.

### stage 7: visualise

with `--out results`, the visualiser writes a 3D page and an image. next module.

---

## the four reconstruction methods

all of them go through `Reconstructor::reconstruct`.

### method 1: back-projection

```cpp
image = W_.transpose() * measurements;
```

one line. it's literally just $\hat{\mathbf{x}} = \mathbf{W}^T \mathbf{y}$. for every link $i$, take its measured attenuation $y_i$, and smear it back along every voxel that the link passes through, weighted by the path length.

this is not the correct inverse. it's a rough "spray-back" estimate, and its values aren't in dB/m. but it has nothing that can go wrong numerically, so it's a sanity-check baseline.

### method 2: least squares

$$\hat{\mathbf{x}} = \mathbf{W}^T(\mathbf{W}\mathbf{W}^T)^{+}\mathbf{y}$$

the pseudoinverse: the smallest image that fits the data exactly, noise included. the $+$ means that zero eigenvalues are dropped instead of divided by. with `ring24`, 28 of the 276 are zero, because some links lie on top of others and measure the same thing.

### method 3: tikhonov

$$\hat{\mathbf{x}} = \mathbf{W}^T(\mathbf{W}\mathbf{W}^T + \lambda\mathbf{I})^{-1}\mathbf{y}$$

the same thing as the textbook formula from module 04, in its links × links form.

### method 4: smooth

$$\hat{\mathbf{x}} = \mathbf{C}\mathbf{W}^T(\mathbf{W}\mathbf{C}\mathbf{W}^T + \lambda\mathbf{I})^{-1}\mathbf{y}$$

Tikhonov that knows nearby voxels belong together. this is the default, and by far the best of the four.

### why eigenvalues, and not Cholesky?

the usual way to solve $\mathbf{A}\mathbf{x} = \mathbf{b}$ for a symmetric positive definite matrix is a Cholesky decomposition (`.llt()` or `.ldlt()` in Eigen). it's several times faster than finding eigenvalues. but it has to be redone for every new $\lambda$, and the eigenvalues don't. since 71 values of $\lambda$ are tried for every image, doing the slower decomposition once wins easily.

### why not ConjugateGradient?

conjugate gradient is the textbook answer for systems too big to decompose. it only needs matrix-vector multiplies, so it scales to millions of unknowns. here the system is $276 \times 276$, which is tiny. it would become useful with thousands of links.

---

## the eigen library: what you're actually using

Eigen is a C++ template library for linear algebra. it's header-only, which means there's no `libeigen.so` to link. the compiler turns each expression into a tight loop at compile time.

the types used in this project:

- **`Eigen::VectorXd`** — a column vector of doubles with runtime size. used for $\mathbf{x}$ (8,000 elements) and $\mathbf{y}$ (276 elements).
- **`Eigen::MatrixXd`** — a dense matrix of doubles. used for the eigenvectors and for $\mathbf{C}\mathbf{W}^T$.
- **`Eigen::SparseMatrix<double, Eigen::RowMajor>`** — used for $\mathbf{W}$. without `RowMajor`, Eigen compresses by column.

the operations that matter most:

- **`.transpose()`** — returns a transposed view without copying data.
- **`SelfAdjointEigenSolver`** — eigenvalues and eigenvectors of a symmetric matrix.
- **`.array()`** — switches from matrix maths to element-by-element maths, for things like dividing by each eigenvalue.

---

## timing

from `rti-simulator bench`, on a desktop i7-14700KF with 24 nodes:

| voxels | stages 2 and 3, once per room | stage 5, per image | textbook formula, per image |
| --- | --- | --- | --- |
| 1,000 | 26ms | 0.02ms | 66ms |
| 8,000 | 44ms | 0.02ms | needs a 0.5GB matrix |
| 32,768 | 181ms | 0.04ms | needs an 8.6GB matrix |

---

## what this gives you

when you look at `cli.cpp` now, you should see it as a series of stages, not a wall of function calls:

1. build the room (scene + nodes)
2. build the physics and prepare the solver
3. measure → reconstruct → find people → compare with the truth
4. write it out

`src/study.cpp` runs the same stages 500 times with random people. that's why the architecture holds up: the heavy maths is built once, and scenes are cheap to swap in.

next module: `06-visualisation.md` — how the raw `Eigen::VectorXd` becomes an interactive 3D browser viewer.

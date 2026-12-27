# 03-the-maths-engine

so once the physics engine was working and generating fake RSSI loss measurements ($\mathbf{y}$), i had to build the solver. this is the actual core of Radio Tomographic Imaging (RTI).

the ESP32 nodes give us a column vector $\mathbf{y}$ (the signal changes). the physics engine built the weight matrix $\mathbf{W}$ (which voxels the signals passed through). now i have to solve for $\mathbf{x}$ (the 3D image of the room).

## the inverse problem: why a-level maths breaks

the equation is just $\mathbf{Wx} = \mathbf{y}$.

in normal maths, you just find the inverse of $\mathbf{W}$ and multiply. $\mathbf{x} = \mathbf{W}^{-1}\mathbf{y}$. easy.

but in RTI, this is completely impossible.

1.  **the matrix isn't square:** 24 nodes give 276 links (measurements), and the room is carved into 8,000 voxels at 0.1m resolution, so $\mathbf{W}$ is a $276 \times 8000$ matrix. you mathematically cannot invert a rectangular matrix. it's an underdetermined system; there are infinitely many ways those 276 signals could have been blocked by thousands of unknown voxel values.
2.  **hardware noise is fatal:** even if i used a pseudo-inverse, real-world data contains noise. it has to explain the noise as well as the person, so it fills the image with things that aren't there.

## forcing a solution: least squares

if i can't solve it exactly, i have to guess the *best physical fit*. i need the vector $\mathbf{x}$ that minimises the difference between what the simulator predicts, and what the sensors read.

this is the Least Squares method from statistics. you minimise the squared error: $|| \mathbf{Wx} - \mathbf{y} ||_2^2$.

taking the derivative and setting it to zero gives the standard linear least squares formula:
$$ \mathbf{x} = (\mathbf{W}^T \mathbf{W})^{-1} \mathbf{W}^T \mathbf{y} $$

### why it isn't enough

the matrix $(\mathbf{W}^T \mathbf{W})$ is $8000 \times 8000$, but there are only 276 measurements, so its rank is at most 276. it has no inverse, and that formula can't be used as it stands.

the pseudoinverse gets around that by picking the smallest of all the images that fit the data. it works, but it still fits the noise exactly. over 500 random scenes it finds the person 95% of the time, and reports more than three people who aren't there.

## the fix: tikhonov regularisation

how do you stop the maths from panicking? you add a physical rule.

the solver is just trying to fit the noisy numbers perfectly. it doesn't know that a room is mostly air.

so i implemented **Tikhonov Regularisation** (also known as Ridge Regression). you add a penalty term to the error function: "find a solution that matches the data, but penalise any solution where the voxel values are huge."

$$ \min_x || \mathbf{Wx} - \mathbf{y} ||_2^2 + \lambda ||\mathbf{x}||_2^2 $$

$\lambda$ (lambda) is a tuning parameter. if it's 0, it's just noisy least squares. if it's huge, the room is just a flat grey box because all values are penalised to 0.

the brilliant part of Tikhonov is how it changes the matrix formula:

$$ \mathbf{x} = (\mathbf{W}^T \mathbf{W} + \lambda \mathbf{I})^{-1} \mathbf{W}^T \mathbf{y} $$

that tiny $+ \lambda \mathbf{I}$ adds a constant value to the diagonal of the main matrix. this makes the matrix non-singular. the condition number plummets. the matrix is now mathematically stable to invert.

## making it fast

that formula still has an $8000 \times 8000$ matrix in it, which is half a gigabyte. the first version of this project solved it directly, and had to stop at 1,000 voxels.

the way out wasn't a faster solver. it was noticing that there are only 276 measurements, so the real problem can't be bigger than that. this is exactly the same image:

$$ \mathbf{x} = \mathbf{W}^T (\mathbf{W} \mathbf{W}^T + \lambda \mathbf{I})^{-1} \mathbf{y} $$

and its matrix is $276 \times 276$ at any resolution. the proof is two lines, in `docs/math-appendix.md`.

$\mathbf{W} \mathbf{W}^T$ is then split into eigenvectors and eigenvalues once, and after that each $\lambda$ only costs one division per link:

```cpp
// from src/reconstructor.cpp
// (U S U^T + lambda I)^-1 y  =  U (S + lambda)^-1 U^T y
const Eigen::ArrayXd scaled = (s.vectors.transpose() * y).array()
                              / (s.values.array() + lambda);
return s.vectors * scaled.matrix();
```

| voxels | this | the direct formula |
| --- | --- | --- |
| 1,000 | 0.02ms | 66ms |
| 4,096 | 0.03ms | 5.0s |
| 32,768 | 0.04ms | needs an 8.6GB matrix |

## choosing lambda

since trying a $\lambda$ is nearly free, 71 of them are tried for every image. the winner is the one that would best predict a measurement it hadn't seen, which is called generalised cross-validation. it adapts to the noise without being told how much there is.

## telling it what people look like

Tikhonov has no idea that voxels have neighbours. it puts attenuation in thin streaks along the links, and where streaks cross, it looks like somebody is standing there.

but people are solid, and bigger than one voxel. the `smooth` method builds that in with a covariance matrix $\mathbf{C}$, which says that voxels within about 0.3m of each other should be similar:

$$ \mathbf{x} = \mathbf{C} \mathbf{W}^T (\mathbf{W} \mathbf{C} \mathbf{W}^T + \lambda \mathbf{I})^{-1} \mathbf{y} $$

| 24 nodes, 0.5 dB of noise | found | median error | false targets per scan |
| --- | --- | --- | --- |
| least squares | 95% | 0.138m | 3.35 |
| tikhonov | 95% | 0.121m | 2.80 |
| smooth | 99% | 0.075m | 0.06 |

this is the core engine of the whole project: take 276 noisy readings from simulated ESP32 sensors, add one sensible assumption about the world, and get back a stable 3D image of whoever is in the room.

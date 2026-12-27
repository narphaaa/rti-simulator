# 04-tikhonov-regularisation: handling ill-posed data

we left off with $M$ linear equations (measurements, $\mathbf{y}$) and $N$ unknowns (voxels, $\mathbf{x}$). our system is modeled as $\mathbf{y} = \mathbf{Wx}$.

because $M \ll N$ (276 measurements vs. 8,000 voxels with the default settings), $\mathbf{W}$ is a rectangular matrix, not a square matrix. an inverse matrix $\mathbf{W}^{-1}$ simply does not exist. and even if it did, real-world data contains noise.

if we try to solve for $\mathbf{y_{noisy}} = \mathbf{Wx}$, any exact mathematical solution has to explain the noise as well as the person, resulting in an output image full of things that aren't there. this is known mathematically as an **ill-posed inverse problem**.

## the least squares approach

to find the "best fit" solution when exact equations fail, we use a concept from statistics: **Least Squares**.

instead of finding an $\mathbf{x}$ that perfectly satisfies $\mathbf{y} = \mathbf{Wx}$, we want to find an $\mathbf{x}$ that minimises the difference (the error) between what our forward model *predicts*, and what the ESP32 sensors *actually measure*.

this difference is the residual vector: $\mathbf{r} = \mathbf{Wx} - \mathbf{y}$.

the length (or magnitude) of this vector is represented mathematically using the $L_2$-norm, squared:

$$ || \mathbf{Wx} - \mathbf{y} ||_2^2 $$

this equation means: square the difference of every single measurement, and sum them up. it is the sum of squared errors.

our goal is to find the vector $\mathbf{x}$ that makes this term as close to zero as possible. using multivariate calculus (taking the gradient with respect to $\mathbf{x}$ and setting it to zero), we arrive at the standard linear least squares solution:

$$ \mathbf{x} = (\mathbf{W}^T \mathbf{W})^{-1} \mathbf{W}^T \mathbf{y} $$

*   $\mathbf{W}^T$ is the transpose of the weight matrix.
*   $(\mathbf{W}^T \mathbf{W})$ creates a square $N \times N$ matrix.

### why least squares fails in rti

this formula is mathematically sound, but in Volumetric Radio Tomographic Imaging, it physically fails.

the matrix $(\mathbf{W}^T \mathbf{W})$ is $N \times N$ — that's $8{,}000 \times 8{,}000$ with the default settings. because there are only 276 measurements, its rank is at most 276, so most of its rows are zero or combinations of the others. **the inverse in that formula doesn't exist.**

there's a standard way around that, called the **pseudoinverse**. out of all the images that fit the data exactly, it picks the smallest one:

$$ \mathbf{x} = \mathbf{W}^T (\mathbf{W} \mathbf{W}^T)^{-1} \mathbf{y} $$

this is what `least_squares` computes. (when some links carry duplicate information $\mathbf{W}\mathbf{W}^T$ is singular as well, and its zero eigenvalues are dropped.) it's a real answer, but it still fits the noise exactly. directions with small eigenvalues get divided by a small number, so a little noise there turns into a lot of image. over 500 random scenes it reports more than three false people per scan.

## the solution: tikhonov regularisation

how do we stop the math from panicking? we add a penalty.

if the problem with Least Squares is that it allows $\mathbf{x}$ to oscillate wildly with massive positive and negative values, we need to enforce a physical rule: **"extreme voxel values are heavily penalised."**

this is called **Regularisation**. the most common form for linear inverse problems is Tikhonov Regularisation (also known as Ridge Regression in machine learning).

we modify our original error function to include a penalty term:

$$ \min_x || \mathbf{Wx} - \mathbf{y} ||_2^2 + \lambda ||\mathbf{x}||_2^2 $$

let's break this down:
1.  **$||\mathbf{Wx} - \mathbf{y}||_2^2$:** the data fidelity term. "make the image match the sensor data."
2.  **$||\mathbf{x}||_2^2$:** the regularisation penalty term. "keep the voxel attenuation values as small as possible." (it says nothing about neighbouring voxels, so it isn't really about smoothness. that comes later.)
3.  **$\lambda$ (lambda):** the regularisation parameter. this acts as a tuning knob between the two competing goals.

if $\lambda = 0$, we just have standard least squares (noisy junk).
if $\lambda$ is extremely large, the maths ignores the sensor data entirely and sets the whole room to 0 (an empty grey box).

choosing $\lambda$ well matters, and the right value depends on the noise. the section on automatic $\lambda$ below shows how to get it from the data.

### the mathematical solution

by taking the gradient of this new, penalised error function with respect to $\mathbf{x}$ and setting it to zero, we arrive at the Tikhonov solution:

$$ \mathbf{x} = (\mathbf{W}^T \mathbf{W} + \lambda \mathbf{I})^{-1} \mathbf{W}^T \mathbf{y} $$

*   $\mathbf{I}$ is the Identity Matrix (a square matrix with 1s on the main diagonal and 0s everywhere else).

this single addition ($+ \lambda \mathbf{I}$) does a lot of work. it adds a constant value to the diagonal elements of the $(\mathbf{W}^T \mathbf{W})$ matrix.

by boosting the diagonal, the matrix is no longer singular. its condition number drops drastically. the inverse operation is now stable, and the noise amplification is mathematically suppressed.

## making the matrix small

there's still a practical problem. $(\mathbf{W}^T \mathbf{W} + \lambda \mathbf{I})$ has one row per voxel. at 27,000 voxels it takes 5.8GB, and solving it takes $O(N^3)$ time.

but look at the shape of the problem. there are only 276 measurements, so there can only be 276 numbers' worth of information in the answer. a 27,000-wide matrix is a very roundabout way to handle that. start from something obviously true, because both sides multiply out to the same thing:

$$ (\mathbf{W}^T \mathbf{W} + \lambda \mathbf{I}) \mathbf{W}^T = \mathbf{W}^T (\mathbf{W} \mathbf{W}^T + \lambda \mathbf{I}) $$

now multiply by the inverse of each bracket, on the side it's on:

$$ \mathbf{W}^T (\mathbf{W} \mathbf{W}^T + \lambda \mathbf{I})^{-1} = (\mathbf{W}^T \mathbf{W} + \lambda \mathbf{I})^{-1} \mathbf{W}^T $$

the right side is the Tikhonov formula. the left side is the same thing with a **links × links** matrix: $276 \times 276$, whatever the resolution. it isn't an approximation. a test checks that the two agree.

## any lambda, almost for free

$\mathbf{W} \mathbf{W}^T$ is symmetric, so it can be split into eigenvectors and eigenvalues, $\mathbf{U} \mathbf{S} \mathbf{U}^T$. adding $\lambda \mathbf{I}$ only shifts the eigenvalues:

$$ (\mathbf{W} \mathbf{W}^T + \lambda \mathbf{I})^{-1} \mathbf{y} = \mathbf{U} (\mathbf{S} + \lambda \mathbf{I})^{-1} \mathbf{U}^T \mathbf{y} $$

$\mathbf{S}$ is diagonal, so the inverse in the middle is one division per link. here's all of it in C++, from `src/reconstructor.cpp`:

```cpp
// (U S U^T + lambda I)^-1 y  =  U (S + lambda)^-1 U^T y
const Eigen::ArrayXd scaled = (s.vectors.transpose() * y).array()
                              / (s.values.array() + lambda);
return s.vectors * scaled.matrix();
```

the slow part, finding $\mathbf{U}$ and $\mathbf{S}$, happens once per room.

## choosing lambda automatically

since trying a $\lambda$ is so cheap, the simulator tries 71 of them for every image and keeps the best. but how does it know which is best without seeing the real room?

hide one measurement. reconstruct from the other 275, and use that image to predict the hidden one. if $\lambda$ is too small, the image has fitted the noise and predicts badly. if it's too large, the image is nearly empty and predicts badly too. the best $\lambda$ is the one that predicts best.

doing this for every measurement would mean 276 reconstructions, but there's a formula that gives the score in one go. it's called **generalised cross-validation**, and it's in `math-appendix.md`.

## adding real smoothness

Tikhonov treats every voxel as a stranger to its neighbours. it's just as happy with one bright voxel here and another there as with a solid block. so it puts attenuation only where links pass, in thin streaks.

people are bigger than one voxel, so nearby voxels should have similar values. the **smooth** method writes that down as a matrix $\mathbf{C}$, where voxels close together have a value near 1 and voxels far apart a value near 0:

$$ C_{ab} = e^{-\text{distance}(a,b) / 0.3\text{m}} $$

and the solution becomes:

$$ \mathbf{x} = \mathbf{C} \mathbf{W}^T (\mathbf{W} \mathbf{C} \mathbf{W}^T + \lambda \mathbf{I})^{-1} \mathbf{y} $$

it's still links × links in the middle, so it's just as fast. in practice $\mathbf{C} \mathbf{W}^T$ means "blur each link into a soft tube". with 24 nodes, this one assumption takes false targets from 2.80 to 0.06 per scan.

either way, this is the core engine of the entire simulation: the ESP32s feed in $\mathbf{y}$, the physics engine builds $\mathbf{W}$, and the solver outputs a 3D image of the human ($\mathbf{x}$).

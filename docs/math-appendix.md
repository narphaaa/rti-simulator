# Mathematical Appendix

## 1. the forward model

### signal attenuation

when a radio signal passes through a material, it loses energy. the amount of loss depends on the material's attenuation coefficient (measured in dB/m) and the distance the signal travels through it.

for a single link between nodes a and b:

```
attenuation = integral from a to b of alpha(r) dr
```

where alpha(r) is the attenuation coefficient at position r along the path.

### discretisation

we divide the continuous space into discrete voxels. each voxel j has a constant attenuation value x_j (dB/m). the integral becomes a sum:

```
y_i = sum_j (w_ij * x_j)
```

where:
- y_i is the measured attenuation on link i (dB)
- w_ij is the length of link i that passes through voxel j (metres)
- x_j is the attenuation coefficient of voxel j (dB/m)

### matrix form

stacking all links into a vector:

```
y = W * x
```

where:
- y is the measurement vector (M x 1), M = number of links
- W is the weight matrix (M x N), N = number of voxels
- x is the attenuation image (N x 1)

## 2. weight matrix construction (Siddon's algorithm)

### parametric ray

a ray from point P1 = (x1, y1, z1) to P2 = (x2, y2, z2) can be written parametrically:

```
P(t) = P1 + t * (P2 - P1),  t in [0, 1]
```

at t=0 we're at P1, at t=1 we're at P2.

### grid plane crossings

the voxel grid has planes at:
- x = i * vs for i = 0, 1, ..., nx
- y = j * vs for j = 0, 1, ..., ny
- z = k * vs for k = 0, 1, ..., nz

where vs is the voxel size.

the ray crosses the x-plane at x = i * vs when:

```
t_x(i) = (i * vs - x1) / (x2 - x1)
```

similarly for y and z planes.

### intersection lengths

after collecting all t-values where the ray crosses any grid plane, we sort them. each consecutive pair [t_n, t_{n+1}] represents the ray being inside one specific voxel. the intersection length is:

```
length = (t_{n+1} - t_n) * ||P2 - P1||
```

this length becomes the weight w_ij for that link-voxel pair.

## 3. the inverse problem

### why it's hard

we have M = 276 measurements but N = 8,000 unknowns. the system is heavily underdetermined (M << N). infinitely many x vectors could produce the same measurements y.

additionally, W^T W has rank at most M = 276, but size N x N = 8,000 x 8,000. this means it's singular and cannot be inverted directly.

### back-projection

the simplest approach: "spray" each measurement back along its link path.

```
x_bp = W^T * y
```

this is not a true inverse but an adjoint operation. it produces a blurry image where voxels traversed by more attenuated links get higher values. the result is useful as a first approximation.

### least-squares

minimise the squared error between predicted and actual measurements:

```
min_x ||Wx - y||^2
```

taking the derivative and setting to zero:

```
d/dx ||Wx - y||^2 = 2 W^T (Wx - y) = 0
W^T W x = W^T y
```

this requires inverting W^T W, which is singular, so there isn't one answer. the pseudoinverse picks the smallest image out of all those that fit the data. when the links are independent, that is:

```
x = W^T (W W^T)^{-1} y
```

when some links repeat information that others already have, W W^T is singular too. its zero eigenvalues are dropped instead of divided by. small eigenvalues are still a problem: dividing by them turns a little noise into a lot of image.

### Tikhonov regularisation

add a penalty on the solution magnitude:

```
min_x ||Wx - y||^2 + lambda * ||x||^2
```

the first term ensures data fidelity (the reconstruction should match the measurements). the second term ensures stability (the reconstruction shouldn't blow up).

taking the derivative:

```
2 W^T (Wx - y) + 2 lambda x = 0
(W^T W + lambda I) x = W^T y
x = (W^T W + lambda I)^{-1} W^T y
```

adding lambda * I to W^T W shifts all eigenvalues by lambda, making the matrix positive definite and invertible. small eigenvalues that would cause numerical instability are now bounded below by lambda.

### the links x links form

W^T W is N x N, one row for each voxel. at 32,768 voxels that's 8.6GB. but start from this, which is true because both sides multiply out to W^T W W^T + lambda W^T:

```
(W^T W + lambda I) W^T = W^T (W W^T + lambda I)
```

multiply on the left by (W^T W + lambda I)^{-1} and on the right by (W W^T + lambda I)^{-1}:

```
W^T (W W^T + lambda I)^{-1} = (W^T W + lambda I)^{-1} W^T
```

so x can be found with an M x M matrix, one row for each link. its size doesn't depend on the resolution.

### one decomposition for every lambda

W W^T is symmetric, so it can be written as U S U^T, with the eigenvalues s_i on the diagonal of S. then:

```
(W W^T + lambda I)^{-1} y = U (S + lambda I)^{-1} U^T y
```

S + lambda I is diagonal, so inverting it is one division per link. the decomposition is done once per room, and any lambda is nearly free afterwards.

### the smooth prior

Tikhonov is the most likely image if every voxel is independent and usually near zero. people cover many voxels, so a better assumption is that nearby voxels are correlated:

```
C_ab = exp(-distance(a, b) / 0.3m)
```

the penalty becomes lambda * x^T C^{-1} x, and the solution becomes:

```
x = C W^T (W C W^T + lambda I)^{-1} y
```

this is still links x links. C itself is voxels x voxels, but only the product C W^T is needed, and that's each link's row of W, blurred. setting C = I gives Tikhonov again.

### lambda selection

- lambda -> 0: approaches least-squares, noisy and unstable
- lambda -> infinity: x -> 0, faded to nothing
- optimal lambda: balances data fit and solution stability

the simulator uses generalised cross-validation (Golub, Heath and Wahba, 1979). the idea is to hide one measurement, reconstruct from the rest, and see how well the hidden one is predicted. there's a shortcut that scores this for every measurement at once:

```
r_i = lambda / (s_i + lambda)
z   = U^T y

score(lambda) = mean((r_i z_i)^2) / mean(r_i)^2
```

the lambda with the lowest score wins, out of 71 values spread over 7 powers of ten. it doesn't need to know the noise level.

## 4. tracking

a Bayes filter keeps p(s), the probability that the person is in square s. it starts equal everywhere.

### predict

in t seconds, someone walking at speed v gets about vt metres away. so every square shares its probability with the others, by a gaussian with a standard deviation of vt:

```
p'(s) = sum over r of  p(r) * g(|s - r|) / sum over q of g(|q - r|)

g(d) = exp(-d^2 / (2 (vt)^2))
```

the division makes each square give away exactly what it had, so the total is still 1. because `exp(-(dx^2 + dy^2)) = exp(-dx^2) * exp(-dy^2)`, the blur can be done along x and then along y.

### update

Bayes' theorem: multiply by how likely the image is if the person is in s, then divide by the total.

```
p(s) = p'(s) * L(s) / sum over q of p'(q) * L(q)

L(s) = exp(k * (m(s) / max(m) - 1))
```

m is the floor map. the brightest square gets L = 1 and an empty one gets exp(-k). with k = 2 that's a factor of about 7 per image. this L is a choice that works, not something derived from the physics. a larger k would react faster but believe more reflections.

### answer

the average position: `sum of p(s) * s`. for walking the constants are v = 1 m/s and k = 2.

## 5. evaluation metrics

### finding people

adding up each vertical column of the image gives a floor map. people are its peaks: the highest point, then the next highest at least 0.5m away, and so on. each position is refined to the centre of mass of the area around it. an image whose brightest voxel is under 0.4 dB/m counts as an empty room.

### location error

targets are paired with real people so that the total distance is smallest. the error is the distance on the floor within a pair:

```
error = sqrt((x_found - x_true)^2 + (y_found - y_true)^2)
```

### detection statistics

- **found**: a target within 0.25m of the person
- **missed**: a person with no target near them
- **false target**: a target that isn't anyone

### image correlation

how closely two images agree, voxel by voxel, whatever their scale. 1 is identical and 0 is unrelated:

```
correlation = cov(x_hat, x_true) / (std(x_hat) * std(x_true))
```

## 6. physical constants

| material | attenuation at 2.4GHz (dB/m) |
|---|---|
| air | ~0 |
| wood | 2-3 |
| human body | 3-5 |
| brick | 5-8 |
| concrete | 10-15 |
| metal | 30+ |

these are rough, effective values for a straight-line model. body tissue on its own absorbs far more than 5 dB/m at 2.4GHz, because of its water content. what a receiver sees is much smaller, because most of the signal that arrives has bent around the body instead of going through it.

# core-defenses: defending the architecture

if you present this project, senior reviewers will not ask you "did you write this?" they will ask probing technical questions to see if you understand the fundamental limits of the mathematical model and the C++ architecture.

this document is your defensive roadmap. it contains the most likely questions an engineer will ask, why they are asking them, and how you should answer.

---

## 1. The Physics & Sparsity

**Q: "You have an 8,000-voxel grid with only 276 measurements. How is this matrix structurally different from a typical image processing matrix, and how did you handle that in memory?"**

*   **Why they ask:** they want to see if you understand the concept of a "sparse matrix" and its memory implications.
*   **Your Answer:** "The weight matrix $W$ maps every link to every voxel. Since the model treats each link as a straight line, a link only passes through about 21 of the 8,000 voxels, so 99.7% of the matrix is zero. I store it as an `Eigen::SparseMatrix` in row-major order, because each row is one link and it's built one link at a time. That's about 70KB, against 17.7MB for a dense matrix."

**Q: "What happens if a radio wave perfectly grazes the boundary between two voxels in your forward model?"**

*   **Why they ask:** they are testing your understanding of Siddon's algorithm and numerical precision.
*   **Your Answer:** "Two different cases. If the ray just clips an edge or a corner, two of the $\alpha$ values are equal and the length between them is 0, so it contributes nothing. If the ray runs *along* a boundary, which happens for links on symmetric layouts, then it belongs equally to the voxels on both sides. My code splits the length evenly between them. Giving it all to one side would shift the image towards that side. There's a test for it."

---

## 2. The Inverse Problem & Linear Algebra

**Q: "Why can't you just use standard Linear Least Squares to solve for the voxel attenuation?"**

*   **Why they ask:** this is the core mathematics question. they want you to explain ill-posed inverse problems.
*   **Your Answer:** "Because the system is severely underdetermined. I have $M=276$ equations and $N=8{,}000$ unknowns. $(\mathbf{W}^T\mathbf{W})$ has rank 276 at most, so it has no inverse and infinitely many images fit the data. The pseudoinverse picks the smallest of them, and I do include that for comparison. But it fits the noise exactly too, and noise in the directions with small eigenvalues gets amplified. In my study it reports more than three false people per scan."

**Q: "Explain how Tikhonov Regularisation fixes that mathematical panic."**

*   **Why they ask:** testing if you understand *why* the equation works, not just what it is.
*   **Your Answer:** "Tikhonov adds a penalty term, $\lambda ||\mathbf{x}||^2$, to the error function. Mathematically, this adds $\lambda$ to every eigenvalue, so none of them is zero and dividing by them is safe. In practice, it stops the solver from inventing large values to explain small wobbles in the data. It doesn't make the image smooth, though. It knows nothing about which voxels are neighbours. For that I use a second method with a spatial covariance matrix, which assumes that voxels within about 0.3m of each other are similar."

**Q: "How did you choose the value of Lambda ($\lambda$)?"**

*   **Why they ask:** tuning regularisation is notoriously difficult. they want to see if you did it analytically or empirically.
*   **Your Answer:** "It's chosen from the data, with generalised cross-validation. The idea is to leave out one measurement, reconstruct from the rest, and see how well the missing one is predicted. There's a closed formula for that score, and since I've already diagonalised the matrix, trying a value costs almost nothing. I test 71 of them for every image. A fixed $\lambda$ can only be right for one noise level."

---

## 3. C++ Architecture & Performance

**Q: "Why did you build this in C++ instead of Python/NumPy?"**

*   **Why they ask:** python is standard for this. C++ is a deliberate engineering choice.
*   **Your Answer:** "Three reasons. First, control over memory: the voxel grid is a single flat 1D vector mapped with $i = x+yN_x+zN_xN_y$, so loops run through memory in order. Second, the ray tracing and blurring are loops that would be slow in plain Python. The linear algebra itself would be about as fast in NumPy, because NumPy calls compiled code too. Third, it runs in other places. The same source compiles to WebAssembly for the live demo in the browser, and ESP32 firmware is C and C++ as well."

**Q: "What C++ standards or tools did you rely on?"**

*   **Your Answer:** "I built it using standard C++17, managing the build pipeline with CMake. The dependencies are Eigen for the linear algebra, a small JSON parser so test scenes can be changed without recompiling, and Catch2 for the tests. CMake downloads fixed versions and checks them against a hash."

---

## 4. The Future (Hardware Limits)

**Q: "You simulated Gaussian noise. But in the real world, 2.4GHz Wi-Fi doesn't behave perfectly like a Gaussian distribution. What physical problems will break this simulator when you move to real ESP32 nodes?"**

*   **Why they ask:** this is the "kill question". simulators lie. hardware is messy. if you know the limits of your own code, you pass.
*   **Your Answer:** "Multipath fading. My forward model assumes a perfect line-of-sight ray. In a real room, the 2.4GHz signal bounces off the floor, ceiling, and metal objects. The receiver measures the constructive and destructive interference of all those rays, not just the direct path. A person can even make a link *stronger*. In a physical deployment, I would use several frequency channels, since the interference is different on each, and combine them before solving. I'd also expect a wider weighting model, such as an ellipse around each link, to work better than a thin line."
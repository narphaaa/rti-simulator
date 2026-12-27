# trade-off-questions: defending engineering choices

a senior systems architecture review will push past the theory and focus heavily on trade-offs. in software engineering, every choice costs something. an architecture is successful because you chose the *least awful* option for your specific goals.

here is the defensive analysis of the fundamental trade-offs inside your rti simulator.

---

## 1. C++ vs. Python (NumPy)

**The Choice:**
you built an inverse problem simulator in C++ (`Eigen`). the industry standard for this is python (`numpy` and `scipy`).

**The Trade-Off (Why C++ was a pain):**
*   python is incredibly fast to write for matrix algebra.
*   python visualises tensors natively in three lines using `matplotlib`.
*   C++ required manual `CMakeLists.txt` build configuration, and a separate web page just to see the 3d output images.

**The Defense (Why C++ was correct):**
1.  **Speed where it counts:** NumPy would do the matrix algebra just as fast, because it calls compiled code. but tracing rays and blurring the weight matrix are loops over individual voxels, and those are slow in plain python.
2.  **Portability:** the same code runs on a desktop, and in a browser through WebAssembly. ESP32 firmware is written in C and C++ too, so the parts that would run on a node could be reused.
3.  **Being honest about it:** if the only goal was a quick answer, python would have been the better choice. part of the goal was to understand what the libraries do.

---

## 2. Voxel Size: 10cm vs. 5cm vs. 20cm

**The Choice:**
the default is a 2m × 2m × 2m room with $0.1m$ voxels, giving $20 \times 20 \times 20 = 8{,}000$ voxels.

**The Trade-Off:**
measured over 500 random people with 24 nodes and 0.5dB of noise:

| voxel size | voxels | found | median error |
| --- | --- | --- | --- |
| 40cm | 125 | 75% | 0.182m |
| 20cm | 1,000 | 97% | 0.086m |
| 10cm | 8,000 | 99% | 0.075m |
| 6.25cm | 32,768 | 99% | 0.067m |

*   **40cm voxels:** too coarse — a person fits inside a single voxel.
*   **20cm voxels:** nearly as good as 10cm, and lighter to draw. the live demo uses this.
*   **10cm voxels:** a person is about 4 × 3 × 17 voxels.
*   **smaller:** little gain. there are only 276 measurements, so there's no extra detail to recover.

**The Defense:**
"The usual argument against small voxels is the solver. The textbook formula needs a voxels × voxels matrix, which is 8.6GB at 32,768 voxels. I use an equivalent form that needs a links × links matrix, so resolution barely affects the solve time. That let me measure what resolution is worth instead of guessing, and the answer is that it stops mattering at around 10cm. After that, the way to a better image is more links."

---

## 3. Siddon's Algorithm vs. Basic Ray-Marching

**The Choice:**
you implemented Siddon's exact parametric ray-tracing algorithm for the forward model to generate the physics matrix $\mathbf{W}$.

**The Trade-Off (Why Siddon's):**
*   basic ray-marching (stepping along the line vector $\vec{v}$ by $1mm$ increments and checking the current 3d coordinate) is incredibly easy to code and mathematically intuitive.
*   Siddon's algorithm is confusing to implement, requires complex intersection checks across X, Y, and Z planes, and needs sorting algorithms to organise the $\alpha$ vector parameters.

**The Defense:**
"Ray-marching is $O(d/\Delta t)$, where $\Delta t$ is the step size. If my step size is $1mm$ across a $3$ metre room, that's $3000$ loop iterations per radio link, nearly all of them inside the same voxel as the step before. And the lengths are only accurate to the nearest step. Siddon's algorithm jumps straight from one boundary to the next, so it does at most about $N_x + N_y + N_z$ steps, and the lengths are exact. I use ray-marching in a test, to check that Siddon's algorithm agrees with it."

---

## 4. Tikhonov vs. L1-Norm (Lasso) Regularisation

**The Choice:**
you stabilised the Least Squares inverse problem using Tikhonov Regularisation ($L_2$-norm penalty: $\lambda||\mathbf{x}||_2^2$).

**The Trade-Off:**
*   Tikhonov ($L_2$) heavily penalises massive numbers (e.g. $100^2$ is a much bigger penalty than $10^2$), so attenuation gets spread thinly over many voxels instead of concentrated in a few.
*   Lasso / Compressive Sensing ($L_1$-norm penalty: $\lambda||\mathbf{x}||_1$) forces the actual number of non-zero voxels to be as small as possible. This makes physical sense (the room is mostly empty, so push most voxels to exactly `0.0` attenuation).

**The Defense (Why you didn't use L1):**
"L1 regularisation (Compressive Sensing) is physically sound because the true attenuation field is highly sparse—most of the room is air. However, the $L_1$ norm uses an absolute value ($|x|$). It is not mathematically differentiable at $x=0$.
Because of this, there's no formula for the answer. $L_1$ needs an iterative solver like ADMM (Alternating Direction Method of Multipliers), and choosing $\lambda$ means running it again for each value. With $L_2$, I have a closed formula, and every value of $\lambda$ comes from one decomposition.

There's also a better match for this problem than plain sparsity. People aren't scattered single voxels, they're solid blocks. So I kept $L_2$ and added a covariance matrix that says nearby voxels are similar. That still has a closed formula, and it cut the false targets from 2.80 to 0.06 per scan. I haven't compared it against $L_1$, so I can't claim that it's better than that."
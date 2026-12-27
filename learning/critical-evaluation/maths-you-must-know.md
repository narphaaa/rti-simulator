# maths-you-must-know: the theoretical bedrock

if a lead engineer queries this architecture, they will not ask about c++. they will ask about the underlying assumptions you made when mapping physical reality into finite mathematics.

you must be perfectly fluent in these four concepts. if asked to write them on a whiteboard, you cannot hesitate.

## 1. The Normal Equations ($\mathbf{W}^T\mathbf{Wx} = \mathbf{W}^T\mathbf{y}$)

**The Concept:**
you have a rectangular matrix equation $\mathbf{Wx} = \mathbf{y}$ (276 measurements and 8,000 voxels). it has no direct inverse.
you want the Least Squares approximation.

**The Derivation:**
you want to minimise the squared residual error: $E = ||\mathbf{Wx} - \mathbf{y}||_2^2$.
expanding the square: $E = (\mathbf{Wx} - \mathbf{y})^T (\mathbf{Wx} - \mathbf{y})$.
expanding the terms: $E = \mathbf{x}^T\mathbf{W}^T\mathbf{Wx} - 2\mathbf{y}^T\mathbf{Wx} + \mathbf{y}^T\mathbf{y}$.

to find the minimum of this multi-dimensional "bowl", you take the gradient (vector derivative) with respect to $\mathbf{x}$ and set it exactly to $\mathbf{0}$:
$\nabla_x E = 2\mathbf{W}^T\mathbf{Wx} - 2\mathbf{W}^T\mathbf{y} = \mathbf{0}$.
dividing by 2 and rearranging gives the Normal Equations:
$$ \mathbf{W}^T\mathbf{Wx} = \mathbf{W}^T\mathbf{y} $$

**Why they ask this:**
it proves you didn't just type `solve()` into a library. it proves you understand how partial derivatives and vector gradients find the lowest point of a mathematical error function.

---

## 2. Condition Number & Ill-Conditioned Matrices

**The Concept:**
the condition number ($\kappa$) of a matrix measures how sensitive the solution of a linear equation ($\mathbf{Ax} = \mathbf{b}$) is to errors in the data ($\mathbf{b}$).

**The Relevance:**
in our case, the matrix $\mathbf{A}$ is $(\mathbf{W}^T\mathbf{W})$, and the data $\mathbf{b}$ is our noisy ESP32 signals $\mathbf{W}^T\mathbf{y}$.
because our system is massively underdetermined, the matrix $(\mathbf{W}^T\mathbf{W})$ is singular: at least 7,724 of its 8,000 eigenvalues are zero. its condition number is infinite.

**The Defense:**
"The condition number is the largest eigenvalue divided by the smallest, and it limits how much an error in the data can grow. If $\kappa$ is $10^6$, a $1\%$ error in the data can become an error up to a million times bigger in the image. Adding $\lambda$ to every eigenvalue changes $\kappa$ to $(s_{max} + \lambda) / (s_{min} + \lambda)$, which is never more than $1 + s_{max}/\lambda$. That's the exact sense in which regularisation tames the problem."

---

## 3. Tikhonov Regularisation (Ridge Regression)

**The Concept:**
stabilising an ill-posed matrix by mathematically penalising extreme outputs.

**The Math:**
we add a penalty term ($\lambda||\mathbf{x}||_2^2$) to the squared error function:
$$ E = ||\mathbf{Wx} - \mathbf{y}||_2^2 + \lambda ||\mathbf{x}||_2^2 $$

when you take the gradient and set it to zero (the same way we derived the normal equations above), the $+\lambda||\mathbf{x}||_2^2$ term differentiates to $+2\lambda\mathbf{x}$.
the new, stabilised Normal Equation becomes:
$$ (\mathbf{W}^T \mathbf{W} + \lambda \mathbf{I}) \mathbf{x} = \mathbf{W}^T \mathbf{y} $$

**The Defense:**
"Adding $\lambda \mathbf{I}$ shifts every eigenvalue up by $\lambda$, so none of them can be zero and the matrix always has an inverse. In practice, it makes the solver prefer small voxel values over large ones that only explain noise."

**The Follow-Up:**
"The same answer comes out of $\mathbf{W}^T(\mathbf{W}\mathbf{W}^T + \lambda \mathbf{I})^{-1}\mathbf{y}$, where the matrix has one row per link instead of one per voxel. That's $276 \times 276$ instead of $8000 \times 8000$, so the resolution stops being a problem."

---

## 4. The Inverse-Square Law vs. Path Attenuation

**The Concept:**
radio wave power drops for two entirely separate physical reasons.

1.  **Free-Space Path Loss (Inverse-Square):** As the wave expands spherically, its energy is spread over a larger area. $P \propto \frac{1}{r^2}$.
2.  **Absorption (Attenuation):** When the wave hits water, concrete, or human flesh, some of its energy makes molecules and charges in the material move, and turns into heat.

**The Relevance:**
our forward model ($\Delta y_i = \sum W_{ij}x_j$) *only* models absorption. it completely ignores the inverse-square law.

**The Defense:**
why is that mathematically valid?
"Because RTI is a differential measurement system. I record a baseline signal $y_{empty}$ before the human enters the room. The inverse-square loss is permanent; it exists in both the empty room and the occupied room. By subtracting the current measurement from the baseline ($\Delta y = y_{empty} - y_{current}$), the inverse-square geometric path loss mathematically cancels out entirely. What's left in $\Delta y$ is the change caused by the new obstacle. Walls and furniture cancel out for the same reason, which is why my simulator can find someone standing behind a concrete wall. In a real room this is only approximately true, because the person changes the reflections as well."
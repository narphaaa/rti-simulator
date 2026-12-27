# worst-case-scenarios: when the model breaks

all mathematical simulations are inherently flawed. a strong systems engineer should know exactly how their algorithm will fail long before compiling it.

if you sit in front of code reviewers and say "the simulator is perfect and the physics run fine," they will tear your model apart. you must beat them to it.

if they ask you: "What if X happens?", these are the catastrophic failures of the rti algorithm and how to address them defensively.

---

## Scenario 1: The Model Fails (Multipath Interference)

> **Q:** "You're simulating 2.4GHz signals propagating through an empty $2m \times 2m$ room. But Wi-Fi signals reflect off walls and floors. If a person stands in the corner, they could block a reflected ray that was constructively interfering with the direct Line of Sight (LOS) ray. The measured signal drops massively, but your forward model assumes the direct ray is empty. What happens to the matrix?"

**The Problem:**
This is the single biggest flaw in Radio Tomographic Imaging. The forward model assumes $y_i = \sum W_{ij}x_j$. This is the "Shadow fading" model. It assumes radio behaves exactly like an X-ray CT scan: a straight, tight beam.

If multipath fading dominates the measurement, the $\Delta y$ vector is completely disjointed from the $\mathbf{x}$ (voxel attenuation) vector.

**The Catastrophe:**
The solver will do its best to explain the drop with something on the direct path. It will put attenuation where nobody is, which shows up as a false target or pulls a real one out of place.

**The Real-World Fix:**
"The current linear solver ($\mathbf{Wx} = \mathbf{y}$) mathematically cannot model constructive/destructive interference. To deploy this on real hardware, I cannot trust a single RSSI reading. I would channel-hop (e.g. read measurements across all 13 Wi-Fi frequencies) and average them to smooth out the severe multipath nulls before passing the vector into my C++ solver. The other option is switching the physical nodes to UWB (Ultra-Wideband) radios, whose nanosecond pulses let the receiver separate the direct path from most of the echoes."

---

## Scenario 2: The Model Fails (Non-Linearity)

> **Q:** "The matrix equation $\mathbf{Wx} = \mathbf{y}$ assumes attenuation is strictly linear and additive. But human bodies cause heavy diffraction. If the signal bends around a person's chest instead of passing straight through it, the path length $W_{ij}$ is completely wrong. What breaks?"

**The Problem:**
At 2.4GHz (wavelength $\sim 12cm$), the wavelength is on the same order of magnitude as a human limb. The human body does not just absorb RF energy; it diffracts it wildly. The true spatial weighting function is not a 1D straight line (the Siddon's ray). It is a 3D ellipsoidal "Fresnel zone".

**The Catastrophe:**
If diffraction introduces a non-linear path, the linear matrix $\mathbf{W}$ fails to map the true physical interaction. A link can be affected by someone who isn't on the line at all, and the solver has no way to say so. The image gets smeared and the position shifts.

**The Real-World Fix:**
"The standard Straight-Line model is a first-order approximation. For true volumetric imaging, I would have to transition the forward model to generate a **Fresnel Zone Weight Matrix**. Instead of a 1D ray, the new $W_{ij}$ calculation would map an ellipsoid of influence between the nodes. The linear algebra solver ($\mathbf{Wx} = \mathbf{y}$) and Tikhonov regularisation remain mathematically identical, and since the solver works with a links × links matrix, a denser $\mathbf{W}$ wouldn't slow it down. Generating $\mathbf{W}$ would take longer, replacing Siddon's algorithm with a 3D distance equation calculating proximity to the major axis connecting the two node receivers."

---

## Scenario 3: Execution Time (Embedded hardware)

> **Q:** "You wrote this in C++ with Eigen. Could it run on the ESP32s themselves, with no laptop involved? They only have 520KB of SRAM."

**The Problem:**
Setup is out of the question on a microcontroller. The eigenvectors alone are a $276 \times 276$ matrix of doubles, which is 600KB.

**The Catastrophe:**
Out Of Memory (OOM) fatal exception on the microcontroller before the first frame of $\mathbf{x}$ is computed.

**The Real-World Fix:**
"Do the slow part somewhere else. The room and the node positions don't change, so for a fixed $\lambda$ the whole reconstruction is one constant matrix:

$$ \mathbf{\Pi} = \mathbf{C}\mathbf{W}^T(\mathbf{W}\mathbf{C}\mathbf{W}^T + \lambda \mathbf{I})^{-1} $$

A laptop works that out once, during calibration. After that, each image is a single multiplication, $\mathbf{x} = \mathbf{\Pi} \mathbf{y}$.

$\mathbf{\Pi}$ is voxels × links. At 8,000 voxels and 276 links that's 8.8MB in single precision, which is still too big for the 8MB of PSRAM on the larger boards. At 1,000 voxels it's 1.1MB, which fits, and my measurements say 20cm voxels only cost about 1cm of accuracy. The price is a fixed $\lambda$, so it would have to suit the expected noise.

Honestly, though, I'd let the nodes only measure, and send the readings to one small computer. An image takes a fraction of a millisecond there, so there's nothing to gain from squeezing it onto the nodes."

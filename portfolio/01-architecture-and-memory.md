# 01-architecture-and-memory

so before writing any actual C++, i had to sit down and design the system architecture. radio tomographic imaging (RTI) is fundamentally just a massive data pipeline: measure signals -> build a mathematical model of the room -> solve a huge inverse problem matrix -> spit out a 3D image.

if the architecture underneath is messy, the maths is impossible to debug later. i went with a strictly modular, object-oriented approach. here's how the pieces fit together.

## high-level data flow

the simulator runs in four distinct stages. if this was a real physical deployment (which is the next step), stages 1 and 2 would just be the hardware ESP32s pinging each other. but the maths from stage 3 onwards is identical.

1.  **scene generation:** define a 3D bounding box for the room, drop in walls, and insert a "human" (basically a region of high radio attenuation).
2.  **forward simulation:** ray-trace radio signals between virtual nodes to calculate how much signal is lost (attenuated) by the environment. this generates synthetic RSS (received signal strength) measurements.
3.  **reconstruction (the inverse problem):** the core engine. it takes *only* the signal measurements and the physical coordinates of the nodes, and mathematically reconstructs the 3D map of the room to locate the human.
4.  **visualisation:** export the final 3D tensor data into something i can actually look at to see if the localisation worked.

## the C++ class structure

i broke the system down into a few main parts to isolate responsibilities and keep memory management tight.

### 1. `VoxelGrid` (the spatial map)
this is the lowest-level data structure. computing continuous 3D space is basically impossible in real-time, so the room is discretised into 3D cubes called voxels.

*   **role:** store the physical attenuation values of the space.
*   **key decision:** what's the best way to store a 3D grid? the obvious answer is a 3D array: `std::vector<std::vector<std::vector<double>>>`. i explicitly didn't do this. nested vectors scatter memory dynamically across the heap. blurring the weight matrix visits every voxel for every non-zero weight, tens of millions of steps in all, and cache misses there would tank performance.
*   **the fix:** i used a single, flat 1D `std::vector<double>`, allocating all memory contiguously upfront. i then mapped 3D coordinates $(x,y,z)$ to a 1D index using $i = x + (y \times N_x) + (z \times N_x \times N_y)$. it’s a standard graphics programming trick, but it makes the memory footprint incredibly tight and fast.

### 2. `Node` & `Scene` (the environment)
*   `Node`: a lightweight struct representing an ESP32 transceiver's coordinate in the room.
*   `NodeNetwork`: the nodes and every link between them. the default is 24 nodes in three rings around the walls.
*   `Scene`: a list of boxes with an attenuation each. walls and furniture are marked static, because they're already there when the network is calibrated.

### 3. `ForwardModel` (the physics engine)
this is what the solver believes about radio: signals travel in straight lines and lose power in proportion to what they pass through.

*   **role:** build the weight matrix $\mathbf{W}$, which says how many metres of each link lie inside each voxel.
*   **the algorithm:** it uses Siddon's Method for line-voxel intersections. it’s an old ray-tracing algorithm from medical CT scanning. it calculates exactly the path length of a radio wave passing through any given voxel.
*   **not its job:** making the test data. a separate function, `simulate_measurements`, works out $\mathbf{y}$ from the scene's exact geometry. if the test data came from $\mathbf{W}$ itself, the solver would be marked on its own approximation.

### 4. `Reconstructor` (the solver)
this is where the heavy lifting happens. it knows nothing about the `Scene` except the node locations and the $\mathbf{y}$ vector. it has to work out what's in the room.

*   **role:** solve the linear system $\mathbf{Wx} = \mathbf{y}$.
*   **the weight matrix ($\mathbf{W}$):** this matrix maps how every voxel affects every link. with 24 nodes and 8,000 voxels it's $276 \times 8000$. most voxels don't touch most links, so 99.7% of it is zeros.
*   **key decision (eigen):** storing a dense matrix of that size in memory is a bad idea. i pulled in the `Eigen` C++ library specifically for its `SparseMatrix` type. it only stores non-zero values, saving massive amounts of RAM and speeding up the matrix multiplication during reconstruction.
*   **the solver:** RTI is a severely ill-posed inverse problem. we have way more unknown voxels than we have link measurements. standard least-squares fails immediately. Tikhonov Regularisation adds a penalty on large values, which forces a stable solution. the default `smooth` method goes further and assumes that nearby voxels are alike.

### 5. `find_targets` (the answer)
*   **role:** turn the image into "two people, here and here". without this step there's no way to say whether a reconstruction is any good.

### 6. `Visualiser` (the output)
*   **role:** convert the reconstructed `VoxelGrid` into 2D slice images and interactive 3D pages.
*   **implementation:** writes PPM images, and HTML pages that carry their own data. the pages and the website's live demo share the same drawing code.

## why C++ over python?

for a mathematical prototype like this, python and NumPy are the industry standard. it's way faster to write. so why did i build it in C++?

1.  **memory contiguity:** python hides where data lives. C++ lets me keep the grid in one flat block and choose the order that loops run through it.
2.  **portability:** the same code runs on a desktop and, compiled to WebAssembly, in a browser. ESP32 firmware is written in C/C++ as well, which is where the hardware version would go.
3.  **execution speed:** ray tracing and blurring are loops over individual voxels, which are slow in plain python. the matrix algebra itself would be about as fast in NumPy, because that's compiled code too.

basically, picking C++ forced me to understand the actual hardware and memory implications of my algebra, rather than just calling `np.linalg.solve` and hoping python figured it out in the background. if that makes sense.
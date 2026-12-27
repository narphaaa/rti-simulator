# 02-the-physics-engine

once the memory architecture (the 1D voxel grid) was locked in, the next step was building the forward model. basically: if i have a virtual 3D room with a human standing in it, and i put 24 virtual ESP32 nodes around the walls, what signals will they actually measure?

i needed a physics engine to simulate radio wave propagation. this is entirely separate from the reconstruction maths — the solver (Reconstructor) isn't allowed to see the scene. it only gets the final, noisy signal data and the positions of the nodes, and has to work out what the room looks like.

## the forward math

an ESP32 measures Received Signal Strength Indicator (RSSI) in dBm. when a 2.4GHz Wi-Fi signal travels from node A to node B, the power drops due to distance (inverse-square law) and physical obstructions in the line of sight (LOS).

in Radio Tomographic Imaging (RTI), we only care about the *change* in signal strength caused by obstacles. 

let $\Delta y_i$ be the change in RSSI on link $i$. this is mathematically the integral of the attenuation field $x$ along the path length $L_i$:

$$ \Delta y_i = \int_{L_i} x \, dr + n_i $$

where $n_i$ is a noise term to simulate physical hardware imperfections.

because i discretised the room into voxels, the continuous integral becomes a discrete sum spanning every voxel $j$:

$$ \Delta y_i = \sum_j W_{ij} x_j + n_i $$

where $W_{ij}$ is the physical distance the radio wave travels *through* voxel $j$ on its path from node A to node B. if the ray misses the voxel entirely, the weight is 0.

## finding the weights: siddon's algorithm

so the entire physics simulation comes down to calculating exactly which voxels a 3D line intersects, and exactly how long the line segment inside each voxel is.

the naive approach is ray-marching: stepping along the line 1mm at a time and checking the current `(x,y,z)` coordinate to see which voxel you are in. this is computationally awful. it takes thousands of steps per line, nearly all of them inside the same voxel as the one before, and the lengths are only as accurate as the step size.

instead, i implemented **Siddon's exact ray-tracing algorithm**. 

it's a classic technique from medical CT scanning. instead of stepping blindly, Siddon’s algorithm uses parametric line equations to calculate the exact intersection points where the ray crosses the physical grid planes that separate the voxels. 

1. **parametric $\alpha$:** the path from node A to node B is defined by a parameter $\alpha$ ranging from 0.0 (start) to 1.0 (end).
2. **plane intersections:** the algorithm computes every $\alpha$ value where the ray pierces an X-plane, a Y-plane, and a Z-plane in the grid.
3. **sort and merge:** it merges all these intersection points into a single list and sorts them from smallest to largest.
4. **calculate segments:** the distance between any two consecutive $\alpha$ values in the sorted list represents a segment of the ray entirely enclosed within a single voxel.
5. **map to memory:** for the midpoint of each segment, it calculates the 3D position, finds the containing voxel, maps that to a 1D index using my `x + y*Nx + z*Nx*Ny` formula from the architecture phase, and stores the segment length as the weight $W_{ij}$.

this approach calculates the exact lengths with one step per boundary. $\mathbf{W}$ only depends on where the nodes are, so it's built once.

one detail is easy to miss: a link that runs exactly along the boundary between two voxels belongs to both. giving it all to one side shifts the image that way, so the length is split between them.

## where the nodes go

the obvious layout is a node in each corner. it turned out to be a bad one. of its 28 links, 24 run along the walls, floor and ceiling, and the other 4 all cross at the centre. for 29% of positions, a person doesn't block a single link.

three rings of 8 nodes around the walls give 276 links, and 144 of them cross the room. a person blocks about 37 on average. nothing else in the project made as much difference.

## empirical noise simulation

the final step was acknowledging that real hardware is messy. if i ran the inverse solver on perfect, theoretical math, the reconstruction would look unrealistically good. 

in reality, 2.4GHz Wi-Fi suffers heavily from multipath fading (signals bouncing off the floor and arriving slightly out of phase), interference from bluetooth and microwaves, and thermal variance in the ESP32 silicon. 

to simulate physical limits, i add Gaussian white noise to every link:

```cpp
y(i) = loss(Scene::Include::everything) - loss(Scene::Include::static_only);
if (noise_stddev > 0.0) y(i) += random.normal(noise_stddev);
```

`loss` is the exact path loss through the scene's boxes, not through voxels. using the voxel model to make the data and then inverting the same model is called the **inverse crime**. the two sets of errors cancel out, and the results look better than they should.

the noise is left alone when it makes a reading negative. clipping at zero looks harmless, but the noise then no longer averages to zero. the random numbers come from a fixed seed, and are the same on every platform.

a person only blocks about 2 dB, so noise matters a lot. 0.5 dB barely affects the result. at 1 dB, 85% of people are found, and at 2 dB it's 41%.

with the physics engine complete and generating simulated $\mathbf{y}$ vectors, the next phase was the actual core of the project: the inverse solver.

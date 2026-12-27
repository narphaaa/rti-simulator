# Analysis

## 1. problem definition

so the core problem i'm trying to solve is this: how do you detect and localise objects (specifically people) in a 3D space without using cameras? the answer is radio tomographic imaging (RTI) - using radio signals between wireless sensors to "see" through walls and detect what's blocking the signal.

this matters because:
- cameras don't work in the dark, through smoke, or behind walls
- radar is expensive and complex
- WiFi sensors (ESP32s) are cheap (under £5 each) and everywhere
- applications range from home security to search and rescue

the idea is borrowed from medical CT scanning. in a CT scan, X-rays pass through the body and detectors measure how much signal gets absorbed. from those measurements, you reconstruct a 3D image. RTI does exactly the same thing but with WiFi signals instead of X-rays.

## 2. literature review

the foundational work in RTI comes from Wilson and Patwari (2010) at the University of Utah. they demonstrated that a network of wireless sensors could image moving objects by measuring signal strength changes across multiple links. their key contribution was formalising the weight matrix model: **y = Wx**, where measurements y are a linear function of the attenuation image x. they also use Tikhonov regularisation, because the inverse problem is heavily underdetermined.

Wilson and Patwari (2011) followed it with "See-Through Walls", which tracks people from outside a building. a moving person makes a link's signal vary, and that variance is still visible when a wall sits in the path.

Agrawal and Patwari (2009) measured how the shadowing on nearby links is correlated, and modelled it with an exponential function of distance. the `smooth` method uses the same kind of model as its prior: voxels near each other are expected to look alike.

Kaltiokallio et al. (2012) ran a system in a real home for months, which shows what a simulation leaves out: furniture moves, and the calibration drifts.

Zhao and Patwari (2011) worked on the noise problem, separating the signal variation caused by people from the variation that's always there.

Hamilton et al. (2014) tested propagation models for RTI against measurements. the straight line used here is the simplest option. an ellipse around the link matches reality better.

Bocca et al. (2014) tracked several people at once, which needs the image to be split into separate targets instead of averaged into one position.

## 3. existing solutions

| solution | pros | cons |
|---|---|---|
| camera-based (CCTV) | high resolution, cheap | no privacy, fails in dark/smoke |
| LIDAR | very accurate, 3D | expensive (£200+), line of sight only |
| passive infrared (PIR) | cheap, simple | binary only (present/not present), no location |
| radar | works through walls | expensive, complex signal processing |
| WiFi RTI | cheap sensors, works through some walls, 3D capable | lower resolution, needs calibration, sensitive to reflections |

my project focuses on WiFi RTI because it sits in a unique sweet spot: cheap hardware, through-wall capability, and 3D localisation. the trade-off is resolution, but for detecting people (not identifying them), it's more than sufficient.

## 4. stakeholder analysis

**home security**: detect intruders without cameras. works in darkness, can cover areas where cameras can't be placed. no privacy concerns since it only detects presence, not identity.

**healthcare/elderly care**: monitor elderly people living alone. detect falls or unusual inactivity without the invasiveness of cameras. telling "person standing" from "person on the floor" would need good height resolution, which this project hasn't tested.

**search and rescue**: detect people trapped behind rubble or walls after earthquakes. RF signals penetrate many materials that cameras and LIDAR can't see through. this would need sensors around the area, so it's a harder case than a room.

**smart buildings**: occupancy sensing for energy management. know which rooms are occupied to optimise heating/lighting without identifying individuals.

## 5. requirements specification

### functional requirements

| id | requirement | priority |
|---|---|---|
| F1 | represent a 3D space as a voxel grid with configurable resolution | must |
| F2 | model a network of sensor nodes at arbitrary 3D positions | must |
| F3 | simulate signal propagation between all node pairs | must |
| F4 | compute the weight matrix using ray-voxel intersection | must |
| F5 | add configurable noise to simulated measurements | must |
| F6 | reconstruct 3D attenuation image from measurements | must |
| F7 | support multiple reconstruction algorithms | should |
| F8 | evaluate reconstruction accuracy with quantitative metrics | must |
| F9 | export 2D slice images for analysis | should |
| F10 | generate interactive 3D visualisation | should |
| F11 | load/save scene configurations from JSON files | could |
| F12 | support preset test scenes for reproducible testing | should |

### non-functional requirements

| id | requirement | priority |
|---|---|---|
| NF1 | build and run on Linux with standard C++ toolchain | must |
| NF2 | complete reconstruction in under 60 seconds | should |
| NF3 | every source line documented with explanatory comments | must |
| NF4 | modular architecture (each component independently testable) | must |
| NF5 | no external runtime dependencies (header-only libraries only) | should |

## 6. success criteria

the project is successful if:
1. the simulator can reconstruct the location of a person to within 0.2m accuracy from clean measurements
2. the reconstruction degrades gracefully with increasing noise
3. the system can distinguish between one and two people in the space
4. all code is documented line-by-line and the maths can be explained from first principles
5. a working 3D visualisation demonstrates the reconstruction results

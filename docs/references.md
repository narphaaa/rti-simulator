# References

## academic papers

1. **Wilson, J. and Patwari, N.** (2010) "Radio Tomographic Imaging with Wireless Networks", *IEEE Transactions on Mobile Computing*, 9(5), pp. 621-632. doi: 10.1109/TMC.2009.174
   - foundational RTI paper, introduces the weight matrix model y = Wx

2. **Wilson, J. and Patwari, N.** (2011) "See-Through Walls: Motion Tracking Using Variance-Based Radio Tomography Networks", *IEEE Transactions on Mobile Computing*, 10(5), pp. 612-621
   - tracking people through walls from signal variance

3. **Kaltiokallio, O., Bocca, M. and Patwari, N.** (2012) "Follow @grandma: Long-term device-free localization for residential monitoring", *37th IEEE Conference on Local Computer Networks Workshops*, pp. 991-998. doi: 10.1109/LCNW.2012.6424092
   - a long deployment in a real home

4. **Zhao, Y. and Patwari, N.** (2011) "Noise Reduction for Variance-Based Device-Free Localization and Tracking", *8th IEEE Conference on Sensor, Mesh and Ad Hoc Communications and Networks*, pp. 179-187. doi: 10.1109/SAHCN.2011.5984895
   - separating the effect of people from background noise

5. **Hamilton, B.R., Ma, X., Baxley, R.J. and Matechik, S.M.** (2014) "Propagation Modeling for Radio Frequency Tomography in Wireless Networks", *IEEE Journal of Selected Topics in Signal Processing*, 8(1), pp. 55-65. doi: 10.1109/JSTSP.2013.2287471
   - comparing propagation models against measurements

6. **Bocca, M., Kaltiokallio, O., Patwari, N. and Venkatasubramanian, S.** (2014) "Multiple Target Tracking with RF Sensor Networks", *IEEE Transactions on Mobile Computing*, 13(8), pp. 1787-1800. doi: 10.1109/TMC.2013.92
   - finding and following several people at once

7. **Agrawal, P. and Patwari, N.** (2009) "Correlated Link Shadow Fading in Multi-Hop Wireless Networks", *IEEE Transactions on Wireless Communications*, 8(8), pp. 4024-4036. doi: 10.1109/TWC.2009.071293
   - the exponential correlation behind the smooth prior

8. **Golub, G.H., Heath, M. and Wahba, G.** (1979) "Generalized Cross-Validation as a Method for Choosing a Good Ridge Parameter", *Technometrics*, 21(2), pp. 215-223
   - how lambda is chosen

9. **Siddon, R.L.** (1985) "Fast calculation of the exact radiological path for a three-dimensional CT array", *Medical Physics*, 12(2), pp. 252-255. doi: 10.1118/1.595715
   - the ray-voxel intersection algorithm used in the forward model

## books

10. **Strang, G.** (2016) *Introduction to Linear Algebra*, 5th edition, Wellesley-Cambridge Press
   - matrix operations, least squares, pseudoinverse, SVD

11. **Feynman, R.** (1963) *Six Easy Pieces*, Basic Books
   - electromagnetic wave behaviour, interference, attenuation

12. **Gleick, J.** (2011) *The Information: A History, a Theory, a Flood*, Fourth Estate
   - Shannon's information theory, signal-to-noise, channel capacity

13. **Hansen, P.C.** (2010) *Discrete Inverse Problems: Insight and Algorithms*, SIAM
   - regularisation, cross-validation, the inverse crime

## technical resources

14. **Eigen Library** (2024) https://eigen.tuxfamily.org/
    - C++ linear algebra: dense/sparse matrices, eigenvalue decomposition

15. **nlohmann/json** (2024) https://github.com/nlohmann/json
    - JSON parser for C++

16. **ESP-CSI Toolkit** (2024) https://github.com/espressif/esp-csi
    - channel state information extraction for ESP32-S3

17. **Three.js** (2024) https://threejs.org/
    - JavaScript 3D library used for the interactive visualisation

## data

20. **Patwari, N.** (2016) "Indoor/Basement RTI Data Set", Sensing, People, and Networks Lab, University of Utah. https://github.com/npatwari/rti
    - the real measurements in `06-real-measurements.md`, and the example program they're compared with

21. **Kaltiokallio, O., Bocca, M. and Patwari, N.** (2012) "Enhancing the Accuracy of Radio Tomographic Imaging Using Channel Diversity", *9th IEEE International Conference on Mobile Ad hoc and Sensor Systems*
    - the method that example program uses, and the reason for preferring strong channels

22. **Thrun, S., Burgard, W. and Fox, D.** (2005) *Probabilistic Robotics*, MIT Press
    - Bayes filters on a grid

## online resources

18. **3Blue1Brown** (2016) "Essence of Linear Algebra" series, YouTube
    - visual explanations of matrix operations, eigenvectors, linear transformations

19. **learncpp.com** (2024) https://www.learncpp.com/
    - C++ fundamentals reference

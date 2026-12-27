# the basement recordings

real measurements of a real person. these files are not part of this project's own work, and are included unchanged.

- **who**: Neal Patwari, Sensing, People, and Networks (SPAN) Lab, University of Utah
- **what**: 10 radios in an 8m x 8m area of a house basement, each measuring the signal from every other one on 8 channels, about 1.6 times a second, while Patwari walked a known route
- **when**: autumn 2016, for the course ECE 6960
- **from**: https://github.com/npatwari/rti, folder `basement`, commit `5eeb28b51bf24a338df9de0997fb4ed058ffedf2`. described at https://span.ece.utah.edu/products.html
- **licence**: GNU General Public License v3, in [LICENSE](LICENSE). it covers the files in this folder

| file | what's in it |
| --- | --- |
| `sensor_coords_basement_m.txt` | where each radio is, x and y in metres |
| `basement_listenx_out_1.txt`, `_2.txt` | one line per scan: 8 channels x 10 transmitters x 9 receivers, in dBm, then the time in milliseconds |
| `pivot_coords_basement_m.txt` | numbered spots marked on the floor |
| `path_basement_1_f.txt`, `_2_f.txt` | the order the spots were visited in, 8 seconds apart, starting at 56 seconds |

a reading above -10 means the packet was lost.

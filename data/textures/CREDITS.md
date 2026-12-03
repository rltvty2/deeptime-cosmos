# Texture credits

The surface maps in this folder (equirectangular) are by **Solar System Scope**
(https://www.solarsystemscope.com/textures/), based on NASA imagery and elevation data,
licensed under **Creative Commons Attribution 4.0 International (CC BY 4.0)**:
https://creativecommons.org/licenses/by/4.0/

They were taken from the apsides project's `textures/` folder, together with its notes:

| Files | Resolution | Notes |
|---|---|---|
| `8k_` mercury, earth_daymap, earth_nightmap, mars, moon | 8192x4096 | |
| `8k_saturn_ring_alpha.png` | 8192x500 RGBA | ring strip, inner edge on the left |
| `8k_` sun, jupiter, saturn | 4096x2048 | the largest published; named "8k_" upstream but 4k inside |
| `4k_venus_atmosphere.jpg` | 4096x2048 | no 8k published |
| `2k_` uranus, neptune | 2048x1024 | no larger published |
| `8k_earth_normal_map.png` | 8192x4096 | surface relief, converted from the published .tif with Pillow; green points south |
| `8k_earth_specular_map.png` | 8192x4096 grey | ocean/shininess mask, converted from the published .tif with Pillow |
| `2k_*` | 2048x1024 | full fallback set |

The program shows the 2k map immediately and swaps in the largest available one when its
background decode finishes, so 8k/4k files can be added or deleted freely. Earth has no cloud
map: clouds are generated procedurally (see the README).

# Ourverse

A real-time universe simulator with a time axis. Fly from the surface of Earth out to
the cosmic web, and travel anywhere in time from the Planck epoch (10⁻⁴³ s) to the dark era
(10¹⁰⁰ years).

C++17, SDL2, OpenGL 3.3+ (4.5 preferred, for reversed-Z depth), GLEW, GLM.

## Build and run

```bash
sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev   # Debian/Ubuntu
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/ourverse
```

Options:

| Option | Meaning |
|---|---|
| `--stars N` | galaxy-wide procedural star sample (default 2000000) |
| `--galaxies N` | procedural galaxies (default 300000) |
| `--density X` | scale the local procedural star density (default 1) |
| `--depth X` | how far out the stars around the camera reach (default 1.6; 1.0 = old, lighter setting) |
| `--size WxH` | window size |
| `--goto NAME`, `--look NAME` | start by flying to / looking at an object |
| `--time Y` | start Y years after J2000 (negative = past) |
| `--shot file.ppm --frames N --hidden` | render N frames off-screen, save a screenshot, exit |
| `--msaa N`, `--fxaa`, `--no-aa` | anti-aliasing: MSAA samples (1/2/4/8, default 4), FXAA post-process, or neither |
| `--bloom S`, `--no-bloom`, `--no-autoexp` | bloom strength (default 0.04), or turn bloom / automatic exposure off |
| `--no-vsync` | do not cap the frame rate at the monitor refresh (benchmarking) |
| `--glare STYLE` | star glare: `round` (default), `cross`, `jwst`, `lens`, `eye`, `airy` |
| `--zoom F`, `--sunward` | with `--goto`: scale the viewing distance / view the body from its star's side (testing) |

The defaults target a dedicated GPU (tested on an RTX 4060: ~300 fps at 1080p with 8x MSAA). On
integrated or software graphics, use e.g. `--stars 120000 --galaxies 30000 --depth 1.0`.

## Controls (F1 in the app)

| | |
|---|---|
| Left drag / right drag / wheel | look / orbit followed object / zoom |
| W A S D, R F, Q E, arrows | fly (speed adapts to the nearest object), up/down, roll, turn |
| Click / double-click, G, C | select / fly to, go to selection, centre selection |
| Enter or `/` | search (stars, planets, moons, galaxies; e.g. "Vega b", "TRAPPIST-1 e") |
| H, X | go to Earth, detach the camera from the followed object |
| Space, J | pause, reverse time |
| K / L (or `,` `.`) | slower / faster time |
| T | toggle logarithmic time travel (×10ⁿ per second): the way to reach the Big Bang |
| B, N | rewind to the Big Bang / return to the present (real time) |
| 1 … 0 | Planck time, nucleosynthesis, recombination, first stars, young Milky Way, Solar System formation, now, Andromeda collision, Sun red giant, far future |
| Timeline (bottom) | click or drag to jump anywhere on a log scale |
| `[` `]`, `-` `=`, `;` `'`, M | star magnitude limit, exposure, galaxy glow, glow on/off |
| O, Tab, I | orbits, labels, info panel |
| F2, F3 | FXAA on/off, cycle MSAA off / 2x / 4x / 8x |
| F4, F5 | bloom on/off, automatic exposure on/off |
| F6 | star glare style: soft round glow (default), four spikes, six spikes (JWST), lens sunstar, human-eye glare, Airy rings |

## What is real and what is procedural

**Real data** (`data/`, approximate literature values, J2000):

* `stars.csv` — ~175 stars: everything within ~16 ly, the brightest stars in the sky, famous
  supergiants and exoplanet hosts. Proper motions and radial velocities where known.
* `exoplanets.csv` — 93 confirmed exoplanets (TRAPPIST-1, Proxima, 55 Cnc, HR 8799, Kepler-90 …).
* `solar_system.csv` — planets with JPL Keplerian elements, Ceres, Pluto and 21 major moons with
  real radii, periods and spin-axis orientations.
* `galaxies.csv` — Local Group and ~30 well-known galaxies with positions, sizes and orientations.
* Cosmology: flat ΛCDM with Planck 2018 parameters. The scale factor a(t), the CMB temperature and
  the age of the universe (13.79 Gyr) are integrated numerically.

**Optional big catalogue:** put the HYG database (`hygdata_v41.csv`, from the
[HYG-Database](https://github.com/astronexus/HYG-Database) project) into `data/` and roughly
120,000 real stars are loaded. Procedural stars are then suppressed where HYG is complete.

**Procedural** (deterministic, so the same every run):

* Milky Way: an analytic model (exponential thin and thick disc, 4 logarithmic arms, bar,
  bulge, halo, dust). It places 2 million galaxy-wide stars and is raymarched on the GPU for the
  unresolved glow and dust lanes. Around the camera, stars are generated in sectors by brightness
  band, streamed in as you fly, so you can visit any of them.
* Planetary systems for every star without known planets, including moons, rings and belts.
* ~300,000 galaxies in a cosmic web out to ~650 Mly, from a domain-warped Voronoi model: voids
  ~120 Mly across, bounded by thin walls that meet in clumpy, curved filaments and clusters of
  varying richness, including a Virgo cluster around M87. Ellipticals favour clusters. When
  rewinding, galaxy points are dimmed by a(t)² so the contracting web stays readable.
* Exoplanet and procedural planet surfaces are shader-generated (continents, bands, ice, lava).
  Solar System bodies use real surface maps (see below).

## The time dimension

* Every star has a mass and a birth time and follows a simplified evolution track: protostar →
  main sequence (brightening) → giant / supergiant → planetary nebula → white dwarf (cooling to
  a black dwarf), or supernova → neutron star / black hole. Supernova flashes widen with the time
  rate so they are visible even when fast-forwarding. Real stars are calibrated to their observed
  luminosity and temperature today. Betelgeuse, Antares and Rigel explode within ~100 kyr.
* The Sun is 4.57 Gyr old. In ~7 Gyr it becomes a red giant, swallows Mercury and Venus,
  loses mass (the surviving planets' orbits widen) and Earth's surface melts. It then becomes a
  white dwarf.
* Planets form ~20 Myr after their star (a protoplanetary disc is shown before then). Their
  equilibrium temperature follows the star's luminosity: oceans boil off and surfaces melt.
* Stars orbit the Galaxy (rotation period ~215 Myr) and drift on epicycles from their real
  space velocities. Andromeda falls into the Milky Way ~4.5 Gyr from now and they merge into an
  elliptical "Milkomeda".
* Galaxies form 0.15–4 Gyr after the Big Bang, are brighter and bluer when young, and fade in
  the far future. Distances outside the Local Group scale with a(t): rewinding shows the cosmic
  web contracting. Before 380,000 years the universe is an opaque plasma glowing at its
  blackbody temperature. Afterwards the CMB glow reddens and fades during the Dark Ages.

## Simplifications

This is a visual simulation, not a research tool. Stellar evolution uses fitted formulas rather
than evolution tracks. Galaxy dynamics are rigid (no N-body), and the spiral pattern rotates
rigidly. Galaxies are drawn at their instantaneous positions (no light-travel time). Exoplanet
orbital phases and orientations are unknown and chosen procedurally (transiting systems are
edge-on to the Sun). The procedural galaxy field is finite (~200 Mpc radius).

## Code map

| File | Purpose |
|---|---|
| `src/cosmology.*` | ΛCDM a(t), temperature, cosmic epochs |
| `src/stellar.*` | stellar evolution (mirrored in GLSL in `shaders.h`) |
| `src/orbit.*` | Kepler solver, reference frames (equatorial / ecliptic → galactic) |
| `src/galaxymodel.*` | Milky Way density model and star sampling |
| `src/universe.*` | catalogue loading, sectors, planetary systems, galaxies, time |
| `src/renderer.*`, `src/shaders.h` | HDR rendering with reversed-Z depth: stars, galaxies, glow, planets, rings |
| `src/app.*`, `src/ui.*` | camera, input, time control, HUD |
| `tools/gen_font.py` | regenerates `src/font_atlas.h` from DejaVu Sans Mono |

Post-processing: a physically based bloom (13-tap downsample / tent upsample chain with a
Karis average against star fireflies) and automatic exposure. Exposure follows the average
scene luminance with about a second of eye adaptation, and only ever darkens, so the Sun's
glare, the Big Bang plasma or a sunlit planet filling the view are tamed while dark-sky views
keep their exposure. Stars are dimmed and reddened by interstellar dust along the line of
sight (~0.8 mag/kpc in the plane near the Sun, much more towards the Galactic Centre).

Planets close up: the Sun, Mercury, Venus (cloud tops), Earth, the Moon, Mars, Jupiter, Saturn
(and its rings), Uranus and Neptune use real 2k surface maps (`data/textures`, CC BY 4.0, see
`data/textures/CREDITS.md`). Earth has moving clouds, sun glint on the oceans and city lights on
the night side (from about 1900), and it turns by the real Earth Rotation Angle, so the lit
hemisphere matches the date and time; tidally locked moons keep one face to their planet.
Atmospheres are rendered by single scattering (Rayleigh + Mie) through a shell around the
planet: Earth's blue limb and haze, Mars' thin dusty air, Venus' and Titan's hazes, faint haze
on the giants. Bodies cast eclipse shadows on each other with soft penumbras, Saturn's rings
shadow the planet and the planet shadows the rings. The Moon follows the main terms of a lunar
theory (Meeus ch. 47) rather than a plain ellipse, so real eclipses happen on the right day:
the total eclipse of 12 August 2026 comes out total over Spain, within ~15 minutes.

Stars are drawn with a telescope-like point-spread function: a fixed-width Gaussian core (smooth
at sub-pixel level; bright cores saturate and look larger, as on photographs), faint Moffat
wings that grow with brightness, and a selectable glare style on the brightest stars (F6). Planets
and moons seen from afar are reflectors, not stars: brightness from geometric albedo, size,
distance and the Lambert phase (e.g. Jupiter at opposition comes out near magnitude -2.7),
in the body's own colour and without spikes. The point blends into the rendered disc as it
grows past 1-4 pixels.

Galaxies in the Hubble flow live in a static GPU buffer; their expansion, formation, fading
and colour are evaluated in the vertex shader each frame. The CPU only handles the Local
Group and galaxies close enough to draw as images.

Anti-aliasing: the HDR scene renders into a multisampled buffer (MSAA, default 4x). Each
sample is tonemapped before averaging, so bright stars and the Sun keep smooth edges. FXAA can
be added on top; it also smooths shader detail, at the cost of slightly softer faint stars.

Coordinates are galactocentric in parsecs, stored as doubles and rendered relative to the
camera. Positions on the GPU use a split high/low camera position, so you can fly from a planet's
surface to a billion light years without jitter.

Debugging: `OURVERSE_SKIP=<bitmask>` skips render passes (1 bodies, 2 background, 4 galaxies,
8 glow, 16 stars).

## License

Ourverse is released under the [MIT License](LICENSE).

Third-party material:

* `data/textures/` holds planetary maps by **Solar System Scope** (based on NASA data), CC BY 4.0;
  see `data/textures/CREDITS.md`.
* `src/third_party/stb_image.h` (image loading) is by Sean Barrett, public domain / MIT.
* `src/font_atlas.h` is a bitmap rendered from **DejaVu Sans Mono** (Bitstream Vera / DejaVu
  font licence, which permits redistribution of the fonts and derived works).
* The catalogue values in `data/` are compiled from published astronomical measurements
  (facts, not copyrighted works). The optional HYG database is not included; it is distributed
  by its authors under CC BY-SA 4.0.

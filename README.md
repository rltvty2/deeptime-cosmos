# Deeptime Cosmos

A real-time universe simulator with a time axis. Fly from the surface of Earth out to
the cosmic web, and travel anywhere in time from the Planck epoch (10⁻⁴³ s) to the dark era
(10¹⁰⁰ years).

C++17, SDL2, OpenGL 3.3+ (4.5 preferred, for reversed-Z depth), GLEW, GLM.

## Build and run

```bash
sudo apt install build-essential cmake libsdl2-dev libglew-dev libglm-dev   # Debian/Ubuntu
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/deeptime-cosmos
```

Options:

| Option | Meaning |
|---|---|
| `--stars N` | galaxy-wide procedural star sample (default 2000000) |
| `--galaxies N` | procedural galaxies (default 300000) |
| `--density X` | scale the local procedural star density (default 1) |
| `--depth X` | how far out the stars around the camera reach (default 1.6; 1.0 = old, lighter setting) |
| `--size WxH` | window size (implies windowed) |
| `--windowed` | start in a window instead of fullscreen |
| `--goto NAME`, `--look NAME` | start by flying to / looking at an object |
| `--time Y` | start Y years after J2000 (negative = past) |
| `--shot file.ppm --frames N --hidden` | render N frames off-screen, save a screenshot, exit |
| `--msaa N`, `--fxaa`, `--no-aa` | anti-aliasing: MSAA samples (1/2/4/8, default 4), FXAA post-process, or neither |
| `--bloom S`, `--no-bloom`, `--no-autoexp` | bloom strength (default 0.04), or turn bloom / automatic exposure off |
| `--no-vsync` | do not cap the frame rate at the monitor refresh (benchmarking) |
| `--glare STYLE` | star glare: `round` (default), `cross`, `jwst`, `lens`, `eye`, `airy` |
| `--weather-seed X,Y,Z` | reuse a sky: the seed printed at startup (e.g. `--weather-seed 70.84,77.65,85.18`) |
| `--zoom F`, `--sunward` | with `--goto`: scale the viewing distance / view the body from its star's side (testing) |
| `--click X,Y[,go]` | click at a window position on frame 10, optionally flying there (testing) |

The defaults target a dedicated GPU (tested on an RTX 4060: ~300 fps at 1080p with 8x MSAA). On
integrated or software graphics, use e.g. `--stars 120000 --galaxies 30000 --depth 1.0`.

## Controls (F1 in the app)

Deeptime Cosmos starts fullscreen, at the present moment, with time running at 1 second per second.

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
| O, U, Tab, I | orbits, the whole HUD, labels, info panel |
| F11 or Alt+Enter | fullscreen / window (starts fullscreen; `--windowed` starts in a window) |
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
  varying richness, including a Virgo cluster of ~200 bright galaxies around M87 (as rich as the richest web clusters, as observed). Ellipticals favour clusters. When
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
(and its rings), Uranus and Neptune use real surface maps (`data/textures`, CC BY 4.0, see
`data/textures/CREDITS.md`): 8k for Earth, the Moon, Mars and Mercury, 4k for the Sun, Jupiter,
Saturn and Venus, 2k for Uranus and Neptune. The 2k map shows at once and the largest one is
decoded on a background thread and swapped in when ready. Earth turns by the real Earth Rotation
Angle, so the lit hemisphere matches the date and time; tidally locked moons keep one face to
their planet.

Earth's surface effects are ported from the **apsides** flight simulator:

* **Weather.** A procedural cloud deck about 10 km up (its own translucent shell, so it has
  parallax and stands clear of the limb) with Earth's climatology by latitude (wet ITCZ, clear
  subtropical highs, cloudy storm tracks and Southern Ocean, dry poles), mid-latitude and tropical
  cyclones that spiral the right way for their hemisphere, advection by the real zonal winds, and
  a two-phase blend so the bands never shear into stripes. The ground gets the deck's shadow.
  A fresh random sky every run (the seed is printed at startup; `--weather-seed` reuses one).
* **Night side and city lights.** As in apsides, Earth is lit by the Sun alone (no ambient fill),
  so land, sea and cloud are dark at night apart from the lights. The night map's dark base is cut away by a threshold on
  luminance, keeping the lamps linear and their colour; cloud overhead dims them. Lights appear
  from about 1900 onward.
* **Oceans.** Dark water (~6% albedo) masked by the authored specular map (lakes and inland seas
  included, sea ice excluded), Cox-Munk sunglint with patchy wind roughness, Fresnel sky reflection.
* **Relief.** The 8k normal map tilts the shading normal so mountains catch the light; it is only
  fetched once Earth is large on screen (it costs ~135 MB of video memory).
* **Aurora.** An emissive shell from 80 to 400 km around the real geomagnetic pole (9.3 deg from
  the spin axis, towards 72.7 W) at ~21 deg magnetic colatitude, with drifting curtains and the
  real emission lines: N2+ violet near 95 km, oxygen green (557.7 nm) near 120 km, oxygen red
  (630 nm) up to 400 km, washed out on the day side.

Atmospheres are rendered by single scattering (Rayleigh + Mie) through a shell around the
planet: Earth's blue limb and haze, Mars' thin dusty air, Venus' and Titan's hazes, faint haze
on the giants. Bodies cast eclipse shadows on each other with soft penumbras, Saturn's rings
shadow the planet and the planet shadows the rings. The Moon follows the main terms of a lunar
theory (Meeus ch. 47) rather than a plain ellipse, so real eclipses happen on the right day:
the total eclipse of 12 August 2026 comes out total over Spain, within ~15 minutes.

Colours: star (and starlight) colours come from Planck spectra integrated against the CIE 1931
colour-matching functions and converted to sRGB with a D65 white (`tools/bbtable.py`), so a
6500 K body is white, the Sun faintly warm, red dwarfs pale orange and hot stars pale blue, as in
Mitchell Charity's reference table. Like the eye, faint points are seen nearly colourless (~15% of
their colour at the visibility limit) and reach full colour around the first-magnitude stars.
Planets and moons seen as points take the disc-averaged colour of their real surface map (or
procedural palette) times the colour of their star's light.

Stars are drawn with a telescope-like point-spread function: a fixed-width Gaussian core (smooth
at sub-pixel level; bright cores saturate and look larger, as on photographs), faint Moffat
wings that grow with brightness, and a selectable glare style on the brightest stars (F6). Planets
and moons seen from afar are reflectors, not stars: brightness from geometric albedo, size,
distance and the Lambert phase (e.g. Jupiter at opposition comes out near magnitude -2.7),
in the body's own colour and without spikes. The point blends into the rendered disc as it
grows past 1-4 pixels.

Galaxies close enough to fill part of the screen are raymarched as volumes, the same way as the
Milky Way (up to four at a time, each only over its own area of the screen, fading in from the
flat picture used further away): starlight from a disc, bulge, bar and thick disc, spiral arms
with a per-galaxy count, pitch (tight Sa to open Sc) and raggedness (grand-design to
flocculent), blue star-forming clumps and pink H II regions along the arms, and dust lanes on
their inner edges that absorb the light behind them, so edge-on discs show their dark lane.
Ellipticals are smooth flattened volumes and irregulars clumpy ones. Well-known galaxies get
their known traits (M51's two grand-design arms, M101's many arms, M33's flocculent disc, the
Sombrero's huge bulge and dust lane, the strong bars of NGC 1300 and NGC 1365, ...).
Each of these galaxies also gets its own procedural stars, 150,000 to 1.5 million depending on
its luminosity (the Milky Way's galaxy-wide sample is 2 million). They are generated on worker
threads when the galaxy first appears as a volume (the six most recently seen are cached) and
sampled from the same shape: young massive stars on the arms and in the clumps of irregulars, old
ones in the bulge, bar and ellipticals. Inside another galaxy, sector stars are generated around
the camera as they are here, with densities from that galaxy's shape (a disc with arms, a bulge,
a spheroid or a loose irregular body; capped at 6x the solar neighbourhood in dense cores), so
its sky is as full as ours. All of them live, die and go supernova with the same evolution as
Milky Way stars, and can be clicked, flown to and visited like any procedural star, with their
own procedural planets and moons. Names start with the galaxy's catalogue number: sample stars
are e.g. "M51 SZ-8TM" (the code encodes the star, so typing the name into the search finds it
again without going there first) and their planets "M51 SZ-8TM b"; local stars are e.g.
"M51 DT 3-4KD-8QPA", searchable once visited. The sample favours luminous stars (what you can see
from afar), so many of its hosts are massive or already evolved and their inner planets are gone;
the local stars include ordinary dwarfs.

Galaxies in the Hubble flow live in a static GPU buffer; their expansion, formation, fading
and colour are evaluated in the vertex shader each frame. The CPU only handles the Local
Group and galaxies close enough to draw as images.

Anti-aliasing: the HDR scene renders into a multisampled buffer (MSAA, default 4x). Each
sample is tonemapped before averaging, so bright stars and the Sun keep smooth edges. FXAA can
be added on top; it also smooths shader detail, at the cost of slightly softer faint stars.

Coordinates are galactocentric in parsecs, stored as doubles and rendered relative to the
camera. Positions on the GPU use a split high/low camera position, so you can fly from a planet's
surface to a billion light years without jitter.

Debugging: `DEEPTIME_SKIP=<bitmask>` skips render passes (1 bodies, 2 background, 4 galaxies,
8 glow, 16 stars, 32 cloud deck, 64 atmospheres, 128 aurora).

## License

Deeptime Cosmos is released under the [MIT License](LICENSE).

Third-party material:

* `data/textures/` holds planetary maps by **Solar System Scope** (based on NASA data), CC BY 4.0;
  see `data/textures/CREDITS.md`.
* Earth's weather, city-light, ocean, relief and aurora shading is ported from the **apsides**
  flight simulator (the cloud GLSL verbatim).
* `src/third_party/stb_image.h` (image loading) is by Sean Barrett, public domain / MIT.
* `src/font_atlas.h` is a bitmap rendered from **DejaVu Sans Mono** (Bitstream Vera / DejaVu
  font licence, which permits redistribution of the fonts and derived works).
* The catalogue values in `data/` are compiled from published astronomical measurements
  (facts, not copyrighted works). The optional HYG database is not included; it is distributed
  by its authors under CC BY-SA 4.0.

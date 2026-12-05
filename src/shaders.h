// GLSL sources. Version header (#version 330 core) is prepended by compileProgram().
#pragma once
#include <string>

namespace glsl {

// ---------------------------------------------------------------------------- shared helpers
inline const std::string common = R"(
// Blackbody colour, linear sRGB normalised to max 1: Planck spectrum x CIE 1931 colour matching
// functions -> XYZ -> sRGB (D65 white). 48 entries, log-spaced 1000-40000 K (tools/bbtable.py).
const vec3 BB_TABLE[48] = vec3[48](vec3(1.0000, 0.0287, 0.0000), vec3(1.0000, 0.0463, 0.0000), vec3(1.0000, 0.0662, 0.0000), vec3(1.0000, 0.0886, 0.0000), vec3(1.0000, 0.1133, 0.0000), vec3(1.0000, 0.1405, 0.0000), vec3(1.0000, 0.1700, 0.0000), vec3(1.0000, 0.2020, 0.0000), vec3(1.0000, 0.2362, 0.0000), vec3(1.0000, 0.2726, 0.0101), vec3(1.0000, 0.3112, 0.0272), vec3(1.0000, 0.3519, 0.0494), vec3(1.0000, 0.3944, 0.0776), vec3(1.0000, 0.4385, 0.1124), vec3(1.0000, 0.4841, 0.1546), vec3(1.0000, 0.5309, 0.2046), vec3(1.0000, 0.5786, 0.2629), vec3(1.0000, 0.6269, 0.3297), vec3(1.0000, 0.6753, 0.4051), vec3(1.0000, 0.7237, 0.4888), vec3(1.0000, 0.7715, 0.5804), vec3(1.0000, 0.8184, 0.6793), vec3(1.0000, 0.8641, 0.7846), vec3(1.0000, 0.9082, 0.8951), vec3(0.9903, 0.9414, 1.0000), vec3(0.8872, 0.8790, 1.0000), vec3(0.8026, 0.8257, 1.0000), vec3(0.7327, 0.7799, 1.0000), vec3(0.6744, 0.7403, 1.0000), vec3(0.6256, 0.7060, 1.0000), vec3(0.5844, 0.6762, 1.0000), vec3(0.5495, 0.6502, 1.0000), vec3(0.5198, 0.6275, 1.0000), vec3(0.4942, 0.6075, 1.0000), vec3(0.4723, 0.5900, 1.0000), vec3(0.4532, 0.5745, 1.0000), vec3(0.4367, 0.5608, 1.0000), vec3(0.4223, 0.5487, 1.0000), vec3(0.4097, 0.5380, 1.0000), vec3(0.3986, 0.5284, 1.0000), vec3(0.3888, 0.5198, 1.0000), vec3(0.3801, 0.5122, 1.0000), vec3(0.3725, 0.5054, 1.0000), vec3(0.3656, 0.4992, 1.0000), vec3(0.3595, 0.4937, 1.0000), vec3(0.3541, 0.4888, 1.0000), vec3(0.3492, 0.4843, 1.0000), vec3(0.3448, 0.4802, 1.0000));
vec3 blackbody(float T) {
    float x = (log(clamp(T, 1000.0, 40000.0)) - 6.907755) / 3.688879 * 47.0;
    int i = min(int(x), 46);
    return mix(BB_TABLE[i], BB_TABLE[i + 1], x - float(i));
}
float hash13(vec3 p) { p = fract(p * 0.1031); p += dot(p, p.zyx + 31.32); return fract((p.x + p.y) * p.z); }
float vnoise(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float n000 = hash13(i), n100 = hash13(i + vec3(1,0,0)), n010 = hash13(i + vec3(0,1,0)), n110 = hash13(i + vec3(1,1,0));
    float n001 = hash13(i + vec3(0,0,1)), n101 = hash13(i + vec3(1,0,1)), n011 = hash13(i + vec3(0,1,1)), n111 = hash13(i + vec3(1,1,1));
    return mix(mix(mix(n000, n100, f.x), mix(n010, n110, f.x), f.y), mix(mix(n001, n101, f.x), mix(n011, n111, f.x), f.y), f.z);
}
float fbm(vec3 p, int oct) {
    float a = 0.5, s = 0.0;
    for (int i = 0; i < oct; ++i) { s += a * vnoise(p); p = p * 2.03 + vec3(1.7, 9.2, 3.1); a *= 0.5; }
    return s;
}
)";

// Earth's weather, ported verbatim from apsides (main.cpp GLSL_NOISE + GLSL_CLOUD): a procedural
// cloud field with latitude climatology, drifting mid-latitude and tropical cyclones, advection by
// the real zonal winds, and a two-phase blend so it never shears into stripes. Shared by the
// surface (cloud shadows, light blocking) and the cloud-deck shader so they always agree.
// Uniforms: uCloudSeed (random per run), uCloudT (simulated seconds).
inline const std::string weather = R"(
float hash(vec3 p){ return fract(sin(dot(p, vec3(127.1,311.7,74.7))) * 43758.5453); }
float noise(vec3 p){
    vec3 i = floor(p), f = fract(p);
    f = f*f*(3.0-2.0*f);
    float n = mix(mix(mix(hash(i+vec3(0,0,0)), hash(i+vec3(1,0,0)), f.x),
                      mix(hash(i+vec3(0,1,0)), hash(i+vec3(1,1,0)), f.x), f.y),
                  mix(mix(hash(i+vec3(0,0,1)), hash(i+vec3(1,0,1)), f.x),
                      mix(hash(i+vec3(0,1,1)), hash(i+vec3(1,1,1)), f.x), f.y), f.z);
    return n;
}
float fbm(vec3 p){
    float a = 0.5, s = 0.0;
    for (int i = 0; i < 5; ++i){ s += a * noise(p); p *= 2.03; a *= 0.5; }
    return s;
}

uniform vec3  uCloudSeed;   // re-rolled every run
uniform float uCloudT;      // seconds, for advection and evolution

// Zonal wind by latitude - Earth's actual general circulation: trade winds
// blowing westward in the tropics, westerlies eastward in mid-latitudes, and
// weak easterlies over the poles. Metres per second, positive eastward.
float zonalWind(float lat){
    float a = abs(lat);
    float w1 = smoothstep(0.436, 0.663, a);      // 25 -> 38 degrees
    float w2 = smoothstep(0.960, 1.187, a);      // 55 -> 68 degrees
    // Polar easterlies are weak and die away towards the pole itself; taper
    // them to calm, which also stops the 1/cos(lat) angular speed exploding.
    return mix(mix(-6.0, 11.0, w1), -4.0, w2) * (1.0 - smoothstep(1.22, 1.50, a));
}

// Per-phase seed: cloudAt evaluates two independent weather states.
vec3 gSeed;

// fbm with the domain rotated between octaves, so no two octaves share the
// lattice axes. Plain value noise thresholded hard shows its boxy grid as
// rectangular blotches; rotation breaks that up. Six octaves reach features
// a few tens of km across, so cloud holds detail closer in.
const mat3 OCT_ROT = mat3( 0.00,  0.80,  0.60,
                          -0.80,  0.36, -0.48,
                          -0.60, -0.48,  0.64);
float fbmR(vec3 p){
    float a = 0.5, s = 0.0;
    for (int i = 0; i < 6; ++i){ s += a * noise(p); p = OCT_ROT * p * 2.02; a *= 0.5; }
    return s;
}

// ---- weather -------------------------------------------------------------
float hashC(vec4 c){
    return fract(sin(dot(c, vec4(127.1, 311.7, 74.7, 53.3))
                     + dot(gSeed, vec3(1.37, 2.11, 0.73))) * 43758.5453);
}
float gauss(float x, float m, float w){ float d = (x - m) / w; return exp(-d * d); }

// Climatology: how much cloud each latitude carries on average, as a shift in
// the cover threshold. Fitted so the zonal means follow the observed pattern -
// a wet ITCZ just north of the equator, clear subtropical highs where the
// deserts are, cloudy storm tracks, the Southern Ocean cloudiest of all, dry
// polar caps - giving 66% global cover against Earth's ~67%.
float climateBias(float latDeg){
    float a = abs(latDeg);
    return -0.022
         + 0.060 * gauss(latDeg,  6.0,  7.0)     // ITCZ
         - 0.070 * gauss(a,      25.0,  9.0)     // subtropical highs
         + 0.060 * gauss(a,      55.0, 14.0)     // storm tracks
         + 0.035 * gauss(latDeg,-58.0,  9.0)     // Southern Ocean
         - 0.030 * gauss(a,      85.0,  8.0);    // polar caps
}

// Mid-latitude cyclones. Centres sit on a jittered 30 x 15 degree lattice in
// the wind-advected frame, so they drift east with the westerlies; each lives
// a few days, swelling and dying away, then reappears elsewhere. Near a centre
// the sample point is twisted, more strongly inward, which winds the cloud
// field into a spiral - anticlockwise in the north, clockwise in the south, as
// real lows turn - and cover is raised around it.
const float CELL_LON = 0.5235988;   // 30 degrees, 12 cells: wraps seamlessly
const float CELL_LAT = 0.2617994;   // 15 degrees
const float LIFE_S   = 388800.0;    // 4.5 days

vec2 cyclones(vec2 ll, out float boost){        // ll = (lat, lon)
    boost = 0.0;
    vec2 cell = floor(vec2(ll.y / CELL_LON, ll.x / CELL_LAT));
    vec2 offs = vec2(0.0);
    // Each cyclone's influence is cut to exactly zero by 0.28 rad (~16 deg).
    // The nearest centre this search does not visit is always further than
    // that: two lattice rows away is at least 1.2 * 15 = 18 deg, and three
    // columns away is 60 deg of longitude, still over 18 deg of arc at the
    // highest latitude a cyclone reaches. Without the cut-off, a pixel
    // crossing a cell boundary swaps which cyclones it sees, and the twist
    // jumps along dead-straight lattice lines.
    for (int dy = -1; dy <= 1; ++dy)
    for (int dx = -2; dx <= 2; ++dx) {
        vec2  c  = cell + vec2(dx, dy);
        float cx = mod(c.x, 12.0);
        float ph = uCloudT / LIFE_S + hashC(vec4(cx, c.y, 0.0, 7.0));
        float ep = floor(ph);
        float env = sin(3.14159265 * fract(ph));            // birth -> death
        float lat0 = (c.y + 0.2 + 0.6 * hashC(vec4(cx, c.y, ep, 1.0))) * CELL_LAT;
        float lon0 = (c.x + hashC(vec4(cx, c.y, ep, 2.0))) * CELL_LON;
        float al = abs(lat0);
        // Mid-latitude storm tracks, plus a sparser tropical-cyclone belt at
        // 10-25 degrees - same swirl, same hemisphere-dependent sense.
        float track = smoothstep(0.52, 0.70, al) * (1.0 - smoothstep(1.05, 1.22, al));
        float tropBelt = smoothstep(0.14, 0.20, al) * (1.0 - smoothstep(0.40, 0.48, al));
        track = max(track, tropBelt * step(0.55, hashC(vec4(cx, c.y, ep, 5.0))));
        float s = env * track * step(0.35, hashC(vec4(cx, c.y, ep, 3.0)));
        if (s <= 0.0) continue;

        float dl = ll.y - lon0;
        dl -= 6.2831853 * floor((dl + 3.14159265) / 6.2831853);
        vec2  d = vec2(dl * cos(ll.x), ll.x - lat0);         // (east, north)
        float r = mix(0.12, 0.22, hashC(vec4(cx, c.y, ep, 4.0)));
        float q = dot(d, d) / (r * r);
        s *= 1.0 - smoothstep(0.18, 0.28, length(d));
        float a = -1.9 * s * exp(-q) * sign(lat0);
        vec2  dr = vec2(cos(a) * d.x - sin(a) * d.y, sin(a) * d.x + cos(a) * d.y);
        offs  += dr - d;
        boost += 0.10 * s * exp(-0.6 * q);
    }
    ll.x += offs.y;
    ll.y += offs.x / max(cos(ll.x), 0.15);
    return ll;
}

// One weather state: the pre-threshold cloud field after tAdv seconds of
// advection. Cyclone lifecycles and slow evolution still run on real time.
float cloudPhase(vec3 dirBody, float tAdv){
    float lat = asin(clamp(dirBody.z, -1.0, 1.0));
    float lon = atan(dirBody.y, dirBody.x);
    float cl  = max(cos(lat), 0.15);             // no blow-up at the poles
    lon -= zonalWind(lat) * tAdv / (6.371e6 * cl);

    float boost;
    vec2 ll = cyclones(vec2(lat, lon), boost);

    // The jet shears mid-latitude cloud into long east-west bands and fronts.
    // Remap latitude so the field runs up to ~2x faster north-south through
    // the storm tracks, which stretches features along the flow. The offset
    // returns to zero at the pole, so the pole stays a single point; squeezing
    // global z instead stacks the cloud into rings around it.
    float al = abs(ll.x);
    float latS = ll.x + sign(ll.x) * 0.32 * smoothstep(0.45, 0.95, al)
                                          * (1.0 - smoothstep(1.00, 1.5708, al));
    vec3 p = vec3(cos(latS) * cos(ll.y), cos(latS) * sin(ll.y), sin(latS)) * 3.0;
    // The trade winds streak tropical cloud east-west as well. Near the
    // equator lines of constant z are close to great circles, so squeezing z
    // there gives zonal streaks; it fades out by ~25 degrees, well before
    // the latitudes where the same squeeze would stack rings round the pole.
    float tropZ = 1.0 - smoothstep(0.30, 0.45, abs(ll.x));
    p.z *= mix(1.0, 1.8, tropZ);

    p += gSeed;
    // Slow formation and decay, on top of the phase cross-fade.
    p += vec3(uCloudT * 3.0e-6);
    // one cheap warp octave for wispy edges instead of round blobs
    p += 0.22 * (noise(p * 2.1) - 0.5);
    float n = fbmR(p);
    return n + boost;
}

// Two-phase advection. Advecting one pattern forever lets the latitude bands
// shear past each other without limit, winding the cloud into ever finer
// streaks - after a few weeks of sim time the whole planet is concentric
// stripes. Instead two independent weather states each advect for at most
// PHASE_S and then restart with a fresh seed, offset half a cycle, and are
// cross-faded so that each is invisible at the moment it restarts. The blend
// preserves variance, so mid-fade the sky keeps its contrast instead of
// washing out into an average.
const float PHASE_S = 172800.0;                  // 2 days
float cloudAt(vec3 dirBody){
    float ph = uCloudT / PHASE_S;
    float fa = fract(ph),       ea = floor(ph);
    float fb = fract(ph + 0.5), eb = floor(ph + 0.5);
    float wa = 1.0 - abs(2.0 * fa - 1.0);        // 0 at A's restart
    float wb = 1.0 - wa;                         // 0 at B's restart

    gSeed = uCloudSeed + 97.0 * fract(vec3(ea * 0.6180339, ea * 0.4142136, ea * 0.7320508));
    float na = cloudPhase(dirBody, fa * PHASE_S);
    gSeed = uCloudSeed + 97.0 * fract(vec3(eb * 0.6180339 + 0.5, eb * 0.4142136 + 0.25,
                                           eb * 0.7320508 + 0.75));
    float nb = cloudPhase(dirBody, fb * PHASE_S);

    const float MEAN = 0.49;
    float n = MEAN + (wa * (na - MEAN) + wb * (nb - MEAN)) / sqrt(wa * wa + wb * wb);

    float lat = asin(clamp(dirBody.z, -1.0, 1.0));
    // 66% global cover, most of it thin rather than solid, as on Earth.
    return smoothstep(0.36, 0.70, n + climateBias(degrees(lat)));
}

)";

// Stellar evolution in Gyr units; mirrors stellar.cpp.
inline const std::string evolution = R"(
float lifeMS(float M) { return 10.0 * pow(max(M, 0.08), -2.5) + 0.003; }
float giantDur(float M) { return M < 0.5 ? 0.0 : (M < 8.0 ? 0.2 : 0.12) * lifeMS(M); }
float zamsL(float M) {
    if (M < 0.43) return 0.23 * pow(M, 2.3);
    if (M < 2.0) return 0.75 * pow(M, 4.0);
    if (M < 55.0) return 1.05 * pow(M, 3.5);
    return 24000.0 * M;
}
float zamsR(float M) { return M < 1.0 ? 0.89 * pow(M, 0.8) : 0.89 * pow(M, 0.57); }
float tempLR(float L, float R) { return 5778.0 * pow(max(L, 1e-30) / (R * R), 0.25); }
// returns (L [Lsun], T [K], phase)
// showSN: 1 = draw this star's supernova flash, 0 = skip straight to the remnant
vec3 evolveStar(float M, float b0, float tEnd, float regen, float t, float flash, float showSN) {
    float birth = b0;
    if (regen > 0.5 && t >= b0) {
        float P = (lifeMS(M) + giantDur(M)) * 1.05;
        float tt = min(t, tEnd);
        birth = b0 + floor((tt - b0) / P) * P;
    }
    float age = t - birth;
    if (age < 0.0) return vec3(0.0);
    float tms = lifeMS(M), tg = giantDur(M);
    float Lz = zamsL(M), Rz = zamsR(M);
    float Lend = Lz * 1.85, Rend = Rz * 1.4, Tend = tempLR(Lend, Rend);
    float tp = min(0.001, 0.01 * tms);
    if (age < tp) { float f = age / tp; float R = Rz * (3.0 - 2.0 * f), L = Lz * (2.5 - 1.5 * f); return vec3(L, tempLR(L, R), 1.0); }
    if (age < tms) { float f = age / tms; float L = Lz * (1.0 + 0.85 * f), R = Rz * (1.0 + 0.4 * f); return vec3(L, tempLR(L, R), 2.0); }
    float Lpeak = M < 8.0 ? min(2700.0 * pow(M, 1.3), 6e4) : Lend * 2.5;
    float Tpeak = M < 8.0 ? 3200.0 : (M < 40.0 ? 3500.0 : 45000.0);
    if (age < tms + tg) {
        float f2 = (age - tms) / tg;
        if (M < 8.0) return vec3(Lend * pow(Lpeak / Lend, f2 * f2), mix(Tend, Tpeak, smoothstep(0.0, 0.5, f2)), 3.0);
        return vec3(Lend * (1.0 + 1.5 * f2), mix(Tend, Tpeak, smoothstep(0.0, 0.3, f2)), 3.0);
    }
    float tau = age - tms - tg;
    if (M < 8.0) {
        float Mrem = min(0.109 * M + 0.394, 1.35);
        if (tau < 3e-5 && M >= 0.5) return vec3(Lpeak * 0.6, mix(30000.0, 120000.0, tau / 3e-5), 4.0);
        float tc = max(tau - 3e-5, 1e-4);
        float L = min(1e-3 * pow(tc, -1.4), 5.0);
        float R = 0.0125 * pow(0.6 / Mrem, 1.0 / 3.0);
        return vec3(L, tempLR(L, R), 5.0);
    }
    if (tau < flash * 2.0 && showSN > 0.5) return vec3(5e9 * exp(-tau / flash), 15000.0, 6.0);
    if (M < 25.0) return vec3(2e-5, 600000.0, 7.0);
    return vec3(0.0, 0.0, 8.0);
}
)";

// ---------------------------------------------------------------------------- stars (point sprites)
inline const std::string starVS = R"(
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec4 aA;     // procedural: mass, birth0, tEnd, band | direct: L, T, -, -
layout(location = 2) in float aB;    // procedural: regen
uniform vec3 uCamHi, uCamLo;
uniform mat3 uRot;
uniform mat4 uViewProj;
uniform float uT, uFlash, uMagLimit, uPointScale, uMaxPoint, uFadeNear, uLumBoost;
uniform float uSNFraction;   // fraction of supernovae drawn (shrinks at high time rates)
uniform vec3 uSelPos;        // selected procedural star (always shows its supernova)
uniform float uBandR[8];
uniform int uProcedural;
uniform float uExtinction;   // dust opacity scale (0 = no interstellar extinction)
out vec3 vColor;
out float vPeak;    // Gaussian core peak (HDR)
out float vHalo;    // Moffat wing amplitude (HDR)
out float vSpike;   // diffraction spike strength
out float vSize;    // sprite size, px
// Integral of the dust disc density exp(-|z|/h) along the segment a -> b (kpc), times the radial
// profile at the midpoint. Done analytically in z so thin dust layers are never stepped over.
float dustColumn(vec3 a, vec3 b) {
    const float h = 0.08;
    float L = length(b - a);
    vec3 m = 0.5 * (a + b);
    float R = length(m.xy);
    float radial = exp(-R / 3.5) * smoothstep(1.0, 3.0, R);
    float dz = b.z - a.z;
    float vert;
    if (abs(dz) < 1e-4) vert = L * exp(-abs(m.z) / h);
    else {
        float Fa = sign(a.z) * h * (1.0 - exp(-abs(a.z) / h));
        float Fb = sign(b.z) * h * (1.0 - exp(-abs(b.z) / h));
        vert = L / dz * (Fb - Fa);
    }
    return radial * vert;
}
void main() {
    vec3 rel; float L, T, fade = 1.0;
    float tau = 0.0;
    if (uProcedural == 1) {
        rel = uRot * ((aPos - uCamHi) - uCamLo);
        // Per-star, per-generation random pick so a different subset explodes visibly each time.
        float birth = aA.y;
        if (aB > 0.5 && uT >= aA.y) { float P = (lifeMS(aA.x) + giantDur(aA.x)) * 1.05; birth = aA.y + floor((min(uT, aA.z) - aA.y) / P) * P; }
        float pick = fract(hash13(aPos * 0.0137) + birth * 618.034);
        float show = (pick < uSNFraction || distance(aPos, uSelPos) < 0.01) ? 1.0 : 0.0;
        vec3 st = evolveStar(aA.x, aA.y, aA.z, aB, uT, uFlash, show);
        L = st.x * uLumBoost; T = st.y;
        tau = uExtinction * dustColumn((uCamHi + uCamLo) * 0.001, aPos * 0.001);
        float d = length(rel);
        if (aA.w >= 0.0) { float R = uBandR[int(aA.w)]; fade = 1.0 - smoothstep(0.75 * R, R, d); }
        else if (distance(aPos, uSelPos) < 0.01) fade = smoothstep(6e-4, 1e-3, d);   // selected: stays until reached
        else fade = smoothstep(uFadeNear * 0.6, uFadeNear, d);
    } else {
        rel = aPos; L = aA.x; T = aA.y;
    }
    // Direct points with T < 0 are reflecting bodies (planets, moons): colour given explicitly,
    // no diffraction spikes.
    bool reflector = uProcedural == 0 && T < 0.0;
    float d = max(length(rel), 1e-12);
    if (L <= 0.0 || fade <= 0.0) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); gl_PointSize = 0.0; vPeak = vHalo = vSpike = 0.0; vSize = 1.0; vColor = vec3(0); return; }
    float mag = 4.74 - 2.5 * log(L) / log(10.0) + 5.0 * log(d / 10.0) / log(10.0);
    float b = pow(10.0, -0.4 * (mag - uMagLimit)) * fade * exp(-tau);   // 1 = at the magnitude limit
    gl_Position = uViewProj * vec4(rel, 1.0);
    // Point-spread function like a real telescope image: a fixed-width Gaussian core that carries
    // the light (sub-pixel smooth; bright cores saturate and look larger, as on photographs), plus
    // faint Moffat wings whose reach grows with brightness.
    // Displays have limited dynamic range: the core is capped (it is saturated white anyway) and
    // the wings grow only with sqrt(brightness), so very bright objects do not flood the screen.
    vPeak = min(0.05 * b, 40.0);
    vHalo = min(0.0015 * sqrt(b) * min(b, 1.0), 20.0);
    float wing = 1.2 * sqrt(max(pow(vHalo / 0.002, 2.0 / 3.0) - 1.0, 0.0));   // px where wings fade out
    float rad = max(2.5, wing);
    vSize = min(2.0 * rad + 2.0, uMaxPoint);
    gl_PointSize = vSize * uPointScale;
    vSpike = reflector ? 0.0 : min(smoothstep(80.0, 3000.0, b) * 0.0004 * b, 2.0);
    vec3 c;
    if (reflector) c = vec3(aA.z, aA.w, aB);
    else {
        c = blackbody(T);
        c /= max(max(c.r, c.g), max(c.b, 1e-3));
        c *= exp(-tau * vec3(-0.25, 0.0, 0.35));   // reddening: dust dims blue light more than red
    }
    c /= max(max(c.r, c.g), max(c.b, 1e-3));
    // The eye sees colour only in bright points: near the visibility limit a star keeps ~15% of
    // its colour, reaching full colour ~7.5 magnitudes brighter, i.e. around the first-magnitude
    // stars at the default limit (Betelgeuse orange, Rigel blue-white, the faint field near white).
    float sat = mix(0.15, 1.0, smoothstep(0.3, 3.0, log(max(b, 1e-6)) / log(10.0)));
    c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, sat);
    vColor = c / max(max(c.r, c.g), max(c.b, 1e-3));
    if (vPeak < 0.0012) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); gl_PointSize = 0.0; }
}
)";
inline const std::string starFS = R"(
in vec3 vColor;
in float vPeak, vHalo, vSpike, vSize;
out vec4 frag;
// Glare style for bright stars:
// 0 soft round glow, 1 four diffraction spikes, 2 six spikes (JWST), 3 camera-lens sunstar,
// 4 human-eye glare (fine radial streaks), 5 Airy diffraction rings.
uniform int uGlareStyle;
uniform float uTime;
const float PI = 3.14159265;
float hash11(float x) { return fract(sin(x * 127.1) * 43758.5453); }
// a thin line through the centre at angle a: Gaussian across, exponential fall-off along
float line(vec2 p, float a, float width, float len) {
    vec2 d = vec2(cos(a), sin(a));
    float along = abs(dot(p, d));
    float across = abs(dot(p, vec2(-d.y, d.x)));
    return exp(-across * across / (width * width)) * exp(-along / len);
}
void main() {
    vec2 p = (gl_PointCoord - 0.5) * vSize;     // offset from the star centre, in pixels
    float r2 = dot(p, p);
    float r = sqrt(r2);
    float edge = 1.0 - smoothstep(0.38 * vSize, 0.5 * vSize, r);   // no square sprite edges
    float core = vPeak * exp(-r2 / (2.0 * 0.65 * 0.65));
    float halo = vHalo / pow(1.0 + r2 / 1.44, 1.5);
    float len = 0.22 * vSize;
    float g = 0.0;
    if (vSpike > 0.0) {
        if (uGlareStyle == 1) {
            g = line(p, 0.0, 0.5, len) + line(p, 0.5 * PI, 0.5, len);
        } else if (uGlareStyle == 2) {
            g = line(p, 0.5 * PI, 0.5, len) + line(p, PI / 6.0, 0.5, len) + line(p, 5.0 * PI / 6.0, 0.5, len)
              + 0.35 * line(p, 0.0, 0.4, 0.6 * len);
        } else if (uGlareStyle == 3) {
            // 14 short, sharp, tapering points (7 aperture blades)
            const float N = 14.0;
            float a = atan(p.y, p.x) + 0.2;
            float da = (fract(a * N / (2.0 * PI) + 0.5) - 0.5) * (2.0 * PI / N);
            float across = r * abs(sin(da));
            float w = 0.5 * (1.0 - smoothstep(0.0, 0.8 * len, r)) + 0.12;
            g = 2.5 * exp(-across * across / (w * w)) * exp(-r / (0.8 * len));
        } else if (uGlareStyle == 4) {
            // many fine streaks of random length and strength, slowly shimmering
            const float N = 90.0;
            float a = atan(p.y, p.x);
            float bin = floor((a + PI) * N / (2.0 * PI));
            float centre = (bin + 0.5) * 2.0 * PI / N - PI + (hash11(bin) - 0.5) * 0.04;
            float across = r * abs(sin(a - centre));
            float l = len * (0.35 + 1.1 * hash11(bin + 17.0));
            float k = (0.3 + 0.7 * hash11(bin + 41.0)) * (0.8 + 0.2 * sin(uTime * 2.0 + bin));
            g = 0.9 * k * exp(-across * across / 0.12) * exp(-r / l) * smoothstep(0.5, 2.0, r);
        } else if (uGlareStyle == 5) {
            // rings of a circular aperture (Airy pattern), falling off roughly as r^-3
            float ring = 0.5 + 0.5 * cos(r * 2.2 - 1.0);
            // rings only become prominent for the very brightest stars
            g = 0.5 * min(vSpike, 1.0) * ring * ring / (1.0 + r2 * r / 60.0) * smoothstep(1.8, 3.0, r);
        }
    }
    frag = vec4(vColor * (core + (halo + vSpike * g) * edge), 1.0);
}
)";

// ---------------------------------------------------------------------------- galaxies as points
inline const std::string galPointVS = R"(
layout(location = 0) in vec3 aRel;
layout(location = 1) in vec4 aC;   // rgb colour, luminosity (Lsun, already time-scaled)
uniform mat4 uViewProj;
uniform float uMagLimit, uPointScale;
out vec3 vColor;
void main() {
    float d = max(length(aRel), 1.0);
    float mag = 4.74 - 2.5 * log(max(aC.w, 1e-6)) / log(10.0) + 5.0 * log(d / 10.0) / log(10.0);
    float b = pow(10.0, -0.4 * (mag - uMagLimit));
    gl_Position = uViewProj * vec4(aRel, 1.0);
    gl_PointSize = clamp(1.6 * pow(max(b, 1.0), 0.15), 1.6, 3.5) * uPointScale;
    vColor = aC.rgb * min(b, 2.0) * 0.3;
    if (b < 0.01) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); }
}
)";
// Galaxies in the Hubble flow: static buffer, positions/brightness/colour evaluated per frame here.
inline const std::string galHubbleVS = R"(
layout(location = 0) in vec4 aPosLum;   // comoving position (pc, a = 1 today), luminosity (Lsun)
layout(location = 1) in vec4 aInfo;     // radius (pc), formation time (Gyr), sfr type factor, -
uniform mat4 uViewProj;
uniform vec3 uCamHi, uCamLo;
uniform float uA, uT, uEvo, uSFR, uMagLimit, uPointScale, uFocalPx;
out vec3 vColor;
void main() {
    vec3 rel = (aPosLum.xyz * uA - uCamHi) - uCamLo;
    float d = max(length(rel), 1.0);
    float form = smoothstep(aInfo.y, aInfo.y + 1.0, uT);
    float qa = smoothstep(3.0, 8.0, aInfo.x / d * uFocalPx);        // drawn as an image instead
    // In the past the web is compressed by a(t): dim by a^2 so its total brightness (and its
    // structure) stays readable while rewinding instead of saturating into a white ball.
    float L = aPosLum.w * form * uEvo * (1.0 - qa) * min(1.0, uA * uA);
    float mag = 4.74 - 2.5 * log(max(L, 1e-6)) / log(10.0) + 5.0 * log(d / 10.0) / log(10.0);
    float b = pow(10.0, -0.4 * (mag - uMagLimit));
    gl_Position = uViewProj * vec4(rel, 1.0);
    gl_PointSize = clamp(1.6 * pow(max(b, 1.0), 0.15), 1.6, 3.5) * uPointScale;
    vec3 col = mix(vec3(1.0, 0.85, 0.65), vec3(0.65, 0.75, 1.0), clamp(uSFR * aInfo.z * 0.35, 0.0, 0.7));
    vColor = col * min(b, 2.0) * 0.3;
    if (b < 0.01) { gl_Position = vec4(2.0, 2.0, 2.0, 1.0); gl_PointSize = 0.0; }
}
)";

inline const std::string galPointFS = R"(
in vec3 vColor;
out vec4 frag;
void main() {
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(p, p);
    if (r2 > 1.0) discard;
    frag = vec4(vColor * exp(-r2 * 4.0), 1.0);
}
)";

// ---------------------------------------------------------------------------- galaxy impostors
inline const std::string galQuadVS = R"(
layout(location = 0) in vec4 iPos;    // rel xyz, radius
layout(location = 1) in vec4 iU;      // axis u, type
layout(location = 2) in vec4 iV;      // axis v, seed
layout(location = 3) in vec4 iCol;    // rgb, brightness
layout(location = 4) in vec4 iX;      // sfr, mode (0 disc, 1 billboard), alpha, -
uniform mat4 uViewProj;
out vec2 vUV;
flat out vec4 vU; flat out vec4 vV; flat out vec4 vCol; flat out vec4 vX;
void main() {
    vec2 c = vec2((gl_VertexID & 1) == 0 ? -1.0 : 1.0, (gl_VertexID & 2) == 0 ? -1.0 : 1.0);
    vec3 w = iPos.xyz + (iU.xyz * c.x + iV.xyz * c.y) * iPos.w;
    gl_Position = uViewProj * vec4(w, 1.0);
    vUV = c; vU = iU; vV = iV; vCol = iCol; vX = iX;
}
)";
inline const std::string galQuadFS = R"(
in vec2 vUV;
flat in vec4 vU; flat in vec4 vV; flat in vec4 vCol; flat in vec4 vX;
out vec4 frag;
void main() {
    float r = length(vUV);
    if (r > 1.0) discard;
    int type = int(vU.w + 0.5);
    float seed = vV.w;
    float sfr = vX.x;
    vec3 oldC = vec3(1.0, 0.82, 0.62), youngC = vec3(0.55, 0.7, 1.0);
    vec3 col;
    if (vX.y > 0.5) {               // billboard: bulge / elliptical light
        float e = exp(-7.67 * (pow(max(r, 1e-4), 0.25) - 1.0)) * 0.002;
        float halo = exp(-r * 5.0) * 0.6;
        col = oldC * (e + halo) * (type == 4 ? 0.0 : 1.0);
        col *= 1.0 - smoothstep(0.8, 1.0, r);
    } else {
        float ang = atan(vUV.y, vUV.x);
        float disk = exp(-r / 0.22) * (1.0 - smoothstep(0.75, 1.0, r));
        vec3 q = vec3(vUV * 6.0, seed * 7.0);
        float n = fbm(q, 4);
        if (type == 4) {           // irregular
            float blob = smoothstep(0.3, 0.75, fbm(vec3(vUV * 2.5, seed), 4)) * exp(-r * 2.5) * (1.0 - smoothstep(0.4, 1.0, r));
            col = (youngC * sfr * 1.5 + oldC * 0.5) * blob * (0.5 + n);
        } else {
            float nArms = 2.0 + floor(fract(seed * 3.7) * 2.0);
            float pitch = 0.2 + 0.15 * fract(seed * 5.3);
            float ph = nArms * (ang - log(r + 0.03) / tan(pitch) + seed * 6.283);
            float arm = pow(0.5 + 0.5 * cos(ph + 1.2 * (n - 0.5)), 3.0);
            float dust = pow(0.5 + 0.5 * cos(ph - 0.7), 8.0);
            float spiralness = (type <= 1) ? 1.0 : 0.15;
            float bar = 0.0;
            if (type == 1) {
                vec2 b = vec2(cos(seed * 6.283) * vUV.x + sin(seed * 6.283) * vUV.y, -sin(seed * 6.283) * vUV.x + cos(seed * 6.283) * vUV.y);
                bar = exp(-(b.x * b.x / 0.03 + b.y * b.y / 0.002)) * 1.5;
            }
            float young = disk * arm * spiralness * sfr * (0.4 + 1.2 * n) * 1.8;
            float oldL = disk * (0.55 + 0.45 * arm * spiralness) + bar;
            col = oldC * oldL + youngC * young;
            col *= 1.0 - 0.55 * dust * spiralness * smoothstep(0.05, 0.25, r);
            col += oldC * exp(-r * r / 0.006) * 1.5;
        }
    }
    frag = vec4(col * vCol.rgb * vCol.w * vX.z, 1.0);
}
)";

// ---------------------------------------------------------------------------- fullscreen helpers
inline const std::string fullscreenVS = R"(
uniform float uDepth;
out vec2 vNdc;
void main() {
    vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0, (gl_VertexID == 2) ? 3.0 : -1.0);
    vNdc = p;
    gl_Position = vec4(p, uDepth, 1.0);
}
)";

// Raymarched galaxy glow (unresolved starlight + dust), in units of Milky-Way kiloparsecs.
// Volumetric galaxy (raymarched starlight with dust absorption), in units where the Milky Way's
// disc has its real size in kpc; other galaxies are scaled (uScale) and shaped by parameters:
// arms (count, pitch, phase, sharpness, raggedness), disc, bulge, bar, dust lanes, young blue
// star-forming clumps and pink H II regions along the arms, ellipticals and irregulars. The
// Milky Way passes its own exact values, so its glow still matches its procedural stars.
inline const std::string glowFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform vec3 uCam;          // camera in galaxy frame (kpc, scaled)
uniform mat3 uToLocal;      // world dir -> galaxy frame
uniform vec3 uRight, uUp, uFwd;
uniform vec2 uTan;
uniform float uBright, uSFR, uScale, uSeed;
uniform int uSteps;
uniform float uArms, uPitch, uArmPhase, uArmR0, uArmSharp, uRagged;
uniform float uDiskH, uDiskZ, uInnerHole;
uniform float uBulge, uBulgeR, uBulgeQ;
uniform float uBar, uBarAngle, uBarLen;
uniform float uDust, uHII, uMorph, uEllQ, uIrregular;
uniform float uYoungGain;   // weight of young blue light and H II (1 for the Milky Way)
vec2 boxHit(vec3 o, vec3 d, vec3 b) {
    vec3 inv = 1.0 / d;
    vec3 t0 = (-b - o) * inv, t1 = (b - o) * inv;
    vec3 tmin = min(t0, t1), tmax = max(t0, t1);
    return vec2(max(max(tmin.x, tmin.y), max(tmin.z, 0.0)), min(min(tmax.x, tmax.y), tmax.z));
}
void main() {
    vec3 dw = normalize(uFwd + vNdc.x * uTan.x * uRight + vNdc.y * uTan.y * uUp);
    vec3 d = uToLocal * dw;
    vec3 o = uCam;
    float zext = mix(3.0, 14.0, max(uMorph, uIrregular * 0.6));
    vec2 h = boxHit(o, d, vec3(20.0, 20.0, zext));
    if (h.y <= h.x) { frag = vec4(0.0); return; }
    int N = uSteps;
    float ds = (h.y - h.x) / float(N);
    float jitter = hash13(vec3(gl_FragCoord.xy, uSeed));
    vec3 acc = vec3(0.0);
    float tau = 0.0;
    float ca = cos(uBarAngle), sa = sin(uBarAngle);
    vec3 sd = vec3(uSeed * 0.731, uSeed * 0.317, uSeed * 0.913);
    float tanP = tan(uPitch);
    bool noisy = uRagged > 0.01 || uHII > 0.01 || uIrregular > 0.01;
    for (int i = 0; i < N; ++i) {
        vec3 p = o + d * (h.x + (float(i) + jitter) * ds);
        float R = length(p.xy);
        float az = abs(p.z);
        float phi = atan(p.y, p.x);
        // spiral arms: logarithmic, broken up and wiggled by noise for flocculent galaxies
        float n1 = 0.5, n2 = 0.5, n3 = 0.0;
        // noise only where the disc (or an irregular's body) has density worth detailing
        bool detail = noisy && (az < 4.0 * uDiskZ || uIrregular > 0.01) && R < 18.0;
        if (detail) {
            n1 = fbm(vec3(p.xy * 0.35, 0.0) + sd, 3);
            n2 = fbm(p * vec3(0.9, 0.9, 1.5) + sd + 3.1, 3);
        }
        float ph = uArms * (phi - log(max(R, 0.2) / uArmR0) / tanP - uArmPhase) + uRagged * 7.0 * (n1 - 0.5);
        float arm = uArms > 0.0 ? pow(0.5 + 0.5 * cos(ph), uArmSharp) : 0.0;
        arm *= mix(1.0, smoothstep(0.32, 0.62, n2), uRagged * 0.85);
        float armDust = uArms > 0.0 ? pow(0.5 + 0.5 * cos(ph - 0.55), uArmSharp + 2.0) : 0.3;   // inner edges
        float inner = mix(1.0, smoothstep(0.55 * uDiskH, 1.15 * uDiskH, R) * 0.7 + 0.3, uInnerHole);
        float disk = exp(-R / uDiskH) * exp(-az / uDiskZ) * inner * (0.45 + 1.3 * arm);
        float clumps = detail ? 0.3 + 1.7 * smoothstep(0.3, 0.7, n2) : 1.0;
        float young = exp(-R / (1.35 * uDiskH)) * exp(-az / (0.3 * uDiskZ)) * arm * arm * uSFR * 2.5
                    * smoothstep(0.75 * uDiskH, 1.5 * uDiskH, R) * clumps;
        // H II regions: compact pink knots along the arms where stars are forming now
        float hii = 0.0;
        if (uHII > 0.01 && detail && arm > 0.03) {
            n3 = fbm(p * 3.2 + sd * 1.7 + 7.0, 3);
            hii = smoothstep(0.53, 0.66, n3) * arm * exp(-az / (0.25 * uDiskZ)) * exp(-R / (1.5 * uDiskH)) * uSFR * uHII * 6.0;
        }
        float thick = 0.12 * exp(-R / (0.77 * uDiskH)) * exp(-az / (3.0 * uDiskZ));
        vec2 q = vec2(ca * p.x + sa * p.y, -sa * p.x + ca * p.y);
        float bar = uBar * exp(-0.5 * (q.x * q.x / (uBarLen * uBarLen) + q.y * q.y / (0.14 * uBarLen * uBarLen) + p.z * p.z / 0.2));
        float bulge = uBulge * exp(-length(vec3(p.xy, p.z / uBulgeQ)) / uBulgeR);
        float ell = 7.2 * exp(-pow(length(vec3(p.xy, p.z / uEllQ)) / 0.8, 0.5) * 3.0);
        float irr = 0.0;
        if (uIrregular > 0.01) irr = 2.0 * exp(-length(vec3(p.xy, p.z * 1.6)) / 3.0) * smoothstep(0.35, 0.7, n2);
        float oldL = mix(disk + thick + bar + bulge, ell, uMorph) * (1.0 - uIrregular) + irr * 0.5;
        float yL = (young * (1.0 - uMorph) + irr * uSFR) * 1.0;
        float dust = exp(-R / (1.35 * uDiskH)) * exp(-az / (0.27 * uDiskZ)) * (0.4 + 1.6 * armDust)
                   * uDust * (1.0 - uMorph) * smoothstep(0.4 * uDiskH, 1.1 * uDiskH, R) * (detail ? 0.5 + n1 : 1.0);
        float edge = (1.0 - smoothstep(13.0, 19.5, max(abs(p.x), abs(p.y)))) * (1.0 - smoothstep(zext * 0.5, zext * 0.97, az));
        float att = exp(-tau);
        acc += (vec3(1.0, 0.80, 0.58) * oldL + (vec3(0.55, 0.7, 1.0) * yL + vec3(1.0, 0.32, 0.55) * hii) * uYoungGain) * edge * att * ds;
        tau += dust * ds * 1.6;
    }
    frag = vec4(acc * uBright * uScale, 1.0);
}
)";

inline const std::string compositeFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uTex;
uniform float uGain, uGamma;
void main() { frag = vec4(pow(max(texture(uTex, vNdc * 0.5 + 0.5).rgb, vec3(0.0)), vec3(uGamma)) * uGain, 1.0); }
)";

// Early-universe plasma and cosmic microwave background
inline const std::string backgroundFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform vec3 uRight, uUp, uFwd;
uniform vec2 uTan;
uniform float uTempK, uOpaque, uGlow, uLogT;
void main() {
    vec3 d = normalize(uFwd + vNdc.x * uTan.x * uRight + vNdc.y * uTan.y * uUp);
    float n = fbm(d * 6.0 + vec3(uLogT * 0.0), 5) - 0.5;
    float n2 = fbm(d * 23.0, 3) - 0.5;
    vec3 c = blackbody(uTempK);
    c /= max(max(c.r, c.g), c.b);
    float plasma = uOpaque * (3.0 + 0.6 * n + 0.2 * n2);
    float cmb = (1.0 - uOpaque) * uGlow * (1.0 + 1.2 * n + 0.4 * n2);
    frag = vec4(c * (plasma + cmb), 1.0);
}
)";

// Shared by both tonemap variants: bloom mix and (auto) exposure.
inline const std::string tonemapCommon = R"(
uniform sampler2D uBloom;
uniform sampler2D uAutoExp;     // 1x1, adapted exposure multiplier
uniform float uBloomStrength;   // 0 = no bloom
uniform float uUseAutoExp;
uniform float uExposure;
float exposureNow() { return uExposure * mix(1.0, texture(uAutoExp, vec2(0.5)).r, uUseAutoExp); }
vec3 withBloom(vec3 hdr, vec2 uv) { return mix(hdr, texture(uBloom, uv).rgb, uBloomStrength); }
)";

inline const std::string tonemapFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uTex;
void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 h = withBloom(texture(uTex, uv).rgb, uv) * exposureNow();
    vec3 c = 1.0 - exp(-h);
    c = pow(c, vec3(1.0 / 2.2));
    frag = vec4(c, 1.0);
}
)";

// Resolve a multisampled HDR buffer: tonemap every sample, then average. Averaging after
// tonemapping keeps the edges of very bright objects (stars, the Sun) smooth.
inline const std::string tonemapMSFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2DMS uTexMS;
uniform int uSamples;
uniform vec2 uInvRes;
void main() {
    ivec2 p = ivec2(gl_FragCoord.xy);
    vec2 uv = gl_FragCoord.xy * uInvRes;
    float e = exposureNow();
    vec3 acc = vec3(0.0);
    for (int i = 0; i < uSamples; ++i) acc += 1.0 - exp(-withBloom(texelFetch(uTexMS, p, i).rgb, uv) * e);
    frag = vec4(pow(acc / float(uSamples), vec3(1.0 / 2.2)), 1.0);
}
)";

// ---------------------------------------------------------------------------- bloom & exposure
// Physically based bloom (as in Jimenez, "Next generation post processing in Call of Duty: AW"):
// 13-tap downsample chain, then 3x3 tent upsample accumulated back up the chain.
inline const std::string bloomDownFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uSrc;
uniform vec2 uSrcTexel;
uniform int uKaris;      // first pass: Karis average to suppress single-pixel fireflies (stars)
float luma(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 tap(vec2 uv) { return min(texture(uSrc, uv).rgb, vec3(1e4)); }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5, t = uSrcTexel;
    vec3 a = tap(uv + t * vec2(-2, 2)), b = tap(uv + t * vec2(0, 2)), c = tap(uv + t * vec2(2, 2));
    vec3 d = tap(uv + t * vec2(-2, 0)), e = tap(uv), f = tap(uv + t * vec2(2, 0));
    vec3 g = tap(uv + t * vec2(-2, -2)), h = tap(uv + t * vec2(0, -2)), i = tap(uv + t * vec2(2, -2));
    vec3 j = tap(uv + t * vec2(-1, 1)), k = tap(uv + t * vec2(1, 1)), l = tap(uv + t * vec2(-1, -1)), m = tap(uv + t * vec2(1, -1));
    vec3 res;
    if (uKaris == 1) {
        vec3 g0 = (a + b + d + e) * 0.25, g1 = (b + c + e + f) * 0.25, g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25, g4 = (j + k + l + m) * 0.25;
        float w0 = 0.125 / (1.0 + luma(g0)), w1 = 0.125 / (1.0 + luma(g1)), w2 = 0.125 / (1.0 + luma(g2));
        float w3 = 0.125 / (1.0 + luma(g3)), w4 = 0.5 / (1.0 + luma(g4));
        res = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);
    } else {
        res = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    frag = vec4(res, 1.0);
}
)";
inline const std::string bloomUpFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uSrc;
uniform vec2 uSrcTexel;
void main() {
    vec2 uv = vNdc * 0.5 + 0.5, t = uSrcTexel;
    vec3 s = texture(uSrc, uv).rgb * 4.0;
    s += (texture(uSrc, uv + t * vec2(0, 1)).rgb + texture(uSrc, uv + t * vec2(0, -1)).rgb +
          texture(uSrc, uv + t * vec2(1, 0)).rgb + texture(uSrc, uv + t * vec2(-1, 0)).rgb) * 2.0;
    s += texture(uSrc, uv + t * vec2(1, 1)).rgb + texture(uSrc, uv + t * vec2(-1, 1)).rgb +
         texture(uSrc, uv + t * vec2(1, -1)).rgb + texture(uSrc, uv + t * vec2(-1, -1)).rgb;
    frag = vec4(s / 16.0, 1.0);
}
)";
inline const std::string luminanceFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uSrc;
void main() { frag = vec4(dot(texture(uSrc, vNdc * 0.5 + 0.5).rgb, vec3(0.2126, 0.7152, 0.0722)), 0.0, 0.0, 1.0); }
)";
// Eye adaptation: average scene luminance -> target exposure, eased over time.
inline const std::string adaptFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uLum;
uniform sampler2D uPrev;
uniform float uLod, uDt, uKey, uMinExp, uMaxExp, uSpeed;
uniform int uReset;
void main() {
    float avg = textureLod(uLum, vec2(0.5), uLod).r;
    float target = clamp(sqrt(uKey / max(avg, 1e-6)), uMinExp, uMaxExp);
    float prev = texture(uPrev, vec2(0.5)).r;
    float e = uReset == 1 ? target : mix(prev, target, 1.0 - exp(-uDt * uSpeed));
    frag = vec4(e, 0.0, 0.0, 1.0);
}
)";

// FXAA (after Timothy Lottes' public-domain FXAA 3.11 "PC console" variant), on the LDR image.
inline const std::string fxaaFS = R"(
in vec2 vNdc;
out vec4 frag;
uniform sampler2D uTex;
uniform vec2 uInvRes;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec2 uv = vNdc * 0.5 + 0.5;
    vec3 rgbNW = texture(uTex, uv + vec2(-1.0, -1.0) * uInvRes).rgb;
    vec3 rgbNE = texture(uTex, uv + vec2( 1.0, -1.0) * uInvRes).rgb;
    vec3 rgbSW = texture(uTex, uv + vec2(-1.0,  1.0) * uInvRes).rgb;
    vec3 rgbSE = texture(uTex, uv + vec2( 1.0,  1.0) * uInvRes).rgb;
    vec3 rgbM  = texture(uTex, uv).rgb;
    float lNW = luma(rgbNW), lNE = luma(rgbNE), lSW = luma(rgbSW), lSE = luma(rgbSE), lM = luma(rgbM);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin < max(0.0312, lMax * 0.125)) { frag = vec4(rgbM, 1.0); return; }   // no edge
    vec2 dir = vec2(-((lNW + lNE) - (lSW + lSE)), ((lNW + lSW) - (lNE + lSE)));
    float reduce = max((lNW + lNE + lSW + lSE) * (0.25 / 8.0), 1.0 / 128.0);
    float rcpMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + reduce);
    dir = clamp(dir * rcpMin, vec2(-8.0), vec2(8.0)) * uInvRes;
    vec3 rgbA = 0.5 * (texture(uTex, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uTex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 rgbB = rgbA * 0.5 + 0.25 * (texture(uTex, uv - dir * 0.5).rgb + texture(uTex, uv + dir * 0.5).rgb);
    float lB = luma(rgbB);
    frag = vec4((lB < lMin || lB > lMax) ? rgbA : rgbB, 1.0);
}
)";

// ---------------------------------------------------------------------------- planets and stars as spheres
inline const std::string sphereVS = R"(
layout(location = 0) in vec3 aPos;
uniform vec3 uCenter;
uniform float uRadius;
uniform mat3 uSpin;
uniform mat4 uViewProj;
out vec3 vLocal;
out vec3 vN;
out vec3 vRel;
void main() {
    vec3 n = uSpin * aPos;
    vec3 w = uCenter + uRadius * n;
    gl_Position = uViewProj * vec4(w, 1.0);
    vLocal = aPos; vN = n; vRel = w;
}
)";

inline const std::string planetFS = R"(
in vec3 vLocal;
in vec3 vN;
in vec3 vRel;
out vec4 frag;
uniform int uType;
uniform vec3 uCol0, uCol1, uCol2, uAtm, uLightDir, uLightCol;
uniform float uSeed, uTeq, uHasAtm, uTime, uAmbient;
// real surface maps (Solar System bodies)
uniform int uTexMode;               // 0 procedural, 1 textured
uniform sampler2D uDayTex, uNightTex, uRingTex, uSpecTex, uNormTex;
uniform float uHasNight, uCityLights;
// Earth (from apsides): ocean mask, normal-map relief, procedural weather
uniform int uWeather;               // 1 = Earth: cloud shadows, ocean model, lights under cloud
uniform float uHasSpec, uHasNorm, uNormStr, uNormY;
uniform mat3 uToBody;               // world -> body-fixed
uniform float uCloudH;              // cloud-deck height in planet radii
// shadows: eclipsing bodies (camera-relative centre, radius) and the planet's own rings
uniform vec4 uOcc[4];
uniform int uNumOcc;
uniform float uSunAngR;             // angular radius of the star seen from this body (rad)
uniform vec3 uCenter;
uniform float uRingIn, uRingOut;    // 0 = no rings
uniform vec3 uRingN;
uniform int uRingHasTex;

const float PI = 3.14159265;
// Equirectangular lookup without a seam. u jumps from 1 to 0 at longitude 180, so the GPU's own
// derivative of u (used to pick the mip level) explodes there and leaves a one-pixel line.
// Instead the derivatives are computed analytically from the direction, which is continuous,
// and handed to textureGrad: every pixel on either side of the seam agrees on the mip level.
vec2 gDx, gDy;
vec2 sphereUV(vec3 n) {
    float u = fract(atan(n.y, n.x) / (2.0 * PI) + 0.5);
    float v = 0.5 - asin(clamp(n.z, -1.0, 1.0)) / PI;
    vec3 nx = dFdx(n), ny = dFdy(n);
    float ku = 1.0 / (2.0 * PI * max(n.x * n.x + n.y * n.y, 1e-6));     // d(lon)/2pi
    float kv = -1.0 / (PI * sqrt(max(1.0 - n.z * n.z, 1e-6)));          // d(lat)/pi, v grows south
    gDx = vec2((n.x * nx.y - n.y * nx.x) * ku, nx.z * kv);
    gDy = vec2((n.x * ny.y - n.y * ny.x) * ku, ny.z * kv);
    return vec2(u, v);
}
vec4 sphereTex(sampler2D s, vec2 uv) { return textureGrad(s, uv, gDx, gDy); }
float shadowFactor(vec3 P) {
    float f = 1.0;
    for (int i = 0; i < 4; ++i) {
        if (i >= uNumOcc) break;
        vec3 c = uOcc[i].xyz - P;
        float t = dot(c, uLightDir);
        if (t <= 0.0) continue;
        float d = length(c - uLightDir * t);
        float r = uOcc[i].w, w = max(t * uSunAngR, r * 1e-3);   // penumbra half-width
        float cover = clamp((r * r) / (w * w), 0.0, 1.0);        // < 1: annular (body smaller than the star)
        f *= 1.0 - cover * (1.0 - smoothstep(r - w, r + w, d));
    }
    if (uRingOut > 0.0) {
        float den = dot(uLightDir, uRingN);
        if (abs(den) > 1e-4) {
            float t = dot(uCenter - P, uRingN) / den;
            if (t > 0.0) {
                float r = length(P + uLightDir * t - uCenter);
                if (r > uRingIn && r < uRingOut) {
                    float x = (r - uRingIn) / (uRingOut - uRingIn);
                    float a = uRingHasTex == 1 ? texture(uRingTex, vec2(x, 0.5)).a : 0.6;
                    f *= 1.0 - 0.85 * a;
                }
            }
        }
    }
    return f;
}
void main() {
    vec3 N = normalize(vN);
    vec3 nl = normalize(vLocal);
    vec3 P = nl + vec3(uSeed * 13.1, uSeed * 7.7, uSeed * 3.3);
    vec3 V = normalize(-vRel);
    float lat = vLocal.z;
    vec3 base;
    vec3 emit = vec3(0.0);
    float spec = 0.0;
    float cloud = 0.0;
    float water = 0.0;
    float boil = smoothstep(340.0, 520.0, uTeq);
    float melt = smoothstep(850.0, 1400.0, uTeq);
    float frozen = 1.0 - smoothstep(200.0, 265.0, uTeq);
    float ndl = dot(N, uLightDir);
    if (uTexMode == 1) {
        vec2 uv = sphereUV(nl);
        // Relief (apsides): tilt the shading normal by the normal map in an east/north/up frame;
        // uNormY says which way the map's green channel points.
        if (uHasNorm > 0.5) {
            vec3 nm = sphereTex(uNormTex, uv).xyz * 2.0 - 1.0;
            vec3 east = normalize(cross(vec3(0.0, 0.0, 1.0), nl));
            vec3 north = cross(nl, east);
            vec3 tilted = normalize(east * (nm.x * uNormStr) + north * (nm.y * uNormStr * uNormY) + nl * max(nm.z, 0.05));
            N = normalize(transpose(uToBody) * tilted);
            ndl = dot(N, uLightDir);
        }
        base = sphereTex(uDayTex, uv).rgb;
        if (uWeather == 1) {
            // Where the surface is wet: the authored specular map knows lakes and inland seas.
            // It marks the frozen Arctic as water too, so damp it wherever the daymap is white.
            water = uHasSpec > 0.5 ? sphereTex(uSpecTex, uv).r : smoothstep(0.02, 0.13, base.b - max(base.r, base.g));
            water *= 1.0 - 0.90 * smoothstep(0.55, 0.78, min(base.r, min(base.g, base.b)));
            // far future: the seas boil away; a dim young Sun could freeze them
            base = mix(base, vec3(0.45, 0.33, 0.22), boil * water);
            base = mix(base, vec3(0.9, 0.93, 0.97), frozen * 0.85);
            water *= (1.0 - boil) * (1.0 - frozen);
            // The cloud deck is its own shell; the ground gets its shadow: step up to cloud height
            // along the sun ray. On the night side look straight up instead (blocks city lights).
            vec3 Lb = normalize(uToBody * uLightDir);
            float ct = dot(nl, Lb);
            vec3 upC = normalize(nl + Lb * (uCloudH / max(ct, 0.18)));
            cloud = cloudAt(ct > 0.02 ? upC : nl) * (1.0 - 0.8 * boil);
        }
        if (uHasNight > 0.5) {
            // City lights (apsides): cut away the map's dark base with a threshold on luminance,
            // keep the lamps linear and their hue intact, dim them under cloud.
            float night = smoothstep(0.12, -0.18, ndl);
            vec3 nt = sphereTex(uNightTex, uv).rgb;
            float lum = dot(nt, vec3(0.2126, 0.7152, 0.0722));
            float gain = smoothstep(0.05, 0.24, lum) * 2.6;
            emit += nt * gain * night * (1.0 - cloud * 0.85) * uCityLights * (1.0 - boil);
        }
        float h = fbm(P * 2.5, 4);
        float cr = 1.0 - smoothstep(0.0, 0.05, abs(h - 0.5));
        emit += blackbody(max(uTeq, 1000.0)) * melt * (0.3 + 2.0 * cr);
        base = mix(base, vec3(0.08, 0.06, 0.05), melt * 0.8);
    } else if (uType == 7 || uType == 8 || uType == 9) {       // giant planets: bands
        float warp = fbm(P * 3.0, 4);
        float band = sin(lat * (uType == 8 ? 10.0 : 22.0) + warp * 3.0 + uSeed * 10.0);
        float fine = fbm(vec3(lat * 40.0, P.x * 2.0, P.y * 2.0), 3);
        base = mix(uCol0, uCol1, 0.5 + 0.5 * band);
        base = mix(base, uCol2, smoothstep(0.55, 0.8, fine) * (uType == 8 ? 0.3 : 0.6));
        if (uType == 9) emit = blackbody(uTeq) * smoothstep(900.0, 2000.0, uTeq) * 0.6;
    } else if (uType == 6 || uType == 10) {              // thick clouds / haze
        float c = fbm(P * 2.0 + vec3(lat * 4.0, 0.0, uTime * 0.01), 5);
        base = mix(uCol1, uCol2, c);
    } else {
        float h = fbm(P * 2.5, 6);
        float detail = fbm(P * 18.0, 4);
        if (uType == 2 || uType == 3) {                  // terran / ocean
            float sea = uType == 3 ? 0.62 : 0.5;
            float land = smoothstep(sea, sea + 0.02, h);
            vec3 ground = mix(uCol1, uCol2, smoothstep(0.3, 0.7, detail + abs(lat) * 0.3));
            vec3 ocean = uCol0 * (0.7 + 0.6 * h);
            ocean = mix(ocean, mix(uCol2, vec3(0.45, 0.35, 0.25), 0.5), boil);   // boiled-off seas
            ground = mix(ground, vec3(0.5, 0.35, 0.22), boil);
            base = mix(ocean, ground, land);
            spec = (1.0 - land) * (1.0 - boil) * (1.0 - frozen);
            float ice = smoothstep(0.75, 0.85, abs(lat) + 0.1 * detail) + frozen;
            base = mix(base, vec3(0.92, 0.95, 1.0), clamp(ice, 0.0, 1.0) * (1.0 - boil));
            float cl = smoothstep(0.5, 0.75, fbm(P * 4.0 + vec3(uTime * 0.02, 0.0, 0.0), 5)) * (1.0 - boil * 0.7);
            base = mix(base, vec3(1.0), cl * 0.85);
            spec *= 1.0 - cl;
        } else if (uType == 4) {                         // ice
            float cracks = 1.0 - smoothstep(0.0, 0.04, abs(fbm(P * 6.0, 4) - 0.5));
            base = mix(uCol0, uCol1, cracks * 0.8) * (0.85 + 0.3 * detail);
        } else if (uType == 5) {                         // lava
            float cr = 1.0 - smoothstep(0.0, 0.06, abs(h - 0.5));
            base = mix(uCol0, uCol1, detail);
            emit = uCol2 * cr * 3.0 + blackbody(max(uTeq, 1200.0)) * cr * 2.0;
        } else {                                         // rocky / desert
            float crater = smoothstep(0.62, 0.7, fbm(P * 9.0, 3));
            base = mix(uCol1, uCol0, smoothstep(0.3, 0.7, h));
            base = mix(base, uCol2, smoothstep(0.55, 0.8, detail) * 0.5);
            base *= 1.0 - crater * 0.25;
            if (uType == 1) base = mix(base, vec3(0.95), smoothstep(0.88, 0.95, abs(lat)) * (1.0 - boil));
        }
        if (uType <= 5 || uType == 10) {
            float cr = 1.0 - smoothstep(0.0, 0.05, abs(h - 0.5));
            emit += blackbody(max(uTeq, 1000.0)) * melt * (0.3 + 2.0 * cr);
            base = mix(base, vec3(0.08, 0.06, 0.05), melt * 0.8);
        }
    }
    float sh = shadowFactor(vRel);
    float diff = smoothstep(-0.05, 0.25, ndl) * max(ndl, 0.0) * 0.9 + smoothstep(-0.1, 0.1, ndl) * 0.1;
    vec3 Hh = normalize(uLightDir + V);
    vec3 col = base * uLightCol * diff * sh * (1.0 - 0.62 * cloud) + base * uAmbient;
    if (uWeather == 1) {
        // Water is not plastic (apsides): dark body (~6% albedo; the blue from orbit is the air in
        // front, which the atmosphere pass adds), Cox-Munk sunglint whose width follows a patchy
        // wind, and Fresnel sky reflection towards grazing angles.
        float wet = water * (1.0 - cloud);
        float sunUp = smoothstep(-0.02, 0.10, ndl);
        float ndv = max(dot(N, V), 0.0);
        vec3 deep = mix(base * 0.42, vec3(0.010, 0.035, 0.075), 0.35);
        col = mix(col, deep * uLightCol * diff * sh + deep * uAmbient, wet);
        float wind = 3.0 + 9.0 * noise(nl * 9.0 + uCloudSeed * 0.1);   // m/s
        float sig2 = 0.003 + 0.00512 * wind;
        float ch = max(dot(N, Hh), 1e-3);
        float tan2 = (1.0 - ch * ch) / (ch * ch);
        float slope = exp(-tan2 / sig2) / (3.14159265 * sig2 * ch * ch * ch * ch);
        float vh = max(dot(V, Hh), 0.0);
        // pow() of a negative base is NaN on the GPU, and a dot product of unit vectors can round
        // to just over 1: clamp, or a single NaN pixel blooms into a bright flash.
        float F = 0.02 + 0.98 * pow(clamp(1.0 - vh, 0.0, 1.0), 5.0);
        float glint = F * slope / (4.0 * max(ndv, 0.05)) * max(ndl, 0.0);
        col += uLightCol * sh * vec3(1.0, 0.96, 0.88) * glint * 4.5 * wet * sunUp;
        float Fv = 0.02 + 0.98 * pow(clamp(1.0 - ndv, 0.0, 1.0), 5.0);
        col += uLightCol * sh * vec3(0.32, 0.45, 0.62) * Fv * 0.55 * wet * sunUp;
    } else {
        col += uLightCol * sh * spec * pow(max(dot(N, Hh), 0.0), 60.0) * 0.6 * step(0.0, ndl);
    }
    if (uHasAtm > 0.5) {
        float fres = pow(clamp(1.0 - dot(N, V), 0.0, 1.0), 3.0);
        col += uAtm * uLightCol * fres * smoothstep(-0.3, 0.4, ndl) * 0.9 * sh;
    }
    col += emit;
    frag = vec4(col, 1.0);
}
)";

inline const std::string starSurfaceFS = R"(
in vec3 vLocal;
in vec3 vN;
in vec3 vRel;
out vec4 frag;
uniform vec3 uColor;
uniform float uIntensity, uTime, uSeed;
uniform int uTexMode;
uniform sampler2D uTex;
const float PI = 3.14159265;
void main() {
    vec3 N = normalize(vN);
    vec3 V = normalize(-vRel);
    float mu = max(dot(N, V), 0.0);
    // Limb darkening is stronger in blue than in red, so the edge is darker and warmer, as on
    // the real Sun (approximate power-law fits per channel).
    vec3 limb = vec3(0.30 + 0.70 * pow(mu, 0.45), 0.22 + 0.78 * pow(mu, 0.55), 0.14 + 0.86 * pow(mu, 0.75));
    vec3 nl = normalize(vLocal);
    float g = fbm(nl * 40.0 + vec3(uTime * 0.05, uSeed, 0.0), 4);
    float pattern;
    if (uTexMode == 1) {
        // same seam-free lookup as the planet shader (analytic derivatives + textureGrad)
        vec2 uv = vec2(fract(atan(nl.y, nl.x) / (2.0 * PI) + 0.5), 0.5 - asin(clamp(nl.z, -1.0, 1.0)) / PI);
        vec3 nx = dFdx(nl), ny = dFdy(nl);
        float ku = 1.0 / (2.0 * PI * max(nl.x * nl.x + nl.y * nl.y, 1e-6));
        float kv = -1.0 / (PI * sqrt(max(1.0 - nl.z * nl.z, 1e-6)));
        vec2 dx = vec2((nl.x * nx.y - nl.y * nx.x) * ku, nx.z * kv);
        vec2 dy = vec2((nl.x * ny.y - nl.y * ny.x) * ku, ny.z * kv);
        // Use the map only as a subtle pattern (granulation, faculae), coloured by temperature: its
        // full contrast (half to 1.7x its mean of 0.43) made grey blotches. Keep 30% of it.
        float lum = dot(textureGrad(uTex, uv, dx, dy).rgb, vec3(0.3, 0.5, 0.2)) / 0.43;
        pattern = mix(1.0, lum, 0.3) * (0.95 + 0.1 * g);
    } else {
        float spots = smoothstep(0.72, 0.8, fbm(nl * 4.0 + vec3(uSeed), 4));
        pattern = (0.85 + 0.3 * g) * (1.0 - 0.6 * spots);
    }
    frag = vec4(uColor * limb * pattern * uIntensity, 1.0);
}
)";

// ---------------------------------------------------------------------------- atmospheres
// Single scattering (Rayleigh + Mie) along the view ray through a spherical shell, in units of
// the planet radius. Output: in-scattered light (rgb) and mean transmittance (a), blended as
// dst * a + rgb so the atmosphere both glows and dims what lies behind it.
inline const std::string atmosphereFS = R"(
in vec3 vLocal;
in vec3 vN;
in vec3 vRel;
out vec4 frag;
uniform vec3 uCenter;          // camera-relative planet centre (world units)
uniform float uPlanetR;        // planet radius (world units); uRadius (vertex shader) is the shell
uniform float uTop, uH;        // shell radius and scale height, in planet radii
uniform vec3 uBetaR;           // Rayleigh scattering per planet radius at the surface
uniform float uBetaM;          // Mie (haze/dust) scattering per planet radius at the surface
uniform vec3 uMieCol;
uniform float uG;
uniform vec3 uLightDir, uLightCol;
uniform float uInside;         // 1 if the camera is inside the shell
const float PI = 3.14159265;
vec2 sph(vec3 o, vec3 d, float R) {          // ray-sphere (centred at origin) entry/exit
    float b = dot(o, d), c = dot(o, o) - R * R, h = b * b - c;
    if (h < 0.0) return vec2(1e9, -1e9);
    h = sqrt(h);
    return vec2(-b - h, -b + h);
}
void main() {
    vec3 d = normalize(vRel);
    // Each pixel is shaded once: the renderer culls the shell's far side from outside and its
    // near side from inside. (Guessing the side from the interpolated normal let both sides
    // through at the silhouette, doubling the glow in flickering pixels along the limb.)
    vec3 o = -uCenter / uPlanetR;
    vec2 ta = sph(o, d, uTop);
    if (ta.y <= 0.0 || ta.x > ta.y) discard;
    float t0 = max(ta.x, 0.0), t1 = ta.y;
    vec2 tp = sph(o, d, 1.0);
    if (tp.x > 0.0 && tp.x < t1) t1 = tp.x;          // stop at the ground
    const int N = 16;
    float ds = (t1 - t0) / float(N);
    vec3 L = uLightDir;
    vec3 sumR = vec3(0.0), sumM = vec3(0.0);
    float odCam = 0.0;
    vec3 betaE = uBetaR + vec3(uBetaM * 1.1);
    for (int i = 0; i < N; ++i) {
        vec3 p = o + d * (t0 + (float(i) + 0.5) * ds);
        float hgt = length(p) - 1.0;
        float dens = exp(-hgt / uH) * ds;
        odCam += dens * 0.5;
        // sunlight reaching p: blocked by the planet (soft terminator), dimmed along the way
        vec2 tl = sph(p, L, uTop);
        float lit = 1.0;
        vec2 tg = sph(p, L, 1.0);
        if (tg.x > 0.0) {
            float b = dot(p, L);
            float miss = sqrt(max(dot(p, p) - b * b, 0.0));   // closest approach of the sun ray
            lit = smoothstep(0.985, 1.0, miss);
        }
        float odSun = 0.0;
        float dl = tl.y / 6.0;
        for (int j = 0; j < 6; ++j) {
            vec3 q = p + L * ((float(j) + 0.5) * dl);
            odSun += exp(-(length(q) - 1.0) / uH) * dl;
        }
        vec3 att = exp(-betaE * (odCam + odSun)) * lit;
        sumR += dens * att;
        sumM += dens * att;
        odCam += dens * 0.5;
    }
    float mu = dot(d, L);
    float phR = 3.0 / (16.0 * PI) * (1.0 + mu * mu);
    float g2 = uG * uG;
    float phM = 3.0 / (8.0 * PI) * ((1.0 - g2) * (1.0 + mu * mu)) / ((2.0 + g2) * pow(1.0 + g2 - 2.0 * uG * mu, 1.5));
    // surfaces are shaded as albedo * light (no 1/pi), so scattered radiance gets the same factor pi
    vec3 inscatter = uLightCol * (sumR * uBetaR * phR + sumM * uBetaM * uMieCol * phM) * PI;
    vec3 T = exp(-betaE * odCam);
    frag = vec4(inscatter, dot(T, vec3(1.0 / 3.0)));
}
)";

// ---------------------------------------------------------------------------- stellar corona
// From apsides: a camera-facing glow around a nearby star, so it blooms and throws rays instead
// of ending abruptly at its own limb. Depth-tested at the star's distance, so a planet or moon in
// front hides it (and a total eclipse shows the corona around the Moon). Generalised here to any
// star: tinted by its temperature and scaled by how bright it is from the camera.
inline const std::string coronaVS = R"(
uniform vec3 uCenter, uRight, uUp;
uniform float uHalf;
uniform mat4 uViewProj;
out vec2 vUV;
void main() {
    vec2 c = vec2((gl_VertexID & 1) == 0 ? -1.0 : 1.0, (gl_VertexID & 2) == 0 ? -1.0 : 1.0);
    gl_Position = uViewProj * vec4(uCenter + (uRight * c.x + uUp * c.y) * uHalf, 1.0);
    vUV = c;
}
)";
inline const std::string coronaFS = R"(
in vec2 vUV;
out vec4 frag;
uniform float uTime;
uniform float uDiskFrac;      // where the photosphere ends within the billboard
uniform vec3 uInner, uOuter;  // white-hot near the limb, warmer further out
uniform float uIntensity;
void main() {
    float r = length(vUV);
    if (r > 1.0) discard;
    float x = max(r - uDiskFrac, 0.0) / max(1.0 - uDiskFrac, 1e-3);
    float glow = 0.60 * pow(clamp(1.0 - x, 0.0, 1.0), 2.7) + 0.44 * exp(-x * 3.3);
    float ang = atan(vUV.y, vUV.x);
    // Rays: about a third of apsides' strength and broader (lower powers), so the glow reads as
    // a soft, slightly streaked halo rather than a spiky starburst.
    float rays = 0.08 * pow(max(sin(ang *  9.0 + uTime * 0.05), 0.0), 3.0) * exp(-x * 2.1)
               + 0.05 * pow(max(sin(ang * 17.0 - uTime * 0.031), 0.0), 4.0) * exp(-x * 2.7)
               + 0.03 * pow(max(sin(ang * 29.0 + uTime * 0.019), 0.0), 5.0) * exp(-x * 3.2);
    float a = clamp(glow + rays, 0.0, 1.0);
    vec3 c = mix(uInner, uOuter, pow(x, 0.60));
    frag = vec4(c * a * a * uIntensity, 1.0);   // apsides: (c*a, a) blended SRC_ALPHA, ONE
}
)";

// ---------------------------------------------------------------------------- Earth's cloud deck
// From apsides: a translucent shell ~10 km above the ground (sphereVS, body-fixed vLocal), so it
// has parallax against the surface and stands clear of it at the limb.
inline const std::string cloudFS = R"(
in vec3 vLocal;
in vec3 vN;
in vec3 vRel;
out vec4 frag;
uniform vec3 uLightDir, uLightCol;
uniform float uFade;            // clouds vanish if the oceans boil away
void main() {
    float c = cloudAt(normalize(vLocal)) * uFade;
    if (c < 0.012) discard;
    vec3 n = normalize(vN);
    float ndl = dot(n, uLightDir);
    float wrap = clamp((ndl + 0.05) / 1.05, 0.0, 1.0);
    // no night-side floor: like the ground, the clouds are dark where the Sun does not reach
    float lit = max(ndl, 0.0) * wrap;
    // a cloud seen edge-on is optically thicker: the deck reads as a layer above the limb
    vec3 V = normalize(-vRel);
    float edge = 1.0 + 1.6 * pow(clamp(1.0 - dot(n, V), 0.0, 1.0), 3.0);
    frag = vec4(vec3(1.0, 0.99, 0.98) * uLightCol * lit, clamp(c * 0.90 * edge, 0.0, 1.0));
}
)";

// ---------------------------------------------------------------------------- aurora
// From apsides: an emissive shell from 80 to 400 km, marched with 20 jittered samples. The oval
// sits on the real geomagnetic axis (9.3 deg from the spin axis, towards 72.7 W) at magnetic
// colatitude ~21 deg, curtains drift in magnetic longitude, and the colours are the emission
// lines: N2+ violet (~95 km), O 557.7 nm green (~120 km), O 630 nm red (200-400 km). Washed out
// on the day side. Converted to Deeptime Cosmos's conventions: works in planet radii (o = camera), and
// the body frame has x at Greenwich and y at 90 E (apsides: x at 180, y at 90 W), which flips the
// sign of MAG_AXIS's x and y.
inline const std::string auroraFS = R"(
in vec3 vLocal;
in vec3 vN;
in vec3 vRel;
out vec4 frag;
uniform vec3 uCenter;           // camera-relative planet centre (world units)
uniform float uPlanetR;         // planet radius (world units)
uniform float uRi, uRo;         // shell radii in planet radii
uniform float uKmPerR;          // kilometres per planet radius
uniform vec3 uSunDir;
uniform mat3 uToBody;           // world -> Earth-fixed
uniform float uTime, uIntensity, uInside;
const int SAMPLES = 20;
// Gaussian in (x - m) / w. GLSL leaves pow() undefined for a negative base (NaN on some drivers,
// and one NaN pixel blooms into a flash), so square explicitly.
float gauss(float x, float m, float w) { float u = (x - m) / w; return exp(-u * u); }
const vec3 MAG_AXIS = vec3(0.0481, -0.1543, 0.9869);   // geomagnetic north, Deeptime Cosmos body frame
vec2 sph(vec3 o, vec3 d, float R) {
    float b = dot(o, d), c = dot(o, o) - R * R, h = b * b - c;
    if (h < 0.0) return vec2(1e9, -1e9);
    h = sqrt(h);
    return vec2(-b - h, -b + h);
}
void main() {
    vec3 V = normalize(vRel);
    // one layer per pixel: the renderer culls the shell's far (outside) or near (inside) side
    vec3 o = -uCenter / uPlanetR;
    vec2 to = sph(o, V, uRo);
    if (to.y <= 0.0 || to.x > to.y) discard;
    float o0 = max(to.x, 0.0), o1 = to.y;
    vec2 tp = sph(o, V, 1.0);
    if (tp.x > 0.0 && tp.x < o1) o1 = tp.x;
    if (o1 <= o0) discard;
    float jit = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
    float seg = (o1 - o0) / float(SAMPLES);
    vec3 e1 = normalize(cross(MAG_AXIS, vec3(0.0, 0.0, 1.0)));
    vec3 e2 = cross(MAG_AXIS, e1);
    vec3 acc = vec3(0.0);
    for (int i = 0; i < SAMPLES; ++i) {
        vec3 P = o + V * (o0 + seg * (float(i) + jit));
        float len = length(P);
        if (len < uRi || len > uRo) continue;
        vec3 dirW = P / len;
        float altKm = (len - 1.0) * uKmPerR;
        vec3 dirB = uToBody * dirW;
        float c = dot(dirB, MAG_AXIS);
        float colat = degrees(acos(clamp(abs(c), 0.0, 1.0)));   // 0 at the pole
        float ma = dot(dirB, e2), mb = dot(dirB, e1);
        float mlon = abs(ma) + abs(mb) > 1e-6 ? atan(ma, mb) : 0.0;   // atan(0, 0) is undefined
        float t = uTime;
        float curtain = 0.55 + 0.17 * sin(mlon *  6.0 + t * 0.21)
                             + 0.13 * sin(mlon * 11.0 - t * 0.13)
                             + 0.10 * sin(mlon * 19.0 + t * 0.075)
                             + 0.08 * sin(mlon * 31.0 - t * 0.048)
                             + 0.06 * sin(mlon * 47.0 + t * 0.031);
        curtain = clamp(curtain, 0.0, 1.2);
        float wob = 1.5 * sin(mlon * 3.0 + t * 0.05) + 0.7 * sin(mlon * 5.0 - t * 0.03);
        float oval   = gauss(colat, 21.0 + wob, 2.4);
        float violet = gauss(altKm,  96.0, 16.0);   // N2+, ~95 km
        float green  = gauss(altKm, 120.0, 42.0);   // O 557.7 nm
        float red    = gauss(altKm, 265.0, 75.0);   // O 630 nm
        vec3 col = vec3(0.22, 1.00, 0.52) * green + vec3(1.00, 0.14, 0.28) * red * 0.09
                 + vec3(0.45, 0.35, 1.00) * violet * 0.05;
        float night = smoothstep(0.18, -0.12, dot(dirW, uSunDir));
        acc += col * oval * curtain * night * seg;
    }
    vec3 outCol = acc * uIntensity / (uRo - uRi);
    // grazing rays cross far more air: roll off on luminance so the limb keeps its green
    float pk = max(max(outCol.r, outCol.g), outCol.b);
    outCol /= (1.0 + 0.85 * pk);
    float sum = dot(outCol, vec3(1.0));
    if (!(sum >= 0.002)) discard;   // also drops NaN
    frag = vec4(outCol, 1.0);
}
)";

// ---------------------------------------------------------------------------- rings / discs
inline const std::string ringVS = R"(
uniform vec3 uCenter, uAxisU, uAxisV;
uniform float uOuter;
uniform mat4 uViewProj;
out vec2 vUV;
out vec3 vRel;
void main() {
    vec2 c = vec2((gl_VertexID & 1) == 0 ? -1.0 : 1.0, (gl_VertexID & 2) == 0 ? -1.0 : 1.0);
    vec3 w = uCenter + (uAxisU * c.x + uAxisV * c.y) * uOuter;
    gl_Position = uViewProj * vec4(w, 1.0);
    vUV = c; vRel = w;
}
)";
inline const std::string ringFS = R"(
in vec2 vUV;
in vec3 vRel;
out vec4 frag;
uniform vec3 uCenter, uLightDir, uLightCol, uColor;
uniform float uInner, uOuter, uPlanetR, uSeed, uMode;
uniform int uHasTex;
uniform sampler2D uTex;
void main() {
    float r = length(vUV) * uOuter;
    if (r < uInner || r > uOuter) discard;
    float x = (r - uInner) / (uOuter - uInner);
    if (uMode < 0.5) {
        vec3 c; float a;
        if (uHasTex == 1) {
            vec4 t = texture(uTex, vec2(x, 0.5));
            c = t.rgb; a = t.a;
        } else {
            float bands = fbm(vec3(x * 60.0, uSeed, 0.0), 4);
            a = smoothstep(0.25, 0.6, bands) * 0.85 * (1.0 - smoothstep(0.9, 1.0, x)) * smoothstep(0.0, 0.05, x);
            a *= 1.0 - 0.9 * smoothstep(0.62, 0.64, x) * (1.0 - smoothstep(0.66, 0.68, x));   // a Cassini-like gap
            c = uColor * (0.75 + 0.5 * bands);
        }
        // the planet's shadow falls on the part of the rings facing away from the star
        vec3 p = vRel - uCenter;
        float along = dot(p, uLightDir);
        float shadow = 1.0;
        if (along < 0.0) {
            float d = sqrt(max(dot(p, p) - along * along, 0.0));
            shadow = mix(0.06, 1.0, smoothstep(uPlanetR * 0.98, uPlanetR * 1.02, d));
        }
        frag = vec4(c * uLightCol * shadow, a);
    } else {                                             // protoplanetary disc
        float n = fbm(vec3(vUV * 8.0, uSeed), 5);
        float a = exp(-x * 3.0) * (0.5 + n) * smoothstep(0.0, 0.02, x) * 0.9;
        vec3 c = mix(vec3(1.0, 0.6, 0.3), vec3(0.5, 0.35, 0.25), x) * uLightCol * (0.5 + 2.0 * exp(-x * 8.0));
        frag = vec4(c, clamp(a, 0.0, 0.95));
    }
}
)";

// ---------------------------------------------------------------------------- lines / particles
inline const std::string lineVS = R"(
layout(location = 0) in vec3 aPos;
uniform mat4 uViewProj;
uniform float uPointSize;
void main() { gl_Position = uViewProj * vec4(aPos, 1.0); gl_PointSize = uPointSize; }
)";
inline const std::string lineFS = R"(
uniform vec4 uColor;
out vec4 frag;
void main() { frag = uColor; }
)";

// ---------------------------------------------------------------------------- UI
inline const std::string uiVS = R"(
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aCol;
uniform vec2 uScreen;
out vec2 vUV; out vec4 vCol;
void main() {
    gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0);
    vUV = aUV; vCol = aCol;
}
)";
inline const std::string uiFS = R"(
in vec2 vUV; in vec4 vCol;
uniform sampler2D uFont;
out vec4 frag;
void main() {
    float a = vUV.x < 0.0 ? 1.0 : texture(uFont, vUV).r;
    frag = vec4(vCol.rgb, vCol.a * a);
}
)";

}  // namespace glsl

# Blackbody colour table: Planck spectrum x CIE 1931 2-degree colour matching functions
# (Wyman, Sloan & Shirley 2013 multi-lobe fit) -> XYZ -> linear sRGB (D65), normalised to max 1.
import math
def g(l, mu, s1, s2): s = s1 if l < mu else s2; return math.exp(-0.5 * ((l - mu) / s) ** 2)
def cmf(l):
    x = 1.056*g(l,599.8,37.9,31.0) + 0.362*g(l,442.0,16.0,26.7) - 0.065*g(l,501.1,20.4,26.2)
    y = 0.821*g(l,568.8,46.9,40.5) + 0.286*g(l,530.9,16.3,31.1)
    z = 1.217*g(l,437.0,11.8,36.0) + 0.681*g(l,459.0,26.0,13.8)
    return x, y, z
def planck(l_nm, T):
    l = l_nm * 1e-9; h, c, k = 6.62607015e-34, 2.99792458e8, 1.380649e-23
    return 1.0 / (l**5 * (math.exp(h*c/(l*k*T)) - 1.0))
M = [[3.2406,-1.5372,-0.4986],[-0.9689,1.8758,0.0415],[0.0557,-0.2040,1.0570]]
def rgb(T):
    X=Y=Z=0.0
    for l in range(380, 781):
        b = planck(l, T); x, y, z = cmf(l); X += b*x; Y += b*y; Z += b*z
    r = [M[i][0]*X + M[i][1]*Y + M[i][2]*Z for i in range(3)]
    r = [max(v, 0.0) for v in r]; m = max(r); return [v/m for v in r]
import sys
N = 48; lo, hi = math.log(1000), math.log(40000)
Ts = [math.exp(lo + (hi-lo)*i/(N-1)) for i in range(N)]
tab = [rgb(T) for T in Ts]
if len(sys.argv) > 1:
    for T in (3000,3600,4500,5772,6504,7500,10000,20000):
        c = rgb(T); print(T, "K  CIE/D65 sRGB:", [round(255*v**(1/2.2)) for v in c])
else:
    print(", ".join("vec3(%.4f, %.4f, %.4f)" % tuple(c) for c in tab))

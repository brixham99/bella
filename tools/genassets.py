#!/usr/bin/env python3
"""Swell asset baker: paints every texture the game uses, offline, from code.
Output: assets/swell.pak (zlib) + src/sw_layers.h + assets/preview_*.png contact sheets.
Each layer: albedo RGBA (A = roughness, or alpha for cutout cards) and
            detail RGBA (RG = tangent-space normal xy, B = AO, A = height)."""
import numpy as np, zlib, struct, os, sys
from PIL import Image
S = 512
rng = np.random.default_rng(20261215)
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

yy, xx = np.mgrid[0:S, 0:S].astype(np.float32) / S   # 0..1

def spec_noise(f0, f1=None, seed=None, aniso=(1.0, 1.0)):
    """tileable band-limited noise, frequencies f0..f1 cycles per tile, normalised 0..1"""
    r = np.random.default_rng(seed) if seed is not None else rng
    f1 = f1 or f0 * 2
    w = r.standard_normal((S, S)).astype(np.float32)
    F = np.fft.fft2(w)
    fy = np.fft.fftfreq(S)[:, None] * S * aniso[1]
    fx = np.fft.fftfreq(S)[None, :] * S * aniso[0]
    fr = np.sqrt(fx * fx + fy * fy) + 1e-6
    m = (fr >= f0) & (fr <= f1)
    amp = np.where(m, 1.0 / fr, 0)
    n = np.real(np.fft.ifft2(F * amp)).astype(np.float32)
    n -= n.min(); n /= n.max() + 1e-9
    return n

def fbm(f=4, oct=5, seed=None, aniso=(1.0, 1.0)):
    r = np.random.default_rng(seed) if seed is not None else rng
    w = r.standard_normal((S, S)).astype(np.float32)
    F = np.fft.fft2(w)
    fy = np.fft.fftfreq(S)[:, None] * S * aniso[1]
    fx = np.fft.fftfreq(S)[None, :] * S * aniso[0]
    fr = np.sqrt(fx * fx + fy * fy) + 1e-6
    amp = np.where((fr >= f) & (fr <= f * 2 ** oct), fr ** -1.0, 0)
    n = np.real(np.fft.ifft2(F * amp)).astype(np.float32)
    n -= n.min(); n /= n.max() + 1e-9
    return n

def worley(cells, seed=0, jitter=0.9):
    """tileable cellular noise: returns F1, F2 distances (cell units) and cell id"""
    r = np.random.default_rng(seed)
    pts = r.random((cells, cells, 2)) * jitter + (1 - jitter) / 2
    ids = r.random((cells, cells))
    px = xx * cells; py = yy * cells
    cx = np.floor(px).astype(int); cy = np.floor(py).astype(int)
    F1 = np.full((S, S), 9.0, np.float32); F2 = np.full((S, S), 9.0, np.float32); ID = np.zeros((S, S), np.float32)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1):
            nx = cx + dx; ny = cy + dy
            p = pts[ny % cells, nx % cells]
            d = np.sqrt((nx + p[..., 0] - px) ** 2 + (ny + p[..., 1] - py) ** 2)
            i = ids[ny % cells, nx % cells]
            closer = d < F1
            F2 = np.where(closer, F1, np.minimum(F2, d))
            ID = np.where(closer, i, ID)
            F1 = np.where(closer, d, F1)
    return F1, F2, ID

def blur(a, r=1):
    for _ in range(r):
        a = (a + np.roll(a, 1, 0) + np.roll(a, -1, 0) + np.roll(a, 1, 1) + np.roll(a, -1, 1)) / 5
    return a

def normal_from_height(h, strength):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5 * strength
    gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5 * strength
    n = np.stack([-gx, gy, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n

def ao_from_height(h, k=3.0):
    b = blur(h, 6)
    return np.clip(1 - (b - h) * k, 0.35, 1)

def pack(alb, rough_or_alpha, h, nstr=6.0, ao=None, normal=None):
    if normal is None: normal = normal_from_height(h, nstr * S / 64)
    if ao is None: ao = ao_from_height(h)
    alb = np.broadcast_to(alb, (S, S, 3)); ra = np.broadcast_to(np.asarray(rough_or_alpha, np.float32), (S, S))
    A = np.concatenate([np.clip(alb, 0, 1), np.clip(ra, 0, 1)[..., None]], -1)
    D = np.stack([normal[..., 0] * 0.5 + 0.5, normal[..., 1] * 0.5 + 0.5, np.clip(ao, 0, 1), np.clip(h, 0, 1)], -1)
    return (A * 255 + 0.5).astype(np.uint8), (D * 255 + 0.5).astype(np.uint8)

def col(*c): return np.array(c, np.float32) / 255.0
def mixc(a, b, t): return a * (1 - t[..., None]) + b * t[..., None]
def ramp(t, stops):
    """stops: list of (pos, colour)"""
    out = np.zeros(t.shape + (3,), np.float32)
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]; p1, c1 = stops[i + 1]
        m = (t >= p0) & (t <= p1)
        u = np.clip((t - p0) / (p1 - p0 + 1e-9), 0, 1)
        out = np.where(m[..., None], mixc(np.broadcast_to(c0, out.shape), np.broadcast_to(c1, out.shape), u), out)
    out = np.where((t < stops[0][0])[..., None], stops[0][1], out)
    out = np.where((t > stops[-1][0])[..., None], stops[-1][1], out)
    return out

LAYERS = []
def layer(name):
    def deco(fn):
        LAYERS.append((name, fn)); return fn
    return deco



@layer("SAND")
def t_sand():
    # wave-rippled seabed sand: asymmetric ripples that wander, shell grit, darker troughs
    warp = spec_noise(1, 2, 11) * 0.9
    ph = (yy * 22 + warp * 3 + spec_noise(2, 4, 12) * 1.5) * np.pi * 2
    rip = np.sin(ph); rip = np.where(rip > 0, rip ** 0.7, -((-rip) ** 1.6))   # steep lee faces
    grit = (rng.random((S, S)) > 0.985).astype(np.float32); grit = blur(grit, 1)
    n = fbm(6, 5, 13)
    h = 0.5 + 0.32 * rip + 0.12 * n + grit * 0.4
    h = np.clip(h, 0, 1)
    base = ramp(n * 0.6 + rip * 0.2 + 0.3, [(0, col(150, 132, 100)), (0.5, col(196, 178, 140)), (1, col(222, 208, 172))])
    base = mixc(base, np.zeros((S, S, 3)) + col(236, 230, 214), grit * 0.8)
    return pack(base * (0.82 + 0.18 * h[..., None]), 0.9, h, 3.5)

@layer("SHINGLE")
def t_shingle():
    # rounded pebbles and broken shell, packed
    F1, F2, ID = worley(18, 21, 0.95)
    edge = np.clip((F2 - F1) * 3.2, 0, 1)
    dome = np.sqrt(np.clip(edge, 0, 1))
    pal = [col(120, 116, 108), col(160, 150, 134), col(92, 88, 84), col(186, 176, 160), col(130, 110, 90), col(74, 72, 70)]
    idx = (ID * len(pal)).astype(int) % len(pal)
    alb = np.zeros((S, S, 3), np.float32)
    for i, c in enumerate(pal): alb += (idx == i)[..., None] * c
    speck = fbm(30, 3, 22)
    alb *= (0.75 + 0.35 * speck[..., None]) * (0.55 + 0.45 * dome[..., None])
    return pack(alb, 0.55 + 0.3 * (1 - dome), dome * 0.85 + speck * 0.1, 7)

@layer("ROCK")
def t_rock():
    # submerged granite with crusts of pink coralline, barnacles, sponge and weed fuzz
    big = fbm(3, 6, 31); cr = spec_noise(8, 20, 32)
    F1, F2, _ = worley(40, 33, 0.9)
    barn = np.clip(1 - F1 * 3.0, 0, 1) * (spec_noise(2, 4, 34) > 0.55)
    coral = np.clip((spec_noise(3, 9, 35) - 0.55) * 4, 0, 1)
    weed = np.clip((fbm(5, 5, 36) - 0.5) * 3, 0, 1)
    h = np.clip(big * 0.6 + cr * 0.2 + barn * 0.35 + coral * 0.08, 0, 1)
    alb = ramp(big, [(0, col(60, 58, 56)), (0.5, col(104, 100, 94)), (1, col(140, 134, 124))])
    alb = mixc(alb, np.zeros((S, S, 3)) + col(196, 120, 130), coral * 0.75)
    alb = mixc(alb, np.zeros((S, S, 3)) + col(84, 96, 40), weed * 0.7)
    alb = mixc(alb, np.zeros((S, S, 3)) + col(214, 206, 190), barn * 0.85)
    return pack(alb, 0.85, h, 6)

@layer("CLIFF")
def t_cliff():
    # dry headland cliff: banded slate strata, cracks, lichen
    strata = np.sin((yy * 9 + spec_noise(1, 3, 41) * 1.5) * np.pi * 2) * 0.5 + 0.5
    crack = (spec_noise(10, 30, 42, aniso=(0.3, 1.0)) > 0.8).astype(np.float32)
    n = fbm(5, 5, 43)
    lich = np.clip((spec_noise(6, 18, 44) - 0.62) * 5, 0, 1)
    h = np.clip(strata * 0.45 + n * 0.45 - crack * 0.4, 0, 1)
    alb = ramp(strata * 0.5 + n * 0.5, [(0, col(70, 66, 64)), (0.5, col(118, 110, 102)), (1, col(160, 150, 136))])
    alb = mixc(alb, np.zeros((S, S, 3)) + col(196, 180, 90), lich * 0.6)
    alb *= (1 - crack[..., None] * 0.6)
    return pack(alb, 0.9, h, 7)

@layer("TURF")
def t_turf():
    # clifftop sea-pink turf, seen from a distance
    n = fbm(8, 5, 51); m = spec_noise(4, 10, 52)
    pink = (spec_noise(20, 40, 53) > 0.78).astype(np.float32) * (m > 0.5)
    alb = ramp(n, [(0, col(48, 70, 30)), (0.6, col(84, 110, 48)), (1, col(130, 140, 70))])
    alb = mixc(alb, np.zeros((S, S, 3)) + col(220, 140, 170), blur(pink, 1) * 0.8)
    return pack(alb, 0.95, n, 3)

@layer("BEACH")
def t_beach():
    n = fbm(6, 5, 61); wet = spec_noise(1, 3, 62)
    alb = ramp(n, [(0, col(178, 160, 124)), (1, col(226, 210, 172))]) * (0.85 + 0.15 * wet[..., None])
    return pack(alb, 0.9, n, 2)

def frond(px, py, x0, y0, ang, L, W, rng, colA, colB):
    # one kelp blade: long, ruffled edges, a midrib, wider in the middle
    ca, sa = np.cos(ang), np.sin(ang)
    dx = px - x0; dy = py - y0
    u = dx * ca + dy * sa; v = -dx * sa + dy * ca
    t = u / L
    ruffle = 1 + 0.18 * np.sin(t * 60 + rng.random() * 6)
    wid = W * np.sin(np.clip(t, 0, 1) * np.pi) ** 0.6 * ruffle
    inside = (t >= 0) & (t <= 1) & (np.abs(v) < wid)
    shade = np.clip(1 - np.abs(v) / (wid + 1e-6), 0, 1)
    c = colA * (1 - t[..., None]) + colB * t[..., None]
    rib = np.exp(-(v / (W * 0.08 + 1e-6)) ** 2)
    return inside, c * (0.7 + 0.3 * shade[..., None]) * (1 + 0.25 * rib[..., None]), shade

@layer("KELP")
def t_kelp():
    # 2x2 atlas of tall frond cards (0: oarweed fan, 1: sugar kelp, 2: bladder wrack, 3: red weed)
    px = xx * S; py = yy * S
    alb = np.zeros((S, S, 3), np.float32); A = np.zeros((S, S), np.float32); H = np.zeros((S, S), np.float32)
    r = np.random.default_rng(71)
    H2 = S // 2
    for q in range(4):
        ox, oy = (q % 2) * H2, (q // 2) * H2
        lx = px - ox; ly = py - oy
        inq = (lx >= 0) & (lx < H2) & (ly >= 0) & (ly < H2)
        if q == 0: specs = [(H2 * 0.5 + r.normal(0, 8), H2 - 4, -np.pi / 2 + r.normal(0, 0.35), H2 * 0.9, 16) for _ in range(7)]
        elif q == 1: specs = [(H2 * 0.5, H2 - 4, -np.pi / 2 + 0.05, H2 * 0.96, 46)]
        elif q == 2: specs = [(H2 * 0.5 + r.normal(0, 30), H2 - 4, -np.pi / 2 + r.normal(0, 0.5), H2 * r.uniform(0.5, 0.9), 9) for _ in range(12)]
        else: specs = [(H2 * 0.5 + r.normal(0, 40), H2 - 4, -np.pi / 2 + r.normal(0, 0.7), H2 * r.uniform(0.3, 0.7), 7) for _ in range(18)]
        cA, cB = [(col(70, 52, 20), col(140, 110, 40)), (col(80, 60, 22), col(170, 140, 60)), (col(70, 70, 26), col(120, 110, 36)), (col(110, 24, 30), col(190, 70, 70))][q]
        for (x0, y0, ang, L, W) in specs:
            ins, c, sh = frond(lx, ly, x0, y0, ang, L, W, r, cA, cB)
            ins &= inq
            alb = np.where(ins[..., None], c, alb); A = np.maximum(A, ins.astype(np.float32)); H = np.where(ins, sh, H)
        if q == 2:   # air bladders
            for _ in range(40):
                bx, by = r.uniform(10, H2 - 10), r.uniform(20, H2 - 30)
                d = np.sqrt((lx - bx) ** 2 + (ly - by) ** 2); b = (d < 6) & inq
                alb = np.where(b[..., None], col(150, 140, 60), alb); A = np.maximum(A, b); H = np.where(b, 1 - d / 6, H)
    return pack(alb, A, H, 3)

@layer("WOOD")
def t_wood():
    # waterlogged wreck planking: grain, rot, fouling
    gy = yy * 6; plank = np.floor(gy); fy = gy - plank
    grain = spec_noise(20, 60, 81, aniso=(0.08, 1.0))
    seam = np.exp(-((np.minimum(fy, 1 - fy)) / 0.03) ** 2)
    rot = np.clip((fbm(4, 5, 82) - 0.55) * 3, 0, 1)
    foul = np.clip((spec_noise(5, 14, 83) - 0.5) * 3, 0, 1)
    h = np.clip(0.6 + grain * 0.3 - seam * 0.6 - rot * 0.3, 0, 1)
    alb = ramp(grain, [(0, col(52, 42, 30)), (1, col(104, 86, 60))])
    alb = mixc(alb, np.zeros((S, S, 3)) + col(40, 50, 34), foul * 0.6)
    alb *= (1 - seam[..., None] * 0.6) * (1 - rot[..., None] * 0.3)
    return pack(alb, 0.9, h, 5)

@layer("RUST")
def t_rust():
    n = fbm(5, 6, 91); blist = spec_noise(10, 30, 92); streak = spec_noise(2, 30, 93, aniso=(1.0, 0.1))
    h = np.clip(n * 0.5 + blist * 0.4, 0, 1)
    alb = ramp(n * 0.6 + streak * 0.4, [(0, col(60, 30, 18)), (0.4, col(120, 56, 26)), (0.7, col(160, 90, 40)), (1, col(90, 70, 56))])
    alb = mixc(alb, np.zeros((S, S, 3)) + col(70, 80, 50), np.clip((blist - 0.7) * 3, 0, 1))
    return pack(alb, 0.8, h, 6)

@layer("PAINT")
def t_paint():
    # lighthouse whitewash / cottage render, weathered
    n = fbm(6, 5, 101); st = spec_noise(2, 40, 102, aniso=(1.0, 0.1))
    alb = np.zeros((S, S, 3)) + col(232, 230, 222)
    alb *= (0.85 + 0.15 * n[..., None]) * (1 - 0.15 * np.clip(st - 0.6, 0, 1)[..., None])
    return pack(alb, 0.8, n, 2)

@layer("SKIN")
def t_skin():
    # dolphin skin: very smooth with faint ridges and the odd rake scar
    ridge = spec_noise(30, 60, 111, aniso=(1.0, 0.15)) * 0.15
    scar = np.zeros((S, S), np.float32)
    r = np.random.default_rng(112)
    for _ in range(14):
        x0, y0 = r.random(2); a = r.normal(0.3, 0.2)
        d = np.abs((yy - y0) * np.cos(a) - (xx - x0) * np.sin(a)); along = np.abs((xx - x0) * np.cos(a) + (yy - y0) * np.sin(a))
        for k in range(3): scar = np.maximum(scar, np.exp(-((d - k * 0.012) / 0.002) ** 2) * (along < r.uniform(0.04, 0.1)))
    v = 0.92 + ridge - scar * 0.25
    alb = np.stack([v, v, v], -1)
    return pack(alb, 0.25, ridge * 2 - scar * 0.2 + 0.5, 1.5)

def main():
    out_a = []; out_d = []; names = []
    for name, fn in LAYERS:
        print("baking", name, flush=True)
        a, d = fn()
        assert a.shape == (S, S, 4) and d.shape == (S, S, 4), name
        out_a.append(a); out_d.append(d); names.append(name)
    A = np.stack(out_a); D = np.stack(out_d)
    raw = A.tobytes() + D.tobytes()
    comp = zlib.compress(raw, 9)
    os.makedirs(os.path.join(ROOT, "assets"), exist_ok=True)
    with open(os.path.join(ROOT, "assets", "swell.pak"), "wb") as f:
        f.write(b"HRPK" + struct.pack("<IIIII", 1, S, S, len(names), len(raw)))
        f.write(comp)
    with open(os.path.join(ROOT, "src", "sw_layers.h"), "w") as f:
        f.write("/* generated by tools/genassets.py - texture-array layers in assets/swell.pak */\n#pragma once\nenum {\n")
        for i, n in enumerate(names): f.write("    L_%s = %d,\n" % (n, i))
        f.write("    L_COUNT = %d\n};\n" % len(names))
    cols = 6; rows = (len(names) + cols - 1) // cols; th = 192
    for tag, arr, fn in (("albedo", A, lambda x: x[..., :3]), ("alpha_rough", A, lambda x: np.repeat(x[..., 3:4], 3, -1)), ("detail", D, lambda x: x[..., :3])):
        sheet = Image.new("RGB", (cols * th, rows * th), (40, 0, 40))
        for i in range(len(names)):
            im = Image.fromarray(fn(arr[i])).resize((th, th), Image.LANCZOS)
            sheet.paste(im, ((i % cols) * th, (i // cols) * th))
        sheet.save(os.path.join(ROOT, "assets", "preview_%s.png" % tag))
    print("wrote %d layers, %.1f MB raw, %.1f MB compressed" % (len(names), len(raw) / 1e6, len(comp) / 1e6))

if __name__ == "__main__":
    main()

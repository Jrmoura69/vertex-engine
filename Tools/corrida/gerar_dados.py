#!/usr/bin/env python3
"""
Gerador de dados do mapa de corrida da Vertex (etapa 1 de 2).

    python3 Tools/corrida/gerar_dados.py <pasta_temporaria> <pasta_Assets>

Calcula o relevo, o tracado da pista, a pintura do chao, a vegetacao, as
malhas da pista (asfalto, zebras, guard-rail) e o minimapa. A etapa 2
(Vertex_GerarCorrida, em C++) monta a cena com a API da engine.
Tudo e deterministico (mesma semente = mesmo mapa).
"""
import json, math, struct, sys, os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

TMP, ASSETS = sys.argv[1], sys.argv[2]
os.makedirs(TMP, exist_ok=True)
RES, SIZE, MAXH = 257, 640.0, 80.0
HALF = SIZE / 2
SP = SIZE / (RES - 1)
ROAD_HALF = 5.5            # metros (pista de 11 m)
WATER = 0.0                # nivel do lago: calculado com o relevo
rng = np.random.default_rng(2026)

# ------------------------------------------------------------------ ruido
def value_noise(x, z, seed):
    xi = np.floor(x).astype(np.int64); zi = np.floor(z).astype(np.int64)
    fx = x - xi; fz = z - zi
    def h(a, b):
        n = (a * 374761393 + b * 668265263 + seed * 2147483647) & 0xFFFFFFFF
        n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
        return ((n ^ (n >> 16)) & 0xFFFF) / 65535.0
    u = fx * fx * (3 - 2 * fx); v = fz * fz * (3 - 2 * fz)
    a = h(xi, zi); b = h(xi + 1, zi); c = h(xi, zi + 1); d = h(xi + 1, zi + 1)
    return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v

def fbm(x, z, octaves, seed, lac=2.0, gain=0.5):
    total = np.zeros_like(x); amp = 1.0; norm = 0.0; f = 1.0
    for o in range(octaves):
        total += amp * value_noise(x * f, z * f, seed + o * 31)
        norm += amp; amp *= gain; f *= lac
    return total / norm

def ridged(x, z, octaves, seed):
    total = np.zeros_like(x); amp = 0.5; f = 1.0; prev = 1.0
    for o in range(octaves):
        n = 1.0 - np.abs(value_noise(x * f, z * f, seed + o * 17) * 2 - 1)
        n = n * n * prev; prev = n
        total += n * amp; amp *= 0.5; f *= 2.0
    return total

def smooth(t):
    t = np.clip(t, 0, 1); return t * t * (3 - 2 * t)

# ------------------------------------------------------------------ relevo base
g = np.linspace(-HALF, HALF, RES)
GX, GZ = np.meshgrid(g, g)                 # linha = Z, coluna = X (como o Terrain)
LAKE = np.array([15.0, -55.0]); LAKE_R = 52.0
HILLS = [(-115.0, 135.0, 70.0, 20.0), (150.0, 110.0, 60.0, 12.0), (165.0, -135.0, 55.0, 10.0), (-150.0, -110.0, 60.0, 7.0)]

def base_height(x, z):
    h = 26.0 + 10.0 * (fbm(x / 190.0, z / 190.0, 5, 3) - 0.5) * 2.0
    h += 3.0 * (fbm(x / 40.0, z / 40.0, 4, 11) - 0.5)
    for hx, hz, hr, ha in HILLS:
        h += ha * np.exp(-((x - hx) ** 2 + (z - hz) ** 2) / (hr * hr))
    edge = smooth((np.maximum(np.abs(x), np.abs(z)) - 225.0) / 85.0)
    h += edge * (18.0 + 46.0 * ridged(x / 140.0, z / 140.0, 5, 7))
    d = np.hypot(x - LAKE[0], z - LAKE[1]) / LAKE_R
    h -= 15.0 * smooth(1.25 - d) ** 0.7
    return h

H0 = base_height(GX, GZ)
WATER = float(base_height(np.array([LAKE[0]]), np.array([LAKE[1]]))[0]) + 11.0
# fora do lago, o chao fica acima da agua (sem pocas falsas)
far = smooth((np.hypot(GX - LAKE[0], GZ - LAKE[1]) - LAKE_R * 1.05) / (LAKE_R * 0.5))
H0 = H0 + far * np.maximum(0.0, WATER + 1.5 - H0)

# ------------------------------------------------------------------ tracado
CTRL = np.array([
    (-180, -70), (-186, 30), (-165, 105), (-125, 168), (-80, 172), (-62, 140), (-92, 98),
    (-55, 62), (5, 100), (55, 165), (128, 168), (186, 118), (178, 45), (125, 22),
    (150, -40), (192, -92), (150, -172), (55, -190), (-45, -175), (-115, -130),
], dtype=float)

def catmull(points, per=60):
    out = []
    n = len(points)
    for i in range(n):
        p0, p1, p2, p3 = points[(i - 1) % n], points[i], points[(i + 1) % n], points[(i + 2) % n]
        for t in np.linspace(0, 1, per, endpoint=False):
            t2, t3 = t * t, t * t * t
            out.append(0.5 * ((2 * p1) + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t2 + (-p0 + 3 * p1 - 3 * p2 + p3) * t3))
    return np.array(out)

dense = catmull(CTRL, 200)
seg = np.linalg.norm(np.roll(dense, -1, 0) - dense, axis=1)
arc = np.concatenate([[0], np.cumsum(seg)])
LENGTH = arc[-1]
S = np.arange(0, LENGTH, 1.0)                        # uma amostra por metro
closed = np.vstack([dense, dense[:1]])
TX = np.interp(S, arc, closed[:, 0]); TZ = np.interp(S, arc, closed[:, 1])
P = np.stack([TX, TZ], 1); NS = len(P)
T = np.roll(P, -1, 0) - np.roll(P, 1, 0); T /= np.linalg.norm(T, axis=1, keepdims=True)
LEFT = np.stack([T[:, 1], -T[:, 0]], 1)              # frente +Z -> esquerda +X
ang = np.arctan2(T[:, 0], T[:, 1])
dang = np.angle(np.exp(1j * (np.roll(ang, -1) - np.roll(ang, 1))))
K = dang / 2.0                                        # curvatura (1/m), >0 vira para a esquerda
K = np.convolve(np.concatenate([K[-15:], K, K[:15]]), np.ones(31) / 31, 'valid')

# altura da pista: segue o relevo, suavizada, com rampa maxima de 7%
def bilinear(Hgrid, x, z):
    fx = np.clip((x + HALF) / SP, 0, RES - 1.001); fz = np.clip((z + HALF) / SP, 0, RES - 1.001)
    x0 = np.floor(fx).astype(int); z0 = np.floor(fz).astype(int); tx = fx - x0; tz = fz - z0
    return (Hgrid[z0, x0] * (1 - tx) * (1 - tz) + Hgrid[z0, x0 + 1] * tx * (1 - tz) +
            Hgrid[z0 + 1, x0] * (1 - tx) * tz + Hgrid[z0 + 1, x0 + 1] * tx * tz)

HR = bilinear(H0, P[:, 0], P[:, 1]) + 0.4
HR = np.maximum(HR, WATER + 2.5)
for sigma in (40.0,):
    k = np.exp(-0.5 * (np.arange(-120, 121) / sigma) ** 2); k /= k.sum()
    HR = np.convolve(np.concatenate([HR[-120:], HR, HR[:120]]), k, 'valid')
for _ in range(60):
    d = np.roll(HR, -1) - HR
    d = np.clip(d, -0.07, 0.07)
    HR = 0.5 * (HR + (np.roll(HR, 1) + np.roll(d, 1)))
HR = np.convolve(np.concatenate([HR[-20:], HR, HR[:20]]), np.ones(41) / 41, 'valid')

# ------------------------------------------------------------------ cavar o terreno pela pista
flat_pts = GX.ravel(), GZ.ravel()
best_d = np.full(GX.size, 1e9); best_h = np.zeros(GX.size); best_i = np.zeros(GX.size, int)
for start in range(0, NS, 200):
    px = P[start:start + 200, 0][None, :]; pz = P[start:start + 200, 1][None, :]
    dd = np.hypot(flat_pts[0][:, None] - px, flat_pts[1][:, None] - pz)
    j = np.argmin(dd, axis=1); dmin = dd[np.arange(dd.shape[0]), j]
    better = dmin < best_d
    best_d[better] = dmin[better]; best_h[better] = HR[start:start + 200][j[better]]; best_i[better] = start + j[better]
DIST = best_d.reshape(GX.shape); HROAD = best_h.reshape(GX.shape)
flat = ROAD_HALF + 3.0
t = smooth((DIST - flat) / 28.0)
H = HROAD - 0.25 + (H0 - (HROAD - 0.25)) * t
H = np.clip(H, 0.5, MAXH - 0.5)
np.save(f"{TMP}/dist.npy", DIST)

# ------------------------------------------------------------------ pintura do chao (8 camadas)
dHx = np.gradient(H, SP, axis=1); dHz = np.gradient(H, SP, axis=0)
slope = np.degrees(np.arctan(np.hypot(dHx, dHz)))
patch = fbm(GX / 35.0, GZ / 35.0, 4, 41)
patch2 = fbm(GX / 70.0, GZ / 70.0, 3, 77)
lake_d = np.hypot(GX - LAKE[0], GZ - LAKE[1])
w = np.zeros((8,) + GX.shape)
w[0] = 1.0                                                          # grama
w[1] = smooth((patch - 0.52) / 0.12) * 1.2                          # grama seca
w[7] = smooth((patch2 - 0.58) / 0.10) * 0.9                         # terra escura (sob a mata)
w[2] = smooth((DIST - ROAD_HALF - 2.0) / -2.5) * 1.5 + smooth((patch - 0.7) / 0.08) * 0.5   # terra perto da pista
w[5] = smooth(1.0 - np.abs(DIST - (ROAD_HALF + 1.8)) / 1.8) * 3.0   # cascalho no acostamento
w[3] = smooth((slope - 24.0) / 10.0) * 4.0                          # pedra nas encostas
w[4] = smooth((WATER + 2.2 - H) / 1.8) * 5.0 * (lake_d < LAKE_R * 1.6)   # areia na beira do lago
w[6] = smooth((H - 70.0) / 6.0) * 6.0                               # neve no alto
w = np.maximum(w, 0)
w /= w.sum(0, keepdims=True)
splat = np.round(w * 255).astype(np.int32)
splat[0] += 255 - splat.sum(0)
splat = np.clip(splat, 0, 255).astype(np.uint8)
splat = np.transpose(splat, (1, 2, 0)).copy()                      # (z, x, 8)

# ------------------------------------------------------------------ vegetacao
def sample_grid(spacing, x0=-HALF + 2, x1=HALF - 2, seed=0):
    r = np.random.default_rng(seed)
    xs = np.arange(x0, x1, spacing)
    X, Z = np.meshgrid(xs, xs)
    X = X + (r.random(X.shape) - 0.5) * spacing * 0.9
    Z = Z + (r.random(Z.shape) - 0.5) * spacing * 0.9
    return X.ravel(), Z.ravel()

def at(grid, x, z): return bilinear(grid, x, z)

foliage = []   # (tipo, x, z, giro, escala)
def plant(kind, X, Z, keep, scale_lo, scale_hi, seed):
    r = np.random.default_rng(seed)
    X, Z = X[keep], Z[keep]
    for x, z in zip(X, Z):
        foliage.append((kind, x, z, r.random() * 6.283, scale_lo + r.random() * (scale_hi - scale_lo)))

forest = fbm(GX / 60.0, GZ / 60.0, 4, 99)
X, Z = sample_grid(6.5, seed=1)
d = at(DIST, X, Z); h = at(H, X, Z); s = at(slope, X, Z); f = at(forest, X, Z); ld = np.hypot(X - LAKE[0], Z - LAKE[1])
ok = (d > 14) & (s < 30) & (h > WATER + 1.5) & (ld > LAKE_R * 0.95)
plant(3, X, Z, ok & (f > 0.56) & (h > 26), 0.9, 1.6, 2)              # pinheiros no alto
plant(4, X, Z, ok & (f > 0.56) & (h <= 26), 0.9, 1.5, 3)             # arvores embaixo
X, Z = sample_grid(4.0, seed=4)
d = at(DIST, X, Z); h = at(H, X, Z); s = at(slope, X, Z); f = at(forest, X, Z); ld = np.hypot(X - LAKE[0], Z - LAKE[1])
plant(5, X, Z, (d > 10) & (s < 32) & (f > 0.48) & (f < 0.6) & (h > WATER + 1) & (ld > LAKE_R * 0.9), 0.6, 1.4, 5)   # arbustos na borda da mata
X, Z = sample_grid(9.0, seed=6)
d = at(DIST, X, Z); s = at(slope, X, Z); h = at(H, X, Z)
plant(6, X, Z, (d > 9) & ((s > 18) | (np.random.default_rng(7).random(X.shape) > 0.93)) & (h > WATER), 0.5, 2.2, 8)  # pedras
# grama perto da pista (de longe nao aparece) e flores
X, Z = sample_grid(1.15, seed=9)
d = at(DIST, X, Z); s = at(slope, X, Z); h = at(H, X, Z); f = at(forest, X, Z); dry = at(patch, X, Z)
near = (d > ROAD_HALF + 3.2) & (d < 70) & (s < 34) & (h > WATER + 0.6)
plant(0, X, Z, near & (dry < 0.55) & (np.random.default_rng(10).random(X.shape) < 0.75), 0.7, 1.35, 11)
plant(1, X, Z, near & (dry >= 0.55) & (np.random.default_rng(12).random(X.shape) < 0.6), 0.7, 1.3, 13)
X, Z = sample_grid(3.0, seed=14)
d = at(DIST, X, Z); s = at(slope, X, Z); h = at(H, X, Z); f = at(forest, X, Z)
plant(2, X, Z, (d > ROAD_HALF + 4) & (d < 90) & (s < 25) & (f < 0.5) & (h > WATER + 1) & (np.random.default_rng(15).random(X.shape) < 0.45), 0.7, 1.2, 16)
fol = np.array(foliage, dtype=np.float32)

# ------------------------------------------------------------------ malhas da pista (glTF)
def write_gltf(path, name, meshes):
    """meshes: lista de (nome_no, P, N, UV, I, material_dict)"""
    buf = bytearray(); views = []; accs = []; gm = []; nodes = []; mats = []; images = []; textures = []
    def view(data, target):
        while len(buf) % 4: buf.append(0)
        off = len(buf); buf.extend(data); views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target}); return len(views) - 1
    def tex(uri):
        if uri not in images: images.append(uri); textures.append({"source": images.index(uri)})
        return images.index(uri)
    for nname, Pp, Nn, UV, I, mat in meshes:
        m = dict(mat)
        pbr = dict(m.get("pbrMetallicRoughness", {}))
        if "baseColorUri" in m: pbr["baseColorTexture"] = {"index": tex(m.pop("baseColorUri"))}
        if "normalUri" in m: m["normalTexture"] = {"index": tex(m.pop("normalUri"))}
        m["pbrMetallicRoughness"] = pbr
        mats.append(m)
        pv = view(np.asarray(Pp, np.float32).tobytes(), 34962); nv = view(np.asarray(Nn, np.float32).tobytes(), 34962)
        tv = view(np.asarray(UV, np.float32).tobytes(), 34962); iv = view(np.asarray(I, np.uint32).tobytes(), 34963)
        Pp = np.asarray(Pp)
        accs += [{"bufferView": pv, "componentType": 5126, "count": len(Pp), "type": "VEC3", "min": Pp.min(0).tolist(), "max": Pp.max(0).tolist()},
                 {"bufferView": nv, "componentType": 5126, "count": len(Pp), "type": "VEC3"},
                 {"bufferView": tv, "componentType": 5126, "count": len(Pp), "type": "VEC2"},
                 {"bufferView": iv, "componentType": 5125, "count": len(I), "type": "SCALAR"}]
        a = len(accs)
        gm.append({"name": nname, "primitives": [{"attributes": {"POSITION": a - 4, "NORMAL": a - 3, "TEXCOORD_0": a - 2}, "indices": a - 1, "material": len(mats) - 1}]})
        nodes.append({"name": nname, "mesh": len(gm) - 1})
    nodes.append({"name": name, "children": list(range(len(meshes)))})
    doc = {"asset": {"version": "2.0", "generator": "Vertex"}, "scene": 0, "scenes": [{"nodes": [len(nodes) - 1]}], "nodes": nodes, "meshes": gm,
           "materials": mats, "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(buf), "uri": os.path.basename(path) + ".bin"}]}
    if images:
        doc["images"] = [{"uri": u} for u in images]; doc["textures"] = textures
    open(path + ".gltf", "w").write(json.dumps(doc)); open(path + ".bin", "wb").write(buf)

def normals(Pp, I):
    Pp = np.asarray(Pp, np.float64); I = np.asarray(I).reshape(-1, 3)
    n = np.cross(Pp[I[:, 1]] - Pp[I[:, 0]], Pp[I[:, 2]] - Pp[I[:, 0]])
    acc = np.zeros_like(Pp)
    for k in range(3): np.add.at(acc, I[:, k], n)
    length = np.linalg.norm(acc, axis=1)
    # vertice sem normal (faces opostas se anulam, ou vertice solto): usa a
    # normal de uma face que o usa; sem face nenhuma, para cima. Normal zero
    # vira NaN no shader e o bloom espalha um borrao branco.
    fn = n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)
    fallback = np.tile([0.0, 1.0, 0.0], (len(Pp), 1))
    for k in range(3): fallback[I[:, k]] = fn
    bad = length < 1e-6
    acc[bad] = fallback[bad]
    acc /= np.linalg.norm(acc, axis=1, keepdims=True)
    return acc

def ribbon(idx, offsets, heights_fn, u_of, v_scale, close=True):
    """faixa ao longo da pista: offsets (m, + = esquerda) com altura por coluna"""
    Pp = []; UV = []; I = []
    cols = len(offsets)
    for r, i in enumerate(idx):
        for c, off in enumerate(offsets):
            x = P[i, 0] + LEFT[i, 0] * off; z = P[i, 1] + LEFT[i, 1] * off
            Pp.append((x, heights_fn(i, off, c), z)); UV.append((u_of(c, off), S[i] / v_scale))
    rows = len(idx)
    for r in range(rows - (0 if close else 1)):
        a = r * cols; b = ((r + 1) % rows) * cols
        for c in range(cols - 1):
            # frente +Z, esquerda +X: triangulos virados para cima
            I += [a + c, b + c + 1, b + c, a + c, a + c + 1, b + c + 1]
    return Pp, UV, I

idx = list(range(0, NS, 2))
bank = np.clip(K * 120.0, -0.07, 0.07)              # inclinacao nas curvas (rad): sobe por fora
def road_h(i, off, c):
    camber = 0.06 * (1.0 - (off / ROAD_HALF) ** 2) if abs(off) <= ROAD_HALF else 0.0
    edge_drop = -0.7 if c in (0, 7) else 0.0
    return HR[i] + camber - off * math.tan(bank[i]) * 1.0 + edge_drop
offs = [ROAD_HALF + 0.3, ROAD_HALF + 0.3, ROAD_HALF, ROAD_HALF * 0.5, 0.0, -ROAD_HALF * 0.5, -ROAD_HALF, -ROAD_HALF - 0.3]
offs = [ROAD_HALF + 0.3, ROAD_HALF, ROAD_HALF * 0.5, 0.0, -ROAD_HALF * 0.5, -ROAD_HALF, -ROAD_HALF - 0.3, -ROAD_HALF - 0.3]
def road_h2(i, off, c):
    camber = 0.06 * (1.0 - (min(abs(off), ROAD_HALF) / ROAD_HALF) ** 2)
    drop = -0.7 if c in (0, 7) else 0.0
    return HR[i] + camber - off * math.tan(bank[i]) + drop
def road_u(c, off): return min(1.0, max(0.0, (ROAD_HALF - off) / (2 * ROAD_HALF)))
Pp, UV, I = ribbon(idx, offs, road_h2, road_u, 12.0)
# a primeira e a ultima coluna descem (saia escondida); a 1a coluna fica 0.3 m pra fora
road = ("Asfalto", Pp, normals(Pp, I), UV, I, {"name": "Asfalto", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.0, "roughnessFactor": 0.88},
        "baseColorUri": "../Textures/asfalto.png", "normalUri": "../Textures/asfalto_normal.png"})
write_gltf(f"{ASSETS}/Models/pista_asfalto", "pista", [road])

# zebras: nas curvas fechadas, dos dois lados
curb_mask = np.abs(K) > 1.0 / 95.0
curb_rows = []
Pc = []; UVc = []; Ic = []
def add_strip(rows, side):
    global Pc, UVc, Ic
    if len(rows) < 3: return
    o0, o1 = (ROAD_HALF, ROAD_HALF + 1.1) if side > 0 else (-ROAD_HALF - 1.1, -ROAD_HALF)
    offsets = [o1, o0] if side > 0 else [o1, o0]
    offsets = [max(o0, o1), min(o0, o1)]
    def h(i, off, c): return HR[i] - off * math.tan(bank[i]) + 0.045 + (0.0 if c == (1 if side > 0 else 0) else -0.02)
    pp, uv, ii = ribbon(rows, offsets, h, lambda c, off: float(c), 2.0, close=False)
    base = len(Pc); Pc += pp; UVc += uv; Ic += [k + base for k in ii]
run = []
for i in range(0, NS, 1):
    if curb_mask[i]: run.append(i)
    elif run:
        add_strip(run, 1); add_strip(run, -1); run = []
if run: add_strip(run, 1); add_strip(run, -1)
write_gltf(f"{ASSETS}/Models/pista_zebras", "zebras", [("Zebras", Pc, normals(Pc, Ic), UVc, Ic,
           {"name": "Zebra", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0, "roughnessFactor": 0.7}, "baseColorUri": "../Textures/zebra.png"})])

# guard-rail: por fora das curvas e onde o chao cai do lado
Pg = []; UVg = []; Ig = []
side_drop = np.zeros(NS)
for sgn in (1, -1):
    ox = P[:, 0] + LEFT[:, 0] * sgn * (ROAD_HALF + 7.0); oz = P[:, 1] + LEFT[:, 1] * sgn * (ROAD_HALF + 7.0)
    drop = HR - bilinear(H0, ox, oz)
    want = ((np.abs(K) > 1.0 / 140.0) & (np.sign(K) == -sgn)) | (drop > 3.5)
    want = np.convolve(want.astype(float), np.ones(25), 'same') > 0
    run = []
    for i in list(range(0, NS, 2)) + [None]:
        if i is not None and want[i]: run.append(i); continue
        if len(run) >= 6:
            off = sgn * (ROAD_HALF + 3.2)
            base = len(Pg)
            # viga dupla face (0.45 a 0.80 m) + postes a cada 4 m
            for r, j in enumerate(run):
                x = P[j, 0] + LEFT[j, 0] * off; z = P[j, 1] + LEFT[j, 1] * off; y = HR[j] - off * math.tan(bank[j])
                for yy, uv in ((0.45, 0.0), (0.80, 1.0)):
                    Pg.append((x, y + yy, z)); UVg.append((S[j] / 4.0, uv))
            for r in range(len(run) - 1):
                a = base + r * 2; b = a + 2
                Ig += [a, b, b + 1, a, b + 1, a + 1, a, b + 1, b, a, a + 1, b + 1]   # dois lados
            for r, j in enumerate(run[::2]):
                x = P[j, 0] + LEFT[j, 0] * (off + sgn * 0.12); z = P[j, 1] + LEFT[j, 1] * (off + sgn * 0.12); y = HR[j] - off * math.tan(bank[j])
                b0 = len(Pg)
                for dx, dz in ((-0.06, -0.06), (0.06, -0.06), (0.06, 0.06), (-0.06, 0.06)):
                    Pg.append((x + dx, y - 0.6, z + dz)); UVg.append((0, 0))
                    Pg.append((x + dx, y + 0.78, z + dz)); UVg.append((0, 1))
                for q in range(4):
                    a = b0 + q * 2; b = b0 + ((q + 1) % 4) * 2
                    Ig += [a, b, b + 1, a, b + 1, a + 1, a, b + 1, b, a, a + 1, b + 1]
        run = []
write_gltf(f"{ASSETS}/Models/pista_guardrail", "guardrail", [("Guardrail", Pg, normals(Pg, Ig), UVg, Ig,
           {"name": "Metal", "doubleSided": True, "pbrMetallicRoughness": {"baseColorFactor": [0.72, 0.74, 0.76, 1], "metallicFactor": 0.85, "roughnessFactor": 0.32}})])

# ------------------------------------------------------------------ largada, checkpoints, rota da IA
START = int(np.argmin(np.abs(K[:400]) + 0.0)) if False else 30
# reta mais longa: procura a janela de 120 m com menor curvatura
win = 120
score = np.convolve(np.concatenate([np.abs(K), np.abs(K)[:win]]), np.ones(win), 'valid')[:NS]
START = int((np.argmin(score) + win // 3) % NS)
order = [(START + k) % NS for k in range(NS)]
checkpoints = [order[int(k * NS / 10)] for k in range(10)]
# velocidade alvo pela curvatura (aceleracao lateral 7 m/s2) com freada antes das curvas
v = np.sqrt(7.0 / np.maximum(np.abs(K), 1e-4)); v = np.clip(v, 9.0, 48.0)
for _ in range(2):
    for i in range(NS - 1, -1, -1):
        j = (i + 1) % NS
        v[i] = min(v[i], math.sqrt(v[j] ** 2 + 2 * 5.0 * 1.0))
route = [{"x": round(float(P[i, 0]), 2), "y": round(float(HR[i]), 2), "z": round(float(P[i, 1]), 2), "v": round(float(v[i]), 1)}
         for i in order[::6]]
yaw = math.atan2(T[START, 0], T[START, 1])
def pose(i, lateral=0.0, back=0.0):
    x = P[i, 0] + LEFT[i, 0] * lateral - T[i, 0] * back; z = P[i, 1] + LEFT[i, 1] * lateral - T[i, 1] * back
    return [float(x), float(bilinear(H0, np.array([x]), np.array([z]))[0] * 0 + HR[i]), float(z)]

poles = []
for i in range(0, NS, 40):
    for sgn in (1, -1):
        off = sgn * (ROAD_HALF + 2.4)
        x = P[i, 0] + LEFT[i, 0] * off; z = P[i, 1] + LEFT[i, 1] * off
        poles.append([float(x), float(HR[i] - off * math.tan(bank[i])), float(z)])

plan = {
    "res": RES, "size": SIZE, "maxHeight": MAXH, "water": WATER, "lake": [float(LAKE[0]), float(LAKE[1]), LAKE_R * 2.4],
    "length": float(LENGTH), "roadHalf": ROAD_HALF,
    "start": {"index": START, "pos": [float(P[START, 0]), float(HR[START]), float(P[START, 1])], "yaw": yaw,
              "left": [float(LEFT[START, 0]), float(LEFT[START, 1])], "forward": [float(T[START, 0]), float(T[START, 1])]},
    "grid": [pose(order[NS - 12], 2.4), pose(order[NS - 24], -2.4), pose(order[NS - 36], 2.4)],
    "gridYaw": [math.atan2(T[order[NS - 12], 0], T[order[NS - 12], 1]), math.atan2(T[order[NS - 24], 0], T[order[NS - 24], 1]),
                math.atan2(T[order[NS - 36], 0], T[order[NS - 36], 1])],
    "checkpoints": [[float(P[i, 0]), float(HR[i]), float(P[i, 1]), math.atan2(T[i, 0], T[i, 1])] for i in checkpoints],
    "poles": poles,
    "foliageCount": int(len(fol)),
}
json.dump(plan, open(f"{TMP}/plan.json", "w"))
json.dump(route, open(f"{TMP}/route.json", "w"))
(H / MAXH).astype(np.float32).tofile(f"{TMP}/heights.f32")
splat.tofile(f"{TMP}/splat.u8")
fol.tofile(f"{TMP}/foliage.f32")

# ------------------------------------------------------------------ minimapa (de cima, +Z para cima, +X para a esquerda)
M = 256
shade = (H - H.min()) / (H.max() - H.min())
img = np.zeros((RES, RES, 4))
img[..., 0] = 0.12 + 0.18 * shade; img[..., 1] = 0.20 + 0.20 * shade; img[..., 2] = 0.14 + 0.12 * shade; img[..., 3] = 0.78
img[H < WATER] = [0.15, 0.35, 0.55, 0.85]
img = img[::-1, ::-1]                                       # linha 0 = +Z (norte); coluna 0 = +X
mm = Image.fromarray((img * 255).astype(np.uint8), "RGBA").resize((M, M), Image.BILINEAR)
draw = ImageDraw.Draw(mm)
pts = [((HALF - x) / SIZE * M, (HALF - z) / SIZE * M) for x, z in P[::3]]
draw.line(pts + [pts[0]], fill=(25, 25, 28, 255), width=7)
draw.line(pts + [pts[0]], fill=(235, 235, 235, 255), width=4)
sx, sz = (HALF - P[START, 0]) / SIZE * M, (HALF - P[START, 1]) / SIZE * M
draw.rectangle([sx - 4, sz - 4, sx + 4, sz + 4], fill=(255, 210, 40, 255))
mm.save(f"{ASSETS}/Textures/corrida_mapa.png")

print(f"pista {LENGTH:.0f} m, {NS} amostras; largada {START}; vegetacao {len(fol)} "
      f"(tipos: " + ", ".join(f"{k}:{int((fol[:,0]==k).sum())}" for k in range(7)) + ")")
print(f"terreno {H.min():.1f}..{H.max():.1f} m; pista {HR.min():.1f}..{HR.max():.1f} m; triangulos asfalto {len(I)//3}, zebras {len(Ic)//3}, guardrail {len(Ig)//3}")

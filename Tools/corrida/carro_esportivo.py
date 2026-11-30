# Parte do jogo de corrida de exemplo (docs/Corrida.md).
# Carro esportivo modelado por codigo (glTF). Frente = +Z, esquerda = +X, chao em y = 0.
import json, struct, math, sys
out = sys.argv[1]

def norm(v):
    l = math.sqrt(sum(c * c for c in v)) or 1.0
    return [c / l for c in v]

class MeshB:
    def __init__(s): s.P = []; s.N = []; s.UV = []; s.I = []
    def tri(s, a, b, c): s.I += [a, b, c]
    def add(s, p, n=(0, 1, 0), uv=(0, 0)):
        s.P.append(tuple(p)); s.N.append(tuple(n)); s.UV.append(tuple(uv)); return len(s.P) - 1
    def smooth_normals(s):
        acc = [[0.0, 0.0, 0.0] for _ in s.P]
        for i in range(0, len(s.I), 3):
            a, b, c = s.I[i:i + 3]
            pa, pb, pc = s.P[a], s.P[b], s.P[c]
            u = [pb[k] - pa[k] for k in range(3)]; v = [pc[k] - pa[k] for k in range(3)]
            n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            for idx in (a, b, c):
                for k in range(3): acc[idx][k] += n[k]
        s.N = [tuple(norm(n)) for n in acc]

def section(width, bottom, top, n=28, sq=3.2, bulge=0.0):
    """contorno fechado (x, y) arredondado; sq = quao quadrado"""
    pts = []
    cy = (bottom + top) / 2; hy = (top - bottom) / 2; hx = width / 2
    for i in range(n):
        a = 2 * math.pi * i / n
        c, s_ = math.cos(a), math.sin(a)
        x = hx * math.copysign(abs(c) ** (2 / sq), c)
        y = cy + hy * math.copysign(abs(s_) ** (2 / sq), s_)
        if s_ > 0: x *= 1.0 - bulge * s_      # mais estreito em cima
        pts.append((x, y))
    return pts

def loft(stations, n=28, close_ends=True):
    """stations: lista de (z, width, bottom, top, sq, bulge)"""
    m = MeshB()
    rings = []
    for (z, w, b, t, sq, bu) in stations:
        ring = [m.add((x, y, z)) for (x, y) in section(w, b, t, n, sq, bu)]
        rings.append(ring)
    for r in range(len(rings) - 1):
        A, B = rings[r], rings[r + 1]
        for i in range(n):
            j = (i + 1) % n
            m.tri(A[i], B[j], B[i]); m.tri(A[i], A[j], B[j])
    if close_ends:
        for ring, front in ((rings[0], False), (rings[-1], True)):
            cx = sum(m.P[i][0] for i in ring) / n; cy = sum(m.P[i][1] for i in ring) / n; cz = m.P[ring[0]][2]
            c = m.add((cx, cy, cz))
            for i in range(n):
                j = (i + 1) % n
                if front: m.tri(c, ring[i], ring[j])
                else: m.tri(c, ring[j], ring[i])
    m.smooth_normals()
    return m

def box(cx, cy, cz, sx, sy, sz):
    m = MeshB()
    faces = [((1, 0, 0), (0, 1, 0), (0, 0, 1)), ((-1, 0, 0), (0, 1, 0), (0, 0, -1)), ((0, 1, 0), (0, 0, 1), (1, 0, 0)),
             ((0, -1, 0), (0, 0, -1), (1, 0, 0)), ((0, 0, 1), (1, 0, 0), (0, 1, 0)), ((0, 0, -1), (-1, 0, 0), (0, 1, 0))]
    for n, u, v in faces:
        base = len(m.P)
        for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            p = [n[k] + a * u[k] + b * v[k] for k in range(3)]
            m.add((cx + p[0] * sx, cy + p[1] * sy, cz + p[2] * sz), n, ((a + 1) / 2, (b + 1) / 2))
        cr = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        if sum(cr[k] * n[k] for k in range(3)) > 0: m.I += [base, base + 1, base + 2, base, base + 2, base + 3]
        else: m.I += [base, base + 2, base + 1, base, base + 3, base + 2]
    return m

def wheel(cx, cy, cz, radius, width, left):
    """pneu + aro num so material (textura roda.png: u<0.5 borracha, u>0.5 aro)"""
    m = MeshB(); seg = 40
    side = 1 if left else -1
    xo = cx + side * width / 2; xi = cx - side * width / 2
    rim = radius * 0.62
    def ring(x, r, u, nrm):
        return [m.add((x, cy + math.cos(2 * math.pi * i / seg) * r, cz + math.sin(2 * math.pi * i / seg) * r), nrm(i), (u, i / seg)) for i in range(seg + 1)]
    radial = lambda i: (0, math.cos(2 * math.pi * i / seg), math.sin(2 * math.pi * i / seg))
    # banda de rodagem (levemente arredondada)
    r1 = ring(xi, radius * 0.96, 0.05, radial); r2 = ring(xi + side * width * 0.15, radius, 0.15, radial)
    r3 = ring(xo - side * width * 0.15, radius, 0.35, radial); r4 = ring(xo, radius * 0.96, 0.45, radial)
    for A, B in ((r1, r2), (r2, r3), (r3, r4)):
        for i in range(seg):
            if left: m.tri(A[i], B[i], B[i + 1]); m.tri(A[i], B[i + 1], A[i + 1])
            else: m.tri(A[i], B[i + 1], B[i]); m.tri(A[i], A[i + 1], B[i + 1])
    # lateral do pneu (fora) ate o aro
    out_n = lambda i: (side, 0, 0)
    s1 = ring(xo, radius * 0.96, 0.40, out_n); s2 = ring(xo + side * 0.0, rim, 0.30, out_n)
    for i in range(seg):
        if left: m.tri(s1[i], s1[i + 1], s2[i + 1]); m.tri(s1[i], s2[i + 1], s2[i])
        else: m.tri(s1[i], s2[i + 1], s1[i + 1]); m.tri(s1[i], s2[i], s2[i + 1])
    # aro (prata), afundado, com 5 raios
    xr = xo - side * 0.04
    c = m.add((xr - side * 0.02, cy, cz), (side, 0, 0), (0.8, 0.5))
    a1 = ring(xo, rim, 0.6, out_n); a2 = ring(xr, rim * 0.92, 0.7, out_n)
    for i in range(seg):
        if left: m.tri(a1[i], a1[i + 1], a2[i + 1]); m.tri(a1[i], a2[i + 1], a2[i])
        else: m.tri(a1[i], a2[i + 1], a1[i + 1]); m.tri(a1[i], a2[i], a2[i + 1])
    for i in range(seg):
        spoke = (i * 5 // seg) != ((i + 1) * 5 // seg) or (i % (seg // 5)) < 2
        if not spoke and (i % (seg // 5)) >= 2:
            # entre os raios: buraco escuro (tambor de freio): usa a parte de borracha
            d1 = m.add(m.P[a2[i]], (side, 0, 0), (0.1, 0.5)); d2 = m.add(m.P[a2[i + 1]], (side, 0, 0), (0.1, 0.5))
            d0 = m.add((xr - side * 0.06, cy, cz), (side, 0, 0), (0.1, 0.5))
            if left: m.tri(d0, d1, d2)
            else: m.tri(d0, d2, d1)
        else:
            if left: m.tri(c, a2[i], a2[i + 1])
            else: m.tri(c, a2[i + 1], a2[i])
    # lado de dentro fechado (escuro)
    inn = lambda i: (-side, 0, 0)
    q = ring(xi, radius * 0.96, 0.05, inn); ci = m.add((xi, cy, cz), (-side, 0, 0), (0.05, 0.5))
    for i in range(seg):
        if left: m.tri(ci, q[i + 1], q[i])
        else: m.tri(ci, q[i], q[i + 1])
    return m

parts = []   # (nome, malha, material)
# ---- carroceria (abaixo da linha da cintura): perfil esportivo ----
L = 4.35
body = []
for i in range(25):
    t = i / 24.0
    z = -L / 2 + L * t
    nose = min(1.0, (1 - t) / 0.12) if t > 0.88 else 1.0
    tail = min(1.0, t / 0.07) if t < 0.07 else 1.0
    end = min(nose, tail)
    width = 1.84 * (0.80 + 0.20 * math.sqrt(max(end, 0)))
    bottom = 0.20 + 0.10 * (1 - end)
    belt = 0.98 - 0.22 * max(0, (t - 0.62) / 0.38) ** 1.4 - 0.06 * max(0, (0.12 - t) / 0.12)   # capo desce na frente
    top = bottom + max(0.15, (belt - bottom) * (0.55 + 0.45 * end))
    body.append((z, width, bottom, top, 3.6, 0.10))
parts.append(("Carroceria", loft(body, 32), 0))
# ---- vidros (estufa) ----
glass = []
for i in range(13):
    t = i / 12.0
    z = -1.15 + 1.95 * t
    roof = 1.30 - 0.30 * max(0, (t - 0.55) / 0.45) ** 1.5 - 0.20 * max(0, (0.25 - t) / 0.25) ** 1.2
    w = 1.50 - 0.20 * abs(t - 0.45)
    glass.append((z, w, 0.90, max(0.95, roof), 2.6, 0.22))
parts.append(("Vidros", loft(glass, 28), 1))
# teto (pintura) por cima do vidro
roof = []
for i in range(9):
    t = i / 8.0
    z = -0.75 + 1.15 * t
    top = 1.31 - 0.04 * abs(t - 0.45) * 2
    roof.append((z, 1.16 - 0.10 * abs(t - 0.45), top - 0.035, top + 0.006, 3.0, 0.05))
parts.append(("Teto", loft(roof, 24), 0))
# ---- detalhes ----
parts.append(("Farol_E", box(0.56, 0.62, 2.02, 0.17, 0.04, 0.08), 2))
parts.append(("Farol_D", box(-0.56, 0.62, 2.02, 0.17, 0.04, 0.08), 2))
parts.append(("Lanterna", box(0.0, 0.80, -2.17, 0.78, 0.045, 0.03), 3))
parts.append(("Grade", box(0.0, 0.40, 2.08, 0.50, 0.08, 0.05), 4))
parts.append(("Parachoque_T", box(0.0, 0.33, -2.15, 0.85, 0.10, 0.06), 4))
parts.append(("Aerofolio", box(0.0, 1.06, -1.98, 0.80, 0.02, 0.14), 4))
parts.append(("Suporte_E", box(0.55, 0.99, -1.98, 0.03, 0.06, 0.06), 4))
parts.append(("Suporte_D", box(-0.55, 0.99, -1.98, 0.03, 0.06, 0.06), 4))
parts.append(("Retrovisor_E", box(0.92, 0.98, 0.62, 0.08, 0.05, 0.07), 0))
parts.append(("Retrovisor_D", box(-0.92, 0.98, 0.62, 0.08, 0.05, 0.07), 0))
parts.append(("Saia", box(0.0, 0.18, 0.0, 0.86, 0.04, 1.70), 4))
# ---- rodas ----
R, W = 0.34, 0.26
for name, x, z in (("Roda_FE", 0.80, 1.36), ("Roda_FD", -0.80, 1.36), ("Roda_TE", 0.80, -1.30), ("Roda_TD", -0.80, -1.30)):
    parts.append((name, wheel(x, R, z, R, W, x > 0), 5))

materials = [
    {"name": "Pintura", "pbrMetallicRoughness": {"baseColorFactor": [0.72, 0.04, 0.03, 1], "metallicFactor": 0.55, "roughnessFactor": 0.28}},
    {"name": "Vidro", "pbrMetallicRoughness": {"baseColorFactor": [0.05, 0.07, 0.09, 1], "metallicFactor": 0.2, "roughnessFactor": 0.05}},
    {"name": "Farol", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 0.95, 1], "metallicFactor": 0, "roughnessFactor": 0.2},
     "emissiveFactor": [1.0, 0.98, 0.9]},
    {"name": "Lanterna", "pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.05, 0.04, 1], "metallicFactor": 0, "roughnessFactor": 0.3},
     "emissiveFactor": [0.9, 0.05, 0.03]},
    {"name": "Plastico", "pbrMetallicRoughness": {"baseColorFactor": [0.04, 0.04, 0.045, 1], "metallicFactor": 0, "roughnessFactor": 0.6}},
    {"name": "Roda", "doubleSided": True, "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.35, "roughnessFactor": 0.45,
     "baseColorTexture": {"index": 0}}},
]
buf = bytearray(); views = []; accs = []; meshes = []; nodes = []
def addview(data, target):
    while len(buf) % 4: buf.append(0)
    off = len(buf); buf.extend(data); views.append({"buffer": 0, "byteOffset": off, "byteLength": len(data), "target": target}); return len(views) - 1
for name, m, mat in parts:
    pv = addview(b''.join(struct.pack('<3f', *p) for p in m.P), 34962)
    nv = addview(b''.join(struct.pack('<3f', *n) for n in m.N), 34962)
    tv = addview(b''.join(struct.pack('<2f', *t) for t in m.UV), 34962)
    big = len(m.P) > 65535
    iv = addview(b''.join(struct.pack('<I' if big else '<H', i) for i in m.I), 34963)
    mn = [min(p[k] for p in m.P) for k in range(3)]; mx = [max(p[k] for p in m.P) for k in range(3)]
    accs += [{"bufferView": pv, "componentType": 5126, "count": len(m.P), "type": "VEC3", "min": mn, "max": mx},
             {"bufferView": nv, "componentType": 5126, "count": len(m.N), "type": "VEC3"},
             {"bufferView": tv, "componentType": 5126, "count": len(m.UV), "type": "VEC2"},
             {"bufferView": iv, "componentType": 5125 if big else 5123, "count": len(m.I), "type": "SCALAR"}]
    a = len(accs)
    meshes.append({"name": name, "primitives": [{"attributes": {"POSITION": a - 4, "NORMAL": a - 3, "TEXCOORD_0": a - 2}, "indices": a - 1, "material": mat}]})
    nodes.append({"name": name, "mesh": len(meshes) - 1})
nodes.append({"name": "carro_esportivo", "children": list(range(len(parts)))})
g = {"asset": {"version": "2.0", "generator": "Vertex"}, "scene": 0, "scenes": [{"nodes": [len(nodes) - 1]}], "nodes": nodes, "meshes": meshes,
     "materials": materials, "textures": [{"source": 0}], "images": [{"uri": "../Textures/roda.png"}],
     "accessors": accs, "bufferViews": views, "buffers": [{"byteLength": len(buf), "uri": "carro_esportivo.bin"}]}
open(out + '/carro_esportivo.gltf', 'w').write(json.dumps(g)); open(out + '/carro_esportivo.bin', 'wb').write(buf)
print("carro ok", len(buf), "bytes,", sum(len(m.I) // 3 for _, m, _ in parts), "triangulos")

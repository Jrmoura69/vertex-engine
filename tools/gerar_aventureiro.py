# Gera Assets/Models/aventureiro.glb: personagem de teste com esqueleto
# humano completo (coxa, canela, pe, braco, antebraco, mao, pescoco, cabeca)
# e as animacoes Idle, Walk, Run, Jump, Fall e Land. Serve para o
# Movimento (estados automaticos e IK dos pes / olhar), docs/Movimento.md.
#
#   python3 tools/gerar_aventureiro.py Assets/Models/aventureiro.glb
#
# Frente = +Z, esquerda do personagem = +X, pes em y = 0, 1,80 m.
import json, math, struct, sys

out = sys.argv[1] if len(sys.argv) > 1 else "Assets/Models/aventureiro.glb"

# ---- Esqueleto (posicoes no espaco do modelo, pose de descanso) ----
bones = [
    # nome,          pai,          posicao
    ("Hips",        None,         (0.0, 0.95, 0.0)),
    ("Spine",       "Hips",       (0.0, 1.08, 0.0)),
    ("Chest",       "Spine",      (0.0, 1.28, 0.0)),
    ("Neck",        "Chest",      (0.0, 1.50, 0.0)),
    ("Head",        "Neck",       (0.0, 1.58, 0.0)),
    ("UpperArm.L",  "Chest",      (0.22, 1.45, 0.0)),
    ("LowerArm.L",  "UpperArm.L", (0.22, 1.17, 0.0)),
    ("Hand.L",      "LowerArm.L", (0.22, 0.93, 0.0)),
    ("UpperArm.R",  "Chest",      (-0.22, 1.45, 0.0)),
    ("LowerArm.R",  "UpperArm.R", (-0.22, 1.17, 0.0)),
    ("Hand.R",      "LowerArm.R", (-0.22, 0.93, 0.0)),
    ("UpperLeg.L",  "Hips",       (0.10, 0.92, 0.0)),
    ("LowerLeg.L",  "UpperLeg.L", (0.10, 0.50, 0.0)),
    ("Foot.L",      "LowerLeg.L", (0.10, 0.09, 0.0)),
    ("UpperLeg.R",  "Hips",       (-0.10, 0.92, 0.0)),
    ("LowerLeg.R",  "UpperLeg.R", (-0.10, 0.50, 0.0)),
    ("Foot.R",      "LowerLeg.R", (-0.10, 0.09, 0.0)),
]
index = {b[0]: i for i, b in enumerate(bones)}

# ---- Malha: caixas presas a um osso cada ----
SHIRT = (0.16, 0.55, 0.58, 1)
PANTS = (0.16, 0.2, 0.36, 1)
SKIN = (0.93, 0.74, 0.6, 1)
SHOE = (0.36, 0.22, 0.12, 1)
BELT = (0.12, 0.1, 0.09, 1)
HAIR = (0.25, 0.15, 0.08, 1)
EYE = (0.06, 0.06, 0.08, 1)

P, N, C, J, W, I = [], [], [], [], [], []

def box(bone, x0, x1, y0, y1, z0, z1, color):
    b = index[bone]
    faces = [
        ((1, 0, 0), [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]),
        ((-1, 0, 0), [(x0, y0, z1), (x0, y1, z1), (x0, y1, z0), (x0, y0, z0)]),
        ((0, 1, 0), [(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)]),
        ((0, -1, 0), [(x0, y0, z1), (x0, y0, z0), (x1, y0, z0), (x1, y0, z1)]),
        ((0, 0, 1), [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]),
        ((0, 0, -1), [(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)]),
    ]
    for n, quad in faces:
        start = len(P)
        for p in quad:
            P.append(p); N.append(n); C.append(color); J.append((b, 0, 0, 0)); W.append((1.0, 0.0, 0.0, 0.0))
        I.extend([start, start + 1, start + 2, start, start + 2, start + 3])

def limb(bone, cx, cz, y0, y1, w, d, color):
    box(bone, cx - w / 2, cx + w / 2, y0, y1, cz - d / 2, cz + d / 2, color)

box("Hips", -0.17, 0.17, 0.86, 1.02, -0.1, 0.1, PANTS)
box("Hips", -0.175, 0.175, 0.98, 1.03, -0.105, 0.105, BELT)
box("Spine", -0.16, 0.16, 1.03, 1.27, -0.095, 0.095, SHIRT)
box("Chest", -0.2, 0.2, 1.27, 1.49, -0.11, 0.11, SHIRT)
limb("Neck", 0, 0, 1.48, 1.58, 0.1, 0.1, SKIN)
box("Head", -0.11, 0.11, 1.57, 1.82, -0.12, 0.12, SKIN)
box("Head", -0.115, 0.115, 1.76, 1.85, -0.125, 0.11, HAIR)
box("Head", -0.06, -0.025, 1.69, 1.72, 0.12, 0.125, EYE)
box("Head", 0.025, 0.06, 1.69, 1.72, 0.12, 0.125, EYE)
box("Head", -0.02, 0.02, 1.63, 1.68, 0.12, 0.15, SKIN)      # nariz: mostra a frente
for s, x in (("L", 0.22), ("R", -0.22)):
    limb("UpperArm." + s, x, 0, 1.17, 1.47, 0.1, 0.11, SHIRT)
    limb("LowerArm." + s, x, 0, 0.94, 1.17, 0.085, 0.09, SKIN)
    limb("Hand." + s, x, 0.005, 0.83, 0.94, 0.07, 0.09, SKIN)
for s, x in (("L", 0.10), ("R", -0.10)):
    limb("UpperLeg." + s, x, 0, 0.5, 0.93, 0.14, 0.15, PANTS)
    limb("LowerLeg." + s, x, 0, 0.09, 0.5, 0.115, 0.125, PANTS)
    box("Foot." + s, x - 0.06, x + 0.06, 0.0, 0.1, -0.06, 0.18, SHOE)

# ---- Animacoes ----
def qx(deg):
    a = math.radians(deg) / 2
    return (math.sin(a), 0.0, 0.0, math.cos(a))

def qz(deg):
    a = math.radians(deg) / 2
    return (0.0, 0.0, math.sin(a), math.cos(a))

def qmul(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by,
            aw * by - ax * bz + ay * bw + az * bx,
            aw * bz + ax * by - ay * bx + az * bw,
            aw * bw - ax * bx - ay * by - az * bz)

FPS = 30
TAU = 2 * math.pi

def clip(name, length, pose, loop=True):
    """pose(t) -> {osso: rot quat} e opcional '_hips' = deslocamento y"""
    frames = max(2, int(round(length * FPS)) + 1)
    times = [length * i / (frames - 1) for i in range(frames)]
    samples = [pose(t if not loop or i < frames - 1 else 0.0) for i, t in enumerate(times)]
    tracks = {}
    for s in samples:
        for k in s:
            tracks.setdefault(k, [])
    for k in tracks:
        tracks[k] = [s.get(k, (0, 0, 0, 1) if k != "_hips" else 0.0) for s in samples]
    return (name, times, tracks)

# Andar: coxa +-26 graus, joelho dobra atras, bracos ao contrario.
def walk(t, T=1.0, legA=26, kneeA=38, armA=22, lean=3, bob=0.025, elbow=-12):
    ph = TAU * t / T
    r = {}
    r["UpperLeg.L"] = qx(-legA * math.sin(ph))
    r["UpperLeg.R"] = qx(legA * math.sin(ph))
    r["LowerLeg.L"] = qx(4 + kneeA * max(0.0, math.sin(ph - 1.2)) ** 1.0)
    r["LowerLeg.R"] = qx(4 + kneeA * max(0.0, math.sin(ph - 1.2 + math.pi)))
    r["Foot.L"] = qx(-6 * math.sin(ph))
    r["Foot.R"] = qx(6 * math.sin(ph))
    r["UpperArm.L"] = qmul(qz(6), qx(armA * math.sin(ph)))
    r["UpperArm.R"] = qmul(qz(-6), qx(-armA * math.sin(ph)))
    r["LowerArm.L"] = qx(elbow)
    r["LowerArm.R"] = qx(elbow)
    r["Spine"] = qx(lean)
    r["_hips"] = -bob * (0.5 + 0.5 * math.cos(2 * ph))
    return r

def run(t):
    return walk(t, T=0.66, legA=46, kneeA=85, armA=40, lean=12, bob=0.05, elbow=-75)

def idle(t):
    ph = TAU * t / 2.4
    return {
        "Spine": qx(1.5 * math.sin(ph)),
        "Chest": qx(1.0 * math.sin(ph)),
        "UpperArm.L": qz(5 + 2 * math.sin(ph)),
        "UpperArm.R": qz(-5 - 2 * math.sin(ph)),
        "LowerArm.L": qx(-8), "LowerArm.R": qx(-8),
        "LowerLeg.L": qx(3), "LowerLeg.R": qx(3),
        "_hips": -0.008 * (0.5 - 0.5 * math.cos(ph)),
    }

def jump(t, T=0.45):
    k = min(1.0, t / T)
    s = math.sin(k * math.pi / 2)
    return {
        "UpperLeg.L": qx(-45 * s), "UpperLeg.R": qx(-20 * s),
        "LowerLeg.L": qx(75 * s), "LowerLeg.R": qx(40 * s),
        "UpperArm.L": qz(70 * s), "UpperArm.R": qz(-70 * s),
        "LowerArm.L": qx(-30 * s), "LowerArm.R": qx(-30 * s),
        "Spine": qx(-6 * s),
    }

def fall(t):
    ph = TAU * t / 0.8
    return {
        "UpperLeg.L": qx(-20 + 8 * math.sin(ph)), "UpperLeg.R": qx(-10 - 8 * math.sin(ph)),
        "LowerLeg.L": qx(35), "LowerLeg.R": qx(25),
        "UpperArm.L": qz(95 + 10 * math.sin(ph)), "UpperArm.R": qz(-95 + 10 * math.sin(ph)),
        "LowerArm.L": qz(15 * math.sin(ph * 2)), "LowerArm.R": qz(-15 * math.sin(ph * 2)),
        "Spine": qx(4),
    }

def land(t, T=0.4):
    k = min(1.0, t / T)
    d = math.sin(k * math.pi) * (1.0 - 0.3 * k)    # agacha e volta
    return {
        "UpperLeg.L": qx(-55 * d), "UpperLeg.R": qx(-55 * d),
        "LowerLeg.L": qx(95 * d), "LowerLeg.R": qx(95 * d),
        "Foot.L": qx(-38 * d), "Foot.R": qx(-38 * d),
        "Spine": qx(18 * d),
        "UpperArm.L": qmul(qz(20 * d), qx(25 * d)), "UpperArm.R": qmul(qz(-20 * d), qx(25 * d)),
        "_hips": -0.2 * d,
    }

clips = [
    clip("Idle", 2.4, idle),
    clip("Walk", 1.0, walk),
    clip("Run", 0.66, run),
    clip("Jump", 0.45, jump, loop=False),
    clip("Fall", 0.8, fall),
    clip("Land", 0.4, land, loop=False),
]

# ---- Escreve o glTF binario ----
blob = bytearray()
views, accessors = [], []

def add_view(data, target=None):
    while len(blob) % 4:
        blob.append(0)
    off = len(blob)
    blob.extend(data)
    v = {"buffer": 0, "byteOffset": off, "byteLength": len(data)}
    if target:
        v["target"] = target
    views.append(v)
    return len(views) - 1

def add_acc(fmt, comp, count, typ, values, target=None, minmax=False):
    data = struct.pack("<" + fmt * (len(values)), *values)
    a = {"bufferView": add_view(data, target), "componentType": comp, "count": count, "type": typ}
    if minmax:
        n = len(values) // count
        a["min"] = [min(values[i::n]) for i in range(n)]
        a["max"] = [max(values[i::n]) for i in range(n)]
    accessors.append(a)
    return len(accessors) - 1

flat = lambda rows: [x for r in rows for x in r]
pos = add_acc("f", 5126, len(P), "VEC3", flat(P), 34962, True)
nor = add_acc("f", 5126, len(N), "VEC3", flat(N), 34962)
col = add_acc("f", 5126, len(C), "VEC4", flat(C), 34962)
jnt = add_acc("H", 5123, len(J), "VEC4", flat(J), 34962)
wgt = add_acc("f", 5126, len(W), "VEC4", flat(W), 34962)
idx = add_acc("H", 5123, len(I), "SCALAR", I, 34963)

ibm = []
for name, parent, p in bones:
    ibm += [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -p[0], -p[1], -p[2], 1]
ibm_acc = add_acc("f", 5126, len(bones), "MAT4", ibm)

nodes = [{"name": "Aventureiro", "mesh": 0, "skin": 0}, {"name": "Armature", "children": [2]}]
for i, (name, parent, p) in enumerate(bones):
    pp = bones[index[parent]][2] if parent else (0, 0, 0)
    nodes.append({"name": name, "translation": [round(p[k] - pp[k], 6) for k in range(3)]})
for i, (name, parent, p) in enumerate(bones):
    if parent:
        nodes[2 + index[parent]].setdefault("children", []).append(2 + i)

animations = []
for name, times, tracks in clips:
    tin = add_acc("f", 5126, len(times), "SCALAR", times, None, True)
    channels, samplers = [], []
    for bone, values in tracks.items():
        if bone == "_hips":
            base = bones[index["Hips"]][2]
            vals = flat([(base[0], base[1] + v, base[2]) for v in values])
            out_acc = add_acc("f", 5126, len(values), "VEC3", vals)
            node, path = 2 + index["Hips"], "translation"
        else:
            out_acc = add_acc("f", 5126, len(values), "VEC4", flat(values))
            node, path = 2 + index[bone], "rotation"
        samplers.append({"input": tin, "output": out_acc, "interpolation": "LINEAR"})
        channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": path}})
    animations.append({"name": name, "channels": channels, "samplers": samplers})

gltf = {
    "asset": {"version": "2.0", "generator": "Vertex tools/gerar_aventureiro.py"},
    "scene": 0,
    "scenes": [{"nodes": [0, 1]}],
    "nodes": nodes,
    "meshes": [{"name": "Aventureiro", "primitives": [{"attributes": {"POSITION": pos, "NORMAL": nor, "COLOR_0": col, "JOINTS_0": jnt, "WEIGHTS_0": wgt}, "indices": idx, "material": 0}]}],
    "materials": [{"name": "Aventureiro", "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 0.0, "roughnessFactor": 0.75}}],
    "skins": [{"joints": [2 + i for i in range(len(bones))], "inverseBindMatrices": ibm_acc, "skeleton": 2}],
    "animations": animations,
    "accessors": accessors,
    "bufferViews": views,
    "buffers": [{"byteLength": len(blob)}],
}

js = json.dumps(gltf, separators=(",", ":")).encode()
while len(js) % 4:
    js += b" "
while len(blob) % 4:
    blob.append(0)
total = 12 + 8 + len(js) + 8 + len(blob)
with open(out, "wb") as f:
    f.write(struct.pack("<III", 0x46546C67, 2, total))
    f.write(struct.pack("<II", len(js), 0x4E4F534A)); f.write(js)
    f.write(struct.pack("<II", len(blob), 0x004E4942)); f.write(blob)
print(out, len(P), "vertices,", len(bones), "ossos,", len(clips), "animacoes")

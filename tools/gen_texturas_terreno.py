"""Gera texturas de chao que repetem sem emenda (terra, pedra, areia, neve, cascalho)
e os normal maps (relevo) de pedra, terra e cascalho.
Uso: python3 tools/gen_texturas_terreno.py  (grava em Assets/Textures)"""
import numpy as np
from PIL import Image
import os

N = 256
rng = np.random.default_rng(3)

def tile_noise(scale, seed):
    """Ruido que repete nas bordas (soma de senos com fases aleatorias)."""
    r = np.random.default_rng(seed)
    y, x = np.mgrid[0:N, 0:N] / N * 2 * np.pi
    out = np.zeros((N, N))
    amp = 1.0
    freq = scale
    for _ in range(5):
        for _ in range(6):
            fx, fy = r.integers(-freq, freq + 1, 2)
            ph = r.uniform(0, 2 * np.pi)
            out += amp * np.sin(fx * x + fy * y + ph)
        amp *= 0.5
        freq *= 2
    out -= out.min(); out /= out.max()
    return out

def speckle(seed, density):
    r = np.random.default_rng(seed)
    return (r.random((N, N)) < density).astype(float)

def save(name, rgb):
    rgb = np.clip(rgb, 0, 255).astype(np.uint8)
    path = os.path.join(os.path.dirname(__file__), "..", "Assets", "Textures", name)
    Image.fromarray(rgb, "RGB").save(path, optimize=True)
    print("gravado", os.path.normpath(path))

def colorize(t, dark, light):
    dark = np.array(dark, float); light = np.array(light, float)
    return dark + (light - dark) * t[..., None]

# Terra: marrom com manchas e pedrinhas.
t = tile_noise(2, 1) * 0.7 + tile_noise(8, 2) * 0.3
terra = colorize(t, (82, 58, 38), (140, 104, 70))
terra += speckle(5, 0.015)[..., None] * 40
save("terra.png", terra)

# Pedra: cinza com veios.
t = tile_noise(3, 11) * 0.6 + tile_noise(12, 12) * 0.4
veios = np.abs(tile_noise(4, 13) - 0.5) < 0.03
pedra = colorize(t, (88, 88, 92), (160, 158, 156))
pedra[veios] *= 0.7
save("pedra.png", pedra)

# Areia: bege claro, granulado fino.
t = tile_noise(4, 21) * 0.4 + rng.random((N, N)) * 0.6
areia = colorize(t, (190, 168, 120), (232, 214, 170))
save("areia.png", areia)

# Neve: branco azulado.
t = tile_noise(3, 31) * 0.7 + rng.random((N, N)) * 0.3
neve = colorize(t, (205, 215, 230), (250, 252, 255))
save("neve.png", neve)

# ---- Relevo (normal maps) e cascalho: usados pela pintura com 8 camadas ----
def normal_from_height(h, strength):
    """Normal map (padrao OpenGL, Y para cima) de um mapa de altura que repete."""
    dx = (np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)) * strength
    dy = (np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)) * strength
    n = np.stack([-dx, dy, np.ones_like(h)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return (n * 0.5 + 0.5) * 255

# Cascalho: pedrinhas redondas claras com frestas escuras.
r = np.random.default_rng(41)
yy, xx = np.mgrid[0:N, 0:N]
altura = np.zeros((N, N))
for _ in range(260):
    cx, cy = r.uniform(0, N, 2)
    rad = r.uniform(5, 13)
    dxp = np.minimum(np.abs(xx - cx), N - np.abs(xx - cx))
    dyp = np.minimum(np.abs(yy - cy), N - np.abs(yy - cy))
    d = np.sqrt(dxp ** 2 + (dyp * r.uniform(0.7, 1.3)) ** 2) / rad
    altura = np.maximum(altura, np.clip(1 - d ** 2, 0, 1) ** 0.5 * r.uniform(0.6, 1.0))
tom = tile_noise(6, 42)
cascalho = colorize(altura * 0.75 + tom * 0.25, (52, 48, 44), (178, 170, 158))
save("cascalho.png", cascalho)
save("cascalho_normal.png", normal_from_height(altura, 6.0))

# Relevo da pedra e da terra (a partir das mesmas texturas de cor).
pedra_h = np.asarray(Image.open(os.path.join(os.path.dirname(__file__), "..", "Assets", "Textures", "pedra.png")).convert("L"), float) / 255
save("pedra_normal.png", normal_from_height(pedra_h, 5.0))
terra_h = np.asarray(Image.open(os.path.join(os.path.dirname(__file__), "..", "Assets", "Textures", "terra.png")).convert("L"), float) / 255
save("terra_normal.png", normal_from_height(terra_h, 3.0))

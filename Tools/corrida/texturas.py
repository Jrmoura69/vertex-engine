# Parte do jogo de corrida de exemplo (docs/Corrida.md).
import numpy as np, sys
from PIL import Image, ImageFilter
out = sys.argv[1]
rng = np.random.default_rng(7)

def fbm(n, octaves=6, persistence=0.55, seed=0):
    # ruido 1/f periodico (emenda perfeita nas bordas)
    r = np.random.default_rng(seed)
    fx = np.fft.fftfreq(n)[None, :]; fy = np.fft.fftfreq(n)[:, None]
    f = np.sqrt(fx * fx + fy * fy); f[0, 0] = 1.0
    beta = 1.0 + (1.0 - persistence) * 1.6
    spec = (r.normal(size=(n, n)) + 1j * r.normal(size=(n, n))) / f ** beta
    spec[0, 0] = 0
    a = np.real(np.fft.ifft2(spec))
    a = (a - a.min()) / (a.max() - a.min())
    return a

N = 1024
# ---- asfalto: base + pedrinhas + manchas de desgaste ----
base = 0.23 + 0.06 * (fbm(N, 6, 0.6, 1) - 0.5)
grain = rng.random((N, N))
speck = (grain > 0.985) * 0.18 - (grain < 0.02) * 0.07
noise = (rng.random((N, N)) - 0.5) * 0.06
h = base + speck + noise
u = (np.arange(N) + 0.5) / N
U = np.tile(u, (N, 1))            # coluna = atravessando a pista
V = np.tile(u[:, None], (1, N))   # linha = ao longo
# trilhas dos pneus (mais escuras e lisas)
for c in (0.22, 0.36, 0.64, 0.78):
    h -= 0.035 * np.exp(-((U - c) / 0.045) ** 2)
img = np.clip(h, 0, 1)
rgb = np.stack([img * 0.97, img * 0.98, img * 1.02], -1)
# faixas: bordas brancas continuas, centro tracejado (3 m pintado a cada 12 m = 0.25)
line_w = 0.15 / 11.0
paint = np.zeros((N, N))
for c in (0.06, 0.94):
    paint = np.maximum(paint, (np.abs(U - c) < line_w * 0.5).astype(float))
paint = np.maximum(paint, ((np.abs(U - 0.5) < line_w * 0.5) & (V < 0.25)).astype(float))
paint = Image.fromarray((paint * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2))
paint = np.asarray(paint).astype(float) / 255.0
wear = 0.75 + 0.25 * fbm(N, 5, 0.6, 3)          # tinta gasta
paint *= np.clip(wear + (rng.random((N, N)) - 0.5) * 0.3, 0, 1)
white = np.array([0.86, 0.86, 0.82])
rgb = rgb * (1 - paint[..., None]) + white * paint[..., None]
Image.fromarray((np.clip(rgb, 0, 1) * 255).astype(np.uint8)).save(f"{out}/asfalto.png")
# normal map a partir da altura
H = h + paint * 0.02
dx = (np.roll(H, -1, 1) - np.roll(H, 1, 1)) * 6.0
dy = (np.roll(H, -1, 0) - np.roll(H, 1, 0)) * 6.0
nz = np.ones_like(H)
n = np.stack([-dx, -dy, nz], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
Image.fromarray(((n * 0.5 + 0.5) * 255).astype(np.uint8)).save(f"{out}/asfalto_normal.png")

# ---- zebra (meio-fio de corrida): faixas vermelhas e brancas ao longo ----
Z = 512
v = (np.arange(Z) + 0.5) / Z
stripe = (np.floor(v * 2) % 2 == 0)
z = np.zeros((Z, 64, 3))
z[stripe] = [0.78, 0.08, 0.06]
z[~stripe] = [0.92, 0.92, 0.9]
z *= (0.9 + 0.1 * rng.random((Z, 64, 1)))
Image.fromarray((np.clip(z, 0, 1) * 255).astype(np.uint8)).save(f"{out}/zebra.png")

# ---- roda: metade pneu (borracha com sulcos), metade aro (prata) ----
R = 256
r = np.zeros((R, R, 3))
tread = 0.07 + 0.03 * (np.sin(np.arange(R) / R * np.pi * 48) > 0)[:, None]
r[:, :R // 2] = np.repeat(tread[:, :, None], 3, -1) * np.ones((R, R // 2, 3))
r[:, R // 2:] = [0.72, 0.73, 0.75]
r[:, R // 2:] *= (0.85 + 0.15 * rng.random((R, R // 2, 1)))
Image.fromarray((np.clip(r, 0, 1) * 255).astype(np.uint8)).save(f"{out}/roda.png")
print("texturas ok")

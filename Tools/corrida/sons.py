# Parte do jogo de corrida de exemplo (docs/Corrida.md).
import numpy as np, wave, sys
out = sys.argv[1]
SR = 44100
def save(name, x):
    x = x / (np.max(np.abs(x)) + 1e-9) * 0.9
    d = (x * 32767).astype(np.int16)
    with wave.open(f"{out}/{name}", "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes(d.tobytes())
rng = np.random.default_rng(3)
# motor: 2 s, 55 Hz (110 ciclos exatos = loop sem emenda), pulsos de combustao
T = 2.0; n = int(SR * T); t = np.arange(n) / SR
f0 = 55.0
x = np.zeros(n)
for k in range(1, 18):
    amp = 1.0 / k ** 0.75
    if k % 2 == 0: amp *= 1.3          # 4 cilindros: segundo harmonico forte
    x += amp * np.sin(2 * np.pi * f0 * k * t + rng.random() * 6.28)
x *= 1.0 + 0.25 * np.sin(2 * np.pi * f0 * 0.5 * t)     # desbalanco
noise = rng.normal(0, 1, n)
# ruido filtrado (escapamento), periodico: filtro circular via FFT
spec = np.fft.rfft(noise); freqs = np.fft.rfftfreq(n, 1 / SR)
spec *= np.exp(-((freqs - 250) / 300) ** 2)
x += 2.5 * np.fft.irfft(spec, n) / np.std(np.fft.irfft(spec, n)) * 0.08
save("motor.wav", x)
# pneu cantando: ruido em faixa + tom, 1.5 s com emenda suave
n = int(SR * 1.5); t = np.arange(n) / SR
noise = rng.normal(0, 1, n)
spec = np.fft.rfft(noise); freqs = np.fft.rfftfreq(n, 1 / SR)
spec *= np.exp(-((freqs - 1800) / 700) ** 2)
y = np.fft.irfft(spec, n)
y = y / np.std(y) + 0.6 * np.sin(2 * np.pi * 900 * t * (1 + 0.01 * np.sin(2 * np.pi * 6 * t)))
save("pneu.wav", y)
print("sons ok")

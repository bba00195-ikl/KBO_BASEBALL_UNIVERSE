"""이어 붙는 표면 무늬(콘크리트·잔디·흙·금속·얼룩)를 계산으로 만든다. 사진이나 외부 자료를 쓰지 않는다.

  blender -b --factory-startup --python tools/stadium/textures.py -- <출력 폴더>

T_<이름>_D: R 밝기(0.5 가 기준), G 거칠기(0.5 가 기준), B 색조 치우침. T_<이름>_N: 노멀(DirectX 방향).
"""
import os
import sys

import bpy
import numpy as np

OUT = sys.argv[sys.argv.index("--") + 1]
N = 1024
rng = np.random.default_rng(2026)
fx, fy = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.fftfreq(N) * N)
freq = np.hypot(fx, fy)


def noise(power, low=1, high=N, sx=1.0, sy=1.0):
    """주파수를 깎은 잡음. 푸리에 공간에서 만들어 저절로 이어진다. 평균 0, 표준편차 1."""
    f = np.hypot(fx * sx, fy * sy)
    amp = np.where((f >= low) & (f <= high), np.maximum(f, 1) ** -power, 0)
    h = np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * amp).real
    return (h - h.mean()) / h.std()


def save(name, data):
    img = bpy.data.images.new(name, N, N, alpha=False, float_buffer=False, is_data=True)
    rgba = np.ones((N, N, 4), np.float32)
    rgba[..., :3] = np.clip(data, 0, 1)
    img.pixels.foreach_set(rgba[::-1].ravel())
    img.filepath_raw = os.path.join(OUT, name + ".png")
    img.file_format = "PNG"
    img.save()


def normal(name, h, strength):
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * strength
    dy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * strength
    n = np.dstack([-dx, -dy, np.ones_like(h)])
    n /= np.linalg.norm(n, axis=2, keepdims=True)
    save(f"T_{name}_N", n * 0.5 + 0.5)


def detail(name, bright, rough, hue):
    save(f"T_{name}_D", np.dstack([bright, rough, hue]))


os.makedirs(OUT, exist_ok=True)

# 콘크리트: 얼룩, 고운 알갱이, 기포 구멍, 실금
blot, grain = noise(1.6, 2, 60), noise(0.3, 120)
pit = np.zeros((N, N))
yy, xx = np.mgrid[0:N, 0:N]
for x, y, r in zip(rng.integers(0, N, 420), rng.integers(0, N, 420), rng.uniform(1.0, 3.2, 420)):
    ys, xs = np.mgrid[-5:6, -5:6]
    pit[(y + ys) % N, (x + xs) % N] = np.maximum(pit[(y + ys) % N, (x + xs) % N], np.clip(1.3 - np.hypot(xs, ys) / r, 0, 1))
crack = np.clip(1 - np.abs(noise(1.9, 2, 200)) * 60, 0, 1) * (noise(1.5, 2, 12) > 0.9)
detail("Concrete", 0.5 + 0.055 * blot + 0.030 * grain - 0.20 * pit - 0.16 * crack, 0.5 + 0.05 * blot, 0.5 + 0.05 * noise(1.6, 2, 30))
normal("Concrete", 0.25 * grain + 0.5 * noise(1.2, 8, 200) - 3.0 * pit - 2.0 * crack, 0.10)

# 잔디: 잎 9만 개를 그려 높이가 높은 것이 위에 온다 (한 장이 2m)
h, tint = np.zeros((N, N)), np.zeros((N, N))
count = 90000
px, py = rng.uniform(0, N, count), rng.uniform(0, N, count)
ang, length = rng.uniform(0, 2 * np.pi, count), rng.uniform(10, 24, count)
top, shade = rng.uniform(0.35, 1.0, count), rng.uniform(-1, 1, count)
for t in np.linspace(0, 1, 26):
    ix = (px + np.cos(ang) * length * t).astype(int) % N
    iy = (py + np.sin(ang) * length * t).astype(int) % N
    z = top * (0.25 + 0.75 * np.sin(np.pi * min(t * 0.75 + 0.05, 1)))
    order = np.argsort(z)
    ix, iy, zz, sh = ix[order], iy[order], z[order], shade[order]
    keep = zz > h[iy, ix]
    h[iy[keep], ix[keep]] = zz[keep]
    tint[iy[keep], ix[keep]] = sh[keep]
detail("Grass", 0.18 + 0.40 * h + 0.07 * tint + 0.02 * noise(1.5, 2, 30), 0.5 - 0.12 * h, 0.5 + 0.22 * tint)
normal("Grass", h, 1.5)

# 흙: 고운 알갱이와 작은 돌
fine, clod = noise(0.1, 150), noise(1.1, 12, 160)
stone = np.clip(noise(0.6, 60, 200) - 2.1, 0, 1)
detail("Dirt", 0.5 + 0.05 * fine + 0.06 * clod + 0.14 * stone, 0.5 + 0.04 * fine, 0.5 + 0.06 * noise(1.5, 2, 40))
normal("Dirt", 0.3 * fine + 0.7 * clod + 1.5 * stone, 0.22)

# 칠한 금속·플라스틱: 거의 매끈하고 잔흠집만
scratch = noise(0.6, 20, N, 0.06, 1.0)
detail("Paint", 0.5 + 0.018 * noise(1.4, 2, 80) + 0.010 * scratch, 0.5 + 0.07 * noise(1.4, 3, 120), np.full((N, N), 0.5))
normal("Paint", 0.15 * scratch + 0.6 * noise(1.6, 6, 80), 0.03)

# 큰 얼룩: 넓은 면이 한 색으로 보이지 않게 한다
detail("Macro", 0.5 + 0.11 * noise(1.5, 1, 90), 0.5 + 0.08 * noise(1.5, 1, 60), 0.5 + 0.10 * noise(1.7, 1, 40))
print("완료", OUT)

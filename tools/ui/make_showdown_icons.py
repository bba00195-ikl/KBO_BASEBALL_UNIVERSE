"""쇼다운 관문 아이콘 (data/ui/club/sd_gate.png · sd_boss.png). 더쇼 쇼다운처럼 빨간 칸에 얼굴 가린 선수 그림.
상대가 누군지 숨기려고 쓴다. 직접 그린 도형만 쓴다 (상표·실제 그림 없음).
python tools/ui/make_showdown_icons.py"""
import math, os, sys
from PIL import Image, ImageDraw

SS = 4
W = 512 * SS
INK = (22, 26, 34, 255)
WHITE = (250, 250, 250, 255)
OUT = os.path.join(os.path.dirname(__file__), "..", "..", "data", "ui", "club")


def bg(dark, light):
    im = Image.new("RGBA", (W, W))
    px = im.load()
    for y in range(W):
        for x in range(W):
            t = (x + y) / (2 * W)
            band = ((x - y) // (70 * SS)) % 2
            k = 0.08 if band else 0.0
            px[x, y] = tuple(int(dark[i] + (light[i] - dark[i]) * min(1, t * 1.3 + k)) for i in range(3)) + (255,)
    return im


def poly_rot(cx, cy, w, h, ang):
    c, s = math.cos(ang), math.sin(ang)
    pts = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
    return [(cx + x * c - y * s, cy + x * s + y * c) for x, y in pts]


def bat(d, ang):
    # 손잡이는 아래, 굵은 끝은 위 모서리 쪽 (두 방망이가 머리 뒤에서 X 로 엇갈린다)
    cx, cy = W * 0.5, W * 0.52
    L = W * 0.92
    ux, uy = math.sin(ang), -math.cos(ang)
    px_, py_ = -uy, ux
    top = (cx + ux * L / 2, cy + uy * L / 2)
    bot = (cx - ux * L / 2, cy - uy * L / 2)
    def at(t, w):
        x = bot[0] + (top[0] - bot[0]) * t
        y = bot[1] + (top[1] - bot[1]) * t
        return (x + px_ * w / 2, y + py_ * w / 2), (x - px_ * w / 2, y - py_ * w / 2)
    prof = [(0.0, 0.034), (0.45, 0.04), (0.75, 0.085), (0.97, 0.10)]
    left = [at(t, W * w)[0] for t, w in prof]
    right = [at(t, W * w)[1] for t, w in prof]
    d.polygon(left + right[::-1], fill=WHITE, outline=INK, width=6 * SS)
    r = W * 0.05
    d.ellipse((top[0] - r, top[1] - r, top[0] + r, top[1] + r), fill=WHITE, outline=INK, width=6 * SS)
    ins = 0.10 - 14 * SS / W
    d.polygon([at(1.0, W * ins)[0], at(1.0, W * ins)[1], at(0.88, W * (ins - 0.008))[1], at(0.88, W * (ins - 0.008))[0]], fill=WHITE)
    r2 = W * ins / 2
    d.ellipse((top[0] - r2, top[1] - r2, top[0] + r2, top[1] + r2), fill=WHITE)
    r = W * 0.03
    d.ellipse((bot[0] - r, bot[1] - r, bot[0] + r, bot[1] + r), fill=WHITE, outline=INK, width=6 * SS)


def head(d, cx, cy, s, shoulders=True):
    if shoulders:
        d.rounded_rectangle((cx - 0.34 * s, cy + 0.30 * s, cx + 0.34 * s, cy + 0.66 * s), radius=0.14 * s, fill=WHITE, outline=INK, width=7 * SS)
        d.polygon([(cx - 0.09 * s, cy + 0.30 * s), (cx, cy + 0.43 * s), (cx + 0.09 * s, cy + 0.30 * s)], fill=INK)
    # 얼굴
    d.ellipse((cx - 0.20 * s, cy - 0.14 * s, cx + 0.20 * s, cy + 0.36 * s), fill=WHITE, outline=INK, width=7 * SS)
    # 야구 모자: 둥근 윗부분, 꼭대기 단추, 앞으로 나온 챙
    d.chord((cx - 0.22 * s, cy - 0.38 * s, cx + 0.22 * s, cy + 0.04 * s), 180, 360, fill=WHITE, outline=INK, width=7 * SS)
    d.line((cx, cy - 0.38 * s, cx, cy - 0.17 * s), fill=INK, width=4 * SS)
    d.line((cx - 0.11 * s, cy - 0.34 * s, cx - 0.08 * s, cy - 0.17 * s), fill=INK, width=3 * SS)
    d.line((cx + 0.11 * s, cy - 0.34 * s, cx + 0.08 * s, cy - 0.17 * s), fill=INK, width=3 * SS)
    d.ellipse((cx - 0.03 * s, cy - 0.415 * s, cx + 0.03 * s, cy - 0.37 * s), fill=WHITE, outline=INK, width=4 * SS)
    d.ellipse((cx - 0.25 * s, cy - 0.205 * s, cx + 0.25 * s, cy - 0.085 * s), fill=(214, 218, 224, 255), outline=INK, width=7 * SS)
    # 얼굴을 가린 검은 띠 (누군지 모름)
    d.rounded_rectangle((cx - 0.205 * s, cy - 0.02 * s, cx + 0.205 * s, cy + 0.17 * s), radius=0.06 * s, fill=INK)
    for sx in (-1, 1):
        d.ellipse((cx + sx * 0.10 * s - 0.05 * s, cy + 0.045 * s, cx + sx * 0.10 * s + 0.05 * s, cy + 0.095 * s), fill=WHITE)


def gate():
    im = bg((150, 14, 22), (226, 36, 44))
    d = ImageDraw.Draw(im)
    bat(d, math.radians(-38))
    bat(d, math.radians(38))
    head(d, W * 0.5, W * 0.44, W * 0.66)
    return im


def boss():
    im = bg((92, 6, 12), (200, 22, 30))
    d = ImageDraw.Draw(im)
    s = W * 0.70
    cx, cy = W * 0.5, W * 0.40
    # 보스는 유니폼 상체까지 크게 (단추 줄)
    d.rounded_rectangle((cx - 0.52 * s, cy + 0.30 * s, cx + 0.52 * s, cy + 1.10 * s), radius=0.22 * s, fill=WHITE, outline=INK, width=7 * SS)
    d.polygon([(cx - 0.13 * s, cy + 0.30 * s), (cx, cy + 0.46 * s), (cx + 0.13 * s, cy + 0.30 * s)], fill=INK)
    d.line((cx, cy + 0.46 * s, cx, cy + 1.10 * s), fill=INK, width=5 * SS)
    for k in range(3):
        y = cy + (0.58 + k * 0.13) * s
        d.ellipse((cx - 0.03 * s, y - 0.022 * s, cx + 0.03 * s, y + 0.022 * s), fill=INK)
    head(d, cx, cy, s, shoulders=False)
    g = 10 * SS
    d.rectangle((g // 2, g // 2, W - g // 2, W - g // 2), outline=(245, 184, 31, 255), width=g)
    return im


os.makedirs(OUT, exist_ok=True)
for name, fn in (("sd_gate.png", gate), ("sd_boss.png", boss)):
    fn().resize((512, 512), Image.LANCZOS).save(os.path.join(OUT, name))
    print("saved", name)


def locked(src):
    """잠긴 관문: 어두운 회색으로 바꾸고 가운데 자물쇠 (더쇼처럼)"""
    g = src.convert("L").point(lambda v: int(58 + v * 0.36))
    im = Image.merge("RGBA", (g, g, g, Image.new("L", g.size, 255)))
    d = ImageDraw.Draw(im)
    w = im.size[0]
    cx, cy = w * 0.5, w * 0.50
    s = w * 0.30
    d.arc((cx - s * 0.36, cy - s * 0.75, cx + s * 0.36, cy - s * 0.02), 180, 360, fill=WHITE, width=int(s * 0.16))
    d.line((cx - s * 0.36 + s * 0.08, cy - s * 0.40, cx - s * 0.36 + s * 0.08, cy - s * 0.05), fill=WHITE, width=int(s * 0.16))
    d.line((cx + s * 0.36 - s * 0.08, cy - s * 0.40, cx + s * 0.36 - s * 0.08, cy - s * 0.05), fill=WHITE, width=int(s * 0.16))
    d.rounded_rectangle((cx - s * 0.55, cy - s * 0.12, cx + s * 0.55, cy + s * 0.62), radius=s * 0.14, fill=WHITE)
    d.ellipse((cx - s * 0.09, cy + s * 0.10, cx + s * 0.09, cy + s * 0.28), fill=(70, 74, 80, 255))
    d.rectangle((cx - s * 0.035, cy + s * 0.22, cx + s * 0.035, cy + s * 0.42), fill=(70, 74, 80, 255))
    return im


for name in ("sd_gate", "sd_boss"):
    src = Image.open(os.path.join(OUT, name + ".png")).convert("RGBA")
    locked(src).save(os.path.join(OUT, name + "_lock.png"))
    print("saved", name + "_lock.png")

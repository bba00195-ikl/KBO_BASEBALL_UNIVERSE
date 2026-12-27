"""다이아몬드 클럽 화면 그림 (2026-12-23): 밝은 배경과 카드 뒷면을 좌표로 그린다. 사진·상표 없음.

  python tools/logo/make_club_art.py
  data/ui/club/bg_light.png        클럽 모든 화면 배경 (밝은 회청색 그라데이션 + 옅은 사선·마름모 무늬)
  data/ui/club/card_back_kbo.png   팩 열기 카드 뒷면 (남색 판, 마름모 격자, 금색 이중 테, 가운데 로고)
"""
import random
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter, ImageChops

import make_logo

ROOT = Path(__file__).resolve().parents[2]
UI = ROOT / "data/ui/club"
GOLD = (251, 197, 42)


def lerp(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def gradient(w, h, top, bottom, diag=0.35):
    """위에서 아래로(조금 사선) 두 색을 섞는다."""
    g = Image.new("RGB", (w, h))
    px = g.load()
    for y in range(h):
        for x in range(w):
            t = (y / h) * (1 - diag) + (x / w) * diag
            px[x, y] = lerp(top, bottom, t)
    return g


def grain(img, amount=2, seed=7):
    """띠 무늬(밴딩)가 안 보이게 아주 작은 알갱이를 더한다."""
    rnd = random.Random(seed)
    w, h = img.size
    up = Image.new("L", (w, h))
    up.putdata([rnd.randint(0, amount) for _ in range(w * h)])
    down = Image.new("L", (w, h))
    down.putdata([rnd.randint(0, amount) for _ in range(w * h)])
    img = ImageChops.add(img, Image.merge("RGB", (up, up, up)))
    return ImageChops.subtract(img, Image.merge("RGB", (down, down, down)))


def overlay(base, draw_fn, blur=0, tint=(0, 0, 0)):
    """번지게 할 때 가장자리가 회색으로 끼지 않게 투명 칸도 그 색(tint)으로 채워 둔다."""
    layer = Image.new("RGBA", base.size, tint + (0,))
    draw_fn(ImageDraw.Draw(layer))
    if blur:
        layer = layer.filter(ImageFilter.GaussianBlur(blur))
    return Image.alpha_composite(base, layer)


def rhomb(cx, cy, r):
    return [(cx, cy - r), (cx + r, cy), (cx, cy + r), (cx - r, cy)]


def background():
    W, H = 1920, 1080
    img = gradient(W, H, (246, 248, 251), (214, 222, 232)).convert("RGBA")
    # 사선 띠: 아주 옅게 번갈아
    def stripes(d):
        for i in range(-H, W + H, 160):
            d.polygon([(i, 0), (i + 70, 0), (i + 70 - H, H), (i - H, H)], fill=(255, 255, 255, 22))
    img = overlay(img, stripes)
    # 오른쪽의 큰 마름모 두 겹 (로고 다이아몬드를 닮게), 남색으로 옅게
    def diamonds(d):
        d.polygon(rhomb(1480, 600, 760), outline=(20, 40, 70, 16), width=26)
        d.polygon(rhomb(1480, 600, 600), outline=(20, 40, 70, 10), width=10)
        d.polygon(rhomb(1480, 600, 440), outline=(251, 197, 42, 22), width=4)
    img = overlay(img, diamonds, blur=1.5, tint=(20, 40, 70))
    # 위 가운데 흰 빛, 아래 가장자리는 조금 어둡게
    def light(d):
        d.ellipse((360, -520, 1560, 420), fill=(255, 255, 255, 120))
    img = overlay(img, light, blur=160, tint=(255, 255, 255))
    def vignette(d):
        d.rectangle((0, H - 120, W, H), fill=(40, 60, 90, 18))
    img = overlay(img, vignette, blur=90, tint=(40, 60, 90))
    return grain(img.convert("RGB"), 2)


def card_back():
    W, H = 600, 800
    img = gradient(W, H, (30, 46, 70), (11, 18, 30), diag=0.2).convert("RGBA")
    # 마름모 격자
    def lattice(d):
        for i in range(-H, W + H, 36):
            d.line([(i, 0), (i + H, H)], fill=(255, 255, 255, 14), width=1)
            d.line([(i, H), (i + H, 0)], fill=(255, 255, 255, 14), width=1)
    img = overlay(img, lattice)
    # 가운데 둥근 빛, 가장자리 어둡게
    def glow(d):
        d.ellipse((60, 160, 540, 640), fill=(70, 110, 170, 90))
    img = overlay(img, glow, blur=70, tint=(70, 110, 170))
    def edge(d):
        d.rectangle((0, 0, W, H), outline=(0, 0, 0, 120), width=60)
    img = overlay(img, edge, blur=40)
    # 사선 포일 빛
    def sheen(d):
        d.polygon([(-100, 520), (700, -120), (700, 40), (-100, 680)], fill=(255, 255, 255, 26))
    img = overlay(img, sheen, blur=30, tint=(255, 255, 255))
    # 가운데 금색 마름모 두 겹
    def mark(d):
        d.polygon(rhomb(W // 2, H // 2, 230), outline=GOLD + (60,), width=3)
        d.polygon(rhomb(W // 2, H // 2, 250), outline=GOLD + (28,), width=1)
    img = overlay(img, mark)
    # 금색 이중 테와 네 귀퉁이 작은 마름모
    def frame(d):
        d.rectangle((16, 16, W - 17, H - 17), outline=GOLD + (230,), width=4)
        d.rectangle((30, 30, W - 31, H - 31), outline=GOLD + (110,), width=1)
        for x, y in ((30, 30), (W - 31, 30), (30, H - 31), (W - 31, H - 31)):
            d.polygon(rhomb(x, y, 9), fill=GOLD + (255,))
        for x, y in ((W // 2, 30), (W // 2, H - 31)):
            d.polygon(rhomb(x, y, 6), fill=GOLD + (200,))
    img = overlay(img, frame)
    # 로고 (판 없음, 흰 글자)
    logo = make_logo.png(300, make_logo.WHITE, False)
    img.alpha_composite(logo, ((W - 300) // 2, (H - 300) // 2 + 10))
    return img.convert("RGB")


if __name__ == "__main__":
    UI.mkdir(parents=True, exist_ok=True)
    background().save(UI / "bg_light.png", optimize=True)
    card_back().save(UI / "card_back_kbo.png", optimize=True)

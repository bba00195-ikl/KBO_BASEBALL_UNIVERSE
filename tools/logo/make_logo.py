"""KBO Prime 공식 로고 (2026-12-21 확정) 를 좌표에서 만든다.

  python tools/logo/make_logo.py
  docs/logo/kbo_prime_logo.svg, _tile.svg     벡터 원본 (투명 / 검정 판)
  docs/logo/kbo_prime_logo_2048.png           투명 배경 (어두운 화면용)
  docs/logo/kbo_prime_logo_light_2048.png     투명 배경, 글자 남색 (밝은 화면용)
  docs/logo/kbo_prime_logo_tile_2048.png      검정 판
  data/ui/logo/kbo_prime.png                  게임 첫 화면용 검정 판
  data/ui/logo/kbo_prime_cut(_light).png      게임용 누끼 (판 없음, 글자 흰색 / 남색)
"""
from pathlib import Path
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[2]
SIZE = 732
GOLD, WHITE, INK, BLACK = "#FBC52A", "#FFFFFF", "#141B27", "#000000"

# 다이아몬드: 가운데 (366,293), 꼭짓점까지 230. 베이스는 꼭짓점의 마름모
CX, CY, R, LINE, BASE = 366, 293, 230, 15, 31


def rhomb(x, y, r):
    return [(x, y - r), (x + r, y), (x, y + r), (x - r, y)]


W = LINE / 2 * 2 ** 0.5
PLATE = [(326, 464), (406, 464), (406, 510), (366, 549), (326, 510)]
# P 는 양쪽 테두리와의 간격이 같도록 조금 줄이고 홈플레이트 쪽으로 옮겼다
P = [((x - 374) * 0.96 + 388, (y - 317) * 0.96 + 323) for x, y in [(264, 192), (468, 192), (504, 228), (490, 305), (442, 338), (334, 338), (294, 438), (245, 389),
                                  (286, 279), (429, 279), (434, 275), (441, 252), (434, 245), (299, 245)]]
T, B = 575, 640  # 글자 위·아래
# (바깥, [구멍])
LETTERS = [
    ([(56, T), (73, T), (73, 600), (84, 600), (111, T), (135, T), (100, 607), (135, B), (112, B), (84, 614), (73, 614), (73, B), (56, B)], []),
    ([(142, T), (202, T), (212, 584), (212, 600), (207, 607), (212, 613), (212, 630), (202, B), (142, B)],
     [[(159, 589), (192, 589), (196, 592), (196, 597), (192, 601), (159, 601)], [(159, 614), (193, 614), (196, 617), (196, 622), (193, 625), (159, 625)]]),
    ([(236, T), (287, T), (298, 586), (298, 629), (287, B), (236, B), (225, 629), (225, 586)],
     [[(245, 589), (277, 589), (281, 593), (281, 621), (277, 625), (245, 625), (241, 621), (241, 593)]]),
    ([(331, T), (389, T), (399, 585), (399, 609), (389, 619), (348, 619), (348, B), (331, B)],
     [[(348, 589), (379, 589), (383, 593), (383, 600), (379, 604), (348, 604)]]),
    ([(409, T), (467, T), (477, 584), (477, 609), (468, 619), (463, 620), (481, B), (460, B), (442, 620), (426, 620), (426, B), (409, B)],
     [[(426, 589), (458, 589), (461, 592), (461, 601), (458, 604), (426, 604)]]),
    ([(490, T), (506, T), (506, B), (490, B)], []),
    ([(518, T), (535, T), (562, 605), (590, T), (606, T), (606, B), (590, B), (590, 599), (563, 629), (535, 599), (535, B), (518, B)], []),
    ([(618, T), (680, T), (680, 589), (634, 589), (634, 601), (674, 601), (674, 614), (634, 614), (634, 625), (680, 625), (680, B), (618, B)], []),
]
SYMBOL = [(rhomb(CX, CY, R + W), [rhomb(CX, CY, R - W)])] + [(rhomb(x, y, BASE), []) for x, y in ((CX + R, CY), (CX, CY - R), (CX - R, CY))] + [(PLATE, []), (P, [])]


def svg(text, tile):
    def path(shape, color):
        d = "".join("M" + "L".join(f"{x:.2f},{y:.2f}" for x, y in ring) + "Z" for ring in [shape[0], *shape[1]])
        return f'<path fill="{color}" fill-rule="evenodd" d="{d}"/>'
    back = f'<rect width="{SIZE}" height="{SIZE}" fill="{BLACK}"/>' if tile else ""
    body = "".join(path(s, GOLD) for s in SYMBOL) + "".join(path(s, text) for s in LETTERS)
    return f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {SIZE} {SIZE}"><title>KBO Prime</title>{back}{body}</svg>\n'


def png(size, text, tile):
    big = size * 4 if size <= 1024 else size * 2
    k = big / SIZE
    mask = {GOLD: Image.new("L", (big, big), 0), text: Image.new("L", (big, big), 0)}
    for shapes, color in ((SYMBOL, GOLD), (LETTERS, text)):
        for out, holes in shapes:
            one = Image.new("L", (big, big), 0)
            d = ImageDraw.Draw(one)
            d.polygon([(x * k, y * k) for x, y in out], fill=255)
            for h in holes:
                d.polygon([(x * k, y * k) for x, y in h], fill=0)
            mask[color].paste(255, mask=one)
    img = Image.new("RGBA", (size, size), BLACK if tile else (0, 0, 0, 0))
    for color, m in mask.items():
        m = m.resize((size, size), Image.LANCZOS)
        layer = Image.new("RGBA", (size, size), color)
        layer.putalpha(m)
        img = Image.alpha_composite(img, layer)
    return img


if __name__ == "__main__":
    docs, ui = ROOT / "docs/logo", ROOT / "data/ui/logo"
    docs.mkdir(parents=True, exist_ok=True)
    ui.mkdir(parents=True, exist_ok=True)
    (docs / "kbo_prime_logo.svg").write_text(svg(WHITE, False), encoding="utf8", newline="\n")
    (docs / "kbo_prime_logo_tile.svg").write_text(svg(WHITE, True), encoding="utf8", newline="\n")
    png(2048, WHITE, False).save(docs / "kbo_prime_logo_2048.png", optimize=True)
    png(2048, INK, False).save(docs / "kbo_prime_logo_light_2048.png", optimize=True)
    png(2048, WHITE, True).save(docs / "kbo_prime_logo_tile_2048.png", optimize=True)
    png(400, WHITE, True).save(ui / "kbo_prime.png", optimize=True)
    png(400, WHITE, False).save(ui / "kbo_prime_cut.png", optimize=True)        # 판 없는 누끼 (어두운 바탕용)
    png(400, INK, False).save(ui / "kbo_prime_cut_light.png", optimize=True)    # 판 없는 누끼, 글자 남색 (밝은 바탕용)

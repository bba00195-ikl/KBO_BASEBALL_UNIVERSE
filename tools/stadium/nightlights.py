"""구장 밖 밤 불빛: 켜진 창, 간판, 가로등, 고층 꼭대기의 빨간 등.

밤에만 불러오는 모형 SM_<구장>_Night 를 따로 만든다. 이미 지은 시가지(city)의 면을 읽어 그 바로 앞에 얇은 불빛 면을 놓으므로
낮에 보이는 모형과 난수열은 바뀌지 않는다. 켜지는 비율과 색은 2026년 사직 야간 항공 사진을 따른 사직구장과 같다
(아파트는 넷에 하나쯤, 1층 가게는 대부분, 가로등은 주황)."""
import math
import random

from kit import Mesh

COLORS = dict(nlwarm="FFCB8C", nlsoft="FFC48A", nlcool="E3F0FF", nlshop="FFE9C4", nlred="FF2A1C", nlsodium="FFAE58", nlwhite="F2F6FF",
              nlpool="E8A35C", nlrim="8E6236", nlpole="3E4347",
              nlsignr="FF3A2C", nlsignb="3F7BFF", nlsigng="3DE08A", nlsigny="FFC93C", nlsignw="F4F8FF")
# 그림으로 입힌 외벽(창원)의 창 자리: 되풀이 간격(m), 가로 칸, 위에서부터 세로 칸 (그림에서 잰 비율)
PAINTED = {
    "cwtapt": (12.0, ((.03, .24), (.26, .47), (.53, .74), (.76, .97)), ((.05, .235), (.30, .485), (.55, .735), (.80, .985))),
    "cwtapt2": (12.0, ((.04, .41), (.59, .96)), ((.05, .23), (.30, .48), (.55, .73), (.80, .98))),
    "cwtoff": (12.0, tuple((k / 6 + .01, (k + 1) / 6 - .01) for k in range(6)), ((.11, .255), (.418, .562), (.728, .872))),
    "cwtlow": (9.0, ((.09, .255), (.395, .56), (.685, .84)), ((.12, .265), (.42, .565), (.725, .865))),
    "cwtlow2": (9.0, ((.065, .30), (.465, .565), (.775, .945)), ((.085, .25), (.415, .575), (.745, .895))),
}


def build(name, colors, city, glass, shops=(), signs=None, walls=(), roads=(), land=lambda x, y: 0.0, middle=(45.0, 0.0), clear=125.0, far=700.0, lift=0.10):
    """glass: 유리 색 이름 → 켜질 비율. shops: 1층 가게 유리. signs: 간판 색 이름 → 불빛 색.
    walls: 창이 없는 먼 건물의 벽(far m 바깥에서만). roads: (점들, 폭)"""
    colors.update(COLORS)
    rnd = random.Random(2027)
    night = Mesh(name)
    signs = signs or {}
    tall = {}

    def tone(shop=False):
        r = rnd.random()
        return ("nlshop" if r < .55 else "nlcool") if shop else "nlwarm" if r < .42 else "nlcool" if r < .68 else "nlsoft"

    for face, slot in zip(city.f, city.m):
        key = city.slots[slot]
        painted = PAINTED.get(key)
        if not (painted or key in glass or key in shops or key in signs or key in walls):
            continue
        pts = [city.v[i] for i in face]
        a, b, c = pts[:3]
        u, v = [b[i] - a[i] for i in range(3)], [c[i] - b[i] for i in range(3)]
        n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
        size = math.sqrt(sum(k * k for k in n))
        flat = math.hypot(n[0], n[1])
        if size < 1e-6 or abs(n[2]) > .2 * size:
            continue
        nx, ny = n[0] / flat, n[1] / flat
        x0, y0 = a[0], a[1]
        t = [(p[0] - x0) * -ny + (p[1] - y0) * nx for p in pts]
        t0, t1, z0, z1 = min(t), max(t), min(p[2] for p in pts), max(p[2] for p in pts)
        x, y = x0 - ny * (t0 + t1) / 2, y0 + nx * (t0 + t1) / 2
        away = math.hypot(x - middle[0], y - middle[1])
        if t1 - t0 < .8 or z1 - z0 < .5 or away < clear:
            continue

        def pane(s0, s1, w0, w1, color, out=.07):
            at = lambda s, w: (x0 - ny * s + nx * out, y0 + nx * s + ny * out, w)
            night.quad(at(s0, w0), at(s1, w0), at(s1, w1), at(s0, w1), color)

        if key in signs:
            if z1 - z0 < 1.8 and rnd.random() < .82:
                pane(t0, t1, z0, z1, signs[key], .05)
            continue
        if key in shops:
            if rnd.random() < .78:
                pane(t0, t1, z0, z1, tone(True))
            continue
        if key in glass:
            m = max(1, round((t1 - t0) / 4.0)) if t1 - t0 > 6 else 1
            rows = max(1, round((z1 - z0) / 3.2)) if z1 - z0 > 5 else 1
            for i in range(m):
                for k in range(rows):
                    if rnd.random() < glass[key]:
                        e, g = (t1 - t0) / m, (z1 - z0) / rows
                        pane(t0 + e * (i + (.08 if m > 1 else 0)), t0 + e * (i + (.92 if m > 1 else 1)), z0 + g * (k + (.2 if rows > 1 else 0)), z0 + g * (k + (.85 if rows > 1 else 1)), tone())
            continue
        if z1 - z0 < 4 or t1 - t0 < 3:
            continue
        ground = land(x, y)
        if z1 - ground > 70:                                              # 고층 꼭대기의 빨간 등
            spot = (round(x / 45), round(y / 45))
            if spot not in tall or tall[spot][2] < z1:
                tall[spot] = (x, y, z1)
        if painted:
            tile, cols, lines = painted
            start = x0 * ny - y0 * nx                                     # 벽 그림의 가로 자리 (kit.build 의 UV 와 같다)
            part = .22 if key.startswith("cwtapt") else .30
            for i in range(math.floor((start - t1) / tile), math.ceil((start - t0) / tile) + 1):
                for f0, f1 in cols:
                    s0, s1 = start - (i + f1) * tile, start - (i + f0) * tile
                    if s0 < t0 + .1 or s1 > t1 - .1:
                        continue
                    for j in range(math.floor(z0 / tile), math.ceil(z1 / tile) + 1):
                        for g0, g1 in lines:
                            w0, w1 = (j + 1 - g1) * tile, (j + 1 - g0) * tile
                            if w0 > max(z0, ground + .6) and w1 < z1 - .1 and rnd.random() < part:
                                pane(s0, s1, w0, w1, tone(w0 < ground + 3.5 and key == "cwtoff"))
            if key in ("cwtoff", "cwtlow", "cwtlow2") and t1 - t0 > 5 and away < 1100 and rnd.random() < (.75 if key == "cwtoff" else .22):   # 길가 가게의 간판
                for f in range(1 + (z1 - ground > 9 and rnd.random() < .4)):
                    w = min((t1 - t0) * .8, rnd.uniform(3.0, 8.0))
                    s = (t0 + t1) / 2 + ((t1 - t0) * .86 - w) * (rnd.random() - .5)
                    h = rnd.uniform(.7, 1.1)
                    pane(s - w / 2, s + w / 2, ground + 3.0 + 3.2 * f, ground + 3.0 + 3.2 * f + h, rnd.choice(("nlsignr", "nlsignr", "nlsignw", "nlsignw", "nlsignb", "nlsigny", "nlsigng")), .16)
        elif away > far:
            for i in range(int((t1 - t0) / 3.4)):
                for k in range(int((z1 - z0) / 3)):
                    if rnd.random() < .17:
                        s = t0 + 3.4 * i + 1.7
                        pane(s - .8, s + .8, z0 + 3 * k + .9, z0 + 3 * k + 2.2, tone())
    for x, y, z in tall.values():
        night.box((x, y, z + 1.2), (.9, .9, .9), 0, "nlred")

    lamps, seen = 0, set()
    for path, wide in roads:                                              # 길가 가로등: 32 m 마다 양쪽을 번갈아, 바닥에는 둥근 불빛
        if wide < 6.5:
            continue
        side, left = 1, 12.0
        for p, q in zip(path, path[1:]):
            L = math.dist(p, q)
            if L < .5:
                continue
            ux, uy = (q[0] - p[0]) / L, (q[1] - p[1]) / L
            while left < L:
                e = wide / 2 + .9
                x, y = p[0] + ux * left - uy * side * e, p[1] + uy * left + ux * side * e
                left += 32.0
                cell = (round(x / 14), round(y / 14))
                if math.hypot(x - middle[0], y - middle[1]) < clear + 8 or math.hypot(x - middle[0], y - middle[1]) > 1150 or cell in seen:
                    continue
                seen.add(cell)
                g = land(x, y)
                hx, hy = x + uy * side * 1.8, y - ux * side * 1.8
                night.beam((x, y, g), (x, y, g + 8.4), .14, "nlpole")
                night.beam((x, y, g + 8.4), (hx, hy, g + 8.7), .09, "nlpole")
                night.box((hx, hy, g + 8.6), (.45, .9, .16), math.atan2(uy, ux), "nlsodium" if wide >= 9 else "nlwhite")
                for r, color, up in ((7.0, "nlrim", 0.0), (3.8, "nlpool", .012)):
                    z = g + lift + up
                    e_ = lambda k: (hx + r * math.cos(k * math.pi / 6), hy + r * math.sin(k * math.pi / 6), z)
                    for k in range(0, 12, 2):
                        night.quad((hx, hy, z), e_(k), e_(k + 1), e_(k + 2), color)
                side = -side
                lamps += 1
            left -= L
    if not night.f:
        raise SystemExit("밤 불빛이 하나도 없다")
    count = {k: night.m.count(i) for i, k in enumerate(night.slots)}
    print("밤 불빛", count, "가로등", lamps, "빨간 등", len(tall), flush=True)
    return night

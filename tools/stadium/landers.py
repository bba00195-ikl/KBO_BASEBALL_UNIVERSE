"""인천 SSG 랜더스필드(2026년) 모형 생성. 근거와 추정값 구분은 docs/24_LANDERS_FIELD.md.

  blender -b --factory-startup --python tools/stadium/landers.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽(남쪽), +y 1루 쪽(서쪽), +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [공표] 보도·구단 자료, [배치도] 구단 2026 좌석배치도, [사진] 2024-05-04 전경 사진에 카메라를 맞춰 잰 값 (홈·마운드·베이스·폴 7점, 오차 7픽셀/3840),
          [지도] OpenStreetMap, [어림] 공개 자료 없음
"""
import json
import math
import os
import random
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import trees as trees_kit
import ads
import kit  # noqa: E402

art = ads.Ads("Landers")
import night
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# 같은 이름의 재질은 구장끼리 함께 쓴다. 이 구장에만 있는 색은 이름에 lan 을 붙인다
kit.COL.update(dark="1B1E22", landark="23272B", lanblack="15181C", steel="C4C8CA", black="0C0E11", net="20242A", clear="C8D8DC", rail="22282E", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6", window="66737F", dirt="AE7C58",
               lanconc="96938B", lanstep="6F716E", lanwall="D2D3CF", lanbeige="C2B9A6", lanpink="D8ABA2", langreen="1B8A63", lanrail="23906C", lanpad="1F3A30", lanpadb="16382C",
               lanroof="EFEBDF", lanunder="E6DFCB", lantruss="9C968B", lanmast="E6E7E4", lanred="B8242B", lanyellow="E8C830", lanorange="D9692E", lansky="5FB4DC", lannavy="1C2A4A", lanlime="86B83C", lanpurple="6B4A9C",
               lanframer="C9563B", lanframeb="5E86A8", lanwood="C9803E", lanredfloor="A5443E", lanclear="C5D6D8", langlass="5D6B75", lanroom="8E7F68", lanmark="ECEEEC", lanledge="4B4F50",
               lanturf="4B745D", lanturfr="87403A", langrassa="4F712E", langrassb="628539", lantrack="B99A70", landrag="6B4734", landry="7A5640", lanwet="583B2D", lanbronze="3A2F25", lanplate="F7F6F2", lannumber="1C1B1A", lanrake="83604A", lantrackb="C6A985", langrime="2B3A2C", langrimeb="45432F", lanlogo="D9A928", lanmarka="CE142C", lanmarkb="EF3D42", lanmarkc="FDBB2F", lanmarkd="00483A", lanline="E9E7E0", lanlawn="6B7840", lanolive="3D4A2C", lanthatch="A68B5A", lanbush="35582B",
               lanasphalt="55585A", lanpave="9A8F84", lancity="75776F", lanwood2="3F5A30", lanhill="2B4224", lancurb="B9B8B2", lanapt="AFADA7", lanaptb="8F979E", lanaptc="8A7F78", landome="8FB0CE", lanmem="E6E9EC", lantenta="2F7C86", lantentb="A23A33", lantentc="D87F2E", lantentd="8C9296", lantente="C2AE8A", lantentf="31405F", lanparasol="EBE6D8", lanstraw="B0935F", lanlog="8A6A48", lanmata="B9B2A2", lanmatb="5F86A8", lanmatc="B5564A", lanmatd="7C9A5B", lanhousing="3A3F44", lanstad="7F8083", lanstadb="626367", landrum="868C92", lanpier="A4BBCB", langlassb="4F7C7A", lanmemb="C9CCCB", lanmastb="5B6166", lanroad="4A4D50")

kit.COL.update(lanbrick="7A3B34", lanmortar="995F51", lanblue="1F4FB0", lanbbq="7F93BE",
               lanplank="533E33", lanmaroon="A8404A", lancream="E8EBC0", lanmustard="DDA63A")
runs, seat_count = [], {}
rnd = random.Random(2026)
pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_incheon")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100


def fence_at(deg, off=0.0):
    for (a, p), (b, q) in zip(FENCE, FENCE[1:]):
        if deg <= b + 1e-9 or b == FENCE[-1][0]:
            r = p + (q - p) * (deg - a) / (b - a) + off
            return r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))


outfield = [fence_at(-45 + 90 * i / 96) for i in range(97)]

# --- 도구 ---
PAINT_GREEN, PAINT_GRAY, PAINT_YELLOW, PAINT_DARK, PAINT_SLATE = range(5)      # 의자 색: 밝은 녹색, 회색, 노랑, 짙은 녹색, 짙은 청회색


def face(m, pts, color, toward):
    """toward 쪽에서 보이는 면"""
    u, v = [pts[2][i] - pts[0][i] for i in range(3)], [pts[3][i] - pts[1][i] for i in range(3)]
    n = (u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0])
    m.quad(*(pts if sum(a * b for a, b in zip(n, toward)) >= 0 else pts[::-1]), color)


def both(m, q, color):
    """양면 판. 두 면을 3cm 띄운다"""
    u, v = [q[2][i] - q[0][i] for i in range(3)], [q[3][i] - q[1][i] for i in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    k = 0.015 / (math.hypot(*n) or 1.0)
    m.quad(*[tuple(p[i] + n[i] * k for i in range(3)) for p in q], color)
    m.quad(*[tuple(p[i] - n[i] * k for i in range(3)) for p in q[::-1]], color)


UP, DOWN = (0, 0, 1), (0, 0, -1)
ROUND = {c: "lanrd" + c.removeprefix("lan") for c in ("steel", "lanred", "lannavy", "lanmast", "lanrail", "lantruss", "lanyellow")}     # 둥근 관으로 만드는 기둥과 난간의 색
kit.COL.update({v: kit.COL[k] for k, v in ROUND.items()})
TENTS = ("lantenta", "lantentb", "lantentc", "lantentd", "lantente", "lantentf")


def pipe(m, a, b, w, color):
    """a 에서 b 까지 둥근 관. 굵기 w"""
    from mathutils import Vector
    d = (Vector(b) - Vector(a)).normalized()
    u = d.orthogonal().normalized()
    v, n = d.cross(u), 5 if w < 0.07 else 8 if w < 0.4 else 14
    o = [u * (math.cos(math.tau * i / n) * w / 2) + v * (math.sin(math.tau * i / n) * w / 2) for i in range(n)]
    at = lambda p, i: tuple(p[k] + o[i % n][k] for k in range(3))
    for i in range(n):
        face(m, [at(a, i), at(a, i + 1), at(b, i + 1), at(b, i)], color, tuple(o[i] + o[(i + 1) % n]))
    if w > 0.2:                                       # 굵은 기둥의 윗면
        for i in range(0, n - 2, 2):
            face(m, [at(b, 0), at(b, i + 1), at(b, i + 2), at(b, (i + 3) % n if i + 3 <= n else 0)], color, tuple(d))


class Round(Mesh):
    """기둥과 난간을 둥근 관으로 세우는 모형"""
    def beam(self, a, b, w, color):
        pipe(self, a, b, w, ROUND[color]) if color in ROUND else super().beam(a, b, w, color)


shell, field, city = Round("SM_Landers_Shell"), Round("SM_Landers_Field"), Round("SM_Landers_City")
CX, TURN = 8.8, 55.0                                  # [지도] 내야 관중석: 홈 뒤 원호(가운데 x 8.8m)와 파울 라인보다 10도 안으로 굽은 곧은 날개
PIVOT_R, STRAIGHT = 24.0, 88.0                        # 날개 끝에서 외야 관중석으로 부채처럼 돈다
FAN = 49.0
END = TURN + STRAIGHT
FULL = END + FAN
OX = 50.8                                             # 외야 담장 원호의 가운데 (95·115·120m 를 지나는 원, 반지름 69.2m)
TOP_T = TURN + 70.0                                   # [지도] 4층이 끝나는 자리


class Infield:
    """t: 0 홈 뒤, 55까지 도(원호), 그 다음 88까지 m(곧은 날개), 그 다음 도(폴 바깥의 부채). 음수는 3루 쪽"""
    @staticmethod
    def at(R, t, z=0.0):
        a, s = abs(t), 1 if t >= 0 else -1
        if a <= TURN:
            p = math.radians(180 - a)
            x, y = CX + R * math.cos(p), R * math.sin(p)
        else:
            c, n = math.cos(math.radians(125)), math.sin(math.radians(125))
            d = min(a - TURN, STRAIGHT)
            if a <= END:
                x, y = CX + R * c + n * d, R * n - c * d
            else:
                q = math.radians(125 - (a - END))
                x, y = CX + PIVOT_R * c + n * d + (R - PIVOT_R) * math.cos(q), PIVOT_R * n - c * d + (R - PIVOT_R) * math.sin(q)
        return x, y * s, z

    @staticmethod
    def out(t):
        a, s = abs(t), 1 if t >= 0 else -1
        return math.radians(180 - a if a <= TURN else 125 if a <= END else 125 - (a - END)) * s

    @staticmethod
    def speed(R, t):
        a = abs(t)
        return math.radians(R) if a <= TURN else 1.0 if a <= END else math.radians(max(R - PIVOT_R, 0.1))

    @staticmethod
    def cuts(t0, t1):
        out = {t0, t1}
        for s in (1, -1):
            out |= {s * 2.5 * i for i in range(23)} | {s * (TURN + 4.0 * i) for i in range(23)} | {s * (END + 3.5 * i) for i in range(15)}
        return sorted(t for t in out if t0 <= t <= t1)


class Outfield:
    """t: 담장 원호 가운데에서 본 각 (0 중견수, + 우익). 폴은 76.3도"""
    @staticmethod
    def at(R, t, z=0.0):
        a = math.radians(t)
        return OX + R * math.cos(a), R * math.sin(a), z

    @staticmethod
    def out(t):
        return math.radians(t)

    @staticmethod
    def speed(R, t):
        return math.radians(R)

    @staticmethod
    def cuts(t0, t1):
        return sorted({t0, t1} | {2.0 * i for i in range(-50, 51) if t0 < 2.0 * i < t1})


def sheet(m, c, r0, z0, r1, z1, t0, t1, color, toward="up"):
    """두 줄 사이를 잇는 면. toward: up, down, in(그라운드 쪽), out"""
    ts = c.cuts(t0, t1)
    for a, b in zip(ts, ts[1:]):
        o = c.out((a + b) / 2)
        k = {"up": UP, "down": DOWN, "in": (-math.cos(o), -math.sin(o), 0), "out": (math.cos(o), math.sin(o), 0)}[toward]
        face(m, [c.at(r0, a, z0), c.at(r1, a, z1), c.at(r1, b, z1), c.at(r0, b, z0)], color, k)


def slab(m, c, r0, r1, z0, z1, t0, t1, color, top=None):
    """굽은 덩어리"""
    sheet(m, c, r0, z1, r1, z1, t0, t1, top or color, "up")
    sheet(m, c, r0, z0, r1, z0, t0, t1, color, "down")
    sheet(m, c, r0, z0, r0, z1, t0, t1, color, "in")
    sheet(m, c, r1, z0, r1, z1, t0, t1, color, "out")
    for t in (t0, t1):
        both(m, [c.at(r0, t, z0), c.at(r1, t, z0), c.at(r1, t, z1), c.at(r0, t, z1)], color)


def rail(m, c, r, z, t0, t1, h=1.0, color="lanrail", every=2.4, bars=2, thick=0.055):
    """난간"""
    ts, t = [], t0
    while t < t1 - 1e-6:
        ts.append(t)
        t += every / c.speed(r, t)
    ts.append(t1)
    for a, b in zip(ts, ts[1:]):
        for k in range(bars):
            e = h * (bars - k) / bars
            m.beam(c.at(r, a, z + e), c.at(r, b, z + e), thick, color)
        m.beam(c.at(r, a, z), c.at(r, a, z + h), thick, color)


def local(c, r, t, z=0.0):
    """(바깥, 옆, 위)"""
    p, a = c.at(r, t), c.out(t)
    return (lambda o, s, h=0.0: (p[0] + math.cos(a) * o - math.sin(a) * s, p[1] + math.sin(a) * o + math.cos(a) * s, z + h)), a


def stand(key, c, r0, depth, rows, z0, rise, t0, t1, aisles, paint, hole=lambda k, t: False, seat=0.66, table=lambda k, t: False, deep=0.0, rails=True, color="lanconc", desk=lambda k: "lanpad"):
    """계단식 관중석. 통로(aisles), 출입구 자리(hole), 탁자 줄(table)"""
    for k in range(rows):
        r, z = r0 + depth * k, z0 + rise * k
        sheet(shell, c, r, z, r + depth, z, t0, t1, color, "up")
        sheet(shell, c, r, z - (rise if k else deep), r, z, t0, t1, "lanstep", "in")
        rr = r + depth * seat
        t, chunk, kind = t0 + 0.4 / c.speed(rr, t0), [], 0
        while True:
            sp = c.speed(rr, t)
            ok = t < t1 - 0.4 / sp and not hole(k, t) and all(abs(t - a) * sp > 0.85 for a in aisles)
            p = paint(k, t) if ok else None
            if chunk and (not ok or len(chunk) == 8 or p != kind):
                runs.append((chunk[0], chunk[-1], len(chunk), kind))
                seat_count[key] = seat_count.get(key, 0) + len(chunk)
                if table(k, t) and len(chunk) > 1:                     # 테이블석: 앞쪽의 긴 탁자
                    u, v = chunk[0], chunk[-1]
                    o, mid, n = math.atan2(v[1] - u[1], v[0] - u[0]) + math.pi / 2, [(u[j] + v[j]) / 2 for j in range(3)], math.dist(u, v) + 0.4
                    if math.cos(o - c.out(t)) < 0:
                        o += math.pi
                    shell.box((mid[0] - math.cos(o) * 0.50, mid[1] - math.sin(o) * 0.50, z + 0.70), (0.34, n, 0.05), o, desk(k))
                    shell.box((mid[0] - math.cos(o) * 0.58, mid[1] - math.sin(o) * 0.58, z + 0.36), (0.04, n * 0.92, 0.66), o, "lanledge")
                    if c is Infield and (abs(t) < 45 or k >= 22):
                        tile = ("tb1" if k < 12 else "tb2") if abs(t) < 45 else ("tb3" if (k + int(abs(t) / 5)) % 2 else "tb4")
                        art.panel(shell, tile, (mid[0] - math.cos(o) * .625, mid[1] - math.sin(o) * .625, z + .36),
                                  o + math.pi, .65, n * .92)
                chunk = []
            if t >= t1:
                break
            if ok:
                chunk.append(c.at(rr, t, z))
                kind = p
            t += (0.50 if not table(k, t) else 0.62) / sp
    for a in aisles:
        if not t0 < a < t1:
            continue
        line = []
        for k in range(rows):
            if hole(k, a):
                line.append(None)
                continue
            f, o = local(c, r0 + depth * k, a, z0 + rise * k)
            if k + 1 < rows:
                shell.box(f(depth * 0.76, 0, rise / 4), (depth * 0.48, 1.1, rise / 2), o, "lanconc")
            shell.box(f(0.04, 0, 0.004), (0.05, 1.1, 0.008), o, "stripe")
            line.append(f(depth * 0.3, 0))
        if rails:
            for i in range(1, len(line) - 2, 3):
                p, q = line[i], line[min(i + 2, len(line) - 1)]
                if p and q:
                    lift = lambda v: (v[0], v[1], v[2] + 0.95)
                    shell.beam(p, lift(p), 0.05, "lanrail")
                    shell.beam(q, lift(q), 0.05, "lanrail")
                    shell.beam(lift(p), lift(q), 0.05, "lanrail")


def portal(c, r, t, z, depth, rise, n, sign, wing=1.3):
    """관중석에 파인 출입구: 옆벽, 기울어진 덮개 간판, 어두운 문"""
    f, a = local(c, r, t, z)
    d, top = depth * n, rise * n + 1.0
    for s in (-1, 1):
        shell.box(f(d / 2, wing * s, top / 2 - 0.2), (d, 0.25, top + 0.4), a, "lanbeige")
        shell.beam(f(0.1, (wing + 0.3) * s, 1.0), f(d, (wing + 0.3) * s, top + 0.6), 0.055, "lanrail")
    shell.box(f(d * 0.72, 0, top / 2), (0.2, 2 * wing, top), a, "lanblack")
    shell.box(f(d * 0.70, 0, top - 0.55), (0.06, 0.9, 0.28), a, "exit")
    both(shell, [f(0.5, -wing - 0.15, top - 0.15), f(0.5, wing + 0.15, top - 0.15), f(d + 0.2, wing + 0.15, top + 0.95), f(d + 0.2, -wing - 0.15, top + 0.95)], sign)


def board(m, body, c, r, t, z, w, h, color, ink="lanmark", size=None):
    """굽은 벽에 붙은 간판 하나"""
    f, a = local(c, r, t, z)
    m.box(f(0, 0, 0), (0.10, w, h), a, color)
    if body:
        m.text(body, f(-0.06, 0, 0), a + math.pi, size or h * 0.62, ink)


def strip(key, c, r, lo, hi, bottom, top, repeats=1):
    # 내야의 t는 그라운드에서 보아 왼쪽으로, 외야는 오른쪽으로 증가한다.
    for i in range(repeats):
        a, b = (lo + (hi - lo) * j / repeats for j in (i, i + 1))
        ts = c.cuts(a, b)
        if c is Infield:
            ts.reverse()
        art.wall(shell, key, [c.at(r, t)[:2] for t in ts], bottom, top)


def placard(key, c, r, t, z, w, h, color="lanwall", body=""):
    board(shell, "", c, r, t, z, w, h, color)
    p, n = c.at(r - 0.078, t, z), c.out(t) + math.pi
    if not art.panel(shell, key, p, n, h, w) and body:
        shell.text(body, p, n, h * 0.42, "lanmark")


def canopy(key, c, lo, hi, r0, r1, height, color):
    ts = c.cuts(lo, hi)
    if c is Infield:
        ts.reverse()
    lengths = [math.dist(c.at(r0, t), c.at(r0, u)) for t, u in zip(ts, ts[1:])]
    total, offset = sum(lengths), 0
    for t, u, length in zip(ts, ts[1:], lengths):
        q = [c.at(r, v, height(r)) for r, v in ((r0, t), (r1, t), (r1, u), (r0, u))]
        both(shell, q, color)
        if key in art.tiles:
            art._draw(shell, key, [(x, y, z + 0.024) for x, y, z in q], False,
                      offset / total, (offset + length) / total)
        offset += length



# --- 내야 하단 (1·2층이 이어진 관중석) ---
R1, D1, N1, Z1, H1 = 30.0, 0.85, 26, 1.9, 0.35        # [사진·지도] 앞줄에서 스카이박스 밑까지. 줄 수는 어림
half = [5.0 + 10.0 * i for i in range(5)] + [TURN + 4.5 + 9.4 * i for i in range(9)] + [END + 4 + 12 * i for i in range(4)]
AISLE1 = sorted([*half, *(-t for t in half)])          # [배치도] 홈 뒤 6블록, 날개 블록 폭에 맞춤
doors1 = [(a + b) / 2 for a, b in zip(half[1:13:2], half[2:14:2])]
doors1 = sorted([*doors1, *(-t for t in doors1)])
hole1 = lambda k, t: k in (12, 13)                   # [사진 2025] 1층과 2층 사이의 가로 통로
home_table = lambda t: abs(t) < 45


def paint1(k, t):
    if home_table(t):
        return PAINT_DARK if k < 12 else PAINT_YELLOW
    return PAINT_GREEN if abs(t) < TURN + 62 else PAINT_GRAY


stand("내야 1·2층", Infield, R1, D1, N1, Z1, H1, -FULL, FULL, AISLE1, paint1, lambda k, t: hole1(k, t) or (home_table(t) and k % 2 == 0), table=lambda k, t: (home_table(t) and k % 2 == 1) or (55 < abs(t) < 98 and k >= 22), desk=lambda k: "langreen" if k < 12 else "lanyellow")
sheet(shell, Infield, R1 + D1 * 12, Z1 + H1 * 12 + 0.012, R1 + D1 * 13, Z1 + H1 * 12 + 0.012, -FULL, FULL, "lanledge", "up")
rail(shell, Infield, R1 + D1 * 12 - 0.06, Z1 + H1 * 11, -FULL, FULL, 1.2)
rail(shell, Infield, R1 + D1 * 14 - 0.10, Z1 + H1 * 13, -FULL, FULL, 1.25)
for d in doors1:                                      # 통로로 나오는 문: 2층 바닥 아래의 어두운 입구와 녹색 테
    f, a = local(Infield, R1 + D1 * 13.0, d, Z1 + H1 * 12)
    shell.box(f(0.35, 0, 1.05), (0.7, 2.9, 2.1), a, "langreen")
    shell.box(f(-0.02, 0, 0.95), (0.06, 2.3, 1.9), a, "lanblack")
NEAR = TURN + 62
sheet(shell, Infield, R1 - 0.35, 0.0, R1 - 0.35, Z1 + 0.75, -NEAR, NEAR, "lanpad", "in")
sheet(shell, Infield, R1 - 0.35, Z1 + 0.75, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "lanwall", "up")
sheet(shell, Infield, R1 - 0.05, Z1, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "lanconc", "out")
rail(shell, Infield, R1 - 0.2, Z1 + 0.75, -NEAR, NEAR, 0.45, bars=1)
ztop1 = Z1 + H1 * (N1 - 1)
RB = R1 + D1 * N1                                     # 52.1
for s in (1, -1):                                     # 하단 관중석 뒤 통로와 뒷벽 (4층이 없는 바깥쪽)
    lo, hi = sorted((s * TOP_T, s * FULL))
    sheet(shell, Infield, RB, ztop1, RB + 5.0, ztop1, lo, hi, "lanconc", "up")
    rail(shell, Infield, RB + 4.9, ztop1, lo, hi, 1.2)
    sheet(shell, Infield, RB + 5.0, 0, RB + 5.0, ztop1, lo, hi, "lanbeige", "out")
    for k in range(6):                                # 통로의 매점
        t = s * (TOP_T + 4 + 6.2 * k)
        f, a = local(Infield, RB + 3.4, t, ztop1)
        shell.box(f(0, 0, 1.5), (2.4, 4.2, 3.0), a, "lanwall")
        shell.box(f(-1.35, 0, 2.45), (0.3, 4.3, 0.75), a, ("lanred", "lannavy", "langreen")[k % 3])
        shell.box(f(-1.22, 0, 1.5), (0.06, 3.4, 1.1), a, "lanblack")

for s in (1, -1):                                     # 폴 바깥쪽 앞줄 (내야필드석)
    lo, hi = sorted((s * (TURN + 63.5), s * FULL))
    stand("내야필드석 앞줄", Infield, 26.9, 0.80, 4, 0.55, 0.34, lo, hi, AISLE1, lambda k, t: PAINT_GRAY, deep=0.6, rails=False)
    sheet(shell, Infield, 26.6, 0.0, 26.6, 1.5, lo, hi, "lanpad", "in")
    sheet(shell, Infield, 26.6, 1.5, 26.9, 1.5, lo, hi, "lanpadb", "up")
    rail(shell, Infield, 26.75, 1.5, lo, hi, 0.5, bars=1)
    g = s * NEAR
    both(shell, [Infield.at(24.0, g, 0), Infield.at(29.7, g, 0), Infield.at(29.7, g, 2.4), Infield.at(24.0, g, 1.3)], "lanpad")

# --- 홈 뒤 랜더스 라이브존: 짙은 녹색 소파형 의자 [배치도 V1~V6] ---
stand("라이브존", Infield, 24.5, 1.0, 5, 0.55, 0.24, -47, 47, [-31.3, -15.7, 0, 15.7, 31.3], lambda k, t: PAINT_DARK, table=lambda k, t: k % 2 == 1, deep=0.6, rails=False, color="lanstep")
# 포수 뒤 벽돌 줄눈, 가로창과 은색 난간. LED는 1루 쪽 한 곳만 둔다.
slab(shell, Infield, 24.0, 24.45, 0, 1.48, -51, 51, "lanbrick")
for row in range(13):
    z = 0.11 * row
    sheet(shell, Infield, 23.987, z, 23.987, z + 0.009, -51, 51, "lanmortar", "in")
    for j in range(-50, 50):
        t = j + (row % 2) * 0.5
        shell.beam(Infield.at(23.987, t, z), Infield.at(23.987, t, z + 0.11), 0.009, "lanmortar")
for t in (-45, -36, -27, -18, -9, 0, 32, 41):
    board(shell, "", Infield, 23.91, t, 0.68, 3.22, 0.76, "lanbronze")
    sheet(shell, Infield, 23.78, 0.37, 23.78, 1.0, t - 3.6, t + 3.6, "lanblack", "in")
rail(shell, Infield, 24.14, 1.48, -51, 51, 0.58, "steel", bars=2)
slab(shell, Infield, 23.66, 24.0, 0.05, 2.35, 5, 27, "lanblack")
strip("led", Infield, 23.62, 5.3, 26.7, 0.11, 2.29)
for t in (-23, 45):
    board(shell, "20", Infield, 23.73, t, 1.21, 1.08, 0.62, "lanblack", "lanorange", 0.48)
board(shell, "", Infield, 23.69, -48, 1.0, 1.85, 1.18, "lanblack")
for j, word in enumerate(("B     H", "S     E", "O    FC")):
    shell.text(word, Infield.at(23.61, -48, 1.34 - 0.34 * j), Infield.out(-48) + math.pi, 0.29, "lanmark")


# --- 더그아웃, 프렌들리존, 응원단상 ---
DUG = (51.0, TURN + 21.0)
BOX = (TURN + 23.0, TURN + 61.0)
roofline = lambda r: 2.35 + (r - 23.9) * 0.7 / 6.0
for s in (1, -1):
    lo, hi = sorted((s * DUG[0], s * DUG[1]))
    sheet(shell, Infield, 24.1, 0.05, 29.6, 0.05, lo, hi, "lanstep", "up")
    sheet(shell, Infield, 29.3, 0, 29.3, 2.5, lo, hi, "lanpadb", "in")
    for o, h in ((28.5, 0.45), (27.0, 0.32)):
        slab(shell, Infield, o - 0.22, o + 0.22, h - 0.05, h, lo + 1.2, hi - 1.2, "bench")
        slab(shell, Infield, o + 0.20, o + 0.26, h + 0.1, h + 0.5, lo + 1.2, hi - 1.2, "bench")
    for k in range(9):                                # 더그아웃 안: 방망이꽂이, 헬멧 선반, 물통, 가방, 천장 등
        t = lo + 2.5 + (hi - lo - 5.0) * k / 8
        f, a = local(Infield, 29.1, t, 0.05)
        if k % 3 == 0:
            shell.box(f(0, 0, 1.5), (0.35, 2.2, 0.9), a, "lanwall")
            for o in range(-4, 5):
                shell.box(f(-0.2, o * 0.24, 1.28 + 0.42 * (o % 2)), (0.12, 0.19, 0.17), a, "lanred" if s > 0 else "lannavy")
        elif k % 3 == 1:
            shell.box(f(-0.6, 0, 0.85), (0.5, 0.55, 0.8), a, "lanorange")
            shell.box(f(-0.6, 0.7, 0.75), (0.5, 0.5, 0.6), a, "lanmark")
        else:
            shell.box(f(-0.5, 0, 0.72), (0.4, 0.9, 0.4), a, "lanred" if s > 0 else "lannavy")
            for o in range(5):
                shell.beam(f(-0.15, -0.9 + o * 0.14, 0.5), f(0.1, -0.9 + o * 0.14, 1.35), 0.05, "lanwood")
        shell.box(local(Infield, 26.6, t, 2.36)[0](0, 0), (0.18, 1.4, 0.05), a, "lamp")
    sheet(shell, Infield, 24.35, 0.06, 24.35, 0.95, lo, hi, "lanpadb", "in")
    color = "lanblue" if s > 0 else "lanred"
    canopy("dug1" if s > 0 else "dug2", Infield, lo, hi, 23.9, 29.9, roofline, "lansky" if s > 0 else "lanlime")
    sheet(shell, Infield, 23.9, 2.15, 29.9, 2.85, lo, hi, "landark", "down")
    sheet(shell, Infield, 23.9, 2.02, 23.9, 2.38, lo, hi, "lanledge", "in")
    strip("fascia", Infield, 23.87, lo, hi, 2.03, 2.37, 8)
    strip("fl4", Infield, 29.26, lo, hi, 2.01, 2.47, 11)
    sheet(shell, Infield, 24.09, 0.62, 24.09, 1.08, lo, hi, color, "in")
    strip("dug4" if s > 0 else "dug5", Infield, 24.06, lo, hi, 0.64, 1.07, 9)
    strip("dug6", Infield, 24.29, lo, hi, 0.08, 0.52, 9)
    for k in range(13):
        t = lo + (hi - lo) * k / 12
        shell.beam(Infield.at(24.15, t, 0), Infield.at(24.15, t, 2.2 if k % 3 == 0 else 1.05), 0.09 if k % 3 == 0 else 0.05, color if k % 3 else "steel")
    ts = Infield.cuts(lo, hi)
    for h in (0.55, 1.05):
        for p, q in zip(ts, ts[1:]):
            shell.beam(Infield.at(24.15, p, h), Infield.at(24.15, q, h), 0.06, color)
    for t in (lo, hi):
        both(shell, [Infield.at(24.0, t, 0), Infield.at(29.7, t, 0), Infield.at(29.7, t, 2.9), Infield.at(24.0, t, 2.3)], "lanpad")

    lo, hi = sorted((s * BOX[0], s * BOX[1]))         # 프렌들리존: 파울 지역으로 나온 낮은 좌석
    stand("프렌들리존", Infield, 24.5, 0.95, 4, 0.45, 0.22, lo, hi, [s * (BOX[0] + 9.5 * i) for i in range(5)], lambda k, t: PAINT_GREEN, deep=0.5, rails=False, table=lambda k, t: k == 0)
    sheet(shell, Infield, 24.0, 0, 24.0, 1.0, lo, hi, "lanpad", "in")
    sheet(shell, Infield, 24.0, 1.0, 24.45, 1.0, lo, hi, "lanpadb", "up")
    for j in range(4):
        key = "f" + str(j + 1 if s > 0 else 4 - j)
        a, b = sorted((s * (79 + j * 8), s * (85 + j * 8)))
        strip(key, Infield, 23.955, a, b, 0.12, 0.92)
    if s < 0:
        strip("f5", Infield, 26.55, -161, -139, 0.26, 1.28, 2)
    rail(shell, Infield, 24.2, 1.0, lo, hi, 0.5, every=1.9, bars=1)
    sheet(shell, Infield, 28.3, 1.30, 29.65, 1.30, lo, hi, "lanredfloor", "up")      # [사진] 뒤쪽의 붉은 통로
    st = s * (TURN + 39.0)                            # 응원단상: 붉은 바닥의 낮고 긴 무대 [배치도·사진]
    slab(shell, Infield, 27.2, 29.75, 1.25, 2.15, st - 6, st + 6, "lanwall", "lanred")
    board(shell, "LANDERS" if s > 0 else "VISITORS", Infield, 27.12, st, 1.7, 8.0, 0.75, "lanred", size=0.62)
    for e in (-5.2, 5.2):
        f, a = local(Infield, 28.6, st + e, 2.15)
        for h in (0.45, 1.3):
            shell.box(f(0, 0, h), (0.8, 0.8, 0.82), a, "lanblack")
    f, a = local(Infield, 28.9, st, 2.15)
    for w in (-1.2, 0, 1.2):
        shell.box(f(0, w, 0.35), (0.6, 0.6, 0.7), a, "lanredfloor" if w else "landark")

    net = [s * (DUG[1] + 3.0 * i) for i in range(int((END - 6 - DUG[1]) / 3) + 1)]      # 그물: 검은 기둥과 녹색 낮은 기둥 [사진]
    front = lambda t: 24.15 if abs(t) < BOX[1] + 1 else 26.5
    for i, t in enumerate(net):
        shell.beam(Infield.at(front(t), t, 0), Infield.at(front(t), t, 3.4), 0.07, "langreen")
        if i % 4 == 1:
            shell.beam(Infield.at(front(t) + 0.1, t, 0), Infield.at(front(t) + 0.1, t, 11.5), 0.12, "landark")
    for p, q in zip(net, net[1:]):
        both(shell, [Infield.at(front(p), p, 1.0), Infield.at(front(q), q, 1.0), Infield.at(front(q), q, 11.2), Infield.at(front(p), p, 11.2)], "net")
        shell.beam(Infield.at(front(p), p, 11.2), Infield.at(front(q), q, 11.2), 0.05, "landark")
        for z in (4.4, 7.8):                          # 그물을 당기는 가로 줄
            shell.beam(Infield.at(front(p), p, z), Infield.at(front(q), q, z), 0.032, "landark")
ts = [-DUG[1]] + [-50 + 10 * i for i in range(11)] + [DUG[1]]
for p, q in zip(ts, ts[1:]):                          # 홈 뒤 큰 그물: 지붕에서 내려온 줄에 매단다
    both(shell, [Infield.at(24.1, p, 1.15), Infield.at(24.1, q, 1.15), Infield.at(24.1, q, 13.0), Infield.at(24.1, p, 13.0)], "net")
    shell.beam(Infield.at(24.1, p, 13.0), Infield.at(24.1, q, 13.0), 0.012, "landark")
for t in (-50, -20, 20, 50):
    shell.beam(Infield.at(24.1, t, 13.0), Infield.at(45.5, t, 40.0), 0.010, "landark")

# --- 스카이박스와 4층 ---
R4, D4, N4, Z4, H4 = 52.0, 0.82, 24, 18.6, 0.50       # [사진·지도] 사진 찍은 자리(홈 뒤 48m, 눈높이 22.6m)가 앞에서 다섯째 줄
half4 = [4.0 + 8.0 * i for i in range(7)] + [TURN + 5.5 + 8.6 * i for i in range(8)]
AISLE4 = sorted([*half4, *(-t for t in half4)])
doors4 = [16.0 * (i + 1) for i in range(3)] + [TURN + 9.8 + 17.2 * i for i in range(4)]
doors4 = sorted([*doors4, *(-t for t in doors4)])
hole4 = lambda k, t: 6 <= k < 10 and any(abs(t - d) * Infield.speed(60, t) < 1.75 for d in doors4)
desk4 = lambda k, t: k < 2 and abs(t) < TURN + 22
stand("4층", Infield, R4, D4, N4, Z4, H4, -TOP_T, TOP_T, AISLE4, lambda k, t: PAINT_DARK if desk4(k, t) else PAINT_SLATE, hole4, table=desk4)
for d in doors4:
    portal(Infield, R4 + D4 * 6, d, Z4 + H4 * 6, D4, H4, 4, "lanorange")
RT, ZT = R4 + D4 * N4, Z4 + H4 * (N4 - 1)             # 71.7, 30.1
sheet(shell, Infield, 50.6, 17.1, 50.6, 18.75, -TOP_T, TOP_T, "lanbeige", "in")      # 4층 앞 콘크리트 띠
sheet(shell, Infield, 50.6, 18.75, 51.1, 18.75, -TOP_T, TOP_T, "lanbeige", "up")
sheet(shell, Infield, 51.1, Z4, R4, Z4, -TOP_T, TOP_T, "lanconc", "up")
sheet(shell, Infield, 50.75, 18.78, 50.75, 19.55, -TOP_T, TOP_T, "lanclear", "in")    # [공표] 2015년 강화유리 난간
rail(shell, Infield, 50.75, 18.75, -TOP_T, TOP_T, 0.84, "steel", every=2.0, bars=1, thick=0.03)
sheet(shell, Infield, 50.56, 18.10, 50.56, 18.72, -TOP_T, TOP_T, "langreen", "in")     # [사진 2025] 녹색 띠
under = lambda r: 17.1 + (r - 50.6) * 11.5 / (RT + 1.2 - 50.6)
sheet(shell, Infield, 50.6, 17.1, RT + 1.2, 28.6, -TOP_T, TOP_T, "lanconc", "down")
for i in range(-60, 61):                              # 시공 이음
    t = TOP_T * i / 60
    shell.beam(Infield.at(50.585, t, 17.12), Infield.at(50.585, t, 18.73), 0.035, "lanconc")
sheet(shell, Infield, 50.9, 16.0, 50.9, 17.1, -TOP_T, TOP_T, "lanred", "in")          # [사진 2025] 4층 밑의 붉은 띠
sheet(shell, Infield, 50.9, 16.0, 53.5, 16.0, -TOP_T, TOP_T, "lanstep", "down")
for i in (() if art else range(-13, 14)):
    f, a = local(Infield, 50.86, i * 8.6, 16.55)
    if i % 2:
        shell.text(("SSG LANDERS", "인천", "LET'S GO LANDERS", "2026")[(i // 2) % 4], f(0, 0), a + math.pi, 0.66, "lanmark")
    else:
        shell.box(f(-0.02, 0), (0.05, 5.0, 0.95), a, ("lannavy", "lanblack", "langreen")[(i // 2) % 3])
sheet(shell, Infield, 52.6, 12.8, 52.6, 16.0, -TOP_T, TOP_T, "langlass", "in")          # 스카이박스 유리
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9) + 1):
    shell.beam(Infield.at(52.5, i * 2.9, 12.8), Infield.at(52.5, i * 2.9, 16.0), 0.16 if i % 2 else 0.30, "lanwall")
bay = random.Random(3)
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9)):  # 방마다 다른 안쪽: 어두운 방, 불 켜진 방, 커튼
    f, a = local(Infield, 52.44, (i + 0.5) * 2.9, 0)
    k = bay.random()
    shell.box(f(0, 0, 14.55), (0.03, 2.5, 2.5), a, "landark" if k < 0.45 else "lanroom" if k < 0.65 else "langlass")
    shell.box(f(-0.04, 0, 15.1), (0.05, 2.6, 0.07), a, "lanwall")
    if k > 0.8:
        shell.box(f(-0.03, 0.9, 14.5), (0.03, 0.7, 2.4), a, "lanwall")
sheet(shell, Infield, 50.8, 12.2, 50.8, 13.5, -TOP_T, TOP_T, "lanwall", "in")         # 스카이박스 발코니
sheet(shell, Infield, 50.8, 13.5, 51.1, 13.5, -TOP_T, TOP_T, "lanwall", "up")
sheet(shell, Infield, 51.1, 12.8, 51.1, 13.5, -TOP_T, TOP_T, "lanwall", "out")
sheet(shell, Infield, 51.1, 12.8, 52.6, 12.8, -TOP_T, TOP_T, "lanstep", "up")
sheet(shell, Infield, 50.8, 12.2, 57.0, 12.2, -TOP_T, TOP_T, "lanstep", "down")
rail(shell, Infield, 50.95, 13.5, -TOP_T, TOP_T, 0.35, every=2.9, bars=1)
sheet(shell, Infield, RB, ztop1, 57.0, ztop1, -TOP_T, TOP_T, "lanstep", "up")
sheet(shell, Infield, 56.0, ztop1, 56.0, 12.2, -TOP_T, TOP_T, "landark", "in")
# 105구역 부근에서 홈을 감아 3루 끝으로 이어지는 발코니 화면.
slab(shell, Infield, 50.50, 50.77, 12.14, 13.84, -118, 49, "lanblack")
strip("ribbon", Infield, 50.46, -118, 49, 12.19, 13.79, 7)
placard("in6", Infield, 50.62, -121.5, 12.96, 6.8, 1.45)
sheet(shell, Infield, 50.73, 12.20, 50.73, 13.65, 49, 125, "lanstep", "in")
for i in range(6):
    placard("win" + str(i), Infield, 50.63, 110 - i * 10.7, 12.94, 1.63 if i == 3 else 1.30, 1.30, "lanstep")
for t, key in ((119, "in4"), (68, "in5")):
    placard(key, Infield, 50.42, t, 17.91, 8, 1.86, "lanpadb")
for t, key in ((149, "in1"), (140, "in2"), (131, "in3"), (120, "in2")):
    placard(key, Infield, 50.59 if t < 125 else RB + 1.64, t, 13.05, 8.6, 2.22, "lannavy")
placard("score", Infield, RT + 0.80, -90, 32.64, 14, 2.5, "lanblack")
sheet(shell, Infield, RT, ZT, RT + 1.0, ZT, -TOP_T, TOP_T, "lanconc", "up")
slab(shell, Infield, RT + 1.0, RT + 2.0, 28.4, 31.8, -TOP_T, TOP_T, "lanbeige")       # 바깥 위의 베이지 띠 [사진 외관]
for s in (1, -1):                                     # 비스듬히 잘린 4층 끝: 굵은 콘크리트 보
    for k in range(N4):
        r, z = R4 + D4 * k, Z4 + H4 * k
        for dt in (0.0, 0.9):
            t = s * (TOP_T + dt)
            both(shell, [Infield.at(r, t, under(r)), Infield.at(r + D4, t, under(r + D4)), Infield.at(r + D4, t, z + H4 + 1.1), Infield.at(r, t, z + 1.1)], "lanbeige")
        face(shell, [Infield.at(r, s * TOP_T, z + 1.1), Infield.at(r + D4, s * TOP_T, z + H4 + 1.1), Infield.at(r + D4, s * (TOP_T + 0.9), z + H4 + 1.1), Infield.at(r, s * (TOP_T + 0.9), z + 1.1)], "lanbeige", UP)
    both(shell, [Infield.at(50.6, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 20), Infield.at(50.6, s * TOP_T, 18.8)], "lanbeige")

# --- 지붕: 흰 막을 칸마다 아치로 씌운 부채꼴 [사진 2025, 위성] ---
RIN, ROUT = 45.0, 79.0
roof_z = lambda r: 41.0 - (r - RIN) * 0.07
bays = [TURN * i / 7 for i in range(7)] + [TURN + 70.0 * i / 9 for i in range(10)]
bays = sorted({*bays, *(-t for t in bays)})
RS = [RIN, 53.5, 62.0, 70.5, ROUT]
for a, b in zip(bays, bays[1:]):
    for r0, r1 in zip(RS, RS[1:]):
        for i in range(8):
            e0, e1 = i / 8, (i + 1) / 8
            q = [Infield.at(r, a + (b - a) * e, roof_z(r) + 2.3 * math.sin(math.pi * e)) for r, e in ((r0, e0), (r1, e0), (r1, e1), (r0, e1))]
            face(shell, q, "lanroof", UP)
            face(shell, [(x, y, z - 0.05) for x, y, z in q], "lanunder", DOWN)
            if i in (2, 4, 6):                        # 막 이음
                shell.beam(q[0], q[1], 0.05, "lantruss")
    for r in RS:                                      # 칸 사이의 아치 트러스
        pts = [Infield.at(r, a + (b - a) * i / 8, roof_z(r) + 2.3 * math.sin(math.pi * i / 8) - 0.12) for i in range(9)]
        for p, q in zip(pts, pts[1:]):
            shell.beam(p, q, 0.14, "lantruss")
        p, q = Infield.at(r, a, roof_z(r) - 0.1), Infield.at(r, b, roof_z(r) - 0.1)
        shell.beam(p, q, 0.16, "lantruss")
        for i in (2, 4, 6):
            base = tuple(p[j] + (q[j] - p[j]) * i / 8 for j in range(3))
            shell.beam(base, pts[i], 0.09, "lantruss")
            shell.beam(base, pts[i + 1], 0.07, "lantruss")
        if r in (RIN, 62.0, 70.5):
            low0, low1 = Infield.at(r, a, roof_z(r) - 2.3), Infield.at(r, b, roof_z(r) - 2.3)
            mid = tuple((p[j] + q[j]) / 2 for j in range(3))
            shell.beam(low0, low1, 0.14, "lantruss")
            shell.beam(low0, mid, 0.08, "lantruss")
            shell.beam(mid, low1, 0.08, "lantruss")
for t in bays:                                        # 접합판
    for r in RS[:4]:
        f, a = local(Infield, r, t, roof_z(r) - 2.35)
        shell.box(f(0, 0), (0.75, 0.55, 0.5), a, "lantruss")
for t in bays:                                        # 칸 경계의 큰 트러스, 기둥, 돛대와 버팀줄
    n = 10
    for i in range(n):
        r0, r1 = RIN + (ROUT - RIN) * i / n, RIN + (ROUT - RIN) * (i + 1) / n
        for w in (-0.55, 0.55):
            tw = t + w / Infield.speed(62, t)
            shell.beam(Infield.at(r0, tw, roof_z(r0)), Infield.at(r1, tw, roof_z(r1)), 0.24, "lantruss")
        rm = (r0 + r1) / 2
        d0, d1 = (2.4 if i else 1.4), 2.4
        shell.beam(Infield.at(r0, t, roof_z(r0) - d0), Infield.at(r1, t, roof_z(r1) - d1), 0.34, "lantruss")
        shell.beam(Infield.at(r0, t, roof_z(r0) - d0), Infield.at(rm, t, roof_z(rm)), 0.13, "lantruss")
        shell.beam(Infield.at(rm, t, roof_z(rm)), Infield.at(r1, t, roof_z(r1) - d1), 0.13, "lantruss")
    f, a = local(Infield, 73.2, t)
    shell.box(f(0, 0, 34.3), (0.9, 0.9, 8.0), a, "lanwall")
    for z0, z1, w in ((38.0, 42.0, 0.85), (42.0, 45.5, 0.62), (45.5, 48.5, 0.36)):
        shell.beam(f((z0 - 38) * 0.10, 0, z0), f((z1 - 38) * 0.10, 0, z1), w, "lanmast")
    for r in (56.0, 64.5, 78.5):
        shell.beam(f(1.0, 0, 48.0), Infield.at(r, t, roof_z(r) + 0.1), 0.11, "lanmast")
    shell.beam(Infield.at(79.0, t, roof_z(79) - 0.4), Infield.at(73.7, t, 31.0), 0.22, "lantruss")
for a, b in zip(bays, bays[1:]):                      # 지붕 앞 끝의 조명 [사진]
    f, o = local(Infield, RIN + 0.4, (a + b) / 2, roof_z(RIN) - 1.35)
    for k in range(6):
        for row in range(2):
            shell.box(f(0.12, -2.6 + 1.04 * k, 0.28 - 0.75 * row), (0.42, 0.78, 0.60), o, "landark")
            shell.box(f(-0.12, -2.6 + 1.04 * k, 0.28 - 0.75 * row), (0.06, 0.68, 0.50), o, "lamp")
for t in (-62, -22, 22, 62):                          # 지붕에 매단 스피커
    f, o = local(Infield, 49.5, t, 36.6)
    shell.box(f(0, 0), (1.1, 1.8, 1.4), o, "landark")
    shell.beam(f(0, 0, 0.7), f(0, 0, 2.2), 0.08, "landark")

# --- 바깥벽 [사진 2024-10 외관] ---
cols = [TURN * i / 8 for i in range(8)] + [TURN + 7.0 * i for i in range(11)]
cols = sorted({*cols, *(-t for t in cols)})
for t in cols:
    f, a = local(Infield, 0, t)
    shell.box(f(67.0, 0, 13.2), (1.6, 1.1, 26.4), a, "lanbeige")
    both(shell, [Infield.at(58.0, t, 19.5), Infield.at(73.6, t, 28.5), Infield.at(73.6, t, 26.9), Infield.at(58.0, t, 16.2)], "lanbeige")
for a, b in zip(cols, cols[1:]):                      # 기둥 사이 위쪽의 기울어진 걸개: 빨강과 남색
    e, o = (b - a) * 0.07, Infield.out((a + b) / 2)
    for r0, z0, r1, z1, c in ((68.2, 20.2, 72.2, 26.6, "lanred"), (67.9, 19.0, 68.2, 20.2, "lannavy")):
        face(shell, [Infield.at(r0, a + e, z0), Infield.at(r0, b - e, z0), Infield.at(r1, b - e, z1), Infield.at(r1, a + e, z1)], c, (math.cos(o), math.sin(o), -0.5))
for z in (4.6, 9.2, 13.6):
    slab(shell, Infield, 57.0, 66.2, z - 0.4, z, -TOP_T, TOP_T, "lanconc")
    sheet(shell, Infield, 66.22, z - 0.6, 66.22, z + 1.05, -TOP_T, TOP_T, "lanpink" if z < 10 else "lanbeige", "out")
    sheet(shell, Infield, 66.18, z, 66.18, z + 1.05, -TOP_T, TOP_T, "lanbeige", "in")
sheet(shell, Infield, 60.0, 0, 60.0, 19.0, -TOP_T, TOP_T, "lanstep", "out")
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "lanpave", "up")           # 게임이 까는 잔디 판이 벽 밖으로 보이지 않게 덮는다
sheet(shell, Infield, 60.1, 1.0, 60.1, 3.6, -TOP_T, TOP_T, "langlass", "out")
for s in (1, -1):                                     # 분홍 계단 난간벽
    for u in (14.0, 44.0):
        for k in range(12):
            z = 0.4 + 0.75 * k
            f, a = local(Infield, 70.0, s * (TURN + u + 1.7 * k))
            shell.box(f(0, 0, z / 2), (3.6, 1.72, z), a, "lanconc")
            shell.box(f(1.9, 0, z + 0.2), (0.3, 1.72, 2.6), a, "lanpink")
lights = night.Layout(45)
for t, word, c in ((TURN + 60, "1루 매표소", "lanred"), (0, "중앙 출입구", "lannavy"), (-TURN - 60, "3루 출입구", "lanred"), (TURN + 36, "1루 GATE", "langreen"), (-TURN - 36, "3루 GATE", "langreen")):
    f, a = local(Infield, 69.5, t)
    lights.gates.append((f(2.76, 0, 3.29), a, True))
    shell.box(f(0, 0, 2.2), (5.0, 11.0, 4.4), a, "lanwall")
    shell.box(f(2.55, 0, 1.6), (0.1, 9.0, 3.2), a, "lanblack")
    shell.box(f(2.6, 0, 4.2), (0.25, 11.2, 1.5), a, c)
    shell.text(word, f(2.80, 0, 4.2), a, 1.0, "lanmark")


# --- 외야 담장 ---
def fence(p, q, h, color, top):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * 0.3, -dx / n * 0.3
    for s, o in ((1, 0), (-1, 1)):
        u, v = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        g = [(*u, 0), (*v, 0), (*v, h), (*u, h)]
        shell.quad(*(g if s < 0 else g[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top)


for p, q in zip(outfield, outfield[1:]):
    fence(p, q, WALL_H, "lanpad", "lanyellow")        # [공표] 2025년에 칠한 노란 홈런 라인
gr = random.Random(9)
for p, q in zip(outfield, outfield[1:]):              # 담장 아래쪽에 튄 흙 [더쇼 26]: 위로 갈수록 옅어지는 들쭉날쭉한 띠
    n = max(1, int(math.dist(p, q) / 0.5))
    for i in range(n):
        u, v = ((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e) for e in (i / n, (i + 1) / n))
        for off, h, c in ((0.012, 0.42, "langrime"), (0.020, 0.16, "langrimeb")):
            w = lambda t: (t[0] * (1 - off / math.hypot(*t)), t[1] * (1 - off / math.hypot(*t)))
            face(shell, [(*w(u), 0.0), (*w(v), 0.0), (*w(v), h * gr.uniform(0.45, 1.2)), (*w(u), h * gr.uniform(0.45, 1.2))], c, (-u[0], -u[1], 0))
for x, y in outfield[::2]:                            # 쿠션 이음매
    k = 1 - 0.015 / math.hypot(x, y)
    shell.beam((x * k, y * k, 0.03), (x * k, y * k, WALL_H - 0.03), 0.035, "lanpadb")


def on_fence(deg, off):
    (x0, y0), (x1, y1) = fence_at(deg - 0.5), fence_at(deg + 0.5)
    n = math.atan2(-(x1 - x0), y1 - y0)
    x, y = fence_at(deg)
    n = n if math.cos(n) * -x + math.sin(n) * -y > 0 else n + math.pi
    return (x + math.cos(n) * off, y + math.sin(n) * off), n


WORDS = ("인천", "SSG LANDERS", "랜더스필드", "2026 KBO", "INCHEON", "홈런", "NO LIMITS", "프로야구")
# 담장에 붙는 그림은 실제 펜스 분할점의 누적 길이로 자른다.
distance = [0.0]
for p, q in zip(outfield, outfield[1:]):
    distance.append(distance[-1] + math.dist(p, q))
half_wall = distance[-1] / 2


def padding(x0, x1, offset):
    path = []
    for i, (a, b) in enumerate(zip(distance, distance[1:])):
        if b <= x0 or a >= x1:
            continue
        for x in ([max(a, x0)] if not path else []) + [min(b, x1)]:
            u = (x - a) / (b - a)
            p = [v + (w - v) * u for v, w in zip(outfield[i], outfield[i+1])]
            path.append(tuple(v * (1 - offset / math.hypot(*p)) for v in p))
    return path


# 120m 앞뒤 각 10m를 비운다. 불펜 창은 폴 바로 안쪽에 낮게 붙는다.
for s in (-1, 1):
    base = 0 if s < 0 else distance[-1]
    a, b = sorted((base - s * 3.0, base - s * 7.1))
    art.wall(shell, "of01", padding(a, b, 0.085), 0.49, 1.31)
    for p, q in zip(padding(a, b, 0.075), padding(a, b, 0.075)[1:]):
        face(shell, [(*p, 1.46), (*p, 2.56), (*q, 2.56), (*q, 1.46)], "landark", (-p[0], -p[1], 0))
        for i in range(14):
            xy = tuple(v + (w-v)*i/14 for v,w in zip(p,q))
            shell.beam((*xy, 1.46), (*xy, 2.56), 0.018, "lanrail")
    (x, y), n = on_fence(s * 44.2, 0.14)
    shell.text("95m", (x, y, 2.21), n, 0.53, "lanmark")
shell.text("120m", (119.84, 0, 2.25), math.pi, 0.50, "lanmark")
for p, q in zip(padding(8, 26.6, 0.075), padding(8, 26.6, 0.075)[1:]):
    face(shell, [(*p, 0.27), (*p, 2.55), (*q, 2.55), (*q, 0.27)], "lanpadb", (-p[0], -p[1], 0))
art.wall(shell, "of02", padding(8.22, 26.38, 0.115), 0.40, 2.44)
for start, end, first, widths, heights in (
        (26.6, half_wall - 10, 3, [6, 5.5, 6, 5.5, 6.5, 6.6, 5.3], [.9, 1.1, .9, 1.1, 1, 1.2, 1.1]),
        (half_wall + 10, distance[-1] - 8, 11, [5.1, 6.4, 6.1, 7, 6.5, 1.6, 6, 7, 6, 8],
         [1.3, 1.2, 1.1, .9, 1.2, 1.6, 1, 1, 1.2, 1.5])):
    gap = (end - start - sum(widths)) / len(widths)
    x = start + gap / 2
    for i, (w, h) in enumerate(zip(widths, heights), first):
        if not art.wall(shell, f"of{i:02}", padding(x, x+w, 0.09), 1.4-h/2, 1.4+h/2):
            (px, py), n = on_fence((x+w/2-half_wall)*45/half_wall, 0.2)
            shell.text(WORDS[i % 8], (px, py, 1.4), n, 0.72, "lanmark")
        x += w + gap
for s in (1, -1):                                     # 폴대 아래 세로 광고판
    x, y = fence_at(45 * s)
    n = math.atan2(-y, -x)
    pole = (x + 0.12 + s*math.sin(n)*0.93, y + 0.12*s - s*math.cos(n)*0.93, 8.6)
    shell.box(pole, (0.16, 1.25, 8.15), n, "lanyellow")
    for h in (4.7, 12.5):
        shell.beam((x+.25, y+.25*s, h), (*pole[:2], h), .11, "lanyellow")
    for z in range(0, 27, 3):                         # 굵은 관과 뒤에 붙은 점검 사다리 [사진]
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.42, "lanyellow")
    for o in (-0.22, 0.22):
        shell.beam((x + 0.85 + o, y + 0.85 * s - o * s, 3), (x + 0.85 + o, y + 0.85 * s - o * s, 26.5), 0.05, "steel")
    for i in range(47):
        shell.beam((x + 0.63, y + 1.07 * s, 3.2 + 0.5 * i), (x + 1.07, y + 0.63 * s, 3.2 + 0.5 * i), 0.035, "steel")
    art.panel(shell, "pole", (pole[0] + 0.12 * math.cos(n), pole[1] + 0.12 * math.sin(n), 8.6), n, 8, 1.2)


# --- 외야 관중석 ---
OF0, OFD, OFH, OFZ = 73.2, 0.85, 0.42, 2.9            # [사진] 첫 줄 높이와 기울기
gray = lambda k, t: PAINT_GRAY
left_a = [-17.5, -24.5, -31.5, -38.5, -45.5, -52.5, -59.5, -66.5, -73.5]
stand("외야필드석", Outfield, OF0, OFD, 17, OFZ, OFH, -76.0, -9.6, left_a, gray, deep=OFZ)
stand("외야필드석", Outfield, OF0, OFD, 19, OFZ, OFH, 9.6, 30.5, [16.5, 23.5], gray, deep=OFZ)
stand("외야필드석", Outfield, OF0, OFD, 17, OFZ, OFH, 66.5, 76.0, [71.2], gray, deep=OFZ)
for t in (-76.0, -9.6, 9.6, 43.5, 66.5, 76.0):        # 관중석 옆벽
    for k in range(19 if 9 < t < 44 else 17):
        r, z = OF0 + OFD * k, OFZ + OFH * k
        both(shell, [Outfield.at(r, t, 0), Outfield.at(r + OFD, t, 0), Outfield.at(r + OFD, t, z + 1.0), Outfield.at(r, t, z + 1.0)], "lanbeige")
for s in (1, -1):
    for k in range(N1):
        r, z = R1 + D1 * k, Z1 + H1 * k
        both(shell, [Infield.at(r, s * FULL, 0), Infield.at(r + D1, s * FULL, 0), Infield.at(r + D1, s * FULL, z + 1.0), Infield.at(r, s * FULL, z + 1.0)], "lanbeige")
for t in (-76.0, -9.6, 9.6, 43.5, 66.5, 76.0):        # 옆벽의 타설 이음매와 갓돌
    n = 19 if 9 < t < 44 else 17
    for k in range(0, n, 3):
        shell.beam(Outfield.at(OF0 + OFD * k, t, 0.05), Outfield.at(OF0 + OFD * k, t, OFZ + OFH * k + 0.98), 0.05, "lanstep")
    for z in (2.4, 4.8, 7.2):
        k0 = max(0, math.ceil((z - 1.0 - OFZ) / OFH))
        if k0 < n:
            shell.beam(Outfield.at(OF0 + OFD * k0, t, z), Outfield.at(OF0 + OFD * n, t, z), 0.045, "lanstep")
    for k in range(n):
        shell.beam(Outfield.at(OF0 + OFD * k, t, OFZ + OFH * k + 1.02), Outfield.at(OF0 + OFD * (k + 1), t, OFZ + OFH * k + 1.02), 0.16, "lancurb")
for t0, t1 in ((-76.0, -9.6), (9.6, 76.0)):
    rail(shell, Outfield, OF0 - 0.1, OFZ, t0, t1, 0.95, every=2.0)
    sheet(shell, Outfield, 69.8, 0.04, OF0, 0.04, t0, t1, "lanstep", "up")
for lo, hi in ((-50, -9.7), (9.7, 46)):
    sheet(shell, Outfield, OF0 - 0.16, OFZ - 0.85, OF0 - 0.16, OFZ + 0.47, lo, hi, "lanplank", "in")
    for i in range(int((hi-lo)*4)):
        t = lo + i / 4
        shell.beam(Outfield.at(OF0 - 0.18, t, OFZ - 0.85), Outfield.at(OF0 - 0.18, t, OFZ + 0.47), 0.035, "lanbronze")
for t, h, key in ((-13.7, 2.9, "bp3"), (13.7, 1.8, "bp4")):
    placard(key, Outfield, 72.62, t, 2.85 + h/2, 9.5, h, "lanblue")
    for u in (-3, 3):
        f, a = local(Outfield, 72.72, t)
        shell.beam(f(0, u, 1.15), f(0, u, 3+h), 0.12, "steel")
for s in (1, -1):
    lo, hi = (9.8, 46.0) if s > 0 else (-50.0, -9.8)  # 홈런커플존: 담장과 관중석 사이의 나무 탁자석 [배치도]
    slab(shell, Outfield, 70.4, 73.0, 0.04, 1.15, lo, hi, "lanstep", "lanwood")
    t = lo + 1.0
    while t < hi - 0.8:
        f, a = local(Outfield, 71.2, t, 1.15)
        shell.box(f(0, 0, 0.72), (0.55, 1.35, 0.06), a, "lanwood")
        shell.box(f(0, 0, 0.35), (0.10, 0.9, 0.70), a, "landark")
        for w in (-0.35, 0.35):
            runs.append((f(0.85, w), f(0.85, w), 1, PAINT_DARK))
        seat_count["홈런커플존"] = seat_count.get("홈런커플존", 0) + 2
        t += 1.9
    lo, hi = (47.5, 74.5) if s > 0 else (-74.5, -51.5)   # 불펜: 담장 뒤, 폴 바로 안쪽 [배치도·사진]
    sheet(shell, Outfield, 69.75, 0.08, 73.1, 0.08, lo, hi, "lanturf", "up")
    sheet(shell, Outfield, 73.05, 0, 73.05, OFZ, lo, hi, "langreen", "in")
    for e in (0.16, 0.30):
        f, a = local(Outfield, 71.4, lo + (hi - lo) * e, 0.08)
        shell.box(f(0, 0, 0.12), (1.8, 2.6, 0.24), a, "dirt")
        shell.box(f(0, 0, 0.26), (0.61, 0.15, 0.04), a, "lanmark")
    f, a = local(Outfield, 71.5, lo + (hi - lo) * 0.62, 0)
    shell.box(f(0.9, 0, 0.5), (0.45, 5.0, 0.08), a, "bench")
    mid = lo + (hi - lo) * (0.36 if s > 0 else 0.60)  # 기울어진 덮개 지붕 광고판
    slope = lambda r: 3.2 + (r - 69.9) * 2.9 / 5.5
    ends = [mid - 4.6, mid + 4.6]
    canopy("bp5", Outfield, *ends, 69.9, 75.4, slope, "lanyellow")
    for t in ends:
        for r in (70.0, 75.3):
            shell.beam(Outfield.at(r, t, 0), Outfield.at(r, t, slope(r)), 0.14, "lanwall")
    t0, t1 = (mid + 5.5, hi) if s > 0 else (lo, mid - 5.5)     # 폴 쪽 불펜 지붕 띠
    sheet(shell, Outfield, 70.2, 3.15, 73.1, 3.75, t0, t1, "lanwall", "up")
    sheet(shell, Outfield, 70.2, 3.0, 73.1, 3.6, t0, t1, "landark", "down")
    sheet(shell, Outfield, 72.96, 3.42, 72.96, 5.02, t0, t1, "lanwall", "in")
    strip("bp1", Outfield, 72.92, t0, t1, 3.44, 5.01)
    if s > 0:
        placard("rt3", Outfield, 72.87, 68, 2.02, 7, 1.1, "lanmaroon")
        canopy("gr4", Outfield, 76.15, 80.15, 70.4, 77, lambda r: 3.4 + (r-70.4)*0.46, "lanred")


# 배터스아이: 낮은 나무와 화단, 검은 벽 [사진·배치도]
garden = lambda r: 0.6 + (r - 69.8) * 0.279
sheet(shell, Outfield, 69.8, garden(69.8), 87.0, garden(87.0), -9.5, 9.5, "lanbush", "up")
for s in (1, -1):
    both(shell, [Outfield.at(69.8, 9.5 * s, 0), Outfield.at(90, 9.5 * s, 0), Outfield.at(90, 9.5 * s, 12.5), Outfield.at(69.8, 9.5 * s, 3.4)], "lanpadb")
sheet(shell, Outfield, 88.6, 0, 88.6, 14.5, -9.5, 9.5, "lanpadb", "in")
trees = []
for _ in range(34):
    t, r = rnd.uniform(-8.6, 8.6), rnd.uniform(72, 86)
    trees.append((*Outfield.at(r, t)[:2], garden(r) - 0.2, rnd.uniform(0.16, 0.34)))
for _ in range(230):                                  # 화단을 덮은 떨기나무와 철쭉
    t, r = rnd.uniform(-9, 9), rnd.uniform(70.4, 87)
    trees.append((*Outfield.at(r, t)[:2], garden(r) - 0.1, rnd.uniform(0.6, 1.05), rnd.choice((3, 3, 3, 4))))

# 좌중간 파티덱과 2층 건물 [사진: 파란·주황 띠, 유리창 건물]
LT = OFZ + OFH * 16                                   # 왼쪽 마지막 줄 높이
RL = OF0 + OFD * 17                                   # 87.65
sheet(shell, Outfield, RL, LT, RL + 1.6, LT, -76, -9.6, "lanconc", "up")
for k, (c, w) in enumerate((("lanblue", "PARTY DECK"), ("lanblue", "INCHEON"))):
    r, z = RL + 1.6 + 3.2 * k, LT + 1.75 + 1.5 * k
    slab(shell, Outfield, r, r + 3.2, 0, z, -38.0, -9.6, "lanstep", "lanwood")
    sheet(shell, Outfield, r - 0.03, z - 0.75, r - 0.03, z + 0.95, -38.0, -9.6, c, "in")
    sheet(shell, Outfield, r, z, r, z + 0.95, -38.0, -9.6, c, "out")
    if not art:
        for i in range(3):
            board(shell, w, Outfield, r - 0.16, -33.2 + 9.4*i, z + 0.1, 11.0, 1.3, c, size=0.95)
    strip("pt" + str(k+1), Outfield, r-0.075, -38, -9.6, z-0.74, z+0.94)
    for i in range(19):
        f, a = local(Outfield, r + 1.3, -37.0 + 1.48 * i, z)
        shell.box(f(0, 0, 0.74), (0.8, 1.5, 0.06), a, "lanwood")
        shell.box(f(0, 0, 0.36), (0.12, 0.12, 0.72), a, "landark")
        for w2 in (-0.45, 0.45):
            runs.append((f(0.85, w2), f(0.85, w2), 1, PAINT_DARK))
        seat_count["외야 파티덱"] = seat_count.get("외야 파티덱", 0) + 2

# 그린존: 짙은 녹색 긴 간판벽, 잔디 언덕, 천막, 짚지붕 정자 [사진·배치도]
G0, G1 = -76.0, -39.0
sheet(shell, Outfield, RL + 1.6, LT - 0.1, RL + 1.6, LT + 3.1, G0, G1, "lanolive", "in")
sheet(shell, Outfield, RL + 1.6, LT + 3.1, RL + 2.0, LT + 3.1, G0, G1, "lanolive", "up")
for key, a, b, h in (("script", -75.7, -72.4, 2.28), ("gr1", -72, -59.3, 1.99),
                     ("record", -58.9, -51.4, 2.0), ("gr2", -51, -44, 1.55), ("gr3", -43.7, -39.2, 1.48)):
    strip(key, Outfield, RL + 1.55, a, b, LT + 1.6 - h/2, LT + 1.6 + h/2)

# 의자 색표에 빨강이 없어 기존 회색 좌석에 빨간 등받이와 방석을 씌운다.
digits = ("11101110111", "10001010101", "11101010101", "00101010101", "11101110111")
for p, q, n, paint in runs:
    if paint != PAINT_GRAY:
        continue
    for j in range(n):
        x, y, z = (a + (b-a)*j/max(1, n-1) for a,b in zip(p,q))
        t = math.atan2(y, x-OX)
        col = math.floor((math.degrees(t) + 56) * 2.24 + 5.5)
        row = (13 - round((z-OFZ)/OFH)) // 2
        if x > OX and 73 < math.hypot(x-OX,y) < 88 and 0 <= col < 11 and 0 <= row < 5 and digits[row][col]=="1":
            shell.box((x, y, z+0.49), (0.47, 0.46, 0.085), t, "lanred")
            shell.box((x+0.04*math.cos(t), y+0.04*math.sin(t), z+0.72), (0.34, 0.46, 0.54), t, "lanred")
rail(shell, Outfield, RL + 1.8, LT + 3.1, G0, G1, 0.8, every=2.2, bars=1)
glz = lambda r: LT + 3.0 + (r - RL - 2.0) * 0.17
sheet(shell, Outfield, RL + 2.0, LT + 3.0, 103.0, glz(103.0), G0, G1, "lanlawn", "up")
sheet(shell, Outfield, 103.0, 0, 103.0, glz(103.0), G0, G1, "lanbeige", "out")
for t in (G0, G1):
    both(shell, [Outfield.at(RL + 1.6, t, 0), Outfield.at(103, t, 0), Outfield.at(103, t, glz(103)), Outfield.at(RL + 1.6, t, LT + 3.0)], "lanbeige")


def ground(x, y):
    """그린존 잔디의 높이"""
    return glz(math.hypot(x - Outfield.at(0, 0)[0], y - Outfield.at(0, 0)[1]))


def tent(x, y, yaw, w, h, color, trim):
    """돔 텐트: 엇갈린 두 살대가 천을 팽팽하게 당긴다"""
    cy, sy = math.cos(yaw), math.sin(yaw)

    def skin(i, j, out=0.0):
        t, e = math.tau * i / 32, j / 9
        k = (abs(math.cos(t)) ** 5 + abs(math.sin(t)) ** 5) ** -0.2        # 모서리가 둥근 네모 바닥
        q = w * k * math.cos(e * math.pi / 2) ** 0.62 * (1 - 0.055 * math.sin(math.pi * e) * math.cos(2 * t) ** 2) + out
        u, v, z = q * math.cos(t), q * math.sin(t), h * math.sin(e * math.pi / 2) ** 0.92 + out
        px, py = x + u * cy - v * sy, y + u * sy + v * cy
        return px, py, ground(px, py) + z

    for i in range(32):
        for j in range(9):
            door = (i % 32 in (30, 31, 0, 1)) and 0 < j < 6
            vent = j >= 6 and i % 16 < 8
            q = [skin(i, j), skin(i + 1, j), skin(i + 1, j + 1), skin(i, j + 1)]
            c = [sum(p[k] for p in q) / 4 for k in range(3)]
            face(shell, q, "lantentd" if door else trim if vent or j == 0 else color, (c[0] - x, c[1] - y, (c[2] - ground(x, y)) * 0.6))
    for i in (4, 12, 20, 28):                         # 살대
        for j in range(9):
            pipe(shell, skin(i, j, 0.015), skin(i, j + 1, 0.015), 0.03, "landark")


def shade_roof(x, y, z, r0, high, color, fold=0.0, ribs=8, drop=0.16):
    """둥근 파라솔 천: 살 사이가 조금 처지고 끝에 짧은 자락이 있다"""
    def at(i, j):
        t, e = math.tau * i / 48, j / 6
        sag = abs(math.sin(ribs * t / 2))
        q = r0 * e * (1 - 0.06 * sag * e)
        return x + q * math.cos(t), y + q * math.sin(t), z + high * (1 - e ** 1.5) - fold * sag * e * (1.2 - e) * 0.5
    for i in range(48):
        t = math.tau * (i + 0.5) / 48
        o = (math.cos(t), math.sin(t), 1.2)
        for j in range(6):
            q = [at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)]
            face(shell, q, color, o)
            face(shell, [(a, b, c - 0.02) for a, b, c in q], color, (-o[0], -o[1], -1.2))
        a, b = at(i, 6), at(i + 1, 6)
        d = lambda k: drop * (0.75 + 0.25 * abs(math.sin(ribs * math.tau * k / 48)))
        both(shell, [a, b, (b[0], b[1], b[2] - d(i + 1)), (a[0], a[1], a[2] - d(i))], color)


spots = []
free = lambda x, y, q: all(math.hypot(x - a, y - b) > q + c for a, b, c in spots)
for t, rr, r0 in ((-50.5, 99.6, 2.5), (-56.0, 100.2, 2.6), (-43.2, 99.4, 2.2)):         # 둥근 짚 그늘 [사진]
    x, y, _ = Outfield.at(rr, t)
    z = ground(x, y)
    spots.append((x, y, r0))
    pipe(shell, (x, y, z - 0.2), (x, y, z + 2.9), 0.16, "lanstraw")
    for k in range(3):                                # 겹쳐 얹은 짚단
        shade_roof(x, y, z + 2.12 + 0.24 * k, r0 * (1 - 0.27 * k), 0.62 - 0.10 * k, "lanstraw", 0.0, 24, 0.08)
    for k in range(150):                              # 처마의 짚 올
        t2, q = math.tau * k / 150 + rnd.uniform(-0.015, 0.015), r0 * rnd.uniform(0.955, 1.0)
        n, l = 0.035, rnd.uniform(0.14, 0.36)
        a, b = (x + q * math.cos(t2 - n), y + q * math.sin(t2 - n)), (x + q * math.cos(t2 + n), y + q * math.sin(t2 + n))
        e = 1 + rnd.uniform(0.0, 0.05)
        both(shell, [(*a, z + 2.14), (*b, z + 2.14), (x + (b[0] - x) * e, y + (b[1] - y) * e, z + 2.12 - l), (x + (a[0] - x) * e, y + (a[1] - y) * e, z + 2.12 - l * 0.8)], "lanstraw")
    for k in range(8):                                # 둥근 통나무 의자
        u = math.tau * k / 8
        px, py = x + 1.35 * math.cos(u), y + 1.35 * math.sin(u)
        pipe(shell, (px, py, ground(px, py) - 0.1), (px, py, ground(px, py) + 0.42), 0.40, "lanlog")
    pipe(shell, (x, y, z + 0.62), (x, y, z + 0.70), 1.3, "lanlog")
for t, rr, c in ((-48.0, 94.6, "lanparasol"), (-62.5, 95.2, "lanparasol"), (-71.0, 94.4, "lantentb"), (-54.0, 95.4, "lantenta")):     # 천 파라솔
    x, y, _ = Outfield.at(rr, t)
    z = ground(x, y)
    spots.append((x, y, 1.5))
    pipe(shell, (x, y, z - 0.1), (x, y, z + 2.62), 0.055, "lanrdmast")
    pipe(shell, (x, y, z + 2.60), (x, y, z + 2.74), 0.07, "lanrdmast")
    shade_roof(x, y, z + 2.08, 1.45, 0.52, c, 0.14)
    for k in range(8):                                # 살
        u = math.tau * k / 8
        pipe(shell, (x, y, z + 2.05), (x + 0.8 * math.cos(u), y + 0.8 * math.sin(u), z + 2.36), 0.02, "lanrdmast")
    pipe(shell, (x, y, z + 0.68), (x, y, z + 0.73), 0.95, "lanparasol")
    for k in range(4):
        u = math.tau * k / 4 + 0.5
        px, py = x + 0.85 * math.cos(u), y + 0.85 * math.sin(u)
        pipe(shell, (px, py, ground(px, py) - 0.1), (px, py, ground(px, py) + 0.43), 0.40, "lantente")
for _ in range(400):                                  # 돔 텐트: 뒤쪽 그늘 앞에 띄엄띄엄 [사진]
    t, rr, w = rnd.uniform(G0 + 2, G1 - 2), rnd.uniform(95.5, 101.2), rnd.uniform(1.0, 1.45)
    x, y, _ = Outfield.at(rr, t)
    if len(spots) < 25 and free(x, y, w + 0.5):
        spots.append((x, y, w))
        c = TENTS[len(spots) % 6]
        tent(x, y, rnd.uniform(0, 6.3), w, w * rnd.uniform(0.95, 1.1), c, rnd.choice(("lantentd", "lantente", c)))
for _ in range(700):                                  # 돗자리: 잔디를 따라 조금 울어 있다
    t, rr = rnd.uniform(G0 + 1, G1 - 1), rnd.uniform(91.2, 98.5)
    x, y, _ = Outfield.at(rr, t)
    if len(spots) < 58 and free(x, y, 1.25):
        spots.append((x, y, 1.0))
        yaw, u0, v0, c = rnd.uniform(0, 3.1), rnd.uniform(0.75, 1.0), rnd.uniform(0.55, 0.8), rnd.choice(("lanmata", "lanmata", "lanmatb", "lanmatc", "lanmatd"))
        wave = [[rnd.uniform(0.012, 0.045) for _ in range(5)] for _ in range(13)]

        def mat(i, j):
            u, v = u0 * (i / 6 - 1), v0 * (j / 2 - 1)
            px, py = x + u * math.cos(yaw) - v * math.sin(yaw), y + u * math.sin(yaw) + v * math.cos(yaw)
            return px, py, ground(px, py) + wave[i][j]
        plain = rnd.random() < 0.4
        for i in range(12):                           # 줄무늬
            for j in range(4):
                face(shell, [mat(i, j), mat(i + 1, j), mat(i + 1, j + 1), mat(i, j + 1)], "lanmata" if not plain and i % 4 == 2 else c, UP)
f, a = local(Outfield, 101.0, -66, glz(101.0))        # 긴 그늘 지붕
for i in range(48):                                   # 골이 진 금속판
    for j in range(6):
        g = lambda i, j: f(-2.0 + 4.0 * j / 6, -12 + 0.5 * i, 3.0 + 0.10 * j + 0.22 * math.sin(math.pi * j / 6) + (0.035 if i % 2 else 0.0))
        q = [g(i, j), g(i + 1, j), g(i + 1, j + 1), g(i, j + 1)]
        face(shell, q, "lanledge", UP)
        face(shell, [(x, y, z - 0.07) for x, y, z in q], "lanrail", DOWN)
for k in range(7):
    o = -11 + 3.67 * k
    for x in (-1.3, 1.3):
        pipe(shell, f(x, o, -0.3), f(x, o, 2.95), 0.24, "lanrdnavy")
    pipe(shell, f(-1.9, o, 2.95), f(1.9, o, 3.32), 0.10, "lanrdmast")
for x in (-1.9, 0, 1.9):
    pipe(shell, f(x, -12, 3.0 + 0.05 * (x + 2)), f(x, 12, 3.0 + 0.05 * (x + 2)), 0.08, "lanrdmast")
f, a = local(Outfield, 103.6, -40.5, 0)               # [사진] 그린존 간판 (130,-67)
for key, offset, w, h, legs in (("gr5", 0, 11, 6, 6), ("gr4", 10.7, 10.3, 4.8, 2)):
    z = 18.2
    shell.box(f(0, offset, z), (0.48, w, h), a, "lanblack" if legs==2 else "lanpad")
    art.panel(shell, key, f(-0.27, offset, z), a+math.pi, h-0.27, w-0.3)
    for i in range(legs):
        v = offset + (w-2)*(i/(legs-1)-0.5)
        shell.beam(f(0, v, 0), f(0, v, z-h/2), 0.32, "landark" if legs==2 else "lanlog")


# --- 중앙 건물, 빅보드, 간판 ---
B = 139.0                                             # [사진+공표] 63.398m 너비가 사진의 각과 맞는 거리


def wall(y0, y1, z0, z1, c="lanwall", x=B, d=7.0):
    shell.box((x + d / 2, (y0 + y1) / 2, (z0 + z1) / 2), (d, y1 - y0, z1 - z0), 0, c)


wall(-14.5, 14.5, 0, 19.8, "lanpadb", B + 1.2)
wall(14.5, 52.0, 0, 17.0)
wall(-52.0, -14.5, 0, 14.0)
wall(-50.0, -30.0, 14.0, 19.7, "lanwall", B + 0.6)
wall(-30.0, -14.5, 14.0, 18.6, "lanwall", B + 0.6)
for y0, y1, z0, z1 in ((-49, -38.5, 15.0, 18.7), (-28.5, -15.5, 14.6, 17.4), (19, 27, 8.0, 10.5), (30, 34, 8.0, 10.5)):
    x = B + 0.5 if y0 < 0 else B - 0.05
    shell.box((x, (y0 + y1) / 2, (z0 + z1) / 2), (0.3, y1 - y0, z1 - z0), 0, "langlass")
    for k in range(int((y1 - y0) / 1.6) + 1):
        shell.box((x - 0.2, y0 + 1.6 * k, (z0 + z1) / 2), (0.16, 0.14, z1 - z0), 0, "lanwall")
shell.box((B + 0.3, -40.0, 19.7), (1.6, 20.6, 0.35), 0, "lanwall")
shell.box((B + 0.3, -33.0, 14.0), (1.6, 37.6, 0.35), 0, "lanwall")


def sign(body, y, z, w, h, color, ink="lanmark", size=None, x=B - 0.1):
    shell.box((x, y, z), (0.22, w, h), 0, color)
    if body:
        shell.text(body, (x - 0.14, y, z), math.pi, size or h * 0.6, ink)


def front_sign(key, y, z, w, h, color, x=B-0.1, fallback=""):
    sign("", y, z, w, h, color, x=x)
    if not art.panel(shell, key, (x-0.135, y, z), math.pi, h, w) and fallback:
        shell.text(fallback, (x-0.14, y, z), math.pi, h*0.46, "lancream")


front_sign("mid1", 0, 16.93, 27.2, 4.25, "landark", fallback="인천 SSG 랜더스필드")
for y in (-12, -4, 4, 12):
    shell.beam((B, y, 16.8), (B+1.28, y, 16.8), 0.4, "lanstep")
awning = [(B-3.2, -13.6, 8.4), (B-0.2, -13.6, 14.68), (B-0.2, 13.6, 14.68), (B-3.2, 13.6, 8.4)]
both(shell, awning, "landark")
if "mid2" in art.tiles:
    art._draw(shell, "mid2", [(x-0.035, y, z) for x,y,z in awning], False)
for y in (-13.5, 13.5):
    shell.beam((B-3.2, y, 8.4), (B+1.25, y, 8.4), 0.22, "lanstep")
    shell.beam((B-0.2, y, 14.6), (B+1.25, y, 14.6), 0.22, "lanstep")
front_sign("pt0", -34.0, 16.6, 9.2, 6.3, "lanorange", B-0.65)
front_sign("pt3", -23, 18.03, 5.5, 0.8, "lanwall", B+0.1)
sign("20", -27.75, 18.03, 2.8, 1.15, "lanblack", "lanorange")
sign("20:38", 28.0, 15.6, 3.7, 1.4, "lanblack", "lanorange")
front_sign("mid3", 26.1, 12.33, 8, 3.1, "lanwall")
front_sign("side0", 35.7, 14, 8.2, 5.6, "lanblue")
front_sign("side1", 44.5, 12.8, 8.4, 3.2, "lanblue")
PLATE = (B - 0.02, 18.0, 15.3)                         # 영구결번 26 (박경완, 2014년). 흰 원판과 짙은 테가 벽에서 떠 있고 밤에는 뒤에서 빛이 번진다 [사진]


def lathe(rings, color, n=64):
    """벽에서 홈 쪽으로 돌려 깎은 모양. rings = (반지름, 벽에서 떨어진 거리)"""
    at = lambda t, r, d: (PLATE[0] - d*0.75, PLATE[1] + 0.75*r*math.cos(t), PLATE[2] + 0.75*r*math.sin(t))
    for (r0, d0), (r1, d1) in zip(rings, rings[1:]):
        for i in range(n):
            u, v = math.tau * i / n, math.tau * (i + 1) / n
            m = (u + v) / 2
            quad = [at(u, r0, d0), at(v, r0, d0), at(v, r1, d1), at(u, r1, d1)]
            if color == "lanplate" and "disc" in art.tiles:
                art._draw(shell, "disc", quad[::-1], True)
            else:
                face(shell, quad, color, (r1 - r0, (d1 - d0) * math.cos(m), (d1 - d0) * math.sin(m)))


def bulge(r):
    """공의 한쪽처럼 가운데가 0.62m 불룩한 면: 벽에서 떨어진 거리"""
    return 0.15 - 0.449 + math.sqrt(max(0.0, 1.0688 ** 2 - r * r))


def raised(body, size, slim, thick, color):
    """불룩한 면을 따라 휘어 도드라진 글자"""
    import bmesh
    cu = bpy.data.curves.new("t", "FONT")
    cu.body, cu.size, cu.align_x, cu.align_y, cu.resolution_u, cu.font = body, size, "CENTER", "CENTER", 4, kit.font()
    ob = bpy.data.objects.new("t", cu)
    bpy.context.collection.objects.link(ob)
    bpy.context.view_layer.update()
    bm = bmesh.new()
    bm.from_mesh(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh())
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-4)
    for _ in range(3):
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bmesh.ops.subdivide_edges(bm, edges=[e for e in bm.edges if e.calc_length() > 0.12], cuts=1)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    cy = (min(v.co.y for v in bm.verts) + max(v.co.y for v in bm.verts)) / 2

    def at(v, up):
        y, z = v.co.x * slim, v.co.y - cy
        return PLATE[0] - 0.75*bulge(math.hypot(y, z)) - up, PLATE[1] + 0.75*y, PLATE[2] + 0.75*z
    for f in bm.faces:
        a, b, c = (at(v, thick) for v in f.verts)
        face(shell, [a, b, c, tuple((u + w) / 2 for u, w in zip(a, c))], color, (-1, 0, 0))
    for e in bm.edges:
        if len(e.link_faces) == 1:
            p, q = (v.co for v in e.verts)
            m = e.link_faces[0].calc_center_median()
            out = (q.y - p.y, p.x - q.x)
            s = 1 if (p.x - m.x) * out[0] + (p.y - m.y) * out[1] >= 0 else -1
            u, v = e.verts
            face(shell, [at(u, -0.02), at(v, -0.02), at(v, thick), at(u, thick)], color, (0, out[0] * s, out[1] * s))
    bm.free()
    bpy.data.objects.remove(ob)
    bpy.data.curves.remove(cu)


for k in range(8):                                    # 벽에 세운 받침
    a = math.tau * (k + 0.5) / 8
    y, z = PLATE[1] + 0.59 * math.cos(a), PLATE[2] + 0.59 * math.sin(a)
    shell.beam((PLATE[0], y, z), (PLATE[0] - 0.12, y, z), 0.06, "lanrail")
lathe([(1.02, 0.10), (0.60, 0.10)], "lanbronze")                                             # 뒤판
lathe([(1.02, 0.10), (1.09, 0.12), (1.09, 0.22), (1.06, 0.25), (0.975, 0.25), (0.955, 0.16)], "lanbronze")              # 얇고 짙은 청동 테
lathe([(0.97 * math.cos(math.pi / 2 * i / 14) + 0.001, bulge(0.97 * math.cos(math.pi / 2 * i / 14))) for i in range(15)], "lanplate")   # 공처럼 불룩한 흰 판
raised("26", 1.42, 0.80, 0.05, "lannumber")
for s, colors in ((-1, ("lansky", "lanpurple", "lanyellow")), (1, ("lanmustard", "lanmark", "lanred"))):
    for k, color in enumerate(colors):
        y, z = 41.5*s, 29.6 - 3.75*k
        w, h = (13, 3.4) if s < 0 else (12.5, 3.1)
        front_sign(("lt" if s < 0 else "rt") + str(k+1), y, z, w, h, color)
        for e in (-1, 1):
            shell.beam((B, y+5*e, z), (B+0.55, y+5*e, z), 0.25, "steel")
            for j in range(25):
                art.panel(shell, "trim", (B-0.26, y+w*(j/24-0.5), z+e*h/2), math.pi, .105, .105)
            for j in range(1, 7):
                art.panel(shell, "trim", (B-0.26, y+e*w/2, z+h*(j/7-0.5)), math.pi, .105, .105)
    for w in (-5, 5):
        shell.beam((B + 0.5, 41.5 * s + w, 16.5), (B + 0.5, 41.5 * s + w, 31.2), 0.35, "steel")
    shell.beam((B + 0.5, 41.5 * s - 8, 19.2), (B + 0.5, 41.5 * s + 8, 19.2), 0.6, "lanwall")
BW, BH, BZ = 63.4, 17.96, 20.1                        # [공표] 63.398 x 17.962m. 아래 끝 높이는 [사진]
shell.box((B + 1.0, 0, BZ + BH / 2), (1.6, BW + 0.8, BH + 0.8), 0, "lanblack")
for y in [-28 + 8 * i for i in range(8)]:             # 뒤의 철골
    shell.beam((B + 4.6, y, 8), (B + 4.6, y, BZ + BH), 0.35, "lantruss")
    for k in range(3):
        shell.beam((B + 1.8, y, BZ + 6 * k), (B + 4.6, y, BZ + 6 * k + 5), 0.2, "lantruss")


top = BZ + BH + 0.5
ys = [-32.1 + 64.2 * i / 180 for i in range(181)]


def crown(y):
    if y < -10:
        return max(1.0 + 0.092*(y+32), 4.6-abs(y+22.5)*.84, 6.0-abs(y+16)*.64)
    if y < 9:
        return 1.32 + .46*math.cos((y+10)*.31)
    return 1.65 + 3.45*max(0, math.sin(math.pi*(y-9)/23.1))**0.78


def outline(pts, x=0.14, thick=0.135):
    for (y,z), (v,h) in zip(pts, pts[1:]):
        shell.beam((B+x, y, top+z), (B+x, v, top+h), thick, "lanmast")
        count = max(1, round(math.hypot(v-y,h-z)/0.34))
        for j in range(count):
            art.panel(shell, "trim", (B+x-thick*.6, y+(v-y)*j/count, top+z+(h-z)*j/count), math.pi, .085, .085)


for y in ys:
    h = crown(y)
    c = "lanframer" if y < -10 or y > 9 else "lanyellow"
    shell.box((B+.6, y, top+h/2), (.14, .24, h), 0, c)
outline([(y, crown(y)) for y in ys], .42)
for y,h in ((-22.5,4.6), (-16,6)):
    outline([(y-.73,0),(y-.73,2.2),(y,h),(y+.73,2.2),(y+.73,0)])
outline([(-25.3,2.14),(-9,2.14)])
# 비행기와 선박은 세로살 앞에 개별 실루엣을 세운다.
for pts in [
        [(-11.5,3.5),(-8.4,3.1),(-5.5,2.9),(-2.6,4.1),(-1.5,4.2),(-2.6,3.3),
         (-4.4,2.6),(-4.1,1.9),(-3.4,1.2),(-4.7,1.4),(-6.2,1.92),(-9.2,1.3),(-8.3,2.1)],
        [(16,.2),(14,3.15),(18,2.84),(20,3.78),(22,4.08),(23.9,3.86),(25.1,3.1),
         (26.6,2.6),(27,1.5),(27,.2)]]:
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    for tri in tessellate_polygon([[Vector((y,h,0)) for y,h in pts]]):
        p,q,r = [(B+.03,pts[i][0],top+pts[i][1]) for i in tri]
        face(shell, [p,q,r,tuple((a+b)/2 for a,b in zip(p,r))], "lanframeb", (-1,0,0))
    outline(pts+[pts[0]], -.08)
outline([(18,2.84),(21,3.32),(22.8,3.22),(20,2.6),(26.8,1.5)], -.12)
outline([(21,2.7),(25,2.23)], -.12)
shell.beam((B+.7, -16, top+5.8), (B+.7, -16, top+8.2), .055, "steel")


for i in range(0, len(ys) - 6, 6):                    # 장식 철골의 두께: 뒤쪽 틀, 가로보, 엇갈린 살 [사진]
    y0, y1 = ys[i], ys[i + 6]
    h0, h1 = crown(y0), crown(y1)
    shell.beam((B + 2.6, y0, top), (B + 2.6, y0, top + h0), 0.16, "lanmast")
    shell.beam((B + 2.6, y0, top + h0), (B + 2.6, y1, top + h1), 0.18, "lanmast")
    shell.beam((B + 0.6, y0, top + h0), (B + 2.6, y0, top + h0), 0.12, "lanmast")
    shell.beam((B + 0.8, y0, top + 0.2), (B + 2.6, y1, top + h1 * 0.95), 0.10, "lanmast")
    for e in (0.35, 0.68):
        shell.beam((B + 0.42, y0, top + h0 * e), (B + 0.42, y1, top + h1 * e), 0.11, "lanframer" if i % 12 else "lanmast")
    if min(h0, h1) > 2.6:
        shell.beam((B + 0.40, y0, top + 0.2), (B + 0.40, y1, top + h1 * 0.95), 0.10, "lanmast")
for s in (1, -1):                                     # 옆 테두리 살
    for k in range(7):
        shell.box((B + 0.6 + 0.4 * k, s * (BW / 2 + 0.75 + 0.36 * k), BZ + BH / 2 + 0.3), (0.10, 0.16, BH + 4.0), 0, "lanframer" if k % 2 else "lanframeb")
    for x, o in ((0.5, 0.7), (3.2, 3.2)):
        shell.beam((B + x, s * (BW / 2 + o), BZ - 1.5), (B + x, s * (BW / 2 + o), top + 2.2), 0.3, "lanmast")
for y in range(-4, 11, 2):
    shell.beam((B+.24,y,top+1.2), (B+.24,y,top+7.35), .083, "lanmast")
for i in range(8):
    z = top+1.75+i*.8
    shell.beam((B+.24,-4,z), (B+.24,10,z), .085, "lanmast")
if not art.panel(shell, "script", (B-.19, 3, top+4.45), math.pi, 6.28, 13.75):
    shell.text("Landers", (B-.19, 3, top+4.45), math.pi, 3.3, "lanred")
for z in (BZ - 0.25, BZ + BH + 0.25):                 # 화면 테두리: 화면보다 앞으로 나온 금속 틀
    shell.box((B - 0.12, 0, z), (0.5, BW + 1.0, 0.42), 0, "landark")
for y in (-BW / 2 - 0.3, BW / 2 + 0.3):
    shell.box((B - 0.12, y, BZ + BH / 2), (0.5, 0.42, BH + 0.9), 0, "landark")
for y in (-4, 0, 4, 7):
    shell.beam((B + 0.7, y, top + 2), (B + 0.7, y, top + 7.4), 0.12, "lanmast")

# 오른쪽 뒤의 비틀린 회색 탑 [사진: (165, 38.5), 높이 약 54m]
wide = lambda z: 2.6 + 10.0 * max(0.0, 1 - z / 50.0) ** 1.5
ring = lambda z: [(165 + a * wide(z) * 0.62, 38.5 + (b * wide(z) if b > 0 else b * 2.6), z) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
for k in range(26):
    p, q = ring(2.0 * k), ring(2.0 * k + 2.0)
    for i in range(4):
        j = (i + 1) % 4
        face(shell, [p[i], p[j], q[j], q[i]], "lanconc", ((p[i][0] + p[j][0]) / 2 - 165, (p[i][1] + p[j][1]) / 2 - 39.5, 0))
    w = wide(2.0 * k)
    shell.box((165 - w * 0.62 - 0.02, 38.5 + (w - 2.6) / 2, 2.0 * k), (0.06, w + 2.6, 0.10), 0, "lanstep")
shell.box((165, 38.5, 53.0), (3.6, 5.2, 2.4), 0, "lanconc")
shell.box((165, 38.5, 52.0), (4.6, 6.4, 0.3), 0, "lanstep")

for s in (1, -1):                                     # 외야 조명탑 둘 [사진: (140, ±71), 높이 46m]
    x, y, n = 140.0, 71.0 * s, math.atan2(-71.0 * s, -115.0)
    for z0, z1, w in ((0, 14, 1.15), (14, 28, 0.95), (28, 46, 0.75)):
        shell.beam((x, y, z0), (x, y, z1), w, "steel")
    c, q = math.cos(n), math.sin(n)
    at = lambda f, o, z: (x + c * f - q * o, y + q * f + c * o, z)
    for row in range(6):
        z = 39.4 + 1.22 * row
        for f in (0.35, -0.75):
            shell.beam(at(f, -3.35, z - 0.48), at(f, 3.35, z - 0.48), 0.11, "lanhousing")
        shell.box(at(-0.2, 0, z - 0.56), (1.1, 6.7, 0.05), n, "steel")      # 점검 발판
        for k in range(8):
            o = -3.0 + 6.0 * k / 7
            ring = [(o + 0.40 * math.cos(math.tau * e / 8), z + 0.40 * math.sin(math.tau * e / 8)) for e in range(8)]
            for (o0, z0), (o1, z1) in zip(ring, ring[1:] + ring[:1]):      # 둥근 갓
                m, v = (o0 + o1) / 2 - o, (z0 + z1) / 2 - z
                face(shell, [at(0.95, o0, z0), at(0.95, o1, z1), at(0.30, o + (o1 - o) * 0.5, z + (z1 - z) * 0.5), at(0.30, o + (o0 - o) * 0.5, z + (z0 - z) * 0.5)], "lanhousing", (-q * m, c * m, v))
                face(shell, [at(0.93, o0, z0), at(0.93, o1, z1), at(0.93, o + (o1 - o) * 0.72, z + (z1 - z) * 0.72), at(0.93, o + (o0 - o) * 0.72, z + (z0 - z) * 0.72)], "steel", (c, q, 0))
                face(shell, [at(0.92, o + (o0 - o) * 0.72, z + (z0 - z) * 0.72), at(0.92, o + (o1 - o) * 0.72, z + (z1 - z) * 0.72), at(0.92, o + 0.01, z), at(0.92, o, z)], "lamp", (c, q, 0))
    for o in (-3.35, -1.15, 1.15, 3.35):
        for f in (0.35, -0.75):
            shell.beam(at(f, o, 38.6), at(f, o, 46.3), 0.12, "lanhousing")
    for o0, o1 in ((-3.35, 0), (3.35, 0)):
        shell.beam(at(-0.75, o0, 38.8), at(-0.75, o1, 46.2), 0.08, "lanhousing")
        shell.beam(at(0, o0, 38.7), at(0, 0, 36.4), 0.16, "steel")

# --- 우익: 외야패밀리존, 바비큐존, 음식점 [사진·배치도] ---
RR = OF0 + OFD * 19
sheet(shell, Outfield, RR, OFZ + OFH * 18, 93.0, OFZ + OFH * 18, 9.6, 30.5, "lanconc", "up")
DESK = ((31.4, 40.4), (41.8, 52.6), (54.0, 65.8))     # 구역 셋, 사이는 계단 [사진]
for k in range(5):                                    # 주황 나무 탁자 단
    r, z = OF0 + 2.5 * k, OFZ + 0.95 * k
    slab(shell, Outfield, r, r + 2.5, 0.0, z, 31.0, 66.0, "lanstep", "lanconc")
    for t0, t1 in DESK:
        slab(shell, Outfield, r + 0.02, r + 0.10, z + 0.42, z + 1.02, t0, t1, "lanwood")        # 앞판: 밑이 떠서 그늘이 진다
        slab(shell, Outfield, r + 0.02, r + 0.62, z + 1.02, z + 1.08, t0, t1, "lanwood", "lanorange")
        for t in (t0, t1):
            shell.beam(Outfield.at(r + 0.3, t, z), Outfield.at(r + 0.3, t, z + 1.02), 0.09, "landark")
        n = int((t1 - t0) / 1.05)
        for i in range(n):
            f, a = local(Outfield, r + 1.15, t0 + (t1 - t0) * (i + 0.5) / n, z)
            shell.box(f(0, 0, 0.45), (0.44, 0.46, 0.06), a, "langreen")
            shell.box(f(0.20, 0, 0.70), (0.05, 0.46, 0.44), a, "langreen")
            shell.box(f(0, 0, 0.21), (0.07, 0.07, 0.42), a, "landark")
            seat_count["외야패밀리존"] = seat_count.get("외야패밀리존", 0) + 1
    for t0, t1 in ((40.4, 41.8), (52.6, 54.0)):
        slab(shell, Outfield, r + 0.2, r + 1.4, z, z + 0.32, t0 + 0.1, t1 - 0.1, "lanstep", "lanconc")
        slab(shell, Outfield, r + 1.3, r + 2.5, z, z + 0.64, t0 + 0.1, t1 - 0.1, "lanstep", "lanconc")
ZB, RBQ = OFZ + 0.95 * 5 + 0.3, OF0 + 12.5            # 7.95, 85.7
slab(shell, Outfield, RBQ, 99.0, 0, ZB, 31.0, 70.0, "lanstep", "lanconc")
for j, (lo, hi, color) in enumerate(((31.2, 40.65, "lanyellow"), (41.05, 57.5, "lansky"), (58, 66, "lanmaroon"))):
    for k in range(3):
        r, z = RBQ - 0.05 + 3.1*k, ZB + 1.14*k
        if k:
            slab(shell, Outfield, r, r+3.1, ZB, z, lo, hi, "lanstep")
        sheet(shell, Outfield, r, z-.35, r, z+.78, lo, hi, color, "in")
        if j == 0:
            strip("bb1", Outfield, r-.04, lo, hi, z-.34, z+.76, 3)
        if j == 1:
            for i in range(4):
                a, b = lo+(hi-lo)*i/4, lo+(hi-lo)*(i+1)/4
                strip("fl4" if (i+k)%2 else "bb5", Outfield, r-.04, a, b, z-.34, z+.76)
for i in range(19):
    for r in (RBQ + 1.2, RBQ + 4.4, RBQ + 7.4):
        f, a = local(Outfield, r, 32.4 + 1.75 * i, ZB + 1.14*round((r-RBQ-1.2)/3.1))
        shell.box(f(0, 0, 0.74), (0.8, 1.6, 0.07), a, "lanwood")
        shell.box(f(0, 0, 0.36), (0.1, 0.1, 0.7), a, "landark")
        for o in (-0.62, 0.62):
            shell.box(f(o, 0, 0.44), (0.32, 1.6, 0.06), a, "lanwood")
for i, (lo, hi, color) in enumerate(((31.1, 41, "lanred"), (41, 57.8, "lanbbq"))):
    sheet(shell, Outfield, RBQ+.8, ZB+5.2, RBQ+10.5, ZB+5.9, lo, hi, color, "up")
    sheet(shell, Outfield, RBQ+.8, ZB+5.0, RBQ+10.5, ZB+5.7, lo, hi, color, "down")
    sheet(shell, Outfield, RBQ+.75, ZB+4.15, RBQ+.75, ZB+5.3, lo, hi, color, "in")
    strip("bbroof"+str(i), Outfield, RBQ+.71, lo, hi, ZB+4.16, ZB+5.29)
for i in range(11):
    for r in (RBQ + 0.9, RBQ + 10.2):
        shell.beam(Outfield.at(r, 31.35 + 2.62 * i, ZB), Outfield.at(r, 31.35 + 2.62 * i, ZB + 5.4), 0.26, "lanred")
f, a = local(Outfield, 97.5, 66.0, ZB)                # 흰 음식점 건물
shell.box(f(0, 0, 2.6), (5.0, 24.0, 5.2), a, "lanwall")
for w, c, o, l in (("FOOD", "lanred", -4.5, 6.5), ("푸드코트", "lanorange", 3.2, 6.5), ("CAFE", "lansky", 9.4, 4.0)):
    shell.box(f(-2.56, o, 3.6), (0.12, l, 1.7), a, c)
    shell.text(w, f(-2.66, o, 3.6), a + math.pi, 1.05, "lanmark")
    shell.box(f(-2.54, o, 1.3), (0.08, l * 0.8, 1.7), a, "lanblack")
rail(shell, Outfield, RBQ + 0.2, ZB + 0.7, 57.6, 70.0, 0.5, "lanrail", bars=1)
# 우중간 벽과 고정 받침. 국기 게양대는 양쪽보다 1.6 m 높다.
shell.box((138, 61, 6.65), (1.2, 19, 13.3), 0, "lanstep")
ads.flags(shell, field, "Landers", OUT, [
    ((138, 55, 13.3), 7.6, None, "184DA3"),
    ((138, 62, 13.3), 9.2, "korea", "FFFFFF"),
    ((138, 67.4, 13.3), 7.6, 0, "FFFFFF"),
], width=2.7, yaw=-0.35, metal="steel")

for s in (1, -1):                                     # 옆벽의 거푸집 줄눈
    for i in range(1, 9):
        rr = OF0 + 1.7 * i
        for e in (0.03,):
            t = s * 76.0
            shell.beam(Outfield.at(rr, t, 0.2), Outfield.at(rr, t, OFZ + OFH * (rr - OF0) / OFD), 0.07, "lanconc")

# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
MOUND, RI, TRACK = 18.44, 29.0, 4.6                   # 워닝트랙 너비는 사진에서 어림
FL = lambda u: max(1.0, 2.46 - 0.0412 * (u - 4))      # 파울 라인 바깥 흙 폭: 홈 쪽 2.4m, 1루 옆 1.5m [사진]


def dirt_edge(deg):
    """마운드 가운데의 내야 흙 원을 홈에서 본 거리"""
    c = math.cos(math.radians(deg))
    return MOUND * c + math.sqrt(RI * RI - MOUND * MOUND * (1 - c * c))


STRIPES = 30
for i in range(STRIPES):                              # [사진·배치도] 부챗살 잔디
    for j in range(4):
        a0, a1 = (-45 + 90 * (i + (j + e) / 4) / STRIPES for e in (0, 1))
        reach = lambda d, e: dirt_edge(d) + (math.hypot(*fence_at(d)) - TRACK - dirt_edge(d)) * e
        pol = lambda d, e: (reach(d, e) * math.cos(math.radians(d)), reach(d, e) * math.sin(math.radians(d)), 0.0125)
        for e0, e1 in ((0, 0.5), (0.5, 1)):
            face(field, [pol(a0, e0), pol(a0, e1), pol(a1, e1), pol(a1, e0)], "langrassa" if i % 2 else "langrassb", UP)
for p, q in zip(outfield, outfield[1:]):              # 모래색 워닝트랙
    g = lambda t: tuple(k * (1 - TRACK / math.hypot(*t)) for k in t)
    face(field, [(*g(p), 0.0135), (*p, 0.0135), (*q, 0.0135), (*g(q), 0.0135)], "lantrack", UP)


def foul(u, o, s, z):
    """파울 라인을 따라 u, 바깥으로 o"""
    r = math.sqrt(0.5)
    return u * r - o * r, (u * r + o * r) * s, z


def to_line(t, r, s):
    """붉은 띠 안쪽 가장자리와, 그 점에서 파울 라인에 내린 자리"""
    x, y, _ = Infield.at(r, t)
    u, o = (x + y) * math.sqrt(0.5), (y - x) * math.sqrt(0.5)
    a = foul(max(u, 1.0), FL(u) if u < 39.5 else 0.08, 1, 0.0100)
    return (a[0], a[1] * min(1.0, t / 25.0) * s, 0.0100), (x, y * s, 0.0100), o > FL(u)


ts = Infield.cuts(0, FULL)
turn = next(t for t, u in zip(ts, ts[1:]) if (t + u) / 2 >= NEAR)
for s in (1, -1):                                     # [공표·사진] 2023년부터 파울 지역 전체가 인조잔디. 관중석을 따라 붉은 띠
    for t0, t1 in zip(ts, ts[1:]):
        r = 24.0 if (t0 + t1) / 2 < NEAR else 26.6
        band = [Infield.at(r - 4.2, s * t0, 0.0110), Infield.at(r, s * t0, 0.0110), Infield.at(r, s * t1, 0.0110), Infield.at(r - 4.2, s * t1, 0.0110)]
        if t1 <= END:
            face(field, band, "lanturfr", UP)
            (a0, b0, o0), (a1, b1, o1) = to_line(t0, r - 4.2, s), to_line(t1, r - 4.2, s)
            if o0 and o1:
                face(field, [a0, b0, b1, a1], "lanturf", UP)
            if t0 == turn:   # 붉은 띠가 물러나는 자리의 틈을 메운다
                a2, b2, o2 = to_line(t0, 24.0 - 4.2, s)
                face(field, [a2, b2, b0, a0], "lanturf", UP)
    e0, e1 = Infield.at(20.0, 52)[:2], Infield.at(20.0, 41)[:2]                      # 홈 양옆의 붉은 길
    face(field, [(-0.6, 4.6 * s, 0.0113), (e0[0], e0[1] * s, 0.0113), (e1[0], e1[1] * s, 0.0113), (-3.4, 2.6 * s, 0.0113)], "lanturfr", UP)
    art.ground(field, "turf1" if s > 0 else "turf3", foul(12, 7, s, .026), -s*math.pi/4,
               4.4 if s > 0 else 3, 6.4 if s > 0 else 8.5)
    if s > 0:
        art.ground(field, "coach", foul(23.55, 5.12, s, .026), -math.pi/4, .9, 6.1)
        art.ground(field, "short", foul(20.98, 6.59, s, .026), math.pi/4, .9, 2.02)
    if s > 0:                                         # 1루 쪽 주자 레인: 라인에서 0.91m, 베이스까지 뒤쪽 절반 [규칙·사진]
        face(field, [foul(13.72, 0.91, s, 0.0125), foul(27.43, 0.91, s, 0.0125), foul(27.43, 0.99, s, 0.0125), foul(13.72, 0.99, s, 0.0125)], "lanline", UP)
    for (u0, o0), (u1, o1) in (((20.5, 4.6), (20.5, 7.6)), ((26.6, 4.6), (26.6, 7.6)), ((20.5, 4.6), (26.6, 4.6))):   # 코치석
        w = 0.05
        du, do = (w, 0) if u0 == u1 else (0, w)
        face(field, [foul(u0 - du, o0 - do, s, 0.016), foul(u1 - du, o1 - do, s, 0.016), foul(u1 + du, o1 + do, s, 0.016), foul(u0 + du, o0 + do, s, 0.016)], "lanline", UP)
for k in range(12):                                   # 내야 흙을 고른 자국: 마운드를 중심으로 한 옅은 띠
    q0 = 19.4 + 0.8 * k
    for i in range(60):
        a0, a1 = math.radians(-100 + 200 * i / 60), math.radians(-100 + 200 * (i + 1) / 60)
        p = lambda a, r: (MOUND + r * math.cos(a), r * math.sin(a), 0.0060)
        if k % 2 and all(v[0] > abs(v[1]) - 0.9 for v in (p(a0, q0), p(a0, q0 + 0.8), p(a1, q0 + 0.8), p(a1, q0))):
            face(field, [p(a0, q0), p(a0, q0 + 0.8), p(a1, q0 + 0.8), p(a1, q0)], "landrag", UP)
wr = random.Random(5)


def rake(at, a0, a1, r, w, color):
    """고무래가 지나간 가는 줄: 양끝이 뾰족하다"""
    n = max(2, int(abs(a1 - a0) * r / 0.6))
    side = lambda k, s: at(a0 + (a1 - a0) * k / n, r + s * w / 2 * math.sin(math.pi * (0.04 + 0.92 * k / n)))
    for k in range(n):
        face(field, [side(k, -1), side(k, 1), side(k + 1, 1), side(k + 1, -1)], color, UP)


for _ in range(420):                                  # [더쇼 26] 내야 흙을 민 밝은 줄
    r, a, l = wr.uniform(19.2, 28.7), math.radians(wr.uniform(-92, 92)), wr.uniform(1.0, 5.5)
    if all(MOUND + r * math.cos(b) > abs(r * math.sin(b)) + 0.6 and abs(MOUND + r * math.cos(b) - 19.4) + abs(r * math.sin(b)) > 18.4 for b in (a, a + l / r)):
        rake(lambda b, q: (MOUND + q * math.cos(b), q * math.sin(b), 0.00605), a, a + l / r, r, wr.uniform(0.02, 0.07), wr.choice(("lanrake", "lanrake", "landrag")))
for _ in range(380):                                  # 워닝트랙
    a, l, o = wr.uniform(-43.5, 42), wr.uniform(1.5, 6.0), wr.uniform(0.35, TRACK - 0.25)

    def track(b, q):
        x, y = fence_at(math.degrees(b))
        k = 1 - (q - 100) / math.hypot(x, y)
        return x * k, y * k, 0.0137
    rake(track, math.radians(a), math.radians(a) + l / 110, 100 + o, wr.uniform(0.025, 0.08), wr.choice(("lantrackb", "lantrackb", "landry")))
worn = []


def scuff(x, y, rx, ry, yaw, color, z):
    """사용 흔적: 가장자리가 들쭉날쭉한 얼룩. 같은 높이라 서로 겹치지 않게 놓는다"""
    reach = 1.15 * max(rx, ry)
    if any(math.hypot(x - u, y - v) < reach + k for u, v, k in worn):
        return
    worn.append((x, y, reach))
    n = 22
    edge = []
    for i in range(n):
        a, k = math.tau * i / n, wr.uniform(0.62, 1.15)
        u, v = rx * k * math.cos(a), ry * k * math.sin(a)
        edge.append((x + u * math.cos(yaw) - v * math.sin(yaw), y + u * math.sin(yaw) + v * math.cos(yaw), z))
    for i in range(n):
        p, q = edge[i], edge[(i + 1) % n]
        m = tuple((a + b) / 2 for a, b in zip(q, (x, y, z)))
        face(field, [(x, y, z), p, q, m], color, UP)


for x, y in ((19.4, 19.4), (38.8, 0.0), (19.4, -19.4)):   # 베이스 둘레의 마른 흙과 파인 자리
    for _ in range(30):
        scuff(x + wr.uniform(0.2, 2.9), y + wr.uniform(-2.2, 2.2), wr.uniform(0.25, 0.8), wr.uniform(0.15, 0.4), wr.uniform(0, 3), wr.choice(("landry", "lanwet")), 0.0061)
for x, y in ((31.5, 15.0), (31.5, -15.0), (41.5, 8.5), (41.5, -8.5)):   # 내야수가 서는 자리
    for _ in range(20):
        scuff(x + wr.uniform(-1.4, 1.4), y + wr.uniform(-1.4, 1.4), wr.uniform(0.3, 0.9), wr.uniform(0.15, 0.4), wr.uniform(0, 3), "landry", 0.0061)
for s in (1, -1):                                     # 주루선: 발자국으로 밝아진 띠
    for i in range(16):
        u = 4 + 1.45 * i
        scuff((u + 0.35) * math.sqrt(0.5) , (u - 0.35) * math.sqrt(0.5) * s, 0.60, 0.17, math.pi / 4 * s, "landry", 0.0061)
for i in range(48):                                   # 홈 주위의 흰 원
    a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
    p = lambda a, r: (r * math.cos(a), r * math.sin(a), 0.0235)
    if math.cos((a0 + a1) / 2) < 0.62:
        face(field, [p(a0, 3.96), p(a1, 3.96), p(a1, 4.10), p(a0, 4.10)], "lanline", UP)
art.ground(field, "home", (-7.95, 0.0, 0.026), 0, 3.6)






# --- 주변 [지도] ---
osm = json.load(open(os.path.join(HERE, "landers_map.json"), encoding="utf-8"))
for i in range(36):                                   # 바닥
    a0, a1 = math.tau * i / 36, math.tau * (i + 1) / 36
    p = lambda a, r, z: (45 + r * math.cos(a), r * math.sin(a), z)
    for r0, r1, c, z in ((90, 165, "lanpave", 0.05), (165, 3200, "lancity", 0.03)):
        face(city, [p(a0, r0, z), p(a0, r1, z), p(a1, r1, z), p(a1, r0, z)], c, UP)


def patch(x0, x1, y0, y1, color, z):
    nx, ny = max(1, round((x1 - x0) / 60)), max(1, round((y1 - y0) / 60))
    for i in range(nx):
        for j in range(ny):
            u0, u1 = x0 + (x1 - x0) * i / nx, x0 + (x1 - x0) * (i + 1) / nx
            v0, v1 = y0 + (y1 - y0) * j / ny, y0 + (y1 - y0) * (j + 1) / ny
            city.quad((u0, v0, z), (u1, v0, z), (u1, v1, z), (u0, v1, z), color)


for x0, x1, y0, y1 in ((150, 205, -230, 128), (205, 330, -120, 18), (-130, 130, -260, -118), (-160, 40, 108, 330), (330, 395, -420, 520)):
    patch(x0, x1, y0, y1, "lanwood2", 0.07)
for x0, x1, y0, y1 in ((193, 218, 52, 72), (260, 300, 15, 84), (-137, -98, -60, 76)):      # 주차장
    level = 11.0 if x0 == 193 else 0.0
    lights.parking(x0 + 10.75, x1, y0, y1, level + .09)
    patch(x0, x1, y0, y1, "lanasphalt", level + 0.09)
    x = x0 + 5
    while x < x1 - 5:
        for k in range(int((y1 - y0 - 4) / 2.6)):
            y = y0 + 2 + 2.6 * k
            city.box((x, y, level + 0.11), (5.0, 0.12, 0.04), 0, "lanmark")
            if rnd.random() < 0.55:
                c = rnd.choice(("lanmark", "landark", "steel", "lanmark", "steel", "lannavy"))
                city.box((x, y + 1.3, level + 0.62), (4.5, 1.8, 0.75), 0, c)
                city.box((x - 0.2, y + 1.3, level + 1.22), (2.4, 1.6, 0.5), 0, "landark")
        x += 11.5
WIDE = dict(M=26, m=9, T=24, P=26, S=28, k=10, p=9, t=14, r=8, u=7, v=6, d=8, f=3)
for road_id, (kind, pts) in enumerate(osm["roads"]):
    w = WIDE.get(kind, 7)
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        n = math.hypot(bx - ax, by - ay)
        if n < 1 or min(math.hypot(ax - 45, ay), math.hypot(bx - 45, by)) < (106 if kind == "f" else 112) or min(math.hypot(ax - 221.5, ay - 241), math.hypot(bx - 221.5, by - 241)) < 130:
            continue
        ux, uy = (bx - ax) / n, (by - ay) / n
        ox, oy, z = -uy * w / 2, ux * w / 2, 4.2 if kind == "M" else 0.13 if w > 12 else 0.11
        if kind == "f":
            z = 0.16
        lights.road(road_id, (ax,ay), (bx,by), w, z)
        ax, ay, bx, by = ax - ux * w * 0.2, ay - uy * w * 0.2, bx + ux * w * 0.2, by + uy * w * 0.2
        face(city, [(ax + ox, ay + oy, z), (bx + ox, by + oy, z), (bx - ox, by - oy, z), (ax - ox, ay - oy, z)], "lanroad", UP)
        if kind == "M":
            for e in (1, -1):
                both(city, [(ax + e * ox, ay + e * oy, 0), (bx + e * ox, by + e * oy, 0), (bx + e * ox, by + e * oy, 5.2), (ax + e * ox, ay + e * oy, 5.2)], "lancurb")
        if w > 9:
            for k in range(int(n / 10)):
                for o in ((-0.25, 0.25) if w > 20 else (0,)):
                    d = (k + 0.5) * 10
                    city.box((ax + ux * d + ox * o * 2, ay + uy * d + oy * o * 2, z + 0.02), (4.0, 0.2, 0.03), math.atan2(uy, ux), "lanmark")


def block(pts, h, color, storey=3.0):
    """평면 모양 그대로 세운 건물: 층마다 창 띠"""
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    area = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])) / 2
    if abs(area) < 12:
        return
    if area < 0:
        pts = pts[::-1]
    for p, q in zip(pts, pts[1:] + pts[:1]):
        n = math.dist(p, q)
        if n < 0.5:
            continue
        o = ((q[1] - p[1]) / n, -(q[0] - p[0]) / n, 0)
        face(city, [(*p, 0), (*q, 0), (*q, h), (*p, h)], color, o)
        if n > 5:
            u, v = [(p[0] * (1 - e) + q[0] * e + o[0] * 0.06, p[1] * (1 - e) + q[1] * e + o[1] * 0.06) for e in (0.08, 0.92)]
            for k in range(int(h / storey)):
                z = storey * k + 1.0
                face(city, [(*u, z), (*v, z), (*v, z + 1.4), (*u, z + 1.4)], "langlass", o)
            for k in range(1, int(n / 7)):
                e = k / int(n / 7)
                city.box((p[0] + (q[0] - p[0]) * e + o[0] * 0.15, p[1] + (q[1] - p[1]) * e + o[1] * 0.15, h / 2), (0.7, 0.4, h), math.atan2(q[1] - p[1], q[0] - p[0]), color)
    for tri in tessellate_polygon([[Vector((*p, h)) for p in pts]]):
        a, b, c = ((*pts[i], h) for i in tri)
        face(city, [a, b, c, tuple((a[i] + c[i]) / 2 for i in range(3))], "lancurb", UP)
    if h > 100:
        lights.roofs.append((sum(p[0] for p in pts)/len(pts), sum(p[1] for p in pts)/len(pts), h+3.6))
    if h > 20:
        city.box((sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts), h + 1.8), (6, 6, 3.6), 0, color)


for n, (levels, kind, pts) in enumerate(osm["buildings"]):
    pts = [tuple(p) for p in pts]
    cx, cy = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
    if len(pts) > 25 or len(pts) < 3 or math.hypot(cx - 45, cy) < 120 or math.hypot(cx - 221.5, cy - 241) < 135:
        continue
    r = random.Random(n)
    block(pts, levels * 2.9 if levels else r.choice((9, 12, 15)) if math.hypot(cx, cy) > 250 else 6, r.choice(("lanapt", "lanapt", "lanaptb", "lanaptc") if levels > 9 else ("lanwall", "lanapt", "lanaptb", "lanbeige")))
for i in range(52):                                   # 지도 밖의 먼 시가지: 낮고 흐리다 [사진]. 홈 뒤쪽은 고층 단지
    front = i < 24
    a, d = math.radians(rnd.uniform(-60, -19) if front else rnd.uniform(100, 260)), rnd.uniform(1500, 2400) if front else rnd.uniform(950, 1900)
    x, y, l, yaw = d * math.cos(a), d * math.sin(a), rnd.uniform(26, 60), rnd.choice((0.2, 0.2 + math.pi / 2, 0.5))
    c, q = math.cos(yaw), math.sin(yaw)
    block([(x + c * u * 7.5 - q * v * l / 2, y + q * u * 7.5 + c * v * l / 2) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], rnd.uniform(22, 52) if front else rnd.uniform(45, 85), rnd.choice(("lanapt", "lanapt", "lanaptb")), 3.4)
for x, y, h, c in ((752, -249, 60, "lanapt"), (764, -232, 56, "lanaptc"), (760, -214, 65, "lanaptc"), (752, -205, 62, "lanaptb"), (752, -188, 72, "lanapt"), (768, -175, 77, "lanaptb"), (758, -163, 76, "lanaptc"), (762, -150, 70, "lanapt"), (752, -129, 76, "lanaptb")):      # [사진] 빅보드 왼쪽의 고층 동
    block([(x + a, y + b) for a, b in ((-8, -8), (8, -8), (8, 8), (-8, 8))], h, c, 3.0)

for _ in range(430):                                  # 먼 시가지의 낮은 건물과 사이사이의 숲 띠 [사진: 지평선이 흰 건물과 나무로 찬다]
    a, d = math.radians(rnd.uniform(-75, 8)), rnd.uniform(620, 2600)
    x, y = d * math.cos(a), d * math.sin(a)
    if rnd.random() < 0.5:
        city.box((x, y, 4.0), (rnd.uniform(12, 26), rnd.uniform(60, 170), rnd.uniform(6, 13)), a + rnd.uniform(-0.3, 0.3), rnd.choice(("lanwood2", "lanhill")))
    else:
        h = rnd.uniform(9, 26)
        city.box((x, y, h / 2), (rnd.uniform(12, 22), rnd.uniform(18, 55), h), a + rnd.uniform(-0.3, 0.3), rnd.choice(("lanapt", "lanapt", "lanaptb", "lanaptc")))

# 문학박태환수영장: 낮고 넓은 푸른빛 돔
PX, PY = 322.5, -204.5
for r0, z0, r1, z1, c in ((66, 0, 67, 7, "lanwall"), (67, 7, 52, 14.5, "landome"), (52, 14.5, 32, 20, "landome"), (32, 20, 0.2, 23, "landome")):
    for i in range(48):
        a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
        e = lambda a, r, z: (PX + r * 0.72 * math.cos(a), PY + r * math.sin(a), z)
        face(city, [e(a0, r0, z0), e(a1, r0, z0), e(a1, r1, z1), e(a0, r1, z1)], c, (math.cos(a0), math.sin(a0), 0.8))
        if z0 >= 7 and i % 2 == 0:
            city.beam(e(a0, r0, z0 + 0.15), e(a0, r1, z1 + 0.15), 0.4, "lanmem")
        if z0 == 0:
            city.box(e((a0 + a1) / 2, 66.7, 3.6), (0.3, 6.6, 3.4), math.atan2(math.sin(a0), math.cos(a0) * 0.72), "langlass")

# 문학주경기장: 노출 콘크리트 몸체와 흰 막 봉우리 [사진·지도]. 보이는 쪽의 부위는 기준 사진의 화소에서 각도와 높이를 되짚었다
SX, SY, NB = 221.5, 241.0, 24
CAM, HEAD = (-47.9, -6.6, 22.6), math.atan2(4.7, 100.0)   # 기준 사진의 카메라
st = lambda a, r, z: (SX + r * 0.98 * math.cos(a), SY + r * 1.02 * math.sin(a), z)


def seen(u, r=122.0):
    """사진 가로 위치 u(확대한 화소)에 보이는 벽의 각도"""
    want = HEAD + math.atan((2764.8 + u / 1.302 - 1920) / 2552.0)
    best = None
    for i in range(3600):
        a = math.tau * i / 3600
        x, y, _ = st(a, r, 0)
        d = math.hypot(x - CAM[0], y - CAM[1])
        e = abs(math.atan2(y - CAM[1], x - CAM[0]) - want)
        if e < 0.0012 and (best is None or d < best[0]):
            best = (d, a)
    return best[1]


def high(v, a, r=122.0):
    """사진 세로 위치 v 의 높이"""
    x, y, _ = st(a, r, 0)
    depth = (x - CAM[0]) * math.cos(HEAD) + (y - CAM[1]) * math.sin(HEAD)
    return CAM[2] + (1130 - v) * depth / 3323.0


def arc(r0, z0, r1, z1, a0, a1, color, toward, step=0.066):
    n = max(1, math.ceil(abs(a1 - a0) / step))
    for i in range(n):
        p, q = a0 + (a1 - a0) * i / n, a0 + (a1 - a0) * (i + 1) / n
        m = (p + q) / 2
        o = {"out": (math.cos(m), math.sin(m), 0), "in": (-math.cos(m), -math.sin(m), 0.4), "up": UP, "down": DOWN}[toward]
        face(city, [st(p, r0, z0), st(q, r0, z0), st(q, r1, z1), st(p, r1, z1)], color, o)


def ledge(r0, r1, z0, z1, a0, a1, color="lanstad"):
    """앞면·윗면·밑면이 있는 띠"""
    arc(r1, z0, r1, z1, a0, a1, color, "out")
    arc(r0, z1, r1, z1, a0, a1, color, "up")
    arc(r0, z0, r1, z0, a0, a1, "lanstadb", "down")
    for a in (a0, a1):
        both(city, [st(a, r0, z0), st(a, r1, z0), st(a, r1, z1), st(a, r0, z1)], color)


def pane(a, r, w, z0, z1, color="langlass", bars=0, rows=0, frame="lanstadb", round_=False):
    """벽에 난 창. round_ 면 윗머리가 둥글다"""
    ux, uy = -math.sin(a), math.cos(a)
    f = lambda o, s, z: (st(a, r + o, z)[0] + ux * s, st(a, r + o, z)[1] + uy * s, z)
    out = (math.cos(a), math.sin(a), 0)
    h = w / 2
    face(city, [f(0, -h, z0), f(0, h, z0), f(0, h, z1), f(0, -h, z1)], color, out)
    if round_:
        for e in range(8):
            t0, t1 = math.pi * e / 8, math.pi * (e + 1) / 8
            face(city, [f(0, h * math.cos(t0), z1 + h * math.sin(t0)), f(0, h * math.cos(t1), z1 + h * math.sin(t1)), f(0, 0.01, z1), f(0, 0, z1)], color, out)
            city.beam(f(0.12, (h + 0.15) * math.cos(t0), z1 + (h + 0.15) * math.sin(t0)), f(0.12, (h + 0.15) * math.cos(t1), z1 + (h + 0.15) * math.sin(t1)), 0.34, frame)
    for s in (-h - 0.1, h + 0.1):
        city.beam(f(0.12, s, z0), f(0.12, s, z1), 0.3, frame)
    city.beam(f(0.16, -h - 0.2, z0), f(0.16, h + 0.2, z0), 0.36, frame)
    if not round_:
        city.beam(f(0.16, -h - 0.2, z1), f(0.16, h + 0.2, z1), 0.36, frame)
    for k in range(1, bars + 1):
        s = -h + w * k / (bars + 1)
        city.beam(f(0.08, s, z0), f(0.08, s, z1 + (math.sqrt(max(0, h * h - s * s)) if round_ else 0)), 0.13, "landark")
    for k in range(1, rows + 1):
        z = z0 + (z1 - z0) * k / (rows + (0 if round_ else 1))
        city.beam(f(0.08, -h, z), f(0.08, h, z), 0.11, "landark")


# 한 바퀴 도는 몸체. 아래에서부터: 밑단, 어두운 층, 콘크리트 띠와 유리 띠 [사진의 높이]
arc(121, 0, 121, 20.9, 0, math.tau, "lanstadb", "out")
for z0, z1, kind in ((20.9, 23.4, "landark"), (25.6, 28.0, "langlassb"), (30.2, 32.2, "langlass")):
    arc(118.6, z0, 118.6, z1, 0, math.tau, kind, "out")
drum = (seen(185, 124), seen(470, 124))
drum = (min(drum), max(drum))
for z0, z1 in ((23.4, 25.6), (28.0, 30.2), (32.2, 34.8)):
    ledge(118.4, 122.0, z0, z1, 0, math.tau)
arc(116.6, 34.8, 116.6, 45.4, 0, math.tau, "lanstad", "out")
arc(116.6, 34.8, 122, 34.8, 0, math.tau, "lanstadb", "up")
arc(116.6, 43.6, 127, 45.4, 0, math.tau, "lanstadb", "down")
arc(127, 45.4, 127, 49.0, 0, math.tau, "lanstad", "out")
arc(118, 49.0, 127, 49.0, 0, math.tau, "lanstad", "up")
arc(118, 49.0, 80, 14.0, 0, math.tau, "lanstadb", "in")
for i in range(NB * 4):                               # 거푸집 줄눈과 유리 띠의 살
    a = math.tau * i / (NB * 4)
    city.beam(st(a, 127.05, 45.5), st(a, 127.05, 48.9), 0.12, "lanstadb")
    for r, z0, z1 in ((122.05, 23.5, 25.5), (122.05, 28.1, 30.1), (122.05, 32.3, 34.7)):
        city.beam(st(a, r, z0), st(a, r, z1), 0.10, "lanstadb")
    if 2.4 < a < 5.4:
        for k in range(5):
            b = a + math.tau * k / (NB * 20)
            for z0, z1 in ((25.6, 28.0), (30.2, 32.2)):
                city.beam(st(b, 118.75, z0), st(b, 118.75, z1), 0.14, "lanmast")
arc(127.06, 47.0, 127.06, 47.12, 0, math.tau, "lanstadb", "out")

towers = (seen(505, 125), seen(1020, 125))            # 둥근 창이 있는 계단탑 둘
span = towers[1] - towers[0]
pillars = [seen(u, 121.5) for u in (770, 935, 1120, 1325)]
gap = (pillars[-1] - pillars[0]) / 3
print("문학", [round(math.degrees(a), 1) for a in (*drum, *towers, *pillars)], round(math.degrees(span), 1), flush=True)
way = 1 if span > 0 else -1
for k in range(-6, 10):                               # 큰 기둥과 처마를 받치는 팔, 기둥 사이의 벽
    a = pillars[0] + gap * k
    if not 2.2 < a < 5.6 or drum[0] - 0.02 < a < drum[1] + 0.02:
        continue
    city.box(st(a, 120.6, 40.2), (3.0, 2.6, 10.8), a, "lanstad")
    city.beam(st(a, 121.5, 40.0), st(a - gap * 0.30, 125.6, 45.3), 0.9, "lanstad")
    city.beam(st(a, 121.5, 41.0), st(a, 126.4, 45.2), 1.5, "lanstad")
    b = a + gap / 2
    if drum[0] - 0.05 < b < drum[1] + 0.05:
        continue
    kind = k % 4
    if kind == 0:                                     # 깊게 열린 통로
        pane(b, 116.75, 8.2, 35.0, 42.4, "landark", 3, 1)
        city.box(st(b, 119.6, 36.0), (0.15, 9.5, 1.0), b, "lanmast")
        city.beam(st(b - 0.03, 119.4, 35.0), st(b + 0.02, 117.4, 40.0), 0.7, "lanstadb")
    elif kind == 1:                                   # 네모 창 셋
        for j in (-1, 0, 1):
            pane(b + 0.026 * j, 116.75, 1.8, 38.0, 39.9, "langlass", 0, 0, "lanmast")
        pane(b, 116.75, 5.0, 35.0, 37.0, "landark", 2, 0)
    elif kind == 2:
        pane(b, 116.75, 7.0, 35.0, 39.2, "lanstadb", 4, 0)
        city.box(st(b, 118.8, 41.0), (4.4, 9.6, 0.9), b, "lanstad")
    else:                                             # 세 줄 두 칸의 막힌 창틀
        for j in (-1, 0, 1):
            for z in (36.0, 38.6, 41.2):
                pane(b + 0.024 * j, 116.75, 1.5, z, z + 1.5, "lanstadb", 0, 0, "lanstad")
for k in range(-2, 4):
    a = towers[0] + span * k
    if not 2.2 < a < 5.6 or drum[0] + 0.01 < a < drum[1] + 0.03:
        continue
    top = 36.4 if k % 2 == 0 else 39.0
    city.box(st(a, 124.4, (14 + top) / 2), (6.0, 6.0, top - 14), a, "lanstad")
    for z in (18.0, 22.2, 26.4, 30.6, 34.8):
        city.beam(st(a - 0.0245, 127.45, z), st(a + 0.0245, 127.45, z), 0.10, "lanstadb")
    for z in (24.4, 28.6, 33.0):                      # 둥근 창
        ux, uy = -math.sin(a), math.cos(a)
        f = lambda o, s, v: (st(a, 127.46 + o, 0)[0] + ux * s, st(a, 127.46 + o, 0)[1] + uy * s, z + v)
        for e in range(12):
            t0, t1 = math.tau * e / 12, math.tau * (e + 1) / 12
            face(city, [f(0.02, 0.85 * math.cos(t0), 0.85 * math.sin(t0)), f(0.02, 0.85 * math.cos(t1), 0.85 * math.sin(t1)), f(0.02, 0.01, 0), f(0.02, 0, 0)], "landark", (math.cos(a), math.sin(a), 0))
            city.beam(f(0.08, 0.95 * math.cos(t0), 0.95 * math.sin(t0)), f(0.08, 0.95 * math.cos(t1), 0.95 * math.sin(t1)), 0.22, "lanstadb")
    b0, b1 = a - way * 0.026, a - way * 0.105         # 탑 옆에 층층이 튀어나온 난간
    b0, b1 = min(b0, b1), max(b0, b1)
    arc(122.3, 20.0, 122.3, top - 2, b0, b1, "landark", "out")
    for z in (20.8, 25.0, 29.2) + ((33.4,) if k % 2 else ()):
        ledge(122.3, 126.6, z, z + 2.1, b0, b1)

# 아치창이 있는 둥근 벽: 푸른 회색 벽과 하늘색 세로 기둥 [사진]
a0, a1 = drum
arc(124, 31.6, 124, 46.0, a0, a1, "landrum", "out", 0.02)
arc(117, 46.0, 124, 46.0, a0, a1, "lanstad", "up")
ledge(118, 125.4, 29.4, 31.8, a0, a1, "lanledge")
for a in drum:
    both(city, [st(a, 116, 31.6), st(a, 124, 31.6), st(a, 124, 46.0), st(a, 116, 46.0)], "landrum")
for u in (187, 222, 266, 316, 384, 466):
    a = seen(u, 124.1)
    city.box(st(a, 124.3, 38.7), (0.5, 0.75, 14.0), a, "lanpier")
for u, w, c in ((204, 1.5, "landrum"), (242, 2.0, "langlass"), (291, 2.4, "langlass"), (352, 2.7, "langlass"), (425, 3.0, "landrum")):
    a = seen(u, 124.1)
    pane(a, 124.12, w, 32.4, 41.0, c, 2 if c == "langlass" else 0, 6 if c == "langlass" else 0, "lanpier", True)

# 막 지붕: 위가 잘린 천막. 이웃한 천막과 골에서 만나고 바깥 끝은 물결처럼 들린다
CAP, TOPZ, RING = 2.95, 66.9, (136.0, 51.5)
for i in range(NB):
    a, w = math.tau * (i + 0.65) / NB, math.tau / NB
    rim = []
    for k in range(10):                               # 바깥 끝
        u = -1 + 2 * k / 10
        rim.append((a + w / 2 * u, 133 + 3 * abs(u) ** 1.5, 55.6 - 4.1 * u * u))
    for k in range(7):                                # 이웃과 만나는 골
        e = k / 7
        rim.append((a + w / 2, 136 - 48 * e, 51.5 + 4.7 * math.sin(math.pi * min(1.0, e * 1.35) / 2) - 2.0 * max(0.0, e - 0.6)))
    for k in range(6):                                # 안쪽 끝
        u = 1 - 2 * k / 6
        rim.append((a + w / 2 * u, 85 + 3 * abs(u), 57.5 - 2.1 * u * u))
    for k in range(7):
        e = 1 - k / 7
        rim.append((a - w / 2, 136 - 48 * e, 51.5 + 4.7 * math.sin(math.pi * min(1.0, e * 1.35) / 2) - 2.0 * max(0.0, e - 0.6)))
    hub = st(a, 120, 0)

    def spot(p, e):
        x, y, z = st(*p)
        d = math.hypot(x - hub[0], y - hub[1])
        cx, cy = hub[0] + (x - hub[0]) / d * CAP, hub[1] + (y - hub[1]) / d * CAP
        return x + (cx - x) * e, y + (cy - y) * e, z + (TOPZ - z) * e ** 2.6

    for p, q in zip(rim, rim[1:] + rim[:1]):
        for k in range(9):
            e0, e1 = (1 - (1 - v / 9) ** 1.25 for v in (k, k + 1))
            quad = [spot(p, e0), spot(q, e0), spot(q, e1), spot(p, e1)]
            face(city, quad, "lanmem", UP)
            face(city, [(x, y, v - 0.08) for x, y, v in quad], "lanmemb", DOWN)
        if abs(p[1] - 136) > 40 or p[1] > 132.9:      # 끝을 잡는 줄
            x, y, z = spot(p, 0)
            city.beam((x, y, z - 0.1), (spot(q, 0)[0], spot(q, 0)[1], spot(q, 0)[2] - 0.1), 0.22, "lanmast")
    for k in range(12):                               # 꼭대기 테
        t0, t1 = math.tau * k / 12, math.tau * (k + 1) / 12
        c = [(hub[0] + r * math.cos(t), hub[1] + r * math.sin(t), z) for r, z, t in ((CAP, TOPZ, t0), (CAP, TOPZ, t1), (CAP, TOPZ + 0.4, t1), (CAP, TOPZ + 0.4, t0))]
        both(city, c, "lanmast")
        face(city, [c[3], c[2], (hub[0], hub[1], TOPZ + 0.7), (hub[0] + 0.01, hub[1], TOPZ + 0.7)], "lanmemb", UP)
        if k % 3 == 0:
            city.beam((hub[0] + CAP * math.cos(t0), hub[1] + CAP * math.sin(t0), TOPZ + 0.4), (hub[0], hub[1], 73.4), 0.12, "lanmast")
    for z0, z1, t in ((49, 66, 1.5), (66, 72.6, 1.0), (72.6, 74.2, 0.7), (74.2, 76.0, 0.25)):   # 기둥
        city.beam(st(a, 120, z0), st(a, 120, z1), t, "lanmast")
    city.box((hub[0], hub[1], 72.4), (1.7, 1.7, 0.5), a, "lanmast")
    for e in (-0.5, 0.5):
        city.beam(st(a, 120, 72.6), st(a + w * e, RING[0], RING[1] + 0.4), 0.10, "lanmastb")
    city.beam(st(a, 120, 72.6), st(a, 87, 57.6), 0.10, "lanmastb")
    city.beam(st(a, 120, 72.6), st(a + w * 0.93, 120, 66.0), 0.08, "lanmastb")
    for k in range(4):                                # 테두리 관
        b0, b1 = a - w / 2 + w * k / 4, a - w / 2 + w * (k + 1) / 4
        city.beam(st(b0, *RING), st(b1, *RING), 0.85, "lanmast")
    city.beam(st(a + w / 2, 124, 48.6), st(a + w / 2, *RING), 0.9, "lanmast")
    city.beam(st(a + w / 2, 119, 48.6), st(a + w / 2, 126, 53.4), 0.5, "lanmast")
    for e in (-0.25, 0.25):                           # 지붕 밑의 아치 살
        city.beam(st(a + w * e, 134, 54.6), st(a + w * e, 112, 57.2), 0.28, "lanstadb")

# 구장과 문학경기장 사이의 높은 지대 [사진: 차와 나무가 구장보다 10m 남짓 위에 있다]
RISE = 11.0
for i in range(36):
    b0, b1 = math.radians(8 + 78 * i / 36), math.radians(8 + 78 * (i + 1) / 36)
    p = lambda b, r, z: (45 + r * math.cos(b), r * math.sin(b), z)
    face(city, [p(b0, 112, 0), p(b1, 112, 0), p(b1, 116, RISE), p(b0, 116, RISE)], "lanwood2", (-math.cos(b0), -math.sin(b0), 0.5))
    for r0, r1 in ((116, 150), (150, 190)):
        face(city, [p(b0, r0, RISE), p(b0, r1, RISE), p(b1, r1, RISE), p(b1, r0, RISE)], "lanpave", UP)


# 문학산 자락 [지도: 정상은 타석에서 오른쪽 71도, 1.6km, 217m]. 앞쪽 능선은 [사진]의 각에 맞춘다
def hill(x, y):
    g = lambda cx, cy, w, l, h: h * math.exp(-((x - cx) / w) ** 2 - ((y - cy) / l) ** 2)
    z = max(g(1120, 300, 300, 230, 92), g(1080, 480, 280, 170, 146), g(1040, 640, 300, 260, 140), g(900, 980, 330, 300, 165), g(620, 1500, 360, 380, 217), g(1500, -60, 320, 340, 70)) - 5.0
    return z + 5.0 * math.sin(x / 47) * math.sin(y / 61) * min(1.0, max(0.0, z / 40))


GS = 50
for i in range(26):
    for j in range(44):
        x, y = 520 + GS * i, -420 + GS * j
        c = [(u, v, hill(u, v)) for u, v in ((x, y), (x + GS, y), (x + GS, y + GS), (x, y + GS))]
        if max(p[2] for p in c) > 0:
            city.quad(*c, "lanhill")
grown = []


def grove(n, x0, x1, y0, y1, gap=20, size=(0.8, 1.45)):
    """나무 n 그루. 구장·경기장·주차장 자리는 비운다"""
    for _ in range(n * 30):
        if n == 0:
            return
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        if math.hypot(x - 45, y) < 113 or math.hypot(x - SX, y - SY) < 142 or math.hypot(x - PX, y - PY) < 74 or (166 < x < 302 and 18 < y < 114) or (-192 < x < -92 and abs(y) < 92) or (158 < x < 173 and abs(y - 38.5) < 8):
            continue
        if all((x - p) ** 2 + (y - q) ** 2 > gap for p, q in grown):
            grown.append((x, y))
            trees.append((x, y, 0.0, rnd.uniform(*size)))
            n -= 1


for i in range(170):                                  # [사진] 그린존 뒤를 빈틈없이 채운 소나무와 활엽수, 그 위로 솟은 메타세쿼이아
    b, q = math.radians(-82 + 0.43 * i), rnd.uniform(112, 135)
    trees.append((45 + q * math.cos(b), q * math.sin(b), 0.0, rnd.uniform(1.05, 1.5) if -70 < math.degrees(b) < -32 else rnd.uniform(1.5, 2.2), rnd.choice((2, 2, 0))))
for d, k in ((-80, 2.5), (-77.5, 2.8), (-75, 2.2), (-72, 2.7), (-70, 2.3), (-62, 2.1), (-60.5, 2.45), (-57.5, 2.0), (-50, 2.1), (-48, 2.5), (-46.2, 2.2), (-38, 2.3), (-30, 2.75), (-28.2, 2.4), (-26, 2.9), (-24, 2.6), (-19, 2.9), (-17.2, 2.5), (-14, 2.7)):
    b, q = math.radians(d + rnd.uniform(-0.4, 0.4)), rnd.uniform(114, 124)
    trees.append((45 + q * math.cos(b), q * math.sin(b), 0.0, k, 1))
for i in range(78):                                   # [사진] 바비큐존 뒤 높은 지대의 나무: 줄기가 보이는 소나무 사이에 밝은 활엽수
    b, q = math.radians(12 + 0.89 * i + rnd.uniform(-0.6, 0.6)), rnd.uniform(119, 146)
    x, y = 45 + q * math.cos(b), q * math.sin(b)
    if math.hypot(x - SX, y - SY) > 134:
        trees.append((x, y, RISE, rnd.uniform(0.6, 1.05), rnd.choice((0, 2, 2))))
grove(150, 150, 206, -230, 120)                       # [사진] 외야 바로 뒤의 소나무
for x, y in ((158, -64), (160, -75), (157, -86), (162, -54), (166, -70), (159, -110), (164, -122), (170, -95), (158, -138), (172, -62)):   # [사진] 그린존 뒤의 키 큰 나무
    trees.append((x, y, 0.0, rnd.uniform(1.15, 1.6)))
grove(120, 205, 330, -125, 20)
grove(110, 302, 395, -100, 260, 26)
grove(120, -130, 130, -260, -120, 30)
grove(90, -160, 30, 110, 330, 30)
grove(60, 60, 130, 95, 125, 20)
for _ in range(15000):                                # 산의 숲: 수관이 잘고 빽빽하다 [사진]. 구장에서 보이지 않는 뒤쪽 비탈은 비운다
    x, y = rnd.uniform(620, 1250), rnd.uniform(20, 1300)
    z = hill(x, y)
    if z > 12 and hill(x * 1.02, y * 1.02) > z - 3.0:
        k = rnd.choice((rnd.uniform(0.75, 1.2), rnd.uniform(1.1, 1.9)))   # 큰 나무와 작은 나무가 섞여 들쭉날쭉
        trees.append((x, y, z - 2.9 * k, k, rnd.choice((0, 0, 2))))

# --- 저장 ---
bpy.ops.wm.read_factory_settings(use_empty=True)
kit.FONT = None
shade_by = []                                         # 의자는 따로 놓이는 모형이라, 그 밑의 그늘만 여기서 굽는다
for p, q, n, t in runs:
    for k in range(n):
        e = k / max(1, n - 1)
        x, y, z = (p[i] + (q[i] - p[i]) * e for i in range(3))
        u = math.atan2(q[1] - p[1], q[0] - p[0]) if n > 1 else 0.0
        cu, su = math.cos(u) * 0.22, math.sin(u) * 0.22
        shade_by.append([(x - cu + su, y - su - cu, z + 0.42), (x + cu + su, y + su - cu, z + 0.42), (x + cu - su, y + su + cu, z + 0.42), (x - cu - su, y - su + cu, z + 0.42)])
city.smooth = ("lanmem", "lanmemb")
shell.smooth = (*ROUND.values(), "lanplate", *TENTS, "lanparasol", "lanstraw", "lanlog", "lanmata", "lanmatb", "lanmatc", "lanmatd")
shell.shade_by, shell.shade_depth, shell.rays = shade_by, 0.88, 11


def is_pine(x, y, z, k, kind=None):
    """[사진] 외야 바로 뒤는 키 큰 침엽수와 소나무, 나머지는 활엽수"""
    if kind is not None:
        return kind
    return k > 0.5 and (145 < x < 215 and y < 30 and random.Random(round(x * 7 + y * 13)).random() < 0.7 or k < 1.5 and random.Random(round(x * 5 + y * 11)).random() < 0.25)


print("면", len(shell.f), len(field.f), len(city.f), "의자", sum(seat_count.values()), "나무", len(trees), flush=True)
if PREVIEW:
    shell.shade = lambda me, **_: None
trees = [t for t in trees if math.hypot(t[0] - 130, t[1] + 67) > 9]     # 그린존 간판을 가리지 않게
if not PREVIEW or not os.path.isfile(os.path.join(PREVIEW, "T_CardBloom_N.png")):
    trees_kit.cards(PREVIEW or OUT)
for t in range(-120, 121, 8):
    if min(abs(abs(t)-d) for d in (0, TURN+36, TURN+60)) > 6:
        f, a = local(Infield, 60.1, t)
        lights.gates.append((f(.16, 0, 3.3), a, False))
    if t % 16 == 8:
        lights.plaza.append(Infield.at(78, t, .055))
night_mesh = lights.build(city, shell, trees)
objects = [m.build() for m in (shell, field, city, night_mesh)] + trees_kit.all_trees(PREVIEW)
if not PREVIEW:
    os.makedirs(OUT, exist_ok=True)
    for ob in objects:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
    with open(os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuLandersSeats.inl"), "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/landers.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 LandersFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 밝은 녹색, 1 회색, 2 노랑, 3 짙은 녹색, 4 짙은 청회색)\n")
        out.write("constexpr int16 LandersRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\nconstexpr int16 LandersTrees[][5] = { // x, y, 바닥 높이 (0.1m), 크기 (%), 0 활엽수, 1 메타세쿼이아, 2 소나무, 3 떨기나무, 4 철쭉\n")
        for x, y, z, k, *kind in trees:
            out.write(f"\t{{{round(x)}, {round(y)}, {round(z * 10)}, {round(k * 100)}, {int(is_pine(x, y, z, k, *kind))}}},\n")
        out.write("};\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs))

if PREVIEW:
    import mathutils
    kit.COL.update(grass="4C6D30", soil="6A4030", s0="2FA57C", s1="8E9498", s2="E3B23C", s3="1D5A45", s4="49545E", tree="3C6330")
    g, chairs = Mesh("ground"), Mesh("chairs")
    g.quad((-40, -90, 0), (135, -90, 0), (135, 90, 0), (-40, 90, 0), "grass")
    for c, r, z in (((18.44, 0), 29, 0.004), ((0, 0), 4, 0.02), ((18.44, 0), 2.74, 0.03)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if r < 5 or p[0] > abs(p[1]) - 3:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.9, 0, 0.01), (19.4, -17.5, 0.01), (36.9, 0, 0.01), (19.4, 17.5, 0.01), "grass")
    for s in (1, -1):
        g.beam((3, 3 * s, 0.0), (67, 67 * s, 0.0), 0.12, "lanline")
        g.beam((67.2, 67.2 * s, 0), (67.2, 67.2 * s, 28), 0.5, "lanyellow")
    for p, q, n, t in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for k in range(n):
            e = k / max(1, n - 1)
            chairs.box((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e, p[2] + 0.45), (0.42, 0.22, 0.7), yaw, f"s{t}")
    for x, y, z, k, *kind in trees:
        if kind and kind[0] in (3, 4):
            chairs.box((x, y, z + .6*k), (1.45*k, 1.45*k, 1.2*k), x, "lanbush")
        else:
            chairs.box((x, y, z + 4.5 * k), (4 * k, 4 * k, 9 * k), x, "tree")
    chairs.box((B + 0.1, 0, BZ + BH / 2), (0.1, BW, BH), 0, "lanledge")
    g.build()
    chairs.build()
    for m in bpy.data.materials:
        if m.name.startswith(("net_", "lanclear_")):
            m.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.10
    sc = bpy.context.scene
    sc.render.engine, sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", "CPU", 12, False
    sc.render.resolution_x, sc.render.resolution_y = 1280, 853
    if os.environ.get("KBU_PREVIEW", "").startswith("preview_"):
        sc.render.resolution_x, sc.render.resolution_y = 1500, 790
        sc.cycles.samples, sc.cycles.max_bounces = 3, 1
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    if os.environ.get("KBU_PREVIEW", "").startswith("preview_"):
        # 빠른 재질 검사에서는 일정한 환경광과 직사광으로 글자와 음영을 구분한다.
        visibility = getattr(sc.world, "cycles_visibility", None)
        if visibility:
            visibility.diffuse = visibility.glossy = False
        else:
            sc.world.node_tree.nodes["Background"].inputs["Strength"].default_value = .18
        for mat in bpy.data.materials:
            if not mat.node_tree:
                continue
            bsdf = mat.node_tree.nodes.get("Principled BSDF")
            if not bsdf:
                continue
            color = bsdf.inputs["Base Color"]
            emission = bsdf.inputs["Emission Color"]
            if color.is_linked:
                mat.node_tree.links.new(color.links[0].from_socket, emission)
            else:
                emission.default_value = color.default_value
            bsdf.inputs["Emission Strength"].default_value = .8 if mat.name.startswith("parkglow_") else .35
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.70, 0.9, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 2.5, (0.7, -0.4, 0.2)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.collection.objects.link(sun)
    bpy.context.collection.objects.link(cam)
    sc.camera, cam.data.clip_end = cam, 8000
    objects[3].hide_render = True
    for i, ob in enumerate(objects[4:]):              # 나무는 구장 밖에 나란히
        ob.location = (-300 + 9 * i, 0, 0)
    only = os.environ.get("KBU_PREVIEW", "").split()
    P = (-47.9, -6.6, 22.6)                           # 기준 사진을 찍은 자리
    for name, eye, to, lens in (("preview_board", (35,0,10), (140,0,23), 34),
                                ("preview_home", (22,0,5), (-15,0,2.5), 32),
                                ("preview_left", (42,-15,10), (100,-57,7), 32),
                                ("preview_right", (45,12,9), (111,58,9), 31),
                                ("preview_first", (35,-21,14), (7,43,9), 23),
                                ("preview_third", (30,18,15), (4,-42,14), 23),
                                ("preview_ground", (-19,0,19), (1,0,0), 21),
                                ("preview_site", (82,25,830), (93,25,0), 27),
                                ("preview_dug", (18,1,4), (0,24,1.7), 37),
                                ("preview_wins", (38,-8,14), (7,53,13), 33),
                                ("preview_center", (72,0,6), (139,0,10), 32),
                                ("preview_flags", (89,32,12), (138,61,18), 60),
                                ("photo", P, (P[0] + 100, P[1] + 4.7, P[2] - 6.0), 23.93), ("top", (50, 0.1, 330), (51, 0, 0), 32), ("upper", (-62, 2, 28), (60, 0, 8), 16), ("rf", (118, 60, 12), (0, -20, 10), 18), ("outside", (40, 190, 9), (-10, 60, 20), 24),
                                ("lf", (30, 10, 5), (70, -75, 5), 22), ("rfield", (30, -10, 5), (110, 60, 6), 22), ("board", (20, 0, 6), (140, 0, 20), 28), ("green", (100, -56, 16), (133, -76, 10), 30), ("greenz", (116, -60, 14.2), (131, -70, 11.2), 34), ("mark", (-21, 0, 10), (-8, 0, 0), 34), ("plate", (B - 9, 13.5, 13.6), (B, 18.0, 15.3), 60), ("dug", (10, -5, 6), (20, 45, 3), 18), ("home", (30, 0, 6), (-20, 0, 10), 16), ("dirt", (30, -8, 5.5), (24, 12, 0), 22), ("fl1", (4, -3, 9), (26, 22, 0), 20), ("fl3", (4, 3, 9), (40, -42, 0), 24), ("dugin", (19, 25, 2.2), (27.5, 33, 1.2), 30), ("munhak", (-47.9, -6.6, 22.6), (160, 95, 30), 62), ("tree", (-291, 24, 6), (-291, 0, 5), 34), ("air", (-170, 90, 170), (60, 0, 0), 26)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)

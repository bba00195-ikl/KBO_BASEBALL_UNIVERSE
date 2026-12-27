"""수원 KT 위즈파크(2026년) 모형 생성. 근거와 추정값 구분은 docs/28_SUWON_WIZ_PARK.md. 도구와 만드는 방법은 landers.py 를 이어받았다.

  blender -b --factory-startup --python tools/stadium/suwon.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [공표] 구단·보도 자료, [배치도] 구단 좌석배치도, [사진] 홈 뒤 전경과 2025-03 외야 쪽 항공 사진, [느낌] ChatGPT 목표 그림, [어림] 공개 자료 없음
"""
import json
import math
import os
import random
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ads
from functools import lru_cache
art = ads.Ads("Suwon")
with open(os.path.join(HERE, "suwon_map.json"), encoding="utf8") as src:
    site = json.load(src)
import kit  # noqa: E402
import night
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# 같은 이름의 재질은 구장끼리 함께 쓴다. 이 구장에만 있는 색은 이름에 sw 를 붙인다
kit.COL.update(swkta="E60012", swktb="FFFFFF", dark="1B1E22", swdark="23272B", swblack="15181C", steel="C4C8CA", black="0C0E11", net="20242A", clear="C8D8DC", rail="22282E", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6", window="66737F", dirt="AE7C58",
               swconc="9A968F", swstep="6F716E", swwall="D2D3CF", swbeige="CFC8BA", swpink="D9A3A6", swgreen="B22A35", swrail="3A3F45", swpad="1B2536", swpadb="14161A",
               swroof="F1F0EA", swunder="E9E6DD", swtruss="CFC9BC", swmast="E6E7E4", swred="C21F32", swyellow="E8A92C", sworange="D9692E", swsky="5FB4DC", swnavy="1F2228", swlime="C8102E", swpurple="4A4059", swteal="1E8C8A", swscreen="0E1014", swneon="8FD8FF", swroofb="4A4D52", swbrick="9A6450",
               swframer="C9563B", swframeb="78AECB", swwood="9C6A43", swredfloor="A5443E", swclear="C5D6D8", swglass="5D6B75", swroom="8E7F68", swmark="ECEEEC", swledge="4B4F50",
               swturf="4F7A3A", swturfr="8E4F38", swgrassa="53742F", swgrassb="5D7F36", swtrack="B99A70", swdrag="6B4734", swdry="7A5640", swwet="583B2D", swbronze="3A2F25", swplate="F7F6F2", swnumber="1C1B1A", swrake="83604A", swtrackb="C6A985", swgrime="2B3A2C", swgrimeb="45432F", swlogo="D9A928", swmarka="CE142C", swmarkb="EF3D42", swmarkc="FDBB2F", swmarkd="00483A", swline="E9E7E0", swlawn="5C8A3C", swolive="3D4A2C", swthatch="A68B5A", swbush="35582B",
               swasphalt="55585A", swpave="85868A", swcity="75776F", swwood2="3F5A30", swhill="2B4224", swcurb="B9B8B2", swapt="ADA699", swaptd="959089", swaptb="A2A7AA", swaptc="ABA08E", swdome="8FB0CE", swmem="E6E9EC", swtenta="D8D2C2", swtentb="B4313A", swtentc="2E3A4A", swtentd="8C9296", swtente="C2AE8A", swtentf="31405F", swparasol="EBE6D8", swstraw="B0935F", swlog="8A6A48", swmata="B9B2A2", swmatb="5F86A8", swmatc="B5564A", swmatd="7C9A5B", swhousing="3A3F44", swstad="7F8083", swstadb="626367", swdrum="868C92", swpier="A4BBCB", swglassb="4F7C7A", swmemb="C9CCCB", swmastb="5B6166", swroad="4A4D50")

runs, seat_count, trees = [], {}, []
rnd = random.Random(2026)
LIGHTS = []
pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_suwon")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100


def fence_at(deg, off=0.0):
    for (a, p), (b, q) in zip(FENCE, FENCE[1:]):
        if deg <= b + 1e-9 or b == FENCE[-1][0]:
            r = p + (q - p) * (deg - a) / (b - a) + off
            return r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))


outfield = [fence_at(-45 + 90 * i / 96) for i in range(97)]

# --- 도구 ---
PAINT_DARK = 3      # 의자 색: 빨강, 분홍(바랜 빨강), 테이블석 짙은 빨강, 검정(응원지정석·테이블석), 위층 빨강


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
ROUND = {c: "swrd" + c.removeprefix("sw") for c in ("steel", "swred", "swnavy", "swmast", "swrail", "swtruss", "swyellow")}     # 둥근 관으로 만드는 기둥과 난간의 색
kit.COL.update({v: kit.COL[k] for k, v in ROUND.items()})
TENTS = ("swtenta", "swtentb", "swtentc", "swtentd", "swtente", "swtentf")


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


shell, field, city = Round("SM_Suwon_Shell"), Round("SM_Suwon_Field"), Round("SM_Suwon_City")
CX, TURN = 8.8, 55.0                                  # [지도] 내야 관중석: 홈 뒤 원호(가운데 x 8.8m)와 파울 라인보다 10도 안으로 굽은 곧은 날개
PIVOT_R, STRAIGHT = 24.0, 88.0                        # 날개 끝에서 외야 관중석으로 부채처럼 돈다
FAN = 49.0
END = TURN + STRAIGHT
FULL = END + FAN
OX = 47.3                                             # 외야 관중석 원호의 가운데 (98·120m 를 지나는 원, 반지름 72.7m)
TOP_T = TURN + 70.0                                   # [지도] 4층이 끝나는 자리


# OSM 7031781 바깥 고리와 각 단면의 교점. 홈과 필드 쪽 첫 27m는 고정한다.
@lru_cache(None)
def outer(t):
    x, y, _ = Infield.at(24, t)
    nx, ny = math.cos(Infield.out(t)), math.sin(Infield.out(t))
    hits = []
    for (u,v), (w,k) in zip(site["rim"], site["rim"][1:]):
        dx, dy = w-u, k-v
        det = nx*dy - ny*dx
        if abs(det) < 1e-7:
            continue
        h = ((u-x)*dy - (v-y)*dx)/det
        f = ((u-x)*ny - (v-y)*nx)/det
        if h > 0 and 0 <= f <= 1:
            hits.append(h+24)
    return min(hits)


def radius(r, t):
    # 상층이 끝난 뒤에는 하층 뒤 통로가 외곽선까지 이어진다.
    edge = 73.68 - 16.58*min(1, max(0, (abs(t)-TOP_T-1)/16))
    return 27 + (r-27)*(outer(t)-27)/(edge-27)


def strip_ad(key, curve, r, start, end, bottom, top):
    angles = curve.cuts(*sorted((start, end)))
    if curve is Infield:
        angles.reverse()
    return art.wall(shell, key, [curve.at(r, u)[:2] for u in angles], bottom, top)


class Infield:
    """t: 0 홈 뒤, 55까지 도(원호), 그 다음 88까지 m(곧은 날개), 그 다음 도(폴 바깥의 부채). 음수는 3루 쪽"""
    @staticmethod
    def at(R, t, z=0.0):
        a, s = abs(t), 1 if t >= 0 else -1
        if R > 27:
            R = radius(R, t)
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
    """t: 원호 가운데에서 본 각 (0 중견수, + 우익). 폴은 72.4도"""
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


def rail(m, c, r, z, t0, t1, h=1.0, color="swrail", every=2.4, bars=2, thick=0.055):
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


def stand(key, c, r0, depth, rows, z0, rise, t0, t1, aisles, paint, hole=lambda k, t: False, seat=0.66, table=lambda k, t: False, deep=0.0, rails=True, color="swconc", desk=lambda k: "swpad"):
    """계단식 관중석. 통로(aisles), 출입구 자리(hole), 탁자 줄(table)"""
    for k in range(rows):
        r, z = r0 + depth * k, z0 + rise * k
        sheet(shell, c, r, z, r + depth, z, t0, t1, color, "up")
        sheet(shell, c, r, z - (rise if k else deep), r, z, t0, t1, "swturf" if color=="swturf" else "swstep", "in")
        rr = r + depth * seat
        t, chunk, kind = t0 + 0.4 / c.speed(rr, t0), [], 0
        while True:
            sp = c.speed(rr, t)
            ok = t < t1 - 0.4 / sp and not hole(k, t) and all(abs(t - a) * sp > 0.85 for a in aisles)
            p = paint(k, t) if ok else None
            ok = ok and p is not None
            if chunk and (not ok or len(chunk) == 8 or p != kind):
                runs.append((chunk[0], chunk[-1], len(chunk), kind))
                seat_count[key] = seat_count.get(key, 0) + len(chunk)
                if table(k, t) and len(chunk) > 1:                     # 테이블석: 앞쪽의 긴 탁자
                    u, v = chunk[0], chunk[-1]
                    o, mid, n = math.atan2(v[1] - u[1], v[0] - u[0]) + math.pi / 2, [(u[j] + v[j]) / 2 for j in range(3)], math.dist(u, v) + 0.4
                    if math.cos(o - c.out(t)) < 0:
                        o += math.pi
                    shell.box((mid[0] - math.cos(o) * 0.50, mid[1] - math.sin(o) * 0.50, z + 0.70), (0.34, n, 0.05), o, desk(k))
                    shell.box((mid[0] - math.cos(o) * 0.58, mid[1] - math.sin(o) * 0.58, z + 0.36), (0.04, n * 0.92, 0.66), o, "swledge")
                    if c is Outfield or (home_table(t) and k < 9):
                        key_ad = ("right" if c is Outfield else "back") + ("%02d" % ((7 if c is Outfield else 5) + (k//2 + int(abs(t)))%2))
                        art.panel(shell, key_ad, (mid[0] - math.cos(o)*0.62, mid[1] - math.sin(o)*0.62, z+0.36), o+math.pi, 0.55, n*0.9)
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
                shell.box(f(depth * 0.76, 0, rise / 4), (depth * 0.48, 1.1, rise / 2), o, "swconc")
            shell.box(f(0.04, 0, 0.004), (0.05, 1.1, 0.008), o, "stripe")
            line.append(f(depth * 0.3, 0))
        if rails:
            for i in range(1, len(line) - 2, 3):
                p, q = line[i], line[min(i + 2, len(line) - 1)]
                if p and q:
                    lift = lambda v: (v[0], v[1], v[2] + 0.95)
                    shell.beam(p, lift(p), 0.05, "swrail")
                    shell.beam(q, lift(q), 0.05, "swrail")
                    shell.beam(lift(p), lift(q), 0.05, "swrail")


def portal(c, r, t, z, depth, rise, n, sign, wing=1.3):
    """관중석에 파인 출입구: 옆벽, 기울어진 덮개 간판, 어두운 문"""
    f, a = local(c, r, t, z)
    d, top = depth * n, rise * n + 1.0
    for s in (-1, 1):
        shell.box(f(d / 2, wing * s, top / 2 - 0.2), (d, 0.25, top + 0.4), a, "swred")
        shell.beam(f(0.1, (wing + 0.3) * s, 1.0), f(d, (wing + 0.3) * s, top + 0.6), 0.055, "swrail")
    shell.box(f(d * 0.72, 0, top / 2), (0.2, 2 * wing, top), a, "swblack")
    face(shell, [f(0.3, -wing, top - 0.05), f(d * 0.72, -wing, top - 0.05), f(d * 0.72, wing, top - 0.05), f(0.3, wing, top - 0.05)], "swblack", DOWN)   # 터널 천장
    face(shell, [f(0.3, -wing, 0.02), f(0.3, wing, 0.02), f(d * 0.72, wing, -0.6), f(d * 0.72, -wing, -0.6)], "swdark", UP)   # 안으로 내려가는 바닥
    shell.box(f(d * 0.70, 0, top - 0.55), (0.06, 0.9, 0.28), a, "exit")
    both(shell, [f(0.5, -wing - 0.15, top - 0.15), f(0.5, wing + 0.15, top - 0.15), f(d + 0.2, wing + 0.15, top + 0.95), f(d + 0.2, -wing - 0.15, top + 0.95)], sign)


def board(m, body, c, r, t, z, w, h, color, ink="swmark", size=None):
    """굽은 벽에 붙은 간판 하나"""
    f, a = local(c, r, t, z)
    m.box(f(0, 0, 0), (0.10, w, h), a, color)
    if body:
        m.text(body, f(-0.06, 0, 0), a + math.pi, size or h * 0.62, ink)


def lying(body, c, r, t, size, color, height):
    """기울어진 지붕에 누운 글자. height(홈 쪽 가장자리에서의 거리 r) 로 높이를 맞춘다"""
    f, a = local(c, r, t)
    n = len(shell.v)
    shell.flat(body, f(0, 0), a + math.pi / 2, size, color)
    p = f(0, 0)
    for i in range(n, len(shell.v)):
        x, y, _ = shell.v[i]
        shell.v[i] = (x, y, height(r + (x - p[0]) * math.cos(a) + (y - p[1]) * math.sin(a)))


# --- 내야 하단 (1·2층이 이어진 관중석) ---
R1, D1, N1, Z1, H1 = 30.0, 0.85, 26, 1.9, 0.35        # [사진·지도] 앞줄에서 스카이박스 밑까지. 줄 수는 어림
half = [5.0 + 10.0 * i for i in range(5)] + [TURN + 4.5 + 9.4 * i for i in range(9)] + [END + 4 + 12 * i for i in range(4)]
AISLE1 = sorted([*half, *(-t for t in half)])          # [배치도] 홈 뒤 6블록, 날개 블록 폭에 맞춤
doors1 = [(a + b) / 2 for a, b in zip(half[1:13:2], half[2:14:2])]
doors1 = sorted([*doors1, *(-t for t in doors1)])
hole1 = lambda k, t: k in (12, 13) or (14 <= k < 18 and any(abs(t - d) * Infield.speed(40, t) < 1.75 for d in doors1))   # [사진] 1층과 2층 사이의 가로 통로와, 거기서 바깥 복도로 나가는 출입구
home_table = lambda t: abs(t) < 45





def paint1(k, t):
    return PAINT_DARK


stand("내야 1·2층", Infield, R1, D1, N1, Z1, H1, -FULL, FULL, AISLE1, paint1, lambda k, t: hole1(k, t) or (home_table(t) and k % 2 == 0), table=lambda k, t: home_table(t) and k % 2 == 1, desk=lambda k: "swdark" if k < 12 else "swnavy")
for d in doors1:                                      # 가로 통로 뒤의 출입구: 어두운 터널 입구와 위의 붉은 덮개
    portal(Infield, R1 + D1 * 14, d, Z1 + H1 * 14, D1, H1, 4, "swred")
sheet(shell, Infield, R1 + D1 * 12, Z1 + H1 * 12 + 0.012, R1 + D1 * 13, Z1 + H1 * 12 + 0.012, -FULL, FULL, "swledge", "up")
rail(shell, Infield, R1 + D1 * 12 - 0.06, Z1 + H1 * 11, -FULL, FULL, 1.2)
rail(shell, Infield, R1 + D1 * 14 - 0.10, Z1 + H1 * 13, -FULL, FULL, 1.25)
NEAR = TURN + 62
sheet(shell, Infield, R1 - 0.35, 0.0, R1 - 0.35, Z1 + 0.75, -NEAR, NEAR, "swpad", "in")
sheet(shell, Infield, R1 - 0.35, Z1 + 0.75, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "swwall", "up")
sheet(shell, Infield, R1 - 0.05, Z1, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "swconc", "out")
rail(shell, Infield, R1 - 0.2, Z1 + 0.75, -NEAR, NEAR, 0.45, bars=1)
ztop1 = Z1 + H1 * (N1 - 1)
RB = R1 + D1 * N1                                     # 52.1
for s in (1, -1):                                     # 하단 관중석 뒤 통로와 뒷벽 (4층이 없는 바깥쪽)
    lo, hi = sorted((s * TOP_T, s * FULL))
    sheet(shell, Infield, RB, ztop1, RB + 5.0, ztop1, lo, hi, "swconc", "up")
    rail(shell, Infield, RB + 4.9, ztop1, lo, hi, 1.2)
    sheet(shell, Infield, RB + 5.0, 0, RB + 5.0, ztop1, lo, hi, "swbeige", "out")
    for k in range(6):                                # 통로의 매점
        t = s * (TOP_T + 4 + 6.2 * k)
        f, a = local(Infield, RB + 3.4, t, ztop1)
        shell.box(f(0, 0, 1.5), (2.4, 4.2, 3.0), a, "swwall")
        shell.box(f(-1.35, 0, 2.45), (0.3, 4.3, 0.75), a, ("swwall", "swblack", "swwall")[k % 3])
        shell.box(f(-1.22, 0, 1.5), (0.06, 3.4, 1.1), a, "swblack")

for s in (1, -1):                                     # 폴 바깥쪽 앞줄 (내야필드석)
    lo, hi = sorted((s * (TURN + 63.5), s * FULL))
    stand("내야필드석 앞줄", Infield, 26.9, 0.80, 4, 0.55, 0.34, lo, hi, AISLE1, paint1, deep=0.6, rails=False)
    sheet(shell, Infield, 26.6, 0.0, 26.6, 1.5, lo, hi, "swpad", "in")
    sheet(shell, Infield, 26.6, 1.5, 26.9, 1.5, lo, hi, "swpadb", "up")
    rail(shell, Infield, 26.75, 1.5, lo, hi, 0.5, bars=1)
    g = s * NEAR
    both(shell, [Infield.at(24.0, g, 0), Infield.at(29.7, g, 0), Infield.at(29.7, g, 2.4), Infield.at(24.0, g, 1.3)], "swpad")

# --- 홈 뒤 테이블석 [배치도 V1~V6] ---
stand("라이브존", Infield, 24.5, 1.0, 5, 0.55, 0.24, -47, 47, [-31.3, -15.7, 0, 15.7, 31.3], paint1, table=lambda k, t: k % 2 == 1, deep=0.6, rails=False, color="swstep")
sheet(shell, Infield, 24.0, 0, 24.0, 1.8, -50, 50, "swpad", "in")
sheet(shell, Infield, 24.0, 1.8, 24.45, 1.8, -50, 50, "swpadb", "up")
sheet(shell, Infield, 24.45, 0, 24.45, 1.8, -50, 50, "swpadb", "out")
for i in range(-10, 11):                              # 담장 쿠션 이음매
    p = Infield.at(23.985, i * 5.0)
    shell.beam((*p[:2], 0.03), (*p[:2], 1.78), 0.035, "swpadb")


# --- 더그아웃, 프렌들리존, 응원단상 ---
DUG = (51.0, TURN + 21.0)
BOX = (TURN + 23.0, TURN + 61.0)
roofline = lambda r: 2.35 + (r - 23.9) * 0.7 / 6.0
for s in (1, -1):
    lo, hi = sorted((s * DUG[0], s * DUG[1]))
    sheet(shell, Infield, 24.1, 0.05, 29.6, 0.05, lo, hi, "swstep", "up")
    sheet(shell, Infield, 29.3, 0, 29.3, 2.5, lo, hi, "swpadb", "in")
    for o, h in ((28.5, 0.45), (27.0, 0.32)):
        slab(shell, Infield, o - 0.22, o + 0.22, h - 0.05, h, lo + 1.2, hi - 1.2, "bench")
        slab(shell, Infield, o + 0.20, o + 0.26, h + 0.1, h + 0.5, lo + 1.2, hi - 1.2, "bench")
    for k in range(9):                                # 더그아웃 안: 방망이꽂이, 헬멧 선반, 물통, 가방, 천장 등
        t = lo + 2.5 + (hi - lo - 5.0) * k / 8
        f, a = local(Infield, 29.1, t, 0.05)
        if k % 3 == 0:
            shell.box(f(0, 0, 1.5), (0.35, 2.2, 0.9), a, "swwall")
            for o in range(-4, 5):
                shell.box(f(-0.2, o * 0.24, 1.28 + 0.42 * (o % 2)), (0.12, 0.19, 0.17), a, "swred" if s > 0 else "swblack")
        elif k % 3 == 1:
            shell.box(f(-0.6, 0, 0.85), (0.5, 0.55, 0.8), a, "sworange")
            shell.box(f(-0.6, 0.7, 0.75), (0.5, 0.5, 0.6), a, "swmark")
        else:
            shell.box(f(-0.5, 0, 0.72), (0.4, 0.9, 0.4), a, "swred" if s > 0 else "swblack")
            for o in range(5):
                shell.beam(f(-0.15, -0.9 + o * 0.14, 0.5), f(0.1, -0.9 + o * 0.14, 1.35), 0.05, "swwood")
        shell.box(local(Infield, 26.6, t, 2.36)[0](0, 0), (0.18, 1.4, 0.05), a, "lamp")
    sheet(shell, Infield, 24.35, 0.06, 24.35, 0.95, lo, hi, "swpadb", "in")
    cover = "swroof" if s > 0 else "swstad"
    sheet(shell, Infield, 23.9, roofline(23.9), 29.9, roofline(29.9), lo, hi, cover, "up")
    sheet(shell, Infield, 23.9, 2.15, 29.9, 2.85, lo, hi, "swdark", "down")
    sheet(shell, Infield, 23.9, 2.10, 23.9, 2.40, lo, hi, "swwall", "in")
    for r0, r1 in ((24.2, 24.8), (29.0, 29.6)):
        sheet(shell, Infield, r0, roofline(r0) + 0.03, r1, roofline(r1) + 0.03, lo, hi, "swmark", "up")
    for k in range(13):                               # 앞 기둥과 붉은 난간 [공표: 2021년 붉은 난간]
        t = lo + (hi - lo) * k / 12
        shell.beam(Infield.at(24.15, t, 0), Infield.at(24.15, t, 2.2 if k % 3 == 0 else 1.05), 0.09 if k % 3 == 0 else 0.05, "swred" if k % 3 else "steel")
    ts = Infield.cuts(lo, hi)
    for h in (0.55, 1.05):
        for p, q in zip(ts, ts[1:]):
            shell.beam(Infield.at(24.15, p, h), Infield.at(24.15, q, h), 0.06, "swred")
    for t in (lo, hi):
        both(shell, [Infield.at(24.0, t, 0), Infield.at(29.7, t, 0), Infield.at(29.7, t, 2.9), Infield.at(24.0, t, 2.3)], "swpad")

    lo, hi = sorted((s * BOX[0], s * BOX[1]))         # 파울 쪽 관중석: 파울 지역으로 나온 낮은 좌석
    stand("프렌들리존", Infield, 24.5, 0.95, 4, 0.45, 0.22, lo, hi, [s * (BOX[0] + 9.5 * i) for i in range(5)], paint1, deep=0.5, rails=False, table=lambda k, t: k == 0)
    sheet(shell, Infield, 24.0, 0, 24.0, 1.0, lo, hi, "swpad", "in")
    sheet(shell, Infield, 24.0, 1.0, 24.45, 1.0, lo, hi, "swpadb", "up")
    rail(shell, Infield, 24.2, 1.0, lo, hi, 0.5, every=1.9, bars=1)
    sheet(shell, Infield, 28.3, 1.30, 29.65, 1.30, lo, hi, "swredfloor", "up")      # [사진] 뒤쪽의 붉은 통로
    st = s * (TURN + 28.0 if s > 0 else TURN + 44.0)  # 응원단상: 홈 1루 107~110구역 앞, 원정 3루 121~122구역 앞 [공표·배치도 어림]
    slab(shell, Infield, 27.0, 29.75, 1.25, 2.7, st - 7, st + 7, "swroof", "swroof")   # 사용자 요청: 하얀 단이 눈에 띄게 (높이 2.7m, 길이 14m)
    board(shell, "HOME" if s > 0 else "VISITORS", Infield, 26.92, st, 2.0, 10.0, 0.9, "swroof", "swred", size=0.7)
    for e in (-6.2, 6.2):
        f, a = local(Infield, 28.6, st + e, 2.7)
        for h in (0.45, 1.3):
            shell.box(f(0, 0, h), (0.8, 0.8, 0.82), a, "swblack")
    f, a = local(Infield, 28.9, st, 2.7)
    for w in (-1.2, 0, 1.2):
        shell.box(f(0, w, 0.35), (0.6, 0.6, 0.7), a, "swredfloor" if w else "swdark")

    net = [s * (DUG[1] + 3.0 * i) for i in range(int((END - 6 - DUG[1]) / 3) + 1)]      # 그물: 검은 기둥과 녹색 낮은 기둥 [사진]
    front = lambda t: 24.15 if abs(t) < BOX[1] + 1 else 26.5
    for i, t in enumerate(net):
        shell.beam(Infield.at(front(t), t, 0), Infield.at(front(t), t, 3.4), 0.07, "swgreen")
        if i % 4 == 1:
            shell.beam(Infield.at(front(t) + 0.1, t, 0), Infield.at(front(t) + 0.1, t, 11.5), 0.12, "swdark")
    for p, q in zip(net, net[1:]):
        both(shell, [Infield.at(front(p), p, 1.0), Infield.at(front(q), q, 1.0), Infield.at(front(q), q, 11.2), Infield.at(front(p), p, 11.2)], "net")
        shell.beam(Infield.at(front(p), p, 11.2), Infield.at(front(q), q, 11.2), 0.05, "swdark")
        for z in (4.4, 7.8):                          # 그물을 당기는 가로 줄
            shell.beam(Infield.at(front(p), p, z), Infield.at(front(q), q, z), 0.032, "swdark")
ts = [-DUG[1]] + [-50 + 10 * i for i in range(11)] + [DUG[1]]
for p, q in zip(ts, ts[1:]):                          # 홈 뒤 큰 그물: 지붕에서 내려온 줄에 매단다
    both(shell, [Infield.at(24.1, p, 1.15), Infield.at(24.1, q, 1.15), Infield.at(24.1, q, 13.0), Infield.at(24.1, p, 13.0)], "net")
    shell.beam(Infield.at(24.1, p, 13.0), Infield.at(24.1, q, 13.0), 0.012, "swdark")

# --- 스카이박스와 4층 ---
R4, D4, N4, Z4, H4 = 52.0, 0.82, 24, 18.6, 0.50       # [사진·지도] 사진 찍은 자리(홈 뒤 48m, 눈높이 22.6m)가 앞에서 다섯째 줄
half4 = [4.0 + 8.0 * i for i in range(7)] + [TURN + 5.5 + 8.6 * i for i in range(8)]
AISLE4 = sorted([*half4, *(-t for t in half4)])
doors4 = [16.0 * (i + 1) for i in range(3)] + [TURN + 9.8 + 17.2 * i for i in range(4)]
doors4 = sorted([*doors4, *(-t for t in doors4)])
hole4 = lambda k, t: 6 <= k < 10 and any(abs(t - d) * Infield.speed(60, t) < 1.75 for d in doors4)
desk4 = lambda k, t: k < 2 and abs(t) < TURN + 22
stand("4층", Infield, R4, D4, N4, Z4, H4, -TOP_T, TOP_T, AISLE4, lambda k, t: PAINT_DARK, hole4, table=desk4)
for d in doors4:
    portal(Infield, R4 + D4 * 6, d, Z4 + H4 * 6, D4, H4, 4, "swred")
RT, ZT = R4 + D4 * N4, Z4 + H4 * (N4 - 1)             # 71.7, 30.1
sheet(shell, Infield, 50.6, 17.1, 50.6, 18.75, -TOP_T, TOP_T, "swbeige", "in")      # 4층 앞 콘크리트 띠
sheet(shell, Infield, 50.6, 18.75, 51.1, 18.75, -TOP_T, TOP_T, "swbeige", "up")
sheet(shell, Infield, 51.1, Z4, R4, Z4, -TOP_T, TOP_T, "swconc", "up")
sheet(shell, Infield, 50.75, 18.78, 50.75, 19.55, -TOP_T, TOP_T, "swclear", "in")    # [공표] 2015년 강화유리 난간
rail(shell, Infield, 50.75, 18.75, -TOP_T, TOP_T, 0.84, "steel", every=2.0, bars=1, thick=0.03)
sheet(shell, Infield, 50.56, 18.10, 50.56, 18.72, -TOP_T, TOP_T, "swbeige", "in")    # [느낌] 밝은 띠
under = lambda r: 17.1 + (r - 50.6) * 11.5 / (RT + 1.2 - 50.6)
sheet(shell, Infield, 50.6, 17.1, RT + 1.2, 28.6, -TOP_T, TOP_T, "swconc", "down")
for i in range(-60, 61):                              # 시공 이음
    t = TOP_T * i / 60
    shell.beam(Infield.at(50.585, t, 17.12), Infield.at(50.585, t, 18.73), 0.035, "swconc")
sheet(shell, Infield, 50.9, 16.0, 50.9, 17.1, -TOP_T, TOP_T, "swbeige", "in")        # [느낌] 4층 밑의 밝은 콘크리트 띠
sheet(shell, Infield, 50.9, 16.0, 53.5, 16.0, -TOP_T, TOP_T, "swstep", "down")

sheet(shell, Infield, 52.6, 12.8, 52.6, 16.0, -TOP_T, TOP_T, "swglass", "in")          # 스카이박스 유리
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9) + 1):
    shell.beam(Infield.at(52.5, i * 2.9, 12.8), Infield.at(52.5, i * 2.9, 16.0), 0.16 if i % 2 else 0.30, "swwall")
bay = random.Random(3)
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9)):  # 방마다 다른 안쪽: 어두운 방, 불 켜진 방, 커튼
    f, a = local(Infield, 52.44, (i + 0.5) * 2.9, 0)
    k = bay.random()
    shell.box(f(0, 0, 14.55), (0.03, 2.5, 2.5), a, "swdark" if k < 0.45 else "swroom" if k < 0.65 else "swglass")
    shell.box(f(-0.04, 0, 15.1), (0.05, 2.6, 0.07), a, "swwall")
    if k > 0.8:
        shell.box(f(-0.03, 0.9, 14.5), (0.03, 0.7, 2.4), a, "swwall")
sheet(shell, Infield, 50.8, 12.2, 50.8, 13.5, -TOP_T, TOP_T, "swwall", "in")         # 스카이박스 발코니
sheet(shell, Infield, 50.8, 13.5, 51.1, 13.5, -TOP_T, TOP_T, "swwall", "up")
sheet(shell, Infield, 51.1, 12.8, 51.1, 13.5, -TOP_T, TOP_T, "swwall", "out")
sheet(shell, Infield, 51.1, 12.8, 52.6, 12.8, -TOP_T, TOP_T, "swstep", "up")
sheet(shell, Infield, 50.8, 12.2, 57.0, 12.2, -TOP_T, TOP_T, "swstep", "down")
rail(shell, Infield, 50.95, 13.5, -TOP_T, TOP_T, 0.35, every=2.9, bars=1)
sheet(shell, Infield, RB, ztop1, 57.0, ztop1, -TOP_T, TOP_T, "swstep", "up")
sheet(shell, Infield, 56.0, ztop1, 56.0, 12.2, -TOP_T, TOP_T, "swdark", "in")
# 1·3루와 홈 뒤의 고정 시안
for s in (-1,1):
    for i in range(4):
        strip_ad(("dug0"+str(1+i%2+(2 if s<0 else 0))),Infield,24.04,s*(55+i*5.2),s*(60.18+i*5.2),.12,1.02)
    if s<0:
        strip_ad("dug10",Infield,28.5,-75,-56,1.59,2.12)
        if "dug15" in art.tiles:
            art._draw(shell, "dug15", [Infield.at(r,t,roofline(r)+.06) for r,t in ((25,-56),(28.5,-56),(28.5,-75),(25,-75))],False)
    sheet(shell,Infield,23.965,1,23.965,1.29,*sorted((s*78,s*116)),"swpad","in")
    for i in range(5):
        key = ("foul01","foul02","foul01","foul03")[i%4] if s>0 else ("foul04","foul05")[i%2]
        strip_ad(key,Infield,23.92,s*(78+7.6*i),s*(85.58+7.6*i),.08,1.27)
    for i in range(3):
        strip_ad(("foul01","foul02","foul03")[i] if s>0 else ("foul04","foul05")[i%2],Infield,26.48,s*(119+8*i),s*(126.98+8*i),.13,1.37)
    if s>0:
        strip_ad("of21",Infield,26.48,144,191,.14,1.38)
    f,n = local(Infield,23.95,s*51.4,1.18)
    shell.box(f(0,0),(.2,4.6,2.24),n,"swroofb")
    roof_pts = [Infield.at(r,s*t,roofline(r)+.07) for r,t in ((28.6,49),(25,49),(25,38),(28.6,38))]
    if s>0:
        roof_pts = roof_pts[::-1]
    if "dug16" in art.tiles:
        art._draw(shell,"dug16",roof_pts[2:]+roof_pts[:2],False)
    lo,hi=sorted((s*37.5,s*50.85))
    sheet(shell,Infield,24.7,roofline(24.7),29,roofline(29),lo,hi,"swstad","up")
    for edge in (lo,hi):
        for r in (24.8,28.9):
            shell.beam(Infield.at(r,edge,0),Infield.at(r,edge,roofline(r)),.1,"steel")
    for j,key in enumerate(("dug07","dug08","dug09") if s>0 else ("dug13","dug14")):
        art.panel(shell,key,f(-.14,-s*1.22,.69-j*.7),n+math.pi,.66,2)
    for j,key in enumerate(("dug06","dug05") if s>0 else ("dug11","dug12")):
        art.panel(shell,key,f(-.14,s*1.05,.54-j*1.08),n+math.pi,1.04,2.43)
    for i in range(10):
        strip_ad("led%02d"%(1+i%4),Infield,50.65,s*(24+i*10),s*(33.98+i*10),12.21,13.49)
    strip_ad("back08",Infield,50.65,0,s*23.98,12.21,13.49)
# 1루 외측 연장 LED를 벽체에 지지한다.
slab(shell,Infield,50,52,11.1,12.48,125.2,143.2,"swblack")
for t in (127,136,142):
    shell.beam(Infield.at(51,t,ztop1),Infield.at(51,t,11.1),.23,"swrail")
for i in range(3):
    strip_ad("led0"+str(1+i%2),Infield,49.7,125.2+i*6,131.17+i*6,11.13,12.43)

for i in range(4):
    strip_ad("dug0"+str(1+i%2),Infield,50.39,65+i*14,78.97+i*14,17.24,18.64)
strip_ad("back07",Infield,50.39,-15,15,17.24,18.64)
for yy in (-4,4):
    shell.beam((-14.85,yy,0),(-14.85,yy,2),.21,"swrail")
shell.box((-14.85,0,2.75),(.32,10.34,2),0,"swstad")
for i in range(3):
    art.panel(shell,"back0"+str(i+1),(-14.65,3.32-i*3.32,3.31),0,.5,3.3)
art.panel(shell,"back04",(-14.65,0,2.41),0,1.25,10)
shell.box((-14.5,5.8,1.2),(.25,1.5,.72),0,"swblack")
shell.text("3:42",(-14.33,5.8,1.2),0,.47,"sworange")

sheet(shell, Infield, RT, ZT, RT + 1.0, ZT, -TOP_T, TOP_T, "swconc", "up")
slab(shell, Infield, RT + 1.0, RT + 2.0, 28.4, 31.8, -TOP_T, TOP_T, "swbeige")       # 바깥 위의 베이지 띠 [사진 외관]
for s in (1, -1):                                     # 비스듬히 잘린 4층 끝: 굵은 콘크리트 보
    for k in range(N4):
        r, z = R4 + D4 * k, Z4 + H4 * k
        for dt in (0.0, 0.9):
            t = s * (TOP_T + dt)
            both(shell, [Infield.at(r, t, under(r)), Infield.at(r + D4, t, under(r + D4)), Infield.at(r + D4, t, z + H4 + 1.1), Infield.at(r, t, z + 1.1)], "swbeige")
        face(shell, [Infield.at(r, s * TOP_T, z + 1.1), Infield.at(r + D4, s * TOP_T, z + H4 + 1.1), Infield.at(r + D4, s * (TOP_T + 0.9), z + H4 + 1.1), Infield.at(r, s * (TOP_T + 0.9), z + 1.1)], "swbeige", UP)
    both(shell, [Infield.at(50.6, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 20), Infield.at(50.6, s * TOP_T, 18.8)], "swbeige")

# --- 지붕: 흰 판을 덮은 평평한 차양, 밑에 드러난 철골 [사진, 느낌] ---
RIN, ROUT = 50.0, 77.0                               # 외곽 보정 후 상층 위를 덮는 차양
roof_z = lambda r: 36.0 - (r - RIN) * 0.07                # [사진] 위층 바로 위의 낮은 차양
bays = [TURN * i / 7 for i in range(7)] + [TURN + 70.0 * i / 9 for i in range(10)]
bays = sorted({*bays, *(-t for t in bays)})
RS = [RIN, 55.0, 58.5, 62.0, 70.5, ROUT]
for a, b in zip(bays, bays[1:]):
    for r0, r1 in zip(RS, RS[1:]):
        for i in range(8):
            e0, e1 = i / 8, (i + 1) / 8
            q = [Infield.at(r, a + (b - a) * e, roof_z(r) + 0.25 * math.sin(math.pi * e)) for r, e in ((r0, e0), (r1, e0), (r1, e1), (r0, e1))]
            if r0 == RIN:                             # [사진] 앞쪽 는 덮개 없는 철골 격자: 바닥에 격자 그림자가 진다
                OPEN = 3.0                            # 8차 채점: 덮개 없는 부분은 안쪽 3m 만
                for k in range(1, 3):
                    rr = r0 + OPEN * k / 3
                    shell.beam(Infield.at(rr, a + (b - a) * e0, roof_z(rr) + 0.25 * math.sin(math.pi * e0)), Infield.at(rr, a + (b - a) * e1, roof_z(rr) + 0.25 * math.sin(math.pi * e1)), 0.09, "swtruss")
                q = [Infield.at(r, a + (b - a) * e, roof_z(r) + 0.25 * math.sin(math.pi * e)) for r, e in ((r0 + OPEN, e0), (r0, e0), (r0, e1), (r0 + OPEN, e1))]
                shell.beam(q[0], q[1], 0.09, "swtruss")
                shell.beam(q[1], q[3], 0.05, "swtruss")
                q = [Infield.at(r, a + (b - a) * e, roof_z(r) + 0.25 * math.sin(math.pi * e)) for r, e in ((r0 + OPEN, e0), (r1, e0), (r1, e1), (r0 + OPEN, e1))]
            face(shell, q, "swroof", UP)
            face(shell, [(x, y, z - 0.05) for x, y, z in q], "swunder", DOWN)
            if i in (2, 4, 6):                        # 막 이음
                shell.beam(q[0], q[1], 0.05, "swtruss")
    for r in RS:                                      # 칸 사이의 아치 트러스
        pts = [Infield.at(r, a + (b - a) * i / 8, roof_z(r) + 0.25 * math.sin(math.pi * i / 8) - 0.12) for i in range(9)]
        for p, q in zip(pts, pts[1:]):
            shell.beam(p, q, 0.14, "swtruss")
        p, q = Infield.at(r, a, roof_z(r) - 0.1), Infield.at(r, b, roof_z(r) - 0.1)
        shell.beam(p, q, 0.16, "swtruss")
        for i in (2, 4, 6):
            base = tuple(p[j] + (q[j] - p[j]) * i / 8 for j in range(3))
            shell.beam(base, pts[i], 0.09, "swtruss")
            shell.beam(base, pts[i + 1], 0.07, "swtruss")
        if r in (RIN, 62.0, 70.5):
            low0, low1 = Infield.at(r, a, roof_z(r) - 2.3), Infield.at(r, b, roof_z(r) - 2.3)
            mid = tuple((p[j] + q[j]) / 2 for j in range(3))
            shell.beam(low0, low1, 0.14, "swtruss")
            shell.beam(low0, mid, 0.08, "swtruss")
            shell.beam(mid, low1, 0.08, "swtruss")
for t in bays:                                        # 접합판: 큰 트러스 아래 끝에만 작게
    for r in RS[1:4]:
        f, a = local(Infield, r, t, roof_z(r) - 2.4)
        shell.box(f(0, 0), (0.4, 0.3, 0.25), a, "swtruss")
for t in bays:                                        # 칸 경계의 큰 트러스, 기둥, 돛대와 버팀줄
    n = 10
    for i in range(n):
        r0, r1 = RIN + (ROUT - RIN) * i / n, RIN + (ROUT - RIN) * (i + 1) / n
        for w in (-0.55, 0.55):
            tw = t + w / Infield.speed(62, t)
            shell.beam(Infield.at(r0, tw, roof_z(r0)), Infield.at(r1, tw, roof_z(r1)), 0.24, "swtruss")
        rm = (r0 + r1) / 2
        d0, d1 = (2.4 if i else 1.4), 2.4
        shell.beam(Infield.at(r0, t, roof_z(r0) - d0), Infield.at(r1, t, roof_z(r1) - d1), 0.34, "swtruss")
        shell.beam(Infield.at(r0, t, roof_z(r0) - d0), Infield.at(rm, t, roof_z(rm)), 0.13, "swtruss")
        shell.beam(Infield.at(rm, t, roof_z(rm)), Infield.at(r1, t, roof_z(r1) - d1), 0.13, "swtruss")
    shell.beam(Infield.at(ROUT, t, roof_z(ROUT) - 0.4), Infield.at(73.7, t, 31.0), 0.22, "swtruss")
for a, b in zip(bays, bays[1:]):                      # 지붕 앞 끝의 조명 [사진]
    f, o = local(Infield, RIN + 0.4, (a + b) / 2, roof_z(RIN) - 1.35)
    for k in range(4):                                # [사진] 작은 등기구 한 줄
        shell.box(f(0.12, -1.8 + 1.2 * k, 0.1), (0.3, 0.5, 0.4), o, "swtruss")
        shell.box(f(-0.04, -1.8 + 1.2 * k, 0.1), (0.04, 0.42, 0.32), o, "lamp")
ts8 = Infield.cuts(-TURN - 70.0, TURN + 70.0)          # [느낌] 지붕 앞쪽 밑의 점검 통로: 바닥 격자판, 양쪽 난간, 매단 줄
for rr in (RIN + 1.8,):
    for p, q in zip(ts8, ts8[1:]):
        z = roof_z(rr) - 2.5
        for o in (-0.6, 0.6):                         # 바닥은 격자라 아래에서는 가는 테두리만 보인다
            shell.beam(Infield.at(rr + o, p, z), Infield.at(rr + o, q, z), 0.07, "swtruss")
            for h in (0.5, 1.05):
                shell.beam(Infield.at(rr + o, p, z + h), Infield.at(rr + o, q, z + h), 0.04, "swtruss")
    for t in ts8[::3]:
        for o in (-0.6, 0.6):
            shell.beam(Infield.at(rr + o, t, z), Infield.at(rr + o, t, z + 1.05), 0.04, "swtruss")
            shell.beam(Infield.at(rr + o, t, z + 1.05), Infield.at(rr + o, t, roof_z(rr) - 0.1), 0.03, "swtruss")
for a, b in zip(bays, bays[1:]):                      # 칸마다 X자 보조 철골
    for r0, r1 in zip(RS[:-1], RS[1:]):
        z0, z1 = roof_z(r0) - 0.3, roof_z(r1) - 0.3
        shell.beam(Infield.at(r0, a, z0), Infield.at(r1, b, z1), 0.06, "swtruss")
        shell.beam(Infield.at(r0, b, z0), Infield.at(r1, a, z1), 0.06, "swtruss")
for t in (-62, -22, 22, 62):                          # 지붕에 매단 스피커
    f, o = local(Infield, 52.5, t, 31.6)
    shell.box(f(0, 0), (1.1, 1.8, 1.4), o, "swdark")
    shell.beam(f(0, 0, 0.7), f(0, 0, 2.2), 0.08, "swdark")

# --- 바깥벽 [사진 2024-10 외관] ---
cols = [TURN * i / 8 for i in range(8)] + [TURN + 7.0 * i for i in range(11)]
cols = sorted({*cols, *(-t for t in cols)})
for t in cols:
    f, a = local(Infield, 67, t)
    shell.box(f(0, 0, 13.2), (1.6, 1.1, 26.4), a, "swbeige")
    both(shell, [Infield.at(58.0, t, 19.5), Infield.at(73.6, t, 28.5), Infield.at(73.6, t, 26.9), Infield.at(58.0, t, 16.2)], "swbeige")
for a, b in zip(cols, cols[1:]):                      # 기둥 사이 위쪽의 기울어진 걸개: 빨강과 남색
    e, o = (b - a) * 0.07, Infield.out((a + b) / 2)
    for r0, z0, r1, z1, c in ((68.2, 20.2, 72.2, 26.6, "swred"), (67.9, 19.0, 68.2, 20.2, "swnavy")):
        face(shell, [Infield.at(r0, a + e, z0), Infield.at(r0, b - e, z0), Infield.at(r1, b - e, z1), Infield.at(r1, a + e, z1)], c, (math.cos(o), math.sin(o), -0.5))
for z in (4.6, 9.2, 13.6):
    slab(shell, Infield, 57.0, 66.2, z - 0.4, z, -TOP_T, TOP_T, "swconc")
    sheet(shell, Infield, 66.22, z - 0.6, 66.22, z + 1.05, -TOP_T, TOP_T, "swpink" if z < 10 else "swbeige", "out")
    sheet(shell, Infield, 66.18, z, 66.18, z + 1.05, -TOP_T, TOP_T, "swbeige", "in")
sheet(shell, Infield, 60.0, 0, 60.0, 19.0, -TOP_T, TOP_T, "swstep", "out")

sheet(shell, Infield, 60.1, 1.0, 60.1, 3.6, -TOP_T, TOP_T, "swglass", "out")
for s in (1, -1):                                     # 분홍 계단 난간벽
    for u in (14.0, 44.0):
        for k in range(12):
            z = 0.4 + 0.75 * k
            f, a = local(Infield, 70.0, s * (TURN + u + 1.7 * k))
            shell.box(f(0, 0, z / 2), (3.6, 1.72, z), a, "swconc")
            shell.box(f(1.9, 0, z + 0.2), (0.3, 1.72, 2.6), a, "swpink")
lights = night.Layout(43)
for t, word, c in ((TURN + 60, "1루 매표소", "swred"), (0, "중앙 출입구", "swnavy"), (-TURN - 60, "3루 출입구", "swred"), (TURN + 36, "1루 GATE", "swgreen"), (-TURN - 36, "3루 GATE", "swgreen")):
    f, a = local(Infield, 69.5, t)
    lights.gates.append((f(2.76, 0, 3.29), a, True))
    shell.box(f(0, 0, 2.2), (5.0, 11.0, 4.4), a, "swwall")
    shell.box(f(2.55, 0, 1.6), (0.1, 9.0, 3.2), a, "swblack")
    shell.box(f(2.6, 0, 4.2), (0.25, 11.2, 1.5), a, c)
    shell.text(word, f(2.80, 0, 4.2), a, 1.0, "swmark")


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
    fence(p, q, WALL_H, "swpad", "swyellow")        # [공표] 2025년에 칠한 노란 홈런 라인
gr = random.Random(9)
for p, q in zip(outfield, outfield[1:]):              # 담장 아래쪽에 튄 흙 [더쇼 26]: 위로 갈수록 옅어지는 들쭉날쭉한 띠
    n = max(1, int(math.dist(p, q) / 0.5))
    for i in range(n):
        u, v = ((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e) for e in (i / n, (i + 1) / n))
        for off, h, c in ((0.012, 0.42, "swgrime"), (0.020, 0.16, "swgrimeb")):
            w = lambda t: (t[0] * (1 - off / math.hypot(*t)), t[1] * (1 - off / math.hypot(*t)))
            face(shell, [(*w(u), 0.0), (*w(v), 0.0), (*w(v), h * gr.uniform(0.45, 1.2)), (*w(u), h * gr.uniform(0.45, 1.2))], c, (-u[0], -u[1], 0))
for x, y in outfield[::2]:                            # 쿠션 이음매
    k = 1 - 0.015 / math.hypot(x, y)
    shell.beam((x * k, y * k, 0.03), (x * k, y * k, WALL_H - 0.03), 0.035, "swpadb")


def on_fence(deg, off):
    (x0, y0), (x1, y1) = fence_at(deg - 0.5), fence_at(deg + 0.5)
    n = math.atan2(-(x1 - x0), y1 - y0)
    x, y = fence_at(deg)
    n = n if math.cos(n) * -x + math.sin(n) * -y > 0 else n + math.pi
    return (x + math.cos(n) * off, y + math.sin(n) * off), n


# 실제 담장 꺾임마다 UV를 나눠 쿠션보다 6cm 앞에 인쇄한다.
for i, d in enumerate((-42,-38,-35,-31,-27,-23,-20,-16,-12.5,-9,10,13,17,20,24,27,31,34,38,41)):
    key = f"of{i+1:02}"
    h = 1.48
    half_angle = h * art.tiles.get(key, {}).get("ratio", 3.4) / (2*math.dist(fence_at(d-.5), fence_at(d+.5)))
    stops = [d-half_angle] + [-45+j*90/96 for j in range(97) if abs(-45+j*90/96-d)<half_angle] + [d+half_angle]
    art.wall(shell,key,[fence_at(u,-.065) for u in stops],2-h/2,2+h/2)
for d in (0,-44,44):
    (x,y), n = on_fence(d,.11)
    shell.text("98m" if d else "120m",(x,y,2.95),n,.64,"swmark")
for p,q in zip(outfield,outfield[1:]):
    shell.beam((*p,WALL_H+.04),(*q,WALL_H+.04),.09,"swyellow")
for s in (1,-1):
    x,y = fence_at(45*s)
    n = math.atan2(-y,-x)
    # 폴 뒤 파울 벽 끝과 외야를 잇는 쿠션
    q = Infield.at(26.6,s*FULL)[:2]
    both(shell,[(x,y,0),(*q,0),(*q,1.5),(x,y,WALL_H)],"swpad")
    both(shell,[Infield.at(26.6,s*FULL,1.5),Infield.at(56,s*FULL,10.6),Outfield.at(88,72*s,7.61),Outfield.at(74,72*s,4.25)],"swstep")
    px,py = x-.43,y+1.01*s
    shell.box((px,py,8.6),(.18,1.2,9),n,"swred")
    art.panel(shell,"side01",(px+.13*math.cos(n),py+.13*math.sin(n),8.6),n,8.9,1.19)

    for z in range(0, 27, 3):                         # 굵은 관과 뒤에 붙은 점검 사다리 [사진]
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.42, "swyellow")
    for o in (-0.22, 0.22):
        shell.beam((x + 0.85 + o, y + 0.85 * s - o * s, 3), (x + 0.85 + o, y + 0.85 * s - o * s, 26.5), 0.05, "steel")
    for i in range(47):
        shell.beam((x + 0.63, y + 1.07 * s, 3.2 + 0.5 * i), (x + 1.07, y + 0.63 * s, 3.2 + 0.5 * i), 0.035, "steel")

LIGHTS = [Infield.at(66.0, s * (TOP_T + 4.0))[:2] for s in (1, -1)]   # [사진] 1루·3루 관중석 끝 뒤의 조명탑


# 외야 계단석 [2026 사진]. 계단에 고정 의자 없음.
OF0, OFD, OFH, OFZ = 74.2, .88, .28, 4.25
OR, OT = OF0+13*OFD, OFZ+12*OFH
for s in (-1,1):
    lo,hi = sorted((s*9,s*72))
    stand("잔디석",Outfield,OF0,OFD,13,OFZ,OFH,lo,hi,[s*u for u in range(14,72,8)],lambda k,t:None,deep=OFZ,color="swturf")
    rail(shell,Outfield,74,OFZ,lo,hi,1,every=2)
    sheet(shell,Outfield,OR,OT,88,OT,lo,hi,"swstep")
    sheet(shell,Outfield,88,0,88,OT+1,lo,hi,"swbeige","out")
    for u in (lo,hi):
        both(shell,[Outfield.at(r,u,h) for r,h in ((74.2,0),(88,0),(88,OT),(74.2,OFZ))],"swstep")
    for i in range(24):
        key = 5+i%2 if s>0 else 1+i%4
        strip_ad("rail%02d"%key,Outfield,87.86,s*(9+2.62*i),s*(11.6+2.62*i),OT+.04,OT+.94)
    rail(shell,Outfield,87.98,OT,lo,hi,1)
    for i in range(28):
        f,n = local(Outfield,85,s*(10+2.2*i),OT-.27)
        shell.box(f(0,0,.58),(.45,2.82,.08),n,"swwood")
        for u in (-1,1):
            shell.box(f(0,u,.27),(.1,.1,.54),n,"swrail")
for i,t in enumerate((-67,-52,-32,-17,16,34,51,66)):
    portal(Outfield,75,t,4.51,OFD,OFH,4,"swred",1.85)
    f,n = local(Outfield,75,t,4.51)
    if i<6:
        key = "door%02d"%(i//2+1)
        if key in art.tiles:
            art._draw(shell,key,[f(x,y,z) for x,y,z in ((.51,-1.97,2.05),(3.7,-1.97,3.15),(3.7,1.97,3.15),(.51,1.97,2.05))],False)
    else:
        shell.box(f(.42,0,1.83),(.12,3.85,.41),n,"swmark")

# 홈 기준 각도에서 외야 원호 각도로 변환
def azimuth(deg,r):
    return deg+math.degrees(math.asin(OX*math.sin(math.radians(deg))/r))


small_t = azimuth(28,86.5)
for s in (-1,1):
    f,n = local(Outfield,86.5,s*small_t,OT)
    shell.box(f(.74,0,6.25),(1.48,8,12.5),n,"swblack")
    shell.box(f(-.05,0,8.16),(.1,7.7,8),n,"swscreen")
    art.panel(shell,"board02" if s<0 else "board03",f(-.09,0,2.14),n+math.pi,1.55,7 if s<0 else 5)
    for y in (4.1,5.15):
        shell.beam(f(.2,-s*y),f(.2,-s*y,11.5),.09,"swrail")
    for i in range(29):
        shell.beam(f(.2,-s*4.1,.4*i),f(.2,-s*5.15,.4*i),.06,"swrail")

for i,(u,v) in enumerate(((-70,-58),(-58,-46.4),(-38,-23),(-23,-9))):
    slab(shell,Outfield,87.6,88.05,9,11.6,u,v,"swrail")
    strip_ad("left%02d"%(i+1),Outfield,87.52,u,v,9.02,11.58)
    for t in (u+.1,v-.1):
        shell.beam(Outfield.at(87.8,t,OT),Outfield.at(87.8,t,9),.13,"swrail")
strip_ad("rail07",Outfield,87.7,-11.5,-9,OT,OT+1.2)

# 우익 상층과 매점
UZ = 15.1
for r,h,z,col in ((84,1.8,14.15,"swblack"),(84.3,5.59,10.44,"swglass")):
    slab(shell,Outfield,r,90,z-h/2,z+h/2,49,68,col)
stand("외야 응원석",Outfield,84.3,.8,9,UZ,.47,49,68,[54,62],paint1,table=lambda k,t:True)
sheet(shell,Outfield,84.3,15,91.5,18.74,49,68,"swstep","down")
sheet(shell,Outfield,91.5,0,91.5,19,49,68,"swwall","out")
for i in range(2):
    strip_ad("right01",Outfield,83.92,49+i*9.5,58.49+i*9.5,13.29,15)
    strip_ad("right0"+str(i+2),Outfield,84.2,50+i*9.5,57.5+i*9.5,10.33,11.83)
for t in (49,58.5,68):
    shell.beam(Outfield.at(84,t,0),Outfield.at(84,t,13.24),.46,"swwall")
    if t!=58.5:
        both(shell,[Outfield.at(r,t,z) for r,z in ((84,13),(91.5,13),(91.5,19.4),(84,15.6))],"swbeige")

def pennant(mesh,p,h,color,w=1,drop=2):
    x,y,z=p
    mesh.beam(p,(x,y,z+h),.075,"swmast")
    def vertex(i,k):
        return x+.13*math.sin(i*.88+k*.5),y+w*i/6,z+h-.15-drop*k-.12*(i/6)**2
    for i in range(6):
        both(mesh,[vertex(i,0),vertex(i+1,0),vertex(i+1,1),vertex(i,1)],color)


for i in range(5):
    pennant(shell,Outfield.at(91.5,50+i*4.28,19),4,("swred","swmark","swblack")[i%3])
# 우익 폴 뒤에서 1루 상층 끝까지
wall = [Outfield.at(91.5,68,0),Outfield.at(91.5,75,0),Infield.at(56,FULL),Infield.at(56,END),Infield.at(56,TOP_T)]
for p,q in zip(wall,wall[1:]):
    length = math.dist(p,q)
    n = math.atan2(q[1]-p[1],q[0]-p[0])
    at = lambda u,h: (p[0]+(q[0]-p[0])*u,p[1]+(q[1]-p[1])*u,h)
    shell.box(at(.5,12.4),(length,.48,4.2),n,"swroof")
    for i in range(round(length/2.6)):
        shell.box(at((i+.5)/round(length/2.6),15),(1.65,.48,1.02),n,"swroof")
    for i in range(round(length/5)):
        shell.beam(at((i+.5)/round(length/5),0),at((i+.5)/round(length/5),10.4),.4,"swconc")
distances = [math.dist(p,q) for p,q in zip(wall,wall[1:])]
for i in range(11):
    u = (i+.5)*sum(distances)/11
    for p,q,length in zip(wall,wall[1:],distances):
        if u<=length:
            pennant(shell,(*(p[k]+(q[k]-p[k])*u/length for k in range(2)),14.4),4,("swblack","swred","swmark")[i%3])
            break
        u-=length
for s,key,w,h in ((1,"right04",13,1.5),(-1,"right05",7,4)):
    f,n=local(Infield,51,s*167,ztop1)
    shell.box(f(1.8,0,1.97),(3.6,w,4),n,"swblack")
    art.panel(shell,key,f(-.05,0,3.13 if s>0 else 2),n+math.pi,h,w)
    if s>0:
        shell.box(f(1.5,0,4.85),(1,4.2,1.75),n,"swblack")
        art.panel(shell,"right06",f(.94,0,4.85),n+math.pi,1.36,4)

# 가운데 건물
shell.box((127.9,0,4.15),(11,23,8.3),0,"swroofb")
shell.box((127.9,0,10),(11,23,3.4),0,"swblack")
shell.box((127.9,0,12.7),(11,23,2),0,"swpurple")
for i in range(11):
    shell.box((122.36,-11.5+2.3*i,10),(.12,.08,3.4),0,"swglass")
shell.box((122.35,0,10),(.12,23,.09),0,"swglass")
art.panel(shell,"board04",(122.3,0,6.1),math.pi,2.5,3.5)
art.panel(shell,"right06",(122.3,10.4,12.7),math.pi,1.74,1.9)
for y in (-8,1,9):
    shell.box((127,y,16.45),(5.6,4 if y<0 else 7,.16),0,"swstad")
    for x in (124.5,129.5):
        for v in (-1.85,1.85):
            shell.beam((x,y+v,13.7),(x,y+v,16.45),.1,"swrail")
        shell.beam((x,y-1.85,15.7),(x,y+1.85,15.7),.09,"swrail")
flags = [((130,-6+i*4,13.7),8.6 if i==1 else 7.5,k,"FFFFFF") for i,k in enumerate((0,"korea",1,2))]

# 주 화면 기준점을 게임에 넘긴다. 이닝 줄과 보조 화면은 별개.
bx,by,_ = Outfield.at(85,azimuth(15,85))
byaw = math.atan2(-by,-bx)
def bf(f,u,z):
    return bx+math.cos(byaw)*f+math.sin(byaw)*u, by+math.sin(byaw)*f-math.cos(byaw)*u,z


BZ = 11.45
SB = bx,by,BZ+5.45,math.degrees(byaw)
shell.box(bf(-.87,0,BZ+6.4),(1.6,29,12.8),byaw,"swblack")
for w,h,z in ((28,9,5.45),(27,1.5,11.6)):
    shell.box(bf(-.04,0,BZ+z),(.08,w,h),byaw,"swscreen")
for u in (-12,-6,6,12):
    shell.beam(bf(-1.1,u,0),bf(-1.1,u,BZ),.65,"swconc")
shell.box(bf(-.85,0,BZ-1.88),(1.6,16.6,3.75),byaw,"swwall")
art.panel(shell,"board01",bf(.02,0,BZ-1.87),byaw,3.4,16)
shell.box(bf(-.65,-12,BZ-.67),(.9,2.65,1.32),byaw,"swblack")
shell.text("1:32",bf(-.15,-12,BZ-.66),byaw,.86,"sworange")
for s,h in ((-1,10.4),(1,10.1)):
    shell.box(bf(-.67,s*15.7,BZ+.2+h/2),(1.13,2.4,h),byaw,"swblack")
    art.panel(shell,"side01" if s<0 else "side02",bf(-.05,s*15.7,BZ+.2+h/2),byaw,h,2.4)
    art.panel(shell,"board05" if s<0 else "board06",bf(0,s*12.65,BZ+.45),byaw,.31,1.1 if s<0 else 2.4)

# 정면 사진의 빈 철제 윤곽. swneon은 기존 야간 발광 재질.
def trace(*pts,w=.115):
    for p,q in zip(pts,pts[1:]):
        shell.beam(bf(-.45,p[0],BZ+12.8+p[1]),bf(-.45,q[0],BZ+12.8+q[1]),w,"swneon")


for s in (-1,1):
    def outline(*pts):
        trace(*[(x*s,y) for x,y in pts])
    outline((14,0),(14,1.08),(7,1.08),(7,.65),(6.4,.65),(6.4,1.35),(4.4,2.25),(4.4,1.87),(3.85,1.87),(3.85,2.28),(1.85,2.28),(1.85,1.87),(1.35,1.87),(1.35,2.28),(0,2.28))
    outline((3.55,2.28),(3.55,2.84),(0,2.84))
    outline((3,2.84),(3,5.55),(2.55,5.4),(1.55,5.22),(0,5.16))
    outline((3,5.55),(3.08,4.95),(3.4,4.61),(4.1,4.45),(5.2,4.6),(4.88,4.12),(4.3,3.68),(3,3.17))
    outline((5.2,4.6),(4.52,4.11),(3,3.68),(1.6,3.47),(0,3.42))
    for x,h in ((6.4,.65),(3.85,1.87),(1.85,1.87),(.85,.61),(9,1.08),(12,1.08)):
        outline((x,0),(x,h))
    for x in (9,12):
        outline((x-1.1,1.08),(x-.88,2.3),(x-.7,2.65),(x+.7,2.65),(x+.88,2.3),(x+1.1,1.08))
        for k in range(3):
            h=1.08+.52*k
            if k: outline((x-1.05+.09*k,h),(x+1.05-.09*k,h))
            for dx in ((-.4,.4) if k!=1 else (0,)):
                trace((s*(x+dx),h),(s*(x+dx),h+.52),w=.075)
        outline(*[(x+u,z) for u,z in ((-.46,2.65),(-.76,3.19),(-.67,4.05),(-.38,3.8),(-.32,4.4),(.04,4.82),(-.12,5.2),(.37,4.88),(.43,4.41),(.28,3.87),(.66,4.08),(.57,3.66),(.73,3.08),(.44,2.65))])
        outline((x-.15,2.65),(x-.25,3.47),(x+.12,3.15),(x+.08,3.85),(x+.42,3.18),(x+.25,2.65))
trace(*[(.85*math.cos(i*math.pi/14),.61+.85*math.sin(i*math.pi/14)) for i in range(15)])
art.panel(shell,"badge",bf(-.32,0,BZ+15.57),byaw,1.96,2.15)


# --- 조명탑: 가는 둥근 기둥 위의 네모난 등판 [사진] ---
POLES = [(-65.0, 91.0), (-small_t, 92.0), (small_t, 92.0), (64.0, 92.0)]
for t, r in POLES:
    x, y, _ = Outfield.at(r, t)
    LIGHTS.append((x, y))
for x, y in LIGHTS:
    n = math.atan2(-y, -x)
    for z0, z1, w in ((0, 16, 1.3), (16, 32, 1.05), (32, 44, 0.85)):
        shell.beam((x, y, z0), (x, y, z1), w, "steel")
    c, q = math.cos(n), math.sin(n)
    at = lambda f, o, z: (x + c * f - q * o, y + q * f + c * o, z)
    for row in range(5):
        z = 44.6 + 1.22 * row
        for f in (0.35, -0.75):
            shell.beam(at(f, -3.35, z - 0.48), at(f, 3.35, z - 0.48), 0.11, "swhousing")
        shell.box(at(-0.2, 0, z - 0.56), (1.1, 6.7, 0.05), n, "steel")
        for k in range(8):
            o = -3.0 + 6.0 * k / 7
            shell.box(at(0.55, o, z), (0.7, 0.66, 0.66), n, "swhousing")
            shell.box(at(0.92, o, z), (0.04, 0.56, 0.56), n, "lamp")
    for o in (-3.35, 3.35):
        for f in (0.35, -0.75):
            shell.beam(at(f, o, 43.8), at(f, o, 50.6), 0.12, "swhousing")
    shell.beam(at(0, -3.35, 43.8), at(0, 0, 41.6), 0.16, "steel")
    shell.beam(at(0, 3.35, 43.8), at(0, 0, 41.6), 0.16, "steel")


# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
MOUND, RI, TRACK = 18.44, 29.0, 4.6                   # 워닝트랙 너비는 사진에서 어림
FL = lambda u: max(1.0, 2.46 - 0.0412 * (u - 4))      # 파울 라인 바깥 흙 폭: 홈 쪽 2.4m, 1루 옆 1.5m [사진]


def dirt_edge(deg):
    """마운드 가운데의 내야 흙 원을 홈에서 본 거리"""
    c = math.cos(math.radians(deg))
    return MOUND * c + math.sqrt(RI * RI - MOUND * MOUND * (1 - c * c))


def on_grass(x, y):
    d, r = math.degrees(math.atan2(y, x)), math.hypot(x, y)
    return -45 <= d <= 45 and dirt_edge(d) <= r <= math.hypot(*fence_at(d)) - TRACK


SQ, R2 = 7.6, math.sqrt(0.5)                          # [느낌] 파울 라인과 나란한 격자 무늬 잔디
for a in range(30):
    for b in range(-30, 30):
        color = "swgrassa" if (a + b) % 2 else "swgrassb"
        n = 1 if all(on_grass((u - v) * R2, (u + v) * R2) for u in (a * SQ, a * SQ + SQ) for v in (b * SQ, b * SQ + SQ)) else 8
        for p in range(n):
            for q in range(n):
                u0, v0, w = a * SQ + SQ * p / n, b * SQ + SQ * q / n, SQ / n
                if n == 1 or on_grass((u0 + w / 2 - v0 - w / 2) * R2, (u0 + v0 + w) * R2):
                    pt = lambda u, v: ((u - v) * R2, (u + v) * R2, 0.0125)
                    face(field, [pt(u0, v0), pt(u0 + w, v0), pt(u0 + w, v0 + w), pt(u0, v0 + w)], color, UP)
for p, q in zip(outfield, outfield[1:]):              # 붉은 갈색 워닝트랙 [사진]
    g = lambda t: tuple(k * (1 - TRACK / math.hypot(*t)) for k in t)
    face(field, [(*g(p), 0.0135), (*p, 0.0135), (*q, 0.0135), (*g(q), 0.0135)], "swtrack", UP)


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
            face(field, band, "swturfr", UP)
            (a0, b0, o0), (a1, b1, o1) = to_line(t0, r - 4.2, s), to_line(t1, r - 4.2, s)
            if o0 and o1:
                face(field, [a0, b0, b1, a1], "swturf", UP)
            if t0 == turn:   # 붉은 띠가 물러나는 자리의 틈을 메운다
                a2, b2, o2 = to_line(t0, 24.0 - 4.2, s)
                face(field, [a2, b2, b0, a0], "swturf", UP)
    e0, e1 = Infield.at(20.0, 52)[:2], Infield.at(20.0, 41)[:2]                      # 홈 양옆의 붉은 길
    face(field, [(-0.6, 4.6 * s, 0.0113), (e0[0], e0[1] * s, 0.0113), (e1[0], e1[1] * s, 0.0113), (-3.4, 2.6 * s, 0.0113)], "swturfr", UP)
    u0, u1, o0, o1 = (7.7, 16.3, 5.0, 8.0) if s < 0 else (8.2, 16.2, 5.0, 8.8)       # 파울 지역의 흰 네모 [사진]
    if s > 0:                                         # 1루 쪽 주자 레인: 라인에서 0.91m, 베이스까지 뒤쪽 절반 [규칙·사진]
        face(field, [foul(13.72, 0.91, s, 0.0125), foul(27.43, 0.91, s, 0.0125), foul(27.43, 0.99, s, 0.0125), foul(13.72, 0.99, s, 0.0125)], "swline", UP)
    for (u0, o0), (u1, o1) in (((20.5, 4.6), (20.5, 7.6)), ((26.6, 4.6), (26.6, 7.6)), ((20.5, 4.6), (26.6, 4.6))):   # 코치석
        w = 0.05
        du, do = (w, 0) if u0 == u1 else (0, w)
        face(field, [foul(u0 - du, o0 - do, s, 0.016), foul(u1 - du, o1 - do, s, 0.016), foul(u1 + du, o1 + do, s, 0.016), foul(u0 + du, o0 + do, s, 0.016)], "swline", UP)
wr = random.Random(5)


def rake(at, a0, a1, r, w, color):
    """고무래가 지나간 가는 줄: 양끝이 뾰족하다"""
    n = max(2, int(abs(a1 - a0) * r / 0.6))
    side = lambda k, s: at(a0 + (a1 - a0) * k / n, r + s * w / 2 * math.sin(math.pi * (0.04 + 0.92 * k / n)))
    for k in range(n):
        face(field, [side(k, -1), side(k, 1), side(k + 1, 1), side(k + 1, -1)], color, UP)


for _ in range(140):                                  # [더쇼 26] 내야 흙을 민 밝은 줄
    r, a, l = wr.uniform(19.2, 28.7), math.radians(wr.uniform(-92, 92)), wr.uniform(1.0, 5.5)
    if all(MOUND + r * math.cos(b) > abs(r * math.sin(b)) + 0.6 and abs(MOUND + r * math.cos(b) - 19.4) + abs(r * math.sin(b)) > 18.4 for b in (a, a + l / r)):
        rake(lambda b, q: (MOUND + q * math.cos(b), q * math.sin(b), 0.00605), a, a + l / r, r, wr.uniform(0.02, 0.07), wr.choice(("swrake", "swrake", "swdrag")))
for _ in range(380):                                  # 워닝트랙
    a, l, o = wr.uniform(-43.5, 42), wr.uniform(1.5, 6.0), wr.uniform(0.35, TRACK - 0.25)

    def track(b, q):
        x, y = fence_at(math.degrees(b))
        k = 1 - (q - 100) / math.hypot(x, y)
        return x * k, y * k, 0.0137
    rake(track, math.radians(a), math.radians(a) + l / 110, 100 + o, wr.uniform(0.025, 0.08), wr.choice(("swtrackb", "swtrackb", "swdry")))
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
        scuff(x + wr.uniform(0.2, 2.9), y + wr.uniform(-2.2, 2.2), wr.uniform(0.25, 0.8), wr.uniform(0.15, 0.4), wr.uniform(0, 3), wr.choice(("swdry", "swwet")), 0.0061)
for x, y in ((31.5, 15.0), (31.5, -15.0), (41.5, 8.5), (41.5, -8.5)):   # 내야수가 서는 자리
    for _ in range(20):
        scuff(x + wr.uniform(-1.4, 1.4), y + wr.uniform(-1.4, 1.4), wr.uniform(0.3, 0.9), wr.uniform(0.15, 0.4), wr.uniform(0, 3), "swdry", 0.0061)
for s in (1, -1):                                     # 주루선: 발자국으로 밝아진 띠
    for i in range(16):
        u = 4 + 1.45 * i
        scuff((u + 0.35) * math.sqrt(0.5) , (u - 0.35) * math.sqrt(0.5) * s, 0.60, 0.17, math.pi / 4 * s, "swdry", 0.0061)
for i in range(48):                                   # 홈 주위의 흰 원
    a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
    p = lambda a, r: (r * math.cos(a), r * math.sin(a), 0.0235)
    if math.cos((a0 + a1) / 2) < 0.62:
        face(field, [p(a0, 3.96), p(a1, 3.96), p(a1, 4.10), p(a0, 4.10)], "swline", UP)
MARK = os.path.join(HERE, "kt_mark.json")              # 구단 마크의 윤곽. 상표라 저장소에는 넣지 않는다. 없으면 잔디만 둔다


for s in (-1,1):
    art.ground(field,"grass01" if s<0 else "grass02",foul(13 if s>0 else 14,5.7,s,.034),-s*math.pi/4,2.5 if s<0 else 1.3)
art.ground(field,"grass03",foul(23.55,6,1,.034),-math.pi/4,1.16)
if not art.ground(field,"grass04",(-7.6,0,.034),0,2.5,10) and os.path.exists(MARK):
    for body,color,size,x,y in json.load(open(MARK,encoding="utf-8")):
        field.flat(body,(x,y,.034),math.pi/2,size,color)
if "grass05" in art.tiles:
    for i in range(32):
        arc = lambda k,r: (-r*math.cos((k-16)*.069),r*math.sin((k-16)*.069),.037)
        art._draw(field,"grass05",[arc(i,5.35),arc(i,4.23),arc(i+1,4.23),arc(i+1,5.35)],False,i/32,(i+1)/32)


# --- 주변. 지도 원점은 홈, 방위 170.8도. 운동장 안은 평탄화한다.
from mathutils import Vector
from mathutils.geometry import tessellate_polygon


def ground_z(x,y):
    step,half,g = site["step"],site["half"],site["ground"]
    u,v = [min(2*half-.01,max(0,k+half))/step for k in (x,y)]
    i,j = int(u),int(v)
    a,b = u-i,v-j
    h = (g[i][j]*(1-a)+g[i+1][j]*a)*(1-b)+(g[i][j+1]*(1-a)+g[i+1][j+1]*a)*b
    return -.18+(h-site["base"])*min(1,max(0,(math.hypot(x-150,y)-375)/280))


def polygon(p,z,color,holes=()):
    loops = [[Vector((*q,z)) for q in ring] for ring in (p,*holes)]
    pts = [tuple(v) for ring in loops for v in ring]
    for i,j,k in tessellate_polygon(loops):
        a,b,c = pts[i],pts[j],pts[k]
        face(city,[a,b,c,tuple((u+v)*.5 for u,v in zip(a,c))],color,UP)


def edges(p):
    return zip(p,p[1:]+p[:1])


for x in range(-2400,2400,60):
    for y in range(-2400,2400,60):
        face(city,[(u,v,ground_z(u,v)) for u,v in ((x,y),(x+60,y),(x+60,y+60),(x,y+60))],"swhill" if ground_z(x,y)>28 else "swcity",UP)

# 세 필지 경계를 합치고 야구장 안쪽에 구멍을 낸다.
lots = site["lots"]
plaza = lots["825체"][6:-1]+lots["775체"][7:]+lots["607체"][:8]
hole = [(43+(x-43)*.93,y*.93) for x,y in site["rim"][:-1]]
polygon(plaza,.045,"swpave",[hole])
for i,(key,p) in enumerate(lots.items()):
    if key.endswith("도"):
        polygon(p[:-1],.06+i*.002,"swasphalt")

for i,e in enumerate(site["areas"]):
    p = e["p"]
    if len(p)<3:
        continue
    x,y = p[0]
    if math.hypot(x-150,y)>550:
        continue
    kind = e["kind"]
    color = {"parking":"swasphalt","park":"swwood2","water":"swpier","basketball":"swmatb"}.get(kind,"swturf")
    polygon(p,ground_z(x,y)+.28+.002*(i%11),color)
    if kind=="park":
        for a,b in edges(p):
            n = int(math.dist(a,b)/7)
            for k in range(n):
                x,y = [u+(v-u)*(k+.5)/n for u,v in zip(a,b)]
                trees.append((x,y,ground_z(x,y)+.3,.7+.1*(k%4)))

for i,e in enumerate(site["roads"]):
    if e.get("tunnel")=="yes":
        continue
    kind = e["kind"]
    width = {"primary":21,"trunk":24,"motorway":24,"secondary":15,"tertiary":10,"residential":6,"service":4,"river":22}.get(kind,7)
    wet = kind in ("stream","drain","river")
    for segment,(a,b) in enumerate(zip(e["p"],e["p"][1:])):
        length = math.dist(a,b)
        if length<.05 or math.hypot(*a)>1350 or (math.hypot(*a)>750 and width<10):
            continue
        dx,dy = (b[0]-a[0])/length,(b[1]-a[1])/length
        if not wet:
            lights.road(i, a, b, width, .32+((i*7+segment)%23)*.003, ground_z)
        def lane(u,v,h=0):
            x,y = a[0]+u*dx-v*dy,a[1]+u*dy+v*dx
            return x,y,ground_z(x,y)+.32+((i*7+segment)%23)*.003+h
        for k in range(math.ceil(length/25)):
            u,v = k*25,min(length,(k+1)*25)
            w = width/2
            face(city,[lane(u,-w),lane(v,-w),lane(v,w),lane(u,w)],"swpier" if wet else "swroad",UP)
            if width>=10 and not wet and math.hypot(*a)<650:
                for side in (-1,1):
                    city.beam(lane(u,side*(w-.35),.06),lane(v,side*(w-.35),.06),.13,"swline")
                city.beam(lane(u,0,.06),lane(v,0,.06),.13,"swyellow")

for e in site["buildings"]:
    p = e["p"]
    if len(p)<3 or e["id"]==42007837:
        continue
    x,y = (sum(a)/len(a) for a in zip(*p))
    dist = math.hypot(x,y)
    if dist>1600 or (dist>825 and e["h"]<23):
        continue
    height = e["h"] or (42 if e["kind"]=="apartments" else 10)
    z = ground_z(x,y)+height
    col = ("swapt","swaptd","swaptb","swaptc")[e["id"]%4]
    if sum(a[0]*b[1]-a[1]*b[0] for a,b in edges(p))<0:
        p=p[::-1]
    if height > 100:
        lights.roofs.append((*p[0], z))
    polygon(p,z,"swcurb")
    for a,b in edges(p):
        length = math.dist(a,b)
        if length<.03:
            continue
        dx,dy = (b[1]-a[1])/length,(a[0]-b[0])/length
        base = min(ground_z(*a),ground_z(*b),z-height)-1
        face(city,[(*a,base),(*b,base),(*b,z),(*a,z)],col,(dx,dy,0))
        if length<4 or dist>800:
            continue
        for k in range(1,int(height/3.1)+1,1 if dist<520 else 2):
            at = lambda u,h: (a[0]-dy*u+dx*.08,a[1]+dx*u+dy*.08,z-k*3.1+h)
            count = max(1,int(length/4)) if dist<400 else 1
            for j in range(count):
                u,v = (j+.12)*length/count,(j+.88)*length/count
                face(city,[at(u,.5),at(v,.5),at(v,2.15),at(u,2.15)],"swglass",(dx,dy,0))

# 실내체육관은 지도에 있는 원형 건물의 실제 중심과 반지름 사용
gym = next(e["p"] for e in site["buildings"] if e["id"]==42007837)
gx,gy = [(min(a)+max(a))/2 for a in zip(*gym)]
def dome(i,r,z):
    a = i*math.tau/80
    return gx+r*math.cos(a),gy+r*math.sin(a),z


for i in range(80):
    for r,h,u,k,col in ((41,0,41,11,"swstad"),(41,11,43,14,"swglass"),(43,14,44,15,"swmem")):
        face(city,[dome(i,r,h),dome(i+1,r,h),dome(i+1,u,k),dome(i,u,k)],col,(math.cos(i*math.tau/80),math.sin(i*math.tau/80),0))
    for r in range(44,0,-4):
        roof = lambda j,v: dome(j,v,15+13*(1-(v/44)**2))
        face(city,[roof(i,r),roof(i+1,r),roof(i+1,r-4),roof(i,r-4)],"swmemb",UP)
        if i%4==0:
            city.beam(roof(i,r),roof(i,r-4),.11,"swmem")

# 종합운동장 외곽과 안쪽 개구부는 OSM 7031780. 좌석과 차양 높이는 사진 추정.
outer_oval,inner_oval = site["oval"]
pitch = site["track"]
cx,cy = [sum(a)/4 for a in zip(*pitch)]
def oval_point(p,f,z):
    return cx+(p[0]-cx)*f,cy+(p[1]-cy)*f,z


polygon(inner_oval,.27,"swmatb")
polygon(pitch,.33,"swturf")
field_axis = math.atan2(pitch[1][1]-pitch[0][1],pitch[1][0]-pitch[0][0])
for side in (-1,1):
    line = lambda x,y: (cx+math.cos(field_axis)*x-math.sin(field_axis)*y,cy+math.sin(field_axis)*x+math.cos(field_axis)*y,.4)
    city.beam(line(0,0),line(0,side*34.7),.15,"swline")
    for y in (-20,20):
        city.beam(line(53*side,y),line(37*side,y),.16,"swline")
    city.beam(line(37*side,-20),line(37*side,20),.16,"swline")
for i in range(40):
    ring = lambda k: (cx+9.15*math.cos(k*math.pi/20),cy+9.15*math.sin(k*math.pi/20),.42)
    city.beam(ring(i),ring(i+1),.18,"swline")
for p,q in edges(pitch):
    city.beam((*p,.38),(*q,.38),.16,"swline")
for p,q in edges(inner_oval):
    for k in range(8):
        city.beam(oval_point(p,.87+k*.014,.34),oval_point(q,.87+k*.014,.34),.09,"swmemb")
    for k in range(18):
        f,h = 1+k*.014,.35+k*.68
        face(city,[oval_point(p,f,h),oval_point(q,f,h),oval_point(q,f+.014,h+.68),oval_point(p,f+.014,h+.68)],"swstad" if k%3 else "swmemb",UP)
polygon(outer_oval,22.5,"swmem",[inner_oval])
for i,(p,q) in enumerate(edges(outer_oval)):
    toward = p[0]-cx,p[1]-cy,0
    for z,h,col in ((0,7,"swwall"),(7,10,"swglass"),(10,12,"swwall"),(12,21,"swdark"),(21,22.6,"swmem")):
        face(city,[(*p,z),(*q,z),(*q,h),(*p,h)],col,toward)
    city.beam((*p,0),(*p,22.6),.93,"swmem")
    for k in range(1,4):
        x,y = (u+(v-u)*k/4 for u,v in zip(p,q))
        city.beam((x,y,11.9),(x,y,21),.33,"swstad")
        city.beam((x,y,19.1),oval_point((x,y),.88,22.46),.32,"swtruss")
    city.beam((*p,21),oval_point(p,.81,22.5),.37,"swtruss")

# c0488235: 지붕 가장자리의 작은 적갈색 깃발. 기존 중앙 깃대 세 자리는 비운다.
kit.COL.update(swmaroon="85313A", swoff="808589", swreflector="ADB1B3", swtower="ECEDEB")
perimeter = sum(math.dist(p,q) for p,q in edges(outer_oval))
spacing = perimeter / round(perimeter / 7.5)
offset = 0
for p,q in edges(outer_oval):
    length = math.dist(p,q)
    while offset < length:
        xy = tuple(a+(b-a)*offset/length for a,b in zip(p,q))
        if min(math.dist(xy,r) for r in outer_oval[36:39]) > 4:
            pennant(city,(*xy,22.6),4.5,"swmaroon",1.15,1.95)
        offset += spacing
    offset -= length

# sky_suwon_wide의 흰 기둥과 북동쪽 그림자. 트랙 중심 (932,626), 0.87 px/m,
# 중견수 방위 170.8도. 등판은 트랙 중앙을 향하고 가까운 탑 뒷면에만 문구가 있다.
# 9dbb7e37 수평선 y≈500, 야구장 탑 y≈168, 가까운 탑 y≈217.
# 홈 뒤 6m, 눈높이 1.8m에서 시선축 깊이 약 119m와 201m로 원근 보정:
# 1.8 + (50.6-1.8) * (500-217)/(500-168) * 201/119 ≈ 72m (사진 추정).
for index,(u,v) in enumerate(((864,551),(1004,556),(860,691),(998,696))):
    east,south = (u-932)/.87,(v-626)/.87
    theta = math.radians(9.2)
    x = cx + east*math.sin(theta) + south*math.cos(theta)
    y = cy - east*math.cos(theta) + south*math.sin(theta)
    yaw = math.atan2(cy-y,cx-x)
    c,s = math.cos(yaw),math.sin(yaw)

    def tower_at(depth,side,z):
        return x+c*depth-s*side,y+s*depth+c*side,z

    city.box((x,y,36),(4.4,5.8,72),yaw,"swtower")
    if index == 0:
        art.panel(city,"tower",tower_at(-2.23,0,45),yaw+math.pi,48,3.25)
    for side in (-1,1):
        city.beam(tower_at(0,side*2.5,72),tower_at(0,side*2.5,74),.07,"swmast")
        # 양 날개의 금속 프레임과 소등된 반사판
        city.box(tower_at(2.32,side*5.15,66),(1.1,5.1,7.2),yaw,"swoff")
        for row in range(6):
            for col in range(4):
                lateral = side*(3.25+1.26*col)
                z = 63+row*1.2
                city.box(tower_at(2.94,lateral,z),(.18,1.06,.99),yaw,"swreflector")
                city.box(tower_at(1.57,lateral,z),(.46,.81,.78),yaw,"swmastb")
for i in (36,37,38):
    flags.append(((*outer_oval[i],22.6),5.7,"korea" if i==37 else None,"FFFFFF"))
ads.flags(shell,field,"Suwon",OUT,flags,width=1.8,metal="swmast")

aux = next(e["p"] for e in site["areas"] if e["kind"]=="soccer" and 400<e["p"][0][0]<420)
for p,q in edges(aux):
    city.beam((*p,.18),(*q,.18),.14,"swline")
    city.beam((*p,.22),(*p,8),.26,"steel")
    city.beam((*p,8),(*q,8),.16,"steel")
for i in (1,3):
    x,y = [(a+b)/2 for a,b in zip(aux[i],aux[(i+1)%4])]
    city.box((x,y,1.28),(7.32,2.5,2.35),-.35,"swmemb")
city.beam((396.45,51.2,.2),(469.85,23.85,.2),.16,"swline")
for i in range(40):
    circ = lambda k: (433.15+9.15*math.cos(k*math.pi/20),37.5+9.15*math.sin(k*math.pi/20),.22)
    city.beam(circ(i),circ(i+1),.16,"swline")

# 항공사진에서 홈과 폴에 맞춘 태양광 주차장, 바깥 훈련장과 진입로
def carpark(x,y,yaw,n,solar=False):
    def at(u,v,z):
        return x+math.cos(yaw)*u-math.sin(yaw)*v,y+math.sin(yaw)*u+math.cos(yaw)*v,z
    for u in range(-n, n, 24):
        lights.plaza.append(at(u, 2.55, .23))
    city.box(at(0,0,.19),(n*2.55+1,5.6,.08),yaw,"swasphalt")
    for k in range(n+1):
        u = (k-n/2)*2.55
        city.box(at(u,0,.251),(.08,5.2,.03),yaw,"swline")
        if k<n and k%5 in (1,2,4):
            color = ("swmark","swglass","swroofb","swblack")[k%4]
            city.box(at(u+1.28,0,.74),(1.84,4.45,.95),yaw,color)
            city.box(at(u+1.28,.15,1.48),(1.7,2.6,.55),yaw,"swglass")
            city.box(at(u+1.28,.15,1.78),(1.69,2.48,.06),yaw,color)
        if solar and k<n:
            for r in range(4):
                city.box(at(u+1.27,(r-1.5)*1.39,4.2), (2.49,1.33,.11),yaw,"swtentf")
            if k%2==0:
                city.beam(at(u,0,.2),at(u,0,4.12),.18,"steel")
                city.beam(at(u,-2.7,4.1),at(u,2.7,4.1),.18,"steel")
    if solar:
        city.box(at(0,0,4.04),(n*2.55,5.6,.16),yaw,"swmastb")


lights.cars_start = len(city.f)
carpark(138,-34,1.21,26,True)
carpark(149,-38,1.21,26)
carpark(62,98,-.1,19)
carpark(100,115,-.36,16)
carpark(101,-85,.97,13)
carpark(127,-96,1.01,16)
for i in range(5):
    carpark(315+i*4,35+i*11,-.36,18)
lights.cars_end = len(city.f)
city.box((21,105,2.6),(23,12,5),-.16,"swglassb")
city.box((21,105,5.14),(23.4,12.4,.18),-.16,"swrail")
for k in range(3):
    city.box((87+k*5,-103+k*5,2.14),(5.3,6,4),.75,"swcurb")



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
city.smooth = ("swmem", "swmemb")
shell.smooth = (*ROUND.values(), "swplate")
shell.shade_by, shell.shade_depth, shell.rays = shade_by, 0.88, 11


def is_pine(x, y, z, k, kind=None):
    return kind if kind is not None else 0


print("면", len(shell.f), len(field.f), len(city.f), "의자", sum(seat_count.values()), "나무", len(trees), flush=True)
if PREVIEW:
    for part in (shell, field, city):
        part.shade = lambda me, **_: None
for t in range(-120, 121, 8):
    if min(abs(abs(t)-d) for d in (0, TURN+36, TURN+60)) > 6:
        f, a = local(Infield, 60.1, t)
        lights.gates.append((f(.16, 0, 3.3), a, False))
    if t % 16 == 8:
        lights.plaza.append(Infield.at(78, t, .055))
night_mesh = lights.build(city, shell, trees)
objects = [m.build() for m in (shell, field, city, night_mesh)]   # 나무는 랜더스필드의 나무 모형을 함께 쓴다
if not PREVIEW:
    os.makedirs(OUT, exist_ok=True)
    for ob in objects:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
    with open(os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuSuwonSeats.inl"), "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/suwon.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 SuwonFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 빨강, 1 분홍, 2 짙은 빨강, 3 검정, 4 위층 빨강)\n")
        out.write("constexpr int16 SuwonRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\nconstexpr int16 SuwonTrees[][5] = { // x, y, 바닥 높이 (0.1m), 크기 (%), 0 활엽수, 1 메타세쿼이아, 2 소나무, 3 떨기나무, 4 철쭉\n")
        for x, y, z, k, *kind in trees:
            out.write(f"\t{{{round(x)}, {round(y)}, {round(z * 10)}, {round(k * 100)}, {int(is_pine(x, y, z, k, *kind))}}},\n")
        out.write("};\n")
        out.write(f"constexpr double SuwonBoard[] = {{{SB[0] * 100:.0f}, {SB[1] * 100:.0f}, {SB[2] * 100:.0f}, {SB[3]:.2f}}}; // 전광판 가운데 (cm), 보는 방향 (도)\n")
        out.write("constexpr double SuwonLights[][2] = {" + ", ".join(f"{{{x * 100:.0f}, {y * 100:.0f}}}" for x, y in LIGHTS) + "}; // 조명탑 (cm)\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs))

if PREVIEW:
    import mathutils
    kit.COL.update(grass="4C6D30", soil="6A4030", s0="9C2A37", s1="B5626C", s2="6E1E2A", s3="1C1C20", s4="922834", tree="3C6330")
    g, chairs = Mesh("ground"), Mesh("chairs")
    g.quad((-40, -90, 0), (135, -90, 0), (135, 90, 0), (-40, 90, 0), "grass")
    for c, r, z in (((18.44, 0), 29, 0.004), ((0, 0), 4, 0.02), ((18.44, 0), 2.74, 0.03)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if r < 5 or p[0] > abs(p[1]) - 3:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.9, 0, 0.01), (19.4, -17.5, 0.01), (36.9, 0, 0.01), (19.4, 17.5, 0.01), "grass")
    for s in (1, -1):
        g.beam((3, 3 * s, 0.0), (67, 67 * s, 0.0), 0.12, "swline")

    for p, q, n, t in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for k in range(n):
            e = k / max(1, n - 1)
            chairs.box((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e, p[2] + 0.45), (0.42, 0.22, 0.7), yaw, f"s{t}")
    for x, y, z, k, *_ in trees:
        chairs.box((x, y, z + 4.5 * k), (4 * k, 4 * k, 9 * k), x, "tree")
    g.build()
    chairs.build()
    for m in bpy.data.materials:
        if m.name.startswith(("net_", "swclear_")):
            m.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.10
    sc = bpy.context.scene
    sc.render.engine, sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", "CPU", 3, True
    sc.render.use_persistent_data = True
    sc.cycles.max_bounces = 3
    sc.render.resolution_x, sc.render.resolution_y = 1280, 720
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    if not sc.world.node_tree:
        sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.70, 0.9, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 2.5, (0.7, -0.4, 0.2)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.collection.objects.link(sun)
    bpy.context.collection.objects.link(cam)
    sc.camera, cam.data.clip_end = cam, 8000
    for mat in objects[3].data.materials:
        if not mat.name.startswith("nsteel_"):
            node = mat.node_tree.nodes["Principled BSDF"]
            node.inputs["Emission Color"].default_value = mat.diffuse_color
            node.inputs["Emission Strength"].default_value = .8 if mat.name.startswith(("npool", "nwin")) else 3
    for i, ob in enumerate(objects[4:]):              # 나무는 구장 밖에 나란히
        ob.location = (-300 + 9 * i, 0, 0)
    only = os.environ.get("KBU_PREVIEW", "").split()
    P = (-40.0, 0.0, 25.0)                            # 목표 그림을 찍은 자리: 홈 뒤 위층 가운데
    for name, eye, to, lens in (("night",(59,9,8),(125,33,17),52),("main",(59,9,8),(125,33,17),52),("home",(25,-2,4),(-16,0,4),42),("city",(55,15,850),(180,0,0),26),("left",(40,-4,5),(117,-50,10),38),("right",(26,0,6),(100,62,10),30),("photo", P, (85, 0, -7), 18), ("ofdoor", (45, 5, 12), (55, -70, 8), 30), ("low", (-34, 0, 16), (90, 0, 0), 16), ("under", (-44, 0, 22), (100, 0, 20), 11), ("top", (44, 0.1, 350), (45, 0, 0), 29), ("upper", (-62, 2, 28), (60, 0, 8), 16), ("rf", (118, 60, 14), (0, -20, 10), 18), ("lf", (30, 10, 5), (70, -75, 5), 22), ("rfield", (30, -10, 5), (110, 60, 6), 22),
                                ("board", (20, 0, 6), (110, -20, 18), 28), ("cheer", (5, -8, 8), (25, 60, 3), 20), ("cheer3", (5, 8, 8), (40, -60, 3), 20), ("mark", (-30, 0, 14), (-8, 0, 0), 30), ("air", (-170, 90, 170), (60, 0, 0), 26), ("out", (240, -120, 90), (20, 0, 10), 24)):
        if only and name not in only:
            continue
        night = name == "night"
        objects[3].hide_render = not night
        sun.data.energy = .12 if night else 2.5
        sc.world.node_tree.nodes["Background"].inputs[1].default_value = .035 if night else 1
        for mat in bpy.data.materials:
            if mat.name.startswith("swneon_"):
                node = mat.node_tree.nodes["Principled BSDF"]
                node.inputs["Emission Color"].default_value = (.21,.67,1,1)
                node.inputs["Emission Strength"].default_value = 1.5 if night else .25
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, "preview_" + name + ".png")
        bpy.ops.render.render(write_still=True)

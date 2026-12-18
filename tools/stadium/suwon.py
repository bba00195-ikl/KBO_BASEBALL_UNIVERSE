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
import trees as trees_kit
import kit  # noqa: E402
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# 같은 이름의 재질은 구장끼리 함께 쓴다. 이 구장에만 있는 색은 이름에 sw 를 붙인다
kit.COL.update(swkta="E60012", swktb="FFFFFF", dark="1B1E22", swdark="23272B", swblack="15181C", steel="C4C8CA", black="0C0E11", net="20242A", clear="C8D8DC", rail="22282E", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6", window="66737F", dirt="AE7C58",
               swconc="9A968F", swstep="6F716E", swwall="D2D3CF", swbeige="CFC8BA", swpink="D9A3A6", swgreen="B22A35", swrail="3A3F45", swpad="1E2126", swpadb="14161A",
               swroof="F1F0EA", swunder="E9E6DD", swtruss="CFC9BC", swmast="E6E7E4", swred="C21F32", swyellow="E2B43A", sworange="D9692E", swsky="5FB4DC", swnavy="1F2228", swlime="C8102E", swpurple="6B4A9C", swteal="1E8C8A", swscreen="0E1014", swneon="F5E6C8", swroofb="4A4D52", swbrick="9A6450",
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
PAINT_GREEN, PAINT_GRAY, PAINT_YELLOW, PAINT_DARK, PAINT_SLATE = range(5)      # 의자 색: 빨강, 분홍(바랜 빨강), 테이블석 짙은 빨강, 검정(응원지정석·테이블석), 위층 빨강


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
        sheet(shell, c, r, z - (rise if k else deep), r, z, t0, t1, "swstep", "in")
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
                    shell.box((mid[0] - math.cos(o) * 0.58, mid[1] - math.sin(o) * 0.58, z + 0.36), (0.04, n * 0.92, 0.66), o, "swledge")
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
        shell.box(f(d / 2, wing * s, top / 2 - 0.2), (d, 0.25, top + 0.4), a, "swbeige")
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


s_cheer = lambda t: TURN + 14.0 < t < TURN + 42.0           # [공표 2026] 1루 응원지정석: 의자를 빨강에서 검정으로


def paint1(k, t):
    if home_table(t):                                 # [배치도] 1층 피코크 테이블석 / 2층 노브랜드 테이블석(노란 덮개)
        return PAINT_YELLOW                           # [사진·느낌] 홈 뒤 테이블석도 짙은 빨강
    return PAINT_DARK if s_cheer(t) else PAINT_GREEN if abs(t) < TURN + 62 else PAINT_GRAY


stand("내야 1·2층", Infield, R1, D1, N1, Z1, H1, -FULL, FULL, AISLE1, paint1, lambda k, t: hole1(k, t) or (home_table(t) and k % 2 == 0), table=lambda k, t: home_table(t) and k % 2 == 1, desk=lambda k: "swdark" if k < 12 else "swred")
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
    stand("내야필드석 앞줄", Infield, 26.9, 0.80, 4, 0.55, 0.34, lo, hi, AISLE1, lambda k, t: PAINT_GRAY, deep=0.6, rails=False)
    sheet(shell, Infield, 26.6, 0.0, 26.6, 1.5, lo, hi, "swpad", "in")
    sheet(shell, Infield, 26.6, 1.5, 26.9, 1.5, lo, hi, "swpadb", "up")
    rail(shell, Infield, 26.75, 1.5, lo, hi, 0.5, bars=1)
    g = s * NEAR
    both(shell, [Infield.at(24.0, g, 0), Infield.at(29.7, g, 0), Infield.at(29.7, g, 2.4), Infield.at(24.0, g, 1.3)], "swpad")

# --- 홈 뒤 랜더스 라이브존: 짙은 녹색 소파형 의자 [배치도 V1~V6] ---
stand("라이브존", Infield, 24.5, 1.0, 5, 0.55, 0.24, -47, 47, [-31.3, -15.7, 0, 15.7, 31.3], lambda k, t: PAINT_YELLOW, table=lambda k, t: k % 2 == 1, deep=0.6, rails=False, color="swstep")
sheet(shell, Infield, 24.0, 0, 24.0, 1.15, -50, 50, "swpad", "in")
sheet(shell, Infield, 24.0, 1.15, 24.45, 1.15, -50, 50, "swpadb", "up")
sheet(shell, Infield, 24.45, 0, 24.45, 1.15, -50, 50, "swpadb", "out")
for i in range(-10, 11):                              # 담장 쿠션 이음매
    p = Infield.at(23.985, i * 5.0)
    shell.beam((*p[:2], 0.03), (*p[:2], 1.13), 0.035, "swpadb")
for t, word in ((-33, "WIZ PARK"), (-11, "SUWON"), (11, "수원"), (33, "2026 KBO")):
    f, a = local(Infield, 23.95, t, 0.60)
    shell.text(word, f(0, 0), a + math.pi, 0.62, "swmark")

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
    cover, ink = ("swroofb", "swmark") if s > 0 else ("swroofb", "swmark")   # [사진·느낌] 더그아웃 지붕: 얇은 짙은 회색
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

    lo, hi = sorted((s * BOX[0], s * BOX[1]))         # 이마트 프렌들리존: 파울 지역으로 나온 낮은 좌석
    stand("프렌들리존", Infield, 24.5, 0.95, 4, 0.45, 0.22, lo, hi, [s * (BOX[0] + 9.5 * i) for i in range(5)], lambda k, t: PAINT_GREEN, deep=0.5, rails=False, table=lambda k, t: k == 0)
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
stand("4층", Infield, R4, D4, N4, Z4, H4, -TOP_T, TOP_T, AISLE4, lambda k, t: PAINT_DARK if desk4(k, t) else PAINT_SLATE, hole4, table=desk4)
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
for i in range(-13, 14):
    f, a = local(Infield, 50.86, i * 8.6, 16.55)
    if i % 2:
        shell.text(("SUWON", "수원", "WIZ PARK", "2026")[(i // 2) % 4], f(0, 0), a + math.pi, 0.66, "swred")
    else:
        shell.box(f(-0.02, 0), (0.05, 5.0, 0.95), a, ("swblack", "swwall")[(i // 2) % 2])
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
board(shell, "SUWON   WIZ PARK", Infield, 50.7, -TURN - 34, 14.8, 36.0, 1.7, "swblack", "swyellow", 1.2)   # [공표] 3루 쪽 띠 전광판 (화면 내용은 게임과 연결하지 않았다)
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
RIN, ROUT = 38.0, 79.0                               # 앞 끝을 사진보다 7m 내밀었다 [느낌: 목표 그림의 감싸는 지붕]
roof_z = lambda r: 36.0 - (r - RIN) * 0.07                # [사진] 위층 바로 위의 낮은 차양
bays = [TURN * i / 7 for i in range(7)] + [TURN + 70.0 * i / 9 for i in range(10)]
bays = sorted({*bays, *(-t for t in bays)})
RS = [RIN, 46.0, 53.5, 62.0, 70.5, ROUT]
for a, b in zip(bays, bays[1:]):
    for r0, r1 in zip(RS, RS[1:]):
        for i in range(8):
            e0, e1 = i / 8, (i + 1) / 8
            q = [Infield.at(r, a + (b - a) * e, roof_z(r) + 0.25 * math.sin(math.pi * e)) for r, e in ((r0, e0), (r1, e0), (r1, e1), (r0, e1))]
            if r0 == RIN:                             # [사진] 앞쪽 8m 는 덮개 없는 철골 격자: 바닥에 격자 그림자가 진다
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
    shell.beam(Infield.at(79.0, t, roof_z(79) - 0.4), Infield.at(73.7, t, 31.0), 0.22, "swtruss")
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
    f, o = local(Infield, 49.5, t, 31.6)
    shell.box(f(0, 0), (1.1, 1.8, 1.4), o, "swdark")
    shell.beam(f(0, 0, 0.7), f(0, 0, 2.2), 0.08, "swdark")

# --- 바깥벽 [사진 2024-10 외관] ---
cols = [TURN * i / 8 for i in range(8)] + [TURN + 7.0 * i for i in range(11)]
cols = sorted({*cols, *(-t for t in cols)})
for t in cols:
    f, a = local(Infield, 0, t)
    shell.box(f(67.0, 0, 13.2), (1.6, 1.1, 26.4), a, "swbeige")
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
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "swpave", "up")           # 게임이 까는 잔디 판이 벽 밖으로 보이지 않게 덮는다
sheet(shell, Infield, 60.1, 1.0, 60.1, 3.6, -TOP_T, TOP_T, "swglass", "out")
for s in (1, -1):                                     # 분홍 계단 난간벽
    for u in (14.0, 44.0):
        for k in range(12):
            z = 0.4 + 0.75 * k
            f, a = local(Infield, 70.0, s * (TURN + u + 1.7 * k))
            shell.box(f(0, 0, z / 2), (3.6, 1.72, z), a, "swconc")
            shell.box(f(1.9, 0, z + 0.2), (0.3, 1.72, 2.6), a, "swpink")
for t, word, c in ((TURN + 60, "1루 매표소", "swred"), (0, "중앙 출입구", "swnavy"), (-TURN - 60, "3루 출입구", "swred"), (TURN + 36, "1루 GATE", "swgreen"), (-TURN - 36, "3루 GATE", "swgreen")):
    f, a = local(Infield, 69.5, t)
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


WORDS = ("수원", "WIZ PARK", "수원야구장", "2026 KBO", "SUWON", "홈런", "MAGIC", "프로야구")
for i in range(17):                                   # 담장 글자 (실제 광고 대신)
    d = -28.5 + 4.15 * i
    if abs(d) < 2.4 or abs(abs(d) - 22.5) < 1.8 or abs(d) > 41.5:
        continue
    (x, y), n = on_fence(d, 0.17)
    shell.text(WORDS[i % 8], (x, y, WALL_H * 0.52), n, 1.45 if len(WORDS[i % 8]) < 8 else 1.1, "swmark")
for d, w in ((0.0, "120m"), (-43.3, "98m"), (43.3, "98m"), (-22.5, "115m"), (22.5, "115m")):
    (x, y), n = on_fence(d, 0.19)
    shell.text(w, (x, y, WALL_H * 0.5), n, 1.0, "swmark")
for d0, d1, c, w in ((-41.5, -36.2, "swred", "SUWON"), (-36.0, -32.2, "swblack", "WIZ PARK")):   # [사진] 좌익 구석의 긴 LED 광고판
    for i in range(4):
        (x0, y0), n = on_fence(d0 + (d1 - d0) * i / 4, 0.05)
        (x1, y1), _ = on_fence(d0 + (d1 - d0) * (i + 1) / 4, 0.05)
        face(shell, [(x0, y0, 0.55), (x1, y1, 0.55), (x1, y1, 2.35), (x0, y0, 2.35)], c, (-x0, -y0, 0))
    (x, y), n = on_fence((d0 + d1) / 2, 0.24)
    shell.text(w, (x, y, 1.45), n, 1.15, "swmark")
for s in (1, -1):                                     # 폴대 아래 세로 광고판
    x, y = fence_at(45 * s)
    n = math.atan2(-y, -x)
    shell.box((x + 0.12, y + 0.12 * s, 8.6), (0.16, 1.25, 9.5), n, "swred")
    for z in range(0, 27, 3):                         # 굵은 관과 뒤에 붙은 점검 사다리 [사진]
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.42, "swyellow")
    for o in (-0.22, 0.22):
        shell.beam((x + 0.85 + o, y + 0.85 * s - o * s, 3), (x + 0.85 + o, y + 0.85 * s - o * s, 26.5), 0.05, "steel")
    for i in range(47):
        shell.beam((x + 0.63, y + 1.07 * s, 3.2 + 0.5 * i), (x + 1.07, y + 0.63 * s, 3.2 + 0.5 * i), 0.035, "steel")
    for i, ch in enumerate("SUWON"):
        shell.text(ch, (x + math.cos(n) * 0.10 + 0.12, y + math.sin(n) * 0.10 + 0.12 * s, 12.4 - 1.25 * i), n, 1.0, "swmark")

LIGHTS = [Infield.at(66.0, s * (TOP_T + 4.0))[:2] for s in (1, -1)]   # [사진] 1루·3루 관중석 끝 뒤의 조명탑


# --- 외야 관중석 [사진 2025 항공, 홈 뒤 전경] ---
OF0, OFD, OFH, OFZ = 76.6, 0.85, 0.42, 4.6            # 담장(4m) 뒤로 3.9m, 첫 줄은 담장 위로 [사진]
red = lambda k, t: PAINT_GREEN if k < 8 else PAINT_GRAY
LA = [-66.0, -58.0, -50.0, -42.0, -34.0, -26.0, -18.0]
RA = [18.0, 26.0, 34.0, 42.0, 50.0, 58.0, 66.0]
doorsO = [-62.0, -46.0, -30.0, 22.0, 38.0, 54.0]      # [사진] 외야석 가운데쯤의 출입구 (관중석 밑 통로로 나간다)
holeO = lambda k, t: 5 <= k < 9 and any(abs(t - d) * Outfield.speed(OF0 + OFD * 5, t) < 1.75 for d in doorsO)
stand("외야석", Outfield, OF0, OFD, 13, OFZ, OFH, -72.0, -12.5, LA, red, holeO, deep=OFZ)
stand("외야석", Outfield, OF0, OFD, 13, OFZ, OFH, 12.5, 72.0, RA, red, holeO, deep=OFZ)
for d in doorsO:
    portal(Outfield, OF0 + OFD * 5, d, OFZ + OFH * 5, OFD, OFH, 4, "swred")
for t in (-72.0, -12.5, 12.5, 72.0):                  # 관중석 옆벽
    for k in range(13):
        r, z = OF0 + OFD * k, OFZ + OFH * k
        both(shell, [Outfield.at(r, t, 0), Outfield.at(r + OFD, t, 0), Outfield.at(r + OFD, t, z + 1.0), Outfield.at(r, t, z + 1.0)], "swbeige")
    for k in range(13):
        shell.beam(Outfield.at(OF0 + OFD * k, t, OFZ + OFH * k + 1.02), Outfield.at(OF0 + OFD * (k + 1), t, OFZ + OFH * k + 1.02), 0.16, "swcurb")
for t0, t1 in ((-72.0, -12.5), (12.5, 72.0)):
    rail(shell, Outfield, OF0 - 0.1, OFZ, t0, t1, 0.95, every=2.0)
    sheet(shell, Outfield, 72.85, 0.04, OF0, 0.04, t0, t1, "swstep", "up")
    sheet(shell, Outfield, OF0 - 0.16, OFZ - 1.0, OF0 - 0.16, OFZ + 0.05, t0, t1, "swred", "in")   # 관중석 앞의 붉은 띠
    sheet(shell, Outfield, OF0 - 0.2, 0, OF0 - 0.2, OFZ - 1.0, t0, t1, "swconc", "in")
    for i in range(int(abs(t1 - t0) / 7)):
        board(shell, ("수원", "SUWON", "WIZ PARK", "2026 KBO")[i % 4], Outfield, OF0 - 0.22, t0 + 3.5 + 7 * i, OFZ - 0.5, 5.6, 0.8, "swred", size=0.6)
OT = OFZ + OFH * 12                                   # 마지막 줄 높이 9.6m
OR = OF0 + OFD * 13                                   # 87.65
sheet(shell, Outfield, OR, OT, OR + 3.0, OT, -72.0, 72.0, "swconc", "up")      # 뒤 통로
sheet(shell, Outfield, OR + 3.0, 0, OR + 3.0, OT + 1.1, -72.0, -12.5, "swbeige", "out")
rail(shell, Outfield, OR + 2.9, OT, -72.0, -12.5, 1.1)

# 우익: 잔디 자유석 (2025년 인조잔디, 계단식) 과 그 위 외야 응원석 2층 [공표·사진]
grade = lambda r: OT + 0.4 + (r - OR - 3.0) * 0.34
for k in range(8):                                    # 계단식 잔디 단
    r0, r1 = OR + 3.0 + 2.2 * k, OR + 3.0 + 2.2 * (k + 1)
    sheet(shell, Outfield, r0, grade(r0) + 0.25 * k, r1, grade(r0) + 0.25 * k, 12.5, 60.0, "swlawn", "up")
    sheet(shell, Outfield, r0, grade(r0) + 0.25 * k - 0.75, r0, grade(r0) + 0.25 * k, 12.5, 60.0, "swstep", "in")
LZ = grade(OR + 3.0 + 17.6) + 1.75                    # 잔디석 뒤 끝 높이
for t in (12.5, 60.0):
    both(shell, [Outfield.at(OR, t, 0), Outfield.at(OR + 20.6, t, 0), Outfield.at(OR + 20.6, t, LZ + 1.0), Outfield.at(OR, t, OT + 1.0)], "swbeige")
sheet(shell, Outfield, OR + 20.6, 0, OR + 20.6, LZ + 1.0, 12.5, 60.0, "swbeige", "out")
U0, UZ = OR + 6.0, LZ + 3.2                           # 응원석 2층: 잔디석 뒤쪽 위로 얹힌 데크 [사진: 청록 띠, 검은 의자]
stand("외야 응원석", Outfield, OR + 20.6, 0.85, 10, UZ, 0.46, 18.0, 58.0, [28.0, 38.0, 48.0], lambda k, t: PAINT_DARK)
sheet(shell, Outfield, OR + 20.3, UZ - 1.6, OR + 20.3, UZ + 0.1, 18.0, 58.0, "swteal", "in")
sheet(shell, Outfield, OR + 20.6, UZ - 1.6, OR + 29.1, UZ + 4.0, 18.0, 58.0, "swstep", "down")
for t in (18.0, 58.0):
    for k in range(10):
        r, z = OR + 20.6 + 0.85 * k, UZ + 0.46 * k
        both(shell, [Outfield.at(r, t, UZ - 1.6), Outfield.at(r + 0.85, t, UZ - 1.6), Outfield.at(r + 0.85, t, z + 1.0), Outfield.at(r, t, z + 1.0)], "swteal")
for t in (20.0, 30.0, 40.0, 50.0, 56.0):
    shell.beam(Outfield.at(OR + 21.5, t, 0), Outfield.at(OR + 21.5, t, UZ - 1.6), 0.6, "swconc")
    shell.beam(Outfield.at(OR + 28.0, t, 0), Outfield.at(OR + 28.0, t, UZ + 3.0), 0.6, "swconc")
rail(shell, Outfield, OR + 20.45, UZ + 0.1, 18.0, 58.0, 1.0)
for i in range(4):
    board(shell, ("WIZ PARK", "수원", "SUWON", "2026")[i], Outfield, OR + 20.2, 22.5 + 10 * i, UZ - 0.8, 7.0, 1.1, "swteal", size=0.8)

# 좌익 뒤: 테이블석과 캠핑존이 있는 단 [배치도: 외야 테이블석 501~505]
TZ = OT + 1.2
slab(shell, Outfield, OR + 3.0, OR + 14.0, 0, TZ, -72.0, -32.0, "swconc", "swwood")
for i in range(26):
    f, a = local(Outfield, OR + 6.5, -70.0 + 1.45 * i, TZ)
    shell.box(f(0, 0, 0.74), (0.8, 1.2, 0.06), a, "swwood")
    shell.box(f(0, 0, 0.36), (0.12, 0.12, 0.72), a, "swdark")
    for w2 in (-0.4, 0.4):
        runs.append((f(0.85, w2), f(0.85, w2), 1, PAINT_DARK))
    seat_count["외야 테이블석"] = seat_count.get("외야 테이블석", 0) + 2
for i in range(9):                                    # 캠핑존 천막
    f, a = local(Outfield, OR + 11.0, -69.0 + 4.3 * i, TZ)
    c = ("swtenta", "swtentb", "swtentc")[i % 3]
    both(shell, [f(-1.4, -1.8, 2.4), f(-1.4, 1.8, 2.4), f(1.4, 1.8, 2.0), f(1.4, -1.8, 2.0)], c)
    for o in (-1.7, 1.7):
        for d in (-1.3, 1.3):
            shell.beam(f(d, o, 0), f(d, o, 2.2), 0.06, "swrdmast")
rail(shell, Outfield, OR + 3.1, TZ, -72.0, -32.0, 1.0)
sheet(shell, Outfield, OR + 14.0, 0, OR + 14.0, TZ + 1.0, -72.0, -32.0, "swbeige", "out")

# 배터스아이와 가운데 [사진: 검은 벽, 그 뒤 낮은 건물]
sheet(shell, Outfield, 73.6, OFZ - 0.6, 88.0, OFZ + 2.0, -12.5, 12.5, "swpadb", "up")
for s in (1, -1):
    both(shell, [Outfield.at(72.9, 12.5 * s, 0), Outfield.at(90, 12.5 * s, 0), Outfield.at(90, 12.5 * s, 11.0), Outfield.at(72.9, 12.5 * s, 4.6)], "swpadb")
sheet(shell, Outfield, 88.5, 0, 88.5, 12.0, -12.5, 12.5, "swpadb", "in")

# --- 전광판 [사진 홈 뒤 전경: 우중간, 공표 28 x 9m] 과 위의 화성 성곽 장식 [2026년] ---
BA, BR, BW, BH, BZ = 8.0, 91.0, 28.0, 9.0, 12.5
bx, by, _ = Outfield.at(BR, BA)
byaw = math.atan2(-by, -bx)                           # 홈을 본다
bf = lambda f, o, z: (bx + math.cos(byaw) * f - math.sin(byaw) * o, by + math.sin(byaw) * f + math.cos(byaw) * o, z)
shell.box(bf(-1.0, 0, BZ + BH / 2), (1.6, BW + 1.2, BH + 1.2), byaw, "swblack")
shell.box(bf(-0.15, 0, BZ + BH / 2), (0.1, BW, BH), byaw, "swscreen")
for o in (-BW / 2 + 3, -BW / 6, BW / 6, BW / 2 - 3):  # 받침 기둥
    shell.beam(bf(-1.6, o, 0), bf(-1.6, o, BZ), 0.9, "swconc")
shell.box(bf(-1.2, 0, BZ - 1.4), (2.0, BW + 1.2, 2.6), byaw, "swred")
shell.text("SUWON  WIZ PARK", bf(0.02, 0, BZ - 1.4), byaw, 1.5, "swmark")
for k in range(9):                                    # 성가퀴 모양 장식 (네온 띠)
    o = -BW / 2 + 1.5 + (BW - 3) * k / 8
    shell.box(bf(-1.0, o, BZ + BH + 1.0), (0.8, 1.6, 1.6), byaw, "swwall")
    shell.box(bf(-0.55, o, BZ + BH + 1.0), (0.05, 1.4, 0.18), byaw, "swneon")
shell.box(bf(-1.0, 0, BZ + BH + 0.4), (1.0, BW + 1.2, 0.5), byaw, "swwall")
for (o, z0, z1) in ((-8.0, BZ + BH + 1.8, BZ + BH + 4.6), (8.0, BZ + BH + 1.8, BZ + BH + 4.6)):   # 문루 둘
    shell.box(bf(-1.0, o, (z0 + z1) / 2), (2.4, 5.0, z1 - z0), byaw, "swwall")
    face(shell, [bf(-2.6, o - 3.2, z1), bf(-2.6, o + 3.2, z1), bf(-1.0, o + 2.6, z1 + 1.6), bf(-1.0, o - 2.6, z1 + 1.6)], "swroofb", UP)
    face(shell, [bf(0.6, o + 3.2, z1), bf(0.6, o - 3.2, z1), bf(-1.0, o - 2.6, z1 + 1.6), bf(-1.0, o + 2.6, z1 + 1.6)], "swroofb", UP)
    shell.box(bf(-0.55, o, z1 - 0.3), (0.05, 4.4, 0.15), byaw, "swneon")
SB = (bx, by, BZ + BH / 2, math.degrees(byaw))
# 작은 AI 전광판 8 x 8m [공표 2025]
ax, ay, _ = Outfield.at(92.0, -40.0)
shell.box((ax, ay, 14.0), (1.2, 8.0, 8.0), math.atan2(-ay, -ax), "swblack")
shell.beam((ax, ay, 0), (ax, ay, 10.0), 0.9, "swconc")

# --- 조명탑: 가는 둥근 기둥 위의 네모난 등판 [사진] ---
POLES = [(-62.0, 93.0), (-28.0, 101.0), (28.0, 101.0), (62.0, 93.0)]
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


def home_mark(x, y, high, z):
    """홈 뒤 잔디의 구단 마크. 홈 뒤 관중석에서 바로 읽힌다. 윤곽은 그림의 화소 좌표"""
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    k = high / 192
    for n, (color, pts) in enumerate(json.load(open(MARK, encoding="utf-8"))):
        pts = [(x - (v - 152.5) * k, y + (u - 299.25) * k, z + 0.0015 * n) for u, v in pts]
        for tri in tessellate_polygon([[Vector(p) for p in pts]]):
            a, b, c = (pts[i] for i in tri)
            face(field, [a, b, c, tuple((u + w) / 2 for u, w in zip(a, c))], color, UP)


if os.path.exists(MARK):                              # [사진] 포수 뒤 잔디의 구단 글자: 홈 뒤 관중석에서 바로 읽힌다
    for body, color, size, x, y in json.load(open(MARK, encoding="utf-8")):
        field.flat(body, (x, y, 0.0135), math.pi / 2, size, color)


# --- 주변 [사진·지도 어림]: 북쪽(홈 뒤) 홈플러스와 경수대로, 외야 너머 아파트 단지, 3루 쪽 뒤 수원종합운동장 ---
for i in range(36):                                   # 바닥
    a0, a1 = math.tau * i / 36, math.tau * (i + 1) / 36
    p = lambda a, r, z: (40 + r * math.cos(a), r * math.sin(a), z)
    for r0, r1, c, z in ((88, 150, "swpave", 0.05), (150, 3200, "swcity", 0.03)):
        face(city, [p(a0, r0, z), p(a0, r1, z), p(a1, r1, z), p(a1, r0, z)], c, UP)
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "swpave", "up")


def block(pts, h, color, storey=3.0):
    """평면 모양 그대로 세운 건물: 층마다 창 띠"""
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    area = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])) / 2
    if area < 0:
        pts = pts[::-1]
    for p, q in zip(pts, pts[1:] + pts[:1]):
        n = math.dist(p, q)
        o = ((q[1] - p[1]) / n, -(q[0] - p[0]) / n, 0)
        face(city, [(*p, 0), (*q, 0), (*q, h), (*p, h)], color, o)
        if n > 5:                                     # 세대마다 창 둘과 베란다 난간 띠, 가운데 계단실은 창 없이 [사진: 한국 아파트]
            m = max(1, int(n / 4.2))
            at = lambda e, d: (p[0] * (1 - e) + q[0] * e + o[0] * d, p[1] * (1 - e) + q[1] * e + o[1] * d)
            for k in range(1, int(h / storey)):
                z = storey * k
                for j in range(m):                    # 세대마다 1.2m 나온 베란다 난간 (계단실은 빼고)
                    if m > 2 and j == m // 2:
                        continue
                    e0, e1 = (j + 0.04) / m, (j + 0.96) / m
                    face(city, [(*at(e0, 1.2), z - 0.1), (*at(e1, 1.2), z - 0.1), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "swwall", o)
                    face(city, [(*at(e0, 0.0), z + 1.0), (*at(e1, 0.0), z + 1.0), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "swwall", (0, 0, 1))
                for j in range(m):
                    if m > 2 and j == m // 2:
                        continue
                    e0, e1 = (j + 0.12) / m, (j + 0.88) / m
                    face(city, [(*at(e0, 0.06), z + 0.6), (*at(e1, 0.06), z + 0.6), (*at(e1, 0.06), z + 2.2), (*at(e0, 0.06), z + 2.2)], "swglass", o)
    for tri in tessellate_polygon([[Vector((*p, h)) for p in pts]]):
        a, b, c = ((*pts[i], h) for i in tri)
        face(city, [a, b, c, tuple((a[i] + c[i]) / 2 for i in range(3))], "swcurb", UP)


def slab_block(x, y, w, l, h, yaw, color, storey=2.9):
    c, q = math.cos(yaw), math.sin(yaw)
    block([(x + c * u * w / 2 - q * v * l / 2, y + q * u * w / 2 + c * v * l / 2) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], h, color, storey)
    if h > 30:                                        # 옥상 기계실과 이름 띠
        city.box((x, y, h + 2.0), (w * 0.6, l * 0.25, 4.0), yaw, color)


apt = random.Random(17)
for cx, cy, n, h0, h1, d in ((330, 250, 6, 85, 110, 34), (420, 120, 8, 60, 85, 36), (300, 380, 5, 70, 95, 36), (520, -60, 10, 45, 70, 40), (420, -260, 8, 40, 60, 40), (250, -330, 6, 35, 55, 36)):   # [사진] 우중간 뒤의 높은 단지, 가운데와 좌익 뒤의 중층 단지
    for k in range(n):
        x, y = cx + (k % 3) * d * 1.6 + apt.uniform(-6, 6), cy + (k // 3) * d * 1.1 + apt.uniform(-8, 8)
        slab_block(x, y, 17, 24, apt.uniform(h0, h1), math.radians(apt.choice((8, 12, 98))), apt.choice(("swapt", "swaptd", "swaptb", "swaptc")))
for _ in range(70):                                   # 먼 시가지
    a, d = math.radians(apt.uniform(-80, 80)), apt.uniform(650, 2200)
    slab_block(d * math.cos(a), d * math.sin(a), 15, apt.uniform(30, 60), apt.uniform(35, 90), a + apt.uniform(-0.4, 0.4), apt.choice(("swapt", "swaptd", "swaptb", "swaptc")))
for _ in range(320):
    a, d = math.radians(apt.uniform(-100, 100)), apt.uniform(260, 1800)
    x, y = d * math.cos(a), d * math.sin(a)
    if math.hypot(x - 40, y) < 170 or (x < 200 and y < -150 and x > -60):
        continue
    h = apt.uniform(8, 24)
    slab_block(x, y, apt.uniform(14, 30), apt.uniform(14, 40), h, a, apt.choice(("swwall", "swapt", "swaptb", "swaptc", "swbrick")), 3.6)   # [느낌] 낮은 건물도 층마다 창
# 홈 뒤: 홈플러스 북수원점 (붉은 간판) 과 경수대로 [사진]
slab_block(-150, 40, 60, 120, 22, 0.1, "swwall", 4.5)
city.box((-119.5, 40, 18.0), (0.4, 30, 4.0), 0.1, "swred")
city.text("HOME MART", (-119.2, 40, 18.0), 0.1, 2.4, "swmark")
for o in (-1, 1):
    city.box((-105 + o * 9, 0, 0.09), (16, 1600, 0.04), 0.1, "swroad")
# 3루 쪽 뒤: 수원종합운동장 주경기장 [사진: 낮고 긴 지붕]
SX, SY = 140.0, -300.0
for i in range(64):
    a0, a1 = math.tau * i / 64, math.tau * (i + 1) / 64
    e = lambda a, r, z: (SX + r * 1.25 * math.cos(a), SY + r * math.sin(a), z)
    face(city, [e(a0, 95, 0), e(a1, 95, 0), e(a1, 95, 18), e(a0, 95, 18)], "swstad", (math.cos(a0), math.sin(a0), 0))
    face(city, [e(a0, 95, 18), e(a1, 95, 18), e(a1, 70, 26), e(a0, 70, 26)], "swroofb", (math.cos(a0), math.sin(a0), 2))
    if i % 2 == 0:
        city.beam(e(a0, 96, 0), e(a0, 96, 18), 0.8, "swconc")
# 둘레 나무 [사진: 구장 바깥을 따라 활엽수, 외야 뒤에 소나무]
for i in range(260):
    b, q = rnd.uniform(-math.pi, math.pi), rnd.uniform(128, 175)
    x, y = 40 + q * math.cos(b), q * math.sin(b)
    if -2.2 < b < 2.2 or rnd.random() < 0.4:
        trees.append((x, y, 0.0, rnd.uniform(0.9, 1.5), rnd.choice((0, 0, 2))))
for _ in range(600):
    x, y = rnd.uniform(-400, 900), rnd.uniform(-900, 900)
    if math.hypot(x - 40, y) > 180 and math.hypot(x - SX, (y - SY)) > 140 and rnd.random() < 0.5:
        trees.append((x, y, 0.0, rnd.uniform(0.8, 1.4), rnd.choice((0, 0, 0, 2))))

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
    shell.shade = lambda me, **_: None
objects = [m.build() for m in (shell, field, city)]   # 나무는 랜더스필드의 나무 모형을 함께 쓴다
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
        g.beam((67.2, 67.2 * s, 0), (67.2, 67.2 * s, 28), 0.5, "swyellow")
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
    sc.render.engine, sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", "CPU", 12, False
    sc.render.resolution_x, sc.render.resolution_y = 1280, 853
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    sc.world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.70, 0.9, 1)
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.rotation_euler = 2.5, (0.7, -0.4, 0.2)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.collection.objects.link(sun)
    bpy.context.collection.objects.link(cam)
    sc.camera, cam.data.clip_end = cam, 8000
    for i, ob in enumerate(objects[3:]):              # 나무는 구장 밖에 나란히
        ob.location = (-300 + 9 * i, 0, 0)
    only = os.environ.get("KBU_PREVIEW", "").split()
    P = (-46.0, 0.0, 24.0)                            # 목표 그림을 찍은 자리: 홈 뒤 위층 가운데
    for name, eye, to, lens in (("photo", P, (100, 0, 2), 14), ("ofdoor", (45, 5, 12), (55, -70, 8), 30), ("low", (-34, 0, 16), (90, 0, 0), 16), ("under", (-44, 0, 22), (100, 0, 20), 11), ("top", (50, 0.1, 330), (51, 0, 0), 32), ("upper", (-62, 2, 28), (60, 0, 8), 16), ("rf", (118, 60, 14), (0, -20, 10), 18), ("lf", (30, 10, 5), (70, -75, 5), 22), ("rfield", (30, -10, 5), (110, 60, 6), 22),
                                ("board", (20, 0, 6), (110, -20, 18), 28), ("cheer", (5, -8, 8), (25, 60, 3), 20), ("cheer3", (5, 8, 8), (40, -60, 3), 20), ("mark", (-30, 0, 14), (-8, 0, 0), 30), ("air", (-170, 90, 170), (60, 0, 0), 26), ("out", (240, -120, 90), (20, 0, 10), 24)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)

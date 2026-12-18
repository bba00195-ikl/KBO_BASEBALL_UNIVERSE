"""고척스카이돔(2026년) 모형 생성. 근거와 추정값 구분은 docs/26_GOCHEOK_SKY_DOME.md. 도구와 만드는 방법은 landers.py 를 이어받았다.

  blender -b --factory-startup --python tools/stadium/gocheok.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [공표] 구단·시설공단 자료, [배치도] 서울시설공단 2026 좌석배치도(홈에서 폴까지 99m 로 축척을 맞춤),
          [사진] 2017·2019년 전경 두 장에 카메라를 맞춰 잰 값(오차 1~2m), [느낌] 사용자가 준 목표 그림, [어림] 공개 자료 없음
"""
import json
import math
import os
import random
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# 같은 이름의 재질은 구장끼리 함께 쓴다. 이 구장에만 있는 색은 이름에 gc 를 붙인다
kit.COL.update(steel="C4C8CA", net="20242A", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6",
               gcconc="7E7D78", gcstep="6C6D6A", gcwall="C3C2BC", gcbeige="C9C5B9", gcblack="14161A", gcdark="2A2D31", gcledge="55595B", gcglass="5D6B75", gcclub="6E4232", gcroom="8E7F68",
               gcrail="7F8B93", gctruss="616A6C", gctrussb="879092", gcplate="737B7D", gcyellow="E2B42A", gcred="8A1F3D", gcburg="7A1B3A", gcnavy="1E2C4E", gcpad="1A3355", gcpadb="101F36", gcmark="ECECE8", gcblue="24489A",
               gcmem="E6D8C0", gcmemb="D5C6AC", gcmemc="C2B196", gcstair="A8A69F", gcpadc="0A1524", gcseam="7C6C56", gcwin="1B1F22", gcmull="7C8382", gcslit="F6EFE0", gcroof="50514D", gcroofb="454643", gclouver="5F605B", gclouverb="4C4E4B", gcslat="8A8C86", gcgap="C9CCC2", gcskin="C3C7CA",
               gclamp="F2F5FF", gcboard="8E1C46", gcboardb="6A1234", gcboardt="FFFFFF", gctrack="8C2F43", gcline="ECEAE2", gcgrassa="476430", gcgrassb="537139", gcgrassm="4D6A34", gcrake="85482D", gcwear="7D452C", gcdry="925438", gcscreen="0F1116", gcled="F3D9A0",
               gcmarka="5A0016", gcmarkb="EC008C", gcmarkc="FFFFFF", gcmarkd="CFD1D3")

runs, seat_count = [], {}
pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_gocheok")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100


def fence_at(deg, off=0.0):
    for (a, p), (b, q) in zip(FENCE, FENCE[1:]):
        if deg <= b + 1e-9 or b == FENCE[-1][0]:
            r = p + (q - p) * (deg - a) / (b - a) + off
            return r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))


outfield = [fence_at(-45 + 90 * i / 96) for i in range(97)]

# --- 도구 ---
TEAL, DEEP, CLUB = range(3)                           # 의자 색: 청록, 짙은 청록(앞 블록), 홈 뒤 클럽석의 짙은 갈색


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
ROUND = {c: "gcrd" + c.removeprefix("gc") for c in ("steel", "gcrail", "gctruss", "gctrussb", "gcyellow")}     # 둥근 관으로 만드는 기둥과 난간의 색
kit.COL.update({v: kit.COL[k] for k, v in ROUND.items()})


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


shell, field, city = Round("SM_Gocheok_Shell"), Round("SM_Gocheok_Field"), Round("SM_Gocheok_City")
CX, TURN = 8.8, 55.0                                  # [배치도] 내야 관중석: 홈 뒤 원호와, 파울 라인보다 10도 안으로 굽은 곧은 날개
PIVOT_R, STRAIGHT, FAN = 24.0, 90.0, 0.0
END = FULL = TURN + STRAIGHT
OX, FR = 48.9, 73.1                                   # 외야 담장 원호의 가운데와 반지름 (99·122·99m 를 지나는 원)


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


def rail(m, c, r, z, t0, t1, h=1.0, color="gcrail", every=2.4, bars=2, thick=0.055):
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
        if h > 0.4:                                   # 바닥 고정판
            m.box(c.at(r, a, z + 0.015), (0.16, 0.16, 0.03), c.out(a), "gcledge")


def local(c, r, t, z=0.0):
    """(바깥, 옆, 위)"""
    p, a = c.at(r, t), c.out(t)
    return (lambda o, s, h=0.0: (p[0] + math.cos(a) * o - math.sin(a) * s, p[1] + math.sin(a) * o + math.cos(a) * s, z + h)), a


def stand(key, c, r0, depth, rows, z0, rise, t0, t1, aisles, paint, hole=lambda k, t: False, seat=0.66, table=lambda k, t: False, deep=0.0, rails=True, color="gcconc", desk=lambda k: "gcledge", clip=None):
    """계단식 관중석. 통로(aisles), 출입구 자리(hole), 탁자 줄(table)"""
    span = (t0, t1)
    for k in range(rows):
        t0, t1 = clip(k) if clip else span
        r, z = r0 + depth * k, z0 + rise * k
        sheet(shell, c, r, z, r + depth, z, t0, t1, color, "up")
        sheet(shell, c, r, z - (rise if k else deep), r, z, t0, t1, "gcstep", "in")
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
                    shell.box((mid[0] - math.cos(o) * 0.58, mid[1] - math.sin(o) * 0.58, z + 0.36), (0.04, n * 0.92, 0.66), o, "gcnavy")
                chunk = []
            if t >= t1:
                break
            if ok:
                chunk.append(c.at(rr, t, z))
                kind = p
            t += (0.50 if not table(k, t) else 0.62) / sp
    for a in aisles:
        if not span[0] < a < span[1]:
            continue
        line = []
        for k in range(rows):
            if hole(k, a) or clip and not clip(k)[0] < a < clip(k)[1]:
                line.append(None)
                continue
            f, o = local(c, r0 + depth * k, a, z0 + rise * k)
            if k + 1 < rows:
                shell.box(f(depth * 0.76, 0, rise / 4), (depth * 0.48, 1.1, rise / 2), o, "gcstair")
            shell.box(f(depth * 0.5, 0, 0.004), (depth, 1.1, 0.008), o, "gcstair")
            shell.box(f(0.05, 0, 0.009), (0.06, 1.1, 0.008), o, "stripe")
            line.append(f(depth * 0.3, 0))
        if rails:
            for i in range(1, len(line) - 2, 3):
                p, q = line[i], line[min(i + 2, len(line) - 1)]
                if p and q:
                    lift = lambda v: (v[0], v[1], v[2] + 0.95)
                    shell.beam(p, lift(p), 0.05, "gcrail")
                    shell.beam(q, lift(q), 0.05, "gcrail")
                    shell.beam(lift(p), lift(q), 0.05, "gcrail")


def portal(c, r, t, z, depth, rise, n, sign, wing=1.3):
    """관중석에 파인 출입구: 옆벽, 기울어진 덮개 간판, 어두운 문"""
    f, a = local(c, r, t, z)
    d, top = depth * n, rise * n + 1.0
    for s in (-1, 1):
        shell.box(f(d / 2, wing * s, top / 2 - 0.2), (d, 0.25, top + 0.4), a, "gcbeige")
        shell.beam(f(0.1, (wing + 0.3) * s, 1.0), f(d, (wing + 0.3) * s, top + 0.6), 0.055, "gcrail")
    shell.box(f(d * 0.72, 0, top / 2), (0.2, 2 * wing, top), a, "gcblack")
    shell.box(f(d * 0.70, 0, top - 0.55), (0.06, 0.9, 0.28), a, "exit")
    both(shell, [f(0.5, -wing - 0.15, top - 0.15), f(0.5, wing + 0.15, top - 0.15), f(d + 0.2, wing + 0.15, top + 0.95), f(d + 0.2, -wing - 0.15, top + 0.95)], sign)


def board(m, body, c, r, t, z, w, h, color, ink="gcmark", size=None):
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

roof = Round("SM_Gocheok_City")                       # 지붕과 바깥벽: 조명의 그림자를 드리우지 않게 따로 둔다


class Deck:
    """위층: 가운데가 (30, 0) 인 원. t: 0 홈 뒤, + 1루 쪽 [배치도]"""
    @staticmethod
    def at(R, t, z=0.0):
        a = math.radians(180 - t)
        return 30 + R * math.cos(a), R * math.sin(a), z

    @staticmethod
    def out(t):
        return math.radians(180 - t)

    @staticmethod
    def speed(R, t):
        return math.radians(R)

    @staticmethod
    def cuts(t0, t1):
        return sorted({t0, t1} | {2.5 * i for i in range(-40, 41) if t0 < 2.5 * i < t1})


# 바깥벽의 평면: (45, 0) 에서 본 각(0 중견수)과 거리 [배치도의 회색 테두리]
PLAN = [(0, 128.0), (11.6, 126.5), (21.9, 122.5), (29.4, 117.5), (36, 105.5), (42.4, 96.5), (58.6, 89.0), (71.3, 85.5), (90, 84.5), (102, 97.5), (118, 103.5), (136, 113.0), (152, 124.5), (166, 128.5), (180, 129.0)]


def plan(p):
    p = abs((p + 180) % 360 - 180)
    for (a, r), (b, q) in zip(PLAN, PLAN[1:]):
        if p <= b:
            return r + (q - r) * (p - a) / (b - a)
    return PLAN[-1][1]


def inside(x, y, off):
    return math.hypot(x - 45, y) < plan(math.degrees(math.atan2(y, x - 45))) - off


class Wall:
    """R: 바깥벽에서 안쪽(-)으로 들어온 거리, t: (45, 0) 에서 본 각"""
    @staticmethod
    def at(R, t, z=0.0):
        a, r = math.radians(t), plan(t) + R
        return 45 + r * math.cos(a), r * math.sin(a), z

    @staticmethod
    def out(t):
        (x0, y0, _), (x1, y1, _) = Wall.at(0, t - 1), Wall.at(0, t + 1)
        return math.atan2(-(x1 - x0), y1 - y0)

    @staticmethod
    def speed(R, t):
        return math.dist(Wall.at(R, t - 0.5), Wall.at(R, t + 0.5))


def wall_top(t):
    t = abs((t + 180) % 360 - 180)
    e = min(1.0, max(0.0, (t - 60) / 50))
    return 35.0 + 8.0 * e * e * (3 - 2 * e)


# --- 홈 뒤 클럽석(D 블록), 1층, 2층 [배치도] ---
stand("클럽석", Infield, 24.0, 0.95, 5, 0.55, 0.26, -57, 57, [-31.3, -10.5, 10.5, 31.3], lambda k, t: CLUB, deep=0.6, rails=False, color="gcclub")
sheet(shell, Infield, 28.75, 1.2, 28.75, 2.05, -57, 57, "gcbeige", "in")        # 클럽석 뒤의 낮은 벽과 가로 살 난간 [사진 2017]
sheet(shell, Infield, 28.75, 2.05, 29.1, 2.05, -57, 57, "gcbeige", "up")
rail(shell, Infield, 28.95, 2.05, -57, 57, 1.0, bars=5, thick=0.045, every=2.0)
rail(shell, Infield, 28.95, 3.02, -57, 57, 0.06, bars=1, thick=0.085)
sheet(shell, Infield, 23.5, 0, 23.5, 1.10, -58.5, 58.5, "gcpad", "in")
sheet(shell, Infield, 23.5, 1.10, 23.95, 1.10, -58.5, 58.5, "gcpadb", "up")
sheet(shell, Infield, 23.95, 0, 23.95, 1.10, -58.5, 58.5, "gcpadb", "out")
for i in range(-10, 11):                              # 담장 쿠션 이음매
    p = Infield.at(23.485, i * 5.0)
    shell.beam((*p[:2], 0.03), (*p[:2], 1.08), 0.035, "gcpadb")
for t, word in ((-33, "SEOUL"), (-11, "GOCHEOK"), (11, "SKY DOME"), (33, "2026 KBO")):
    f, a = local(Infield, 23.45, t, 0.58)
    shell.text(word, f(0, 0), a + math.pi, 0.58, "gcmark")


def edge(r):
    """날개 끝: 바깥벽을 따라 비스듬히 잘린다 [배치도]"""
    return TURN + min(STRAIGHT, (82.6 - 0.727 * r) / 0.705)


half = [5.2 + 10.4 * i for i in range(5)] + [TURN + 4.0 + 9.2 * i for i in range(10)]
AISLE1 = sorted([*half, *(-t for t in half)])
R1, D1, N1, Z1, H1 = 29.2, 0.82, 9, 1.95, 0.33        # 1층 (T·100번대)
R2, D2, N2, Z2, H2 = 38.2, 0.82, 17, 5.75, 0.42       # 2층 (200번대)
table1 = lambda t: abs(t) < TURN + 24                 # 테이블석: 홈 뒤와 더그아웃 위
NEARB = TURN + 25.0                                   # 여기까지는 2층 뒤가 스카이박스
stand("1층", Infield, R1, D1, N1, Z1, H1, -END, END, AISLE1, lambda k, t: DEEP if table1(t) else TEAL, lambda k, t: abs(t) > 60 and table1(t) and k % 2 == 1, table=lambda k, t: abs(t) > 60 and table1(t) and k % 2 == 0, deep=0.3,
      clip=lambda k: (-edge(R1 + D1 * k), edge(R1 + D1 * k)))
Z15, RW = Z1 + H1 * (N1 - 1), R1 + D1 * N1            # 1층과 2층 사이의 가로 통로
sheet(shell, Infield, RW, Z15, R2, Z15, -edge(RW), edge(RW), "gcstep", "up")
rail(shell, Infield, R2 - 0.08, Z2 - H2, -edge(R2), edge(R2), 1.05)
doors2 = [(a + b) / 2 for a, b in zip(half[:13:2], half[1:13:2])]
doors2 = sorted([*doors2, *(-t for t in doors2)])
hole2 = lambda k, t: k < 4 and any(abs(t - d) * Infield.speed(40, t) < 1.7 for d in doors2)
stand("2층", Infield, R2, D2, 9, Z2, H2, -END, END, AISLE1, lambda k, t: DEEP if table1(t) else TEAL, hole2, table=lambda k, t: table1(t) and k % 3 == 0, deep=Z2 - Z15,
      clip=lambda k: (-edge(R2 + D2 * k), edge(R2 + D2 * k)))
for i, d in enumerate(doors2):
    portal(Infield, R2 + 0.02, d, Z2, D2, H2, 4, "gcdark")
    f, a = local(Infield, R2, d, Z2 + H2 * 4 + 1.15)  # 구역 번호
    shell.box(f(0.9, 0), (0.06, 1.7, 0.6), a, "gcnavy")
    shell.text(str(201 + i), f(0.85, 0), a + math.pi, 0.45, "gcmark")
R2B, Z2B = R2 + D2 * 9, Z2 + H2 * 9                   # 45.6, 9.5
RB, ZB = R2 + D2 * N2, Z2 + H2 * (N2 - 1)
for s in (1, -1):                                     # 날개 쪽 2층은 뒤로 더 깊다
    sgn = lambda a, b, s=s: tuple(sorted((s * a, s * b)))
    stand("2층", Infield, R2B, D2, N2 - 9, Z2B, H2, *sgn(NEARB, END), AISLE1, lambda k, t: TEAL, deep=H2, clip=lambda k: sgn(NEARB, edge(R2B + D2 * k)))
    sheet(shell, Infield, RB, ZB, RB + 14.0, ZB, *sgn(NEARB, edge(RB)), "gcconc", "up")
    rail(shell, Infield, RB + 0.1, ZB, *sgn(NEARB, edge(RB)), 1.1)
    for k in range(N2 - 9):                           # 스카이박스와 만나는 옆벽
        r, z = R2B + D2 * k, Z2B + H2 * k
        both(shell, [Infield.at(r, s * NEARB, z - 1), Infield.at(r + D2, s * NEARB, z - 1), Infield.at(r + D2, s * NEARB, 15.0), Infield.at(r, s * NEARB, 15.0)], "gcwall")
    steps = [(R1 + D1 * k, Z1 + H1 * k) for k in range(N1 + 1)] + [(R2 + D2 * k, Z2 + H2 * k) for k in range(N2 + 1)]
    for (r, z), (r1, z1) in zip(steps, steps[1:]):    # 날개 끝의 옆벽
        both(shell, [Infield.at(r, s * edge(r), 0), Infield.at(r1, s * edge(r1), 0), Infield.at(r1, s * edge(r1), z1 + 1.0), Infield.at(r, s * edge(r), z + 1.0)], "gcwall")
        shell.beam(Infield.at(r, s * edge(r), z + 1.02), Infield.at(r1, s * edge(r1), z1 + 1.02), 0.14, "gcbeige")

# --- 더그아웃, 앞줄, 응원단상 [배치도·사진] ---
for a in AISLE1:                                      # 1층 통로 들머리의 굽은 손잡이와 구역 표지 [사진 2017]
    if abs(a) < TURN + 26:
        for w in (-0.75, 0.75):
            f, o = local(Infield, R1, a, Z1)
            g = [f(0.15, w, 0), f(0.15, w, 0.75), f(0.35, w, 0.98), f(1.5, w, 1.40), f(2.6, w, 1.83), f(2.6, w, 1.0)]
            for p, q in zip(g, g[1:]):
                shell.beam(p, q, 0.075, "gcrail")
            for e in (0.8, 1.4, 2.0):
                shell.beam(f(e, w, 0.35 * e), f(e, w, 0.98 + 0.39 * (e - 0.35)), 0.04, "gcrail")
        f, o = local(Infield, RW + 0.9, a + 2.2, Z15)
        shell.beam(f(0, 0, 0), f(0, 0, 1.0), 0.05, "gcrail")
DUG = (TURN + 3.5, TURN + 32.0)
CHEER = (TURN + 43.0, TURN + 59.0)
FAR = edge(26.0)
roofline = lambda r: 2.30 + (r - 23.9) * 0.5 / 5.0
for s in (1, -1):
    sgn = lambda a, b, s=s: tuple(sorted((s * a, s * b)))
    lo, hi = sgn(*DUG)
    sheet(shell, Infield, 24.2, 0.05, 29.0, 0.05, lo, hi, "gcstep", "up")
    sheet(shell, Infield, 28.9, 0, 28.9, 2.6, lo, hi, "gcnavy", "in")
    for o, h in ((28.1, 0.45), (26.7, 0.32)):
        slab(shell, Infield, o - 0.22, o + 0.22, h - 0.05, h, lo + 1.2, hi - 1.2, "bench")
        slab(shell, Infield, o + 0.20, o + 0.26, h + 0.1, h + 0.5, lo + 1.2, hi - 1.2, "bench")
    for k in range(9):                                # 더그아웃 안: 헬멧 선반, 물통, 방망이꽂이, 천장 등
        t = lo + 2.5 + (hi - lo - 5.0) * k / 8
        f, a = local(Infield, 28.7, t, 0.05)
        if k % 3 == 0:
            shell.box(f(0, 0, 1.5), (0.35, 2.2, 0.9), a, "gcwall")
            for o in range(-4, 5):
                shell.box(f(-0.2, o * 0.24, 1.28 + 0.42 * (o % 2)), (0.12, 0.19, 0.17), a, "gcburg" if s > 0 else "gcblue")
        elif k % 3 == 1:
            shell.box(f(-0.6, 0, 0.85), (0.5, 0.55, 0.8), a, "gcyellow")
            shell.box(f(-0.6, 0.7, 0.75), (0.5, 0.5, 0.6), a, "gcmark")
        else:
            for o in range(5):
                shell.beam(f(-0.15, -0.9 + o * 0.14, 0.5), f(0.1, -0.9 + o * 0.14, 1.35), 0.05, "bench")
        shell.box(local(Infield, 26.4, t, 2.26)[0](0, 0), (0.18, 1.4, 0.05), a, "lamp")
    sheet(shell, Infield, 24.35, 0.06, 24.35, 0.95, lo, hi, "gcpadb", "in")
    sheet(shell, Infield, 23.9, roofline(23.9), 29.15, roofline(29.15), lo, hi, "gcnavy", "up")
    sheet(shell, Infield, 23.9, 2.12, 29.15, 2.6, lo, hi, "gcdark", "down")
    sheet(shell, Infield, 23.9, 2.05, 23.9, 2.32, lo, hi, "gcwall", "in")
    sheet(shell, Infield, 24.1, roofline(24.1) + 0.02, 24.4, roofline(24.4) + 0.02, lo, hi, "gcburg", "up")
    lying("GOCHEOK SKY DOME" if s > 0 else "SEOUL KOREA", Infield, 26.7, s * (TURN + 17.5), 1.9, "gcmark", lambda r: roofline(r) + 0.04)
    for k in range(13):
        t = lo + (hi - lo) * k / 12
        shell.beam(Infield.at(24.15, t, 0), Infield.at(24.15, t, 2.15 if k % 3 == 0 else 1.05), 0.09 if k % 3 == 0 else 0.05, "steel")
    ts = Infield.cuts(lo, hi)
    for h in (0.55, 1.05):
        for p, q in zip(ts, ts[1:]):
            shell.beam(Infield.at(24.15, p, h), Infield.at(24.15, q, h), 0.06, "steel")
    f, a = local(Infield, 26.2, s * (DUG[0] - 2.2), 0)   # 더그아웃 옆의 검은 계단함
    shell.box(f(0, 0, 1.15), (4.2, 1.6, 2.3), a, "gcblack")
    shell.box(f(0, 0, 2.33), (4.4, 1.8, 0.08), a, "gcledge")
    for t in (lo, hi):
        both(shell, [Infield.at(23.9, t, 0), Infield.at(29.1, t, 0), Infield.at(29.1, t, 2.8), Infield.at(23.9, t, 2.3)], "gcpad")

    for a0, a1 in ((DUG[1] + 0.6, CHEER[0]), (CHEER[1], FAR)):                           # 더그아웃 바깥의 앞줄
        stand("1층 앞줄", Infield, 26.4, 0.90, 3, 1.0, 0.32, *sgn(a0, a1), AISLE1, lambda k, t: TEAL, deep=0.9, rails=False)
    lo, hi = sgn(DUG[1], FAR)
    sheet(shell, Infield, 25.9, 0, 25.9, 1.75, lo, hi, "gcpad", "in")
    sheet(shell, Infield, 25.9, 1.75, 26.3, 1.75, lo, hi, "gcpadb", "up")
    sheet(shell, Infield, 26.3, 0.9, 26.3, 1.75, lo, hi, "gcpadb", "out")
    rail(shell, Infield, 26.1, 1.75, lo, hi, 0.45, bars=1)
    for k, w in enumerate(("서울", "SKY DOME", "2026 KBO", "고척")):
        f, a = local(Infield, 25.85, s * (TURN + 41 + 13.5 * k), 0.9)
        shell.text(w, f(0, 0), a + math.pi, 0.85, "gcmark")
    lo, hi = sgn(*CHEER)                              # 응원단상: 파란 바닥 [사진 2018]
    st = (lo + hi) / 2
    slab(shell, Infield, 26.35, 29.1, 0.9, 1.80, lo, hi, "gcwall", "gcblue")
    lying("SEOUL" if s > 0 else "VISITORS", Infield, 27.8, st, 1.6, "gcmark", lambda r: 1.815)
    for e in (-6.6, -3.0, 3.0, 6.6):
        f, a = local(Infield, 26.9, st + e, 1.8)
        shell.box(f(0, 0, 0.28), (0.55, 0.9, 0.56), a, "gcblack")

    net = [s * (DUG[1] + 4.0 * i) for i in range(int((FAR - DUG[1] - 12) / 4))]          # 그물: 얇은 줄에 매단다
    for p, q in zip(net, net[1:]):
        both(shell, [Infield.at(26.1, p, 1.8), Infield.at(26.1, q, 1.8), Infield.at(26.1, q, 11.0), Infield.at(26.1, p, 11.0)], "net")
        shell.beam(Infield.at(26.1, p, 11.0), Infield.at(26.1, q, 11.0), 0.015, "gcrail")
ts = [-DUG[1]] + [-50 + 10 * i for i in range(11)] + [DUG[1]]
for p, q in zip(ts, ts[1:]):
    both(shell, [Infield.at(23.7, p, 1.1), Infield.at(23.7, q, 1.1), Infield.at(23.7, q, 14.0), Infield.at(23.7, p, 14.0)], "net")
    shell.beam(Infield.at(23.7, p, 14.0), Infield.at(23.7, q, 14.0), 0.010, "gcrail")
for t in (-50, 50):
    shell.beam(Infield.at(23.7, t, 14.0), Infield.at(52, t, 46.0), 0.012, "gcrail")

# --- 스카이박스와 3층 바닥 [사진 2018: 어두운 유리 발코니, 흰 기둥] ---
Z3 = 10.4
sheet(shell, Infield, R2B, Z2B - H2, R2B, Z3 + 0.1, -NEARB, NEARB, "gcwall", "in")
sheet(shell, Infield, R2B, Z3 + 0.1, R2B, Z3 + 1.1, -NEARB, NEARB, "gcdark", "in")       # 발코니 앞
sheet(shell, Infield, R2B, Z3 + 1.1, R2B + 0.1, Z3 + 1.1, -NEARB, NEARB, "gcledge", "up")
sheet(shell, Infield, R2B + 0.1, Z3, R2B + 0.1, Z3 + 1.1, -NEARB, NEARB, "gcdark", "out")
sheet(shell, Infield, R2B, Z3, R2B + 3.0, Z3, -NEARB, NEARB, "gcstep", "up")
sheet(shell, Infield, R2B + 3.0, Z3, R2B + 3.0, 14.6, -NEARB, NEARB, "gcglass", "in")
bay = random.Random(3)
n = int(NEARB / 3.2)
for i in range(-n, n + 1):
    t = i * 3.2
    f, a = local(Infield, R2B + 2.9, t, 0)
    shell.box(f(-0.1, 0, 12.5), (0.45 if i % 3 else 0.8, 0.3 if i % 3 else 0.7, 4.3), a, "gcwall")
    if i < n:
        f, a = local(Infield, R2B + 2.95, t + 1.6, 0)
        k = bay.random()
        shell.box(f(0, 0, 12.1), (0.04, 2.6, 3.0), a, "gcblack" if k < 0.5 else "gcroom" if k < 0.72 else "gcglass")
        shell.box(f(-0.1, 0, 14.3), (0.06, 2.4, 0.08), a, "lamp")
        for w in (-0.5, 0.5):                         # 발코니 의자
            p = Infield.at(R2B + 1.1, t + 1.6 + w, Z3)
            runs.append((p, p, 1, DEEP))
            seat_count["스카이박스"] = seat_count.get("스카이박스", 0) + 1
sheet(shell, Infield, R2B - 0.6, 14.6, R2B + 26, 14.6, -NEARB, NEARB, "gcwall", "down")
sheet(shell, Infield, R2B - 0.6, 14.6, R2B - 0.6, 15.3, -NEARB, NEARB, "gcwall", "in")
sheet(shell, Infield, R2B - 0.6, 15.3, R2B + 12, 15.3, -NEARB, NEARB, "gcledge", "up")


# --- 위층(3층 앞줄 + 4층) [배치도] ---
def deck_end(R, off=2.0):
    t = 92.0
    while t > 30:
        x, y, _ = Deck.at(R, t)
        if inside(x, y, off) and x < 26:
            return t
        t -= 0.5
    return t


RD, DD, HD = 79.0, 0.85, 0.42
Z3F, R4, D4, N4, Z4, H4 = 18.0, 84.8, 0.82, 27, 20.9, 0.52
half4 = [5.0 + 10.0 * i for i in range(9)]
AISLE4 = sorted([*half4, *(-t for t in half4)])
doors4 = [10.0 * i for i in range(-8, 9)]
E3 = deck_end(RD + DD * 5)
stand("3층", Deck, RD, DD, 5, Z3F, HD, -E3, E3, AISLE4, lambda k, t: TEAL, deep=0.2)
zc = Z3F + HD * 4
sheet(shell, Deck, RD + DD * 5, zc, R4, zc, -E3, E3, "gcstep", "up")
rail(shell, Deck, R4 - 0.06, Z4 - 0.3, -E3, E3, 1.1)
hole4 = lambda k, t: k < 4 and any(abs(t - d) * Deck.speed(86, t) < 1.75 for d in doors4)
end4 = lambda k: min(E3, deck_end(R4 + D4 * k))
stand("4층", Deck, R4, D4, N4, Z4, H4, -E3, E3, AISLE4, lambda k, t: TEAL, hole4, deep=Z4 - zc, clip=lambda k: (-end4(k), end4(k)))
for d in doors4:
    if abs(d) < end4(4) - 2:
        portal(Deck, R4 + 0.02, d, Z4, D4, H4, 4, "gcdark")
FACE = [(86.0, 14.8), (81.0, 15.0), (78.6, 15.9), (77.6, 17.2), (77.4, 18.9)]          # 크림색으로 굽은 앞면 [사진 2018]
for (r0, z0), (r1, z1) in zip(FACE, FACE[1:]):
    ts = Deck.cuts(-E3, E3)
    for p, q in zip(ts, ts[1:]):
        o = Deck.out((p + q) / 2)
        face(shell, [Deck.at(r0, p, z0), Deck.at(r1, p, z1), Deck.at(r1, q, z1), Deck.at(r0, q, z0)], "gcwall", (-math.cos(o), -math.sin(o), -0.6))
sheet(shell, Deck, 77.4, 18.9, 78.0, 18.9, -E3, E3, "gcwall", "up")
sheet(shell, Deck, 78.0, 17.6, 78.0, 18.9, -E3, E3, "gcconc", "out")
sheet(shell, Deck, 78.0, Z3F, RD, Z3F, -E3, E3, "gcstep", "up")
rail(shell, Deck, 77.7, 18.9, -E3, E3, 0.4, bars=1)
sheet(shell, Deck, 86.0, 14.8, 108.0, 25.0, -E3, E3, "gcconc", "down")
for s in (1, -1):                                     # 위층 끝의 흰 옆벽
    prev = None
    for k in range(-7, N4 + 1):
        r, z = (R4 + D4 * k, Z4 + H4 * k) if k >= 0 else (78.0 + (k + 7) * 0.97, Z3F + 0.4 * (k + 7) * 0.97)
        p = (r, s * min(E3, deck_end(r)), z)
        if prev:
            both(shell, [Deck.at(prev[0], prev[1], 15.0), Deck.at(r, p[1], 15.0), Deck.at(r, p[1], z + 1.2), Deck.at(prev[0], prev[1], prev[2] + 1.2)], "gcwall")
        prev = p
ts = []
t = -E3
while t < E3:                                         # 위층 앞면의 이음과 밑면의 배관
    ts.append(t)
    t += 2.6 / Deck.speed(78, t)
for p, q in zip(ts, ts[1:]):
    shell.beam(Deck.at(78.55, p, 15.95), Deck.at(77.37, p, 18.85), 0.045, "gcledge")
    for r, z, w in ((79.5, 15.15, 0.26), (80.3, 14.95, 0.16), (81.2, 14.8, 0.34)):
        shell.beam(Deck.at(r, p, z), Deck.at(r, q, z), w, "gcbeige" if w > 0.2 else "gcrail")
ts = [x for x in Deck.cuts(-E3, E3)]
for p, q in zip(ts, ts[1:]):
    shell.beam(Deck.at(77.38, p, 18.1), Deck.at(77.38, q, 18.1), 0.04, "gcledge")
t, i = -E3 + 2.0, 0
while t < E3 - 1:                                     # 위층 밑의 등, 앞면의 구역 번호판, 밑면의 들보
    f, a = local(Deck, 80.6, t, 14.75)
    shell.beam(f(0, 0, 0.1), f(0, 0, -0.05), 0.42, "gcledge")
    shell.beam(f(0, 0, -0.05), f(0, 0, -0.10), 0.32, "lamp")
    shell.beam(Deck.at(79.6, t, 14.95), Deck.at(86.0, t, 14.65), 0.30, "gcbeige")
    if i % 3 == 1:
        f, a = local(Deck, 77.34, t, 17.75)
        shell.box(f(0, 0, 0), (0.05, 1.7, 0.85), a, "gcnavy")
        shell.text(str(301 + i // 3), f(-0.06, 0, 0), a + math.pi, 0.6, "gcmark")
    i += 1
    t += 3.6 / Deck.speed(80, t)
for i in range(-8, 9):                                # 앞면에 매단 카메라함
    f, a = local(Deck, 78.2, i * 9.6, 15.0)
    shell.box(f(0, 0, -0.35), (0.55, 1.5, 0.5), a, "gcbeige")
    shell.beam(f(0.2, 0, 0), f(0.2, 0, 0.5), 0.08, "gcbeige")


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
    fence(p, q, WALL_H, "gcpad", "gcledge")
for x, y in outfield:                                 # 쿠션 이음매
    k = 1 - 0.015 / math.hypot(x, y)
    shell.beam((x * k, y * k, 0.03), (x * k, y * k, WALL_H - 0.03), 0.05, "gcpadc")
over = lambda t, r: tuple(k * (1 + r / math.hypot(*t)) for k in t)
for p, q in zip(outfield[::2], outfield[2::2]):       # 담장 위의 노란 난간 [사진 2015]
    shell.beam((*over(p, 0.45), WALL_H + 0.55), (*over(q, 0.45), WALL_H + 0.55), 0.07, "gcyellow")
    shell.beam((*over(p, 0.45), WALL_H - 0.1), (*over(p, 0.45), WALL_H + 0.55), 0.05, "gcyellow")


def on_fence(deg, off):
    (x0, y0), (x1, y1) = fence_at(deg - 0.5), fence_at(deg + 0.5)
    n = math.atan2(-(x1 - x0), y1 - y0)
    x, y = fence_at(deg)
    n = n if math.cos(n) * -x + math.sin(n) * -y > 0 else n + math.pi
    return (x + math.cos(n) * off, y + math.sin(n) * off), n


WORDS = ("서울", "SKY DOME", "고척스카이돔", "2026 KBO", "GOCHEOK", "홈런", "프로야구", "SEOUL")
for i in range(15):                                   # 담장 글자 (실제 광고 대신)
    d = -38.5 + 5.5 * i
    (x, y), n = on_fence(d, 0.28)
    if abs(d) > 1:
        shell.text(WORDS[i % 8], (x, y, WALL_H * 0.50), n, 1.75 if len(WORDS[i % 8]) < 7 else 1.45, "gcmark")
for d, w in ((-3.2, "122m"), (3.2, "122m"), (-43.4, "99m"), (43.4, "99m")):
    (x, y), n = on_fence(d, 0.14)
    shell.text(w, (x, y, WALL_H * 0.78), n, 0.95, "gcyellow")
for s in (1, -1):                                     # 폴대와, 폴에서 관중석 앞담으로 이어지는 벽
    x, y = fence_at(45 * s)
    for z in range(0, 27, 3):
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.40, "gcyellow")
    for i in range(22):                               # 폴 안쪽의 그물 틀
        shell.beam((x + 0.25, y + 0.25 * s, 5 + i), (x + 0.75, y - 0.30 * s, 5 + i), 0.04, "gcyellow")
    shell.beam((x + 0.75, y - 0.30 * s, 5), (x + 0.75, y - 0.30 * s, 26), 0.05, "gcyellow")
    e = Infield.at(25.9, s * FAR)[:2]
    both(shell, [(x, y, 0), (*e, 0), (*e, WALL_H), (x, y, WALL_H)], "gcpad")
    q = [Outfield.at(75.5, s * t)[:2] for t in (60, 66, 73, 80, 88)]                     # 폴 뒤의 남색 벽 [사진 2015]
    for u, v in zip(q, q[1:]):
        both(shell, [(*u, WALL_H - 0.2), (*v, WALL_H - 0.2), (*v, 6.2), (*u, 6.2)], "gcnavy")
        shell.beam((*u, 6.25), (*v, 6.25), 0.16, "gcwall")


# --- 외야 관중석 [배치도·사진] ---
def out_end(R, cap):
    t = cap
    while t > 5 and not inside(*Outfield.at(R, t)[:2], 5.0):
        t -= 0.5
    return t


OF0, OFD, OFH, OFZ = 74.3, 0.82, 0.33, 3.95
OG0, OGH, OGZ = 84.9, 0.38, 7.9
EYE = 9.3                                            # 검은 배터스아이
for s in (1, -1):
    sgn = lambda a, b, s=s: tuple(sorted((s * a, s * b)))
    A = [s * (EYE + 6.4 * i) for i in range(1, 8)]
    low = lambda k: out_end(OF0 + OFD * (k + 1), 57 - 0.35 * k)
    high = lambda k: out_end(OG0 + OFD * (k + 1), 43)
    stand("외야 1층", Outfield, OF0, OFD, 11, OFZ, OFH, *sgn(EYE, 58), A, lambda k, t: TEAL, deep=OFZ, clip=lambda k: sgn(EYE, low(k)))
    za = OFZ + OFH * 10
    sheet(shell, Outfield, OF0 + OFD * 11, za, OG0, za, *sgn(EYE, out_end(OG0, 52)), "gcstep", "up")
    stand("외야 2층", Outfield, OG0, OFD, 9, OGZ, OGH, *sgn(EYE, 44), A, lambda k, t: TEAL, deep=1.0, clip=lambda k: sgn(EYE, high(k)))
    rail(shell, Outfield, OG0 - 0.05, OGZ - 0.2, *sgn(EYE, out_end(OG0, 52)), 1.0)
    rail(shell, Outfield, OF0 - 0.1, OFZ, *sgn(EYE, 57), 0.95, every=2.0)
    zb = OGZ + OGH * 8
    sheet(shell, Outfield, OG0 + OFD * 9, zb, 97.0, zb, *sgn(EYE, 39), "gcstep", "up")
    sheet(shell, Outfield, 94.0, zb, 94.0, 14.6, *sgn(EYE, 38), "gcwall", "in")            # 흰 뒷벽과 어두운 출입구
    for i in range(4):
        f, a = local(Outfield, 93.95, s * (EYE + 3.2 + 6.4 * i), zb)
        wide = 2.6 if i % 2 else 6.0
        shell.box(f(0, 0, 1.55), (0.1, wide, 3.1), a, "gcblack")
        shell.box(f(-0.08, 0, 0.9), (0.04, wide * 0.86, 1.8), a, "gcroom" if wide > 3 else "gcdark")           # 문 안쪽의 복도 불빛
        shell.box(f(-0.1, 0, 2.2), (0.05, wide * 0.7, 0.06), a, "lamp")
        for e in (-1, 1):
            shell.box(f(-0.22, e * (wide / 2 + 0.12), 1.6), (0.45, 0.24, 3.2), a, "gcbeige")
        shell.box(f(-0.22, 0, 3.22), (0.45, wide + 0.48, 0.22), a, "gcbeige")
        shell.box(f(-0.25, wide / 2 + 1.15, 2.2), (0.06, 1.3, 0.8), a, "gcnavy")
        shell.text(str(101 + i + (10 if s > 0 else 0)), f(-0.32, wide / 2 + 1.15, 2.2), a + math.pi, 0.55, "gcmark")
        shell.beam(f(-0.02, -wide / 2 - 1.3, 2.4), f(-0.22, -wide / 2 - 1.3, 2.4), 0.85, "gcledge")
        shell.beam(f(-0.20, -wide / 2 - 1.3, 2.4), f(-0.26, -wide / 2 - 1.3, 2.4), 0.62, "gcdark")
        shell.box(f(-0.45, -wide / 2 - 2.6, 3.4), (0.5, 0.45, 0.7), a, "gcdark")
        if wide > 3:
            for e in (-1.5, 1.5):
                shell.box(f(-0.14, e, 1.5), (0.08, 0.10, 2.9), a, "gcrail")
        if wide < 3:
            shell.box(f(-0.1, 0, 2.75), (0.06, 1.1, 0.32), a, "exit")
    for rows, r0, z0, h, end in ((11, OF0, OFZ, OFH, low), (9, OG0, OGZ, OGH, high)):     # 배터스아이 쪽과 폴 쪽의 옆벽
        for k in range(rows):
            for t in (EYE, end(k)):
                r, z = r0 + OFD * k, z0 + h * k
                both(shell, [Outfield.at(r, s * t, 0), Outfield.at(r + OFD, s * t, 0), Outfield.at(r + OFD, s * t, z + 0.9), Outfield.at(r, s * t, z + 0.9)], "gcwall" if t > 20 else "gcblack")
sheet(shell, Outfield, 94.2, 4, 94.2, 14.6, -EYE, EYE, "gcblack", "in")
for k in range(20):                                   # 배터스아이: 뒤로 올라가는 검은 막과 이음매
    r, z = OF0 + 1.0 * k, WALL_H + 0.42 * k
    sheet(shell, Outfield, r, z, r + 1.0, z + 0.42, -EYE, EYE, "gcblack", "up")
    if k % 3 == 0:
        ts = Outfield.cuts(-EYE, EYE)
        for p, q in zip(ts, ts[1:]):
            shell.beam(Outfield.at(r, p, z + 0.05), Outfield.at(r, q, z + 0.05), 0.05, "gcdark")

UP0, UPT = 96.8, 33.0                                 # 외야 위층
sheet(shell, Outfield, 94.6, 14.5, 94.6, 16.4, -UPT, UPT, "gcwall", "in")
sheet(shell, Outfield, 94.6, 16.4, 95.0, 16.4, -UPT, UPT, "gcwall", "up")
sheet(shell, Outfield, 95.0, 15.4, 95.0, 16.4, -UPT, UPT, "gcconc", "out")
sheet(shell, Outfield, 95.0, 15.45, UP0, 15.45, -UPT, UPT, "gcstep", "up")
sheet(shell, Outfield, 94.0, 14.5, 118.0, 21.0, -UPT, UPT, "gcconc", "down")
rail(shell, Outfield, 94.8, 16.4, -UPT, UPT, 0.45, bars=1)
aisle_up = [s * (2.9 + 5.4 * i) for i in range(6) for s in (1, -1)]
door_up = [s * (5.6 + 10.6 * i) for i in range(3) for s in (1, -1)]
stand("외야 3층", Outfield, UP0, 0.85, 4, 15.6, 0.40, -UPT, UPT, aisle_up, lambda k, t: TEAL, deep=0.2)
sheet(shell, Outfield, UP0 + 3.4, 16.8, 101.4, 16.8, -UPT, UPT, "gcstep", "up")
rail(shell, Outfield, 101.34, 17.9, -UPT, UPT, 1.05)
hole_up = lambda k, t: k < 3 and any(abs(t - d) * Outfield.speed(102, t) < 1.6 for d in door_up) or abs(t) < 7.4 and k > 2
stand("외야 4층", Outfield, 101.4, D4, 18, 18.2, 0.56, -UPT, UPT, aisle_up, lambda k, t: TEAL, hole_up, deep=1.4)
for i, d in enumerate(sorted(door_up)):
    portal(Outfield, 101.42, d, 18.2, D4, 0.56, 3, "gcdark")
    f, a = local(Outfield, 103.0, d, 20.9)
    shell.text(str(21 + i), f(-0.2, 0), a + math.pi, 0.75, "gcmark")
sheet(shell, Outfield, 101.4 + D4 * 18, 18.2 + 0.56 * 17, 119.0, 18.2 + 0.56 * 17, -UPT, UPT, "gcconc", "up")
for s in (1, -1):                                     # 계단 모양으로 올라가는 흰 옆벽
    for k in range(23):
        r, z = (94.6 + 1.36 * k, 16.4) if k < 5 else (101.4 + D4 * (k - 5), 18.2 + 0.56 * (k - 5))
        r1 = r + (1.36 if k < 5 else D4)
        for dt in (0.0, 0.35):
            both(shell, [Outfield.at(r, s * (UPT + dt), 14.5 + max(0, r - 94) * 0.27), Outfield.at(r1, s * (UPT + dt), 14.5 + max(0, r1 - 94) * 0.27), Outfield.at(r1, s * (UPT + dt), z + 1.5), Outfield.at(r, s * (UPT + dt), z + 1.5)], "gcwall")
        face(shell, [Outfield.at(r, s * UPT, z + 1.5), Outfield.at(r1, s * UPT, z + 1.5), Outfield.at(r1, s * (UPT + 0.35), z + 1.5), Outfield.at(r, s * (UPT + 0.35), z + 1.5)], "gcwall", UP)
sheet(shell, Outfield, 94.52, 14.7, 94.52, 16.3, -9.0, 9.0, "gcburg", "in")               # 위층 앞면의 버건디 띠 글자 [느낌]
for t, w in ((-4.6, "GOCHEOK"), (4.6, "SKY DOME")):
    f, a = local(Outfield, 94.4, t, 15.5)
    shell.text(w, f(0, 0), a + math.pi, 1.05, "gcmark")
for i in range(-5, 6):
    if abs(i) > 1:
        f, a = local(Outfield, 94.2, i * 5.6, 14.3)
        shell.box(f(0, 0, 0), (0.55, 1.4, 0.45), a, "gcbeige")

for i in range(-17, 18):                              # 위층 밑의 둥근 등과 벽의 배관
    shell.beam(Outfield.at(94.3, i * 1.9, 14.42), Outfield.at(94.7, i * 1.9, 14.42), 0.26, "gcledge")
    shell.beam(Outfield.at(94.22, i * 1.9, 14.42), Outfield.at(94.32, i * 1.9, 14.42), 0.18, "lamp")
for s in (1, -1):
    ts = Outfield.cuts(*sorted((s * EYE, s * 38)))
    for p, q in zip(ts, ts[1:]):
        shell.beam(Outfield.at(93.7, p, 13.95), Outfield.at(93.7, q, 13.95), 0.22, "gcrail")
        shell.beam(Outfield.at(93.95, p, 11.9), Outfield.at(93.95, q, 11.9), 0.04, "gcledge")
for s in (1, -1):                                     # 위층 앞면의 이음, 밑면의 들보와 매단 원통 [사진]
    for i in range(9):
        t = s * (1.7 + 3.6 * i)
        shell.beam(Outfield.at(94.57, t, 14.55), Outfield.at(94.57, t, 16.35), 0.05, "gcledge")
        shell.beam(Outfield.at(94.5, t, 14.35), Outfield.at(100.0, t, 15.6), 0.35, "gcbeige")
    for i in range(4):
        f, a = local(Outfield, 93.2, s * (EYE + 2.0 + 6.4 * i), 13.7)
        shell.beam(f(-0.6, 0), f(0.6, 0), 0.5, "gcbeige")
        shell.beam(f(0, 0), f(0, 0, 0.9), 0.08, "gcrail")
        for e in (-3.1, 3.1):                         # 흰 뒷벽의 기둥
            f, a = local(Outfield, 93.8, s * (EYE + 3.2 + 6.4 * i) + e / 1.64 * 0.5, 0)
            shell.box(f(0, 0, 12.4), (0.35, 0.45, 4.4), a, "gcbeige")
    shell.beam(Outfield.at(74.6, s * EYE, WALL_H + 0.2), Outfield.at(94.0, s * EYE, 12.7), 0.22, "gcdark")       # 배터스아이의 테두리
shell.beam(Outfield.at(94.1, -EYE, 12.75), Outfield.at(94.1, EYE, 12.75), 0.3, "gcdark")
for t in (-70, -44, -14, 14, 44, 70):                 # 홈 뒤 그물을 매단 가는 줄 [사진 2017: 화면에 세 가닥]
    shell.beam(Infield.at(23.7, t, 1.1), Infield.at(23.7, t, 14.0), 0.011, "gcledge")
    shell.box(Infield.at(23.7, t, 1.1), (0.12, 0.12, 0.18), 0.0, "gcledge")
for s in (1, -1):                                     # 더그아웃 지붕의 테두리와 받침
    lo, hi = sorted((s * DUG[0], s * DUG[1]))
    ts = Infield.cuts(lo, hi)
    for p, q in zip(ts, ts[1:]):
        shell.beam(Infield.at(23.92, p, 2.30), Infield.at(23.92, q, 2.30), 0.09, "steel")
        for h in (0.45, 0.85):
            shell.beam(Infield.at(29.12, p, roofline(29.1) + h), Infield.at(29.12, q, roofline(29.1) + h), 0.05, "gcrail")
        shell.beam(Infield.at(29.12, p, roofline(29.1)), Infield.at(29.12, p, roofline(29.1) + 0.85), 0.05, "gcrail")
        shell.beam(Infield.at(29.1, p, roofline(29.1) + 0.05), Infield.at(29.1, q, roofline(29.1) + 0.05), 0.09, "gcrail")
        shell.beam(Infield.at(24.0, p, roofline(24.0) + 0.02), Infield.at(29.1, p, roofline(29.1) + 0.02), 0.07, "gcpadb")      # 지붕 판의 이음

# --- 전광판 [사진에서 잰 값] ---
BX, BW, BH, BZ = 149.0, 22.0, 8.06, 27.6              # 가운데: 화면 22 x 8m (게임이 화면을 그린다)
shell.box((BX + 0.75, 0, BZ - 1.65), (1.2, BW + 1.5, BH + 4.7), 0.0, "gcscreen")
for z in (BZ - BH / 2 - 0.35, BZ + BH / 2 + 0.35):
    shell.beam((BX + 0.1, -BW / 2 - 0.6, z), (BX + 0.1, BW / 2 + 0.6, z), 0.16, "gcledge")
for y in (-BW / 2 - 0.6, BW / 2 + 0.6):
    shell.beam((BX + 0.1, y, BZ - BH / 2 - 2.9), (BX + 0.1, y, BZ + BH / 2 + 0.6), 0.16, "gcledge")
shell.box((BX + 0.6, 0, BZ + BH / 2 + 1.45), (0.8, 4.4, 1.4), 0.0, "gcscreen")             # 시계
shell.text("19:07", (BX + 0.15, 0, BZ + BH / 2 + 1.45), math.pi, 1.0, "gcled")
for y in (-8, 8):
    shell.beam((BX + 1.6, y, 20), (BX + 1.6, y, 31), 0.35, "gctruss")
TWIN = ((111.2, 59.3), (87.4, 72.5))                  # 좌우 큰 전광판 27.2 x 13.5m, 아래 15.6m
for s in (1, -1):
    (x0, y0), (x1, y1) = ((x, y * s) for x, y in TWIN)
    n = math.atan2(-(x1 - x0), y1 - y0)
    n = n if math.cos(n) * -x0 + math.sin(n) * -y0 > 0 else n + math.pi                  # 그라운드 쪽
    mid = ((x0 + x1) / 2, (y0 + y1) / 2)
    at = lambda o, side, z: (mid[0] + math.cos(n) * o + math.sin(n) * side, mid[1] + math.sin(n) * o - math.cos(n) * side, z)
    shell.box(at(-0.5, 0, 22.6), (1.0, 27.6, 14.2), n, "gcscreen")
    shell.box(at(0.02, 0, 22.3), (0.06, 26.8, 12.8), n, "gcboard")
    for a0, a1, z0, z1 in ((-13.4, -6.0, 15.9, 28.7), (5.0, 13.4, 15.9, 28.7)):           # 화면 속의 비스듬한 짙은 띠
        sk = 4.0
        both(shell, [at(0.07, a0, z0), at(0.07, a1 - sk, z0), at(0.07, a1, z1), at(0.07, min(a0 + sk, a1), z1)], "gcboardb")
    shell.text("고척 스카이돔", at(0.10, 0, 23.9), n, 3.6, "gcboardt")
    shell.text("GOCHEOK SKY DOME", at(0.10, 0, 19.6), n, 1.75, "gcboardt")
    shell.text("SEOUL  2026 KBO LEAGUE", at(0.10, 0, 17.1), n, 0.95, "gcboardt")
    shell.box(at(0.10, 0, 21.6), (0.04, 19.0, 0.14), n, "gcboardt")
    for z in (15.75, 28.85):                          # 테두리의 금속 틀과 아래 정비 발판
        shell.beam(at(0.1, -13.7, z), at(0.1, 13.7, z), 0.20, "gcledge")
    for e in (-13.7, 13.7):
        shell.beam(at(0.1, e, 15.5), at(0.1, e, 29.6), 0.20, "gcledge")
    shell.box(at(-1.6, 0, 15.5), (1.2, 28.0, 0.10), n, "gcledge")
    for h in (16.0, 16.6):
        shell.beam(at(-2.2, -14.6, h), at(-2.2, 14.6, h), 0.07, "gcrail")
    for e in range(-7, 8):                            # 화면 뒤의 받침틀
        shell.beam(at(-1.1, e * 2.0, 15.6), at(-2.6, e * 2.0, 22.5), 0.18, "gctruss")
        shell.beam(at(-2.6, e * 2.0, 22.5), at(-1.1, e * 2.0, 29.5), 0.18, "gctruss")
    shell.box(at(-0.4, 9.4 * s, 30.2), (0.5, 7.0, 1.2), n, "gcscreen")
    shell.text("SKY DOME", at(-0.10, 9.4 * s, 30.2), n, 0.75, "gcmark")
    nums = (24, 27, 28, 30, 31, 33, 34, 36, 38) if s < 0 else (39, 40, 41, 43, 45, 47, 49, 50, 56)
    for i, k in enumerate(nums):                      # 아래의 등번호 걸개 [사진 2019]
        shell.box(at(-0.1, -11.6 + 2.9 * i, 13.9), (0.06, 2.6, 3.0), n, "gcburg" if i % 2 else "gcmark")
        shell.text(str(k), at(0.0, -11.6 + 2.9 * i, 13.6), n, 1.7, "gcmark" if i % 2 else "gcburg")

# --- 바깥벽과 드러난 철골 [사진] ---
cols, t = [0.0], 0.0
while t < 180:
    t += 8.6 / Wall.speed(0, t + 2)
    cols.append(t)
cols = [c * 180 / cols[-1] for c in cols]
cols = sorted({*cols, *(-c for c in cols[1:])})
IN = -2.6                                             # 안쪽 기둥면
for a, b in zip(cols, cols[1:]):
    mid, m = (a + b) / 2, abs((a + b) / 2)
    zt0, zt1 = wall_top(a), wall_top(b)
    sp, o = Wall.speed(0, mid) * (b - a), Wall.out(mid)
    for z0, z1, c in ((0, 13.0, "gclouver"), (13.0, 20.0, "gclouver"), (20.0, 50.0, "gclouver")):        # 뒤의 어두운 벽
        face(roof, [Wall.at(0, a, z0), Wall.at(0, b, z0), Wall.at(0, b, min(z1, zt1)), Wall.at(0, a, min(z1, zt0))], c, (-math.cos(o), -math.sin(o), 0))
    face(roof, [Wall.at(0.4, a, 0), Wall.at(0.4, b, 0), Wall.at(0.4, b, zt1), Wall.at(0.4, a, zt0)], "gcskin", (math.cos(o), math.sin(o), 0))
    if m > 33:                                        # 벽 가운데의 창: 세로 살 사이로 바깥 빛이 샌다 [사진 2015]
        n = max(3, int(sp / 0.8))
        for i in range(n):
            t = a + (b - a) * (i + 0.5) / n
            g = min(1.0, max(0.0, (m - 33) / 6.0)) * min(1.0, max(0.0, (96 - m) / 8.0))        # 양끝이 낮은 활 모양 창
            if g <= 0.05:
                continue
            h = 7.4 * math.sqrt(g)
            ta, tb = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
            both(roof, [Wall.at(-0.08, ta, 6.4), Wall.at(-0.08, tb, 6.4), Wall.at(-0.08, tb, 6.4 + h), Wall.at(-0.08, ta, 6.4 + h)], "gcwin")
            roof.beam(Wall.at(-0.2, t, 6.4), Wall.at(-0.2, t, 6.4 + h), 0.16, "gcmull")
            f, oo = local(Wall, -0.06, a + (b - a) * (i + 1) / n, 0)
            if m < 80 and i % 7 == 3:
                roof.box(f(-0.04, 0, 6.4 + h - 0.35), (0.03, 0.30, 0.6), oo, "gcslit")
    else:                                             # 외야 뒤: 밝은 세로 판
        n = max(3, int(sp / 1.1))
        for i in range(n):
            t = a + (b - a) * (i + 0.5) / n
            roof.beam(Wall.at(-0.12, t, 20.5), Wall.at(-0.12, t, 33.5), 0.22, "gcslat")
    for i in range(1, 20):                            # 판 이음
        z = 1.7 * i
        if m > 33 and m < 101:
            roof.beam(Wall.at(-0.05, a, z), Wall.at(-0.05, b, z), 0.06, "gclouverb" if i % 2 else "gcslat")
    if 33 < m < 101:
        for i in range(1, 5):
            t = a + (b - a) * i / 5
            roof.beam(Wall.at(-0.25, t, 0.4 if i % 2 else 14.2), Wall.at(-0.25, t, zt0 - 0.6), 0.14, "gctruss")
        for z in (4.6, 13.1, 21.7, 30.3):
            roof.beam(Wall.at(-1.3, a, z), Wall.at(-1.3, b, z), 0.12, "gcrail")
    if m < 101:
        show = m < 33                                 # 외야 위층 뒤: 위층 위로 보이는 가는 기둥만
        roof.beam(Wall.at(IN, a, 26.0 if show else 0.0), Wall.at(IN, a, zt0), 0.56 if show else 0.86, "gctrussb")
        hs = [26.0, 34.6] if show else [0.4, 8.8, 17.4, 26.0, 34.6]
        for z0, z1 in zip(hs, hs[1:]):
            if not show:
                for (t0, e0), (t1, e1) in (((a, z0), (b, z1)), ((b, z0), (a, z1))):
                    roof.beam(Wall.at(IN, t0, e0), Wall.at(IN, t1, e1), 0.27, "gctrussb")
                roof.beam(Wall.at(IN, a, z0), Wall.at(-0.4, a, (z0 + z1) / 2), 0.20, "gctruss")
                roof.beam(Wall.at(-0.4, a, (z0 + z1) / 2), Wall.at(IN, a, z1), 0.20, "gctruss")
                f, oo = local(Wall, IN, mid, (z0 + z1) / 2)
                roof.box(f(-0.1, 0), (0.12, 1.1, 1.1), oo, "gctrussb")                    # 가운데 접합판과 볼트
                for by in (-0.38, 0.38):
                    for bz in (-0.38, 0.38):
                        roof.box(f(-0.18, by, bz), (0.06, 0.13, 0.13), oo, "gcledge")
                zm = (z0 + z1) / 2
                for tt, e in ((a, 1), (b, -1)):                                           # 기둥에서 사재의 4분점으로 가는 가는 보조재
                    q = mid - e * (b - a) / 4
                    roof.beam(Wall.at(IN, tt, zm), Wall.at(IN, q, zm + (z1 - z0) / 4), 0.14, "gctruss")
                    roof.beam(Wall.at(IN, tt, zm), Wall.at(IN, q, zm - (z1 - z0) / 4), 0.14, "gctruss")
                    roof.beam(Wall.at(-0.7, tt, z0), Wall.at(-0.7, mid, z1), 0.18, "gctruss")
                for tt in (a + (b - a) / 4, b - (b - a) / 4):
                    roof.beam(Wall.at(IN, tt, zm - (z1 - z0) / 4), Wall.at(IN, tt, zm + (z1 - z0) / 4), 0.12, "gctruss")
                roof.beam(Wall.at(-0.7, a, zm), Wall.at(-0.7, b, zm), 0.16, "gctruss")
            roof.beam(Wall.at(IN, a, z1), Wall.at(IN, b, z1), 0.60 if z1 == hs[-1] else 0.34, "gctrussb")
            roof.beam(Wall.at(IN, a, z1), Wall.at(-0.2, a, z1), 0.22, "gctruss")
    if m >= 101:                                      # 홈 뒤 위층 뒤의 벽: 세로 골과 가로 이음
        for i in range(5):
            t = a + (b - a) * i / 5
            roof.beam(Wall.at(-0.08, t, 24.0), Wall.at(-0.08, t, zt0 + (zt1 - zt0) * i / 5), 0.16 if i else 0.36, "gcslat")
        for z in (33.0, 36.0, 39.0):
            if z < zt0:
                roof.beam(Wall.at(-0.1, a, z), Wall.at(-0.1, b, z), 0.12, "gclouverb")
    if m < 100:                                       # 벽 꼭대기에 매단 원통 등과 카메라 [사진]
        f, oo = local(Wall, IN - 0.7, a, 0)
        z = 33.4
        roof.beam(f(0, 0, 34.6), f(0, 0, z), 0.07, "gctruss")
        roof.beam(f(0, -0.75, z), f(0, 0.75, z), 0.55, "gcbeige")
        for k in hs[1:]:                              # 접합부의 굵은 이음
            roof.box(Wall.at(IN - 0.05, a, k), (0.75, 0.95, 0.75), Wall.out(a), "gctrussb")
        for z0, z1 in zip(hs[1:-2], hs[2:-1]):        # 뒤쪽의 두 번째 기둥줄
            roof.beam(Wall.at(-0.5, a, z0), Wall.at(-0.5, a, z1), 0.35, "gctruss")
    if 8 < m < 31 and round(m / 4.2) % 3:             # 기둥 사이의 걸개 [사진 2019]
        f, oo = local(Wall, IN - 0.4, mid, 31.6)
        roof.box(f(0, 0), (0.06, sp * 0.82, 1.9), oo, ("gcburg", "gcnavy", "gcburg")[int(m) % 3])
        roof.text(("고척돔", "SEOUL", "KBO 2026")[int(m) % 3], f(-0.08, 0), oo + math.pi, 1.0, "gcmark")
HANG = 33.6
for s in (1, -1):                                     # 큰 전광판 밑의 촘촘한 철골 [사진 2017]
    (x0, y0), (x1, y1) = ((x, y * s) for x, y in TWIN)
    at = lambda e, z: (x0 + (x1 - x0) * e + 1.0, y0 + (y1 - y0) * e + 1.2 * s, z)
    for k in range(8):
        roof.beam(at(k / 8, 6), at(k / 8, 16), 0.22, "gctruss")
        for z0, z1 in ((6, 11), (11, 16)):
            roof.beam(at(k / 8, z0), at((k + 1) / 8, z1), 0.16, "gctruss")
            roof.beam(at((k + 1) / 8, z0), at(k / 8, z1), 0.16, "gctruss")
            roof.beam(at(k / 8, z0), at((k + 1) / 8, z0), 0.16, "gctruss")
for s in (1, -1):                                     # 벽에 건 세로 걸개 [느낌, 2015 사진의 자리]
    f, a = local(Wall, -3.3, s * HANG, 0)
    roof.box(f(0, 0, 24.0), (0.08, 6.0, 12.0), a, "gcmark")
    roof.box(f(-0.03, 0, 18.9), (0.08, 6.02, 1.8), a, "gcburg")
    roof.text("SEOUL", f(-0.14, 0, 18.9), a + math.pi, 1.1, "gcmark")
    roof.text("고척", f(-0.14, 0, 28.3), a + math.pi, 1.5, "gcburg")
    roof.text("SKY DOME", f(-0.14, 0, 26.6), a + math.pi, 1.0, "gcburg")

# --- 돔 지붕 [사진에서 잰 값] ---
EA, EB, RINGZ = 70.0, 58.0, 50.0                      # 가운데 천막: 140 x 116m 타원, 가장자리 높이 50m, 꼭대기 67m [공표: 서울시 2022 견학 기사]


def ell(t, k=1.0):
    a = math.radians(t)
    r = k / math.hypot(math.cos(a) / EA, math.sin(a) / EB)
    return 45 + r * math.cos(a), r * math.sin(a)


def skin(t, s, off=0.0):
    """바깥 지붕. s: 0 벽 위, 1 천막 테두리"""
    (x0, y0, _), (x1, y1) = Wall.at(0, t), ell(t)
    z0 = wall_top(t)
    return x0 + (x1 - x0) * s, y0 + (y1 - y0) * s, z0 + (RINGZ - z0) * s + 2.6 * math.sin(math.pi * s) - off


SS = [i / 6 for i in range(7)]
for i in range(72):
    t = 5.0 * i
    for k, (s0, s1) in enumerate(zip(SS, SS[1:])):
        q = [skin(t, s0), skin(t + 5, s0), skin(t + 5, s1), skin(t, s1)]
        face(roof, q, "gcroof", DOWN)
        face(roof, [(x, y, z + 0.5) for x, y, z in q], "gcskin", UP)
        top = [skin(t, s0, 0.3), skin(t + 5, s0, 0.3), skin(t + 5, s1, 0.3), skin(t, s1, 0.3)]            # 이중 격자 트러스: 위 현, 아래 현, 사재
        low = skin(t + 2.5, (s0 + s1) / 2, 3.0)
        roof.beam(top[0], top[3], 0.17, "gctruss")
        roof.beam(top[0], top[1], 0.12, "gctruss")
        roof.box((low[0], low[1], low[2]), (0.5, 0.5, 0.34), math.radians(t + 2.5), "gcplate")                                # 접합 구
        for p in top:
            roof.beam(low, p, 0.10, "gctruss")
        roof.beam(low, skin(t + 7.5, (s0 + s1) / 2, 3.0), 0.19, "gctrussb")
        if s1 < 1:
            roof.beam(low, skin(t + 2.5, (s0 + s1) / 2 + 1 / 6, 3.0), 0.15, "gctrussb")
for i in range(24):                                   # 벽에서 테두리로 올라가는 굵은 세모 트러스
    t, n = 7.5 + 15.0 * i, 9
    side = lambda s, d, off: skin(t + d / math.radians(math.hypot(skin(t, s)[0] - 45, skin(t, s)[1])), s, off)
    foot = Wall.at(-2.6, t, wall_top(t) - 6.5)
    prev = None
    for k in range(n + 1):
        s = 0.06 + 0.93 * k / n
        cur = (side(s, -2.2, 1.0), side(s, 2.2, 1.0), side(s, 0, 4.8))
        for j in range(3):
            if prev:
                roof.beam(prev[j], cur[j], 0.58 if j < 2 else 0.82, "gctrussb")
            else:
                roof.beam(foot, cur[j], 0.34, "gctrussb")
        for j in (0, 1, 2):
            roof.box(cur[j], (0.70, 0.70, 0.60), math.radians(t), "gcplate")
        roof.beam(cur[0], cur[1], 0.16, "gctruss")
        for j in (0, 1):
            roof.beam(cur[2], cur[j], 0.15, "gctrussb")
            if prev:
                roof.beam(prev[2], cur[j], 0.15, "gctrussb")
        prev = cur
for i in range(72):                                   # 조명을 잇는 점검 통로 [사진]
    for off, w in ((4.3, 0.16), (3.3, 0.09), (3.8, 0.06)):
        for s in (0.44, 0.475):
            roof.beam(skin(5 * i, s, off), skin(5 * i + 5, s, off), w, "gctrussb")
    face(roof, [skin(5 * i, 0.44, 4.35), skin(5 * i + 5, 0.44, 4.35), skin(5 * i + 5, 0.475, 4.35), skin(5 * i, 0.475, 4.35)], "gcledge", DOWN)
    for s in (0.25, 0.42, 0.58, 0.75):                # 지붕판 바로 밑의 가는 보강재
        a, b = skin(5 * i, s, 0.15), skin(5 * i + 5, s, 0.15)
        roof.beam(a, b, 0.11, "gcroofb")
        roof.beam(skin(5 * i + 2.5, s - 0.06, 0.15), skin(5 * i + 2.5, s + 0.08, 0.15), 0.09, "gcroofb")
for i in range(72):                                   # 지붕 밑으로 도는 소방 배관과 전선
    for s, off, w, c in ((0.18, 1.2, 0.13, "gcred"), (0.335, 2.2, 0.10, "gcrail"), (0.66, 2.2, 0.10, "gcrail"), (0.84, 1.4, 0.16, "gcledge")):
        roof.beam(skin(5 * i, s, off), skin(5 * i + 5, s, off), w, c)
    for s0, s1 in ((0.02, 0.35), (0.35, 0.68), (0.68, 0.98)):           # 트러스 사이의 가는 대각 보강
        e = 1 if i % 2 else -1
        roof.beam(skin(5 * i, s0, 1.6), skin(5 * i + 5 * e, s1, 1.6), 0.11, "gctrussb")
N = 96
ring = [((*ell(360 * i / N), RINGZ + 0.8), (*ell(360 * i / N, 0.945), RINGZ - 0.2), (*ell(360 * i / N, 0.985), RINGZ - 5.2)) for i in range(N)]
for i in range(N):                                    # 천막 테두리의 큰 고리 트러스
    a, b = ring[i], ring[(i + 1) % N]
    for j, w in enumerate((0.50, 0.50, 0.80)):
        roof.beam(a[j], b[j], w, "gctrussb")
    roof.beam(a[0], a[1], 0.15, "gctruss")
    if i % 2:
        for j in (0, 1):
            roof.beam(a[2], ring[(i - 1) % N][j], 0.18, "gctruss")
            roof.beam(a[2], b[j], 0.18, "gctruss")
    t0, t1 = 360 * i / N, 360 * (i + 1) / N           # 천막 밑의 환기 살과 새어 드는 빛, 점검 통로
    for e in range(3):
        t = t0 + (t1 - t0) * e / 3
        roof.beam((*ell(t), RINGZ + 0.8), (*ell(t), RINGZ + 2.6), 0.22, "gcroofb")
    c = (45 - ell(t0)[0], -ell(t0)[1], 0)
    face(roof, [(*ell(t0, 1.004), RINGZ), (*ell(t1, 1.004), RINGZ), (*ell(t1, 1.004), RINGZ + 2.6), (*ell(t0, 1.004), RINGZ + 2.6)], "gcslit", c)
    for h in (0.0, 1.0):
        roof.beam((*ell(t0, 0.93), RINGZ - 5.2 + h), (*ell(t1, 0.93), RINGZ - 5.2 + h), 0.07, "gctruss")
    face(roof, [(*ell(t0, 0.93), RINGZ - 5.2), (*ell(t1, 0.93), RINGZ - 5.2), (*ell(t1, 0.952), RINGZ - 5.2), (*ell(t0, 0.952), RINGZ - 5.2)], "gcledge", DOWN)


def dome(x, y, off=0.0):
    e = min(1.0, ((x - 45) / EA) ** 2 + (y / EB) ** 2)
    return RINGZ + 2.6 + 14.4 * (1 - e) ** 0.85 - off


wid = lambda x: EB * math.sqrt(max(0.0, 1 - ((x - 45) / EA) ** 2))
RX = [45 + EA * (-1 + 2 * i / 16) for i in range(17)]      # 좌우로 걸친 아치 트러스 사이마다 천막이 조금 처진다
for i, (x0, x1) in enumerate(zip(RX, RX[1:])):
    n, sag = 24, lambda x: 0.6 * math.sin(math.pi * (x - x0) / (x1 - x0))
    for w in range(6):                                # 트러스에 가까울수록, 가장자리로 갈수록 어둡다
        a, b = (x0 + (x1 - x0) * (w + e) / 6 for e in (0, 1))
        for j in range(n):
            e0, e1 = -1 + 2 * j / n, -1 + 2 * (j + 1) / n
            q = [(x, wid(x) * e, dome(x, wid(x) * e, sag(x))) for x, e in ((a, e0), (b, e0), (b, e1), (a, e1))]
            dark = abs(w - 2.5) / 2.5 * 0.9 + max(0.0, abs((e0 + e1) / 2) - 0.55) * 1.6 + max(0.0, abs(i - 7.5) / 7.5 - 0.6) * 1.6 + 0.25 * ((i * 7 + j // 3 * 5) % 3 == 0)
            face(roof, q, "gcmem" if dark < 0.6 else "gcmemb" if dark < 1.1 else "gcmemc", DOWN)
            face(roof, [(x, y, z + 0.12) for x, y, z in q], "gcskin", UP)
    for j in range(1, 12):                            # 천의 이음줄
        e, xm = -1 + 2 * j / 12, (x0 + x1) / 2
        u, v = ((x, wid(x) * e, dome(x, wid(x) * e, 0.02)) for x in (x0, x1))
        c = (xm, wid(xm) * e, dome(xm, wid(xm) * e, 0.64))
        roof.beam(u, c, 0.07, "gcseam")
        roof.beam(c, v, 0.07, "gcseam")
    if i:                                             # 아치 트러스
        for j in range(24):                           # 천막과 천막 사이로 새는 빛 [사진 2015]
            e0, e1 = -1 + 2 * j / 24, -1 + 2 * (j + 1) / 24
            q = [(x, wid(x0) * e, dome(x0, wid(x0) * e, 0.55)) for x, e in ((x0 + 0.35, e0), (x0 + 0.55, e0), (x0 + 0.55, e1), (x0 + 0.35, e1))]
            face(roof, q, "gcslit", DOWN)
        x, n = x0, 2 * max(4, round(wid(x0) / 3.4))
        up = [(x, wid(x) * (-1 + 2 * j / n), dome(x, wid(x) * (-1 + 2 * j / n), 0.35)) for j in range(n + 1)]
        dn = [(x, y, z - 2.5) for x, y, z in up]
        for j in range(n):
            roof.beam(up[j], up[j + 1], 0.24, "gctruss")
            roof.beam(dn[j], dn[j + 1], 0.28, "gctrussb")
            roof.beam(up[j] if j % 2 else dn[j], dn[j + 1] if j % 2 else up[j + 1], 0.14, "gctruss")
            if i in (4, 12):                          # 노란 점검 통로 [사진 2019]
                for o, h in ((0.7, 0.2), (0.7, 1.2), (1.5, 0.2), (1.5, 1.2)):
                    roof.beam(*((p[0] + o, p[1], p[2] + h) for p in (dn[j], dn[j + 1])), 0.10, "gcyellow")
for j in range(1, 8):                                 # 아치를 잇는 세로 트러스
    e = -1 + 2 * j / 8
    for x0, x1 in zip(RX[1:], RX[2:-1]):
        u, v = ((x, wid(x) * e, dome(x, wid(x) * e, 2.85)) for x in (x0, x1))
        uu, vv = ((x, y, z + 2.5) for x, y, z in (u, v))
        roof.beam(u, v, 0.18, "gctruss")
        roof.beam(u, vv, 0.12, "gctruss")
        roof.beam(uu, v, 0.12, "gctruss")

LAMPS = []                                            # 조명: 지붕 안쪽에 단 긴 띠 [사진]
for t in (27, -27, 66, -66, 114, -114, 152, -152):
    c, u, v = (skin(t + d, 0.46, 5.6) for d in (0, -5.2, 5.2))
    LAMPS.append(c)
    yaw = math.atan2(v[1] - u[1], v[0] - u[0]) - math.pi / 2
    if math.cos(yaw) * (20 - c[0]) + math.sin(yaw) * -c[1] < 0:
        yaw += math.pi
    on = lambda e: tuple(u[j] + (v[j] - u[j]) * e for j in range(3))
    for k in range(22):
        p = on((k + 0.5) / 22)
        for row in range(3):
            h = p[2] - 0.75 * row
            roof.box((p[0], p[1], h), (0.45, 0.62, 0.60), yaw, "gcdark")
            roof.box((p[0] + math.cos(yaw) * 0.25, p[1] + math.sin(yaw) * 0.25, h - 0.05), (0.06, 0.54, 0.50), yaw, "gclamp")
    for e in (0.02, 0.35, 0.65, 0.98):
        p = on(e)
        roof.beam(p, (p[0], p[1], p[2] + 3.4), 0.14, "gctruss")
    roof.beam((u[0], u[1], u[2] + 0.5), (v[0], v[1], v[2] + 0.5), 0.16, "gctruss")
for i in range(20):                                   # 고리에 단 둥근 등
    t = 9 + 18 * i
    x, y = ell(t, 0.95)
    roof.box((x, y, RINGZ - 5.9), (0.5, 0.5, 0.5), math.radians(t), "gcdark")
    roof.box((x, y, RINGZ - 6.2), (0.42, 0.42, 0.08), math.radians(t), "gclamp")
for t in (20, -20, 70, -70, 125, -125):               # 고리에 매단 줄 배열 스피커 [느낌]
    x, y = ell(t, 0.90)
    yaw = math.atan2(-y, 20 - x)
    for k in range(8):
        d = 0.0175 * k * k
        roof.box((x - math.cos(yaw) * d, y - math.sin(yaw) * d, RINGZ - 9.0 - 0.52 * k), (0.8, 1.35, 0.48), yaw, "gcblack")
    roof.beam((x, y, RINGZ - 8.7), (x, y, RINGZ - 1), 0.05, "gcdark")
for y, c in ((-4.6, "gcburg"), (0.0, "gcmark"), (4.6, "gcnavy")):       # 가운데의 깃발: 태극기와 구장기
    roof.box((113.0, y, 42.4), (0.05, 3.9, 2.6), 0.0, c)
    roof.beam((113.0, y - 2.0, 43.8), (113.0, y + 2.0, 43.8), 0.06, "gctruss")
    roof.beam((113.0, y, 43.8), (113.0, y, RINGZ - 4.9), 0.03, "gctruss")
roof.text("SKY DOME", (112.9, -4.6, 42.4), math.pi, 0.62, "gcmark")
roof.text("SEOUL", (112.9, 4.6, 42.4), math.pi, 0.85, "gcmark")
for i in range(48):                                   # 태극: 기울어진 빨강과 파랑, 꼬리 둘
    a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
    for (cy, cz, r, x), color in (((0, 0, 0.65, 112.96), "gcred" if i < 24 else "gcblue"), ((-0.325, 0, 0.325, 112.95), "gcred"), ((0.325, 0, 0.325, 112.95), "gcblue")):
        g = lambda a: (x, cy - r * math.cos(a), 42.4 + cz + r * math.sin(a))
        c = (x, cy, 42.4 + cz)
        m = tuple((p + q) / 2 for p, q in zip(g(a1), c))
        face(roof, [c, g(a0), g(a1), m], color, (-1, 0, 0))
for dy, dz, code in ((-1.15, 0.75, (1, 1, 1)), (1.15, -0.75, (0, 0, 0)), (1.15, 0.75, (0, 1, 0)), (-1.15, -0.75, (1, 0, 1))):     # 건곤감리
    q = math.atan2(dz, dy)
    for k, whole in enumerate(code):
        o = (k - 1) * 0.17
        c = (112.95, dy + math.cos(q) * o, 42.4 + dz + math.sin(q) * o)
        for h0, h1 in (((-0.3, 0.3),) if whole else ((-0.3, -0.04), (0.04, 0.3))):
            roof.beam((c[0], c[1] - math.sin(q) * h0, c[2] + math.cos(q) * h0), (c[0], c[1] - math.sin(q) * h1, c[2] + math.cos(q) * h1), 0.10, "gcblack")

# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
MOUND, RI, TRACK = 18.44, 29.0, 3.6


def dirt_edge(deg):
    """마운드 가운데의 내야 흙 원을 홈에서 본 거리"""
    c = math.cos(math.radians(deg))
    return MOUND * c + math.sqrt(RI * RI - MOUND * MOUND * (1 - c * c))


def ring(x, y, r0, r1, z, color, n=72, keep_in=lambda p: True):
    for i in range(n):
        a0, a1 = math.tau * i / n, math.tau * (i + 1) / n
        q = [(x + r * math.cos(a), y + r * math.sin(a), z) for r, a in ((r0, a0), (r1, a0), (r1, a1), (r0, a1))]
        if keep_in(q[1]):
            face(field, q, color, UP)


for k in range(9):                                    # 내야를 둥글게 끈 갈퀴 자국
    ring(MOUND, 0, 18.6 + 1.16 * k, 19.1 + 1.16 * k, 0.0060, "gcrake", 120, lambda p: p[0] > 12)
for k in range(3):
    ring(0, 0, 2.35 + 0.55 * k, 2.60 + 0.55 * k, 0.0140, "gcrake")
for y in (-0.97, 0.97):                               # 타석, 포수 자리, 투수판 앞의 닳은 흙
    ring(0.15, y, 0.0, 0.62, 0.0143, "gcwear", 24)
ring(-1.5, 0, 0.0, 0.85, 0.0143, "gcdry", 24)
ring(MOUND - 0.75, 0, 0.0, 0.70, 0.0182, "gcwear", 24)
ring(MOUND, 0, 1.75, 2.0, 0.0180, "gcrake", 48)
for x, y in ((18.75, 18.75), (18.75, -18.75), (38.05, 0.0)):           # 베이스 안쪽의 닳은 흙
    ring(x, y, 0.0, 0.80, 0.0143, "gcrake", 32)
STRIPES = 26
for i in range(STRIPES):                              # 부챗살 잔디 [느낌]
    for j in range(8):
        a0, a1 = (-45 + 90 * (i + (j + e) / 8) / STRIPES for e in (0, 1))
        reach = lambda d, e: dirt_edge(d) + (math.hypot(*fence_at(d)) - TRACK - dirt_edge(d)) * e
        pol = lambda d, e: (reach(d, e) * math.cos(math.radians(d)), reach(d, e) * math.sin(math.radians(d)), 0.0125)
        for e0, e1 in ((0, 0.5), (0.5, 1)):
            face(field, [pol(a0, e0), pol(a0, e1), pol(a1, e1), pol(a1, e0)], "gcgrassm" if j in (0, 7) else "gcgrassa" if i % 2 else "gcgrassb", UP)
for p, q in zip(outfield, outfield[1:]):              # 버건디 워닝트랙
    g = lambda t: tuple(k * (1 - TRACK / math.hypot(*t)) for k in t)
    face(field, [(*g(p), 0.0135), (*p, 0.0135), (*q, 0.0135), (*g(q), 0.0135)], "gctrack", UP)


def foul(u, o, s, z):
    """파울 라인을 따라 u, 바깥으로 o"""
    r = math.sqrt(0.5)
    return u * r - o * r, (u * r + o * r) * s, z


def keep(p):
    return (abs(p[1]) - p[0]) * math.sqrt(0.5) > 0.05    # 파울 라인 바깥


def cut(p, q):
    """p 에서 q 로 가며 처음 파울 지역이 되는 자리"""
    for e in range(81):
        w = tuple(p[i] + (q[i] - p[i]) * e / 80 for i in range(3))
        if keep(w):
            return w
    return q


for s in (1, -1):
    ts = [t for t in Infield.cuts(0, FAR) if t < FAR] + [DUG[1], FAR]
    ts = sorted(set(ts))
    for t0, t1 in zip(ts, ts[1:]):                    # 관중석을 따라 도는 버건디 띠
        back = 24.3 if (t0 + t1) / 2 < DUG[1] else 26.7
        r0, r1 = (19.3 + 2.4 * min(1.0, max(0.0, (t - DUG[1]) / 20)) for t in (t0, t1))
        band = [Infield.at(r0, s * t0, 0.0130), Infield.at(back, s * t0, 0.0130), Infield.at(back, s * t1, 0.0130), Infield.at(r1, s * t1, 0.0130)]
        if t0 < 60 or keep(band[0]) and keep(band[3]):
            face(field, band, "gctrack", UP)
        elif keep(band[1]) or keep(band[2]):
            face(field, [cut(band[0], band[1]), band[1], band[2], cut(band[3], band[2])], "gctrack", UP)
    sheet(field, Outfield, FR + 0.4, 0.02, 100.0, 0.02, *sorted((0, s * 92)), "gcstep", "up")     # 담장 뒤의 바닥
    x, y = fence_at(45 * s)                           # 폴 옆의 세모
    e = Infield.at(25.9, s * FAR)[:2]
    face(field, [(x, y, 0.0133), (x - 2.6, y - 2.5 * s, 0.0133), (*e, 0.0133), ((x + e[0]) / 2, (y + e[1]) / 2, 0.0133)], "gctrack", UP)
    for (u0, o0), (u1, o1) in (((20.5, 4.6), (20.5, 7.6)), ((26.6, 4.6), (26.6, 7.6)), ((20.5, 4.6), (26.6, 4.6))):   # 코치석
        w = 0.05
        du, do = (w, 0) if u0 == u1 else (0, w)
        face(field, [foul(u0 - du, o0 - do, s, 0.016), foul(u1 - du, o1 - do, s, 0.016), foul(u1 + du, o1 + do, s, 0.016), foul(u0 + du, o0 + do, s, 0.016)], "gcline", UP)
face(field, [foul(13.72, 0.91, 1, 0.0125), foul(27.43, 0.91, 1, 0.0125), foul(27.43, 0.99, 1, 0.0125), foul(13.72, 0.99, 1, 0.0125)], "gcline", UP)     # 1루 쪽 주자 레인
MARK = os.path.join(HERE, "k_mark.json")              # 구단 마크의 윤곽. 상표라 저장소에는 넣지 않는다. 없으면 잔디만 둔다


def outline(m, at, toward):
    """마크의 윤곽을 겹겹이 깐다. at(u, v, n): 그림의 화소 좌표와 몇 번째 겹"""
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    for n, (color, pts) in enumerate(json.load(open(MARK, encoding="utf-8"))):
        for tri in tessellate_polygon([[Vector((u, v, 0)) for u, v in pts]]):
            a, b, c = (at(*pts[i], n) for i in tri)
            face(m, [a, b, c, tuple((u + w) / 2 for u, w in zip(a, c))], color, toward)


if os.path.exists(MARK):
    k = 5.2 / 75                                      # 홈 뒤 잔디: 관중석에서 바로 읽힌다
    outline(field, lambda u, v, n: (-7.2 - (v - 46.5) * k, (u - 50) * k, 0.0137 + 0.0015 * n), UP)
    for s in (1, -1):                                 # 벽의 걸개
        f, a = local(Wall, -3.3, s * HANG, 0)
        w = 4.8 / 92
        outline(roof, lambda u, v, n: f(-0.10 - 0.02 * n, (u - 50) * w, 23.0 - (v - 46.5) * w), (-math.cos(a), -math.sin(a), 0))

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
shell.smooth = tuple(ROUND.values())
roof.smooth = (*ROUND.values(), "gcmem", "gcmemb", "gcmemc")
shell.shade_by, shell.shade_depth, shell.rays = shade_by, 0.80, 11
print("면", len(shell.f), len(field.f), len(roof.f), "의자", sum(seat_count.values()), "조명", [[round(k) for k in p] for p in LAMPS], flush=True)
if PREVIEW:
    shell.shade = lambda me, **_: None
objects = [m.build() for m in (shell, field, roof)]
if not PREVIEW:
    os.makedirs(OUT, exist_ok=True)
    for ob in objects:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
    with open(os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuGocheokSeats.inl"), "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/gocheok.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 GocheokFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("constexpr int16 GocheokLamps[][3] = {" + ", ".join("{" + ", ".join(str(round(k * 100)) for k in p) + "}" for p in LAMPS) + "}; // 지붕의 긴 조명 (cm)\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 청록, 1 짙은 청록, 2 짙은 갈색)\n")
        out.write("constexpr int16 GocheokRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs))

if PREVIEW:
    import mathutils
    kit.COL.update(grass="4C7A38", soil="A3683F", s0="4F8F94", s1="2F5F68", s2="4A3030")
    g, chairs = Mesh("ground"), Mesh("chairs")
    g.quad((-40, -75, 0), (135, -75, 0), (135, 75, 0), (-40, 75, 0), "grass")
    for c, r, z in (((18.44, 0), 29, 0.004), ((0, 0), 4, 0.02), ((18.44, 0), 2.74, 0.03)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if r < 5 or p[0] > abs(p[1]) - 3:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.9, 0, 0.01), (19.4, -17.5, 0.01), (36.9, 0, 0.01), (19.4, 17.5, 0.01), "grass")
    for s in (1, -1):
        g.beam((3, 3 * s, 0.0), (70, 70 * s, 0.0), 0.12, "gcline")
    for p, q, n, t in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for k in range(n):
            e = k / max(1, n - 1)
            chairs.box((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e, p[2] + 0.45), (0.42, 0.22, 0.7), yaw, f"s{t}")
    chairs.box((BX + 0.1, 0, BZ), (0.1, BW, BH), 0, "gcled")
    g.build()
    chairs.build()
    for m in bpy.data.materials:
        b = m.node_tree.nodes["Principled BSDF"]
        if m.name.startswith("net_"):
            b.inputs["Alpha"].default_value = 0.06
        if m.name.startswith(("gcmem_", "lamp_", "gcslit_")):
            b.inputs["Emission Color"].default_value = m.diffuse_color
            b.inputs["Emission Strength"].default_value = 1.1 if m.name.startswith("gcmem") else 6.0
    sc = bpy.context.scene
    sc.render.engine, sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", "CPU", 24, False
    sc.render.resolution_x, sc.render.resolution_y = 1280, 853
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    for p in LAMPS:
        lo = bpy.data.objects.new("l", bpy.data.lights.new("l", "POINT"))
        lo.data.energy, lo.data.shadow_soft_size, lo.location = 45000, 3, (p[0] * 0.9 + 4, -p[1] * 0.85, p[2] - 5)
        bpy.context.collection.objects.link(lo)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    bpy.context.collection.objects.link(cam)
    sc.camera, cam.data.clip_end = cam, 8000
    only = os.environ.get("KBU_PREVIEW", "").split()
    W = (-25.13, 24.77, 9.505)                        # 2017년 전경 사진을 찍은 자리
    look = lambda p, yaw, pit: (p[0] + 100 * math.cos(yaw) * math.cos(pit), p[1] + 100 * math.sin(yaw) * math.cos(pit), p[2] + 100 * math.sin(pit))
    for name, eye, to, lens in (("wbc", W, look(W, -0.422, -0.093), 36 * 1462 / 1920), ("p12", (-18.7, 0, 2.65), look((-18.7, 0, 2.65), 0, 0.148), 36 * 1617 / 1920), ("main", (-59, 0, 26.8), (70, 0, 11.5), 20), ("top", (45, 0.1, 47), (45, 0, 0), 11),
                                ("in15", (-12, -34, 13), (70, 25, 14), 24), ("infield", (60, 0, 12), (-40, 0, 12), 16), ("first", (14, -7, 5.2), (23, 45, 5.6), 18), ("mark", (-21, 0, 10), (-7, 0, 0), 30), ("pole", (30, 20, 6), (90, 70, 12), 22)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        sc.render.resolution_y = 960 if name == "wbc" else 853
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)

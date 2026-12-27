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
import ads

art = ads.Ads("Gocheok")

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None

# 같은 이름의 재질은 구장끼리 함께 쓴다. 이 구장에만 있는 색은 이름에 gc 를 붙인다
kit.COL.update(steel="C4C8CA", net="20242A", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6",
               gcconc="7E7D78", gcstep="6C6D6A", gcwall="C3C2BC", gcbeige="C9C5B9", gcblack="14161A", gcdark="2A2D31", gcledge="55595B", gcglass="5D6B75", gcclub="6E4232", gcroom="8E7F68",
               gcrail="7F8B93", gctruss="616A6C", gctrussb="879092", gcplate="737B7D", gcyellow="E2B42A", gcred="8A1F3D", gcburg="7A1B3A", gcnavy="1E2C4E", gcpad="1F2A4D", gcpadb="101F36", gcmark="ECECE8", gcblue="24489A",
               gcmem="E6D8C0", gcmemb="D5C6AC", gcmemc="C2B196", gcstair="A8A69F", gcpadc="0A1524", gcseam="7C6C56", gcwin="1B1F22", gcmull="7C8382", gcslit="F6EFE0", gcroof="50514D", gcroofb="454643", gclouver="5F605B", gclouverb="4C4E4B", gcslat="8A8C86", gcgap="C9CCC2", gcskin="C3C7CA",
               gclamp="F2F5FF", gcboard="8E1C46", gcboardb="6A1234", gcboardt="FFFFFF", gctrack="C9503C", gcline="ECEAE2", gcgrassa="476430", gcgrassb="537139", gcgrassm="4D6A34", gcrake="85482D", gcwear="7D452C", gcdry="925438", gcscreen="0F1116", gcled="F3D9A0",
               gcmarka="5A0016", gcmarkb="EC008C", gcmarkc="FFFFFF", gcmarkd="CFD1D3")
kit.COL.update(gctop="4E6CB5", gcstage="B2282F", gcrose="E8A0B8", gcgold="E0A030", gccloth="E6E6E2", gcflag="BD325E", gctar="626969", gcsky="50677B", gcpaint="D9D6C9", gcstoneb="98938A")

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
        return 30 + (R-15) * math.cos(a), (R-15) * math.sin(a), z

    @staticmethod
    def out(t):
        return math.radians(180 - t)

    @staticmethod
    def speed(R, t):
        return math.radians(R-15)

    @staticmethod
    def cuts(t0, t1):
        return sorted({t0, t1} | {2.5 * i for i in range(-40, 41) if t0 < 2.5 * i < t1})

# OSM 258637347, EPSG:5186 → 경위도 → gocheok_map.local. 폴 뒤는 펜스와 철골 여유를 우선한다.
PLAN = [(-66.9, 28.4), (-71.9, 8.8), (-71.7, -9.0), (-68.2, -26.6), (-58.5, -43.0), (-39.6, -55.6), (-25.5, -63.4), (-8.0, -70.4), (2.2, -73.3), (18.3, -75.0), (32.4, -74.9), (44.3, -72.3), (58.2, -69.3), (85.4, -58.6), (113.0, -44.7), (121.4, -39.6), (127.7, -31.7), (133.5, -22.5), (140.1, -9.3), (142.8, 0.9), (141.6, 15.3), (138.5, 27.2), (134.4, 35.9), (128.5, 41.6), (113.9, 50.4), (96.5, 56.8), (79.8, 62.8), (57.0, 69.3), (27.8, 74.3), (9.3, 74.6), (-9.5, 72.0), (-28.1, 66.6), (-42.0, 58.8), (-56.4, 46.6), (-66.9, 28.4)]


def plan(p):
    c, s = math.cos(math.radians(p)), math.sin(math.radians(p))
    for (x, y), (u, v) in zip(PLAN, PLAN[1:]):
        a, b = c*y - s*(x-45), c*v - s*(u-45)
        if a*b <= 0 and a != b:
            r = (x-45+(u-x)*a/(a-b))*c + (y+(v-y)*a/(a-b))*s
            if r > 0:
                # 외야 앞줄의 원호를 감싸고 날개와 만나는 곳에서 지도 선으로 복귀
                arc = 3.9*c + math.sqrt(76.9**2 - (3.9*s)**2)
                upper = min(94, 105-abs(math.degrees(math.atan2(s,c)))*.52)
                return max(r, upper, arc - max(0, 55-(45+arc*c))*.095)
    raise ValueError(p)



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
# 본부석 LED. 화면 내용은 확인되지 않음
sheet(shell, Infield, 23.42, .09, 23.42, 1.02, -24, 24, "gcscreen", "in")
for t in range(-24,25,4):
    shell.beam(Infield.at(23.4,t,.09), Infield.at(23.4,t,1.02), .018, "gcdark")



def edge(r):
    """날개 끝: 바깥벽을 따라 비스듬히 잘린다 [배치도]"""
    t = END
    while t > 80 and any(not inside(*Infield.at(r+1,s*t)[:2], 2.1) for s in (-1,1)):
        t -= .25
    return t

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
doors2 = [(a + b) / 2 for a, b in zip(half[:11:2], half[1:11:2])]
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
    sheet(shell, Infield, RB, ZB, RB + 1.0, ZB, *sgn(NEARB, edge(RB)), "gcconc", "up")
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
    sheet(shell, Infield, 23.9, roofline(23.9), 29.15, roofline(29.15), lo, hi, "gctop", "up")
    sheet(shell, Infield, 23.9, 2.12, 29.15, 2.6, lo, hi, "gcdark", "down")
    sheet(shell, Infield, 23.9, 2.05, 23.9, 2.32, lo, hi, "gcwall", "in")

    # 그라운드에서 볼 때 왼쪽에서 오른쪽으로 t가 감소한다
    for j in range(3):
        a, b = hi-9.5*j, hi-9.5*(j+1)
        key = f"dug{j}"
        if key in art.tiles:
            art._draw(shell, key, [Infield.at(r,t,roofline(r)+.025) for r,t in
                                   ((24,a),(26,a),(26,b),(24,b))], False)
    for j in range(7):
        t = hi-(hi-lo)*(j+.5)/7
        n = Infield.out(t)+math.pi
        art.panel(shell,"rear",Infield.at(28.86,t,1.47),n,2.04,(hi-lo)/7)
        shell.box(Infield.at(24.15,t,1.05),(.18,4.07,.22),n,"gcyellow")
        art.panel(shell,"aux35",Infield.at(24.04,t,1.05),n,.21,3.15)
        art.panel(shell,"aux36",Infield.at(24.05,t,.53),n,.72,3.0)
    shell.box(Infield.at(27.6,lo+.65,1.04),(.85,1,2),n,"gcblue")
    art.panel(shell,"aux37",Infield.at(27.15,lo+.65,1.25),n,.86)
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
    for j in range(8):
        t = s*(DUG[1]+3.5+j*6.4)
        if abs(t) < FAR-3:
            key = ("aux28","aux29") if s>0 else ("aux30","aux31")
            art.panel(shell, "of26" if s<0 and j==7 else key[j%2], Infield.at(25.86,t,.89),
                      Infield.out(t)+math.pi,1.47,5.9)

    lo, hi = sgn(*CHEER)                              # 응원단상: 1루 적색 [사진 2026]
    st = (lo + hi) / 2
    slab(shell, Infield, 26.35, 29.1, 0.9, 1.80, lo, hi, "gcwall", "gcstage" if s>0 else "gcblue")
    if s>0:
        for e in (-5,-2,1,4):
            shell.box(Infield.at(27.75,st+e,1.816),(2.3,.48,.02),Infield.out(st)+.36,"gcblack")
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
sheet(shell, Infield, R2B - 0.6, 14.6, R2B + 12, 14.6, -NEARB, NEARB, "gcwall", "down")
sheet(shell, Infield, R2B - 0.6, 14.6, R2B - 0.6, 15.3, -NEARB, NEARB, "gcwall", "in")
sheet(shell, Infield, R2B - 0.6, 15.3, R2B + 12, 15.3, -NEARB, NEARB, "gcledge", "up")

# --- 위층(3층 앞줄 + 4층) [배치도] ---
def deck_end(R, off=2.0):
    t = 92.0
    while t > 30:
        x, y, _ = Deck.at(R, t)
        if inside(x, y, off) and inside(x, -y, off) and x < 26:
            return t
        t -= 0.5
    return t

RD, DD, HD = 79.0, 0.85, 0.42
Z3F, R4, D4, N4, Z4, H4 = 18.0, 84.8, 0.82, 18, 20.9, 0.52
half4 = [5.0 + 10.0 * i for i in range(9)]
AISLE4 = sorted([*half4, *(-t for t in half4)])
doors4 = [10.0 * i for i in range(-8, 9)]
E3 = deck_end(R4)
stand("3층", Deck, RD, DD, 5, Z3F, HD, -E3, E3, AISLE4, lambda k, t: TEAL, deep=0.2)
zc = Z3F + HD * 4
sheet(shell, Deck, RD + DD * 5, zc, R4, zc, -E3, E3, "gcstep", "up")
rail(shell, Deck, R4 - 0.06, Z4 - 0.3, -E3, E3, 1.1)
hole4 = lambda k, t: k < 4 and any(abs(t - d) * Deck.speed(86, t) < 1.75 for d in doors4)
end4 = lambda k: min(E3, deck_end(R4 + D4 * (k+1)))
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
for k in range(N4):
    a, b = R4+D4*k, R4+D4*(k+1)
    ta,tb = end4(k),end4(k+1)
    for s in (-1,1):
        for i in range(36):
            face(shell, [Deck.at(r, s*t*j/36, 14.8+(r-R4)*.46) for r,t,j in
                         ((a,ta,i),(a,ta,i+1),(b,tb,i+1),(b,tb,i))], "gcconc", DOWN)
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
for i in range(-int(E3/9.6), int(E3/9.6)+1):                                # 앞면에 매단 카메라함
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

# 담장 꺾임을 모두 유지하고 양 폴 사이의 실측 경로 길이에 맞춘다.
distance = [0.]
for a,b in zip(outfield,outfield[1:]):
    distance.append(distance[-1]+math.dist(a,b))


def section(start, width):
    path = []
    lo, hi = start*distance[-1]/181, (start+width)*distance[-1]/181
    for a,b,p,q in zip(distance,distance[1:],outfield,outfield[1:]):
        if a < hi and b > lo:
            for u in (max(a,lo), min(b,hi)):
                point = over(tuple(x+(y-x)*(u-a)/(b-a) for x,y in zip(p,q)), -.085)
                if not path or math.dist(point,path[-1])>1e-5:
                    path.append(point)
    return path


slots = [(2.4,4.7),(7.9,4.9),(14.1,3.7),(19.1,4.9),(30.8,3.6),(35.5,5),(41.3,4.6),
         (46.6,4.9),(52.3,4.4),(57.6,4.7),(63.2,4.4),(68.7,4.3),(74.4,4.1),(101.4,4.3),
         (106.6,5.1),(112.6,4.7),(118,5),(123.7,4.9),(129.6,4.8),(135.1,5.1),(140.9,4.9),
         (146.6,4.7),(153.1,3.8),(158,5),(163.8,5.1),(169.4,5)]
for i,(start,width) in enumerate(slots,1):
    art.wall(shell,f"of{i:02}",section(start,width),.5,3.5)
for d, w in ((0, "122m"), (-44.35, "99m"), (44.35, "99m")):

    (x, y), n = on_fence(d, 0.14)
    shell.text(w, (x, y, WALL_H * 0.78), n, 0.55, "gcyellow")
for s in (1, -1):                                     # 폴대와, 폴에서 관중석 앞담으로 이어지는 벽
    x, y = fence_at(45 * s)
    for z in range(0, 27, 3):
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.40, "gcyellow")
    for i in range(22):                               # 폴 안쪽의 그물 틀
        shell.beam((x + 0.25, y + 0.25 * s, 5 + i), (x + 0.75, y - 0.30 * s, 5 + i), 0.04, "gcyellow")
    shell.beam((x + 0.75, y - 0.30 * s, 5), (x + 0.75, y - 0.30 * s, 26), 0.05, "gcyellow")
    e = Infield.at(25.9, s * FAR)[:2]
    both(shell, [(x, y, 0), (*e, 0), (*e, WALL_H), (x, y, WALL_H)], "gcpad")
    path = [(x,y),e] if s>0 else [e,(x,y)]
    art.wall(shell,"aux27",[over(p,-.08) for p in path],.9,3.1)
    q = [Outfield.at(74.5, s*t)[:2] for t in (58,62,66,69,72,74,76,78,80,82,84)]
    for a,b in ((2,5),(6,8)):
        pts = [over(p,-.09) for p in q[a:b+1]]
        art.wall(shell,"aux32",pts if s>0 else pts[::-1],4.52 if a==2 else 4.83,5.95 if a==2 else 5.64)
    for u in q:
        shell.beam((*u,0),(*u,3.95),.16,"gctruss")
    for u, v in zip(q, q[1:]):
        both(shell, [(*u, WALL_H - 0.2), (*v, WALL_H - 0.2), (*v, 6.2), (*u, 6.2)], "gcnavy")
        shell.beam((*u, 6.25), (*v, 6.25), 0.16, "gcwall")

# --- 외야 관중석 [배치도·사진] ---
def out_end(r, cap):
    while cap > 10 and any(not inside(*Outfield.at(r,s*cap)[:2], 2.25) for s in (-1,1)):
        cap -= .25
    return cap


OF0, EYE = 74.3, 9.3
for s in (-1,1):
    span = lambda a,b: tuple(sorted((s*a,s*b)))
    for name,r,z,n,h,cap in (("외야 1층",OF0,3.95,6,.42,57),("외야 2층",80.5,7.5,5,.48,39)):
        ends = [out_end(r+.82*(k+1),cap) for k in range(n)]
        aisles = [s*(EYE+6.4*i) for i in range(1,8)]
        stand(name,Outfield,r,.82,n,z,h,*span(EYE,cap),aisles,lambda k,t:TEAL,
              deep=z if r==OF0 else 1.45,clip=lambda k:span(EYE,ends[k]))
        rail(shell,Outfield,r-.08,z,*span(EYE,ends[0]),.95)
        for k,end in enumerate(ends):
            for t in (EYE,end):
                both(shell,[Outfield.at(r+.82*j,s*t,u) for j,u in
                            ((k,0),(k+1,0),(k+1,z+k*h+.65),(k,z+k*h+.65))],
                     "gcblack" if t==EYE else "gcwall")
    sheet(shell,Outfield,79.22,6.05,80.5,6.05,*span(EYE,out_end(80.5,42)),"gcstep")
    sheet(shell,Outfield,84.6,9.42,84.6,14.5,*span(EYE,out_end(84.6,39)),"gcwall","in")
    for i in range(3):
        f,a = local(Outfield,84.5,s*(12.5+6.4*i),9.42)
        shell.box(f(0,0,1.7),(.15,4,3.4),a,"gcblack")
        shell.box(f(-.1,0,1.15),(.08,3.7,2.3),a,"gcroom")
        shell.box(f(-.2,0,3),(.16,1.6,.18),a,"lamp")
        shell.box(f(-.2,0,3.55),(.2,1.2,.34),a,"exit")
    shell.beam(Outfield.at(74.3,s*EYE,4),Outfield.at(81,s*EYE,12.6),.2,"gcdark")
sheet(shell,Outfield,74.3,4,81,12.6,-EYE,EYE,"gcblack")
sheet(shell,Outfield,81,12.6,81,16.5,-EYE,EYE,"gcblack","in")
for k in range(1,7):
    r = 74.3+6.7*k/7
    ts = Outfield.cuts(-EYE,EYE)
    for a,b in zip(ts,ts[1:]):
        shell.beam(Outfield.at(r,a,4.05+8.6*k/7),Outfield.at(r,b,4.05+8.6*k/7),.055,"gcdark")

# 상층은 아래층 위로 내밀고 뒤쪽부터 폭을 줄인다.
UPT = 32.
sheet(shell,Outfield,75.6,14.4,75.6,16.4,-UPT,UPT,"gcwall","in")
sheet(shell,Outfield,75.6,16.4,75.95,16.4,-UPT,UPT,"gcwall")
sheet(shell,Outfield,75.95,15.6,75.95,16.4,-UPT,UPT,"gcwall","out")
sheet(shell,Outfield,75.95,15.6,76.6,15.6,-UPT,UPT,"gcstep")
sheet(shell,Outfield,75.6,14.4,84.6,14.5,-UPT,UPT,"gcconc","down")
rail(shell,Outfield,75.75,16.4,-UPT,UPT,.45,bars=1)
aisles = [s*(2.9+5.4*i) for s in (-1,1) for i in range(6)]
stand("외야 3층",Outfield,76.6,.82,3,15.6,.45,-UPT,UPT,aisles,lambda k,t:TEAL,deep=1.1)
sheet(shell,Outfield,79.06,16.5,80.2,16.5,-UPT,UPT,"gcstep")
rail(shell,Outfield,80.1,16.5,-UPT,UPT)
doors = [s*t for s in (-1,1) for t in (16,26.6)]
limits = [out_end(80.2+.82*(k+1),UPT) for k in range(9)]
stand("외야 4층",Outfield,80.2,.82,9,17.7,.6,-UPT,UPT,aisles,lambda k,t:TEAL,
      lambda k,t: abs(t)<8.8 and k>2 or k<3 and any(abs(t-d)<1.15 for d in doors),
      deep=1.2,clip=lambda k:(-limits[k],limits[k]))
for t in doors:
    portal(Outfield,80.22,t,17.7,.82,.6,3,"gcdark")
for s in (-1,1):
    for k in range(9):
        both(shell,[Outfield.at(80.2+.82*j,s*limits[k],z) for j,z in
                    ((k,14.5),(k+1,14.5),(k+1,18.7+.6*k),(k,18.7+.6*k))],"gcwall")
    for i in range(9):
        t = s*(1.7+3.6*i)
        shell.beam(Outfield.at(75.56,t,14.4),Outfield.at(75.56,t,16.4),.055,"gcledge")
        shell.beam(Outfield.at(75.6,t,14.25),Outfield.at(84.6,t,14.36),.29,"gcbeige")
        shell.beam(Outfield.at(75.49,t,14.29),Outfield.at(75.75,t,14.29),.18,"lamp")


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
        shell.beam(Infield.at(26.05, p, roofline(26.05) + 0.02), Infield.at(29.1, p, roofline(29.1) + 0.02), 0.07, "gcpadb")      # 지붕 판의 이음

# --- 전광판 [사진에서 잰 값] ---
# 화면은 게임이 이 앞면에 붙인다. 좌표는 BOARD.md 참조.
BX, BW, BH, BZ = 131., 24., 7.5, 26.
shell.box((BX+.7,0,BZ),(1.2,BW+.8,BH+.8),0,"gcscreen")
for x in (BX+.11,BX+1.29):
    both(shell,[(x,-12.4,21.86),(x,12.4,21.86),(x,10.9,18.85),(x,-10.9,18.85)],"gcscreen")
for s in (-1,1):
    both(shell,[(x,s*y,z) for x,y,z in ((BX+.11,12.4,21.86),(BX+1.29,12.4,21.86),
                (BX+1.29,10.9,18.85),(BX+.11,10.9,18.85))],"gcscreen")
    shell.beam((BX+1,s*8,16.5),(BX+1,s*8,29),.38,"gctruss")
    shell.beam((BX+1,s*8,27),Wall.at(-1,s*5,31),.25,"gctruss")
shell.box((BX+.6,0,30.7),(.8,4,1.2),0,"gcscreen")
shell.text("19:07",(BX+.14,0,30.7),math.pi,.8,"gcled")
TWIN = ((109.,42.),(88.,60.52))
for s in (-1,1):
    (x0,y0),(x1,y1) = ((x,y*s) for x,y in TWIN)
    n = math.atan2(-(x1-x0),y1-y0)
    if math.cos(n)*x0 + math.sin(n)*y0 > 0:
        n += math.pi
    at = lambda o,u,z: ((x0+x1)/2+math.cos(n)*o+math.sin(n)*u,
                        (y0+y1)/2+math.sin(n)*o-math.cos(n)*u,z)
    shell.box(at(-.55,0,22),(1.1,28.6,13),n,"gcscreen")
    shell.box(at(.018,0,22),(.03,28,12.4),n,"gcdark")
    shell.box(at(-.2,0,13),(.42,28,5),n,"gcrose" if s<0 else "gcgold")
    art.panel(shell,"zone1" if s<0 else "zone2",at(.045,0,13),n,5,28)
    for e in (-1,1):
        shell.box(at(-.45,e*s*11,29.45),(.76,6.4,2),n,"gcscreen")
    shell.text("GOCHEOK",at(0,11*s,29.88),n,.52,"gcmark")
    shell.text("SKY DOME",at(0,11*s,29.05),n,.88,"gcmark")
    shell.text("19:07",at(0,-11*s,29.45),n,1.1,"gcled")
    for i in range(-3,4):
        shell.beam(at(-1.2,i*4,11),at(-1.2,i*4,28.5),.25,"gctruss")
        p = at(-1.2,i*4,24)
        angle = math.degrees(math.atan2(p[1],p[0]-45))
        shell.beam(p,Wall.at(-.5,angle,26),.18,"gctruss")


# --- 바깥벽과 드러난 철골 [사진] ---
cols, t = [0.0], 0.0
while t < 180:
    t += 8.6 / Wall.speed(0, t + 2)
    cols.append(t)
cols = [c * 180 / cols[-1] for c in cols]
cols = sorted({*cols, *(-c for c in cols[1:])})
IN = -1.35                                             # 안쪽 기둥면
for a, b in zip(cols, cols[1:]):
    mid, m = (a + b) / 2, abs((a + b) / 2)
    zt0, zt1 = wall_top(a), wall_top(b)
    sp, o = Wall.speed(0, mid) * (b - a), Wall.out(mid)
    for z0, z1, c in ((0, 13.0, "gclouver"), (13.0, 20.0, "gclouver"), (20.0, 50.0, "gclouver")):        # 뒤의 어두운 벽
        face(roof, [Wall.at(0, a, z0), Wall.at(0, b, z0), Wall.at(0, b, min(z1, zt1)), Wall.at(0, a, min(z1, zt0))], c, (-math.cos(o), -math.sin(o), 0))
    # 외피의 하부 출입구와 유리 띠
    for za,zb,key in ((.15,4.55,"gctar"),(4.66,8.25,"gcsky"),(8.25,8.68,"gcpaint"),
                      (9.15,12.55,"gcglass"),(12.55,13.12,"gcstoneb"),(15,15.3,"gcstoneb")):
        face(roof,[Wall.at(.55,a,za),Wall.at(.55,b,za),Wall.at(.55,b,zb),Wall.at(.55,a,zb)],
             key,(math.cos(o),math.sin(o),0))
    for j in range(4):
        roof.beam(Wall.at(.56,a+(b-a)*j/4,.1),Wall.at(.56,a+(b-a)*j/4,12.55),.14,"gcskin")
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
    if a < 18 < b or a < -18 < b:
        f,oo = local(Wall,IN-.6,mid,26.8)
        roof.box(f(0,0),(.08,6,1.8),oo,"gcnavy")
        roof.box(f(-.07,-2.6),(.04,.35,.5),oo,"gcred")
        for e in (-2.5,2.5):
            roof.beam(f(0,e),f(2.4,e),.09,"steel")


for s in (1, -1):                                     # 큰 전광판 밑의 촘촘한 철골 [사진 2017]
    (x0, y0), (x1, y1) = ((x, y * s) for x, y in TWIN)
    at = lambda e, z: (x0 + (x1 - x0) * e + 1.0, y0 + (y1 - y0) * e + 1.2 * s, z)
    for k in range(8):
        roof.beam(at(k / 8, 6), at(k / 8, 16), 0.22, "gctruss")
        for z0, z1 in ((6, 11), (11, 16)):
            roof.beam(at(k / 8, z0), at((k + 1) / 8, z1), 0.16, "gctruss")
            roof.beam(at((k + 1) / 8, z0), at(k / 8, z1), 0.16, "gctruss")
            roof.beam(at(k / 8, z0), at((k + 1) / 8, z0), 0.16, "gctruss")
for s, order in ((-1,(3,2,1)), (1,(4,5,6,7))):
    bays = [(a,b) for a,b in zip(cols,cols[1:]) if s*(a+b)/2>74]
    for i,(a,b) in zip(order,sorted(bays,key=lambda p:abs(sum(p)))):
        mid = (a+b)/2
        f,n = local(Wall,IN-.7,mid,22)
        for z in (-6.5,6.5):
            roof.beam(Wall.at(IN,a,22+z),Wall.at(IN,b,22+z),.13,"steel")
            for e in (-3.4,3.4):
                roof.beam(f(0,e,z),f(.8,e,z),.08,"steel")
        art.panel(shell,f"hang{i}",f(0,0),n+math.pi,13,7)


# --- 돔 지붕 [사진에서 잰 값] ---
EA, EB, RINGZ = 62.5, 52.0, 50.0                      # 가운데 천막: 125 x 104m 타원, 가장자리 높이 50m, 꼭대기 67m [공표: 서울시 2022 견학 기사]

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
        roof.beam(skin(t,s0,-.53),skin(t+5,s0,-.53),.095,"gcslat")
        if k==0:
            face(roof,[Wall.at(1.35,t,wall_top(t)-.6),Wall.at(1.35,t+5,wall_top(t+5)-.6),
                       skin(t+5,.04,-.5),skin(t,.04,-.5)],"gcskin",UP)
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
            face(roof, [(x, y, z + 0.12) for x, y, z in q], "gccloth", UP)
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
# 깃대 없이 철골에 단 세 장. 공통 도안에서 국기만 사용한다.
def hanging_flags():
    import numpy as np
    target = os.path.join(OUT,"ParkFlags_Gocheok.png")
    os.makedirs(OUT,exist_ok=True)
    im = bpy.data.images.new("ParkFlags",1024,1024,alpha=False)
    im.colorspace_settings.name = "Non-Color"
    data = np.ones((1024,1024,4),np.float32)
    data[192:832,32:992,:3] = ads.paint_korea(640,960)/255
    im.pixels.foreach_set(data[::-1].ravel())
    im.filepath_raw,im.file_format = target,"PNG"
    im.save()
    shell.beam((132,-8,33.86),(132,8,33.86),.11,"steel")
    for y in (-7,7):
        shell.beam((132,y,33.86),Wall.at(-1,5 if y>0 else -5,34),.12,"steel")
    for y,c in ((-5,"gcflag"),(0,"gcmark"),(5,"gcblack")):
        pts = [(132,y+d,z) for d,z in ((-1.75,31.5),(-1.75,33.83),(1.75,33.83),(1.75,31.5))]
        if y:
            both(shell,pts,c)
        else:
            ads.face(shell,"parkflags",target,pts,[(u/1024,v/1024) for u,v in
                     ((32,192),(32,832),(992,832),(992,192))])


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
    ring(MOUND, 0, 18.6 + 1.16 * k, 19.1 + 1.16 * k, 0.0060, "gcrake", 120, lambda p: p[0] > 12 and p[0] > abs(p[1])+.1)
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
for p, q in zip(outfield, outfield[1:]):              # 붉은 주황 워닝트랙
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
    for t0, t1 in zip(ts, ts[1:]):                    # 관중석을 따라 도는 붉은 주황 띠
        back = 24.3 if (t0 + t1) / 2 < DUG[1] else 26.7
        r0, r1 = (19.3 + 2.4 * min(1.0, max(0.0, (t - DUG[1]) / 20)) for t in (t0, t1))
        band = [Infield.at(r0, s * t0, 0.0130), Infield.at(back, s * t0, 0.0130), Infield.at(back, s * t1, 0.0130), Infield.at(r1, s * t1, 0.0130)]
        if t0 < 60 or keep(band[0]) and keep(band[3]):
            face(field, band, "gctrack", UP)
        elif keep(band[1]) or keep(band[2]):
            face(field, [cut(band[0], band[1]), band[1], band[2], cut(band[3], band[2])], "gctrack", UP)
    sheet(field, Outfield, FR + 0.4, 0.02, 75.0, 0.02, *sorted((0, s * 86)), "gcstep", "up")     # 담장 뒤의 바닥
    x, y = fence_at(45 * s)                           # 폴 옆의 세모
    e = Infield.at(25.9, s * FAR)[:2]
    face(field, [(x, y, 0.0133), (x - 2.6, y - 2.5 * s, 0.0133), (*e, 0.0133), ((x + e[0]) / 2, (y + e[1]) / 2, 0.0133)], "gctrack", UP)
    for (u0, o0), (u1, o1) in (((20.5, 4.6), (20.5, 7.6)), ((26.6, 4.6), (26.6, 7.6)), ((20.5, 4.6), (26.6, 4.6))):   # 코치석
        w = 0.05
        du, do = (w, 0) if u0 == u1 else (0, w)
        face(field, [foul(u0 - du, o0 - do, s, 0.016), foul(u1 - du, o1 - do, s, 0.016), foul(u1 + du, o1 + do, s, 0.016), foul(u0 + du, o0 + do, s, 0.016)], "gcline", UP)
face(field, [foul(13.72, 0.91, 1, 0.0125), foul(27.43, 0.91, 1, 0.0125), foul(27.43, 0.99, 1, 0.0125), foul(13.72, 0.99, 1, 0.0125)], "gcline", UP)     # 1루 쪽 주자 레인
for s in (-1,1):
    art.ground(field,"aux33" if s<0 else "aux34",foul(13.4,6.2,s,.029),
               -s*math.pi/4,2.25,12.4)



# --- 주변. OSM 건물과 도로, 60m 지형 격자. 높이 없는 건물은 용도와 면적으로 어림 ---
def surroundings(m):
    import mathutils
    with open(os.path.join(HERE, "gocheok_map.json"),encoding="utf8") as source:
        data = json.load(source)
    grid, size, step = data["ground"], data["half"], data["step"]
    kit.COL.update(gcground="81916D", gcgrass="729157", gcasphalt="575A60", gcriver="4B7A87",
                   gcpark="719655", gcstone="B6B2A9", gcclay="AC8874", gctar="626969",
                   gcpaint="D9D6C9", gcsky="50677B", gcplaza="C8BFB0", gcstoneb="98938A",
                   gcbrick="9D6954", gcpine="425F42", gcwater="577D85")

    def land(x,y):
        x,y = [max(0,min((v+size)/step,len(grid)-1.001)) for v in (x,y)]
        i,j = int(x),int(y)
        a,b = x-i,y-j
        return -.38 + ((1-a)*grid[i][j]+a*grid[i+1][j])*(1-b)+((1-a)*grid[i][j+1]+a*grid[i+1][j+1])*b

    def polygon(p,z,color):
        loop = [mathutils.Vector((x,y,z)) for x,y in p]
        for tri in mathutils.geometry.tessellate_polygon([loop]):
            a,b,c = [tuple(loop[v] if isinstance(v,int) else v) for v in tri]
            face(m,[a,b,c,tuple((x+y)/2 for x,y in zip(c,a))],color,UP)

    def block(p,base,top,color,cap):
        polygon(p,top,cap)
        sign = 1 if sum(x*v-y*u for (x,y),(u,v) in zip(p,p[1:]+p[:1]))>0 else -1
        for (x,y),(u,v) in zip(p,p[1:]+p[:1]):
            if math.hypot(u-x,v-y)<.1:
                continue
            wall = [(x,y,base),(u,v,base),(u,v,top),(x,y,top)]
            m.quad(*(wall if sign>0 else wall[::-1]),color)

    for x in range(-1080,1080,20):
        for y in range(-1080,1080,20):
            m.quad(*[(u,v,land(u,v)) for u,v in ((x,y),(x+20,y),(x+20,y+20),(x,y+20))],"gcground")

    for a in data["areas"]:
        p = a["p"]
        if len(p)<3 or min(math.hypot(*v) for v in p)>900:
            continue
        color = {"park":"gcpark","parking":"gcstoneb","water":"gcwater"}.get(a["kind"],"gcgrass")
        if len(p)<120 and max(math.hypot(*v) for v in p)<1000:
            polygon(p,max(land(*v) for v in p)+.075,color)

    def strip(a,b,width,z0,z1,color,offset=0):
        x,y = a
        u,v = b
        d = math.dist(a,b)
        nx,ny = (y-v)/d,(u-x)/d
        def point(x,y,z,w):
            return x+nx*w,y+ny*w,z
        l,r = offset-width/2,offset+width/2
        m.quad(point(x,y,z0,l),point(u,v,z1,l),point(u,v,z1,r),point(x,y,z0,r),color)

    for road in data["roads"]:
        kind = road["kind"]
        if road.get("tunnel") in ("yes","building_passage") or kind=="subway":
            continue
        rail = kind=="rail"
        width = {"river":76,"stream":15,"rail":3.3,"primary":12,"trunk":13,
                 "secondary":9,"service":4,"residential":5}.get(kind,6)
        for p,q in zip(road["p"],road["p"][1:]):
            length = math.dist(p,q)
            if length<.1 or min(math.hypot(*p),math.hypot(*q))>980:
                continue
            steps = max(1,math.ceil(length/18))
            points = [tuple(x+(y-x)*k/steps for x,y in zip(p,q)) for k in range(steps+1)]
            for a,b in zip(points,points[1:]):
                x,y = [(u+v)/2 for u,v in zip(a,b)]
                if math.hypot(x,y)>990:
                    continue
                if kind in ("river","stream"):
                    for w,c,h in ((width+54,"gcgrass",.09),(width,"gcriver",.16)):
                        strip(a,b,w,land(*a)+h,land(*b)+h,c)
                        if kind=="river" and a==p:
                            loop = [(a[0]+w/2*math.cos(i*math.pi/12),a[1]+w/2*math.sin(i*math.pi/12)) for i in range(24)]
                            polygon(loop,land(*a)+h+.005,c)
                    continue
                # 고척교와 철교는 하천 위를 통과한다.
                bridge = (kind=="primary" and -170<x<-62 and -361<y<-129)
                elevated = bridge or (rail and -375<y<-135 and 100<x<320)
                def grade(p):
                    z = land(*p)+(.46 if rail else .32 if kind=="primary" else .22)
                    if (kind=="primary" and -170<p[0]<-62) or (rail and 100<p[0]<320):
                        z += min(5,max(0,(-p[1]-142)*.085),max(0,(p[1]+355)*.085))
                    return z
                h,k = grade(a),grade(b)
                strip(a,b,width,h,k,"gctar" if rail else "gcasphalt")
                if elevated:
                    for edge_side in (-1,1):
                        shift = edge_side*(width/2-.14)
                        dx = (a[1]-b[1])*shift/math.dist(a,b)
                        dy = (b[0]-a[0])*shift/math.dist(a,b)
                        m.beam((a[0]+dx,a[1]+dy,h-.46),(b[0]+dx,b[1]+dy,k-.46),.85,"gcstoneb")
                    m.box((x,y,(h+k)/2-3.8),(1.45,width*.64,5.2),math.atan2(b[1]-a[1],b[0]-a[0]),"gcconc")
                if rail:
                    for e in (-.72,.72):
                        strip(a,b,.15,h+.12,k+.12,"steel",e)
                    if math.hypot(x,y)<580:
                        for i in range(int(math.dist(a,b)/1.2)):
                            t = (i+.5)*1.2/math.dist(a,b)
                            m.box((a[0]+t*(b[0]-a[0]),a[1]+t*(b[1]-a[1]),h+t*(k-h)+.045),
                                  (.24,2.5,.08),math.atan2(b[1]-a[1],b[0]-a[0]),"gcledge")
                elif width>=9 and math.hypot(x,y)<610:
                    for e in (-1,1):
                        strip(a,b,.16,h+.035,k+.035,"gcpaint",e*(width/2-.24))
                        if bridge:
                            m.beam((a[0]+e*(a[1]-b[1])*width/2/math.dist(a,b),a[1]+e*(b[0]-a[0])*width/2/math.dist(a,b),h+.37),
                                   (b[0]+e*(a[1]-b[1])*width/2/math.dist(a,b),b[1]+e*(b[0]-a[0])*width/2/math.dist(a,b),k+.37),.74,"gcstone")
                        for j in range(0,int(math.dist(a,b)),6):
                            u,v = [tuple(l+(r-l)*min(1,t/math.dist(a,b)) for l,r in zip(a,b)) for t in (j,j+2.7)]
                            if math.dist(u,v)>.01:
                                strip(u,v,.13,h+.05+j*(k-h)/math.dist(a,b),h+.05+(j+2.7)*(k-h)/math.dist(a,b),"gcpaint",e*2)

    rng = random.Random(258637347)
    for b in data["buildings"]:
        p = b["p"]
        if len(p)<3 or b["id"]==842076947:
            continue
        dist = min(math.hypot(*a) for a in p)
        if dist>970:
            continue
        grade = max(land(*a) for a in p)
        height = b["h"] or (rng.choice((36,45,54)) if b["kind"]=="apartments" else rng.choice((9,12,15,18)))
        top = grade+height
        color = rng.choice(("gcstone","gcpaint","gcclay","gcstoneb","gcwall"))
        block(p,grade-12,top,color,"gctar")
        if dist>285:
            continue
        floors = max(1,round(height/3.5))
        for a,c in zip(p,p[1:]+p[:1]):
            length = math.dist(a,c)
            if length<3:
                continue
            m.beam((*a,top),(*c,top),.42,"gcpaint")
            for j in range(floors):
                z = grade+(j+.58)*height/floors
                # 가로 창과 멀리언
                yaw = math.atan2(c[1]-a[1],c[0]-a[0])
                n = max(1,round(length/3.6))
                for i in range(n):
                    x,y = [u+(v-u)*(i+.5)/n for u,v in zip(a,c)]
                    m.box((x,y,z),(length/n*.77,.13,1.74),yaw,"gcsky" if (i+j)%4 else "gcglass")

    # 북동쪽 보행 데크와 동쪽 도로 위의 연결부, 남문 통로
    for p in ([(-98,-37),(-78,-90),(-51,-106),(64,-85),(67,-74),(-14,-68),(-54,-29)],
              [(63,-85),(66,-74),(125,-54),(147,-30),(151,-39),(130,-62)],
              [(129,-32),(150,-44),(158,-19),(158,22),(133,40),(126,29)]):
        block(p,3.85,4.6,"gcstoneb","gcplaza")
        for a,c in zip(p,p[1:]+p[:1]):
            if math.dist(a,c)<.5:
                continue
            m.beam((*a,5.7),(*c,5.7),.11,"gcrail")
            for i in range(math.ceil(math.dist(a,c)/5)):
                x,y = [u+(v-u)*i/math.ceil(math.dist(a,c)/5) for u,v in zip(a,c)]
                m.beam((x,y,4.6),(x,y,5.7),.085,"gcrail")
                if i%3==0 and not (-102<y<-79):
                    m.box((x,y,1.7),(.84,.84,4.4),0,"gcstone")
    for x,y,yaw in ((-71,-56,-2.48),(149,0,0)):
        m.box((x,y,6.55),(6,20,3.9),yaw,"gcstone")
        m.box((x,y,8.65),(8,22,.5),yaw,"gcskin")
        for i in range(-4,5):
            m.box((x+3*math.cos(yaw)-i*2*math.sin(yaw),y+3*math.sin(yaw)+i*2*math.cos(yaw),6.46),
                  (.2,1.72,1.8),yaw,"gcsky")
        for i in range(24):
            t = 9+i*.34
            m.box((x+t*math.cos(yaw),y+t*math.sin(yaw),2.05-i*.1),(.34,12,5-.2*i),yaw,"gcstone")

    # 도로와 나란한 가로수, 보행자 쪽 등주
    for start,end in (((48,-116),(-88,-148)),((77,-109),(149,-102)),((-42,90),(-99,40)),
                      ((-99,40),(-123,-15)),((75,-173),(-75,-189)),((76,-173),(205,-160))):
        for j in range(int(math.dist(start,end)/8)):
            x,y = (v+(w-v)*8*j/math.dist(start,end) for v,w in zip(start,end))
            z = land(x,y)
            if j%5==0:
                m.beam((x,y,z),(x,y,z+6),.16,"gcrail")
                m.box((x,y,z+6),(.8,.4,.18),0,"gcslit")
                continue
            m.beam((x,y,z),(x,y,z+3.8),.31,"bench")
            h = rng.uniform(1.65,2.6)
            for i in range(7):
                def crown(u,r,dz):
                    return x+r*h*math.cos(math.tau*u/7),y+r*h*math.sin(math.tau*u/7),z+3.9+dz*h
                for r0,r1,z0,z1 in ((.32,1,-.9,0),(1,.24,0,1.15)):
                    m.quad(crown(i,r0,z0),crown(i+1,r0,z0),crown(i+1,r1,z1),crown(i,r1,z1),"gcpine" if z0 else "gcgrass")

surroundings(roof)


bpy.ops.wm.read_factory_settings(use_empty=True)
kit.FONT = None
hanging_flags()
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
            if r < 5 or (p[0]+q[0])/2 > abs(p[1]+q[1])/2 - 1:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.9, 0, 0.01), (19.4, -17.5, 0.01), (36.9, 0, 0.01), (19.4, 17.5, 0.01), "grass")
    for s in (1, -1):
        g.beam((3, 3 * s, 0.0), (70, 70 * s, 0.0), 0.12, "gcline")
    for p, q, n, t in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for k in range(n):
            e = k / max(1, n - 1)
            chairs.box((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e, p[2] + 0.45), (0.42, 0.22, 0.7), yaw, f"s{t}")
    chairs.box((BX + 0.1, 0, BZ), (0.1, BW, BH), 0, "gcdark")
    g.build()
    chairs.build()
    for m in bpy.data.materials:
        b = m.node_tree.nodes["Principled BSDF"]
        if os.getenv("GC_FAST"):
            nodes = m.node_tree.nodes
            links = m.node_tree.links
            em = nodes.new("ShaderNodeEmission")
            em.inputs[0].default_value = m.diffuse_color
            if m.name.startswith(("gcskin","gcstone","gctar","gcwall","gcconc","gcpaint","gcclay","gcglass")):
                normal = nodes.new("ShaderNodeNewGeometry")
                dot = nodes.new("ShaderNodeVectorMath")
                dot.operation = "DOT_PRODUCT"
                dot.inputs[1].default_value = (-.26,.21,.2)
                links.new(normal.outputs["Normal"],dot.inputs[0])
                plus = nodes.new("ShaderNodeMath")
                plus.operation = "ADD"
                plus.inputs[1].default_value = .76
                links.new(dot.outputs["Value"],plus.inputs[0])
                links.new(plus.outputs[0],em.inputs[1])
            out = nodes.get("Material Output").inputs[0]
            pic = nodes.get("Image Texture")
            if pic or m.name.startswith("net_"):
                mix = nodes.new("ShaderNodeMixShader")
                links.new(nodes.new("ShaderNodeBsdfTransparent").outputs[0],mix.inputs[1])
                links.new(em.outputs[0],mix.inputs[2])
                mix.inputs[0].default_value = .035
                if pic:
                    links.new(pic.outputs["Color"],em.inputs[0])
                    links.new(pic.outputs["Alpha"],mix.inputs[0])
                links.new(mix.outputs[0],out)
            else:
                links.new(em.outputs[0],out)
        if m.name.startswith("net_"):
            b.inputs["Alpha"].default_value = 0.06
        if m.name.startswith(("gcmem_", "lamp_", "gcslit_")):
            b.inputs["Emission Color"].default_value = m.diffuse_color
            b.inputs["Emission Strength"].default_value = 1.1 if m.name.startswith("gcmem") else 6.0
    sc = bpy.context.scene
    sc.render.engine, sc.cycles.device, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", "CPU", 24, False
    sc.render.resolution_x, sc.render.resolution_y = 1280, 853
    if os.getenv("GC_FAST"):
        sc.cycles.samples = int(os.getenv("GC_FAST"))
        sc.render.use_persistent_data = True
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
    for name, eye, to, lens in (("pitch",(37,0,3),(-14,0,1.3),65), ("plan",(45,0.01,350),(45,0,0),36), ("sky",(-240,-300,390),(40,0,0),36),
                                ("city",(500,-560,420),(-60,-60,0),32),
                                ("home",(-27,0,16),(80,0,11),16),
                                ("left",(20,0,6),(83,-60,16),31),
                                ("right",(20,0,6),(83,60,16),31),
                                ("center",(63,0,9),(130,0,19),38),
                                ("dug",(19,9,3),(11,30,2),22),
                                ("grass",(-12,0,18),(14,0,0),14),
                                ("wall",(70,0,4),(112,32,3),38),
                                ("wbc", W, look(W, -0.422, -0.093), 36 * 1462 / 1920), ("p12", (-18.7, 0, 2.65), look((-18.7, 0, 2.65), 0, 0.148), 36 * 1617 / 1920), ("main", (-59, 0, 26.8), (70, 0, 11.5), 20), ("top", (45, 0.1, 47), (45, 0, 0), 11),
                                ("in15", (-12, -34, 13), (70, 25, 14), 24), ("infield", (60, 0, 12), (-40, 0, 12), 16), ("first", (14, -7, 5.2), (23, 45, 5.6), 18), ("mark", (-21, 0, 10), (-7, 0, 0), 30), ("pole", (30, 20, 6), (90, 70, 12), 22)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        sc.render.resolution_y = 960 if name == "wbc" else 853
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, "preview_" + name + ".png")
        bpy.ops.render.render(write_still=True)

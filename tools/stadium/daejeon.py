"""대전한화생명볼파크(2026년) 모형 생성. 근거와 추정값 구분은 docs/29_DAEJEON_BALLPARK.md. 내야는 수원 모형(suwon.py)의 도구와 틀을 이어받았다.

  blender -b --factory-startup --python tools/stadium/daejeon.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [공표] 구단·보도 자료, [사진] 2025년 홈 뒤 전경과 항공 사진, [느낌] ChatGPT 목표 그림, [어림] 공개 자료 없음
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

# 같은 이름의 재질은 구장끼리 함께 쓴다. 이 구장에만 있는 색은 이름에 dj 를 붙인다
kit.COL.update(djkta="F37321", djktb="0B1F3A", dark="1B1E22", djdark="23272B", djblack="15181C", steel="C4C8CA", black="0C0E11", net="20242A", clear="C8D8DC", rail="22282E", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6", window="66737F", dirt="AE7C58",
               djconc="86837D", djstep="6F716E", djwall="D2D3CF", djbeige="CFC8BA", djpink="D9A3A6", djgreen="B22A35", djrail="3A3F45", djpad="1E2126", djpadb="14161A",
               djroof="F1F0EA", djunder="E9E6DD", djtruss="CFC9BC", djmast="E6E7E4", djred="C21F32", djyellow="E2B43A", djorange="D9692E", djsky="5FB4DC", djnavy="1F2228", djlime="C8102E", djpurple="6B4A9C", djteal="1E8C8A", djscreen="0E1014", djneon="F5E6C8", djroofb="4A4D52", djbrick="9A6450",
               djframer="C9563B", djframeb="78AECB", djwood="9C6A43", djredfloor="A5443E", djclear="C5D6D8", djglass="5D6B75", djroom="8E7F68", djmark="ECEEEC", djledge="4B4F50",
               djturf="4C6331", djturfr="7A4C38", djgrassa="50692F", djgrassb="587434", djtrack="B99A70", djdrag="6B4734", djdry="7A5640", djwet="583B2D", djbronze="3A2F25", djplate="F7F6F2", djnumber="1C1B1A", djrake="83604A", djtrackb="C6A985", djgrime="2B3A2C", djgrimeb="45432F", djlogo="D9A928", djmarka="CE142C", djmarkb="EF3D42", djmarkc="FDBB2F", djmarkd="00483A", djline="E9E7E0", djlawn="5C8A3C", djolive="3D4A2C", djthatch="A68B5A", djbush="35582B",
               djasphalt="55585A", djpave="76777A", djcity="676963", djwood2="3F5A30", djhill="2B4224", djcurb="B9B8B2", djapt="ADA699", djaptd="959089", djaptb="A2A7AA", djaptc="ABA08E", djdome="8FB0CE", djmem="E6E9EC", djtenta="D8D2C2", djtentb="B4313A", djtentc="2E3A4A", djtentd="8C9296", djtente="C2AE8A", djtentf="31405F", djparasol="EBE6D8", djstraw="B0935F", djlog="8A6A48", djmata="B9B2A2", djmatb="5F86A8", djmatc="B5564A", djmatd="7C9A5B", djhousing="3A3F44", djstad="7F8083", djstadb="626367", djdrum="868C92", djpier="A4BBCB", djglassb="4F7C7A", djmemb="C9CCCB", djmastb="5B6166", djroad="4A4D50")

kit.COL.update(djred="E8701E", djyellow="F2781E", djgreen="1E2A44", djpink="2A3550", djbeige="ABACA7", djwall="B0B1AD", djredfloor="2C3446", djnavy="1D2638", djteal="2A3550", djroof="F1F0EA",
               djcanopy="33373D", djcanopyb="3E4248", djglassd="243040", djglassb="2F3B44", djhill="324A3E", djhillb="3B5532", djhillc="6A7E88", djsteel2="3A3E44", djsilver="C9CDD1", djframe="4A5058", djpath="86533A", djapt="A8A196", djaptb="9AA0A4", djaptc="BBAA8E", djaptd="8A867E")
kit.COL.update({"djsteel2": "3A3E44"})
kit.COL.update(djfacade="26394D", djfacadeb="9097A0", djglassg="3B4955", djgold="C39A48", djnavy2="1B2740", djtile="A6D3DB", djpool="5BC3CA", djdeck="C9C6BE",
               djfloata="F3EFE4", djfloatb="4E8B78", djfloatc="F49AC1", djfloatd="F2C94C", djfloate="B9CBE8", djsoil="8A7558", djsoilb="9C8A6B", djschool="E8DADA", djyellowb="D9B84A", djoffice="D9DCDD", djobwall="5E6367", djlawnb="6E8A47", djlawnc="8A9A5B", djseaml="8E949A", djcourt="3F7F5A", djcourtb="2F6B8F", djroofw="E2E3DF", djroofblue="3F6E9C", djroofred="9C4A3C", djroofgr="4F7F62", djcanopyt="A7ACB1", djhouseb="D8D2C4", djhousec="9C8F80", djroofg="5E8A6E", djglasst="5A6E7C", djroomb="C9C2B0", djroofl="C8C9C4", djdomes="7C93A6", djdomew="E4E6E4", djsidewalk="A9A79F", djlampw="F4F1E2",
               djautoa="E9E9E6", djautob="1E2124", djautoc="8E9399", djautod="A3282A", djautoe="2C4A78", djautof="C9C3B4", djdrain="2D4B52", djseamr="C8302E", djgravel="2A2B2D", djpaveline="8E8D88", djmanea="E9554F", djmaneb="F39A3A", djmanec="F4D24B", djmaned="5BC08A", djmanee="6E8FE0", djroad="4A4D50", djorangeb="C65A16", djseam="1A2633", djroofs="B9BDC1", djstone="0E0F11", djstonel="B5B4AF")
runs, seat_count, trees = [], {}, []
rnd = random.Random(2026)
LIGHTS = []
pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_daejeon")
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
ROUND = {c: "djrd" + c.removeprefix("sw") for c in ("steel", "djred", "djnavy", "djmast", "djrail", "djtruss", "djyellow")}     # 둥근 관으로 만드는 기둥과 난간의 색
kit.COL.update({v: kit.COL[k] for k, v in ROUND.items()})
TENTS = ("djtenta", "djtentb", "djtentc", "djtentd", "djtente", "djtentf")


def tube_path(m, pts, r, color, n=18):
    """곡선을 따라 매끈한 관 (틀이 비틀리지 않게 옮겨 가며)"""
    from mathutils import Vector
    V = [Vector(q) for q in pts]
    T = [(V[min(i + 1, len(V) - 1)] - V[max(i - 1, 0)]).normalized() for i in range(len(V))]
    u = T[0].orthogonal().normalized()
    frames = []
    for i, t in enumerate(T):
        if i:
            u = (u - t * u.dot(t)).normalized()
        frames.append((u, t.cross(u).normalized()))
    rr = r if isinstance(r, (list, tuple)) else [r] * len(V)
    for i in range(len(V) - 1):
        for k in range(n):
            a0, a1 = math.tau * k / n, math.tau * (k + 1) / n
            ring = lambda j, a: V[j] + rr[j] * (math.cos(a) * frames[j][0] + math.sin(a) * frames[j][1])
            q = [ring(i, a0), ring(i + 1, a0), ring(i + 1, a1), ring(i, a1)]
            o = math.cos((a0 + a1) / 2) * frames[i][0] + math.sin((a0 + a1) / 2) * frames[i][1]
            face(m, [tuple(v) for v in q], color, tuple(o))

def blob(m, c, r, color, yaw=0.0, pitch=0.0, nu=28, nv=16):
    """기울인 타원체. c 가운데, r (앞, 옆, 위) 반지름"""
    cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
    def p(i, j):
        a, b = math.tau * i / nu, math.pi * j / nv - math.pi / 2
        f, o, h = r[0] * math.cos(b) * math.cos(a), r[1] * math.cos(b) * math.sin(a), r[2] * math.sin(b)
        f, h = f * cp - h * sp, f * sp + h * cp
        return (c[0] + f * cy - o * sy, c[1] + f * sy + o * cy, c[2] + h)
    for i in range(nu):
        for j in range(nv):
            q = [p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1)]
            mm = [sum(v[k] for v in q) / 4 for k in range(3)]
            face(m, q, color, (mm[0] - c[0], mm[1] - c[1], mm[2] - c[2]))


def torus(m, c, R, r, colors, z, n=64):
    """물에 뜬 튜브. colors 를 돌아가며 칠한 줄무늬"""
    N, K = 96, 24                                         # 한 덩어리 고리: 마디마다 틀이 돌지 않아 세로 줄이 생기지 않는다
    def at(i, j):
        a, b = math.tau * i / N, math.tau * j / K
        return (c[0] + (R + r * math.cos(b)) * math.cos(a), c[1] + (R + r * math.cos(b)) * math.sin(a), z + r * math.sin(b))
    stripes = 8 if len(colors) == 2 else len(colors)
    for i in range(N):
        col = colors[(i * stripes // N) % len(colors)]
        a = math.tau * (i + 0.5) / N
        for j in range(K):
            b = math.tau * (j + 0.5) / K
            face(m, [at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)], col, (math.cos(b) * math.cos(a), math.cos(b) * math.sin(a), math.sin(b)))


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


shell, field, city = Round("SM_Daejeon_Shell"), Round("SM_Daejeon_Field"), Round("SM_Daejeon_City")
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


def rail(m, c, r, z, t0, t1, h=1.0, color="djrail", every=2.4, bars=2, thick=0.055):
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


def stand(key, c, r0, depth, rows, z0, rise, t0, t1, aisles, paint, hole=lambda k, t: False, seat=0.66, table=lambda k, t: False, deep=0.0, rails=True, color="djconc", desk=lambda k: "djpad"):
    """계단식 관중석. 통로(aisles), 출입구 자리(hole), 탁자 줄(table)"""
    for k in range(rows):
        r, z = r0 + depth * k, z0 + rise * k
        sheet(shell, c, r, z, r + depth, z, t0, t1, color, "up")
        sheet(shell, c, r, z - (rise if k else deep), r, z, t0, t1, "djstep", "in")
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
                    shell.box((mid[0] - math.cos(o) * 0.58, mid[1] - math.sin(o) * 0.58, z + 0.36), (0.04, n * 0.92, 0.66), o, "djledge")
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
                shell.box(f(depth * 0.76, 0, rise / 4), (depth * 0.48, 1.1, rise / 2), o, "djconc")
            shell.box(f(0.04, 0, 0.004), (0.05, 1.1, 0.008), o, "stripe")
            line.append(f(depth * 0.3, 0))
        if rails:
            for i in range(1, len(line) - 2, 3):
                p, q = line[i], line[min(i + 2, len(line) - 1)]
                if p and q:
                    lift = lambda v: (v[0], v[1], v[2] + 0.95)
                    shell.beam(p, lift(p), 0.05, "djrail")
                    shell.beam(q, lift(q), 0.05, "djrail")
                    shell.beam(lift(p), lift(q), 0.05, "djrail")


def portal(c, r, t, z, depth, rise, n, sign, wing=1.3):
    """관중석에 파인 출입구: 옆벽, 기울어진 덮개 간판, 어두운 문"""
    f, a = local(c, r, t, z)
    d, top = depth * n, rise * n + 1.0
    for s in (-1, 1):
        shell.box(f(d / 2, wing * s, top / 2 - 0.2), (d, 0.25, top + 0.4), a, "djbeige")
        shell.beam(f(0.1, (wing + 0.3) * s, 1.0), f(d, (wing + 0.3) * s, top + 0.6), 0.055, "djrail")
    shell.box(f(d * 0.72, 0, top / 2), (0.2, 2 * wing, top), a, "djblack")
    face(shell, [f(0.3, -wing, top - 0.05), f(d * 0.72, -wing, top - 0.05), f(d * 0.72, wing, top - 0.05), f(0.3, wing, top - 0.05)], "djblack", DOWN)   # 터널 천장
    face(shell, [f(0.3, -wing, 0.02), f(0.3, wing, 0.02), f(d * 0.72, wing, -0.6), f(d * 0.72, -wing, -0.6)], "djdark", UP)   # 안으로 내려가는 바닥
    shell.box(f(d * 0.70, 0, top - 0.55), (0.06, 0.9, 0.28), a, "exit")
    both(shell, [f(0.5, -wing - 0.15, top - 0.15), f(0.5, wing + 0.15, top - 0.15), f(d + 0.2, wing + 0.15, top + 0.95), f(d + 0.2, -wing - 0.15, top + 0.95)], sign)


def board(m, body, c, r, t, z, w, h, color, ink="djmark", size=None):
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


stand("내야 1·2층", Infield, R1, D1, N1, Z1, H1, -FULL, FULL, AISLE1, paint1, lambda k, t: hole1(k, t) or (home_table(t) and k % 2 == 0), table=lambda k, t: home_table(t) and k % 2 == 1, desk=lambda k: "djdark" if k < 12 else "djred")
for d in doors1:                                      # 가로 통로 뒤의 출입구: 어두운 터널 입구와 위의 붉은 덮개
    portal(Infield, R1 + D1 * 14, d, Z1 + H1 * 14, D1, H1, 4, "djconc")
sheet(shell, Infield, R1 + D1 * 12, Z1 + H1 * 12 + 0.012, R1 + D1 * 13, Z1 + H1 * 12 + 0.012, -FULL, FULL, "djledge", "up")
rail(shell, Infield, R1 + D1 * 12 - 0.06, Z1 + H1 * 11, -FULL, FULL, 1.2)
rail(shell, Infield, R1 + D1 * 14 - 0.10, Z1 + H1 * 13, -FULL, FULL, 1.25)
NEAR = TURN + 62
sheet(shell, Infield, R1 - 0.35, 0.0, R1 - 0.35, Z1 + 0.75, -NEAR, NEAR, "djpad", "in")
sheet(shell, Infield, R1 - 0.35, Z1 + 0.75, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "djwall", "up")
sheet(shell, Infield, R1 - 0.05, Z1, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "djconc", "out")
rail(shell, Infield, R1 - 0.2, Z1 + 0.75, -NEAR, NEAR, 0.45, bars=1)
ztop1 = Z1 + H1 * (N1 - 1)
RB = R1 + D1 * N1                                     # 52.1
for s in (1, -1):                                     # 하단 관중석 뒤 통로와 뒷벽 (4층이 없는 바깥쪽)
    lo, hi = sorted((s * TOP_T, s * FULL))
    sheet(shell, Infield, RB, ztop1, RB + 5.0, ztop1, lo, hi, "djconc", "up")
    rail(shell, Infield, RB + 4.9, ztop1, lo, hi, 1.2)
    sheet(shell, Infield, RB + 5.0, 0, RB + 5.0, ztop1, lo, hi, "djbeige", "out")
    for k in range(6):                                # 통로의 매점
        t = s * (TOP_T + 4 + 6.2 * k)
        f, a = local(Infield, RB + 3.4, t, ztop1)
        shell.box(f(0, 0, 1.5), (2.4, 4.2, 3.0), a, "djwall")
        shell.box(f(-1.35, 0, 2.45), (0.3, 4.3, 0.75), a, ("djwall", "djblack", "djwall")[k % 3])
        shell.box(f(-1.22, 0, 1.5), (0.06, 3.4, 1.1), a, "djblack")

for s in (1, -1):                                     # 폴 바깥쪽 앞줄 (내야필드석)
    lo, hi = sorted((s * (TURN + 63.5), s * FULL))
    stand("내야필드석 앞줄", Infield, 26.9, 0.80, 4, 0.55, 0.34, lo, hi, AISLE1, lambda k, t: PAINT_GRAY, deep=0.6, rails=False)
    sheet(shell, Infield, 26.6, 0.0, 26.6, 1.5, lo, hi, "djpad", "in")
    sheet(shell, Infield, 26.6, 1.5, 26.9, 1.5, lo, hi, "djpadb", "up")
    rail(shell, Infield, 26.75, 1.5, lo, hi, 0.5, bars=1)
    g = s * NEAR
    both(shell, [Infield.at(24.0, g, 0), Infield.at(29.7, g, 0), Infield.at(29.7, g, 2.4), Infield.at(24.0, g, 1.3)], "djpad")

# --- 홈 뒤 랜더스 라이브존: 짙은 녹색 소파형 의자 [배치도 V1~V6] ---
stand("라이브존", Infield, 24.5, 1.0, 5, 0.55, 0.24, -47, 47, [-31.3, -15.7, 0, 15.7, 31.3], lambda k, t: PAINT_YELLOW, table=lambda k, t: k % 2 == 1, deep=0.6, rails=False, color="djstep")
sheet(shell, Infield, 24.0, 0, 24.0, 1.15, -50, 50, "djpad", "in")
sheet(shell, Infield, 24.0, 1.15, 24.45, 1.15, -50, 50, "djpadb", "up")
sheet(shell, Infield, 24.45, 0, 24.45, 1.15, -50, 50, "djpadb", "out")
for i in range(-10, 11):                              # 담장 쿠션 이음매
    p = Infield.at(23.985, i * 5.0)
    shell.beam((*p[:2], 0.03), (*p[:2], 1.13), 0.035, "djpadb")
for t, word in ((-33, "BALLPARK"), (-11, "DAEJEON"), (11, "대전"), (33, "2026 KBO")):
    f, a = local(Infield, 23.95, t, 0.60)
    shell.text(word, f(0, 0), a + math.pi, 0.62, "djmark")

# --- 더그아웃, 프렌들리존, 응원단상 ---
DUG = (51.0, TURN + 21.0)
BOX = (TURN + 23.0, TURN + 61.0)
roofline = lambda r: 1.45 + (r - 23.9) * 0.5 / 6.0   # [사진] 땅에 묻힌 낮은 더그아웃
for s in (1, -1):
    lo, hi = sorted((s * DUG[0], s * DUG[1]))
    sheet(shell, Infield, 24.1, 0.05, 29.6, 0.05, lo, hi, "djstep", "up")
    sheet(shell, Infield, 29.3, 0, 29.3, 2.5, lo, hi, "djpadb", "in")
    for o, h in ((28.5, 0.45), (27.0, 0.32)):
        slab(shell, Infield, o - 0.22, o + 0.22, h - 0.05, h, lo + 1.2, hi - 1.2, "bench")
        slab(shell, Infield, o + 0.20, o + 0.26, h + 0.1, h + 0.5, lo + 1.2, hi - 1.2, "bench")
    for k in range(9):                                # 더그아웃 안: 방망이꽂이, 헬멧 선반, 물통, 가방, 천장 등
        t = lo + 2.5 + (hi - lo - 5.0) * k / 8
        f, a = local(Infield, 29.1, t, 0.05)
        if k % 3 == 0:
            shell.box(f(0, 0, 1.5), (0.35, 2.2, 0.9), a, "djwall")
            for o in range(-4, 5):
                shell.box(f(-0.2, o * 0.24, 1.28 + 0.42 * (o % 2)), (0.12, 0.19, 0.17), a, "djred" if s > 0 else "djblack")
        elif k % 3 == 1:
            shell.box(f(-0.6, 0, 0.85), (0.5, 0.55, 0.8), a, "djorange")
            shell.box(f(-0.6, 0.7, 0.75), (0.5, 0.5, 0.6), a, "djmark")
        else:
            shell.box(f(-0.5, 0, 0.72), (0.4, 0.9, 0.4), a, "djred" if s > 0 else "djblack")
            for o in range(5):
                shell.beam(f(-0.15, -0.9 + o * 0.14, 0.5), f(0.1, -0.9 + o * 0.14, 1.35), 0.05, "djwood")
    sheet(shell, Infield, 24.35, 0.06, 24.35, 0.95, lo, hi, "djpadb", "in")
    cover, ink = ("djconc", "djconc")   # [느낌] 더그아웃 지붕: 관중석 앞 콘크리트와 같은 색
    sheet(shell, Infield, 23.9, roofline(23.9), 29.9, roofline(29.9), lo, hi, cover, "up")
    sheet(shell, Infield, 23.9, 1.30, 29.9, 1.90, lo, hi, "djdark", "down")
    sheet(shell, Infield, 23.9, 1.20, 23.9, 1.50, lo, hi, "djconc", "in")
    for k in range(13):                               # 앞 기둥과 붉은 난간 [공표: 2021년 붉은 난간]
        t = lo + (hi - lo) * k / 12
        shell.beam(Infield.at(24.15, t, 0), Infield.at(24.15, t, 1.3 if k % 3 == 0 else 1.05), 0.09 if k % 3 == 0 else 0.05, "djsteel2" if k % 3 else "steel")
    ts = Infield.cuts(lo, hi)
    for h in (0.55, 1.05):
        for p, q in zip(ts, ts[1:]):
            shell.beam(Infield.at(24.15, p, h), Infield.at(24.15, q, h), 0.06, "djsteel2")
    for t in (lo, hi):
        both(shell, [Infield.at(24.0, t, 0), Infield.at(29.7, t, 0), Infield.at(29.7, t, 1.95), Infield.at(24.0, t, 1.5)], "djconc")

    lo, hi = sorted((s * BOX[0], s * BOX[1]))         # 이마트 프렌들리존: 파울 지역으로 나온 낮은 좌석
    stand("프렌들리존", Infield, 24.5, 0.95, 4, 0.45, 0.22, lo, hi, [s * (BOX[0] + 9.5 * i) for i in range(5)], lambda k, t: PAINT_GREEN, deep=0.5, rails=False, table=lambda k, t: k == 0)
    sheet(shell, Infield, 24.0, 0, 24.0, 1.0, lo, hi, "djpad", "in")
    sheet(shell, Infield, 24.0, 1.0, 24.45, 1.0, lo, hi, "djpadb", "up")
    rail(shell, Infield, 24.2, 1.0, lo, hi, 0.5, every=1.9, bars=1)
    sheet(shell, Infield, 28.3, 1.30, 29.65, 1.30, lo, hi, "djredfloor", "up")      # [사진] 뒤쪽의 붉은 통로
    st = s * (TURN + 28.0 if s > 0 else TURN + 44.0)  # 응원단상: 홈 1루 107~110구역 앞, 원정 3루 121~122구역 앞 [공표·배치도 어림]
    slab(shell, Infield, 27.0, 29.75, 1.25, 2.7, st - 7, st + 7, "djroof", "djroof")   # 사용자 요청: 하얀 단이 눈에 띄게 (높이 2.7m, 길이 14m)
    board(shell, "HOME" if s > 0 else "VISITORS", Infield, 26.92, st, 2.0, 10.0, 0.9, "djroof", "djred", size=0.7)
    for e in (-6.2, 6.2):
        f, a = local(Infield, 28.6, st + e, 2.7)
        for h in (0.45, 1.3):
            shell.box(f(0, 0, h), (0.8, 0.8, 0.82), a, "djblack")
    f, a = local(Infield, 28.9, st, 2.7)
    for w in (-1.2, 0, 1.2):
        shell.box(f(0, w, 0.35), (0.6, 0.6, 0.7), a, "djredfloor" if w else "djdark")

    net = [s * (DUG[1] + 3.0 * i) for i in range(int((END - 6 - DUG[1]) / 3) + 1)]      # 그물: 검은 기둥과 녹색 낮은 기둥 [사진]
    front = lambda t: 24.15 if abs(t) < BOX[1] + 1 else 26.5
    for i, t in enumerate(net):
        shell.beam(Infield.at(front(t), t, 0), Infield.at(front(t), t, 3.4), 0.07, "djgreen")
        if i % 4 == 1:
            shell.beam(Infield.at(front(t) + 0.1, t, 0), Infield.at(front(t) + 0.1, t, 11.5), 0.12, "djdark")
    for p, q in zip(net, net[1:]):
        both(shell, [Infield.at(front(p), p, 1.0), Infield.at(front(q), q, 1.0), Infield.at(front(q), q, 11.2), Infield.at(front(p), p, 11.2)], "net")
        shell.beam(Infield.at(front(p), p, 11.2), Infield.at(front(q), q, 11.2), 0.05, "djdark")
        for z in (4.4, 7.8):                          # 그물을 당기는 가로 줄
            shell.beam(Infield.at(front(p), p, z), Infield.at(front(q), q, z), 0.032, "djdark")
ts = [-DUG[1]] + [-50 + 10 * i for i in range(11)] + [DUG[1]]
for p, q in zip(ts, ts[1:]):                          # 홈 뒤 큰 그물: 지붕에서 내려온 줄에 매단다
    both(shell, [Infield.at(24.1, p, 1.15), Infield.at(24.1, q, 1.15), Infield.at(24.1, q, 13.0), Infield.at(24.1, p, 13.0)], "net")
    shell.beam(Infield.at(24.1, p, 13.0), Infield.at(24.1, q, 13.0), 0.012, "djdark")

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
    portal(Infield, R4 + D4 * 6, d, Z4 + H4 * 6, D4, H4, 4, "djnavy")
RT, ZT = R4 + D4 * N4, Z4 + H4 * (N4 - 1)             # 71.7, 30.1
sheet(shell, Infield, 50.6, 17.1, 50.6, 18.75, -TOP_T, TOP_T, "djbeige", "in")      # 4층 앞 콘크리트 띠
sheet(shell, Infield, 50.6, 18.75, 51.1, 18.75, -TOP_T, TOP_T, "djbeige", "up")
sheet(shell, Infield, 51.1, Z4, R4, Z4, -TOP_T, TOP_T, "djconc", "up")
sheet(shell, Infield, 50.75, 18.78, 50.75, 19.55, -TOP_T, TOP_T, "djclear", "in")    # [공표] 2015년 강화유리 난간
rail(shell, Infield, 50.75, 18.75, -TOP_T, TOP_T, 0.84, "steel", every=2.0, bars=1, thick=0.03)
sheet(shell, Infield, 50.56, 18.10, 50.56, 18.72, -TOP_T, TOP_T, "djred", "in")    # [느낌·사진] 위층 앞의 주황 띠
under = lambda r: 17.1 + (r - 50.6) * 11.5 / (RT + 1.2 - 50.6)
sheet(shell, Infield, 50.6, 17.1, RT + 1.2, 28.6, -TOP_T, TOP_T, "djconc", "down")
for i in range(-60, 61):                              # 시공 이음
    t = TOP_T * i / 60
    shell.beam(Infield.at(50.585, t, 17.12), Infield.at(50.585, t, 18.73), 0.035, "djconc")
sheet(shell, Infield, 50.9, 16.0, 50.9, 17.1, -TOP_T, TOP_T, "djred", "in")        # [느낌·사진] 위층 밑의 주황 띠
sheet(shell, Infield, 50.9, 16.0, 53.5, 16.0, -TOP_T, TOP_T, "djstep", "down")
for i in range(-13, 14):
    f, a = local(Infield, 50.86, i * 8.6, 16.55)
    if i % 2:
        shell.text(("DAEJEON", "대전", "BALLPARK", "2026")[(i // 2) % 4], f(0, 0), a + math.pi, 0.66, "djroof")
    else:
        shell.box(f(-0.02, 0), (0.05, 5.0, 0.95), a, ("djblack", "djwall")[(i // 2) % 2])
sheet(shell, Infield, 52.6, 12.8, 52.6, 16.0, -TOP_T, TOP_T, "djglass", "in")          # 스카이박스 유리
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9) + 1):
    shell.beam(Infield.at(52.5, i * 2.9, 12.8), Infield.at(52.5, i * 2.9, 16.0), 0.16 if i % 2 else 0.30, "djwall")
bay = random.Random(3)
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9)):  # 방마다 다른 안쪽: 어두운 방, 불 켜진 방, 커튼
    f, a = local(Infield, 52.44, (i + 0.5) * 2.9, 0)
    k = bay.random()
    shell.box(f(0, 0, 14.55), (0.03, 2.5, 2.5), a, "djdark" if k < 0.45 else "djroom" if k < 0.65 else "djglass")
    shell.box(f(-0.04, 0, 15.1), (0.05, 2.6, 0.07), a, "djwall")
    if k > 0.8:
        shell.box(f(-0.03, 0.9, 14.5), (0.03, 0.7, 2.4), a, "djwall")
sheet(shell, Infield, 50.8, 12.2, 50.8, 13.5, -TOP_T, TOP_T, "djwall", "in")         # 스카이박스 발코니
sheet(shell, Infield, 50.8, 13.5, 51.1, 13.5, -TOP_T, TOP_T, "djwall", "up")
sheet(shell, Infield, 51.1, 12.8, 51.1, 13.5, -TOP_T, TOP_T, "djwall", "out")
sheet(shell, Infield, 51.1, 12.8, 52.6, 12.8, -TOP_T, TOP_T, "djstep", "up")
sheet(shell, Infield, 50.8, 12.2, 57.0, 12.2, -TOP_T, TOP_T, "djstep", "down")
rail(shell, Infield, 50.95, 13.5, -TOP_T, TOP_T, 0.35, every=2.9, bars=1)
sheet(shell, Infield, RB, ztop1, 57.0, ztop1, -TOP_T, TOP_T, "djstep", "up")
sheet(shell, Infield, 56.0, ztop1, 56.0, 12.2, -TOP_T, TOP_T, "djdark", "in")
board(shell, "DAEJEON   BALLPARK", Infield, 50.7, -TURN - 34, 14.8, 36.0, 1.7, "djblack", "djyellow", 1.2)   # [공표] 3루 쪽 띠 전광판 (화면 내용은 게임과 연결하지 않았다)
sheet(shell, Infield, RT, ZT, RT + 1.0, ZT, -TOP_T, TOP_T, "djconc", "up")
for t0_, t1_ in ((-TOP_T, -27.5), (27.5, TOP_T)):    # 정문 위는 금속 지붕이 덮는다
    slab(shell, Infield, RT + 1.0, RT + 2.0, 28.4, 31.8, t0_, t1_, "djbeige")
slab(shell, Infield, RT + 1.0, RT + 2.0, 30.9, 31.8, -27.5, 27.5, "djroofs")       # 바깥 위의 베이지 띠 [사진 외관]
for s in (1, -1):                                     # 비스듬히 잘린 4층 끝: 굵은 콘크리트 보
    for k in range(N4):
        r, z = R4 + D4 * k, Z4 + H4 * k
        for dt in (0.0, 0.9):
            t = s * (TOP_T + dt)
            both(shell, [Infield.at(r, t, under(r)), Infield.at(r + D4, t, under(r + D4)), Infield.at(r + D4, t, z + H4 + 1.1), Infield.at(r, t, z + 1.1)], "djbeige")
        face(shell, [Infield.at(r, s * TOP_T, z + 1.1), Infield.at(r + D4, s * TOP_T, z + H4 + 1.1), Infield.at(r + D4, s * (TOP_T + 0.9), z + H4 + 1.1), Infield.at(r, s * (TOP_T + 0.9), z + 1.1)], "djbeige", UP)
    both(shell, [Infield.at(50.6, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 20), Infield.at(50.6, s * TOP_T, 18.8)], "djbeige")

# --- 인피니티 풀 [기사·사진 2025: 3루 쪽 4층 끝, 가로 15m 세로 5m 깊이 1.5m, 아파트 8층 높이. 경기장 쪽은 유리벽, 끝에 좌중간 전광판이 보인다] ---
PT0, PT1 = -(TOP_T + 1.5), -(TOP_T + 20.0)            # 날개의 곧은 부분이라 t 가 곧 m
PZ = 22.0
PA, PB, Q0, Q1 = 53.4, 58.4, PT1 + 2.5, PT0 - 2.5      # 물통: 5m x 15m, 갑판에 묻혀 물이 갑판 높이까지 찬다 [사진]
slab(shell, Infield, 52.4, 63.0, 12.2, PZ - 1.6, PT1, PT0, "djbeige")
for r0, r1, t0, t1 in ((52.4, PA - 0.3, PT1, Q0 - 0.3), (52.4, PA - 0.3, Q1 + 0.3, PT0), (PB + 0.3, 63.0, PT1, PT0), (PA - 0.3, PB + 0.3, PT1, Q0 - 0.3), (PA - 0.3, PB + 0.3, Q1 + 0.3, PT0)):
    slab(shell, Infield, r0, r1, PZ - 1.6, PZ, t0, t1, "djbeige")
slab(shell, Infield, 52.4, PA - 0.3, PZ - 1.6, PZ - 0.07, Q0 - 0.3, Q1 + 0.3, "djtile")   # 물통 경기장 쪽은 낮은 홈: 물이 유리 끝까지 [사진]
slab(shell, Infield, 56.0, 63.0, 0.0, 12.2, PT1, PT0, "djbeige")
sheet(shell, Infield, 52.36, 15.0, 52.36, 20.6, PT1 + 1.0, PT0 - 1.0, "djglass", "in")      # 아래층 라운지 유리
for r0, r1, t0, t1 in ((52.4, PA - 0.3, PT1, Q0 - 0.3), (52.4, PA - 0.3, Q1 + 0.3, PT0), (PB + 0.3, 63.0, PT1, PT0), (PA - 0.3, PB + 0.3, PT1, Q0 - 0.3), (PA - 0.3, PB + 0.3, Q1 + 0.3, PT0)):
    sheet(shell, Infield, r0, PZ + 0.01, r1, PZ + 0.01, t0, t1, "djdeck", "up")
slab(shell, Infield, PA - 0.14, PA, PZ - 1.5, PZ - 0.05, Q0 - 0.3, Q1 + 0.3, "djtile")   # 경기장 쪽: 물이 넘치는 낮고 얇은 끝 [사진]
slab(shell, Infield, PA - 0.3, PA - 0.14, PZ - 1.5, PZ - 0.22, Q0 - 0.3, Q1 + 0.3, "djdrain")   # 넘친 물을 받는 홈
slab(shell, Infield, PB, PB + 0.3, PZ - 1.5, PZ + 0.02, Q0 - 0.3, Q1 + 0.3, "djtile")
for t0, t1 in ((Q0 - 0.3, Q0), (Q1, Q1 + 0.3)):
    slab(shell, Infield, PA - 0.3, PB + 0.3, PZ - 1.5, PZ + 0.02, t0, t1, "djtile")
sheet(shell, Infield, PA, PZ - 1.5, PB, PZ - 1.5, Q0, Q1, "djtile", "up")
sheet(shell, Infield, 52.47, PZ - 0.04, PB - 0.02, PZ - 0.04, Q0, Q1, "djpool", "up")
sheet(shell, Infield, PA - 0.34, PZ - 0.25, PA - 0.34, PZ + 1.15, Q0 - 0.3, Q1 + 0.3, "djclear", "in")   # 경기장 쪽 유리벽
for t in (Q0 + 0.6, Q1 - 0.6):                       # 스테인리스 사다리 손잡이
    for dr in (0.0, 0.55):
        r = PB - 0.08 - dr
        top = [Infield.at(r, t, PZ - 0.6), Infield.at(r, t, PZ + 0.85), Infield.at(r + 0.35, t, PZ + 1.0), Infield.at(r + 0.6, t, PZ + 0.85), Infield.at(r + 0.6, t, PZ + 0.02)]
        tube_path(shell, top, 0.025, "steel", 8)
    for k in range(3):
        f, a = local(Infield, PB - 0.12, t, PZ - 0.35 - 0.35 * k)
        shell.box(f(0, 0), (0.1, 0.5, 0.04), a, "steel")
for dt in (0.0, 0.6):                                  # 경기장 쪽 사다리: 유리벽 안쪽, 유니콘 옆 [사진 오른쪽]
    t = Q1 - 5.0 + dt
    top = [Infield.at(53.75, t, PZ - 0.7), Infield.at(53.75, t, PZ + 0.8), Infield.at(53.5, t, PZ + 1.0), Infield.at(53.3, t, PZ + 0.85)]
    tube_path(shell, top, 0.03, "steel", 10)
for k in range(3):
    f, a = local(Infield, 53.8, Q1 - 4.7)
    shell.box(f(0, 0, PZ - 0.3 - 0.32 * k), (0.08, 0.6, 0.04), a, "steel")
for k in range(int((63.0 - 52.4) / 0.6)):            # 갑판 미끄럼 방지 타일 줄눈
    r = 52.4 + 0.6 * (k + 1)
    if PA - 0.4 < r < PB + 0.4:
        continue
    sheet(shell, Infield, r - 0.012, PZ + 0.015, r + 0.012, PZ + 0.015, PT1, PT0, "djseam", "up")
for t0_, t1_ in ((PT1, Q0 - 0.3), (Q1 + 0.3, PT0)):
    sheet(shell, Infield, 52.45, PZ, 52.45, PZ + 1.2, t0_, t1_, "djclear", "in")                        # 난간 유리
rail(shell, Infield, 52.45, PZ, PT1, PT0, 1.2, "steel", every=2.0, bars=1, thick=0.04)
WZ = PZ - 0.04                                        # 물 높이
# [사진 2025 한화이글스, 수영장 끝에서 본 모습]: 가까이 초록·흰 큰 튜브, 가운데 하늘·흰 튜브, 경기장 쪽에 무지개 갈기 흰 유니콘, 먼 끝에 분홍 플라밍고와 분홍·흰 작은 튜브
for r, t, R, w, cols in ((57.2, Q1 - 2.6, 0.72, 0.29, ("djfloatb", "djfloata")), (55.4, Q1 - 5.4, 0.5, 0.2, ("djfloate", "djfloata")), (57.4, Q0 + 4.2, 0.36, 0.14, ("djfloatc", "djfloata"))):
    cx_, cy_, _ = Infield.at(r, t)
    torus(shell, (cx_, cy_), R, w, cols, WZ + w * 0.35)
    if R > 0.45:                                      # 바깥쪽 줄 손잡이 넷과 공기 주입구
        for q in range(4):
            a0 = math.tau * (q + 0.5) / 4
            pts = [(cx_ + (R + w * 0.95) * math.cos(a0 + d), cy_ + (R + w * 0.95) * math.sin(a0 + d), WZ + w * 0.35 + 0.05 + 0.08 * math.cos(d / 0.22 * math.pi / 2)) for d in (-0.22, -0.11, 0.0, 0.11, 0.22)]
            tube_path(shell, pts, 0.018, "djfloata", 8)
        blob(shell, (cx_ + R * math.cos(0.4), cy_ + R * math.sin(0.4), WZ + w * 1.33), (0.05, 0.05, 0.03), "djfloata", 0.0)
ux, uy = math.cos(Infield.out(-(TOP_T + 5))), math.sin(Infield.out(-(TOP_T + 5)))   # 바깥 쪽 (경기장 반대)


def unicorn(ax, ay, yaw, k=1.0):
    """흰 고리 몸통, 앞에서 솟은 목과 머리, 금색 뿔, 무지개 갈기와 꼬리"""
    fx, fy = math.cos(yaw), math.sin(yaw)
    torus(shell, (ax, ay), 0.8 * k, 0.44 * k, ("djfloata",), WZ + 0.18 * k)          # 넓고 통통한 몸통
    neck = [(ax + fx * k * (0.6 + 0.4 * (j / 8) ** 1.5), ay + fy * k * (0.6 + 0.4 * (j / 8) ** 1.5), WZ + k * (0.35 + 1.0 * math.sin(j / 8 * 1.4))) for j in range(9)]
    tube_path(shell, neck, [k * (0.3 - 0.08 * j / 8) for j in range(9)], "djfloata", 24)
    blob(shell, neck[0], (0.42 * k, 0.4 * k, 0.32 * k), "djfloata", yaw)         # 목과 몸통 이음
    hx, hy, hz = neck[-1]
    blob(shell, (hx + fx * 0.25 * k, hy + fy * 0.25 * k, hz + 0.02 * k), (0.46 * k, 0.28 * k, 0.3 * k), "djfloata", yaw, -0.45)
    tube_path(shell, [(hx + fx * 0.05 * k, hy + fy * 0.05 * k, hz + 0.2 * k), (hx + fx * 0.15 * k, hy + fy * 0.15 * k, hz + 0.48 * k), (hx + fx * 0.24 * k, hy + fy * 0.24 * k, hz + 0.75 * k)], [0.07 * k, 0.04 * k, 0.005], "djgold", 12)
    for sd in (1, -1):
        blob(shell, (hx + fx * 0.3 * k - fy * 0.12 * sd * k, hy + fy * 0.3 * k + fx * 0.12 * sd * k, hz + 0.1 * k), (0.03, 0.02, 0.035), "djblack", yaw)
    for j, c in enumerate(("djmanea", "djmaneb", "djmanec", "djmaned", "djmanee", "djmanea", "djmaneb", "djmanec")):   # 갈기: 목 뒤로 겹친 무지개 덩이
        x, y, z = neck[min(8, j + 1)]
        blob(shell, (x - fx * 0.2 * k, y - fy * 0.2 * k, z + 0.08 * k), (0.2 * k, 0.12 * k, 0.2 * k), c, yaw, 0.3)
    tail = [(ax - fx * k * (0.85 + 0.35 * math.sin(j / 8 * 2.4)), ay - fy * k * (0.85 + 0.35 * math.sin(j / 8 * 2.4)), WZ + k * (0.3 + 0.75 * (1 - math.cos(j / 8 * 2.4)) / 1.74)) for j in range(9)]
    for j, c in enumerate(("djmanea", "djmaneb", "djmanec", "djmaned", "djmanee")):   # 꼬리: 굵게 휘는 무지개 곡면
        lo_, hi_ = j * 8 // 5, min(8, (j + 1) * 8 // 5 + 1)
        tube_path(shell, tail[lo_:hi_ + 1], [k * (0.24 - 0.016 * q) for q in range(lo_, hi_ + 1)], c, 24)


def flamingo(bx_, by_, yaw, k=1.0):
    """분홍 고리, S자로 굽은 긴 목, 흰·검은 부리, 날개, 꼬리"""
    fx, fy = math.cos(yaw), math.sin(yaw)
    torus(shell, (bx_, by_), 0.62 * k, 0.26 * k, ("djfloatc",), WZ + 0.1 * k)
    neck = [(bx_ + fx * k * (0.62 + 0.35 * math.sin(math.pi * j / 10)), by_ + fy * k * (0.62 + 0.35 * math.sin(math.pi * j / 10)), WZ + k * (0.3 + 1.25 * j / 10)) for j in range(11)]
    tube_path(shell, neck, [k * (0.17 - 0.06 * j / 10) for j in range(11)], "djfloatc", 22)
    hx, hy, hz = neck[-1]
    blob(shell, (hx + fx * 0.12 * k, hy + fy * 0.12 * k, hz + 0.08 * k), (0.2 * k, 0.14 * k, 0.14 * k), "djfloatc", yaw)
    tube_path(shell, [(hx + fx * 0.28 * k, hy + fy * 0.28 * k, hz + 0.08 * k), (hx + fx * 0.45 * k, hy + fy * 0.45 * k, hz - 0.02 * k), (hx + fx * 0.52 * k, hy + fy * 0.52 * k, hz - 0.12 * k)], [0.07 * k, 0.05 * k, 0.02 * k], "djfloata", 12)
    blob(shell, (hx + fx * 0.5 * k, hy + fy * 0.5 * k, hz - 0.1 * k), (0.05 * k, 0.04 * k, 0.05 * k), "djblack", yaw)
    for sd in (1, -1):
        blob(shell, (hx + fx * 0.16 * k - fy * 0.12 * sd * k, hy + fy * 0.16 * k + fx * 0.12 * sd * k, hz + 0.13 * k), (0.03, 0.02, 0.03), "djblack", yaw)
        blob(shell, (bx_ - fx * 0.2 * k - fy * 0.62 * sd * k, by_ - fy * 0.2 * k + fx * 0.62 * sd * k, WZ + 0.38 * k), (0.42 * k, 0.1 * k, 0.2 * k), "djfloatc", yaw, 0.25)
    blob(shell, (bx_ - fx * 0.85 * k, by_ - fy * 0.85 * k, WZ + 0.42 * k), (0.28 * k, 0.2 * k, 0.22 * k), "djfloatc", yaw, 0.5)


ux2, uy2 = Infield.at(56.0, Q0)[0] - Infield.at(56.0, Q1)[0], Infield.at(56.0, Q0)[1] - Infield.at(56.0, Q1)[1]
along = math.atan2(uy2, ux2)                          # 먼 끝 쪽
ax, ay = Infield.at(54.9, Q1 - 7.0)[:2]
unicorn(ax, ay, along + 2.2, 1.15)                    # 머리가 경기장 쪽·카메라 쪽으로 비스듬히
bx_, by_ = Infield.at(57.2, Q0 + 2.0)[:2]
flamingo(bx_, by_, along + math.pi + 0.6, 0.9)
for i in range(6):                                    # 뒤쪽 갑판의 선베드와 파라솔
    t = PT1 + 2.0 + i * 2.6
    f, a = local(Infield, 61.0, t)
    shell.box(f(0, 0, PZ + 0.25), (2.0, 0.75, 0.5), a, "djplate")
    if i % 2 == 0:
        f2, _ = local(Infield, 62.2, t + 1.3)
        shell.beam(f2(0, 0, PZ), f2(0, 0, PZ + 2.5), 0.06, "steel")
        shell.box(f2(0, 0, PZ + 2.55), (2.6, 2.6, 0.12), a, "djparasol")
sheet(shell, Infield, 63.0, PZ, 63.0, PZ + 1.1, PT1, PT0, "djclear", "in")          # 뒤쪽은 낮은 유리 난간 [사진]
rail(shell, Infield, 63.0, PZ, PT1, PT0, 1.1, "steel", every=2.0, bars=1, thick=0.04)
for t in (PT0, PT1):
    if t == PT0:
        both(shell, [Infield.at(52.4, t, PZ), Infield.at(63.0, t, PZ), Infield.at(63.0, t, PZ + 1.1), Infield.at(52.4, t, PZ + 1.2)], "djclear")
slab(shell, Infield, 59.0, 64.5, PZ + 5.6, PZ + 5.95, PT1, PT0 + 9.0, "djcanopy", "djcanopyb")
for k in range(int((PT0 + 9.0 - PT1) / 1.5)):          # 차양 밑 철골 보
    shell.beam(Infield.at(59.0, PT1 + 1.5 * k, PZ + 5.55), Infield.at(64.5, PT1 + 1.5 * k, PZ + 5.55), 0.16, "djblack")   # 뒤 갑판 위 검은 차양 [사진 왼쪽 위]
for t in (PT0 + 2.5, PT0 + 7.5):                      # 카메라 쪽 차양 밑 밝은 기둥 [사진 왼쪽 위]
    f, a = local(Infield, 61.0, t)
    shell.box(f(0, 0, PZ + 2.8), (0.8, 0.8, 5.6), a, "djbeige")
    for dt in (-2.2, 2.2):
        shell.beam(Infield.at(61.0, t, PZ + 3.2), Infield.at(61.0, t + dt, PZ + 5.55), 0.18, "djblack")
for t in (PT1 + 3.0, PT1 + 10.0, PT1 + 17.0, PT0 + 6.0):   # 차양을 받치는 V자 철골 기둥
    for dt in (-1.6, 1.6):
        shell.beam(Infield.at(63.4, t, PZ), Infield.at(63.4, t + dt, PZ + 5.6), 0.22, "djblack")
for t in (PT1 + 0.5, PT1 + 7.0, PT1 + 13.5):            # 캐노피를 받치는 밝은 콘크리트 기둥과 삼각 철골 [사진]
    f, a = local(Infield, 63.6, t)
    shell.box(f(0, 0, PZ + 6.0), (0.9, 0.9, 12.0), a, "djbeige")
    for dr in (-6.0, 4.0):
        shell.beam(Infield.at(63.6, t, PZ + 9.5), Infield.at(63.6 + dr, t, 33.5 + (63.6 + dr - 45.0) * 0.10 - 0.7), 0.3, "djsteel2")

# --- 캐노피: 1·3루 위층 바깥쪽 끝의 짙은 철골 차양, 앞 끝 위의 조명 [사진 2025 홈 뒤, 느낌: 목표 그림] ---
def bank(x, y, z, n, w=8.0, rows=4):
    """조명 막대: 흰 트러스 앞에 등기구 줄 [사진 2025 외야 조명]. n 쪽을 본다"""
    c, q = math.cos(n), math.sin(n)
    at = lambda f, o, h: (x + c * f - q * o, y + q * f + c * o, z + h)
    H = rows * 1.0 + 0.6
    for h in (0.0, H):                                  # 위아래 현재
        for f in (-0.7, 0.3):
            shell.beam(at(f, -w / 2, h), at(f, w / 2, h), 0.18, "djsilver")
    k = max(2, int(w / 2.2))
    for i in range(k + 1):                              # 세로재와 사재
        o = -w / 2 + w * i / k
        for f in (-0.7, 0.3):
            shell.beam(at(f, o, 0), at(f, o, H), 0.1, "djsilver")
        shell.beam(at(-0.7, o, 0), at(0.3, o, H), 0.07, "djsilver")
        if i < k:
            o2 = -w / 2 + w * (i + 1) / k
            shell.beam(at(0.3, o, 0), at(0.3, o2, H), 0.07, "djsilver")
    cols = max(2, int(w / 0.8))
    for row in range(rows):                             # 등기구: 흰 몸통, 앞은 등
        h = 0.8 + 1.0 * row
        for j in range(cols):
            o = -w / 2 + 0.4 + (w - 0.8) * j / (cols - 1)
            shell.box(at(0.75, o, h), (0.55, 0.62, 0.62), n, "djroofw")
            shell.box(at(1.04, o, h), (0.04, 0.52, 0.52), n, "lamp")
    LIGHTS.append((x, y))


def eagle(g, x, y, z, yaw, span, col="djsilver"):
    """날개를 활짝 편 은색 독수리 조형물 [사진 2025: 우익 조명탑 위, 정문 앞]. yaw: 머리가 보는 쪽
    매끈한 몸통·머리, 갈고리 부리, 겹친 덮깃과 손가락처럼 벌어진 첫째날개깃, 부채꼴 꽁지깃, 발톱"""
    k = span / 10.0
    c, q = math.cos(yaw), math.sin(yaw)
    at = lambda f, o, h: (x + (c * f - q * o) * k, y + (q * f + c * o) * k, z + h * k)

    def blob(f0, o0, h0, rf, ro, rh, pitch=0.0, nu=20, nv=12):      # 기울인 타원체
        cp, sp = math.cos(pitch), math.sin(pitch)
        def p(i, j):
            a, b = math.tau * i / nu, math.pi * j / nv - math.pi / 2
            lf, lo, lh = rf * math.cos(b) * math.cos(a), ro * math.cos(b) * math.sin(a), rh * math.sin(b)
            return (f0 + lf * cp - lh * sp, o0 + lo, h0 + lf * sp + lh * cp)
        for i in range(nu):
            for j in range(nv):
                pts = [p(i, j), p(i + 1, j), p(i + 1, j + 1), p(i, j + 1)]
                m = [sum(v[t] for v in pts) / 4 for t in range(3)]
                out = [(m[0] - f0), (m[1] - o0), (m[2] - h0)]
                w = [at(*v) for v in pts]
                face(g, w, col, (c * out[0] - q * out[1], q * out[0] + c * out[1], out[2]))

    def tube(path, radii, n=8):                                   # 굵기가 변하는 관 (목·부리·다리·발톱)
        for (a, ra), (b, rb) in zip(zip(path, radii), zip(path[1:], radii[1:])):
            d = [b[t] - a[t] for t in range(3)]
            L = math.sqrt(sum(v * v for v in d)) or 1.0
            d = [v / L for v in d]
            up = (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0)
            u = [d[1] * up[2] - d[2] * up[1], d[2] * up[0] - d[0] * up[2], d[0] * up[1] - d[1] * up[0]]
            ul = math.sqrt(sum(v * v for v in u)); u = [v / ul for v in u]
            w = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]
            ring = lambda P, r, i: tuple(P[t] + r * (math.cos(math.tau * i / n) * u[t] + math.sin(math.tau * i / n) * w[t]) for t in range(3))
            for i in range(n):
                pts = [ring(a, ra, i), ring(b, rb, i), ring(b, rb, i + 1), ring(a, ra, i + 1)]
                o = [math.cos(math.tau * (i + 0.5) / n) * u[t] + math.sin(math.tau * (i + 0.5) / n) * w[t] for t in range(3)]
                face(g, [at(*v) for v in pts], col, (c * o[0] - q * o[1], q * o[0] + c * o[1], o[2]))

    def feather(root, tip, w, bend=0.0, toward=(1.0, 0.0, 0.0)):   # 끝이 뾰족한 깃 한 장. toward: 깃 판이 바라보는 쪽
        d = [tip[t] - root[t] for t in range(3)]
        side = [d[1] * toward[2] - d[2] * toward[1], d[2] * toward[0] - d[0] * toward[2], d[0] * toward[1] - d[1] * toward[0]]
        sl = math.sqrt(sum(v * v for v in side)) or 1.0
        side = [v / sl for v in side]
        P = lambda s, half: tuple(root[t] + d[t] * s + side[t] * half + toward[t] * bend * math.sin(math.pi * s) for t in range(3))
        rows = [(0.0, 0.55), (0.35, 1.0), (0.75, 0.75), (1.0, 0.08)]
        for (s0, h0), (s1, h1) in zip(rows, rows[1:]):
            both(g, [at(*P(s0, -w * h0 / 2)), at(*P(s1, -w * h1 / 2)), at(*P(s1, w * h1 / 2)), at(*P(s0, w * h0 / 2))], col)

    blob(-0.1, 0, 1.35, 1.55, 0.62, 0.68, pitch=0.18)              # 몸통 (가슴이 들린 자세)
    blob(0.75, 0, 1.75, 0.75, 0.6, 0.72, pitch=0.5)                # 가슴
    tube([(1.0, 0, 1.95), (1.35, 0, 2.3), (1.6, 0, 2.45)], [0.5, 0.42, 0.38])   # 목
    blob(1.75, 0, 2.5, 0.52, 0.38, 0.4, pitch=-0.1)                # 머리
    blob(1.92, 0, 2.62, 0.22, 0.4, 0.12)                           # 눈 위 이마뼈
    tube([(2.1, 0, 2.55), (2.4, 0, 2.5), (2.6, 0, 2.38), (2.65, 0, 2.18), (2.58, 0, 2.08)], [0.2, 0.16, 0.11, 0.07, 0.02], n=6)   # 갈고리 부리
    tube([(2.12, 0, 2.38), (2.38, 0, 2.33)], [0.12, 0.06], n=6)    # 아래 부리
    for side in (1, -1):                                           # 날개: 앞에서 보면 넓게 펼친 V자 (홈 쪽 관중석에서 읽힌다)
        bone = [(0.5 - 0.5 * u, side * (0.45 + 4.4 * u), 2.0 + 2.6 * u - 0.5 * u * u) for u in [i / 10 for i in range(11)]]
        tube(bone, [0.34 - 0.22 * i / 10 for i in range(11)], n=6)  # 날개 앞 가장자리 (어깨에서 손목까지)
        for i in range(10):
            f, o, h = bone[i]
            for row, (ln, back) in enumerate(((0.8, 0.10), (1.45, 0.22))):   # 덮깃 두 겹
                feather((f - back, o, h - 0.02), (f - back - 0.25, o + side * 0.15, h - ln), 0.6 - 0.1 * row, bend=0.06)
            if abs(o) < 3.6:                                       # 둘째날개깃: 아래로 길게 늘어진 뒤 가장자리
                feather((f - 0.35, o, h - 0.3), (f - 0.7, o + side * 0.25, h - 2.6 + 0.08 * i), 0.55, bend=0.1)
        wf, wo, wh = bone[-1]
        for j in range(7):                                         # 첫째날개깃: 손목에서 손가락처럼 벌어진다
            a = math.radians(35 - 17 * j)
            ln = 2.7 - 0.1 * abs(j - 3)
            feather((wf - 0.3, wo - side * 0.12 * j, wh - 0.18 * j), (wf - 0.55, wo + side * ln * math.cos(a), wh - 0.18 * j + ln * math.sin(a)), 0.42, bend=0.1)
    for j in range(9):                                             # 꽁지깃: 부채꼴
        a = math.radians(-40 + 10 * j)
        feather((-1.35, 0.15 * math.sin(a), 1.15), (-1.35 - 1.7 * math.cos(a), 1.7 * math.sin(a), 0.85), 0.45, bend=0.05, toward=(0.0, 0.0, 1.0))
    for side in (1, -1):                                           # 다리 깃털과 발톱
        tube([(0.15, side * 0.32, 0.95), (0.25, side * 0.36, 0.45), (0.3, side * 0.36, 0.15)], [0.24, 0.17, 0.1], n=6)
        for d in (-0.35, 0.0, 0.35):
            tube([(0.3, side * 0.36, 0.15), (0.55, side * (0.36 + d * 0.6), 0.05), (0.66, side * (0.36 + d * 0.7), -0.12)], [0.07, 0.05, 0.015], n=5)
        tube([(0.3, side * 0.36, 0.15), (0.05, side * 0.36, 0.02), (-0.02, side * 0.36, -0.12)], [0.06, 0.045, 0.015], n=5)

LIGHTS = []
RIN, ROUT = 45.0, 74.0
roof_z = lambda r: 33.5 + (r - RIN) * 0.10                # 바깥으로 조금 들린 얇은 판
for s in (1, -1):
    lo, hi = sorted((s * (TURN + 36.0), s * (TOP_T + (16.0 if s > 0 else 21.0))))
    ts = Infield.cuts(lo, hi)
    for a, b in zip(ts, ts[1:]):
        q = [Infield.at(r, t, roof_z(r)) for r, t in ((RIN, a), (ROUT, a), (ROUT, b), (RIN, b))]
        face(shell, q, "djcanopyt", UP)                        # 위에서 보면 밝은 은회색 금속 지붕 [항공 사진]
        face(shell, [(x, y, z - 0.10) for x, y, z in q], "djcanopyb", DOWN)
        shell.beam(Infield.at(RIN + 0.5, a, roof_z(RIN + 0.5) + 0.2), Infield.at(ROUT - 0.5, a, roof_z(ROUT - 0.5) + 0.2), 0.22, "djroofs")   # 위로 드러난 보
    for r in range(int(RIN) + 4, int(ROUT), 4):                  # 판 이음매
        sheet(shell, Infield, r - 0.03, roof_z(r) + 0.02, r + 0.03, roof_z(r) + 0.02, lo, hi, "djseaml", "up")
    sheet(shell, Infield, RIN, roof_z(RIN) - 1.1, RIN, roof_z(RIN), lo, hi, "djcanopy", "in")      # 앞 끝의 두꺼운 테
    sheet(shell, Infield, RIN, roof_z(RIN) - 1.1, RIN + 0.8, roof_z(RIN) - 1.1, lo, hi, "djcanopy", "down")
    n = int((hi - lo) / 5.5)
    for k in range(n + 1):                            # 차양 밑의 큰 보와 위층 뒤에서 올라온 V 기둥
        t = lo + (hi - lo) * k / n
        shell.beam(Infield.at(RIN, t, roof_z(RIN) - 0.7), Infield.at(ROUT, t, roof_z(ROUT) - 0.7), 0.42, "djsteel2")
        shell.beam(Infield.at(RT + 1.5, t, ZT + 1.6), Infield.at(RIN + 5.0, t, roof_z(RIN + 5.0) - 0.7), 0.36, "djsteel2")
        shell.beam(Infield.at(RT + 1.5, t, ZT + 1.6), Infield.at(ROUT - 1.5, t, roof_z(ROUT - 1.5) - 0.7), 0.36, "djsteel2")
    for r in (RIN + 0.5, (RIN + ROUT) / 2, ROUT - 0.5):
        ts2 = Infield.cuts(lo, hi)
        for a, b in zip(ts2, ts2[1:]):
            shell.beam(Infield.at(r, a, roof_z(r) - 0.45), Infield.at(r, b, roof_z(r) - 0.45), 0.16, "djsteel2")
    t = s * (TOP_T - 4.0)                             # [사진] 차양 바깥 끝 위의 큰 조명: 기둥 둘에 얹힌 등판
    x, y, _ = Infield.at(RIN + 3.0, t)
    nn = math.atan2(-y, 55.0 - x)
    LIGHTS.append((x, y))                             # 캐노피 앞 끝 밑의 등 (밤 조명 자리)
    sheet(shell, Infield, RIN + 0.6, roof_z(RIN + 0.6) - 1.15, RIN + 1.4, roof_z(RIN + 1.4) - 1.15, lo, hi, "lamp", "down")

# --- 바깥벽 [사진 2024-10 외관] ---
cols = [TURN * i / 8 for i in range(8)] + [TURN + 7.0 * i for i in range(11)]
cols = sorted({*cols, *(-t for t in cols)})
gpx = random.Random(52)
GATE = 24.0                                           # [사진 2025 정문] 홈 뒤 가운데는 기운 판 둘과 유리
for t in cols:
    if abs(t) < GATE:
        continue
    f, a = local(Infield, 0, t)
    shell.box(f(67.0, 0, 13.2), (1.6, 1.1, 26.4), a, "djbeige")
    both(shell, [Infield.at(58.0, t, 19.5), Infield.at(73.6, t, 28.5), Infield.at(73.6, t, 26.9), Infield.at(58.0, t, 16.2)], "djbeige")
for a, b in zip(cols, cols[1:]):                      # 기둥 사이 위쪽의 기울어진 걸개: 정문과 같은 짙은 남회색 판 [사진 2025 외관]
    if max(abs(a), abs(b)) <= GATE:
        continue
    e, o = (b - a) * 0.07, Infield.out((a + b) / 2)
    for k in range(int((b - a) * Infield.speed(70, a) / 1.6)):   # 판 위의 밝은 회색 짧은 줄
        if gpx.random() < 0.45:
            u = (k + 0.5) / int((b - a) * Infield.speed(70, a) / 1.6)
            tt, zz = a + e + (b - a - 2 * e) * u, 21.0 + 4.6 * gpx.random()
            rr = 68.2 + 4.0 * (zz - 20.2) / 6.4 + 0.06
            face(shell, [Infield.at(rr, tt - 0.5, zz), Infield.at(rr, tt + 0.5, zz), Infield.at(rr + 0.05, tt + 0.5, zz + 0.32), Infield.at(rr + 0.05, tt - 0.5, zz + 0.32)], "djfacadeb", (math.cos(o), math.sin(o), -0.5))
    for r0, z0, r1, z1, c in ((68.2, 20.2, 72.2, 26.6, "djfacade"), (67.9, 19.0, 68.2, 20.2, "djnavy")):
        face(shell, [Infield.at(r0, a + e, z0), Infield.at(r0, b - e, z0), Infield.at(r1, b - e, z1), Infield.at(r1, a + e, z1)], c, (math.cos(o), math.sin(o), -0.5))
for z in (4.6, 9.2, 13.6):
    slab(shell, Infield, 57.0, 66.2, z - 0.4, z, -TOP_T, TOP_T, "djconc")
    sheet(shell, Infield, 66.22, z - 0.6, 66.22, z + 1.05, -TOP_T, TOP_T, "djpink" if z < 10 else "djbeige", "out")
    sheet(shell, Infield, 66.18, z, 66.18, z + 1.05, -TOP_T, TOP_T, "djbeige", "in")
sheet(shell, Infield, 60.0, 0, 60.0, 19.0, -TOP_T, TOP_T, "djstep", "out")
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "djpave", "up")           # 게임이 까는 잔디 판이 벽 밖으로 보이지 않게 덮는다
sheet(shell, Infield, 60.1, 1.0, 60.1, 3.6, -TOP_T, TOP_T, "djglass", "out")
for s in (1, -1):                                     # 분홍 계단 난간벽
    for u in (14.0, 44.0):
        for k in range(12):
            z = 0.4 + 0.75 * k
            f, a = local(Infield, 70.0, s * (TURN + u + 1.7 * k))
            shell.box(f(0, 0, z / 2), (3.6, 1.72, z), a, "djconc")
            shell.box(f(1.9, 0, z + 0.2), (0.3, 1.72, 2.6), a, "djpink")
gx, gy, _ = Infield.at(96.0, 22.0)                    # [사진] 정문 앞 받침 위의 큰 은색 독수리 (1루 쪽 광장)
shell.box((gx, gy, 1.2), (4.0, 4.0, 2.4), 0.0, "djconc")
eagle(shell, gx, gy, 2.4, math.atan2(-gy, -gx) + math.pi, 8.0)
for t, word, c in ((TURN + 60, "1루 매표소", "djred"), (-TURN - 60, "3루 출입구", "djred"), (TURN + 36, "1루 GATE", "djgreen"), (-TURN - 36, "3루 GATE", "djgreen")):
    f, a = local(Infield, 69.5, t)
    shell.box(f(0, 0, 2.2), (5.0, 11.0, 4.4), a, "djwall")
    shell.box(f(2.55, 0, 1.6), (0.1, 9.0, 3.2), a, "djblack")
    shell.box(f(2.6, 0, 4.2), (0.25, 11.2, 1.5), a, c)
    shell.text(word, f(2.80, 0, 4.2), a, 1.0, "djmark")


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


MONSTER = 27.8                                       # [공표] 우익 폴에서 32m: 8m 높이 몬스터월 (투명 LED)
wall_h = lambda deg: 8.0 if deg >= MONSTER else 2.4
for i, (p, q) in enumerate(zip(outfield, outfield[1:])):
    deg = -45 + 90 * (i + 0.5) / 96
    fence(p, q, wall_h(deg), "djglassd" if deg >= MONSTER else "djpad", "djyellow")        # [공표] 주황 홈런 라인, 철망 없는 2.4m 검은 담장
gr = random.Random(9)
for p, q in zip(outfield, outfield[1:]):              # 담장 아래쪽에 튄 흙 [더쇼 26]: 위로 갈수록 옅어지는 들쭉날쭉한 띠
    n = max(1, int(math.dist(p, q) / 0.5))
    for i in range(n):
        u, v = ((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e) for e in (i / n, (i + 1) / n))
        for off, h, c in ((0.012, 0.42, "djgrime"), (0.020, 0.16, "djgrimeb")):
            w = lambda t: (t[0] * (1 - off / math.hypot(*t)), t[1] * (1 - off / math.hypot(*t)))
            face(shell, [(*w(u), 0.0), (*w(v), 0.0), (*w(v), h * gr.uniform(0.45, 1.2)), (*w(u), h * gr.uniform(0.45, 1.2))], c, (-u[0], -u[1], 0))
for i, (x, y) in enumerate(outfield):                 # 쿠션 이음매, 몬스터월은 유리 틀
    deg = -45 + 90 * i / 96
    k = 1 - 0.015 / math.hypot(x, y)
    if deg >= MONSTER or i % 2 == 0:
        shell.beam((x * k, y * k, 0.03), (x * k, y * k, wall_h(deg) - 0.03), 0.16 if deg >= MONSTER else 0.035, "djframe" if deg >= MONSTER else "djpadb")
for z in (2.4, 4.0, 5.6, 7.9):                                # 몬스터월 가로 틀
    for p, q in zip(outfield, outfield[1:]):
        if math.degrees(math.atan2(p[1], p[0])) >= MONSTER:
            k = 1 - 0.02 / math.hypot(*p)
            shell.beam((p[0] * k, p[1] * k, z), (q[0] * k, q[1] * k, z), 0.12, "djframe")


def on_fence(deg, off):
    (x0, y0), (x1, y1) = fence_at(deg - 0.5), fence_at(deg + 0.5)
    n = math.atan2(-(x1 - x0), y1 - y0)
    x, y = fence_at(deg)
    n = n if math.cos(n) * -x + math.sin(n) * -y > 0 else n + math.pi
    return (x + math.cos(n) * off, y + math.sin(n) * off), n


WORDS = ("대전", "BALLPARK", "대전야구장", "2026 KBO", "DAEJEON", "홈런", "EAGLES", "프로야구")
for i in range(17):                                   # 담장 글자 (실제 광고 대신)
    d = -28.5 + 4.15 * i
    if abs(d) < 2.4 or abs(abs(d) - 22.5) < 1.8 or abs(d) > 41.5 or d > MONSTER - 1:
        continue
    (x, y), n = on_fence(d, 0.17)
    shell.text(WORDS[i % 8], (x, y, 1.25), n, 1.45 if len(WORDS[i % 8]) < 8 else 1.1, "djmark")
for d, w in ((0.0, "122m"), (-43.3, "99m"), (-22.5, "115m"), (22.5, "112m")):
    (x, y), n = on_fence(d, 0.19)
    shell.text(w, (x, y, 1.2), n, 0.9, "djmark")
for d0, d1, c, w in ((-41.5, -36.2, "djred", "DAEJEON"), (-36.0, -32.2, "djblack", "BALLPARK")):   # [사진] 좌익 구석의 긴 LED 광고판
    for i in range(4):
        (x0, y0), n = on_fence(d0 + (d1 - d0) * i / 4, 0.05)
        (x1, y1), _ = on_fence(d0 + (d1 - d0) * (i + 1) / 4, 0.05)
        face(shell, [(x0, y0, 0.55), (x1, y1, 0.55), (x1, y1, 2.35), (x0, y0, 2.35)], c, (-x0, -y0, 0))
    (x, y), n = on_fence((d0 + d1) / 2, 0.24)
    shell.text(w, (x, y, 1.45), n, 1.15, "djmark")
for s in (1, -1):                                     # 폴대 아래 세로 광고판
    x, y = fence_at(45 * s)
    n = math.atan2(-y, -x)
    shell.box((x + 0.12, y + 0.12 * s, 8.6 if s < 0 else 13.0), (0.16, 1.25, 9.5), n, "djred")
    for z in range(0, 27, 3):                         # 굵은 관과 뒤에 붙은 점검 사다리 [사진]
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.42, "djyellow")
    for o in (-0.22, 0.22):
        shell.beam((x + 0.85 + o, y + 0.85 * s - o * s, 3), (x + 0.85 + o, y + 0.85 * s - o * s, 26.5), 0.05, "steel")
    for i in range(47):
        shell.beam((x + 0.63, y + 1.07 * s, 3.2 + 0.5 * i), (x + 1.07, y + 0.63 * s, 3.2 + 0.5 * i), 0.035, "steel")
    for i, ch in enumerate("HANWHA"):
        shell.text(ch, (x + math.cos(n) * 0.10 + 0.12, y + math.sin(n) * 0.10 + 0.12 * s, (12.4 if s < 0 else 16.8) - 1.25 * i), n, 1.0, "djmark")



# --- 외야 [사진 2025 홈 뒤 전경, 느낌: 목표 그림]: 좌중간 큰 전광판, 가운데 검은 건물, 우중간 조명·전광판 틀, 우익 몬스터월과 복층 불펜 ---
class Ring:
    """담장을 따라 도는 좌표. t: 홈에서 본 각 (도, + 우익), R: 담장 뒤로 떨어진 거리"""
    @staticmethod
    def at(R, t, z=0.0):
        x, y = fence_at(t, R)
        return x, y, z

    @staticmethod
    def out(t):
        return math.radians(t)

    @staticmethod
    def speed(R, t):
        return math.radians(math.hypot(*fence_at(t, R)))

    @staticmethod
    def cuts(t0, t1):
        return sorted({t0, t1} | {11.25 * i / 6 for i in range(-30, 31) if t0 < 11.25 * i / 6 < t1})


OF0, OFD, OFH, OFZ, OFN = 3.2, 0.85, 0.45, 3.0, 12    # 담장 뒤 3.2m 부터 12줄 [사진: 외야 남색 의자]
OA = [-41.0, -35.0, -29.0, -23.0, -17.0, -11.0, -6.0, 6.0, 11.0, 16.0]
outer = lambda k, t: PAINT_GREEN if k < 7 else PAINT_GRAY
LAWN0, LAWN1 = -44.0, -15.0
OT0 = OFZ + OFH * (OFN - 1)                           # 잔디석 맨 위는 외야석 꼭대기와 같다
for k in range(6):                                    # 좌익 계단식 잔디석 [사진 p58: 전광판 밑]
    r0, r1, z = OF0 + 1.7 * k, OF0 + 1.7 * (k + 1), 0.55 + (OT0 - 0.55) * (k + 1) / 6
    slab(shell, Ring, r0, r1, 0.0, z, LAWN0, LAWN1, "djconc", "djlawnb")
    sheet(shell, Ring, r0 - 0.01, z - 0.25, r0 - 0.01, z, LAWN0, LAWN1, "djconc", "in")
rail(shell, Ring, OF0 - 0.1, 0.55, LAWN0, LAWN1, 0.95, every=2.0)
for t0, t1 in ((LAWN1, -4.2), (4.2, 20.5)):
    stand("외야석", Ring, OF0, OFD, OFN, OFZ, OFH, t0, t1, OA, outer, deep=OFZ)
    rail(shell, Ring, OF0 - 0.1, OFZ, t0, t1, 0.95, every=2.0)
    sheet(shell, Ring, 0.3, 0.04, OF0, 0.04, t0, t1, "djstep", "up")
    sheet(shell, Ring, OF0 - 0.16, 0, OF0 - 0.16, OFZ + 0.05, t0, t1, "djconc", "in")
    sheet(shell, Ring, OF0 - 0.17, OFZ - 0.7, OF0 - 0.17, OFZ + 0.05, t0, t1, "djred", "in")   # 관중석 앞 주황 띠
    for t in (t0, t1):
        for k in range(OFN):
            r, z = OF0 + OFD * k, OFZ + OFH * k
            both(shell, [Ring.at(r, t, 0), Ring.at(r + OFD, t, 0), Ring.at(r + OFD, t, z + 1.0), Ring.at(r, t, z + 1.0)], "djbeige")
OT, OR = OFZ + OFH * (OFN - 1), OF0 + OFD * OFN
sheet(shell, Ring, OR, OT, OR + 3.5, OT, -44.0, 20.5, "djconc", "up")              # 뒤 통로
rail(shell, Ring, OR + 3.4, OT, -44.0, 20.5, 1.1)
sheet(shell, Ring, OR + 3.5, 0, OR + 3.5, OT + 1.1, -44.0, 20.5, "djbeige", "out")
sheet(shell, Ring, OR, 0, OR + 3.5, 0.06, -44.0, 20.5, "djpave", "up")

# 가운데: 검은 배터스아이 벽과 낮은 검은 건물 (위는 유리) [사진]
slab(shell, Ring, 0.3, 14.0, 0, 7.5, -4.2, 4.2, "djpadb", "djpadb")
sheet(shell, Ring, 0.29, 7.5, 0.29, 10.5, -4.2, 4.2, "djglassd", "in")
slab(shell, Ring, 1.5, 14.0, 7.5, 10.6, -4.2, 4.2, "djglassd", "djpadb")
for t in (-4.2, -2.1, 0.0, 2.1, 4.2):
    shell.beam(Ring.at(0.25, t, 7.5), Ring.at(0.25, t, 10.6), 0.12, "djpadb")
for i in range(17):                                   # [공표·항공 사진] 가운데 건물 위의 은색 불꽃 조명 조형물: 위로 솟아 바깥으로 휘는 관
    phi = math.radians(-72 + 9 * i)
    bx0, by0, _ = Ring.at(7.5, 0.0)
    pts = []
    for j in range(9):
        u = j / 8
        rr, hh = 9.0 * u ** 1.4, 15.0 * math.sin(u * 2.2) / math.sin(2.2) if u < 0.9 else 15.0 - 3 * (u - 0.9)
        pts.append((bx0 + rr * math.sin(phi) * 0.35, by0 + rr * math.sin(phi), 10.6 + hh * (0.75 + 0.25 * math.cos(phi))))
    for a2, b2 in zip(pts, pts[1:]):
        shell.beam(a2, b2, 0.22, "djsilver")

# 좌중간 큰 전광판 [사진 p58·p59·p60: 외야 잔디석 뒤, 다리 다섯 위의 검은 상자, 위로 기둥 둘이 받친 조명 막대]
BT, BR, BW, BH, BZ = -25.0, OR + 6.0, 34.0, 19.0, 9.0
bx, by, _ = Ring.at(BR, BT)
byaw = math.atan2(-by, 20.0 - bx)                     # 내야 쪽을 본다
bf = lambda f, o, z: (bx + math.cos(byaw) * f - math.sin(byaw) * o, by + math.sin(byaw) * f + math.cos(byaw) * o, z)
shell.box(bf(-1.6, 0, BZ + BH / 2), (3.0, BW + 1.0, BH + 1.0), byaw, "djblack")       # 깊은 상자 [항공 사진: 뒤가 두껍다]
shell.box(bf(-0.05, 0, BZ + BH / 2), (0.1, BW, BH), byaw, "djscreen")
shell.box(bf(-1.6, 0, BZ - 0.7), (3.2, BW + 1.0, 1.4), byaw, "djblack")              # 밑 받침 띠
for k in range(5):                                    # 다리 다섯
    o = -BW / 2 + 2.5 + (BW - 5.0) * k / 4
    shell.box(bf(-1.6, o, (BZ - 1.4) / 2), (1.6, 1.3, BZ - 1.4), byaw, "djblack")
for k in range(int(BW / 1.1)):                        # 뒷면 패널 줄 [항공 사진]
    o = -BW / 2 + 0.55 + 1.1 * k
    shell.box(bf(-3.12, o, BZ + BH / 2), (0.06, 0.08, BH), byaw, "djdark")
for o in (-BW * 0.35, BW * 0.35):                     # 위로 솟은 기둥 둘
    shell.box(bf(-1.6, o, BZ + BH + 0.5 + 4.6), (0.6, 0.6, 9.2), byaw, "djsteel2")
shell.beam(bf(-1.6, -BW * 0.35, BZ + BH + 8.2), bf(-1.6, BW * 0.35, BZ + BH + 8.2), 0.35, "djsteel2")
bank(*bf(-1.4, 0, 0)[:2], BZ + BH + 9.4, byaw, BW * 1.1, 2)
SB = (*bf(0, 0, 0)[:2], BZ + BH / 2, math.degrees(byaw))

# 우익 조명탑 [사진 p13·p59·p60: 검은 굵은 기둥 둘, 가운데 가로대 둘, 꼭대기 흰 조명 막대. 독수리는 2025 개장 때 막대 위]
FT, FR, FH = 22.0, OR - 2.0, 36.0
fx, fy, _ = Ring.at(FR, FT)
fyaw = math.atan2(-fy, 20.0 - fx)
ff = lambda f, o, z: (fx + math.cos(fyaw) * f - math.sin(fyaw) * o, fy + math.sin(fyaw) * f + math.cos(fyaw) * o, z)
for o in (-9.0, 9.0):
    shell.box(ff(-1.5, o, FH / 2), (1.3, 1.3, FH), fyaw, "djblack")
for z in (FH * 0.6, FH * 0.68):
    shell.box(ff(-1.5, 0, z), (0.7, 18.0, 0.6), fyaw, "djblack")
shell.box(ff(-1.5, 0, FH - 0.3), (1.0, 18.0, 0.6), fyaw, "djblack")
bank(*ff(-1.2, 0, 0)[:2], FH, fyaw, 30.0, 2)
eagle(shell, *ff(-1.2, 0, 0)[:2], FH + 2.6 + 0.9, fyaw, 11.0)   # [공표·사진] 외야 우측 조명탑 꼭대기의 독수리

# 우익: 몬스터월 뒤의 복층 불펜과 유리 건물 [공표: 1층 홈, 2층 원정]
MT0, MT1 = 27.0, 46.0
slab(shell, Ring, 0.35, 11.0, 0, 3.6, MT0, MT1, "djconc", "djstep")
slab(shell, Ring, 0.35, 11.0, 3.6, 3.9, MT0, MT1, "djconc", "djstep")
sheet(shell, Ring, 0.35, 3.9, 11.0, 3.9, MT0, MT1, "djturf", "up")
sheet(shell, Ring, 11.0, 0, 11.0, 13.5, MT0, MT1, "djglassd", "in")
slab(shell, Ring, 8.2, 16.0, 8.0, 13.5, MT0, MT1, "djglassb", "djconc")
sheet(shell, Ring, 8.15, 8.0, 8.15, 13.5, MT0, MT1, "djglassb", "in")
for t in Ring.cuts(MT0, MT1)[::2]:
    shell.beam(Ring.at(8.1, t, 8.0), Ring.at(8.1, t, 13.5), 0.14, "djsteel2")
sheet(shell, Ring, 8.1, 13.5, 8.1, 14.4, MT0, MT1, "djred", "in")
rail(shell, Ring, 8.4, 13.5, MT0, MT1, 1.1)

# 담장 뒤 바닥
sheet(shell, Ring, 0.3, 0.03, 40.0, 0.03, -50.0, 50.0, "djpave", "up")
OB0, OB1, OBH = OR + 3.6, 54.0, OT + 1.1             # 외야석 뒤 저층 건물: 높이는 외야석 꼭대기, 평지붕은 밝은 회색
OBT0, OBT1 = -13.0, 24.0
slab(shell, Ring, OB0, OB1, 0.0, OBH, OBT0, OBT1, "djobwall", "djroofw")
for t in (-6.0, 10.0):                         # 바깥 계단과 광장으로 내려가는 경사로
    for k in range(int(OBH / 0.3)):
        slab(shell, Ring, OB1 + 0.3 * k, OB1 + 0.3 * k + 0.3, 0.0, OBH - 0.3 * k, t - 2.0, t + 2.0, "djconc")
sheet(shell, Ring, OB1 + 0.02, 1.2, OB1 + 0.02, 3.4, OBT0 + 1, OBT1 - 1, "djglass", "out")   # 1층 유리 띠
sheet(shell, Ring, OB1 + 0.02, 5.4, OB1 + 0.02, 6.6, OBT0 + 1, OBT1 - 1, "djglass", "out")
for t in Ring.cuts(OBT0, OBT1):
    shell.beam(Ring.at(OB1 + 0.1, t, 0.0), Ring.at(OB1 + 0.1, t, OBH), 0.35, "djobwall")
sheet(shell, Ring, OB1 - 0.2, OBH, OB1 - 0.2, OBH + 1.0, OBT0, OBT1, "djobwall", "out")   # 옥상 난간
for t in range(-11, 23, 6):                            # 외야 뒤 건물 1층 출입구
    f, a = local(Ring, OB1 + 0.05, t)
    shell.box(f(0, 0, 1.6), (0.1, 3.2, 3.2), a, "djdark")
hv = random.Random(8)
for k in range(22):                                   # 옥상 설비
    t, r = hv.uniform(OBT0 + 1.5, OBT1 - 1.5), hv.uniform(OB0 + 4, OB1 - 4)
    f, a = local(Ring, r, t)
    if abs(t - BT) < 14 and r < BR + 3:
        continue
    shell.box(f(0, 0, OBH + 0.6), (hv.uniform(1.5, 4), hv.uniform(1.5, 5), 1.2), a, hv.choice(("djroofb", "djwall", "djsteel2")))
# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
MOUND, RI, TRACK = 18.44, 29.0, 4.6                   # 워닝트랙 너비는 사진에서 어림
FL = lambda u: 0.08                                   # [사진] 대전은 파울 라인 바로 바깥부터 잔디


def dirt_edge(deg):
    """마운드 가운데의 내야 흙 원을 홈에서 본 거리"""
    c = math.cos(math.radians(deg))
    return MOUND * c + math.sqrt(RI * RI - MOUND * MOUND * (1 - c * c))


def on_grass(x, y):
    d, r = math.degrees(math.atan2(y, x)), math.hypot(x, y)
    return -45 <= d <= 45 and dirt_edge(d) <= r <= math.hypot(*fence_at(d)) - TRACK


SQ = 6.0                                              # [사진·느낌] 홈에서 중견수 쪽으로 곧게 뻗은 줄무늬 잔디
for a in range(24):
    for b in range(-20, 20):
        color = "djgrassa" if b % 2 else "djgrassb"
        n = 1 if all(on_grass(u, v) for u in (a * SQ, a * SQ + SQ) for v in (b * SQ, b * SQ + SQ)) else 8
        for p in range(n):
            for q in range(n):
                u0, v0, w = a * SQ + SQ * p / n, b * SQ + SQ * q / n, SQ / n
                if n == 1 or on_grass(u0 + w / 2, v0 + w / 2):
                    pt = lambda u, v: (u, v, 0.0125)
                    face(field, [pt(u0, v0), pt(u0 + w, v0), pt(u0 + w, v0 + w), pt(u0, v0 + w)], color, UP)
for p, q in zip(outfield, outfield[1:]):              # 붉은 갈색 워닝트랙 [사진]
    g = lambda t: tuple(k * (1 - TRACK / math.hypot(*t)) for k in t)
    face(field, [(*g(p), 0.0135), (*p, 0.0135), (*q, 0.0135), (*g(q), 0.0135)], "djtrack", UP)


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


for s in (1, -1):                                     # [사진·느낌] 홈 원에서 내야 흙까지 파울 라인을 따라 이어지는 흙길 (라인 자리는 비워 둔다)
    u1 = dirt_edge(45.0) + 1.0
    for o0, o1 in ((0.06, 0.9), (-0.9, -0.06)):
        face(field, [foul(3.9, o0, s, 0.0140), foul(u1, o0, s, 0.0140), foul(u1, o1, s, 0.0140), foul(3.9, o1, s, 0.0140)], "djpath", UP)
hs = Infield.cuts(-NEAR, NEAR)                         # [사진] 홈 원 둘레부터 관중석 앞 붉은 띠까지 잔디로 메운다
for t0, t1 in zip(hs, hs[1:]):
    p0, p1 = Infield.at(19.8, t0, 0.0105), Infield.at(19.8, t1, 0.0105)
    c0 = [v * 4.0 / math.hypot(p0[0], p0[1]) for v in p0[:2]]
    c1 = [v * 4.0 / math.hypot(p1[0], p1[1]) for v in p1[:2]]
    face(field, [(*c0, 0.0105), p0, p1, (*c1, 0.0105)], "djturf", UP)
ts = Infield.cuts(0, FULL)
turn = next(t for t, u in zip(ts, ts[1:]) if (t + u) / 2 >= NEAR)
for s in (1, -1):                                     # [공표·사진] 2023년부터 파울 지역 전체가 인조잔디. 관중석을 따라 붉은 띠
    for t0, t1 in zip(ts, ts[1:]):
        r = 24.0 if (t0 + t1) / 2 < NEAR else 26.6
        band = [Infield.at(r - 4.2, s * t0, 0.0110), Infield.at(r, s * t0, 0.0110), Infield.at(r, s * t1, 0.0110), Infield.at(r - 4.2, s * t1, 0.0110)]
        if t1 <= END:
            face(field, band, "djturfr", UP)
            (a0, b0, o0), (a1, b1, o1) = to_line(t0, r - 4.2, s), to_line(t1, r - 4.2, s)
            if o0 and o1:
                face(field, [a0, b0, b1, a1], "djturf", UP)
            if t0 == turn:   # 붉은 띠가 물러나는 자리의 틈을 메운다
                a2, b2, o2 = to_line(t0, 24.0 - 4.2, s)
                face(field, [a2, b2, b0, a0], "djturf", UP)
    u0, u1, o0, o1 = (7.7, 16.3, 5.0, 8.0) if s < 0 else (8.2, 16.2, 5.0, 8.8)       # 파울 지역의 흰 네모 [사진]
    if s > 0:                                         # 1루 쪽 주자 레인: 라인에서 0.91m, 베이스까지 뒤쪽 절반 [규칙·사진]
        face(field, [foul(13.72, 0.91, s, 0.0125), foul(27.43, 0.91, s, 0.0125), foul(27.43, 0.99, s, 0.0125), foul(13.72, 0.99, s, 0.0125)], "djline", UP)
    for (u0, o0), (u1, o1) in (((20.5, 4.6), (20.5, 7.6)), ((26.6, 4.6), (26.6, 7.6)), ((20.5, 4.6), (26.6, 4.6))):   # 코치석
        w = 0.05
        du, do = (w, 0) if u0 == u1 else (0, w)
        face(field, [foul(u0 - du, o0 - do, s, 0.016), foul(u1 - du, o1 - do, s, 0.016), foul(u1 + du, o1 + do, s, 0.016), foul(u0 + du, o0 + do, s, 0.016)], "djline", UP)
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
        rake(lambda b, q: (MOUND + q * math.cos(b), q * math.sin(b), 0.00605), a, a + l / r, r, wr.uniform(0.02, 0.07), wr.choice(("djrake", "djrake", "djdrag")))
for _ in range(380):                                  # 워닝트랙
    a, l, o = wr.uniform(-43.5, 42), wr.uniform(1.5, 6.0), wr.uniform(0.35, TRACK - 0.25)

    def track(b, q):
        x, y = fence_at(math.degrees(b))
        k = 1 - (q - 100) / math.hypot(x, y)
        return x * k, y * k, 0.0137
    rake(track, math.radians(a), math.radians(a) + l / 110, 100 + o, wr.uniform(0.025, 0.08), wr.choice(("djtrackb", "djtrackb", "djdry")))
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
        scuff(x + wr.uniform(0.2, 2.9), y + wr.uniform(-2.2, 2.2), wr.uniform(0.25, 0.8), wr.uniform(0.15, 0.4), wr.uniform(0, 3), wr.choice(("djdry", "djwet")), 0.0061)
for x, y in ((31.5, 15.0), (31.5, -15.0), (41.5, 8.5), (41.5, -8.5)):   # 내야수가 서는 자리
    for _ in range(20):
        scuff(x + wr.uniform(-1.4, 1.4), y + wr.uniform(-1.4, 1.4), wr.uniform(0.3, 0.9), wr.uniform(0.15, 0.4), wr.uniform(0, 3), "djdry", 0.0061)
for s in (1, -1):                                     # 주루선: 발자국으로 밝아진 띠
    for i in range(16):
        u = 4 + 1.45 * i
        scuff((u + 0.35) * math.sqrt(0.5) , (u - 0.35) * math.sqrt(0.5) * s, 0.60, 0.17, math.pi / 4 * s, "djdry", 0.0061)
for i in range(48):                                   # 홈 주위의 흰 원
    a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
    p = lambda a, r: (r * math.cos(a), r * math.sin(a), 0.0235)
    if math.cos((a0 + a1) / 2) < 0.62:
        face(field, [p(a0, 3.96), p(a1, 3.96), p(a1, 4.10), p(a0, 4.10)], "djline", UP)
MARK = os.path.join(HERE, "hh_mark.json")              # 구단 마크의 윤곽. 상표라 저장소에는 넣지 않는다. 없으면 잔디만 둔다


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


MARKS = json.load(open(MARK, encoding="utf-8")) if os.path.exists(MARK) else []
if isinstance(MARKS, dict):                           # [사진] 포수 뒤 잔디의 구단 마크: 그림의 화소 줄(가로 구간)을 바닥 판으로 깐다
    k = MARKS["size"] / MARKS["span"]
    for n, (color, strips) in enumerate(MARKS["layers"]):
        z = 0.0128 + 0.0007 * n
        for row, c0, c1 in strips:
            X0, X1 = MARKS["x"] - (row - MARKS["cy"]) * k, MARKS["x"] - (row + 1 - MARKS["cy"]) * k
            Y0, Y1 = MARKS["y"] + (c0 - MARKS["cx"]) * k, MARKS["y"] + (c1 - MARKS["cx"]) * k
            face(field, [(X0, Y0, z), (X1, Y0, z), (X1, Y1, z), (X0, Y1, z)], color, UP)
    MARKS = []
if MARKS:                                             # [사진] 포수 뒤 잔디의 구단 글자: 홈 뒤 관중석에서 바로 읽힌다
    for body, color, size, x, y, *rest in MARKS:
        if rest:                                      # 글꼴과 테두리: [글꼴 파일, 테두리 색, 테두리 굵기(m)]
            kit.FONT = bpy.data.fonts.load(os.path.join(os.environ["WINDIR"], "Fonts", rest[0]))
            if len(rest) > 2:
                for i in range(12):
                    a = math.tau * i / 12
                    field.flat(body, (x + rest[2] * math.cos(a), y + rest[2] * math.sin(a), 0.0128), math.pi / 2, size, rest[1])
        field.flat(body, (x, y, 0.0135), math.pi / 2, size, color)
        kit.FONT = None


# --- 정문 [사진 2025 OSEN 정문, 조감도]: 둥근 벽에서 튀어나온 평평하고 각진 청남색 덩어리 둘(바깥으로 기움)에 가로 이음매와 밝은 회색 픽셀 줄,
#     가운데의 넓은 유리 커튼월, 위의 얇은 은회색 지붕과 검은 철골
P = Infield.at


GLASS = 6.5                                           # 가운데 유리 커튼월의 반폭 (도)
for t0, t1, top, dense in ((GLASS, GATE, 23.0, lambda e, z: 0.86 if 0.3 < e < 0.8 and 10.5 < z < 19.5 else 0.03), (-GATE, -GLASS, 25.5, lambda e, z: 0.86 if e < 0.55 and z > 12.0 else 0.03)):
    A, B = P(73.0, t0), P(73.0, t1)
    dx, dy = B[0] - A[0], B[1] - A[1]
    L = math.hypot(dx, dy)
    ux, uy = dx / L, dy / L
    nx, ny = uy, -ux
    if nx * (A[0] + B[0] - 2 * CX) + ny * (A[1] + B[1]) < 0:
        nx, ny = -nx, -ny
    lean = lambda z: 4.2 * (z - 8.0) / (top - 8.0)
    at = lambda e, o, z: (A[0] + dx * e + nx * o, A[1] + dy * e + ny * o, z)
    fn = (nx, ny, -0.27)
    face(shell, [at(0, 0, 8.0), at(1, 0, 8.0), at(1, lean(top), top), at(0, lean(top), top)], "djfacade", fn)
    face(shell, [at(0, -7.5, 8.0), at(1, -7.5, 8.0), at(1, 0, 8.0), at(0, 0, 8.0)], "djfacade", DOWN)
    face(shell, [at(0, -7.5, top), at(0, lean(top), top), at(1, lean(top), top), at(1, -7.5, top)], "djfacade", UP)
    for e, sd in ((0, -1), (1, 1)):
        face(shell, [at(e, -7.5, 8.0), at(e, 0, 8.0), at(e, lean(top), top), at(e, -7.5, top)], "djfacade", (ux * sd, uy * sd, 0))
    z = 8.62
    while z < top - 0.2:                              # 가로 이음매
        face(shell, [at(0.004, lean(z) + 0.03, z), at(0.996, lean(z) + 0.03, z), at(0.996, lean(z + 0.05) + 0.03, z + 0.05), at(0.004, lean(z + 0.05) + 0.03, z + 0.05)], "djseam", fn)
        z += 0.31
    for row in range(int((top - 10.0) / 0.62)):
        z = 9.32 + row * 0.62
        x = 0.4
        while x < L - 0.4:
            w = gpx.choice((0.6, 0.9, 1.2, 1.8, 2.4))
            if gpx.random() < dense(x / L, z) and x + w < L - 0.4:
                e0, e1 = x / L, (x + w) / L
                face(shell, [at(e0, lean(z) + 0.05, z), at(e1, lean(z) + 0.05, z), at(e1, lean(z + 0.3) + 0.05, z + 0.3), at(e0, lean(z + 0.3) + 0.05, z + 0.3)], "djfacadeb", fn)
            x += w + 0.25
    for k in range(5):                                # 아래층: 안으로 물러난 유리와 검은 기둥
        e = (k + 0.5) / 5
        shell.beam(at(e, -1.0, 0.0), at(e, -1.0, 8.0), 0.85, "djblack")
    if t0 > 0:
        tx_, ty_, _ = at(0.5, lean(top - 1.8) + 0.12, 0)
        shell.text("대전 한화생명볼파크  Daejeon Hanwha Life Ballpark", (tx_, ty_, top - 1.8), math.atan2(ny, nx), 0.95, "djmark")
sheet(shell, Infield, 67.4, 8.0, 67.4, 26.0, -GLASS - 0.5, GLASS + 0.5, "djglasst", "out")    # 가운데 넓은 유리: 안이 비친다
sheet(shell, Infield, 67.4, 0.0, 67.4, 8.0, -GLASS - 0.5, GLASS + 0.5, "djglasst", "out")
for z0 in (8.0, 12.6, 17.2, 21.8):                     # 유리 뒤 층 바닥 (앞 끝 검은 띠)과 천장 줄 등
    slab(shell, Infield, 60.5, 67.3, z0 - 0.35, z0, -GLASS - 0.5, GLASS + 0.5, "djdark", "djconc")
    for k in range(5):
        sheet(shell, Infield, 61.5 + 1.3 * k, z0 + 4.15, 61.9 + 1.3 * k, z0 + 4.15, -GLASS, GLASS, "djlampw", "down")
sheet(shell, Infield, 60.5, 0.0, 60.5, 26.0, -GLASS - 0.5, GLASS + 0.5, "djroomb", "out")
for t0_, t1_ in ((-GATE, -GLASS - 0.5), (GLASS + 0.5, GATE)):
    sheet(shell, Infield, 67.4, 0.0, 67.4, 8.0, t0_, t1_, "djglassg", "out")                 # 아래 유리
for i in range(-13, 14):
    t = GATE * i / 13
    shell.beam(P(67.5, t, 0.0), P(67.5, t, 8.0 if abs(t) > GLASS + 0.4 else 26.0), 0.09, "djblack")
for i in range(-18, 18):                              # 유리 뒤의 실내: 층 바닥과 불 켜진 방
    t = GLASS * (i + 0.5) / 18
    for z0 in (8.6, 13.2, 17.8, 22.4):
        f, a = local(Infield, 61.0, t)
        shell.box(f(0, 0, z0 + 1.6), (0.05, GLASS * 66 * math.pi / 180 / 18 * 0.96, 3.0), a, "djroom" if (i * 7 + int(z0)) % 3 else "djdark")
for z in (3.6, 8.0, 10.3, 12.6, 14.9, 17.2, 19.5, 21.8, 24.1, 26.0):
    w = GATE if z < 8.1 else GLASS + 0.5
    shell.beam(P(67.5, -w, z), P(67.5, w, z), 0.08, "djblack")
slab(shell, Infield, 60.0, 77.5, 26.2, 26.55, -GATE - 2.0, GATE + 2.0, "djroofs")      # 얇은 은회색 지붕
RA, RB_ = P(81.5, -GATE - 3.0), P(81.5, GATE + 3.0)     # 그 위의 곧은 금속 지붕: 앞 끝이 한 직선 [사진 2025 정문]
ts = Infield.cuts(-GATE - 3.0, GATE + 3.0)
for a, b in zip(ts, ts[1:]):
    ea, eb = (a + GATE + 3.0) / (2 * GATE + 6.0), (b + GATE + 3.0) / (2 * GATE + 6.0)
    fa = (RA[0] + (RB_[0] - RA[0]) * ea, RA[1] + (RB_[1] - RA[1]) * ea)
    fb = (RA[0] + (RB_[0] - RA[0]) * eb, RA[1] + (RB_[1] - RA[1]) * eb)
    q = [P(60.0, a, 32.2), (*fa, 32.2), (*fb, 32.2), P(60.0, b, 32.2)]
    face(shell, q, "djroofs", UP)
    face(shell, [(x, y, 31.85) for x, y, _ in q], "djroofs", DOWN)
face(shell, [(*RA[:2], 31.85), (*RB_[:2], 31.85), (*RB_[:2], 32.2), (*RA[:2], 32.2)], "djroofs", (math.cos(math.pi), 0, 0))
for i in range(13):
    e = i / 12
    fx_, fy_ = RA[0] + (RB_[0] - RA[0]) * e, RA[1] + (RB_[1] - RA[1]) * e
    t = -GATE - 3.0 + (2 * GATE + 6.0) * e
    shell.beam(P(72.0, t, 26.6), (fx_ + 1.0, fy_, 31.8), 0.22, "djblack")
    shell.beam(P(66.0, t, 26.6), P(66.0, t, 31.8), 0.3, "djblack")
for i in range(-10, 11):
    t = (GATE + 1.5) * i / 10
    shell.beam(P(66.5, t, 25.5), P(77.0, t, 26.15), 0.20, "djblack")
    shell.beam(P(67.4, t, 26.0), P(72.0, t, 25.3), 0.12, "djblack")

# --- 정문 앞 광장의 타자 조형물 [사진 2025]: 흰색·남색으로 휘어 돌아가는 큰 고리 둘과 금색 타자, 둘레의 주황 영구결번 숫자 ---
sx, sy, _ = Infield.at(97.0, 0.0)
shell.box((sx, sy, 0.78), (7.0, 9.0, 1.56), 0.0, "djstone")
shell.box((sx, sy, 1.58), (7.1, 9.1, 0.06), 0.0, "djstonel")
for k in range(1, 6):
    shell.box((sx, sy - 4.5 + 1.5 * k, 0.78), (7.04, 0.03, 1.56), 0.0, "djseam")
for span_, hh, w, col, yaw, lean in ((5.0, 13.0, 0.6, "djsilver", 0.0, 1.2), (5.4, 11.6, 0.66, "djnavy2", 0.55, -1.1)):
    pts = []
    for i in range(61):
        u = math.pi * i / 60
        q = -math.cos(u) * span_ / 2
        q *= 1.0 - 0.62 * math.sin(u) ** 1.5             # 다리가 모여 올라가 위는 둥근 물방울 고리 [사진 2025 정문]
        q += 0.35 * math.sin(2 * u) * (1 if col == "djsilver" else -1)   # 좌우가 조금 다르게 휜다
        pts.append((sx + math.cos(yaw) * lean * math.sin(u) - math.sin(yaw) * q, sy + math.sin(yaw) * lean * math.sin(u) + math.cos(yaw) * q, 1.6 + hh * math.sin(u) ** 0.6))
    rad = [w * (1.0 - 0.35 * math.sin(math.pi * i / 60)) for i in range(61)]
    other = "djnavy2" if col == "djsilver" else "djsilver"
    cut = 18 if col == "djsilver" else 44                 # 은색 고리는 왼쪽 다리 아래가 남색, 남색 고리는 오른쪽 다리 아래가 은색
    if col == "djsilver":
        tube_path(shell, pts[:cut + 1], rad[:cut + 1], other, 20); tube_path(shell, pts[cut:], rad[cut:], col, 20)
    else:
        tube_path(shell, pts[:cut + 1], rad[:cut + 1], col, 20); tube_path(shell, pts[cut:], rad[cut:], other, 20)
blob(shell, (sx + 0.15, sy, 1.6 + 10.0), (0.7, 0.7, 0.7), "djplate", nu=28, nv=16)     # 고리 안쪽 꼭대기의 야구공
for k in range(16):
    a_ = math.tau * k / 16
    blob(shell, (sx + 0.15 + 0.69 * math.cos(a_) * 0.3, sy + 0.69 * math.sin(a_), 1.6 + 10.0 + 0.69 * math.cos(a_) * 0.95), (0.05, 0.05, 0.05), "djseamr", nu=6, nv=4)
for z_ in (0.52, 1.04):                                  # 받침돌 가로 줄눈
    shell.box((sx, sy, z_), (7.04, 9.04, 0.03), 0.0, "djseam")
bx, by, bz = sx - 1.4, sy + 0.9, 1.6                  # 금색 타자 동상: 휘두른 뒤 방망이가 어깨 뒤로 [사진 2025 정문]. 키 2.3m
J = lambda f, o, h: (bx - f, by + o, bz + h)            # f: 앞(정문 반대, 광장 쪽), o: 1루 쪽
for leg in ((J(0.0, -0.42, 0.0), J(0.05, -0.36, 0.55), J(0.0, -0.24, 1.08)), (J(0.1, 0.42, 0.0), J(0.18, 0.3, 0.5), J(0.05, 0.16, 1.08))):
    tube_path(shell, list(leg), [0.1, 0.12, 0.15], "djgold", 14)
    blob(shell, (leg[0][0] - 0.1, leg[0][1], bz + 0.06), (0.17, 0.08, 0.07), "djgold")       # 신발
blob(shell, J(0.0, 0.0, 1.12), (0.2, 0.27, 0.16), "djgold")                                # 골반
tube_path(shell, [J(0.0, 0.0, 1.1), J(0.04, 0.02, 1.45), J(0.02, 0.05, 1.78)], [0.2, 0.22, 0.24], "djgold", 16)   # 몸통 (조금 틀어짐)
blob(shell, J(0.0, 0.06, 1.8), (0.17, 0.3, 0.1), "djgold", 0.5)                            # 어깨
tube_path(shell, [J(0.02, 0.06, 1.86), J(0.02, 0.07, 1.98)], [0.07, 0.07], "djgold", 10)   # 목
blob(shell, J(0.02, 0.08, 2.1), (0.12, 0.11, 0.13), "djgold", nu=20, nv=12)                # 머리
blob(shell, J(0.0, 0.08, 2.16), (0.14, 0.13, 0.09), "djgold", nu=20, nv=12)                # 헬멧
blob(shell, J(-0.12, 0.08, 2.12), (0.08, 0.1, 0.02), "djgold")                             # 헬멧 챙
hand = J(-0.1, -0.3, 1.86)                                                                 # 두 손이 왼쪽 어깨 위에 모인다
for sh in (J(0.0, 0.3, 1.78), J(0.02, -0.22, 1.78)):
    el = ((sh[0] + hand[0]) / 2 + 0.12, (sh[1] + hand[1]) / 2, (sh[2] + hand[2]) / 2 - 0.12)
    tube_path(shell, [sh, el, hand], [0.07, 0.06, 0.05], "djgold", 12)
blob(shell, hand, (0.07, 0.07, 0.07), "djgold")
tube_path(shell, [hand, J(0.15, -0.55, 2.0), J(0.45, -0.75, 2.05)], [0.025, 0.035, 0.045], "djgold", 12)   # 방망이: 등 뒤로 넘어간다
for word, dy in (("21", -9.0), ("35", -5.8), ("52", 5.8), ("23", 9.0)):
    for k in range(10):                               # 두께 있는 숫자: 앞은 주황, 옆은 흰색 [사진]
        shell.text(word, (sx - 1.7 + 0.055 * k, sy + dy, 1.7), math.pi, 3.0, "djorange" if k == 0 else "djplate")
    gx_, gy_ = sx - 1.4, sy + dy                       # 숫자 둘레의 검은 자갈과 경계석
    shell.box((gx_, gy_, 0.04), (2.2, 3.6, 0.08), 0.0, "djgravel")
    shell.box((gx_, gy_, 0.02), (2.5, 3.9, 0.04), 0.0, "djcurb")
for i in range(-24, 25):                              # 광장의 직사각형 보도블록 줄눈
    x = sx - 30.0 + 1.2 * (i + 24)
    face(city, [(x - 0.015, sy - 40, 0.062), (x + 0.015, sy - 40, 0.062), (x + 0.015, sy + 40, 0.062), (x - 0.015, sy + 40, 0.062)], "djpaveline", UP)
for j in range(-66, 67):
    y = sy + 0.6 * j
    face(city, [(sx - 30, y - 0.012, 0.062), (sx + 28, y - 0.012, 0.062), (sx + 28, y + 0.012, 0.062), (sx - 30, y + 0.012, 0.062)], "djpaveline", UP)


# --- 주변 [사진·지도 어림]: 외야 너머 동쪽의 식장산 능선과 송신탑, 좌익 뒤 고층 아파트, 우익 뒤 중층 건물, 홈·1루 뒤 옛 이글스파크 ---
for i in range(36):                                   # 바닥
    a0, a1 = math.tau * i / 36, math.tau * (i + 1) / 36
    p = lambda a, r, z: (40 + r * math.cos(a), r * math.sin(a), z)
    for r0, r1, c, z in ((88, 170, "djpave", 0.05), (170, 3200, "djcity", 0.03)):
        face(city, [p(a0, r0, z), p(a0, r1, z), p(a1, r1, z), p(a1, r0, z)], c, UP)
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "djpave", "up")


def ridge(x, y):
    """식장산(가운데 봉우리)과 양옆으로 이어지는 능선의 높이 (m)"""
    h = 330 * math.exp(-((x - 2300) / 650) ** 2 - ((y - 60) / 800) ** 2)
    h += 260 * math.exp(-((x - 2700) / 700) ** 2 - ((y + 1300) / 900) ** 2)
    h += 300 * math.exp(-((x - 2900) / 800) ** 2 - ((y - 1500) / 1000) ** 2)
    h += 120 * math.exp(-((x - 1700) / 500) ** 2 - ((y + 600) / 600) ** 2)
    h += 90 * math.exp(-((x - 2050) / 260) ** 2 - ((y + 420) / 260) ** 2)   # [사진] 송신탑 봉우리 옆의 작은 봉우리들과 겹친 능선
    h += 80 * math.exp(-((x - 2150) / 300) ** 2 - ((y - 650) / 280) ** 2)
    h += 210 * math.exp(-((x - 3300) / 500) ** 2 - ((y - 500) / 1400) ** 2)
    h *= 1 + 0.07 * math.sin(x / 260 + y / 170) * math.sin(y / 210 - x / 330) + 0.035 * math.sin(x / 90 + y / 70) * math.sin(y / 110)   # 완만한 골짜기와 등성이, 작은 굴곡
    return h


def far(x, y):
    """멀리 겹친 산줄기 (계룡산·보문산 쪽으로 어림)"""
    return max(0.0, 180 + 140 * math.sin(y / 900 + 1.3) + 60 * math.sin(y / 310) - 0.0 * x)


XS = [1100 + 45 * i for i in range(65)]
YS = [-3000 + 45 * j for j in range(134)]
for x0, x1 in zip(XS, XS[1:]):
    for y0, y1 in zip(YS, YS[1:]):
        q = [(x0, y0, ridge(x0, y0)), (x1, y0, ridge(x1, y0)), (x1, y1, ridge(x1, y1)), (x0, y1, ridge(x0, y1))]
        if max(v[2] for v in q) > 4:
            face(city, q, "djhill", UP)
for y0 in range(-6000, 6000, 400):                    # 먼 산줄기: 옅은 청록
    y1 = y0 + 400
    for x0 in (5200.0,):
        face(city, [(x0, y0, 0), (x0, y1, 0), (x0 + 300, y1, far(x0, y1)), (x0 + 300, y0, far(x0, y0))], "djhillc", (-1, 0, 0.3))
for a in range(0, 360, 6):                            # 옆과 뒤의 먼 산
    b0, b1 = math.radians(a), math.radians(a + 6)
    if -60 < a < 60 or a > 300:
        continue
    h0, h1 = 120 + 70 * math.sin(a / 23), 120 + 70 * math.sin((a + 6) / 23)
    face(city, [(5000 * math.cos(b0), 5000 * math.sin(b0), 0), (5000 * math.cos(b1), 5000 * math.sin(b1), 0), (5000 * math.cos(b1), 5000 * math.sin(b1), h1), (5000 * math.cos(b0), 5000 * math.sin(b0), h0)], "djhillc", (-math.cos(b0), -math.sin(b0), 0))
tx, ty = 2300.0, 60.0                                 # [사진] 봉우리 위 송신탑
for z0, z1, w in ((ridge(tx, ty) - 2, ridge(tx, ty) + 30, 3.0), (ridge(tx, ty) + 30, ridge(tx, ty) + 60, 1.6)):
    city.beam((tx, ty, z0), (tx, ty, z1), w, "djwall")


def block(pts, h, color, storey=3.0):
    """평면 모양 그대로 세운 건물: 층마다 창 띠와 베란다"""
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    area = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])) / 2
    if area < 0:
        pts = pts[::-1]
    for p, q in zip(pts, pts[1:] + pts[:1]):
        n = math.dist(p, q)
        o = ((q[1] - p[1]) / n, -(q[0] - p[0]) / n, 0)
        face(city, [(*p, 0), (*q, 0), (*q, h), (*p, h)], color, o)
        if n > 5:
            m = max(1, int(n / 4.2))
            at = lambda e, d: (p[0] * (1 - e) + q[0] * e + o[0] * d, p[1] * (1 - e) + q[1] * e + o[1] * d)
            for k in range(1, int(h / storey)):
                z = storey * k
                for j in range(m):
                    if m > 2 and j == m // 2:
                        continue
                    e0, e1 = (j + 0.04) / m, (j + 0.96) / m
                    face(city, [(*at(e0, 1.2), z - 0.1), (*at(e1, 1.2), z - 0.1), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "djwall", o)
                    face(city, [(*at(e0, 0.0), z + 1.0), (*at(e1, 0.0), z + 1.0), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "djwall", (0, 0, 1))
                    e0, e1 = (j + 0.12) / m, (j + 0.88) / m
                    face(city, [(*at(e0, 0.06), z + 0.6), (*at(e1, 0.06), z + 0.6), (*at(e1, 0.06), z + 2.2), (*at(e0, 0.06), z + 2.2)], "djglass", o)
    for tri in tessellate_polygon([[Vector((*p, h)) for p in pts]]):
        a, b, c = ((*pts[i], h) for i in tri)
        face(city, [a, b, c, tuple((a[i] + c[i]) / 2 for i in range(3))], "djcurb", UP)


def slab_block(x, y, w, l, h, yaw, color, storey=2.9):
    c, q = math.cos(yaw), math.sin(yaw)
    block([(x + c * u * w / 2 - q * v * l / 2, y + q * u * w / 2 + c * v * l / 2) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], h, color, storey)
    if h > 30:
        city.box((x, y, h + 2.0), (w * 0.6, l * 0.25, 4.0), yaw, color)


DX, DY, DR = -55.0, -102.0, 37.0                     # 한밭체육관 돔 [항공 사진 2025]
RU, RN = (1.0, 0.0), (0.0, -1.0)                      # 홈-중견수 축과 나란한 큰 길: 3루 쪽 140~168m


def park_in(x, y):
    """1루·우익 바깥 공원 자리 [항공 사진 p60] (주차장과 코트 자리 빼고)"""
    return -115 < x < 165 and 92 < y < 196 and not (76 < x < 162 and 90 < y < 138) and not (-88 < x < -52 and 96 < y < 120)


def tier(x, y):
    """공원의 계단식 단 높이: 1루에서 멀어질수록 한 단씩 오른다"""
    k = 0
    for j in range(1, 4):
        if y > 92 + 26 * j + 5 * math.sin(x / 17 + j):
            k = j
    return 1.1 * k


def free(x, y):
    """큰 길·두 번째 길·주차장과 돔 자리에는 건물·나무를 두지 않는다"""
    return not (134 < x * RN[0] + y * RN[1] < 178) and not (196 < y < 226) and not park_in(x, y) and not (78 < x < 160 and 92 < y < 136) and math.hypot(x - DX, y - DY) > DR + 8


apt = random.Random(29)
TALL = ("djapt", "djaptd", "djaptb", "djaptc")
for cx, cy, n, h0, h1, d in ((330, -330, 9, 70, 100, 36), (470, -230, 6, 60, 85, 36), (250, -470, 6, 55, 80, 34), (600, -420, 8, 60, 90, 38),
                             (520, 60, 4, 55, 75, 36), (430, 330, 4, 35, 55, 36), (650, 420, 6, 40, 70, 38), (-470, -330, 9, 60, 85, 36), (-560, -150, 6, 55, 80, 36)):   # [사진] 좌익 뒤 고층 단지, 가운데 너머 몇 동, 우익 뒤 중층
    for k in range(n):
        x, y = cx + (k % 3) * d * 1.6 + apt.uniform(-6, 6), cy + (k // 3) * d * 1.1 + apt.uniform(-8, 8)
        slab_block(x, y, 17, 24, apt.uniform(h0, h1), math.radians(apt.choice((5, 10, 95))), apt.choice(TALL))
for _ in range(80):                                   # 먼 시가지 (산 앞)
    a, d = math.radians(apt.uniform(-85, 85)), apt.uniform(650, 1500)
    x, y = d * math.cos(a), d * math.sin(a)
    if ridge(x, y) > 5 or not free(x, y):
        continue
    slab_block(x, y, 15, apt.uniform(30, 60), apt.uniform(30, 80), a + apt.uniform(-0.4, 0.4), apt.choice(TALL))
for _ in range(340):
    a, d = math.radians(apt.uniform(-110, 110)), apt.uniform(200, 1400)
    x, y = d * math.cos(a), d * math.sin(a)
    if math.hypot(x - 40, y) < 185 or ridge(x, y) > 5 or not free(x, y):
        continue
    slab_block(x, y, apt.uniform(14, 30), apt.uniform(14, 40), apt.uniform(8, 26), a, apt.choice(("djwall", "djapt", "djaptb", "djaptc", "djbrick")), 3.6)

# 한밭체육관 [항공 사진 2025: 3루·홈 사이 바깥의 흰 돔] 과 3루 쪽 큰 길
for i in range(48):
    a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
    d = lambda a, r, z: (DX + r * math.cos(a), DY + r * math.sin(a), z)
    o_ = (math.cos(a0), math.sin(a0), 0)
    face(city, [d(a0, DR + 3.0, 0), d(a1, DR + 3.0, 0), d(a1, DR + 3.0, 4.2), d(a0, DR + 3.0, 4.2)], "djglass", o_)        # 1층: 유리와 기둥
    face(city, [d(a0, DR + 3.0, 4.2), d(a1, DR + 3.0, 4.2), d(a1, DR + 3.0, 4.6), d(a0, DR + 3.0, 4.6)], "djwall", o_)
    face(city, [d(a0, DR + 3.0, 4.6), d(a1, DR + 3.0, 4.6), d(a1, DR, 4.6), d(a0, DR, 4.6)], "djwall", UP)
    face(city, [d(a0, DR, 4.6), d(a1, DR, 4.6), d(a1, DR, 9.0), d(a0, DR, 9.0)], "djdomew", o_)
    face(city, [d(a0, DR + 0.05, 5.2), d(a1, DR + 0.05, 5.2), d(a1, DR + 0.05, 6.6), d(a0, DR + 0.05, 6.6)], "djglassd", o_)   # 2층 창 띠                         # 2층: 흰 벽에 파란 띠
    face(city, [d(a0, DR + 0.05, 7.2), d(a1, DR + 0.05, 7.2), d(a1, DR + 0.05, 8.2), d(a0, DR + 0.05, 8.2)], "djdome", o_)
    if i % 2 == 0:
        city.beam(d(a0, DR + 3.0, 0), d(a0, DR + 3.0, 4.6), 0.5, "djwall")
    for j in range(10):
        p0, p1 = math.pi / 2 * j / 10, math.pi / 2 * (j + 1) / 10
        face(city, [d(a0, DR * math.cos(p0), 9.0 + 11.0 * math.sin(p0)), d(a1, DR * math.cos(p0), 9.0 + 11.0 * math.sin(p0)), d(a1, DR * math.cos(p1), 9.0 + 11.0 * math.sin(p1)), d(a0, DR * math.cos(p1), 9.0 + 11.0 * math.sin(p1))], "djdomes", (math.cos(a0) * math.cos(p0), math.sin(a0) * math.cos(p0), math.sin(p0) + 0.3))
    if True:                                          # 돔의 방사형 골
        rib = [d(a0, DR * math.cos(math.pi / 2 * j / 10), 9.05 + 11.0 * math.sin(math.pi / 2 * j / 10)) for j in range(11)]
        for a_, b_ in zip(rib, rib[1:]):
            city.beam(a_, b_, 0.18, "djwall")
road = lambda s_, o: (s_ * RU[0] + o * RN[0], s_ * RU[1] + o * RN[1])
for s0 in range(-600, 1000, 20):
    face(city, [(*road(s0, 140), 0.07), (*road(s0 + 20, 140), 0.07), (*road(s0 + 20, 172), 0.07), (*road(s0, 172), 0.07)], "djroad", UP)
    city.box((*road(s0 + 10, 156.0), 0.3), (20.0, 2.4, 0.5), 0.0, "djcurb")              # 가운데 분리대
    face(city, [(*road(s0, 155.0), 0.56), (*road(s0 + 20, 155.0), 0.56), (*road(s0 + 20, 157.0), 0.56), (*road(s0, 157.0), 0.56)], "djlawn", UP)
    for o in (144.0, 148.0, 152.0, 160.0, 164.0, 168.0):
        face(city, [(*road(s0, o - 0.2), 0.08), (*road(s0 + 9, o - 0.2), 0.08), (*road(s0 + 9, o + 0.2), 0.08), (*road(s0, o + 0.2), 0.08)], "djline", UP)
for s0 in range(-600, 1000, 20):                      # 1루 쪽 두 번째 길 (4차로)
    face(city, [(s0, 200, 0.07), (s0 + 20, 200, 0.07), (s0 + 20, 222, 0.07), (s0, 222, 0.07)], "djroad", UP)
    for o in (205.5, 211.0, 216.5):
        face(city, [(s0, o - 0.08, 0.08), (s0 + 9, o - 0.08, 0.08), (s0 + 9, o + 0.08, 0.08), (s0, o + 0.08, 0.08)], "djline" if o != 211.0 else "djyellow", UP)
for y0, y1 in ((-136.0, -140.0), (-172.0, -176.0), (196.0, 200.0), (222.0, 226.0)):   # 인도
    face(city, [(-600, min(y0, y1), 0.12), (1000, min(y0, y1), 0.12), (1000, max(y0, y1), 0.12), (-600, max(y0, y1), 0.12)], "djsidewalk", UP)
for X in (-40.0, 170.0):                              # 교차로 횡단보도
    for yy in ((-172.0, -140.0), (200.0, 222.0)):
        for k in range(int((yy[1] - yy[0]) / 1.2)):
            y = yy[0] + 1.2 * k + 0.3
            face(city, [(X - 3, y, 0.085), (X + 3, y, 0.085), (X + 3, y + 0.6, 0.085), (X - 3, y + 0.6, 0.085)], "djline", UP)
for x in range(-500, 950, 32):                        # 가로등
    for y, sd in ((-137.5, 1), (-174.5, -1), (197.5, -1), (224.5, 1)):
        city.beam((x, y, 0), (x, y, 9.0), 0.2, "djsteel2")
        city.beam((x, y, 9.0), (x, y - 2.2 * sd, 9.3), 0.14, "djsteel2")
        city.box((x, y - 2.4 * sd, 9.15), (0.6, 0.3, 0.15), 0.0, "djlampw")
car = random.Random(77)
CARS = ("djautoa", "djautob", "djautoc", "djautod", "djautoe", "djautof")
def auto(x, y, yaw):
    c = car.choice(CARS)
    city.box((x, y, 0.75), (4.4, 1.8, 0.9), yaw, c)
    city.box((x - 0.2 * math.cos(yaw), y - 0.2 * math.sin(yaw), 1.45), (2.4, 1.6, 0.6), yaw, "djglassd")
for _ in range(90):
    x = car.uniform(-500, 950)
    lane = car.choice((-142.0, -146.0, -150.0, -162.0, -166.0, -170.0, 203.0, 208.5, 214.0, 219.5))
    auto(x, lane, 0.0 if lane in (-162.0, -166.0, -170.0, 214.0, 219.5) else math.pi)
face(city, [(80, 94, 0.075), (158, 94, 0.075), (158, 134, 0.075), (80, 134, 0.075)], "djroad", UP)   # 우익 너머 주차장
for i in range(14):
    for j in range(3):
        x, y = 84 + 5.4 * i, 100 + 13.0 * j
        face(city, [(x - 0.06, y - 2.6, 0.085), (x + 0.06, y - 2.6, 0.085), (x + 0.06, y + 2.6, 0.085), (x - 0.06, y + 2.6, 0.085)], "djline", UP)
        if car.random() < 0.7:
            auto(x + 2.7, y, math.pi / 2)
# 시가지: 구장 가까이 촘촘한 저층 건물 [항공 사진]. 작은 집·상가가 거리를 따라 빽빽하다
lot = random.Random(31)
for gx in range(-560, 640, 14):
    for gy in range(-560, 560, 14):
        if (gx // 14) % 6 == 0 or (gy // 14) % 5 == 0:          # 골목
            continue
        x, y = gx + lot.uniform(-2, 2), gy + lot.uniform(-2, 2)
        d = math.hypot(x - 40, y)
        if d < 165 or d > 600 or (x < -60 and abs(y) < 75 and x > -240) or math.hypot(x + 130.0, y - 100.0) < 42 or lot.random() < 0.18 or ridge(x, y) > 5 or not free(x, y) or math.hypot(x + 245.0, y + 15.0) < 85 or -60 < x < 175 and abs(y) < 150:
            continue
        w, l = lot.uniform(7, 12.5), lot.uniform(7, 12.5)
        h = lot.choice((3.2, 6.4, 6.4, 9.6, 9.6, 12.8, 16.0))
        col = lot.choice(("djwall", "djapt", "djaptb", "djaptc", "djbrick", "djaptd", "djhouseb", "djhousec"))
        roof = lot.random() < 0.2
        yw = 0.0 if roof else lot.uniform(-0.35, 0.35)
        cy_, sy_ = math.cos(yw), math.sin(yw)
        if lot.random() < 0.3:                            # 큰 상가·빌라
            w, l, h = w * 1.6, l * 1.3, h + lot.choice((3.2, 6.4, 12.8))
        block([(x + cy_ * u * w / 2 - sy_ * v * l / 2, y + sy_ * u * w / 2 + cy_ * v * l / 2) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], h, col, 3.2)
        if roof:                                          # 파랑·빨강 박공 지붕
            rc = lot.choice(("djroofblue", "djroofred", "djroofgr"))
            face(city, [(x - w / 2, y - l / 2, h), (x + w / 2, y - l / 2, h), (x + w / 2, y, h + 2.2), (x - w / 2, y, h + 2.2)], rc, (0, -0.7, 0.7))
            face(city, [(x - w / 2, y, h + 2.2), (x + w / 2, y, h + 2.2), (x + w / 2, y + l / 2, h), (x - w / 2, y + l / 2, h)], rc, (0, 0.7, 0.7))
        r = lot.random()
        if not roof:                                          # 실외기 몇 대
            for _q in range(lot.randint(1, 3)):
                city.box((x + lot.uniform(-w / 3, w / 3), y + lot.uniform(-l / 3, l / 3), h + 0.45), (1.2, 0.8, 0.9), 0.0, "djsteel2")
        if r < 0.4:                                           # 옥상 물탱크·설비
            city.box((x + lot.uniform(-2, 2), y + lot.uniform(-2, 2), h + 0.7), (2.0, 2.0, 1.4), 0.0, lot.choice(("djroofb", "djsteel2")))
        elif r < 0.6:                                         # 초록 방수 옥상
            face(city, [(x - w / 2 + 0.3, y - l / 2 + 0.3, h + 0.03), (x + w / 2 - 0.3, y - l / 2 + 0.3, h + 0.03), (x + w / 2 - 0.3, y + l / 2 - 0.3, h + 0.03), (x - w / 2 + 0.3, y + l / 2 - 0.3, h + 0.03)], "djroofg", UP)
for _ in range(0):
    a, d = math.radians(apt.uniform(-180, 180)), apt.uniform(190, 560)
    x, y = 40 + d * math.cos(a), d * math.sin(a)
    if ridge(x, y) > 5 or not free(x, y) or math.hypot(x + 245.0, y + 15.0) < 85:
        continue
    slab_block(x, y, apt.uniform(10, 22), apt.uniform(10, 26), apt.uniform(7, 20), apt.choice((0.0, math.pi / 2)) + apt.uniform(-0.15, 0.15), apt.choice(("djwall", "djapt", "djaptb", "djaptc", "djbrick", "djaptd")), 3.4)
# 홈과 1루 뒤: 옛 이글스파크 (2026 사회인 야구장) [지도: 홈 북서쪽 250m]
EX, EY = -245.0, -15.0
for i in range(40):
    a0, a1 = math.pi * (0.75 + 1.5 * i / 40), math.pi * (0.75 + 1.5 * (i + 1) / 40)
    e = lambda a, r, z: (EX + r * math.cos(a), EY + r * math.sin(a), z)
    face(city, [e(a0, 70, 0), e(a1, 70, 0), e(a1, 70, 16), e(a0, 70, 16)], "djstad", (math.cos(a0), math.sin(a0), 0))
    face(city, [e(a0, 70, 16), e(a1, 70, 16), e(a1, 48, 4), e(a0, 48, 4)], "djnavy", (-math.cos(a0), -math.sin(a0), 2))
    for z0 in (4.0, 9.5):                                 # 바깥벽의 창 띠와 기둥
        face(city, [e(a0, 70.05, z0), e(a1, 70.05, z0), e(a1, 70.05, z0 + 2.2), e(a0, 70.05, z0 + 2.2)], "djglassd", (math.cos(a0), math.sin(a0), 0))
    city.beam(e(a0, 70.3, 0), e(a0, 70.3, 16), 0.5, "djwall")
    face(city, [e(a0, 70.06, 14.2), e(a1, 70.06, 14.2), e(a1, 70.06, 15.2), e(a0, 70.06, 15.2)], "djroofblue", (math.cos(a0), math.sin(a0), 0))
    if abs(math.cos((a0 + a1) / 2) + 1) < 0.25:           # 본관 뒤 노란 건물 [사진]
        face(city, [e(a0, 70.4, 16), e(a1, 70.4, 16), e(a1, 70.4, 22), e(a0, 70.4, 22)], "djyellowb", (math.cos(a0), math.sin(a0), 0))
face(city, [(EX - 50, EY - 50, 0.07), (EX + 55, EY - 50, 0.07), (EX + 55, EY + 50, 0.07), (EX - 50, EY + 50, 0.07)], "djturf", UP)   # 옛 구장 그라운드
city.beam((EX - 72, EY + 40, 0), (EX - 72, EY + 40, 30), 0.8, "djwall")        # 옛 구장 조명탑
city.box((EX - 72, EY + 40, 31.5), (1.2, 8.0, 3.0), 0.0, "djroofw")
face(city, [(-168, -98, 0.075), (-128, -98, 0.075), (-128, -40, 0.075), (-168, -98 + 58, 0.075)], "djroad", UP)   # 홈 뒤 주차장 [항공 사진]
for i in range(7):
    for j in range(4):
        x, y = -164 + 5.4 * i, -92 + 15.0 * j
        face(city, [(x - 0.08, y - 2.6, 0.085), (x + 0.08, y - 2.6, 0.085), (x + 0.08, y + 2.6, 0.085), (x - 0.08, y + 2.6, 0.085)], "djline", UP)
        if car.random() < 0.75:
            auto(x + 2.7, y, math.pi / 2)
for GX, GY, GW, GL, GH in ((-85.0, 252.0, 88.0, 30.0, 18.0), (-142.0, 262.0, 28.0, 22.0, 12.0)):   # 공원 너머 흰·분홍 학교 건물 [항공 사진]
    slab_block(GX, GY, GW, GL, GH, 0.12, "djschool", 3.6)
    c_, q_ = math.cos(0.12), math.sin(0.12)
    face(city, [(GX + c_ * u * (GW / 2 - 0.4) - q_ * v * (GL / 2 - 0.4), GY + q_ * u * (GW / 2 - 0.4) + c_ * v * (GL / 2 - 0.4), GH + 0.08) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))], "djroofl", UP)
slab_block(-345.0, -110.0, 24.0, 230.0, 9.0, 0.0, "djmemb", 3.2)   # 옛 구장·돔 너머 긴 흰 건물 [사진]
slab_block(-100.0, -205.0, 42.0, 22.0, 22.0, 0.05, "djoffice", 3.6)  # 돔 오른쪽 흰 업무 건물 [사진]
for cx_, cy_ in ((-70.0, 108.0),):                       # 1루 바깥 코트 [항공 사진: 초록 코트]
    face(city, [(cx_ - 14, cy_ - 8, 0.08), (cx_ + 14, cy_ - 8, 0.08), (cx_ + 14, cy_ + 8, 0.08), (cx_ - 14, cy_ + 8, 0.08)], "djcourt", UP)
    face(city, [(cx_ - 12, cy_ - 6, 0.09), (cx_ + 12, cy_ - 6, 0.09), (cx_ + 12, cy_ + 6, 0.09), (cx_ - 12, cy_ + 6, 0.09)], "djcourtb", UP)
    face(city, [(cx_ - 0.08, cy_ - 6, 0.1), (cx_ + 0.08, cy_ - 6, 0.1), (cx_ + 0.08, cy_ + 6, 0.1), (cx_ - 0.08, cy_ + 6, 0.1)], "djline", UP)
for ring_r in range(116, 138, 5):                     # 구장 둘레 광장 보도블록 줄눈
    for k_ in range(180):
        a0, a1 = math.tau * k_ / 180, math.tau * (k_ + 1) / 180
        p0 = (40 + ring_r * math.cos(a0), ring_r * math.sin(a0))
        p1 = (40 + ring_r * math.cos(a1), ring_r * math.sin(a1))
        if free(*p0) and free(*p1) and not (p0[0] < -60 and abs(p0[1]) < 75):
            nx_, ny_ = math.cos(a0) * 0.06, math.sin(a0) * 0.06
            face(city, [(p0[0] - nx_, p0[1] - ny_, 0.065), (p1[0] - nx_, p1[1] - ny_, 0.065), (p1[0] + nx_, p1[1] + ny_, 0.065), (p0[0] + nx_, p0[1] + ny_, 0.065)], "djpaveline", UP)
lawn = random.Random(5)                                # 구장 둘레 빈터: 잔디밭과 보행로 [항공 사진]
for _ in range(110):
    b, q = lawn.uniform(-math.pi, math.pi), lawn.uniform(118, 185)
    x, y = 40 + q * math.cos(b), q * math.sin(b)
    if not free(x, y) or (x < -60 and abs(y) < 45):
        continue
    w, l = lawn.uniform(12, 26), lawn.uniform(8, 18)
    face(city, [(x - w / 2, y - l / 2, 0.08), (x + w / 2, y - l / 2, 0.08), (x + w / 2, y + l / 2, 0.08), (x - w / 2, y + l / 2, 0.08)], lawn.choice(("djlawn", "djlawnb", "djlawnc")), UP)
    for sx in (-1, 1):                                   # 경계석
        city.box((x + sx * (w / 2 + 0.15), y, 0.18), (0.3, l + 0.6, 0.2), 0.0, "djcurb")
        city.box((x, y + sx * (l / 2 + 0.15), 0.18), (w + 0.6, 0.3, 0.2), 0.0, "djcurb")
    for _k in range(lawn.randint(3, 7)):                 # 관목·작은 나무
        trees.append((x + lawn.uniform(-w / 2 + 1.5, w / 2 - 1.5), y + lawn.uniform(-l / 2 + 1.5, l / 2 - 1.5), 0.0, lawn.uniform(0.45, 0.95), lawn.choice((0, 2, 2))))
    face(city, [(x - w / 2 - 1.5, y - l / 2 - 1.5, 0.075), (x + w / 2 + 1.5, y - l / 2 - 1.5, 0.075), (x + w / 2 + 1.5, y + l / 2 + 1.5, 0.075), (x - w / 2 - 1.5, y + l / 2 + 1.5, 0.075)], "djsidewalk", UP)
# 둘레 나무 [사진: 구장 바깥 공원]
for i in range(300):
    b, q = rnd.uniform(-math.pi, math.pi), rnd.uniform(140, 190)
    x, y = 40 + q * math.cos(b), q * math.sin(b)
    if rnd.random() < 0.6:
        trees.append((x, y, 0.0, rnd.uniform(0.9, 1.5), rnd.choice((0, 0, 2))))
for _ in range(500):
    x, y = rnd.uniform(-400, 1000), rnd.uniform(-900, 900)
    if math.hypot(x - 40, y) > 195 and math.hypot(x - EX, y - EY) > 80 and rnd.random() < 0.5:
        trees.append((x, y, 0.0, rnd.uniform(0.8, 1.4), rnd.choice((0, 0, 0, 2))))
trees[:] = [v for v in trees if free(v[0], v[1])]
PK = random.Random(41)
for gx in range(-115, 165, 4):
    for gy in range(92, 196, 4):
        cx_, cy_ = gx + 2, gy + 2
        if not park_in(cx_, cy_):
            continue
        z = tier(cx_, cy_)
        n = math.sin(cx_ / 9.0) * math.cos(cy_ / 7.0) + PK.uniform(-0.6, 0.6)
        col = "djsoil" if n > 0.25 else ("djsoilb" if n > -0.35 else "djlawnc")
        face(city, [(gx, gy, z + 0.08), (gx + 4, gy, z + 0.08), (gx + 4, gy + 4, z + 0.08), (gx, gy + 4, z + 0.08)], col, UP)
for j in range(1, 4):                                   # 굽은 옹벽
    for x in range(-115, 165, 2):
        yb = 92 + 26 * j + 5 * math.sin((x + 1) / 17 + j)
        if park_in(x + 1, yb):
            city.box((x + 1, yb, (1.1 * j + 0.45) / 2), (2.15, 0.6, 1.1 * j + 0.45), math.atan(5 / 17 * math.cos((x + 1) / 17 + j)), "djcurb")
for path in (lambda x: 100 + 0.33 * (x + 115) + 8 * math.sin(x / 20), lambda x: 186 - 0.28 * (x + 115) + 6 * math.sin(x / 15)):   # 굽은 산책로
    for x in range(-115, 162, 3):
        ya, yb = path(x), path(x + 3)
        if park_in(x, ya) and park_in(x + 3, yb):
            z = max(tier(x, ya), tier(x + 3, yb)) + 0.5
            face(city, [(x, ya - 1.6, z), (x + 3, yb - 1.6, z), (x + 3, yb + 1.6, z), (x, ya + 1.6, z)], "djsidewalk", UP)
for _ in range(400):                                    # 어린 나무
    x, y = PK.uniform(-115, 165), PK.uniform(92, 196)
    if park_in(x, y) and PK.random() < 0.3:
        trees.append((x, y, tier(x, y) + 0.08, PK.uniform(0.35, 0.6), PK.choice((0, 2))))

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
city.smooth = ("djmem", "djmemb", "djhill", "djhillb")
shell.plain = ("djfloata", "djfloatb", "djfloatc", "djfloatd", "djfloate", "djmanea", "djmaneb", "djmanec", "djmaned", "djmanee", "djgold", "djnavy2", "djsilver")
shell.smooth = (*ROUND.values(), "djplate", "djfloata", "djfloatb", "djfloatc", "djfloatd", "djfloate", "djmanea", "djmaneb", "djmanec", "djmaned", "djmanee", "djgold", "djnavy2", "djsilver")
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
    with open(os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuDaejeonSeats.inl"), "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/daejeon.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 DaejeonFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 빨강, 1 분홍, 2 짙은 빨강, 3 검정, 4 위층 빨강)\n")
        out.write("constexpr int16 DaejeonRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\nconstexpr int16 DaejeonTrees[][5] = { // x, y, 바닥 높이 (0.1m), 크기 (%), 0 활엽수, 1 메타세쿼이아, 2 소나무, 3 떨기나무, 4 철쭉\n")
        for x, y, z, k, *kind in trees:
            out.write(f"\t{{{round(x)}, {round(y)}, {round(z * 10)}, {round(k * 100)}, {int(is_pine(x, y, z, k, *kind))}}},\n")
        out.write("};\n")
        out.write(f"constexpr double DaejeonBoard[] = {{{SB[0] * 100:.0f}, {SB[1] * 100:.0f}, {SB[2] * 100:.0f}, {SB[3]:.2f}}}; // 전광판 가운데 (cm), 보는 방향 (도)\n")
        out.write("constexpr double DaejeonLights[][2] = {" + ", ".join(f"{{{x * 100:.0f}, {y * 100:.0f}}}" for x, y in LIGHTS) + "}; // 조명탑 (cm)\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs))

if PREVIEW:
    import mathutils
    kit.COL.update(grass="4C6D30", soil="6A4030", s0="27324C", s1="2E3A55", s2="1E2536", s3="1A1F2B", s4="2B3752", tree="3C6330")
    g, chairs = Mesh("ground"), Mesh("chairs")
    g.quad((-40, -90, 0), (135, -90, 0), (135, 90, 0), (-40, 90, 0), "grass")
    for c, r, z in (((18.44, 0), 29, 0.004), ((0, 0), 4, 0.02), ((18.44, 0), 2.74, 0.03)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if r < 5 or p[0] > abs(p[1]) - 3:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.9, 0, 0.01), (19.4, -17.5, 0.01), (36.9, 0, 0.01), (19.4, 17.5, 0.01), "grass")
    for s in (1, -1):
        g.beam((3, 3 * s, 0.0), (67, 67 * s, 0.0), 0.12, "djline")
        g.beam((67.2, 67.2 * s, 0), (67.2, 67.2 * s, 28), 0.5, "djyellow")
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
        if m.name.startswith(("net_", "djclear_")):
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
    for name, eye, to, lens in (("photo", P, (100, 0, 2), 14), ("eagle", (80, 22, 36), (117, 45, 37), 30), ("eaglez", (100, 30, 38), (117, 45, 38.5), 40), ("mark", (-30, 0, 14), (-6, 0, 0), 40), ("gate", (-125, 0, 12), (-90, 0, 4), 40), ("front", (-138, -6, 3), (-70, 0, 15), 20), ("airx", (275, 35, 175), (-10, -15, 0), 24), ("pool", (31, -88, 25), (95, -68, 20), 14), ("poolout", (15, -25, 6), (41, -93, 23), 30), ("pooltop", (28, -78, 33), (42, -96, 21), 22), ("pooleye", (35.3, -86.9, 23.7), (92, -76, 13), 16), ("pa", (36.7, -87.9, 24.6), (92, -92, 10), 15), ("pb", (35.0, -86.0, 25.5), (92, -96, 6), 15), ("pc", (36.0, -88.5, 25.0), (92, -88, 4), 14), ("cf", (60, 0, 20), (128, 0, 18), 30), ("ofdoor", (45, 5, 12), (55, -70, 8), 30), ("low", (-34, 0, 16), (90, 0, 0), 16), ("under", (-44, 0, 22), (100, 0, 20), 11), ("top", (50, 0.1, 330), (51, 0, 0), 32), ("upper", (-62, 2, 28), (60, 0, 8), 16), ("rf", (118, 60, 14), (0, -20, 10), 18), ("lf", (30, 10, 5), (70, -75, 5), 22), ("rfield", (30, -10, 5), (110, 60, 6), 22),
                                ("board", (20, 0, 6), (110, -20, 18), 28), ("cheer", (5, -8, 8), (25, 60, 3), 20), ("cheer3", (5, 8, 8), (40, -60, 3), 20), ("mark", (-30, 0, 14), (-8, 0, 0), 30), ("air", (-170, 90, 170), (60, 0, 0), 26), ("out", (240, -120, 90), (20, 0, 10), 24)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)

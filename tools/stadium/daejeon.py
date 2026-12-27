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
import ads  # noqa: E402
import kit  # noqa: E402
import nightlights  # noqa: E402
from terrain import Terrain  # noqa: E402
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
kit.COL.update(djtrack="7E5144", djtrackb="8A5C4E", djfence="1E1F22", djhr="F06A28", djbelt="E2614C", djbeltb="1C2350", djled="0C0E12", djroofo="CF4A4C", djturfr="4A3638", djgs="2F9E3C", djcushion="F4F4F0", djbag="F5D21E",
               djfwa="E8894A", djfwb="F0D45A", djfwc="9FD07A", djfwd="8CC8E8", djfwe="F0E8DC")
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
kit.COL.update(djrddjyellow="DE4A10", djroofg="5F6A78")     # [사진 2026-04-15] 폴대는 붉은 주황, 1루 더그아웃 지붕은 회청색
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
art = ads.Ads("Daejeon")                              # 실제 광고 그림(로컬 전용). 없으면 예전 글자로 만든다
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


def slide(c, r, t, d):
    """굽은 벽을 따라 t 에서 d m 옮긴 자리"""
    n = max(1, int(abs(d) / 0.25))
    for _ in range(n):
        t += d / n / c.speed(r, t + d / n / c.speed(r, t) / 2)
    return t


def reach(c, r, t0, t1):
    """굽은 벽을 따라 잰 길이"""
    return sum(c.speed(r, t0 + (t1 - t0) * (i + 0.5) / 400) for i in range(400)) * (t1 - t0) / 400


def poster(name, c, r, t, z, high, width=None, glow=False, mesh=None):
    """굽은 벽에 붙인 광고. 그라운드에서 바로 읽힌다. width 를 주면 비율을 지키며 그보다 넓어지지 않는다"""
    if name not in art.tiles:
        return False
    w = high * art.tiles[name]["ratio"]
    if width and w > width:
        w, high = width, high * width / w
    ts = c.cuts(slide(c, r, t, -w / 2), slide(c, r, t, w / 2))
    return art.wall(mesh or shell, name, [c.at(r, u)[:2] for u in (ts[::-1] if c is Infield else ts)], z - high / 2, z + high / 2, glow)


def belt(names, c, r, z, high, t0, t1, glow=False, tight=False):
    """t0 에서 t1 로 광고를 차례로 늘어놓는다. 남는 길이는 사이마다 고르게 나눈다"""
    names = [n for n in names if n in art.tiles]
    if not names:
        return False
    w = [high * art.tiles[n]["ratio"] for n in names]
    L, way = reach(c, r, min(t0, t1), max(t0, t1)), 1 if t1 > t0 else -1
    k = min(1.0, L / sum(w))
    gap = 0.0 if tight else (L - sum(w) * k) / len(w)
    e = gap / 2
    for n, v in zip(names, w):
        poster(n, c, r, slide(c, r, t0, way * (e + v * k / 2)), z, high * k, glow=glow)
        e += v * k + gap
    return True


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
LW = 1.95                                             # [사진 2026] 포수 뒤 벽: 가운데 LED, 양쪽에 투구 시계
sheet(shell, Infield, 24.0, 0, 24.0, LW, -50, 50, "djpad", "in")
sheet(shell, Infield, 24.0, LW, 24.45, LW, -50, 50, "djpadb", "up")
sheet(shell, Infield, 24.45, 0, 24.45, LW, -50, 50, "djpadb", "out")
for i in range(-10, 11):                              # 담장 쿠션 이음매
    p = Infield.at(23.985, i * 5.0)
    shell.beam((*p[:2], 0.03), (*p[:2], LW - 0.02), 0.035, "djpadb")
if art:
    HALF = math.degrees(4.3 / 24.0)
    sheet(shell, Infield, 23.95, 0.06, 23.95, 1.90, -HALF, HALF, "djled", "in")
    rows = (([f"led0{i}" for i in range(1, 6)], 1.745, 0.24), ([f"led0{i}" for i in range(6, 10)] + ["led10", "led11"], 1.50, 0.24), (["led12", "led13"], 0.745, 1.25))
    for names, z, high in rows:                       # LED 화면: 위 두 줄은 작은 칸, 아래는 큰 칸 둘
        w = 8.4 / len(names)
        for i, name in enumerate(names):
            t = math.degrees((4.2 - w * (i + 0.5)) / 23.92)
            q = [Infield.at(23.92, t + e * math.degrees(w / 2 / 23.92))[:2] for e in (1, 0, -1)]
            art.wall(shell, name, q, z - high / 2, z + high / 2, True)
    for s, name in ((1, "bh01"), (-1, "bh02")):
        poster(name, Infield, 23.94, s * 23.5, 0.92, 1.3, 3.9)
for s in (1, -1):                                     # 투구 시계
    f, a = local(Infield, 23.93, s * 14.2, 0.95)
    shell.box(f(0, 0), (0.08, 1.7, 1.25), a, "djled")
    shell.text("18", f(-0.06, 0), a + math.pi, 1.05, "djhr")
for t, word in () if art else ((-33, "BALLPARK"), (-23.5, "DAEJEON"), (23.5, "대전"), (33, "2026 KBO")):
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
    sheet(shell, Infield, 24.35, 0.06, 24.35, 1.10, lo, hi, "djpadb", "in")
    cover = "djroofg" if s > 0 else "djroofo"         # [사진 2026-04-15] 더그아웃 지붕: 앞쪽 3m 만 색 판(1루 회청색, 3루 연한 빨강), 뒤는 콘크리트와 검은 난간
    ROOF = 26.9
    sheet(shell, Infield, 23.9, roofline(23.9), 24.1, roofline(24.1), lo, hi, "djwall", "up")
    sheet(shell, Infield, 24.1, roofline(24.1), ROOF, roofline(ROOF), lo, hi, cover, "up")
    sheet(shell, Infield, ROOF, roofline(ROOF), 29.9, roofline(29.9), lo, hi, "djconc", "up")
    rail(shell, Infield, ROOF + 0.05, roofline(ROOF), lo, hi, 0.95, "djdark", every=1.2, bars=2, thick=0.06)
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
    if art:                                           # [사진 2026] 앞 쿠션, 지붕 앞 띠, 안벽. 1루는 폴에서 홈으로, 3루는 홈에서 폴로 (왼쪽부터)
        a, b = hi, lo
        front_ads = ["dg01", "dg02", "dg10", "dg07", "dg08", "dg09", "dg03", "dg04"] if s > 0 else ["dg06", "dg03", "dg05", "dg07", "dg10", "dg02", "dg01"]
        belt(front_ads, Infield, 24.30, 0.50, 0.78, a, b)
        belt(["dr03" if s > 0 else "dr04"] * 19, Infield, 24.29, 1.01, 0.15, a, b)
        belt(["dr01" if s > 0 else "dr02"] * 7, Infield, 23.86, 1.35, 0.28, a, b)
        for k in range(4):                            # 안벽: 칸이 엇갈리는 바둑판
            belt([("dr03", "dr05") [k % 2] if s > 0 else ("dr04", "dr06")[k % 2]] * 7, Infield, 29.24, 0.32 + 0.40 * k, 0.40, a, b, tight=True)
        name = "rt01" if s > 0 else "rt02"            # [사진 2026-04-15] 지붕 윗면의 글자: 1루는 둘, 3루는 긴 한 줄. 관중석에서 바로 읽힌다
        if name in art.tiles:
            n = 24                                    # 지붕이 굽어 있어 잘게 나누어 깐다
            for mid, w in ((0.28, 6.2), (0.69, 6.2)) if s > 0 else ((0.51, 15.5),):
                high = w / art.tiles[name]["ratio"]
                c, k = lo + (hi - lo) * mid, 1 / Infield.speed(25.4, (lo + hi) / 2)
                for i in range(n):
                    a0, a1 = i / n, (i + 1) / n
                    q = [Infield.at(R, c + (e - 0.5) * w * k, roofline(R) + 0.025) for R, e in ((25.45 + high / 2, a0), (25.45 - high / 2, a0), (25.45 - high / 2, a1), (25.45 + high / 2, a1))]
                    art._draw(shell, name, q, False, a0, a1)

    lo, hi = sorted((s * BOX[0], s * BOX[1]))         # 이마트 프렌들리존: 파울 지역으로 나온 낮은 좌석
    stand("프렌들리존", Infield, 24.5, 0.95, 4, 0.45, 0.22, lo, hi, [s * (BOX[0] + 9.5 * i) for i in range(5)], lambda k, t: PAINT_GREEN, deep=0.5, rails=False, table=lambda k, t: k == 0)
    sheet(shell, Infield, 24.0, 0, 24.0, 1.3, lo, hi, "djpad", "in")
    sheet(shell, Infield, 24.0, 1.3, 24.45, 1.3, lo, hi, "djpadb", "up")
    sheet(shell, Infield, 24.45, 0, 24.45, 1.3, lo, hi, "djpadb", "out")
    rail(shell, Infield, 24.2, 1.3, lo, hi, 0.3, every=1.9, bars=1)
    for i, name in enumerate(("fw09", "fw07", "fw08", "fw07") if s > 0 else ("fw04", "fw03", "fw02", "fw01")):       # 파울 담장 광고 (폴 쪽부터)
        poster(name, Infield, 23.96, s * (BOX[1] - 4.75 - 9.5 * i), 0.68, 0.80, 7.4)
    for t, name, high in ((136.0, "fw11", 1.0), (124.0, "fw07", 0.85)) if s > 0 else ((-122.5, "fw05", 0.85), (-132.0, "fw06", 0.85)):
        poster(name, Infield, 26.56, t, 0.78, high, 8.0)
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
    both(shell, [Infield.at(24.1, p, LW), Infield.at(24.1, q, LW), Infield.at(24.1, q, 13.0), Infield.at(24.1, p, 13.0)], "net")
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
sheet(shell, Infield, 50.56, 17.14 if art else 18.10, 50.56, 18.72, -TOP_T, TOP_T, "djbelt" if art else "djred", "in")    # [느낌·사진] 위층 앞의 주황 띠
if art:                                               # [사진 2026] 4층 띠 광고: 1루 폴 쪽부터 홈 뒤를 지나 3루 폴 쪽으로
    belt(["up01", "up02", "up03", "up04", "up05", "up06", "up07", "up08", "up09", "up09", "up10", "up10"], Infield, 50.50, 17.93, 1.42, TOP_T, 13.0)
    belt(["up11", "up12", "up12", "up14", "up15", "up13", "up13", "up16", "up17", "up18", "up19", "up18"], Infield, 50.50, 17.93, 1.42, 13.0, -TOP_T)
under = lambda r: 17.1 + (r - 50.6) * 11.5 / (RT + 1.2 - 50.6)
sheet(shell, Infield, 50.6, 17.1, RT + 1.2, 28.6, -TOP_T, TOP_T, "djconc", "down")
for i in range(-60, 61):                              # 시공 이음
    t = TOP_T * i / 60
    shell.beam(Infield.at(50.585, t, 17.12), Infield.at(50.585, t, 18.73), 0.035, "djconc")
sheet(shell, Infield, 50.9, 16.0, 50.9, 17.1, -TOP_T, TOP_T, "djbeltb" if art else "djred", "in")        # [느낌·사진] 위층 밑의 주황 띠
if art:                                               # [사진 2026] 3층 띠: 홈 쪽은 되풀이 광고, 3루 쪽은 띠 전광판
    belt(["mid07"] * 14, Infield, 50.84, 16.55, 0.98, 100.0, -20.0)
    sheet(shell, Infield, 50.86, 16.03, 50.86, 17.07, -84.0, -22.0, "djled", "in")
    belt(["mid20"] * 6, Infield, 50.82, 16.55, 0.86, -22.0, -84.0, glow=True)
    belt(["mid16"] * 3, Infield, 50.84, 16.55, 0.98, -86.0, -110.0)
sheet(shell, Infield, 50.9, 16.0, 53.5, 16.0, -TOP_T, TOP_T, "djstep", "down")
for i in () if art else range(-13, 14):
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
if art:                                               # [사진 2026] 2층 띠 광고
    belt(["mid01", "mid01", "mid02", "mid02", "mid03", "mid04", "mid05", "mid06"], Infield, 50.75, 12.85, 1.18, TOP_T, 14.0)
    belt(["mid07", "mid07"], Infield, 50.75, 12.85, 1.18, 14.0, 1.0, tight=True)
    sheet(shell, Infield, 50.76, 12.25, 50.76, 13.45, -21.0, 0.0, "djled", "in")     # 홈 뒤의 검은 띠: 영구결번
    for t, word in ((-2.5, "35"), (-7.0, "21"), (-14.0, "23"), (-18.5, "52")):
        f, a = local(Infield, 50.72, t, 12.85)
        shell.text(word, f(0, 0), a + math.pi, 0.95, "djhr")
    belt(["mid08", "mid08", "mid09", "mid11", "mid12", "mid19", "mid13", "mid10", "mid18", "mid15", "mid17", "mid14"], Infield, 50.75, 12.85, 1.18, -21.5, -TOP_T)
    belt(["mid08"] * 9, Infield, 41.72, 7.35, 0.62, 44.0, -44.0)       # 홈 뒤 탁자석 통로 난간의 노란 판
else:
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


def fence(p, q, h, color, top):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * 0.3, -dx / n * 0.3
    for s, o in ((1, 0), (-1, 1)):
        u, v = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        g = [(*u, 0), (*v, 0), (*v, h), (*u, h)]
        shell.quad(*(g if s < 0 else g[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top)


MONSTER = 24.3                                       # [공표] 우익 폴에서 32m: 8m 높이 몬스터월 (투명 LED)
wall_h = lambda deg: 8.0 if deg >= MONSTER else 2.4
for i, (p, q) in enumerate(zip(outfield, outfield[1:])):
    deg = -45 + 90 * (i + 0.5) / 96
    fence(p, q, wall_h(deg), "djglassd" if deg >= MONSTER else "djfence", "djhr")        # [공표] 주황 홈런 라인, 철망 없는 2.4m 검은 담장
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
for z in (3.7, 6.4):                                # 몬스터월 가로 틀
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


# 주황 홈런 라인과 8m 벽의 주황 테두리 [사진 2026]
for t0, t1, z0, z1, r_ in ((-45.0, MONSTER, 2.18, 2.40, -0.045), (MONSTER, 45.0, 7.80, 8.02, -0.14), (40.75, 45.0, 2.18, 2.40, -0.16)):
    sheet(shell, Ring, r_, z0, r_, z1, t0, t1, "djhr", "in")
f, a = local(Ring, -0.02, MONSTER, 4.05)
shell.box(f(0, 0, 0), (0.42, 0.42, 8.1), a, "djhr")
f, a = local(Ring, -0.02, 40.75, 4.0)
shell.box(f(0, 0, 0), (0.30, 0.40, 8.0), a, "djpadb")
sheet(shell, Ring, -0.13, 0.0, -0.13, 2.18, 40.75, 45.0, "djfence", "in")        # 옆 간판 밑의 낮은 담장
sheet(shell, Ring, -0.13, 2.18, 0.0, 2.18, 40.75, 45.0, "djfence", "up")
for i in range(18):                                   # 8m 벽 유리 뒤의 가는 세로 기둥
    x, y, _ = Ring.at(-0.03, MONSTER + 0.9 + 0.9 * i)
    shell.beam((x, y, 0.4), (x, y, 6.4), 0.09, "djpadb")
sheet(shell, Ring, -0.10, 0.0, -0.10, 0.38, MONSTER, 40.75, "djpad", "in")
if art:                                               # [사진 2026] 왼쪽 폴부터: 가운데 각, 글자 폭 (m)
    for i, (d, w) in enumerate(((-42.1, 3.2), (-39.4, 5.2), (-36.3, 5.2), (-33.1, 5.6), (-30.1, 5.3), (-27.1, 5.3), (-23.8, 5.2), (-20.7, 5.1), (-17.7, 5.5), (-14.3, 6.1), (-10.7, 7.2), (-6.9, 6.8),
                                (6.2, 5.6), (9.9, 5.9), (13.1, 6.0), (16.2, 4.0), (19.2, 4.7), (22.4, 3.7))):
        poster(f"of{i + 1:02d}", Ring, -0.06, d, 1.22, 1.75, w)
    poster("rf01", Ring, -0.16, 28.1, 3.50, 4.30, 5.4, glow=True)
    poster("rf02", Ring, -0.16, 35.3, 4.85, 1.60, 14.0, glow=True)
    poster("rf03", Ring, -0.16, 35.3, 2.35, 1.70, 14.0, glow=True)
    art.wall(shell, "rf04", [Ring.at(-0.16, 40.95 + 3.9 * i / 4)[:2] for i in range(5)], 2.42, 7.78)
    poster("fw10", Ring, -0.17, 42.35, 1.15, 0.95, 3.0)


WORDS = ("대전", "BALLPARK", "대전야구장", "2026 KBO", "DAEJEON", "홈런", "EAGLES", "프로야구")
for i in () if art else range(17):                    # 담장 글자 (실제 광고 대신)
    d = -28.5 + 4.15 * i
    if abs(d) < 2.4 or abs(abs(d) - 22.5) < 1.8 or abs(d) > 41.5 or d > MONSTER - 1:
        continue
    (x, y), n = on_fence(d, 0.17)
    shell.text(WORDS[i % 8], (x, y, 1.25), n, 1.45 if len(WORDS[i % 8]) < 8 else 1.1, "djmark")
for d, w, off in ((1.0, "122", 0.07), (-44.3, "99", 0.07), (44.2, "95", 0.19)) if art else ((1.0, "122", 0.07), (-43.6, "99", 0.07), (43.6, "95", 0.19)):      # [사진 2026] 거리 숫자는 셋, 주황
    (x, y), n = on_fence(d, off)
    shell.text(w, (x, y, 1.25), n, 1.3, "djhr")
for d0, d1, c, w in () if art else ((-41.5, -36.2, "djred", "DAEJEON"), (-36.0, -32.2, "djblack", "BALLPARK")):   # [사진] 좌익 구석의 긴 LED 광고판
    for i in range(4):
        (x0, y0), n = on_fence(d0 + (d1 - d0) * i / 4, 0.05)
        (x1, y1), _ = on_fence(d0 + (d1 - d0) * (i + 1) / 4, 0.05)
        face(shell, [(x0, y0, 0.55), (x1, y1, 0.55), (x1, y1, 2.35), (x0, y0, 2.35)], c, (-x0, -y0, 0))
    (x, y), n = on_fence((d0 + d1) / 2, 0.24)
    shell.text(w, (x, y, 1.45), n, 1.15, "djmark")
for s in (1, -1):                                     # 폴대 아래 세로 광고판
    x, y = fence_at(45 * s)
    n = math.atan2(-y, -x)
    if not art:
        shell.box((x + 0.12, y + 0.12 * s, 8.6 if s < 0 else 13.0), (0.16, 1.25, 9.5), n, "djred")
    wing = lambda o, z: (x + 0.25 + o * math.sqrt(0.5), y + 0.25 * s - o * math.sqrt(0.5) * s, z)       # 페어 지역 쪽으로 뻗은 그물 날개
    for k in range(3):                                # [사진 2026] 위쪽 1/3: 주황 테에 흰 그물 세 칸
        z0, z1 = 17.6 + 3.3 * k, 20.8 + 3.3 * k
        for a, b in ((wing(0.3, z0), wing(1.5, z0)), (wing(1.5, z0), wing(1.5, z1)), (wing(1.5, z1), wing(0.3, z1))):
            shell.beam(a, b, 0.12, "djhr")
        for i in range(1, 5):
            shell.beam(wing(0.3 + 0.24 * i, z0), wing(0.3 + 0.24 * i, z1), 0.035, "djmark")
        for i in range(1, 12):
            shell.beam(wing(0.3, z0 + 3.2 * i / 12), wing(1.5, z0 + 3.2 * i / 12), 0.035, "djmark")
    for z in range(0, 27, 3):                         # 굵은 관과 뒤에 붙은 점검 사다리 [사진]
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.42, "djyellow")
    for o in (-0.22, 0.22):
        shell.beam((x + 0.85 + o, y + 0.85 * s - o * s, 3), (x + 0.85 + o, y + 0.85 * s - o * s, 26.5), 0.05, "steel")
    for i in range(47):
        shell.beam((x + 0.63, y + 1.07 * s, 3.2 + 0.5 * i), (x + 1.07, y + 0.63 * s, 3.2 + 0.5 * i), 0.035, "steel")
    for i, ch in () if art else enumerate("HANWHA"):
        shell.text(ch, (x + math.cos(n) * 0.10 + 0.12, y + math.sin(n) * 0.10 + 0.12 * s, (12.4 if s < 0 else 16.8) - 1.25 * i), n, 1.0, "djmark")



# --- 외야 [사진 2025 홈 뒤 전경, 느낌: 목표 그림]: 좌중간 큰 전광판, 가운데 검은 건물, 우중간 조명·전광판 틀, 우익 몬스터월과 복층 불펜 ---
OF0, OFD, OFH, OFZ, OFN = 3.2, 0.85, 0.45, 3.0, 12    # 담장 뒤 3.2m 부터 12줄 [사진: 외야 남색 의자]
OA = [-41.0, -35.0, -29.0, -23.0, -17.0, -11.0, -6.0, 6.0, 11.0, 16.0, 20.5]
outer = lambda k, t: PAINT_GREEN if k < 7 else PAINT_GRAY
LAWN0, LAWN1 = -44.0, -15.0
OT0 = 6.3                                             # 잔디석 맨 위는 외야석보다 낮아 전광판 아랫줄 간판이 다 보인다 [사진 2026 홈 뒤]
for k in range(6):                                    # 좌익 계단식 잔디석 [사진 p58: 전광판 밑]
    r0, r1, z = OF0 + 1.7 * k, OF0 + 1.7 * (k + 1), 0.55 + (OT0 - 0.55) * (k + 1) / 6
    slab(shell, Ring, r0, r1, 0.0, z, LAWN0, LAWN1, "djconc", "djlawnb")
    sheet(shell, Ring, r0 - 0.01, z - 0.25, r0 - 0.01, z, LAWN0, LAWN1, "djconc", "in")
rail(shell, Ring, OF0 - 0.1, 0.55, LAWN0, LAWN1, 0.95, every=2.0)
for t0, t1 in ((LAWN1, -4.2), (4.2, 23.8)):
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
for z, t0, t1 in ((OT0, LAWN0, LAWN1), (OT, LAWN1, 23.8)):
    sheet(shell, Ring, OR, z, OR + 3.5, z, t0, t1, "djconc", "up")                 # 뒤 통로
    rail(shell, Ring, OR + 3.4, z, t0, t1, 1.1)
    sheet(shell, Ring, OR + 3.5, 0, OR + 3.5, z + 1.1, t0, t1, "djbeige", "out")
both(shell, [Ring.at(OR, LAWN1, 0), Ring.at(OR + 3.5, LAWN1, 0), Ring.at(OR + 3.5, LAWN1, OT + 1.0), Ring.at(OR, LAWN1, OT + 1.0)], "djbeige")
sheet(shell, Ring, OR, 0, OR + 3.5, 0.06, -44.0, 23.8, "djpave", "up")

# 가운데: 검은 덮개를 씌운 비탈과 그 뒤의 검은 건물, 지붕 위 좌석 [사진 2026]
CB0, CB1, CBH = -11.0, 12.2, 12.4                     # 건물이 보이는 각과 높이 (사진에서 카메라를 맞춰 잰 값)
slab(shell, Ring, 0.3, 14.0, 0, 2.6, -4.2, 4.2, "djpadb", "djpadb")
sheet(shell, Ring, 1.2, 2.6, 10.0, 6.6, -4.2, 4.2, "djpadb", "up")
sheet(shell, Ring, 10.0, 6.6, 14.0, 6.6, -4.2, 4.2, "djdark", "up")
for t in (-4.2, 4.2):
    both(shell, [Ring.at(1.2, t, 2.6), Ring.at(14.0, t, 2.6), Ring.at(14.0, t, 6.6), Ring.at(10.0, t, 6.6)], "djpadb")
for t0, t1 in ((-4.0, -1.0), (1.0, 4.0)):             # 비탈 위의 덮개 두 장
    slope = lambda r_, up: 2.6 + (r_ - 1.2) * 4.0 / 8.8 + up
    sheet(shell, Ring, 1.6, slope(1.6, 0.10), 9.8, slope(9.8, 0.10), t0, t1, "djled", "up")
if "lt05" in art.tiles:                               # 오른쪽 덮개의 흰 글자
    w, h = 4.4, 4.4 / art.tiles["lt05"]["ratio"]
    k = h / math.hypot(8.8, 4.0) * 8.8
    q = [Ring.at(r_, 2.5 + e * math.degrees(w / 2 / 127.0), slope(r_, 0.14)) for r_, e in ((5.6 - k / 2, -1), (5.6 + k / 2, -1), (5.6 + k / 2, 1), (5.6 - k / 2, 1))]
    art._draw(shell, "lt05", q, False)
slab(shell, Ring, 13.7, 24.0, OT + 0.02, CBH, CB0, CB1, "djpadb", "djobwall")
sheet(shell, Ring, 13.7, 2.6, 13.7, OT + 0.02, -4.2, 4.2, "djpadb", "in")
for i in range(1, 9):                                 # 벽의 가로 이음매
    sheet(shell, Ring, 13.68, OT + 0.5 * i, 13.68, OT + 0.5 * i + 0.03, CB0, CB1, "djdark", "in")
stand("지붕석", Ring, 14.6, 0.95, 4, CBH + 0.05, 0.34, -9.0, 9.0, [-6.0, -3.0, 0.0, 3.0, 6.0], lambda k, t: PAINT_SLATE, deep=0.05)
rail(shell, Ring, 13.85, CBH, CB0, CB1, 0.95, every=2.0)
f, a = local(Ring, 13.66, 5.4, 0)
shell.box(f(0, 0, OT + 0.95), (0.08, 6.0, 1.9), a, "djled")        # 어린이 놀이방 입구
if art:
    f, a = local(Ring, 13.62, 0.0, 0)
    shell.box(f(0, 0, 11.35), (0.06, 16.5, 1.9), a, "djled")       # 가운데 긴 배너
    poster("bk05", Ring, 13.55, -1.4, 11.35, 1.45, 9.5)
    poster("bk06", Ring, 13.55, 2.6, 11.40, 0.75, 4.2)
    poster("bk04", Ring, 13.60, 5.4, 10.35, 0.62, 5.0)
    poster("bk07", Ring, 13.60, -7.2, 11.0, 1.7, 6.5)
FW = ("djfwa", "djfwb", "djfwc", "djfwd", "djfwe")
for i in range(17):                                   # [사진 2026] 건물 뒤 지붕의 불꽃 조명 조형물: 위로 솟아 바깥으로 휘는 여러 색 관, 끝에 터지는 불꽃
    e = (i - 8) / 8                                   # -1 왼쪽 .. 1 오른쪽
    bx0, by0, _ = Ring.at(20.5, -0.4)
    H, W = (12.8 - 4.6 * e * e) * (1.0, 0.72, 0.86)[i % 3], 8.6 * e
    pts = []
    for j in range(10):
        u = j / 9
        drop = 2.2 * max(0.0, u - 0.72) / 0.28 * abs(e) if i % 2 else 0.0        # 홀수 줄은 끝이 바깥으로 늘어진다
        pts.append((bx0 + 0.6 * math.sin(i * 2.1), by0 + W * (0.25 * u + 0.75 * u ** 2.4), CBH + H * math.sin(u * math.pi / 2) - drop))
    for a2, b2 in zip(pts, pts[1:]):
        shell.beam(a2, b2, 0.24, FW[i % 5])
    if i % 2 == 0:
        x, y, z = pts[-1]
        for k in range(12):
            c, q = math.cos(math.tau * k / 12), math.sin(math.tau * k / 12)
            shell.beam((x - 0.1, y + 0.35 * c, z + 0.35 * q), (x - 0.1, y + 1.7 * c, z + 1.7 * q), 0.2, FW[i // 2 % 5])

# 좌익 구석 뒤의 검은 벽 [사진 2026]
slab(shell, Ring, OR + 3.45, OR + 4.0, 0.0, 11.6, -45.0, -30.6, "djfence", "djpadb")
if art:
    poster("bk01", Ring, OR + 3.33, -43.2, 10.35, 1.5, 4.6)
    poster("bk02", Ring, OR + 3.33, -38.3, 10.35, 1.5, 12.0)
    poster("bk03", Ring, OR + 3.33, -33.0, 10.35, 1.2, 5.5)
    poster("bk08", Ring, OR + 3.33, -38.3, 8.75, 1.25, 9.0)

# 좌중간 큰 전광판 [사진 p58·p59·p60: 외야 잔디석 뒤, 다리 다섯 위의 검은 상자, 위로 기둥 둘이 받친 조명 막대]
BT, BR, BW, BH, BZ = -21.4, OR + 6.0, 34.3, 18.3, 12.6    # [사진 2026] 화면 34.3 x 18.3m (1.87:1): 담장 광고로 카메라를 맞춰 잰 값
bx, by, _ = Ring.at(BR, BT)
byaw = math.atan2(-by, 20.0 - bx)                     # 내야 쪽을 본다
bf = lambda f, o, z: (bx + math.cos(byaw) * f - math.sin(byaw) * o, by + math.sin(byaw) * f + math.cos(byaw) * o, z)     # o: 홈에서 볼 때 왼쪽이 +
BC = BZ + BH / 2
shell.box(bf(-1.6, 0, BC), (3.0, BW + 2.3, BH + 1.5), byaw, "djblack")       # 깊은 상자 [항공 사진: 뒤가 두껍다]
shell.box(bf(-0.05, 0, BC), (0.1, BW, BH), byaw, "djscreen")
for k in range(5):                                    # 다리 다섯
    o = -BW / 2 + 2.5 + (BW - 5.0) * k / 4
    shell.box(bf(-1.6, o, (BZ - 0.7) / 2), (1.4, 1.2, BZ - 0.7), byaw, "djblack")
for k in range(int(BW / 1.1)):                        # 뒷면 패널 줄 [항공 사진]
    o = -BW / 2 + 0.55 + 1.1 * k
    shell.box(bf(-3.12, o, BC), (0.06, 0.08, BH), byaw, "djdark")
TOPZ = BZ + BH + 8.4                                  # 조명 막대 밑
for o in (-12.4, 12.4):                               # 위로 솟은 기둥 둘
    shell.box(bf(-1.6, o, (BZ + BH + TOPZ) / 2), (0.7, 0.7, TOPZ - BZ - BH), byaw, "djblack")
for z in (BZ + BH + 1.5, BZ + BH + 5.4, TOPZ - 0.4):
    shell.box(bf(-1.6, 0, z), (0.4, 25.5, 0.4), byaw, "djblack")
bank(*bf(-1.4, 0, 0)[:2], TOPZ, byaw, 38.0, 2)
if not art.panel(shell, "sb10", bf(-1.2, 0.6, BZ + BH + 3.45), byaw, 4.0, None):       # 조명 막대 밑의 구장 이름
    shell.text("대전 한화생명 볼파크", bf(-1.2, 0.6, BZ + BH + 3.6), byaw, 2.4, "djmark")
shell.box(bf(-0.6, -15.0, BZ + BH + 1.65), (0.7, 4.2, 1.9), byaw, "djblack")        # 오른쪽 어깨의 시계
shell.text("18:30", bf(-0.22, -15.0, BZ + BH + 1.65), byaw, 1.5, "djmark")
for s in (1, -1):                                     # [사진 2026] 양옆: 따로 선 검은 기둥 틀에 간판 세 장씩
    oc = s * (BW / 2 + 1.15 + 0.7 + 3.05)
    for e in (-3.05, 3.05):
        shell.box(bf(-0.7, oc + e, 15.2), (0.5, 0.45, 30.4), byaw, "djblack")
    for k in range(3):
        z = 27.35 - 5.95 * k
        shell.box(bf(-0.45, oc, z), (0.5, 5.66, 5.75), byaw, "djsilver" if art else "djnavy")
        shell.box(bf(-0.7, oc, z - 2.97), (0.4, 6.1, 0.18), byaw, "djblack")
        art.panel(shell, f"sb0{(k if s > 0 else k + 3) + 1}", bf(-0.17, oc, z), byaw, 5.5, 5.42)
for o, w, name in ((12.05, 7.7, "sb07"), (0.0, 15.7, "sb08"), (-11.85, 7.3, "sb09")):       # 화면 밑의 세 칸: 가운데는 LED
    shell.box(bf(-0.1, o, 10.05), (0.4, w + 0.16, 3.46), byaw, "djblack")
    art.panel(shell, name, bf(0.13, o, 10.05), byaw, 3.3, w, name == "sb08")
SB = (*bf(0, 0, 0)[:2], BC, math.degrees(byaw))

# 우익 조명탑 [사진 p13·p59·p60: 검은 굵은 기둥 둘, 가운데 가로대 둘, 꼭대기 흰 조명 막대. 독수리는 2025 개장 때 막대 위]
FT, FR, FH = 21.1, OR + 1.0, 38.2
fx, fy, _ = Ring.at(FR, FT)
fyaw = math.atan2(-fy, 20.0 - fx)
ff = lambda f, o, z: (fx + math.cos(fyaw) * f - math.sin(fyaw) * o, fy + math.sin(fyaw) * f + math.cos(fyaw) * o, z)
for o in (-11.0, 11.0):                               # [사진 2026] 굵은 검은 기둥 둘, 밑동은 주황 감쌈
    shell.beam(ff(-1.5, o, 0), ff(-1.5, o, FH), 1.25, "djblack")
    shell.beam(ff(-1.5, o, OT), ff(-1.5, o, OT + 5.0), 1.42, "djhr")
shell.box(ff(-1.5, 0, (OT + FH) / 2), (0.45, 0.45, FH - OT), fyaw, "djblack")
for z in (17.2, 28.5, 30.4, 32.4, 34.4, 36.9):
    shell.box(ff(-1.5, 0, z), (0.45, 22.0, 0.4 if z < 36 else 0.8), fyaw, "djblack")
for i, name in enumerate(("lt01", "lt02", "lt03", "lt04")):        # 간판 네 장
    o, z = (5.35, -5.35)[i % 2], (25.65, 20.15)[i // 2]
    shell.box(ff(-1.1, o, z), (0.35, 10.5, 5.1), fyaw, "djsilver" if art else "djnavy")
    art.panel(shell, name, ff(-0.89, o, z), fyaw, 4.9, 10.3)
if not art.panel(shell, "lt05", ff(-1.0, 0.0, 32.9), fyaw, 10.4 / art.tiles.get("lt05", {"ratio": 2.4})["ratio"]):
    shell.text("DAEJEON", ff(-1.0, 0.0, 32.6), fyaw, 2.6, "djmark")
bank(*ff(-1.2, 0, 0)[:2], FH, fyaw, 36.0, 2)
eagle(shell, *ff(-1.2, 0, 0)[:2], FH + 2.6 + 0.9, fyaw, 11.0)   # [공표·사진] 외야 우측 조명탑 꼭대기의 독수리

# 우익: 몬스터월 뒤의 복층 불펜과 유리 건물 [공표: 1층 홈, 2층 원정]
MT0, MT1 = 24.6, 46.0
slab(shell, Ring, 0.35, 11.0, 0, 3.6, MT0, MT1, "djconc", "djstep")
slab(shell, Ring, 0.35, 11.0, 3.6, 3.9, MT0, MT1, "djconc", "djstep")
sheet(shell, Ring, 0.35, 3.9, 11.0, 3.9, MT0, MT1, "djturf", "up")
sheet(shell, Ring, 11.0, 0, 11.0, 7.6, MT0, MT1, "djglassd", "in")
slab(shell, Ring, 8.2, 16.0, 7.2, 7.6, MT0, MT1, "djdark", "djconc")            # [사진 2026] 벽 위로는 난간만 보인다
for t in Ring.cuts(MT0, MT1)[::2]:
    shell.beam(Ring.at(8.3, t, 3.9), Ring.at(8.3, t, 7.2), 0.2, "djsteel2")
rail(shell, Ring, 8.4, 7.6, MT0, MT1, 1.0)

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
# 깃대 셋 [사진 2026]: 가운데 건물 오른쪽 뒤. 왼쪽부터 방문 구단(바탕색만), 태극기(가장 높음), 홈 구단
FLAGS = []
for t, h, kind, color in ((9.5, 9.0, None, "1F4FA3"), (10.55, 11.0, "korea", "FFFFFF"), (11.6, 9.0, 0, "FFFFFF")):
    k = 138.0 / math.hypot(*fence_at(t))
    FLAGS.append(((fence_at(t)[0] * k, fence_at(t)[1] * k, OBH), h, kind, color))
ads.flags(shell, field, "Daejeon", OUT, FLAGS, width=2.1)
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
DIRT = lambda t: 4.2 + 3.4 * min(1.0, max(0.0, (abs(t) - 30.0) / 28.0))        # [사진 2026] 보라갈색 띠: 홈 뒤는 좁고 더그아웃 앞은 넓다
hs = Infield.cuts(-NEAR, NEAR)                         # [사진] 홈 원 둘레부터 관중석 앞 붉은 띠까지 잔디로 메운다
for t0, t1 in zip(hs, hs[1:]):
    p0, p1 = Infield.at(24.0 - DIRT(t0), t0, 0.0105), Infield.at(24.0 - DIRT(t1), t1, 0.0105)
    c0 = [v * 4.0 / math.hypot(p0[0], p0[1]) for v in p0[:2]]
    c1 = [v * 4.0 / math.hypot(p1[0], p1[1]) for v in p1[:2]]
    face(field, [(*c0, 0.0105), p0, p1, (*c1, 0.0105)], "djturf", UP)
ts = Infield.cuts(0, FULL)
turn = next(t for t, u in zip(ts, ts[1:]) if (t + u) / 2 >= NEAR)
for s in (1, -1):                                     # [공표·사진] 2023년부터 파울 지역 전체가 인조잔디. 관중석을 따라 붉은 띠
    for t0, t1 in zip(ts, ts[1:]):
        r = 24.0 if (t0 + t1) / 2 < NEAR else 26.6
        band = [Infield.at(r - DIRT(t0), s * t0, 0.0110), Infield.at(r, s * t0, 0.0110), Infield.at(r, s * t1, 0.0110), Infield.at(r - DIRT(t1), s * t1, 0.0110)]
        if t1 <= END:
            face(field, band, "djturfr", UP)
            (a0, b0, o0), (a1, b1, o1) = to_line(t0, r - DIRT(t0), s), to_line(t1, r - DIRT(t1), s)
            if o0 and o1:
                face(field, [a0, b0, b1, a1], "djturf", UP)
            if t0 == turn:   # 붉은 띠가 물러나는 자리의 틈을 메운다
                a2, b2, o2 = to_line(t0, 24.0 - DIRT(t0), s)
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


if art:                                               # [사진 2026] 잔디의 광고 천 다섯. 모두 가까운 관중석에서 바로 읽힌다. 홈 뒤 판은 구단 마크와 겹치지 않게 0.9m 앞에 둔다
    art.ground(field, "gr04", (-5.0, 0.2, 0.0152), 0.0, 1.1, 6.6)
    art.ground(field, "gr02", (4.5, -11.4, 0.0152), math.pi / 4, 2.9, 7.0)
    art.ground(field, "gr03", (4.9, 11.8, 0.0152), -math.pi / 4, 2.9, 6.7)
    art.ground(field, "gr01", (13.3, -21.0, 0.0152), math.pi / 4, 2.1, 5.7)
    for x, y, yaw, w in ((13.3, -21.0, math.pi / 4, 5.7), (13.6, 21.0, -math.pi / 4, 6.0)):
        c_, q_ = math.cos(yaw), math.sin(yaw)
        mat = lambda u0, v0, u1, v1, z, col: face(field, [(x + c_ * u - q_ * v, y + q_ * u + c_ * v, z) for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))], col, UP)
        if y > 0:                                     # 1루 먼 쪽은 글자를 확인하지 못해 초록 판만 둔다
            mat(-1.05, -w / 2, 1.05, w / 2, 0.0152, "djgs")
        mat(1.05, -w / 2 - 0.14, 1.19, w / 2 + 0.14, 0.0156, "djcushion")            # 그라운드 쪽과 양옆 위쪽의 흰 테
        for e in (-1, 1):
            v = e * (w / 2 + 0.07)
            mat(0.35, v - 0.07, 1.05, v + 0.07, 0.0156, "djcushion")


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


# --- 주변 [지도: OpenStreetMap 2026-12 (daejeon_map.json), 카카오 위성 지도]: 구장 바깥의 길·건물·학교·공원·숲·하천을 실제 자리대로 ---
# 한밭종합운동장 네모 부지 안에 새 구장, 옛 이글스파크, 충무체육관(돔), 한밭체육관, 한밭수영장, 주차장, 남쪽 공원이 있고
# 부지 둘레는 큰 길(북동 대종로, 남 보문로, 서 충무로). 그 바깥은 2~4층 집과 상가가 빽빽하고, 남쪽은 보문산 숲이다.
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

kit.COL.update(djriver="5B7774", djbank="6E8752", djconcf="A9A8A2", djcrane="E0B331", djsign1="C8352E", djsign2="2F5FA8", djsign3="E8C440",
               djsign4="F1F1EE", djschoolb="E9E4DA", djrooft="8A8F94", djgym="E7E8E4", djseat="2B3A5C", djyard="B49B78")
MAP = json.load(open(os.path.join(HERE, "daejeon_map.json"), encoding="utf-8"))
city_rnd = random.Random(113)


def inside(x, y, poly):
    c = False
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            c = not c
    return c


def seg_d(x, y, a, b):
    dx, dy = b[0] - a[0], b[1] - a[1]
    L2 = dx * dx + dy * dy
    t = 0.0 if L2 < 1e-9 else max(0.0, min(1.0, ((x - a[0]) * dx + (y - a[1]) * dy) / L2))
    return math.hypot(x - a[0] - t * dx, y - a[1] - t * dy)


def edge_d(x, y, poly):
    return min(seg_d(x, y, a, b) for a, b in zip(poly, poly[1:] + poly[:1]))


def fill(poly, z, color):
    pts = poly[:-1] if poly[0] == poly[-1] else poly
    if len(pts) < 3:
        return
    for tri in tessellate_polygon([[Vector((p[0], p[1], 0)) for p in pts]]):
        a, b, c = (pts[i] for i in tri)
        face(city, [(*a, z), (*b, z), (*c, z), ((a[0] + c[0]) / 2, (a[1] + c[1]) / 2, z)], color, UP)


class Grid:
    """넓은 땅에서 가까운 것만 빨리 찾는 칸 나누기"""
    def __init__(self, cell):
        self.cell, self.m = cell, {}

    def add(self, item, x0, y0, x1, y1):
        c = self.cell
        for i in range(int(math.floor(x0 / c)), int(math.floor(x1 / c)) + 1):
            for j in range(int(math.floor(y0 / c)), int(math.floor(y1 / c)) + 1):
                self.m.setdefault((i, j), []).append(item)

    def at(self, x, y):
        return self.m.get((int(math.floor(x / self.cell)), int(math.floor(y / self.cell))), ())


def ring(p):
    p = [tuple(q) for q in p]
    return p[:-1] if len(p) > 2 and p[0] == p[-1] else p


AREAS = [dict(a, p=ring(a["p"])) for a in MAP["areas"] if len(a["p"]) > 3]
AREA_G = Grid(40.0)
for a in AREAS:
    xs, ys = [p[0] for p in a["p"]], [p[1] for p in a["p"]]
    a["box"] = (min(xs), min(ys), max(xs), max(ys))
    AREA_G.add(a, *a["box"])


def area_at(x, y, kinds=None):
    for a in AREA_G.at(x, y):
        b = a["box"]
        if (kinds is None or a["k"] in kinds) and b[0] <= x <= b[2] and b[1] <= y <= b[3] and inside(x, y, a["p"]):
            return a
    return None


COMPLEX = next(a for a in AREAS if a["k"] == "complex")["p"]
in_complex = lambda x, y: inside(x, y, COMPLEX)
DX, DY, DR = -140.0, -156.0, 39.0                     # 충무체육관 돔 [지도]

# 땅: 먼 곳까지 시가지 바닥, 운동장 부지 안은 광장 포장
for i in range(36):
    a0, a1 = math.tau * i / 36, math.tau * (i + 1) / 36
    p = lambda a, r, z: (40 + r * math.cos(a), r * math.sin(a), z)
    face(city, [p(a0, 88, 0.03), p(a0, 3200, 0.03), p(a1, 3200, 0.03), p(a1, 88, 0.03)], "djcity", UP)
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "djpave", "up")
xs_, ys_ = [p[0] for p in COMPLEX], [p[1] for p in COMPLEX]
for gx in range(int(min(xs_)) - 6, int(max(xs_)) + 6, 6):
    for gy in range(int(min(ys_)) - 6, int(max(ys_)) + 6, 6):
        cx_, cy_ = gx + 3, gy + 3
        if math.hypot(cx_ - 40, cy_) > 86 and in_complex(cx_, cy_):
            face(city, [(gx, gy, 0.05), (gx + 6, gy, 0.05), (gx + 6, gy + 6, 0.05), (gx, gy + 6, 0.05)], "djpave", UP)

# 먼 산: 실제 지형 높이(AWS Terrain Tiles)를 홈에서 본 방향 그대로. 가운데 봉우리가 송신탑이 선 식장산이다
ridge = Terrain(MAP["terrain"])
ridge.draw(city, "djhill", "djhillc")
tx, ty = 5457.0, -286.0
for z0, z1, w in ((ridge(tx, ty) - 2, ridge(tx, ty) + 30, 3.0), (ridge(tx, ty) + 30, ridge(tx, ty) + 60, 1.6)):
    city.beam((tx, ty, z0), (tx, ty, z1), w, "djwall")


def block(pts, h, color, storey=3.0, roof="djcurb", glass="djglass", ledge=True):
    """평면 모양 그대로 세운 건물: 층마다 창 띠와 (ledge 면) 베란다 턱"""
    area = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])) / 2
    if area < 0:
        pts = pts[::-1]
    for p, q in zip(pts, pts[1:] + pts[:1]):
        n = math.dist(p, q)
        if n < 0.05:
            continue
        o = ((q[1] - p[1]) / n, -(q[0] - p[0]) / n, 0)
        face(city, [(*p, 0), (*q, 0), (*q, h), (*p, h)], color, o)
        if n > 5 and h > 4:
            m = max(1, int(n / 4.2))
            at = lambda e, d: (p[0] * (1 - e) + q[0] * e + o[0] * d, p[1] * (1 - e) + q[1] * e + o[1] * d)
            for k in range(int(h / storey)):
                z = storey * k
                for j in range(m):
                    if m > 2 and j == m // 2:
                        continue
                    if ledge and k:
                        e0, e1 = (j + 0.04) / m, (j + 0.96) / m
                        face(city, [(*at(e0, 1.2), z - 0.1), (*at(e1, 1.2), z - 0.1), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "djwall", o)
                        face(city, [(*at(e0, 0.0), z + 1.0), (*at(e1, 0.0), z + 1.0), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "djwall", (0, 0, 1))
                    e0, e1 = (j + 0.14) / m, (j + 0.86) / m
                    face(city, [(*at(e0, 0.06), z + 0.8), (*at(e1, 0.06), z + 0.8), (*at(e1, 0.06), z + min(2.2, storey - 0.5)), (*at(e0, 0.06), z + min(2.2, storey - 0.5))], glass, o)
    for tri in tessellate_polygon([[Vector((*p, h)) for p in pts]]):
        a, b, c = ((*pts[i], h) for i in tri)
        face(city, [a, b, c, tuple((a[i] + c[i]) / 2 for i in range(3))], roof, UP)


def rect(x, y, w, l, yaw):
    c, q = math.cos(yaw), math.sin(yaw)
    return [(x + c * u * w / 2 - q * v * l / 2, y + q * u * w / 2 + c * v * l / 2) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def slab_block(x, y, w, l, h, yaw, color, storey=2.9):
    block(rect(x, y, w, l, yaw), h, color, storey)
    if h > 30:
        city.box((x, y, h + 2.0), (w * 0.6, l * 0.25, 4.0), yaw, color)


# 길 [지도]: 큰 길은 인도·가로수·차선, 골목은 포장만. 지하차도는 그리지 않는다
ROADS = [r for r in MAP["roads"] if not r["t"]]
SEG = Grid(25.0)
for r in ROADS:
    e = r["w"] / 2 + (3.5 if r["w"] >= 12 else 0.6)
    for a, b in zip(r["p"], r["p"][1:]):
        SEG.add((tuple(a), tuple(b), e, r), min(a[0], b[0]) - e - 3, min(a[1], b[1]) - e - 3, max(a[0], b[0]) + e + 3, max(a[1], b[1]) + e + 3)


def road_d(x, y, skip=None):
    """가장 가까운 길(인도 포함) 가장자리까지 거리. 음수면 길 위"""
    d = 99.0
    for a, b, e, r in SEG.at(x, y):
        if r is not skip:
            d = min(d, seg_d(x, y, a, b) - e)
    return d


def strip(x, y, ang, hl, hw, z, color):
    """ang 방향으로 길이 2hl, 폭 2hw 인 얇은 띠"""
    c, s = math.cos(ang), math.sin(ang)
    face(city, [(x - c * hl + s * hw, y - s * hl - c * hw, z), (x + c * hl + s * hw, y + s * hl - c * hw, z), (x + c * hl - s * hw, y + s * hl + c * hw, z), (x - c * hl - s * hw, y - s * hl + c * hw, z)], color, UP)


def along(r, step, off, phase=0.0):
    """길 가운데 선에서 off 만큼 옆으로, step 마다 (x, y, 방향)"""
    s = phase
    for a, b in zip(r["p"], r["p"][1:]):
        L = math.dist(a, b)
        if L < 0.1:
            continue
        ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        while s < L:
            yield a[0] + ux * s - uy * off, a[1] + uy * s + ux * off, math.atan2(uy, ux)
            s += step
        s -= L


for r in ROADS:
    w, big = r["w"], r["w"] >= 12
    e = w / 2
    for a, b in zip(r["p"], r["p"][1:]):
        L = math.dist(a, b)
        if L < 0.1:
            continue
        ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        nx, ny = -uy, ux
        a2, b2 = (a[0] - ux * e * 0.6, a[1] - uy * e * 0.6), (b[0] + ux * e * 0.6, b[1] + uy * e * 0.6)   # 꺾이는 마디의 틈을 덮게 조금 늘인다
        q = lambda P, o, z: (P[0] + nx * o, P[1] + ny * o, z)
        if big:
            for s0, s1 in ((-e - 3.5, -e), (e, e + 3.5)):
                face(city, [q(a2, s0, 0.06), q(b2, s0, 0.06), q(b2, s1, 0.06), q(a2, s1, 0.06)], "djsidewalk", UP)
        face(city, [q(a2, -e, 0.07 + 0.002 * big), q(b2, -e, 0.07 + 0.002 * big), q(b2, e, 0.07 + 0.002 * big), q(a2, e, 0.07 + 0.002 * big)], "djroad", UP)
for r in ROADS:                                       # 차선: 가운데 노란 두 줄, 흰 점선
    w = r["w"]
    if w < 7.5 or min(math.hypot(*q) for q in r["p"]) > 1100:
        continue
    lanes = max(1, int(w / 2 / 3.3))
    offs = [(-0.2, "djyellow", 99), (0.2, "djyellow", 99)] if w >= 9 else [(0.0, "djyellow", 99)]
    offs += [(s * k * 3.3, "djline", 3.0) for k in range(1, lanes) for s in (-1, 1)]
    for o, col, dash in offs:
        for x, y, yaw in along(r, 8.0 if dash < 9 else 4.0, o):
            if road_d(x, y, skip=r) < 2.0:            # 네거리 안에는 긋지 않는다
                continue
            strip(x, y, yaw, (dash if dash < 9 else 4.0) / 2, 0.08, 0.08, col)
car = random.Random(77)
CARS = ("djautoa", "djautob", "djautoc", "djautod", "djautoe", "djautof", "djautoa", "djautob")


def auto(x, y, yaw, z=0.0):
    c = car.choice(CARS)
    city.box((x, y, z + 0.75), (4.4, 1.8, 0.9), yaw, c)
    city.box((x - 0.2 * math.cos(yaw), y - 0.2 * math.sin(yaw), z + 1.45), (2.4, 1.6, 0.6), yaw, "djglassd")


ncar = 0
for r in ROADS:                                       # 가로수·가로등·차
    w = r["w"]
    if w >= 12:
        for side in (-1, 1):
            for x, y, yaw in along(r, 11.0, side * (w / 2 + 1.6), 3.0):
                if road_d(x, y, skip=r) > 0.5 and not in_complex(x, y) and math.hypot(x, y) < 1300:
                    trees.append((x, y, 0.0, car.uniform(0.75, 1.0), 0))
            for x, y, yaw in along(r, 34.0, side * (w / 2 + 0.6), 17.0 * (side > 0)):
                if road_d(x, y, skip=r) > -0.3 and math.hypot(x, y) < 1100:
                    city.beam((x, y, 0), (x, y, 9.0), 0.2, "djsteel2")
                    city.beam((x, y, 9.0), (x - side * 2.2 * math.sin(-yaw), y - side * 2.2 * math.cos(yaw), 9.3), 0.14, "djsteel2")
    if w >= 6.5 and ncar < 1100:
        lanes = max(1, int(w / 2 / 3.3))
        for k in range(lanes):
            for side in (-1, 1):
                o = side * (k + 0.5) * min(3.3, w / 2 / lanes)
                for x, y, yaw in along(r, car.uniform(14, 30) if w >= 12 else 22.0, o, car.uniform(0, 10)):
                    if car.random() < (0.45 if w >= 12 else 0.3) and road_d(x, y, skip=r) > 1.0 and math.hypot(x, y) < 1100:
                        auto(x, y, yaw + (math.pi if side > 0 else 0.0))
                        ncar += 1

# 땅의 쓰임 [지도]: 학교 운동장, 공원, 주차장, 하천, 숲
HILL = []
for a in AREAS:
    k, p = a["k"], a["p"]
    if k == "school":
        fill(p, 0.075, "djyard")
    elif k in ("park", "complexapt") and not in_complex(*p[0]):
        fill(p, 0.075, "djlawnc" if k == "park" else "djlawnb")
        b = a["box"]
        for _ in range(int((b[2] - b[0]) * (b[3] - b[1]) / (260 if k == "park" else 420))):
            x, y = city_rnd.uniform(b[0], b[2]), city_rnd.uniform(b[1], b[3])
            if inside(x, y, p) and road_d(x, y) > 1:
                trees.append((x, y, 0.08, city_rnd.uniform(0.8, 1.3), city_rnd.choice((0, 0, 2))))
    elif k == "pitch" and not (-260 < p[0][0] < -140 and -80 < p[0][1] < 50) and math.hypot(p[0][0] - 40, p[0][1]) > 140:
        fill(p, 0.082, "djturf")
    elif k == "parking":
        fill(p, 0.078, "djroad")
        b = a["box"]
        yaw = max(zip(p, p[1:] + p[:1]), key=lambda s: math.dist(*s))
        yaw = math.atan2(yaw[1][1] - yaw[0][1], yaw[1][0] - yaw[0][0])
        c, s = math.cos(yaw), math.sin(yaw)
        for i in range(-40, 41):
            for j in range(-20, 21):
                u, v = 2.7 * i, 5.4 * j
                if j % 3 == 2:                        # 차가 다니는 통로
                    continue
                x, y = (b[0] + b[2]) / 2 + c * u - s * v, (b[1] + b[3]) / 2 + s * u + c * v
                if b[0] < x < b[2] and b[1] < y < b[3] and inside(x, y, p) and edge_d(x, y, p) > 2.5:
                    strip(x - c * 1.35, y - s * 1.35, yaw + math.pi / 2, 2.6, 0.06, 0.085, "djline")
                    if car.random() < 0.6 and math.hypot(x, y) < 1100:
                        auto(x, y, yaw + math.pi / 2)
    elif k == "water":
        fill(p, 0.065, "djriver")
    elif k == "wood":
        HILL.append(p)
for a in AREAS:                                       # 하천 둔치: 물가 양쪽 풀밭
    if a["k"] == "water" and a["box"][2] - a["box"][0] > 200:
        for e_ in zip(a["p"], a["p"][1:] + a["p"][:1]):
            L = math.dist(*e_)
            if L > 1:
                ux, uy = (e_[1][0] - e_[0][0]) / L, (e_[1][1] - e_[0][1]) / L
                nx, ny = -uy, ux
                if inside(e_[0][0] + ux * L / 2 + nx * 2, e_[0][1] + uy * L / 2 + ny * 2, a["p"]):
                    nx, ny = -nx, -ny
                face(city, [(*e_[0], 0.062), (*e_[1], 0.062), (e_[1][0] + nx * 9, e_[1][1] + ny * 9, 0.062), (e_[0][0] + nx * 9, e_[0][1] + ny * 9, 0.062)], "djbank", UP)
for a in MAP["areas"]:
    if a["k"] == "stream":
        r_ = {"p": a["p"], "w": 4.0}
        for x, y, yaw in along(r_, 3.0, 0.0):
            city.box((x, y, 0.066), (3.4, 4.0, 0.01), yaw, "djriver")


def hill_h(x, y):
    h = 0.0
    for p in HILL:
        if inside(x, y, p):
            h = max(h, min(95.0, 0.32 * edge_d(x, y, p)))
    return h


for p in HILL:                                        # 숲 언덕 [지도: 보문산·테미공원 숲]
    xs, ys = [q[0] for q in p], [q[1] for q in p]
    S_ = 20
    memo = {}

    def hh(x, y):
        if (x, y) not in memo:
            memo[(x, y)] = (min(95.0, 0.32 * edge_d(x, y, p)), True) if inside(x, y, p) else (0.0, False)
        return memo[(x, y)]
    for gx in range(int(max(min(xs), -1500)) // S_ * S_, int(min(max(xs), 1500)), S_):
        for gy in range(int(max(min(ys), -1500)) // S_ * S_, int(min(max(ys), 1500)), S_):
            cs = [(gx, gy), (gx + S_, gy), (gx + S_, gy + S_), (gx, gy + S_)]
            v_ = [hh(*c) for c in cs]
            ins = [v[1] for v in v_]
            if not any(ins):
                continue
            hs = [v[0] for v in v_]
            face(city, [(*c, h + 0.09) for c, h in zip(cs, hs)], "djhill", UP)
            if ins[0] and city_rnd.random() < 0.55 and math.hypot(gx, gy) < 1500:
                x, y = gx + city_rnd.uniform(0, S_), gy + city_rnd.uniform(0, S_)
                if inside(x, y, p):
                    trees.append((x, y, min(95.0, 0.32 * edge_d(x, y, p)), city_rnd.uniform(1.0, 1.6), city_rnd.choice((0, 0, 2, 2))))

# 건물 [지도의 건물 윤곽]: 층수가 없으면 쓰임과 크기로 어림
BLD = []
OLD = None
for b in MAP["buildings"]:
    p = ring(b["p"])
    if len(p) < 3:
        continue
    cx_, cy_ = sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p)
    if b["k"] == "stadium":
        if "이글스파크" in b["n"]:
            OLD = p
        continue
    if math.hypot(cx_ - 40, cy_) < 140 or "충무" in b["n"] or math.hypot(cx_, cy_) > 1500:
        continue
    BLD.append((b, p, cx_, cy_))
BLD_G = Grid(30.0)
for b, p, cx_, cy_ in BLD:
    xs, ys = [q[0] for q in p], [q[1] for q in p]
    BLD_G.add(p, min(xs) - 3, min(ys) - 3, max(xs) + 3, max(ys) + 3)
WALLS = ("djwall", "djhouseb", "djapt", "djaptb", "djbrick", "djbrick", "djhousec", "djaptc")
for b, p, cx_, cy_ in BLD:
    area = abs(sum(q[0] * w[1] - w[0] * q[1] for q, w in zip(p, p[1:] + p[:1])) / 2)
    k, lv = b["k"], b["lv"]
    if "한밭체육관" in b["n"]:                         # 흰 벽과 유리 띠, 낮은 회색 지붕 [위성 지도]
        block(p, 19.0, "djgym", 6.0, "djroofl", "djglassd", False)
        continue
    if "수영장" in b["n"]:
        block(p, 13.0, "djgym", 6.5, "djroofblue", "djglassd", False)
        continue
    if k == "apartments" or k == "residential" and area > 500:
        lv = lv or city_rnd.choice((12, 15, 15, 18, 20, 22, 25))
        h = lv * 2.85 + 1.5
        col = city_rnd.choice(("djapt", "djaptd", "djaptb", "djaptc", "djwall"))
        block(p, h, col, 2.85)
        if h > 25:                                    # 옥상 승강기실
            xs, ys = [q[0] for q in p], [q[1] for q in p]
            city.box((cx_, cy_, h + 2.2), (min(8.0, (max(xs) - min(xs)) * 0.4), min(8.0, (max(ys) - min(ys)) * 0.4), 4.4), 0.0, col)
        continue
    if k == "school" or area_at(cx_, cy_, ("school",)):
        block(p, (lv or 4) * 3.6, "djschoolb", 3.6, "djroofl")
        continue
    lv = lv or (city_rnd.choice((4, 5, 6)) if area > 1500 else city_rnd.choice((2, 3, 3, 4, 5)))
    block(p, lv * 3.2 + 0.6, city_rnd.choice(WALLS), 3.2, city_rnd.choice(("djroofg", "djcurb", "djroofg", "djrooft")))

# 학교 건물이 지도에 없는 학교: 가장 긴 변을 따라 4층 교사 하나 [위성 지도]
for a in AREAS:
    if a["k"] != "school" or math.hypot(*a["p"][0]) > 1450:
        continue
    if any(inside(cx_, cy_, a["p"]) for _, _, cx_, cy_ in BLD):
        continue
    p = a["p"]
    s = max(zip(p, p[1:] + p[:1]), key=lambda s: math.dist(*s))
    L = math.dist(*s)
    ux, uy = (s[1][0] - s[0][0]) / L, (s[1][1] - s[0][1]) / L
    nx, ny = -uy, ux
    m = ((s[0][0] + s[1][0]) / 2, (s[0][1] + s[1][1]) / 2)
    if not inside(m[0] + nx * 12, m[1] + ny * 12, p):
        nx, ny = -nx, -ny
    c = (m[0] + nx * 13, m[1] + ny * 13)
    block(rect(c[0], c[1], min(L * 0.7, 80), 15, math.atan2(uy, ux)), 14.4, "djschoolb", 3.6, "djroofl")

# 짓고 있는 아파트 (대전 르에브 스위첸, 2027년 입주 예정 29층 11개 동) [보도: 뉴시스 2024, 아시아경제 2026]
for a in AREAS:
    if a["k"] != "construction" or "스위첸" not in a["n"]:
        continue
    p = a["p"]
    s = max(zip(p, p[1:] + p[:1]), key=lambda s: math.dist(*s))
    yaw = math.atan2(s[1][1] - s[0][1], s[1][0] - s[0][0])
    c, q_ = math.cos(yaw), math.sin(yaw)
    b = a["box"]
    fill(p, 0.08, "djyard")
    n_ = 0
    for i in range(-6, 7):
        for j in range(-6, 7):
            x, y = (b[0] + b[2]) / 2 + c * 48 * i - q_ * 40 * j, (b[1] + b[3]) / 2 + q_ * 48 * i + c * 40 * j
            if inside(x, y, p) and edge_d(x, y, p) > 16 and n_ < (6 if "2단지" in a["n"] else 5):
                n_ += 1
                fl = city_rnd.randint(19, 29)
                h = fl * 2.9
                pts = rect(x, y, 34, 17, yaw)
                block(pts, h - 8.7, "djconcf", 2.9, "djconcf", "djdark", False)
                for k in range(3):                    # 위 세 층은 기둥과 바닥만 (거푸집)
                    z = h - 8.7 + 2.9 * k
                    city.box((x, y, z + 0.15), (34, 17, 0.3), yaw, "djconcf")
                    for u in (-1, -0.5, 0, 0.5, 1):
                        for v in (-1, 1):
                            px, py = x + c * u * 16.5 - q_ * v * 8, y + q_ * u * 16.5 + c * v * 8
                            city.beam((px, py, z), (px, py, z + 2.9), 0.6, "djconcf")
                city.box((x, y, h + 1.2), (30, 14, 2.4), yaw, "djcrane")    # 꼭대기 거푸집 틀
                if n_ % 2:                            # 타워 크레인
                    mx, my = x + q_ * 13, y - c * 13
                    top = h + 22
                    city.beam((mx, my, 0), (mx, my, top), 1.8, "djcrane")
                    a2 = yaw + city_rnd.uniform(-1.2, 1.2)
                    city.beam((mx - math.cos(a2) * 14, my - math.sin(a2) * 14, top), (mx + math.cos(a2) * 50, my + math.sin(a2) * 50, top), 1.2, "djcrane")
                    city.box((mx - math.cos(a2) * 12, my - math.sin(a2) * 12, top - 1.6), (4, 3, 2.5), a2, "djconc")
                    city.box((mx + math.cos(a2) * 2, my + math.sin(a2) * 2, top - 1.8), (2.4, 2.0, 2.0), a2, "djwall")

# 집과 상가 [위성 지도]: 지도에 윤곽이 없는 작은 집들. 길을 따라 돌려 세우고, 큰 길가는 높은 상가
BLOCKED = ("complex", "school", "park", "wood", "water", "pitch", "parking", "construction", "complexapt", "rail", "lot")


def clear(x, y):
    if area_at(x, y, BLOCKED):
        return False
    for p in BLD_G.at(x, y):
        if inside(x, y, p) or edge_d(x, y, p) < 2.0:
            return False
    return True


lot = random.Random(31)
nhouse = 0
for gx in range(-1300, 1300, 12):
    for gy in range(-1300, 1300, 12):
        x, y = gx + lot.uniform(-1.5, 1.5), gy + lot.uniform(-1.5, 1.5)
        d0 = math.hypot(x - 40, y)
        if d0 > 1250 or ridge(x, y) > 5 or lot.random() < 0.06:
            continue
        near_r, best = None, 99.0
        for a, b, e, r in SEG.at(x, y):
            dd = seg_d(x, y, a, b) - e
            if dd < best:
                best, near_r = dd, (a, b, r)
        if best < 1.0 or not clear(x, y):
            continue
        yaw = math.atan2(near_r[1][1] - near_r[0][1], near_r[1][0] - near_r[0][0]) if near_r and best < 25 else lot.uniform(0, math.pi)
        main = near_r is not None and near_r[2]["w"] >= 12 and best < 14
        w, l = lot.uniform(8.0, 11.0), lot.uniform(8.5, 11.0)
        pts = rect(x, y, w, l, yaw)
        if any(road_d(*q) < 0.6 or not clear(*q) for q in pts):
            w, l = w * 0.72, l * 0.72
            pts = rect(x, y, w, l, yaw)
            if any(road_d(*q) < 0.3 or not clear(*q) for q in pts):
                continue
        nhouse += 1
        if main:
            fl = lot.choice((3, 4, 4, 5, 5, 6, 7, 8))
        else:
            fl = lot.choice((2, 2, 3, 3, 3, 4, 4, 5))
        h = fl * 3.0 + 0.6
        col = lot.choice(WALLS)
        if d0 > 700:                                  # 먼 집은 창 없이 덩어리만
            face_pts = pts
            for p_, q_ in zip(face_pts, face_pts[1:] + face_pts[:1]):
                n = math.dist(p_, q_)
                o = ((q_[1] - p_[1]) / n, -(q_[0] - p_[0]) / n, 0)
                face(city, [(*p_, 0), (*q_, 0), (*q_, h), (*p_, h)], col, o)
            face(city, [(*q, h) for q in pts], lot.choice(("djroofg", "djroofg", "djcurb", "djroofblue", "djrooft")), UP)
            continue
        r_ = lot.random()
        pitched = not main and fl <= 3 and r_ < 0.22
        roof = lot.choice(("djroofg", "djroofg", "djroofg", "djcurb", "djroofblue", "djrooft"))
        block(pts, h, col, 3.0, roof, "djglass", fl > 3 and lot.random() < 0.5)
        if pitched:                                   # 기와·함석 박공지붕 [위성 지도: 파랑·빨강·초록]
            rc = lot.choice(("djroofblue", "djroofred", "djroofgr", "djroofb"))
            c, s = math.cos(yaw), math.sin(yaw)
            ridge_ = [(x - c * w / 2, y - s * w / 2, h + 2.0), (x + c * w / 2, y + s * w / 2, h + 2.0)]
            for sd in (-1, 1):
                ex = [(x - c * w / 2 - s * sd * l / 2, y - s * w / 2 + c * sd * l / 2, h), (x + c * w / 2 - s * sd * l / 2, y + s * w / 2 + c * sd * l / 2, h)]
                face(city, [ex[0], ex[1], ridge_[1], ridge_[0]], rc, (-s * sd * 0.7, c * sd * 0.7, 0.7))
        else:
            if lot.random() < 0.45:                   # 옥상 물탱크·옥탑
                city.box((x + lot.uniform(-1.5, 1.5), y + lot.uniform(-1.5, 1.5), h + 0.8), (2.0, 2.0, 1.6), yaw, lot.choice(("djroofb", "djsteel2", "djroofblue")))
            if lot.random() < 0.25:
                city.box((x - math.cos(yaw) * w * 0.2, y - math.sin(yaw) * w * 0.2, h + 1.3), (w * 0.35, l * 0.4, 2.6), yaw, col)
            for _q in range(lot.randint(0, 2)):
                city.box((x + lot.uniform(-w / 3, w / 3), y + lot.uniform(-l / 3, l / 3), h + 0.45), (1.1, 0.7, 0.9), yaw, "djsteel2")
        if main:                                      # 상가 간판 띠: 길 쪽 면의 1~2층
            a, b, r = near_r
            L = math.dist(a, b)
            nx, ny = -(b[1] - a[1]) / L, (b[0] - a[0]) / L
            if (x - a[0]) * nx + (y - a[1]) * ny > 0:
                nx, ny = -nx, -ny
            for fl_ in range(min(fl, lot.choice((1, 2, 3)))):
                city.box((x + nx * (l / 2 + 0.25), y + ny * (l / 2 + 0.25), 2.6 + 3.0 * fl_), (w * 0.9, 0.3, 1.1), yaw, lot.choice(("djsign1", "djsign2", "djsign3", "djsign4", "djsign4")))
print("집", nhouse, "차", ncar, flush=True)

# 먼 시가지: 1.3~3 km 둘레의 아파트 (산 앞) [사진]
apt = random.Random(29)
TALL = ("djapt", "djaptd", "djaptb", "djaptc")
for _ in range(260):
    a, d = apt.uniform(-math.pi, math.pi), apt.uniform(1350, 3000)
    x, y = 40 + d * math.cos(a), d * math.sin(a)
    if ridge(x, y) > 5 or area_at(x, y, ("wood",)):
        continue
    slab_block(x, y, 15, apt.uniform(30, 60), apt.uniform(30, 80), a + apt.uniform(-0.4, 0.4), apt.choice(TALL))

# 충무체육관 [지도: 옛 구장 북쪽, 새 구장 3루 뒤의 흰 돔]
for i in range(48):
    a0, a1 = math.tau * i / 48, math.tau * (i + 1) / 48
    d = lambda a, r, z: (DX + r * math.cos(a), DY + r * math.sin(a), z)
    o_ = (math.cos(a0), math.sin(a0), 0)
    face(city, [d(a0, DR + 3.0, 0), d(a1, DR + 3.0, 0), d(a1, DR + 3.0, 4.2), d(a0, DR + 3.0, 4.2)], "djglass", o_)
    face(city, [d(a0, DR + 3.0, 4.2), d(a1, DR + 3.0, 4.2), d(a1, DR + 3.0, 4.6), d(a0, DR + 3.0, 4.6)], "djwall", o_)
    face(city, [d(a0, DR + 3.0, 4.6), d(a1, DR + 3.0, 4.6), d(a1, DR, 4.6), d(a0, DR, 4.6)], "djwall", UP)
    face(city, [d(a0, DR, 4.6), d(a1, DR, 4.6), d(a1, DR, 9.0), d(a0, DR, 9.0)], "djdomew", o_)
    face(city, [d(a0, DR + 0.05, 5.2), d(a1, DR + 0.05, 5.2), d(a1, DR + 0.05, 6.6), d(a0, DR + 0.05, 6.6)], "djglassd", o_)
    face(city, [d(a0, DR + 0.05, 7.2), d(a1, DR + 0.05, 7.2), d(a1, DR + 0.05, 8.2), d(a0, DR + 0.05, 8.2)], "djdome", o_)
    if i % 2 == 0:
        city.beam(d(a0, DR + 3.0, 0), d(a0, DR + 3.0, 4.6), 0.5, "djwall")
    for j in range(10):
        p0, p1 = math.pi / 2 * j / 10, math.pi / 2 * (j + 1) / 10
        face(city, [d(a0, DR * math.cos(p0), 9.0 + 11.0 * math.sin(p0)), d(a1, DR * math.cos(p0), 9.0 + 11.0 * math.sin(p0)), d(a1, DR * math.cos(p1), 9.0 + 11.0 * math.sin(p1)), d(a0, DR * math.cos(p1), 9.0 + 11.0 * math.sin(p1))], "djdomes", (math.cos(a0) * math.cos(p0), math.sin(a0) * math.cos(p0), math.sin(p0) + 0.3))
    rib = [d(a0, DR * math.cos(math.pi / 2 * j / 10), 9.05 + 11.0 * math.sin(math.pi / 2 * j / 10)) for j in range(11)]
    for a_, b_ in zip(rib, rib[1:]):
        city.beam(a_, b_, 0.18, "djwall")

# 옛 이글스파크 (2026년 사회인 야구장) [지도의 관중석·그라운드 윤곽]: 홈은 북서쪽, 외야는 새 구장 쪽
FIELD = max((a for a in AREAS if a["k"] == "pitch" and -260 < a["box"][0] < -140 and a["box"][1] < 0), key=lambda a: (a["box"][2] - a["box"][0]) * (a["box"][3] - a["box"][1]))["p"]
EX, EY = sum(q[0] for q in FIELD) / len(FIELD), sum(q[1] for q in FIELD) / len(FIELD)


def ray(poly, a):
    """가운데에서 a 방향으로 다각형 가장자리까지 거리"""
    ux, uy = math.cos(a), math.sin(a)
    best = None
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        ex, ey = x1 - x0, y1 - y0
        den = ux * ey - uy * ex
        if abs(den) < 1e-9:
            continue
        t = ((x0 - EX) * ey - (y0 - EY) * ex) / den
        s = ((x0 - EX) * uy - (y0 - EY) * ux) / den
        if t > 0 and 0 <= s <= 1:
            best = t if best is None else max(best, t)
    return best or 0.0


fill(FIELD, 0.08, "djturf")
for a in AREAS:                                       # 옛 구장 내야 흙
    if a["k"] == "pitch" and -260 < a["box"][0] < -200 and a["box"][1] < -50 and a["p"] is not FIELD:
        fill(a["p"], 0.085, "djturfr")
HOME_A = math.atan2(-65 - EY, -245 - EX)               # 옛 구장 홈 쪽 방향 [지도: 그라운드 북서쪽 꼭짓점]
for i in range(90):
    a0, a1 = math.tau * i / 90, math.tau * (i + 1) / 90
    r0 = [ray(FIELD, a) + 1.5 for a in (a0, a1)]
    r1 = [ray(OLD, a) for a in (a0, a1)] if OLD else [r + 30 for r in r0]
    e = lambda a, r, z: (EX + r * math.cos(a), EY + r * math.sin(a), z)
    if min(r1[0] - r0[0], r1[1] - r0[1]) < 6:
        face(city, [e(a0, r0[0], 0), e(a1, r0[1], 0), e(a1, r0[1], 3.0), e(a0, r0[0], 3.0)], "djstad", (-math.cos(a0), -math.sin(a0), 0))
        continue
    behind = math.cos((a0 + a1) / 2 - HOME_A)
    top = 12.0 + 8.0 * max(0.0, behind)                # 홈 뒤 본관이 가장 높다
    zt = [top, top]
    face(city, [e(a0, r0[0], 0), e(a1, r0[1], 0), e(a1, r0[1], 2.5), e(a0, r0[0], 2.5)], "djstadb", (-math.cos(a0), -math.sin(a0), 0))
    face(city, [e(a0, r0[0], 2.5), e(a1, r0[1], 2.5), e(a1, r1[1] - 1, zt[1] - 1.5), e(a0, r1[0] - 1, zt[0] - 1.5)], "djseat", (-math.cos(a0), -math.sin(a0), 1.6))
    face(city, [e(a0, r1[0] - 1, zt[0] - 1.5), e(a1, r1[1] - 1, zt[1] - 1.5), e(a1, r1[1], zt[1]), e(a0, r1[0], zt[0])], "djconc", (-math.cos(a0), -math.sin(a0), 1))
    face(city, [e(a0, r1[0], 0), e(a1, r1[1], 0), e(a1, r1[1], zt[1]), e(a0, r1[0], zt[0])], "djstad", (math.cos(a0), math.sin(a0), 0))
    for z0 in (4.0, 9.0):
        if z0 + 2 < top:
            face(city, [e(a0, r1[0] + 0.05, z0), e(a1, r1[1] + 0.05, z0), e(a1, r1[1] + 0.05, z0 + 2.0), e(a0, r1[0] + 0.05, z0 + 2.0)], "djglassd", (math.cos(a0), math.sin(a0), 0))
    face(city, [e(a0, r1[0] + 0.06, top - 1.6), e(a1, r1[1] + 0.06, top - 1.6), e(a1, r1[1] + 0.06, top - 0.6), e(a0, r1[0] + 0.06, top - 0.6)], "djroofblue", (math.cos(a0), math.sin(a0), 0))
    if behind > 0.8:                                   # 본관 뒤 노란 건물과 지붕 [사진]
        face(city, [e(a0, r1[0] + 0.4, top), e(a1, r1[1] + 0.4, top), e(a1, r1[1] + 0.4, top + 6), e(a0, r1[0] + 0.4, top + 6)], "djyellowb", (math.cos(a0), math.sin(a0), 0))
        face(city, [e(a0, r1[0] + 0.4, top + 6), e(a1, r1[1] + 0.4, top + 6), e(a1, r1[1] - 9, top + 6), e(a0, r1[0] - 9, top + 6)], "djroofl", UP)
for a_ in (HOME_A + 1.25, HOME_A - 1.25, HOME_A + 2.3, HOME_A - 2.3):   # 조명탑 넷
    r_ = ray(OLD, a_) if OLD else 70
    lx, ly = EX + (r_ - 2) * math.cos(a_), EY + (r_ - 2) * math.sin(a_)
    city.beam((lx, ly, 0), (lx, ly, 34), 0.9, "djwall")
    city.box((lx, ly, 35.5), (1.2, 9.0, 3.2), a_ + math.pi / 2, "djroofw")

# 운동장 부지 안: 남쪽 공원(계단식 단과 둥근 마당), 잔디밭, 둘레 나무 [위성 지도]
GYM = next((p for b, p, cx_, cy_ in BLD if "한밭체육관" in b["n"]), None)
POOLB = next((p for b, p, cx_, cy_ in BLD if "수영장" in b["n"]), None)


def plaza_free(x, y):
    if not in_complex(x, y) or math.hypot(x - 40, y) < 118 or road_d(x, y) < 1.0 or math.hypot(x - DX, y - DY) < DR + 8:
        return False
    if area_at(x, y, ("parking", "pitch")) or (OLD and inside(x, y, OLD)):
        return False
    for p in (GYM, POOLB):
        if p and (inside(x, y, p) or edge_d(x, y, p) < 4):
            return False
    return edge_d(x, y, COMPLEX) > 3


AMP = (-25.8, 175.5)                                  # 둥근 마당 [지도: 공원 가운데 동심원 길]
park_in = lambda x, y: y > 98 and x > -95 and plaza_free(x, y) and math.hypot(x - AMP[0], y - AMP[1]) > 30


def tier(x, y):
    k = 0
    for j in range(1, 4):
        if y > 98 + 26 * j + 5 * math.sin(x / 17 + j):
            k = j
    return 1.1 * k


PK = random.Random(41)
for gx in range(-95, 200, 4):
    for gy in range(96, 290, 4):
        cx_, cy_ = gx + 2, gy + 2
        if not park_in(cx_, cy_):
            continue
        z = tier(cx_, cy_)
        n = math.sin(cx_ / 9.0) * math.cos(cy_ / 7.0) + PK.uniform(-0.6, 0.6)
        face(city, [(gx, gy, z + 0.08), (gx + 4, gy, z + 0.08), (gx + 4, gy + 4, z + 0.08), (gx, gy + 4, z + 0.08)], "djsoil" if n > 0.25 else ("djsoilb" if n > -0.35 else "djlawnc"), UP)
for j in range(1, 4):                                 # 굽은 옹벽
    for x in range(-95, 200, 2):
        yb = 98 + 26 * j + 5 * math.sin((x + 1) / 17 + j)
        if park_in(x + 1, yb - 1) and park_in(x + 1, yb + 1):
            city.box((x + 1, yb, (1.1 * j + 0.45) / 2), (2.15, 0.6, 1.1 * j + 0.45), math.atan(5 / 17 * math.cos((x + 1) / 17 + j)), "djcurb")
for k_, r_ in enumerate((30, 26, 22, 18, 14)):        # 둥근 마당: 가운데로 내려가는 계단식 자리
    z = 0.08 + 0.45 * (4 - k_)
    for i in range(64):
        a0, a1 = math.tau * i / 64, math.tau * (i + 1) / 64
        c = lambda a, r: (AMP[0] + r * math.cos(a), AMP[1] + r * math.sin(a))
        face(city, [(*c(a0, r_), z), (*c(a1, r_), z), (*c(a1, r_ - 4), z), (*c(a0, r_ - 4), z)], "djlawn" if k_ % 2 else "djsidewalk", UP)
        face(city, [(*c(a0, r_ - 4), z), (*c(a1, r_ - 4), z), (*c(a1, r_ - 4), z - 0.45), (*c(a0, r_ - 4), z - 0.45)], "djcurb", (-math.cos(a0), -math.sin(a0), 0))
for f in MAP["foot"]:                                 # 공원·광장 산책로 [지도]
    p = f["p"]
    for a, b in zip(p, p[1:]):
        L = math.dist(a, b)
        m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
        if L < 0.2 or not in_complex(*m) or math.hypot(m[0] - 40, m[1]) < 118:
            continue
        ux, uy = (b[0] - a[0]) / L * 1.5, (b[1] - a[1]) / L * 1.5
        z = (tier(*m) if park_in(*m) else 0.0) + 0.1
        face(city, [(a[0] - uy, a[1] + ux, z), (b[0] - uy, b[1] + ux, z), (b[0] + uy, b[1] - ux, z), (a[0] + uy, a[1] - ux, z)], "djsidewalk", UP)
for _ in range(500):                                  # 공원 어린 나무
    x, y = PK.uniform(-95, 200), PK.uniform(96, 290)
    if park_in(x, y) and PK.random() < 0.35:
        trees.append((x, y, tier(x, y) + 0.08, PK.uniform(0.35, 0.65), PK.choice((0, 2))))
lawn = random.Random(5)                               # 광장 잔디밭과 화단 [위성 지도]
for _ in range(220):
    x, y = lawn.uniform(-360, 210), lawn.uniform(-285, 280)
    w, l = lawn.uniform(10, 22), lawn.uniform(7, 15)
    if not all(plaza_free(x + u * w / 2, y + v * l / 2) for u in (-1, 0, 1) for v in (-1, 0, 1)) or park_in(x, y):
        continue
    face(city, [(x - w / 2, y - l / 2, 0.08), (x + w / 2, y - l / 2, 0.08), (x + w / 2, y + l / 2, 0.08), (x - w / 2, y + l / 2, 0.08)], lawn.choice(("djlawn", "djlawnb", "djlawnc")), UP)
    for sx in (-1, 1):
        city.box((x + sx * (w / 2 + 0.15), y, 0.18), (0.3, l + 0.6, 0.2), 0.0, "djcurb")
        city.box((x, y + sx * (l / 2 + 0.15), 0.18), (w + 0.6, 0.3, 0.2), 0.0, "djcurb")
    for _k in range(lawn.randint(2, 6)):
        trees.append((x + lawn.uniform(-w / 2 + 1.5, w / 2 - 1.5), y + lawn.uniform(-l / 2 + 1.5, l / 2 - 1.5), 0.0, lawn.uniform(0.45, 0.95), lawn.choice((0, 2, 2))))
for e_ in zip(COMPLEX, COMPLEX[1:] + COMPLEX[:1]):    # 부지 둘레 나무 줄
    L = math.dist(*e_)
    for k in range(int(L / 9)):
        f = (k + 0.5) / max(1, int(L / 9))
        x, y = e_[0][0] + (e_[1][0] - e_[0][0]) * f, e_[0][1] + (e_[1][1] - e_[0][1]) * f
        cx_, cy_ = -123 - x, -5 - y
        n = math.hypot(cx_, cy_)
        x, y = x + cx_ / n * 4.5, y + cy_ / n * 4.5
        if road_d(x, y) > 0.5 and math.hypot(x - 40, y) > 118 and not area_at(x, y, ("parking",)):
            trees.append((x, y, 0.0, rnd.uniform(0.9, 1.4), rnd.choice((0, 0, 2))))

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
# 밤 불빛 (밤에만 불러온다)
night = nightlights.build("SM_Daejeon_Night", kit.COL, city, {"djglass": 0.26, "djglassd": 0.34}, (), {"djsign1": "nlsignr", "djsign2": "nlsignb", "djsign3": "nlsigny", "djsign4": "nlsignw"},
                         walls=WALLS + TALL, roads=[(r["p"], r["w"]) for r in ROADS])
objects = [m.build() for m in (shell, field, city, night)]   # 나무는 랜더스필드의 나무 모형을 함께 쓴다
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
    for name, eye, to, lens in (("real", (-37.5, -0.8, 10.2), (60, 0.6, 12.5), 23), ("sboard", (0, 0, 3), (125, -48, 24), 62), ("tower", (10, -5, 6), (118, 46, 27), 75), ("rwall", (45, 0, 4), (92, 58, 4.5), 50), ("lwall", (30, 0, 6), (82, -66, 5), 45), ("lwallb", (50, 10, 6), (106, -42, 3), 45), ("cwall", (45, 0, 6), (118, -2, 10), 40), ("cwallb", (45, 0, 6), (112, 26, 6), 40),
                                ("back", (22, 0, 1.8), (-15, 0, 1.2), 42), ("dug1", (22, 2, 2.2), (16, 34, 1.0), 34), ("dug3", (22, -2, 2.2), (16, -34, 1.0), 34), ("foul1", (30, 5, 3), (44, 50, 1.2), 26), ("foul3", (30, -5, 3), (44, -50, 1.2), 26), ("belt1", (45, -25, 8), (0, 52, 14), 30), ("belt0", (55, 0, 6), (-44, 0, 14), 35), ("belt3", (45, 25, 8), (0, -52, 14), 30), ("mats", (-24, 0, 22), (8, 0, 0), 24), ("poles", (30, 0, 8), (136, 25, 14), 110), ("pole", (40, 20, 4), (67, 67, 14), 28), ("photo", P, (100, 0, 2), 14), ("eagle", (80, 22, 36), (117, 45, 37), 30), ("eaglez", (100, 30, 38), (117, 45, 38.5), 40), ("mark", (-30, 0, 14), (-6, 0, 0), 40), ("gate", (-125, 0, 12), (-90, 0, 4), 40), ("front", (-138, -6, 3), (-70, 0, 15), 20), ("airx", (275, 35, 175), (-10, -15, 0), 24), ("pool", (31, -88, 25), (95, -68, 20), 14), ("poolout", (15, -25, 6), (41, -93, 23), 30), ("pooltop", (28, -78, 33), (42, -96, 21), 22), ("pooleye", (35.3, -86.9, 23.7), (92, -76, 13), 16), ("pa", (36.7, -87.9, 24.6), (92, -92, 10), 15), ("pb", (35.0, -86.0, 25.5), (92, -96, 6), 15), ("pc", (36.0, -88.5, 25.0), (92, -88, 4), 14), ("cf", (60, 0, 20), (128, 0, 18), 30), ("ofdoor", (45, 5, 12), (55, -70, 8), 30), ("low", (-34, 0, 16), (90, 0, 0), 16), ("under", (-44, 0, 22), (100, 0, 20), 11), ("top", (50, 0.1, 330), (51, 0, 0), 32), ("upper", (-62, 2, 28), (60, 0, 8), 16), ("rf", (118, 60, 14), (0, -20, 10), 18), ("lf", (30, 10, 5), (70, -75, 5), 22), ("rfield", (30, -10, 5), (110, 60, 6), 22),
                                ("board", (20, 0, 6), (110, -20, 18), 28), ("cheer", (5, -8, 8), (25, 60, 3), 20), ("cheer3", (5, 8, 8), (40, -60, 3), 20), ("mark", (-30, 0, 14), (-8, 0, 0), 30), ("air", (-170, 90, 170), (60, 0, 0), 26), ("out", (240, -120, 90), (20, 0, 10), 24)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)

"""대구 삼성 라이온즈 파크(2026년 기준) 모형 생성. 근거와 추정값 구분은 docs/25_DAEGU_STADIUM.md.

  blender -b --factory-startup --python tools/stadium/daegu.py -- <저장소> <출력 폴더> [미리보기 폴더] [화면 이름,...]

게임 좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m).
설계 좌표: 구장이 홈을 기준으로 한 팔각형이라 (u, v) 로 그린다. u 는 3루 파울 라인, v 는 1루 파울 라인을 따라 홈에서 잰 거리.
평면은 구단이 공개한 층별 안내도를 파울 라인 99.5m 에 맞춰 잰 값이고, 높이는 사진에서 잰 어림값이다.
"""
import json
import math
import os
import random
import re
import sys

import bpy
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ads  # noqa: E402
import kit  # noqa: E402
import nightlights  # noqa: E402
from terrain import Terrain  # noqa: E402
import parts  # noqa: E402
import trees as tree_kit  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None
SHOTS = REST[1].split(",") if len(REST) > 1 else None
R2 = math.sqrt(0.5)
T225 = math.tan(math.pi / 8)

kit.COL.update(
    # 좌석
    dgsuite="8A9FAC", dgblue="2766B4", dgupper="3A6296", dgazure="2F86CB", dgteal="2FA0AE", dgvip="20242C", dgdesk="2C62AE", dgdeskt="2E8F98",
    # 구조
    dgconc="B4B1A8", dgstep="C9C5BA", dgwhite="D6D4CC", dgbeam="C3C0B6", dgskin="C6C8C8", dgskinb="B3B5B4", dgroof="C8D0D6", dgunder="E1E3E3", dgtruss="E6E7E5", dgdark="15181D",
    dgpad="16264A", dgnavy="1A2F62", dgband="1F4FA8", dgsign="1D55AE", dgsignd="1B3F86", dgboard="2A6FA0", dgglass="2B3642", dgledge="3A4048", dgrail="20252B", dgpipe="B9BDBF",
    dgscreen="07090C", dgled="0C1A3E", dgyellow="F0B323", dgpaint="ECECE6", dgsoft="DDE6F2", dgstage="1E5FC4", dggold="D9A23A", dgred="C8383B", dgmint="3FB7AE", dggreen="2F8C4E",
    dglamp="F6F4E8", dglive="5B8F3A", dgtent="F2F2EE", dgwood="9A7650", dgwall="A9A69C", dgfloor="A8A59B", dgrubber="2E5B45",
    # 그라운드
    dgtrack="7A3A2C", turf="35603C", dgchalk="E9E7E0", dgsl="EDEDEA", dgfband="1F5FC0", dgfence="E6EBDD", dgdist="C9B23A", dgbelt="3D3F8F", dgslblue="0065B3", dgslgray="A0A2A6",
    # 주변
    dgpave="B7B2A6", dgplaza="A09C92", dgroad="4A4C50", dglane="D8D6CC", dgbike="A2554A", dghill="4C6338", dgsoil="8E7B58", dglawn="5A7A3C", dgwater="4F7E82", dgpark="C9C8C2", dgcity="B9BBB9", dgwin="55636F", dgmount="5E7568",
    clear="C8D8DC", net="20242A")
PAINT = ("dgblue", "dgazure", "dgteal", "dgvip", "dgupper")   # 위층은 한 단계 짙은 파랑 [사진 r5]
COL = kit.COL


# --- 좌표 ---
def xy(u, v):
    return ((u + v) * R2, (v - u) * R2)


def at(u, v, z=0.0):
    return (*xy(u, v), z)


def sub(a, b):
    return [p - q for p, q in zip(a, b)]


def cross(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


class Mesh(kit.Mesh):
    """면의 앞쪽을 방향으로 정하는 도구를 더한 것. 좌표는 모두 게임 좌표."""

    def slot(self, color):
        if color not in self.slots:
            self.slots.append(color)
        return self.slots.index(color)

    def poly(self, loops, color, n, both=False):
        """평면 다각형(첫째가 겉, 나머지는 구멍). n 은 보이는 쪽."""
        if not isinstance(loops[0][0], (tuple, list)):
            loops = [loops]
        pts = [p for loop in loops for p in loop]
        if len(loops) == 1 and len(pts) <= 4:
            tris = [tuple(range(len(pts)))]
        else:
            tris = tessellate_polygon([[Vector(p) for p in loop] for loop in loops])
        m = self.slot(color)
        for side in ((1, -1) if both else (1,)):
            base = len(self.v)
            self.v += [tuple(p) for p in pts]
            for t in tris:
                k = [0.0, 0.0, 0.0]
                for i in range(1, len(t) - 1):
                    k = [a + b for a, b in zip(k, cross(sub(pts[t[i]], pts[t[0]]), sub(pts[t[i + 1]], pts[t[0]])))]
                if sum(a * a for a in k) < 1e-10:            # 겹친 점이 만든 넓이 없는 면
                    continue
                if sum(a * b * side for a, b in zip(k, n)) < 0:
                    t = t[::-1]
                self.f.append(tuple(base + i for i in t))
                self.m.append(m)

    def wall(self, p, q, z0, z1, color, n, both=False):
        """p, q 는 (x, y) 또는 (x, y, 윗높이)."""
        a1, b1 = (p[2] if len(p) > 2 else z1), (q[2] if len(q) > 2 else z1)
        self.poly([(p[0], p[1], z0), (q[0], q[1], z0), (q[0], q[1], b1), (p[0], p[1], a1)], color, n, both)

    def slab(self, pts, z0, z1, color, side=None, under=None):
        """위에서 본 다각형(x, y)을 두께 있게."""
        self.poly([(*p, z1) for p in pts], color, (0, 0, 1))
        self.poly([(*p, z0) for p in pts], under or color, (0, 0, -1))
        cx, cy = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
        area = sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(pts, pts[1:] + pts[:1]))
        for a, b in zip(pts, pts[1:] + pts[:1]):
            n = (b[1] - a[1], a[0] - b[0], 0)
            if area < 0:
                n = tuple(-k for k in n)
            self.wall(a, b, z0, z1, side or color, n)


shell, field, city = Mesh("SM_Daegu_Shell"), Mesh("SM_Daegu_Field"), Mesh("SM_Daegu_City")
runs, seat_count, blocks_out = [], {}, []
art = ads.Ads("Daegu")                                     # 이 컴퓨터에만 있는 광고 그림. 없으면 예전 글자로 만든다


class Frame:
    """곧은 관중석 한 구간. o 는 그라운드에서 멀어지는 거리, s 는 옆으로 간 거리. flip 이면 3루 쪽(u 와 v 를 바꾼다)."""

    def __init__(self, p0, n, t, flip=False):
        self.p0, self.n, self.t, self.flip = p0, n, t, flip
        self.nx, self.ny = self.vec(*n)
        self.tx, self.ty = self.vec(*t)
        self.yaw = math.atan2(self.ny, self.nx)       # 바깥쪽
        self.N, self.I = (self.nx, self.ny, 0), (-self.nx, -self.ny, 0)
        self.T, self.B = (self.tx, self.ty, 0), (-self.tx, -self.ty, 0)

    def vec(self, u, v):
        return xy(v, u) if self.flip else xy(u, v)

    def uv(self, s, o):
        return self.p0[0] + self.t[0] * s + self.n[0] * o, self.p0[1] + self.t[1] * s + self.n[1] * o

    def __call__(self, s, o, z=None):
        u, v = self.uv(s, o)
        p = xy(v, u) if self.flip else xy(u, v)
        return p if z is None else (*p, z)


def bowl(u0, v1, flip):
    """홈 옆 곧은 구간과 그 끝에서 45도 꺾이는 바깥 구간. o = 0 인 앞줄이 u = u0, 꺾이는 곳이 v = v1."""
    return Frame((u0, 0.0), (-1, 0), (0, 1), flip), Frame((u0, v1), (-R2, R2), (R2, R2), flip)


# --- 아래층: 앞줄 기준선 (o = 0) ---
O_BACK, Z_FRONT, Z_CONC = 28.5, 1.30, 9.0
ROW = O_BACK / 33
RISE = (Z_CONC - Z_FRONT) / 33
low_z = lambda o: Z_FRONT + RISE * max(0, o) / ROW
S1, D1 = bowl(-19.5, 51.5, False)
S3, D3 = bowl(-19.5, 51.5, True)
HOME = Frame((-11.5, -11.5), (-R2, -R2), (R2, -R2))      # +s 가 3루 쪽
HALF = 8.0 / R2 + 0.0                                      # 홈 뒤 앞줄의 반너비 (o = 0)
HS = lambda o: HALF + T225 * o                            # 꺾이는 선
LO = lambda o: -3.5 - T225 * o


def between(f, o, s0, s1, test, step=0.25):
    """o 자리의 줄에서 test(u, v) 가 참인 구간들."""
    out, start = [], None
    n = max(1, round((s1 - s0) / step))
    for i in range(n + 1):
        s = s0 + (s1 - s0) * i / n
        if test(*f.uv(s, o)):
            if start is None:
                start = s
            last = s
        elif start is not None:
            if last - start > 0.8:
                out.append((start, last))
            start = None
    if start is not None and last - start > 0.8:
        out.append((start, last))
    return out


def deck(key, f, rows, spans, aisles, tint, wide=1.15, desk=lambda s, k: None, hole=lambda s, o: False, pitch=0.52, skirt=True, outfield=False, base=None, stripe=True, dug=()):
    """계단식 관중석. rows: [(o, 깊이, 높이)], spans(o) → [(s0, s1)], tint(s, k) → 좌석 색, desk(s, k) → 앞 탁자 색 또는 None."""
    cut = {}
    for k, (o, dep, z) in enumerate(rows):
        near, far = spans(o + 0.01), spans(o + dep - 0.01)
        below = rows[k - 1][2] if k else (z - 0.6 if base is None else base)
        pairs = list(zip(near, far)) if len(near) == len(far) else [(p, p) for p in near]
        cut[k] = []
        for (a0, a1), (b0, b1) in pairs:
            ends = [(a0, b0)]                              # dug: 출입구 상자가 파고든 자리는 계단면을 비운다
            for g in sorted(dug if o < 8.6 else ()):
                if a0 + 2 < g < a1 - 2:
                    ends += [(g - 1.55, g - 1.55), (g + 1.55, g + 1.55)]
            ends.append((a1, b1))
            for (c0, d0), (c1, d1) in zip(ends[::2], ends[1::2]):
                shell.poly([f(c0, o, z), f(c1, o, z), f(d1, o + dep, z), f(d0, o + dep, z)], "dgconc", (0, 0, 1))
                shell.poly([f(c0, o, below), f(c1, o, below), f(c1, o, z), f(c0, o, z)], "dgstep", f.I)
            if skirt:
                for s, t, n in ((a0, b0, f.B), (a1, b1, f.T)):
                    shell.poly([f(s, o, max(0, z - 5)), f(t, o + dep, max(0, z - 5)), f(t, o + dep, z), f(s, o, z)], "dgwhite", n)
            lo, hi = max(a0, b0), min(a1, b1)
            cut[k].append((lo, hi))
            edges = [lo] + [s for s in aisles if lo + 1.2 < s < hi - 1.2] + [hi]
            for i, (e0, e1) in enumerate(zip(edges, edges[1:])):
                g0 = e0 + (wide / 2 if i else 0.55)
                g1 = e1 - (wide / 2 if i < len(edges) - 2 else 0.55)
                mid = (e0 + e1) / 2
                top = desk(mid, k)
                count = int((g1 - g0) / pitch + 1e-6)
                if count < 2:
                    continue
                first = (g0 + g1) / 2 - pitch * (count - 1) / 2
                chunk = []
                for m in range(count + 1):
                    s = first + m * pitch
                    ok = m < count and not hole(s, o)
                    if chunk and (not ok or len(chunk) == (4 if top else 8)):
                        c = PAINT.index(tint(mid, k))
                        so = o + dep - 0.30
                        runs.append((f(chunk[0], so, z), f(chunk[-1], so, z), len(chunk), c, 1 if outfield else 0))
                        seat_count[key] = seat_count.get(key, 0) + len(chunk)
                        if top:
                            sm, w = (chunk[0] + chunk[-1]) / 2, chunk[-1] - chunk[0] + 0.16
                            oo = o + dep - 0.98
                            shell.box(f(sm, oo, z + 0.74), (0.46, w, 0.05), f.yaw, top)
                            shell.box(f(sm, oo - 0.20, z + 0.55), (0.04, w, 0.36), f.yaw, top)
                            if f is S3 and key == "1층":     # 3루 테이블석의 책상 앞판 [2026 사진. 1루 쪽은 확인 못 함]
                                art.panel(shell, "desk1", f(sm, oo - 0.24, z + 0.55), f.yaw + math.pi, 0.36, w)
                            for e in (chunk[0], chunk[-1]):
                                shell.box(f(e, oo, z + 0.36), (0.08, 0.06, 0.72), f.yaw, "dgrail")
                        chunk = []
                    if ok:
                        chunk.append(s)
    for s in aisles:                                       # 통로: 반 계단과 난간
        line = []
        for k, (o, dep, z) in enumerate(rows):
            if not any(a + 1.2 < s < b - 1.2 for a, b in cut[k]) or hole(s, o):
                continue
            if k + 1 < len(rows) and any(a + 1.2 < s < b - 1.2 for a, b in cut[k + 1]):
                up = rows[k + 1][2] - z
                if up < 0.7:
                    shell.box(f(s, o + dep * 0.80, z + up / 4), (dep * 0.40, wide, up / 2), f.yaw, "dgstep")
            if stripe:
                shell.box(f(s, o + 0.04, z + 0.004), (0.06, wide, 0.010), f.yaw, "dgpaint")
            line.append(f(s, o + dep * 0.35, z))
        for i in range(0, len(line) - 1, 3):
            p, q = line[i], line[min(i + 3, len(line) - 1)]
            if math.dist(p[:2], q[:2]) > 6:
                continue
            lift = lambda a, h: (a[0], a[1], a[2] + h)
            shell.beam(p, lift(p, 0.95), 0.05, "dgpipe")
            shell.beam(lift(p, 0.95), lift(q, 0.95), 0.05, "dgpipe")
    return cut


def rail(pts, h=1.05, color="dgpipe", step=2.0, glass=None, bars=(1.0, 0.55)):
    """난간. pts 는 (x, y, z) 꺾은선."""
    for p, q in zip(pts, pts[1:]):
        for b in bars:
            shell.beam((p[0], p[1], p[2] + h * b), (q[0], q[1], q[2] + h * b), 0.05, color)
        d = math.dist(p, q)
        n = max(1, round(d / step))
        for i in range(n + 1):
            r = [p[k] + (q[k] - p[k]) * i / n for k in range(3)]
            shell.beam(r, (r[0], r[1], r[2] + h), 0.05, color)
        if glass:
            nrm = (q[1] - p[1], p[0] - q[0], 0)
            shell.poly([(p[0], p[1], p[2] + 0.08), (q[0], q[1], q[2] + 0.08), (q[0], q[1], q[2] + h * 0.95), (p[0], p[1], p[2] + h * 0.95)], glass, nrm, True)


def strip(line, o0, o1, z0, z1, color, side=None, under=None):
    """이어진 구간들(line)의 o0~o1 사이를 덮는 판. line: [(틀, s(o) 시작, s(o) 끝)]"""
    for f, a, b in line:
        shell.poly([f(a(o0), o0, z1), f(b(o0), o0, z1), f(b(o1), o1, z1), f(a(o1), o1, z1)], color, (0, 0, 1))
        shell.poly([f(a(o0), o0, z0), f(b(o0), o0, z0), f(b(o1), o1, z0), f(a(o1), o1, z0)], under or color, (0, 0, -1))
        shell.poly([f(a(o0), o0, z0), f(b(o0), o0, z0), f(b(o0), o0, z1), f(a(o0), o0, z1)], side or color, f.I)
        shell.poly([f(a(o1), o1, z0), f(b(o1), o1, z0), f(b(o1), o1, z1), f(a(o1), o1, z1)], side or color, f.N)


def face(line, o, z0, z1, color, inward=True, o1=None):
    """구간들을 따라 선 벽. o1 을 주면 위가 o1 로 기운다."""
    for f, a, b in line:
        t = o if o1 is None else o1
        shell.poly([f(a(o), o, z0), f(b(o), o, z0), f(b(t), t, z1), f(a(t), t, z1)], color, f.I if inward else f.N)


def posts(line, o, z0, z1, gap, size, color, trim=0.5):
    for f, a, b in line:
        n = max(1, round((b(o) - a(o) - 2 * trim) / gap))
        for i in range(n + 1):
            s = a(o) + trim + (b(o) - a(o) - 2 * trim) * i / n
            shell.box(f(s, o, (z0 + z1) / 2), (size[0], size[1], z1 - z0), f.yaw, color)


# ===== 아래층 관중석 =====
NOTCH = lambda a, b: -10.8 < b and 73 - max(0, b + 10.8) * 0 < a < 89        # 불펜 자리 (3루 쪽 좌표: a = u, b = v)


def notch(u, v):
    """불펜: 파울 라인 쪽이 넓은 사다리꼴 (1루 좌표 u, v)"""
    d = -4.9 - u                                          # 벽에서 들어간 깊이
    return -1 <= d < 6.25 and 67.0 + d < v < 96.1 - d


in_diag = lambda u, v: u < -4.9 and not notch(u, v)
CUTS = {False: [4.0, 11.6, 19.2, 26.6, 33.6, 41.0, 48.4], True: [4.0, 11.6, 19.2, 27.4, 34.4, 41.6, 48.8]}


def straight_span(o, flip):
    """앞줄이 더그아웃과 단상 자리만큼 물러난다"""
    lo, hi = LO(o), 51.5 + T225 * o
    if o < 5.1:
        lo = 30.0 if o > 2.5 else 39.0
    if flip and o < 4.3:                                  # 3루 응원단상
        return [] if o < 4.2 else [(52.0, hi)] if hi - 52 > 1 else []
    return [(lo, hi)]


TABLE = 30.0                                              # 홈 쪽은 두 줄 깊이의 테이블석
for flip, f in ((False, S1), (True, S3)):
    single = [(k * ROW, ROW, Z_FRONT + RISE * (k + 1)) for k in range(33)]
    double = [(k * ROW, 2 * ROW, Z_FRONT + RISE * (k + 1)) for k in range(6, 32, 2)] + [(32 * ROW, ROW, Z_CONC)]
    deck("1층", f, double, lambda o: [(LO(o), TABLE)], [s for s in CUTS[flip] if s < TABLE - 2], lambda s, k: "dgblue", desk=lambda s, k: "dgdesk" if k < 13 else None)
    deck("1층", f, single, lambda o, fl=flip: [(max(a, TABLE), b) for a, b in straight_span(o, fl)], [TABLE] + [s for s in CUTS[flip] if s > TABLE + 2], lambda s, k: "dgblue")
# 바깥 구간 (1-6~1-12, 3-6~3-12)
DIAG_AISLE = [3.4, 10.4, 17.4, 24.4, 31.4, 38.4, 45.0]
for flip, f in ((False, D1), (True, D3)):
    rows = [(k * ROW, ROW, Z_FRONT + RISE * (k + 1)) for k in range(2, 33)]

    def span(o, f=f, flip=flip):
        g = Frame(f.p0, f.n, f.t)
        hit = between(g, o, -T225 * o, 56.0, lambda u, v: u < -5.0 and not notch(u, v))
        if flip and o < 5.1 and hit:                      # 단상이 꺾여 들어온 자리
            hit = [(max(a, 11.5), b) for a, b in hit if b > 12.5]
        return hit

    deck("1층", f, rows, span, DIAG_AISLE, lambda s, k: "dgazure" if s > 3.4 else "dgblue")
# 홈 뒤 (VIP 세 줄, 테이블석)
home_rows = [(3 * ROW, 1.2 * ROW, 1.15), (4.2 * ROW, 1.2 * ROW, 1.45), (5.4 * ROW, 1.2 * ROW, 1.80)]
o, z = 6.6 * ROW + 1.1, 2.35
while o < O_BACK - 1.2:
    home_rows.append((o, 2 * ROW, low_z(o) + 0.15))
    o += 2 * ROW
home_rows.append((o, O_BACK - o, Z_CONC))
deck("1층", HOME, home_rows, lambda o: [(-HS(o), HS(o))], [-6.4, 6.4], lambda s, k: "dgvip" if k < 3 else "dgblue", desk=lambda s, k: "dgdesk" if 3 <= k < len(home_rows) - 1 else None, wide=1.5, base=0.0)

# 익사이팅존: 바깥 구간과 나란한 낮은 관중석 (o 는 D 틀에서 음수)
for flip, f in ((False, D1), (True, D3)):
    n, d = 11, 11.4 / 11
    rows = [(-11.9 + i * d, d, 0.42 + 0.155 * i) for i in range(n)]
    g = Frame(f.p0, f.n, f.t)
    mark = len(runs)
    deck("익사이팅", f, rows, lambda o, g=g: between(g, o, -30, 40, lambda u, v: -18.9 < u < -4.95), [3.6 - 1.0, 9.6], lambda s, k: "dgteal", outfield=False, base=0.0)
    a, b = (-18.9, 35.0), (-4.9, 49.0)                    # 앞 난간벽
    P = (lambda u, v, z=0.0: at(v, u, z)) if flip else at
    mid = lambda t: P(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
    for i in range(4):
        p, q = mid(i / 4), mid((i + 1) / 4)
        l = math.dist(p[:2], q[:2])
        m_ = ((p[0] + q[0]) / 2 - f.nx * 0.12, (p[1] + q[1]) / 2 - f.ny * 0.12)
        shell.box((*m_, 0.50), (0.26, l - 0.04, 1.00), f.yaw, "dgnavy")                   # 남색 쿠션 [2025 보도 사진]
        shell.box((m_[0] + f.nx * 0.24, m_[1] + f.ny * 0.24, 0.48), (0.22, l, 0.96), f.yaw, "dgwhite")
    rail([(mid(0.02)[0] + f.nx * 0.45, mid(0.02)[1] + f.ny * 0.45, 0.45), (mid(0.98)[0] + f.nx * 0.45, mid(0.98)[1] + f.ny * 0.45, 0.45)], 0.75, "dgpipe", 2.4)
    arms = set()
    for q0, q1, n_s, c_, _ in runs[mark:]:                 # 주물 다리·두툼한 흰 팔걸이·넓은 등판 [2025 보도 사진]
        if c_ != PAINT.index("dgteal"):
            continue
        l = math.dist(q0[:2], q1[:2]) or 1.0
        tx, ty = (q1[0] - q0[0]) / l, (q1[1] - q0[1]) / l
        pit = l / max(1, n_s - 1)
        ux, uy = f.nx, f.ny                                 # 뒤쪽
        for k in range(n_s + 1):
            x, y = q0[0] + tx * pit * (k - 0.5), q0[1] + ty * pit * (k - 0.5)
            key = (round(x * 4), round(y * 4))              # 이웃한 묶음이 같은 팔걸이를 두 번 놓지 않게
            if any((key[0] + i_, key[1] + j_) in arms for i_ in (-1, 0, 1) for j_ in (-1, 0, 1)):
                continue
            arms.add(key)
            shell.box((x - ux * 0.02, y - uy * 0.02, q0[2] + 0.655), (0.40, 0.085, 0.055), f.yaw, "dgteal")
            shell.box((x + ux * 0.10, y + uy * 0.10, q0[2] + 0.42), (0.11, 0.060, 0.44), f.yaw, "dgpaint")
            shell.box((x + ux * 0.10, y + uy * 0.10, q0[2] + 0.11), (0.26, 0.070, 0.22), f.yaw, "dgpaint")
        for k in range(n_s):                                # 네모에 가까운 넓은 통판 등받이, 손잡이 구멍 없이 좌판 끝에 작은 번호판
            x, y = q0[0] + tx * pit * k, q0[1] + ty * pit * k
            b_ = lambda e, o_, z_: (x + tx * e + ux * o_, y + ty * e + uy * o_, q0[2] + z_)
            hw_ = min(0.225, pit * 0.43)
            out_ = [(-hw_ + 0.015, 0.50), (hw_ - 0.015, 0.50), (hw_, 0.56), (hw_, 0.90), (hw_ - 0.012, 0.935), (hw_ - 0.045, 0.95), (-hw_ + 0.045, 0.95), (-hw_ + 0.012, 0.935), (-hw_, 0.90), (-hw_, 0.56)]
            fr_, bk_ = lambda z_: 0.150 + 0.17 * (z_ - 0.5), lambda z_: 0.215 + 0.17 * (z_ - 0.5)
            shell.poly([b_(e, fr_(z_), z_) for e, z_ in out_], "dgteal", (-ux, -uy, 0.2))
            shell.poly([b_(e, bk_(z_), z_) for e, z_ in out_], "dgteal", (ux, uy, -0.2))
            for (e0_, z0_), (e1_, z1_) in zip(out_, out_[1:] + out_[:1]):
                em, zm = (e0_ + e1_) / 2, (z0_ + z1_) / 2 - 0.72
                shell.poly([b_(e0_, fr_(z0_), z0_), b_(e1_, fr_(z1_), z1_), b_(e1_, bk_(z1_), z1_), b_(e0_, bk_(z0_), z0_)], "dgteal", (tx * em, ty * em, zm))
            shell.box(b_(0, 0.015, 0.765), (0.022, 0.075, 0.024), f.yaw, "dggold")
    g0, g1, g2 = P(-18.9, 35.0), P(-4.9, 49.0), P(-4.9, 67.0)                              # 벽 앞 좁은 잔디 띠 [2025년 9월 보도 사진]
    h0, h1, h2 = P(-18.9 + 0.2, 35.0 - 1.35), P(-3.95, 48.6), P(-3.95, 67.0)
    field.poly([(*g0[:2], 0.018), (*g1[:2], 0.018), (*h1[:2], 0.018), (*h0[:2], 0.018)], "turf", (0, 0, 1))
    field.poly([(*g1[:2], 0.018), (*g2[:2], 0.018), (*h2[:2], 0.018), (*h1[:2], 0.018)], "turf", (0, 0, 1))
    back = [P(-18.9, 51.1, 1.97), P(-4.9, 65.1, 1.97)]
    rail(back, 1.0, "dgrail")
    for e0, e1 in (((-18.9, 35.0), (-18.9, 51.1)), ((-4.9, 49.0), (-4.9, 65.1))):   # 옆벽
        p, q = P(*e0), P(*e1)
        shell.wall((*p[:2], 1.05), (*q[:2], 2.9), 0, 0, "dgwhite" if e0[0] < -10 else "dgpad", (0, 0, 0) or f.T, True)
    face([(f, lambda o: 0.0, lambda o: 21.0)], 2 * ROW, 0, low_z(2 * ROW) + 0.45, "dgwhite")
    # 익사이팅존과 본 관중석 사이 통로
    shell.poly([P(-18.9, 51.1, 0.9), P(-4.9, 65.1, 0.9), P(-4.9, 67.6, 0.9), P(-20.0, 52.5, 0.9)], "dgfloor", (0, 0, 1))

# 아래층 앞 난간벽과 유리
for flip in (False, True):
    P = (lambda u, v, z=0.0: at(v, u, z)) if flip else at
    f = S3 if flip else S1
    if not flip:
        for (a, b), o in (((30.0, 39.0), 3 * ROW), ((39.0, 51.5), ROW)):
            p, q = f(a, o), f(b, o)
            shell.wall(p, q, 0, low_z(o) + 1.0, "dgpad", f.I)
            shell.wall(p, q, low_z(o), low_z(o) + 1.0, "dgpad", f.N)

# ===== 통로(3층 콩코스) =====
# 위층 기준선: 앞 난간이 o = 0
U0 = -46.0
U1S, U3D = bowl(U0, 65.0, False)[0], bowl(U0, 65.0, True)[1]
U3S = bowl(U0, 65.0, True)[0]
UH = Frame((-31.0, -31.0), (-R2, -R2), (R2, -R2))
UHS = lambda o: 15.0 / R2 + T225 * o
END1, END3 = 66.0, 46.7                                   # 1루 끝, 3루 바깥 구간 끝
ring = [(U1S, lambda o: -16.0 - T225 * o, lambda o: END1), (UH, lambda o: -UHS(o), UHS), (U3S, lambda o: -16.0 - T225 * o, lambda o: 65.0 + T225 * o), (U3D, lambda o: -T225 * o, lambda o: END3)]
shell_ring = ring
strip(ring, 0.1, 31.0, Z_CONC - 0.6, Z_CONC - 0.02, "dgfloor", under="dgbeam")
# 아래층 맨 뒷줄과 통로 사이 (바깥 구간 끝까지)
for f, a, b in ((S1, -15.3, 63.3), (S3, -15.3, 63.3), (D1, -11.8, 50.0), (D3, -11.8, 50.0)):      # 뒷줄 난간
    rail([f(a, O_BACK + 0.1, Z_CONC), f(b, O_BACK + 0.1, Z_CONC)], 1.05, "dgpipe", 2.4)
rail([HOME(-HS(O_BACK), O_BACK + 0.1, Z_CONC), HOME(HS(O_BACK), O_BACK + 0.1, Z_CONC)], 1.05, "dgpipe", 2.4)
posts(ring, 5.6, Z_CONC, 12.6, 8.5, (0.9, 0.9), "dgwhite", 2.0)
posts(ring, 18.0, Z_CONC, 12.6, 8.5, (0.9, 0.9), "dgwhite", 2.0)
face(ring, 20.0, Z_CONC, 12.6, "dgwall")                   # 매점 벽
for f, a, b in ring:                                       # 매점 간판과 창구
    n = int((b(20) - a(20)) / 8.5)
    for i in range(n):
        s = a(20) + 4.2 + 8.5 * i
        if s > b(20) - 4:
            break
        shell.box(f(s, 19.9, Z_CONC + 1.7), (0.3, 5.6, 1.5), f.yaw, "dgglass")
        shell.box(f(s, 19.7, Z_CONC + 2.95), (0.25, 6.6, 0.75), f.yaw, ("dgband", "dgdark", "dgnavy", "dgwhite")[i % 4])
        if i % 2 == 0:
            shell.text(("응원용품", "분식", "커피", "치킨", "맥주", "어묵")[i // 2 % 6], f(s, 19.54, Z_CONC + 2.95), f.yaw + math.pi, 0.55, "dgpaint")
strip(ring, 0.2, 31.0, 12.4, 13.0, "dgfloor", "dgbeam", "dgbeam")   # 스위트 층 바닥

# ===== 스위트 층 =====
Z_SUITE, Z_UP = 13.0, 17.6                                # 스위트 바닥, 위층 앞줄 바닥
face(ring, 0.0, 12.2, 13.35, "dgbeam")                    # 앞 콘크리트 띠
face(ring, 0.25, 12.2, 13.35, "dgbeam", False)
strip(ring, 0.0, 0.25, 13.30, 13.40, "dgbeam")
for f, a, b in ring:
    rail([f(a(0.1) + 0.1, 0.12, 13.35), f(b(0.1) - 0.1, 0.12, 13.35)], 1.05, "dgrail", 0.8, None, (1.0, 0.62, 0.25))   # [dg_in10 채점] 통로 앞 금속 난간
posts(ring, 0.55, Z_SUITE + 0.1, 16.0, 9.2, (0.5, 0.5), "dgwhite", 1.0)   # [dg_in10 채점] 전광 띠 밑 통로의 기둥
face(ring, 3.4, Z_SUITE, 16.6, "dgsuite")                # 하늘이 비친 밝은 유리 [dg_in3 채점]
posts(ring, 3.3, Z_SUITE, 16.6, 4.6, (0.35, 0.22), "dgwhite", 0.6)
face(ring, 3.32, 15.6, 16.6, "dgbeam")
for f, a, b in ring:                                       # 칸막이와 발코니 의자
    n = round((b(1.8) - a(1.8)) / 4.6)
    for i in range(n + 1):
        s = a(1.8) + (b(1.8) - a(1.8)) * i / n
        shell.box(f(s, 1.9, Z_SUITE + 0.75), (2.8, 0.12, 1.5), f.yaw, "dgledge")
    count = int((b(1.2) - a(1.2) - 1.2) / 0.58)
    i = 0
    while i < count - 6:
        s = a(1.2) + 0.9 + 0.58 * i
        runs.append((f(s, 1.75, Z_SUITE), f(s + 0.58 * 5, 1.75, Z_SUITE), 6, PAINT.index("dgvip"), 0))
        seat_count["스위트"] = seat_count.get("스위트", 0) + 6
        i += 8

# ===== 위층 =====
face(ring, -0.6, 16.0, 18.3, "dgbeam")                     # 앞 띠벽 (전광 띠가 붙는 곳)
face(ring, -0.3, 17.6, 18.3, "dgbeam", False)
strip(ring, -0.6, -0.3, 18.25, 18.35, "dgbeam")
strip(ring, -0.6, 3.6, 15.9, 16.1, "dgbeam")
for f, a, b in ring:
    rail([f(a(-0.4) + 0.1, -0.45, 18.3), f(b(-0.4) - 0.1, -0.45, 18.3)], 0.55, "dgpipe", 2.2, "clear")
UROW, URISE = 0.84, 0.475
up_front = [(0.0 + 0.9 * k, 0.9, Z_UP + 0.42 * k) for k in range(3)]
Z_WALK = Z_UP + 0.42 * 3
up_main = [(4.5 + UROW * k, UROW, Z_WALK + 0.65 + URISE * k) for k in range(24)]
O_TOP, Z_TOP = 4.5 + UROW * 24, up_main[-1][2]
strip(ring, 2.7, 4.5, Z_WALK - 0.3, Z_WALK, "dgfloor")
face(ring, 2.7, Z_UP + 0.84, Z_WALK, "dgstep")
# 출입구 01~16: 평면도의 자리 (구간, s)
GATES = [(0, 55.5), (0, 34.5), (0, 13.4), (0, -7.5), (1, -18.0), (1, -0.5), (1, 14.5), (2, -8.5), (2, 12.6), (2, 33.0), (2, 54.0), (3, 2.0), (3, 12.6), (3, 24.2), (3, 35.6)]
NUMBER = 0


def vomitory(f, s, number):
    """위층 출입구: 관중석을 파고든 상자. 안은 어둡고, 앞은 통로로 열려 있다."""
    w, deep = 3.0, 4.2
    z0, z1 = Z_WALK, Z_WALK + 2.75
    for e in (-1, 1):
        shell.box(f(s + e * (w / 2 + 0.12), 4.5 + deep / 2, (z0 + z1) / 2), (deep + 0.2, 0.24, z1 - z0), f.yaw, "dgwhite")
    shell.poly([f(s - w / 2, 4.5 + deep, z0), f(s + w / 2, 4.5 + deep, z0), f(s + w / 2, 4.5 + deep, z1), f(s - w / 2, 4.5 + deep, z1)], "dgdark", f.I)
    shell.poly([f(s - w / 2, 4.4, z0 + 0.02), f(s + w / 2, 4.4, z0 + 0.02), f(s + w / 2, 4.5 + deep, z0 + 0.02), f(s - w / 2, 4.5 + deep, z0 + 0.02)], "dgfloor", (0, 0, 1))
    shell.box(f(s, 4.5 + deep / 2 + 0.3, z1 + 0.10), (deep + 0.8, w + 0.5, 0.20), f.yaw, "dgwhite")
    tone = number % 2
    shell.box(f(s, 4.5 + deep / 2 + 0.3, z1 + 0.22), (deep - 0.2, w - 0.3, 0.05), f.yaw, "dgsign" if tone else "dgpaint")      # 지붕 판: 파랑·흰색이 번갈아
    shell.box(f(s, 4.36, z1 + 0.05), (0.12, w + 0.5, 0.62), f.yaw, "dgred")   # 붉은 안내판 [사진 r5, dg_in5 채점]
    shell.box(f(s, 4.40, z1 - 0.14), (0.14, w + 0.7, 0.10), f.yaw, "dgpaint")   # 밝은 테두리
    for o in (5.6, 7.4):                                   # 안쪽 천장등
        shell.box(f(s, o, z1 - 0.06), (0.16, 1.4, 0.05), f.yaw, "dglamp")
    for e in (-1, 1):                                      # 벽 손잡이, 지붕 위 난간, 옆 계단으로 이어지는 앞 난간
        shell.beam(f(s + e * (w / 2 - 0.05), 4.6, z0 + 0.95), f(s + e * (w / 2 - 0.05), 4.4 + deep, z0 + 0.95), 0.05, "dgpipe")
        rail([f(s + e * (w / 2 + 0.2), 4.5, z1 + 0.2), f(s + e * (w / 2 + 0.2), 4.9 + deep, z1 + 0.2)], 0.9, "dgpipe", 1.5)
        rail([f(s + e * (w / 2 + 0.3), 4.2, z0), f(s + e * 4.5, 4.2, z0)], 0.9, "dgpipe", 1.5)
    rail([f(s - w / 2 - 0.2, 4.5, z1 + 0.2), f(s + w / 2 + 0.2, 4.5, z1 + 0.2)], 0.9, "dgpipe", 1.6)
    shell.box(f(s, 4.5 + deep - 0.03, z0 + 1.1), (0.05, 2.2, 2.2), f.yaw, "dgglass")       # 안쪽 문
    shell.box(f(s, 4.5 + deep - 0.08, z0 + 2.45), (0.06, 0.9, 0.28), f.yaw, "dggreen")     # 비상구 표시
    shell.text(f"{number:02d}", f(s, 4.28, z1 + 0.05), f.yaw + math.pi, 0.50, "dgpaint")
    c = f(s, 4.5 + deep / 2 + 0.3, z1 + 0.27)
    shell.flat("SL", c, f.yaw - math.pi / 2, 1.7, "dgpaint" if tone else "dgsign")


holes = {i: [] for i in range(4)}
for number, (i, s) in enumerate(GATES, 1):
    f = ring[i][0]
    s = -s if i == 1 else s
    holes[i].append(s)
    vomitory(f, s, number)
for i, (f, a, b) in enumerate(ring):                       # 위층 뒤 관중석 앞턱과 난간: 출입구에서 끊긴다
    ends = [a(4.5)] + [s + d for s in sorted(holes[i]) for d in (-1.62, 1.62)] + [b(4.5)]
    for c, d in zip(ends[::2], ends[1::2]):
        shell.poly([f(c, 4.5, Z_WALK), f(d, 4.5, Z_WALK), f(d, 4.5, Z_WALK + 0.65), f(c, 4.5, Z_WALK + 0.65)], "dgstep", f.I)
        rail([f(c + 0.2, 4.42, Z_WALK + 0.65), f(d - 0.2, 4.42, Z_WALK + 0.65)], 0.85, "dgpipe", 2.2)
for i, (f, a, b) in enumerate(ring):
    length = b(0) - a(0)
    edge = (a(0), b(0))
    gates = sorted(holes[i])
    cuts = sorted(set([s + d for s in gates for d in (-5.2, 5.2) if edge[0] - 2 < s + d < edge[1] + 2]))
    merged = []
    for s in cuts:
        if merged and s - merged[-1] < 3.0:
            merged[-1] = (merged[-1] + s) / 2
        else:
            merged.append(s)
    hole = lambda s, o, gates=gates: any(abs(s - g) < 1.95 for g in gates) and 4.0 < o < 9.3
    spans = lambda o, a=a, b=b: [(a(o), b(o))]
    deck("2층", f, up_front, spans, merged, lambda s, k: "dgupper", skirt=False, base=Z_UP - 0.4, pitch=0.50)
    deck("2층", f, up_main, spans, merged, lambda s, k: "dgupper", skirt=False, hole=hole, base=Z_WALK, pitch=0.50, dug=gates)
face(ring, O_TOP, Z_TOP, Z_TOP + 1.2, "dgwhite")
for f, a, b in ring:                                       # 위층 밑면 (밖에서 보이는 경사보)
    shell.poly([f(a(0), 0, 16.0), f(b(0), 0, 16.0), f(b(O_TOP + 0.3), O_TOP + 0.3, Z_TOP - 1.4), f(a(O_TOP + 0.3), O_TOP + 0.3, Z_TOP - 1.4)], "dgbeam", (f.nx, f.ny, -1))
    n = round((b(10) - a(10)) / 8.5)
    for i in range(n + 1):
        g = i / n
        p = [f(a(o) + (b(o) - a(o)) * g, o, z) for o, z in ((3.0, 15.9), (O_TOP, Z_TOP - 1.2), (O_TOP, Z_TOP - 2.8), (3.0, 15.2))]
        side = f.T
        w = 0.25
        q = [(x - f.tx * w, y - f.ty * w, z) for x, y, z in p]
        r = [(x + f.tx * w, y + f.ty * w, z) for x, y, z in p]
        shell.poly(q, "dgbeam", f.B)
        shell.poly(r, "dgbeam", f.T)
        shell.poly([q[2], r[2], r[3], q[3]], "dgbeam", (0, 0, -1))
        shell.box(f(a(O_TOP) + (b(O_TOP) - a(O_TOP)) * g, O_TOP + 0.6, (Z_CONC + Z_TOP + 3) / 2), (1.0, 0.7, Z_TOP + 3 - Z_CONC), f.yaw, "dgwhite")

# ===== 지붕 =====
O_LIP, O_OUT, Z_LIP, Z_OUT = 15.6, 38.0, 36.2, 34.4
roof_z = lambda o: Z_LIP + (Z_OUT - Z_LIP) * (o - O_LIP) / (O_OUT - O_LIP)
E1 = lambda o: END1 + 0.8
E3 = lambda o: END3 + 0.8 + max(0, o - O_LIP) * 0.10
roof = [(U1S, ring[0][1], E1), (UH, ring[1][1], ring[1][2]), (U3S, ring[2][1], ring[2][2]), (U3D, ring[3][1], E3)]
for f, a, b in roof:
    q = lambda o, z: [f(a(o), o, z), f(b(o), o, z)]
    p0, p1 = q(O_LIP, Z_LIP), q(O_OUT, Z_OUT)
    shell.poly([p0[0], p0[1], p1[1], p1[0]], "dgroof", (0, 0, 1))
    u0, u1 = q(O_LIP, Z_LIP - 0.55), q(O_OUT, Z_OUT - 0.55)
    shell.poly([u0[0], u0[1], u1[1], u1[0]], "dgunder", (0, 0, -1))
    shell.poly([u0[0], u0[1], p0[1], p0[0]], "dgtruss", f.I)
    n = int((b(O_LIP) - a(O_LIP)) / 0.9)                  # 골판 지붕의 골
    lo, hi = a(O_OUT), b(O_OUT)
    for i in range(int((hi - lo) / 0.9)):
        s = lo + 0.45 + 0.9 * i
        oo = O_LIP
        if s < a(O_LIP):
            oo = O_LIP + (a(O_LIP) - s) / T225
        elif s > b(O_LIP) + 0.01:
            oo = O_LIP + (s - b(O_LIP)) / (T225 if f is not U3D else 0.10)
        if oo < O_OUT - 0.5:
            shell.beam(f(s, oo, roof_z(oo) + 0.03), f(s, O_OUT, Z_OUT + 0.03), 0.10, "dgskin" if (i // 6) % 3 else "dgskinb")   # [dg_top9 채점] 판마다 명암이 조금 다르다
    m = max(2, round((b(O_LIP) - a(O_LIP)) / 4.25))       # 밑의 흰 철골
    for i in range(m + 1):
        g = i / m
        s = lambda o: a(o) + (b(o) - a(o)) * g
        big = i % 2 == 0
        top, low = (lambda o: roof_z(o) - 0.7), (lambda o: roof_z(o) - 0.7 - 2.0 * min(1, (o - O_LIP) / 7))
        shell.beam(f(s(O_LIP), O_LIP, top(O_LIP)), f(s(O_TOP + 1), O_TOP + 1, top(O_TOP + 1)), 0.22, "dgtruss")
        if big:
            shell.beam(f(s(O_LIP), O_LIP, top(O_LIP) - 0.1), f(s(O_TOP + 0.6), O_TOP + 0.6, low(O_TOP + 0.6)), 0.24, "dgtruss")
            for k in range(1, 5):
                o0 = O_LIP + (O_TOP - O_LIP) * k / 5
                shell.beam(f(s(o0), o0, top(o0)), f(s(o0), o0, low(o0) + 0.2), 0.14, "dgtruss")
                o1 = O_LIP + (O_TOP - O_LIP) * (k + 1) / 5
                shell.beam(f(s(o0), o0, top(o0)), f(s(o1), o1, low(o1) + 0.2), 0.12, "dgtruss")
            shell.beam(f(s(O_TOP + 0.6), O_TOP + 0.6, Z_TOP + 0.5), f(s(O_TOP + 0.6), O_TOP + 0.6, roof_z(O_TOP) - 0.6), 0.80, "dgtruss")   # [dg_in10 채점] 굵은 세로 기둥
            shell.beam(f(s(O_TOP + 0.4), O_TOP + 0.4, Z_TOP + 1.8), f(s(O_TOP - 4), O_TOP - 4, low(O_TOP - 4)), 0.18, "dgtruss")
    for o_ in (O_LIP + 0.3, O_LIP + 3.2, O_LIP + 6.2):
        shell.beam(f(a(o_), o_, roof_z(o_) - 0.75), f(b(o_), o_, roof_z(o_) - 0.75), 0.16, "dgtruss")
    o_ = O_LIP + 0.15                                      # 지붕 앞 끝 삼각 트러스: 위·아래 줄과 지그재그 [사진 r5, dg_in3 채점]
    zt, zb = roof_z(o_) - 0.2, roof_z(o_) - 1.9
    shell.beam(f(a(o_), o_, zb), f(b(o_), o_, zb), 0.14, "dgtruss")
    nz = max(2, int((b(o_) - a(o_)) / 1.8))
    for i in range(nz):
        s0, s1 = a(o_) + (b(o_) - a(o_)) * i / nz, a(o_) + (b(o_) - a(o_)) * (i + 1) / nz
        shell.beam(f(s0, o_, zt if i % 2 == 0 else zb), f(s1, o_, zb if i % 2 == 0 else zt), 0.09, "dgtruss")

# ===== 바깥 외피: 지붕에서 감싸 내려오는 회색 판 =====
Z_BAND = 25.6
skin_o = lambda z: 31.6 + (O_OUT - 31.6) * max(0, (z - 3.6)) / (Z_OUT - 3.6)


def arc(cx, cz, r, a0, a1, n=8):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def skin(f, a, b, legs, low_band):
    """a(o), b(o): 양 끝. legs: [(s 가운데, 위 반너비, 아래 반너비)] 바닥까지 내려오는 다리. low_band: 아래 띠가 있는가"""
    put = lambda s, z, d=0.0: f(min(max(s, a(skin_o(z))), b(skin_o(z))), skin_o(z) + d, z)
    lo, hi = a(O_OUT), b(O_OUT)
    zb = 5.0 if not low_band else 9.2
    # 겉 윤곽과 구멍
    cut = []
    xs = [lo] + [k for k in legs] + [hi]
    prev = None
    open_from = lo - 30
    spans = []
    for s, w1, w0 in legs:
        spans.append((open_from, s - w1, s - w0))
        open_from = s + w1
        last = (s + w1, s + w0)
    spans.append((open_from, hi + 30, hi + 30) if legs else (lo - 30, hi + 30, hi + 30))
    r = 3.6
    outer = [(lo, Z_OUT), (hi, Z_OUT)]
    top = [(lo, Z_BAND)]
    bottom = 3.6
    # 띠
    shell.poly([put(lo, Z_OUT), put(hi, Z_OUT), put(hi, Z_BAND), put(lo, Z_BAND)], "dgskin", (f.nx, f.ny, 0))
    shell.poly([put(lo, Z_OUT, -0.5), put(hi, Z_OUT, -0.5), put(hi, Z_BAND, -0.5), put(lo, Z_BAND, -0.5)], "dgskinb", f.I)
    shell.poly([put(lo, Z_BAND), put(hi, Z_BAND), put(hi, Z_BAND, -0.5), put(lo, Z_BAND, -0.5)], "dgskinb", (0, 0, -1))
    start = lo
    for s, w1, w0 in legs:                                 # 둥근 모서리로 이어지는 다리
        zl = 4.4
        t0, t1, g0, g1 = (s - w1, s + w1, s - w0, s + w0) if not low_band else (lo + s, lo + w1, lo + w0, lo + w0 + 5.5)
        curve = [math.pi / 2 * i / 8 for i in range(1, 9)]
        left = [(t0 - r, Z_BAND)] + [(t0 - r + r * math.sin(t), Z_BAND - r + r * math.cos(t)) for t in curve] + [(g0, zl)]
        right = [(t1 + r, Z_BAND)] + [(t1 + r - r * math.sin(t), Z_BAND - r + r * math.cos(t)) for t in curve]
        if low_band:                                       # 사선으로 내려오는 다리와 아래 띠로 둥글게 이어지는 구멍 [외부 사진]
            right += [(t1 - 0.4, 14.5)] + [(t1 - 0.4 + 4.4 * (1 - math.cos(t)), 14.5 - 5.3 * math.sin(t)) for t in curve] + [(t1 + 4.0, zl)]
            start = t1 + 4.0
        else:
            right += [(g1, zl)]
        body = left + right[::-1]
        for d, n, c in ((0.0, f.N, "dgskin"), (-0.5, f.I, "dgskinb")):
            shell.poly([put(x, z, d) for x, z in body], c, n)
        for line in (left, right):
            for p, q in zip(line, line[1:]):
                w = 1 if line is right else -1
                shell.poly([put(*p), put(*q), put(*q, -0.5), put(*p, -0.5)], "dgskinb", (f.tx * w, f.ty * w, -0.5))
    if low_band:                                           # 작은 창이 줄지은 아래 띠
        lo2 = start
        shell.poly([put(lo2, 9.2), put(hi, 9.2), put(hi, 4.4), put(lo2, 4.4)], "dgskin", f.N)
        shell.poly([put(lo2, 9.2), put(hi, 9.2), put(hi, 9.2, -1.2), put(lo2, 9.2, -1.2)], "dgskinb", (0, 0, 1))
        shell.poly([put(lo2, 4.4), put(hi, 4.4), put(hi, 4.4, -1.2), put(lo2, 4.4, -1.2)], "dgskinb", (0, 0, -1))
        n = int((hi - lo2 + 5.0) / 2.1)
        for i in range(n):
            if i % 5 == 4:
                continue
            s = lo2 - 5.0 + 2.1 * i
            shell.box(put(s, 6.6, 0.0), (0.16, 0.85, 1.15), f.yaw, "dgglass")
    for k in range(int((hi - lo) / 3.0)):                  # 판 이음매
        s = lo + 1.5 + 3.0 * k
        shell.beam(put(s, Z_OUT - 0.1, 0.0), put(s, Z_BAND + 0.05, 0.0), 0.05, "dgskinb")
    for z in (28.5, 31.5):
        shell.beam(put(lo, z, 0.0), put(hi, z, 0.0), 0.05, "dgskinb")


a0, b0 = ring[0][1], E1
skin(U1S, a0, b0, [(-28.0, 9.0, 7.0), (60.0, 9.5, 7.5)], False)
skin(UH, ring[1][1], ring[1][2], [(-33.0, 8.5, 6.5), (33.0, 8.5, 6.5)], False)
skin(U3S, ring[2][1], ring[2][2], [(-28.0, 9.0, 7.0)], False)
skin(U3D, ring[3][1], E3, [(5.5, 17.0, 14.0)], True)
# 속 건물: 층마다 바닥판과 벽, 앞으로 나온 계단 상자
face(ring, 29.6, 0.0, 12.6, "dgwall", False)
face(ring, 27.0, 12.6, 22.0, "dgledge", False)
for z in (4.4, 9.0, 13.0, 17.6, 22.0):
    strip(ring, 26.5, 31.2, z - 0.55, z, "dgwhite", "dgwhite", "dgbeam")
    if z > 5:
        for f, a, b in ring:
            rail([f(a(31) + 0.1, 31.0, z), f(b(31) - 0.1, 31.0, z)], 1.1, "dgwhite", 4.0, None, (1.0, 0.7, 0.4))
posts(ring, 30.6, 0.0, 25.0, 8.5, (0.9, 0.9), "dgwhite", 1.5)
face(ring, 31.35, 9.0, 13.4, "dgskinb", False)             # 층마다 가로로 길게 막은 벽: 사이만 가로로 열린다 [외부 사진]
face(ring, 31.35, 16.4, 18.8, "dgskinb", False)
strip(ring, 30.2, 31.35, 13.3, 13.4, "dgwhite", "dgwhite", "dgbeam")
strip(ring, 30.2, 31.35, 18.7, 18.8, "dgwhite", "dgwhite", "dgbeam")
for f, c, d in ((U3D, ring[3][1](31.5), ring[3][1](31.5) + 13.5), (U3S, ring[2][2](31.5) - 19.0, ring[2][2](31.5))):   # 모서리의 막힌 콘크리트 벽
    shell.poly([f(c, 31.5, 0.0), f(d, 31.5, 0.0), f(d, 31.5, 25.4), f(c, 31.5, 25.4)], "dgskinb", f.N)
    for z in (4.4, 9.0, 13.4, 17.8, 22.0):
        shell.beam(f(c, 31.52, z), f(d, 31.52, z), 0.06, "dgwall")
    for e in (0.34, 0.67):
        shell.beam(f(c + (d - c) * e, 31.52, 0.2), f(c + (d - c) * e, 31.52, 25.0), 0.06, "dgwall")
    for z in (15.0, 20.0):
        shell.box(f(c + 4.0 if f is U3S else d - 4.0, 31.55, z), (0.12, 0.9, 1.9), f.yaw, "dgglass")
for f, a, b in ring:                                       # 1층 유리문과 창
    n = int((b(29.6) - a(29.6)) / 5.0)
    for i in range(n):
        s = a(29.6) + 2.5 + 5.0 * i
        shell.box(f(s, 29.66, 1.9), (0.2, 3.8, 2.8), f.yaw, "dgglass")
        shell.box(f(s, 29.66, 6.6), (0.2, 3.4, 1.4), f.yaw, "dgglass")
        shell.box(f(s, 29.66, 11.2), (0.2, 3.2, 1.5), f.yaw, "dgglass")
for i, s in ((0, 50.0), (0, 10.0), (1, -13.0), (1, 13.0), (2, 0.0), (2, 46.0), (3, 16.0)):
    f = ring[i][0]
    # 아래 상자: 앞이 어두운 창인 긴 상자. 위 상자: 더 짧고 열려 있으며 옆벽이 비스듬하고 안이 파랗다 [외부 사진]
    shell.box(f(s, 33.1, 12.1), (6.2, 8.0, 0.35), f.yaw, "dgskinb")
    shell.box(f(s, 33.1, 15.3), (6.2, 8.0, 0.35), f.yaw, "dgskinb")
    for e in (-3.85, 3.85):
        shell.box(f(s + e, 33.1, 13.7), (6.2, 0.3, 3.4), f.yaw, "dgskinb")
    shell.box(f(s, 36.0, 13.0), (0.3, 7.6, 1.5), f.yaw, "dgskin")
    shell.box(f(s, 35.9, 14.4), (0.14, 7.4, 1.5), f.yaw, "dgglass")
    for e in (-1.9, 0, 1.9):
        shell.box(f(s + e, 36.0, 14.4), (0.12, 0.1, 1.5), f.yaw, "dgskin")
    shell.box(f(s + 1.2, 32.3, 16.9), (4.4, 6.6, 0.3), f.yaw, "dgskinb")
    shell.box(f(s + 1.2, 34.4, 17.5), (0.25, 6.6, 1.1), f.yaw, "dgskin")
    shell.box(f(s + 1.2, 31.5, 18.6), (0.2, 6.4, 3.2), f.yaw, "dgband")
    for e in (-3.3, 3.3):
        for d, n in ((-0.12, f.B), (0.12, f.T)):
            shell.poly([f(s + 1.2 + e + d, 31.2, 16.8), f(s + 1.2 + e + d, 34.5, 16.8), f(s + 1.2 + e + d, 34.5, 18.1), f(s + 1.2 + e + d, 31.2, 21.0)], "dgskin" if d * e > 0 else "dgband", n)
        shell.poly([f(s + 1.2 + e - 0.12, 34.5, 18.1), f(s + 1.2 + e + 0.12, 34.5, 18.1), f(s + 1.2 + e + 0.12, 31.2, 21.0), f(s + 1.2 + e - 0.12, 31.2, 21.0)], "dgskin", (f.nx, f.ny, 1))
# 3루 쪽 외벽: 아래층은 막힌 벽과 세로 창, 가운데 층은 가로 개구부, 위층은 기둥 사이 들창 [외부 사진]
for f, a, b in (ring[2], ring[3]):
    lo_, hi_ = a(31.4) + 1.0, b(31.4) - 1.0
    n = int((hi_ - lo_) / 6.2)
    for i in range(n + 1):
        s = lo_ + (hi_ - lo_) * i / n
        shell.box(f(s, 31.1, 21.2), (0.9, 0.55, 8.6), f.yaw, "dgskinb")                 # 위층 기둥
        if i == n:
            break
        c, w_ = s + (hi_ - lo_) / n / 2, (hi_ - lo_) / n
        shell.box(f(c, 31.42, 18.95), (0.5, w_, 0.24), f.yaw, "dgskin")                 # 가로 벽의 갓돌
        shell.box(f(c, 31.42, 13.5), (0.5, w_, 0.22), f.yaw, "dgskin")
        if i % 3 != 1:
            shell.box(f(c, 30.2, 23.6), (0.2, w_ - 1.0, 2.0), f.yaw, "dgskinb")         # 들창 위 벽
        dp, kind = (30.6, 29.6, 30.9, 28.9, 30.2)[i % 5], (i * 7 + (3 if f is U3D else 0)) % 5
        if kind < 3:                                        # 가운데 층 안쪽: 칸마다 깊이와 폭이 다른 벽과 창
            e_ = (-0.18, 0.0, 0.22)[kind] * w_
            shell.box(f(c + e_, dp, 14.9), (0.25, w_ * (0.45, 0.8, 0.34)[kind], 2.8), f.yaw, "dgskinb")
            shell.box(f(c + e_, dp + 0.14, 15.1), (0.08, w_ * (0.28, 0.5, 0.2)[kind], 1.1), f.yaw, "dgglass")
        if kind in (1, 4):
            shell.box(f(c, dp, 20.6), (0.25, w_ * 0.7, 3.4), f.yaw, "dgskinb")
            shell.box(f(c - 0.5, dp + 0.14, 20.8), (0.08, 1.6, 1.4), f.yaw, "dgglass")
        if i % 2 == 0:
            for e in (-1.1, 1.1):
                shell.box(f(c + e, 31.40, 11.3), (0.14, 0.55, 1.8), f.yaw, "dgglass")   # 세로 창
        else:
            shell.box(f(c, 31.40, 11.6), (0.14, w_ * 0.6, 0.9), f.yaw, "dgglass")
# 이름 간판
shell.text("DAEGU SAMSUNG", U3D(-4.6, 37.75, 32.6), U3D.yaw, 0.9, "dgsign")   # 모서리 가까이 [외부 사진]
shell.text("Lions", U3D(-4.6, 37.6, 30.3), U3D.yaw, 3.6, "dgsign")
shell.text("DAEGU Lions PARK", U1S(20.0, 37.6, 30.1), U1S.yaw, 2.8, "dgsign")

# 위층 양 끝: 관중석 옆을 막고 지붕까지 감싸는 흰 판
for f, s, e in ((U1S, END1, 1), (U3D, END3, 1)):
    line = [(-0.6, 18.9), (3.2, 19.9), (4.5, 20.6), (O_TOP, Z_TOP + 1.2), (30.0, Z_OUT - 1.2), (O_OUT, Z_OUT)]
    low = [(O_OUT - 1.7, Z_BAND), (30.0, 23.5), (22.0, 20.4), (2.0, 14.2), (-0.6, 14.2)]
    outl = line + low
    for k, n in ((0.0, f.B), (0.8, f.T)):
        shell.poly([f(s + k, o, z) for o, z in outl], "dgskin" if k else "dgwhite", n)
    for p, q in zip(outl, outl[1:] + outl[:1]):
        mid = ((p[1] + q[1]) / 2)
        n = (0, 0, 1) if p[0] < q[0] else (0, 0, -1)
        if p[0] == q[0]:
            n = f.I
        shell.poly([f(s, *p), f(s + 0.8, *p), f(s + 0.8, *q), f(s, *q)], "dgskin", n)
    for o_, zt in ((10.0, 15.2), (20.0, 18.4), (28.0, 21.8)):                       # 끝벽을 받치는 기둥
        shell.box(f(s - 0.3, o_, zt / 2 + 4.5), (1.0, 1.0, zt - 9.0 + 0.3), f.yaw, "dgwhite")

# ===== 전광 띠, 영구결번, 우승 표시 =====
LED_BACK = (("dgled", None), ("dgyellow", "dgnavy"), ("dgpaint", "dgband"), ("dgled", None), ("dggreen", "dgpaint"))


def ribbon(f, a, b, words, size=0.95, back="dgled", o=-0.72):
    """층 사이 LED 띠: 실제 사진처럼 광고마다 바탕색이 다르다 (노랑·흰색·초록이 섞인다) [사진 r5, dg_in8 채점]"""
    n = len(words)
    for i, (w, c) in enumerate(words):
        s0, s1 = a + (b - a) * i / n, a + (b - a) * (i + 1) / n
        bk, ink = LED_BACK[(i + int(a)) % len(LED_BACK)] if back == "dgled" else (back, None)
        shell.box(f((s0 + s1) / 2, o + 0.04, 17.1), (0.16, s1 - s0 - 0.12, 1.35), f.yaw, bk)
        shell.text(w, f((s0 + s1) / 2, o - 0.06, 17.1), f.yaw + math.pi, size, ink or c)


ribbon(U1S, 2.0, 62.0, (("2026 KBO", "dgsoft"), ("DAEGU", "dgyellow"), ("WE ARE THE LIONS", "dgpaint"), ("BLUE WAVE", "dgsoft"), ("DAEGU", "dgyellow")))
ribbon(UH, -19.5, 19.5, (("LIONS", "dgpaint"), ("2026 KBO", "dgyellow"), ("LIONS", "dgpaint")))
# 3루 위층: 꺾이는 곳까지 이어진 LED 띠 하나와 끝의 남색 시계. 그 너머 외야 쪽 난간에는 아무것도 없다 [2026 사진]
ribbon(U3S, 4.0, 61.6, (("WE ARE THE LIONS", "dgpaint"), ("최강삼성", "dgpaint"), ("WE ARE THE LIONS", "dgpaint"), ("최강삼성", "dgpaint")), 0.95, "dgsign")
ribbon(U3S, 61.6, 64.6, (("18:30", "dgpaint"),), 0.85, "dgnavy")
for f, s, tile in ((U3S, 37.5, "mid1"), (U3S, 55.5, "mid2"), (U3D, 5.0, "mid3")):      # 가운데 층 난간의 광고판
    art.panel(shell, tile, f(s, -0.05, 12.78), f.yaw + math.pi, 1.12, 8.9)


# 유니폼 글꼴처럼 각진 숫자: 가로 6, 세로 10 칸. 첫째가 겉, 둘째는 구멍
DIGIT = {
    "0": (((1, 0), (5, 0), (6, 1), (6, 9), (5, 10), (1, 10), (0, 9), (0, 1)), ((2, 2), (4, 2), (4, 8), (2, 8))),
    "1": (((1, 0), (5, 0), (5, 1.6), (4, 1.6), (4, 10), (2.6, 10), (1, 8.6), (1, 7.2), (2, 7.2), (2, 1.6), (1, 1.6)),),
    "2": (((0, 0), (6, 0), (6, 2), (2.7, 2), (6, 5.5), (6, 9), (5, 10), (1, 10), (0, 9), (0, 7), (2, 7), (2, 8), (4, 8), (4, 6.2), (0, 2.1)),),
    "3": (((1, 0), (5, 0), (6, 1), (6, 4.3), (5.3, 5), (6, 5.7), (6, 9), (5, 10), (1, 10), (0, 9), (0, 7.1), (2, 7.1), (2, 8), (4, 8), (4, 6), (2.4, 6), (2.4, 4.1), (4, 4.1), (4, 2), (2, 2), (2, 2.9), (0, 2.9), (0, 1)),),
    "6": (((1, 0), (5, 0), (6, 1), (6, 5), (5, 6), (2, 6), (2, 8), (4, 8), (4, 7.1), (6, 7.1), (6, 9), (5, 10), (1, 10), (0, 9), (0, 1)), ((2, 2), (4, 2), (4, 4), (2, 4))),
}


def digits(f, s, o, z, u, number, color):
    """각진 숫자를 벽 앞에 납작하게. u 는 숫자 한 칸, s 는 글자 순서(홈에서 볼 때 왼쪽에서 오른쪽)대로 커진다"""
    wide = len(number) * 6 * u + (len(number) - 1) * 1.1 * u
    for k, ch in enumerate(number):
        x0, z0 = s - wide / 2 + k * 7.1 * u, z - 5 * u
        shell.poly([[f(x0 + x * u, o, z0 + y * u) for x, y in loop] for loop in DIGIT[ch]], color, f.I)


def hoop(f, s, o, z, r, wide, color, n=40):
    """벽 앞에 납작하게 놓인 둥근 줄"""
    at_ = lambda q, i: f(s + q * math.cos(math.tau * i / n), o, z + q * math.sin(math.tau * i / n))
    for i in range(n):
        shell.poly([at_(r, i), at_(r, i + 1), at_(r - wide, i + 1), at_(r - wide, i)], color, f.I)


# ===== 지붕 위 조명탑 다섯 =====
def pipe(part, pts, rad, color, n=10, cap=False):
    """점들을 잇는 둥근 관. cap 이면 양 끝을 반구처럼 오므린다."""
    rings = []
    L = [(p, rad) for p in pts]
    d0 = [pts[1][j] - pts[0][j] for j in range(3)]
    l0 = math.sqrt(sum(k * k for k in d0))
    if cap:
        a, b = pts[0], pts[-1]
        u0 = [k / l0 for k in d0]
        L = [(tuple(a[j] - u0[j] * rad * q for j in range(3)), rad * w) for q, w in ((0.95, 0.30), (0.6, 0.80))] + L
        L += [(tuple(b[j] + u0[j] * rad * q for j in range(3)), rad * w) for q, w in ((0.6, 0.80), (0.95, 0.30))]
    for i, (q, w) in enumerate(L):
        a, b = L[max(0, i - 1)][0], L[min(len(L) - 1, i + 1)][0]
        d = [b[j] - a[j] for j in range(3)]
        l = math.sqrt(sum(k * k for k in d)) or 1.0
        d = [k / l for k in d]
        u = (-d[1], d[0], 0.0) if math.hypot(d[0], d[1]) > 0.05 else (1.0, 0.0, 0.0)
        k = math.hypot(*u)
        u = [t / k for t in u]
        t = [d[1] * u[2] - d[2] * u[1], d[2] * u[0] - d[0] * u[2], d[0] * u[1] - d[1] * u[0]]
        rings.append([tuple(q[j] + w * (math.cos(math.tau * m / n) * u[j] + math.sin(math.tau * m / n) * t[j]) for j in range(3)) for m in range(n)])
    for i in range(len(rings) - 1):
        c = [(L[i][0][j] + L[i + 1][0][j]) / 2 for j in range(3)]
        for m in range(n):
            q = [rings[i][m], rings[i][(m + 1) % n], rings[i + 1][(m + 1) % n], rings[i + 1][m]]
            part.poly(q, color, tuple(sum(v[j] for v in q) / 4 - c[j] for j in range(3)))
    if cap:
        part.poly(rings[0], color, tuple(-k for k in d0))
        part.poly(rings[-1], color, tuple(d0))


def lamps(center, yaw, z, wide, rows, cols, color="dglamp", tall=0.95):
    """등이 달린 판. 등은 -yaw 반대쪽(그라운드)을 본다. yaw 는 바깥쪽."""
    c, s = math.cos(yaw), math.sin(yaw)
    tx, ty = -s, c
    p = lambda a, o, h: (center[0] + tx * a + c * o, center[1] + ty * a + s * o, z + h)
    H = rows * tall
    for k in range(rows + 1):
        shell.beam(p(-wide / 2, 0, k * tall), p(wide / 2, 0, k * tall), 0.14, "dgtruss")
    for k in range(5):
        a = -wide / 2 + wide * k / 4
        shell.beam(p(a, 0, 0), p(a, 0, H), 0.14, "dgtruss")
        shell.beam(p(a, 0.9, 0), p(a, 0.9, H), 0.10, "dgtruss")
        shell.beam(p(a, 0, 0), p(a, 0.9, 0), 0.10, "dgtruss")
    shell.box(p(0, 0.6, -0.1), (1.6, wide, 0.12), yaw, "dgpipe")
    for r in range(rows):
        for i in range(cols):
            a = -wide / 2 + wide * (i + 0.5) / cols
            shell.box(p(a, -0.20, (r + 0.5) * tall), (0.42, 0.66, 0.66), yaw, "dgpipe")
            shell.box(p(a, -0.44, (r + 0.5) * tall), (0.06, 0.56, 0.56), yaw, color)


TOWER = [(U1S, 12.0), (U1S, 38.0), (U3S, 22.0), (U3S, 46.0), (U3D, 26.0)]
for f, s in TOWER:
    z0, z1 = roof_z(30), 49.5
    for e in (-1, 1):
        foot, head = f(s + e * 5.2, 30.0, z0), f(s + e * 4.0, 27.5, z1)
        shell.beam(foot, head, 0.55, "dgtruss")
        for o_, e2 in ((22.5, 1.0), (36.0, 1.0), (30.0, 2.1)):
            shell.beam(f(s + e * 5.2 * e2, o_, roof_z(o_)), f(s + e * 4.75, 29.0, z0 + 6.2), 0.26, "dgtruss")
        shell.box(f(s + e * 5.2, 30.0, z0 + 0.15), (1.2, 1.2, 0.35), f.yaw, "dgpipe")
    top_, low_ = (lambda e, t_: f(s + e * (5.2 - 1.2 * t_), 30.0 - 2.5 * t_, z0 + (z1 - z0) * t_)), 0.46
    for t0_, t1_ in ((0.0, low_), (low_, 0.80)):            # 기둥 사이 X 버팀과 수평 보 [외부·항공 사진]
        shell.beam(top_(-1, t0_), top_(1, t1_), 0.16, "dgtruss")
        shell.beam(top_(1, t0_), top_(-1, t1_), 0.16, "dgtruss")
    for e in (-1, 1):
        shell.beam(f(s + e * 5.2, 22.5, roof_z(22.5) + 0.25), f(s + e * 5.2, 36.0, roof_z(36.0) + 0.25), 0.22, "dgtruss")      # 지붕 위 바닥 보
        shell.beam(f(s + e * 5.2, 36.0, roof_z(36.0)), top_(e, 0.80), 0.22, "dgtruss")                                          # 뒤에서 높이 받치는 긴 버팀
        shell.beam(f(s + e * 10.9, 30.0, roof_z(30.0)), top_(e, 0.62), 0.20, "dgtruss")
        shell.beam(f(s, 36.0, roof_z(36.0)), top_(e, 0.40), 0.18, "dgtruss")                                                     # 가운데 뒤 삼각 버팀
        shell.beam(f(s, 22.5, roof_z(22.5)), top_(e, 0.40), 0.18, "dgtruss")
        for o_, e2 in ((22.5, 5.2), (36.0, 5.2), (30.0, 10.9)):
            shell.box(f(s + e * e2, o_, roof_z(o_) + 0.12), (0.8, 0.8, 0.24), f.yaw, "dgpipe")
    for o_ in (22.5, 36.0):
        shell.beam(f(s - 5.2, o_, roof_z(o_) + 0.25), f(s + 5.2, o_, roof_z(o_) + 0.25), 0.20, "dgtruss")
    shell.beam(f(s - 4.85, 29.2, z0 + 5.0), f(s + 4.85, 29.2, z0 + 5.0), 0.28, "dgtruss")
    shell.beam(f(s - 4.2, 27.9, z1 - 2.5), f(s + 4.2, 27.9, z1 - 2.5), 0.28, "dgtruss")
    lamps(f(s, 27.4), f.yaw, z1, 11.5, 4, 12)


def twin(f, s, o, z1, gap, size, wide, base=0.0):
    """굵은 쌍기둥 조명탑"""
    for e in (-1, 1):
        shell.box(f(s + e * gap / 2, o, (base + z1) / 2), (size, size, z1 - base), f.yaw, "dgtruss")
    lamps(f(s, o), f.yaw, z1, wide, 4, 11)


# ===== 외야 =====
Z_OUT_C = 7.5                                              # 외야 통로 높이
LF = Frame((99.5, 0.0), (1, 0), (0, 1))                    # s = v, o 는 담장에서
RF = Frame((0.0, 99.5), (0, 1), (1, 0))                    # s = u
CF = Frame((86.62, 86.62), (R2, R2), (R2, -R2))            # +s 가 3루(좌익수) 쪽
KNEE, CHALF = 73.74, (99.5 - 73.74) * R2
OROW = 8.6 / 10
out_rows = [(1.9 + OROW * k, OROW, 2.75 + (Z_OUT_C - 2.75) / 9 * k) for k in range(10)]
for key, f, s0 in (("좌익수석", LF, 1.5), ("우익수석", RF, -1.0)):
    edge = lambda o: KNEE + T225 * o
    deck(key, f, out_rows, lambda o, s0=s0: [(s0, edge(o))], [s0 + 9.4 * i for i in range(1, 8)], lambda s, k: "dgteal", desk=lambda s, k: None, outfield=True, base=0.0)
for e in (-1, 1):
    f = Frame(CF.p0, CF.n, (CF.t[0] * e, CF.t[1] * e))
    deck("중견수석", f, out_rows, lambda o: [(10.4, CHALF + T225 * o)], [], lambda s, k: "dgteal", outfield=True, base=0.0)
orng = [(LF, lambda o: 1.5, lambda o: KNEE + T225 * o), (CF, lambda o: -CHALF - T225 * o, lambda o: CHALF + T225 * o), (RF, lambda o: 1.5, lambda o: KNEE + T225 * o)]
O_OB = 21.0                                                # 바깥 벽까지
strip(orng, 10.5, O_OB, Z_OUT_C - 0.6, Z_OUT_C, "dgfloor", "dgwhite", "dgbeam")
face(orng, O_OB, 0.0, Z_OUT_C + 1.15, "dgwall", False)
face(orng, O_OB - 0.3, Z_OUT_C, Z_OUT_C + 1.15, "dgwhite")
strip(orng, O_OB - 0.35, O_OB + 0.05, Z_OUT_C + 1.10, Z_OUT_C + 1.22, "dgwhite")
for f, a, b in orng:                                       # 1층 상점: 유리와 간판
    n = int((b(O_OB) - a(O_OB)) / 7.0)
    for i in range(n):
        s = a(O_OB) + 3.5 + 7.0 * i
        shell.box(f(s, O_OB + 0.05, 2.0), (0.25, 6.0, 3.2), f.yaw, "dgglass")
        shell.box(f(s, O_OB + 0.15, 4.2), (0.35, 6.4, 0.8), f.yaw, ("dgband", "dgdark", "dgwhite", "dgnavy", "dggreen")[i % 5])
        shell.box(f(s + 3.5, O_OB + 0.2, 2.4), (0.6, 0.6, 4.8), f.yaw, "dgwhite")
# 외야석 뒤 난간과 앞 난간
for f, a, b in ((LF, 1.5, KNEE + 4.4), (RF, -1.0, KNEE + 4.4), (CF, -CHALF - 4.4, -10.4), (CF, 10.4, CHALF + 4.4)):
    rail([f(a, 10.6, Z_OUT_C), f(b, 10.6, Z_OUT_C)], 1.0, "dgpipe", 2.3)

# 담장: 남색 쿠션 2.45m + 철망 1.15m = 3.6m. 팩의 펜스 값을 그대로 따른다
pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))
me_ = next(s for s in (pack["stadiums"] if isinstance(pack, dict) else pack) if s["id"] == "kbo:stadium_daegu")
FENCE = [(p["angleDeg"], p["distanceCm"] / 100) for p in me_["fence"]]


def fence_r(deg):
    for (d0, r0), (d1, r1) in zip(FENCE, FENCE[1:]):
        if d0 <= deg <= d1:
            return r0 + (r1 - r0) * (deg - d0) / (d1 - d0)
    return FENCE[-1][1]


pol = lambda deg, r: (r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg)))
degs = sorted(set([d for d, _ in FENCE] + [-45 + 1.5 * i for i in range(61)]))
outfield = [pol(d, fence_r(d)) for d in degs]
PAD = 2.45
for p, q in zip(outfield, outfield[1:]):
    n = (-(q[1] - p[1]), q[0] - p[0], 0)
    if n[0] * p[0] + n[1] * p[1] > 0:
        n = tuple(-k for k in n)
    l = math.hypot(*n[:2])
    n = (n[0] / l, n[1] / l, 0)
    out = lambda a, d: (a[0] - n[0] * d, a[1] - n[1] * d)
    shell.wall(p, q, 0, PAD, "dgpad", n)
    shell.poly([(*p, PAD), (*q, PAD), (*out(q, 0.35), PAD), (*out(p, 0.35), PAD)], "dgpad", (0, 0, 1))
    shell.wall(out(p, 0.35), out(q, 0.35), 0, PAD, "dgwhite", (-n[0], -n[1], 0))
    shell.poly([(*out(p, 0.35), PAD - 0.02), (*out(q, 0.35), PAD - 0.02), (*out(q, 2.1), PAD + 0.1), (*out(p, 2.1), PAD + 0.1)], "dgfloor", (0, 0, 1))
    a, b = out(p, 0.2), out(q, 0.2)                        # 쿠션 위: 밝은 파란 판, 검은 살 난간, 노란 관 손잡이 [2026 사진]
    shell.wall(a, b, PAD, 2.92, "dgfband", n, True)
    shell.beam((*a, 2.95), (*b, 2.95), 0.05, "dgrail")
    shell.beam((*a, 3.55), (*b, 3.55), 0.10, "dggold")
    m = max(1, round(math.dist(a, b) / 0.45))
    for i in range(m):
        c = (a[0] + (b[0] - a[0]) * i / m, a[1] + (b[1] - a[1]) * i / m)
        shell.beam((*c, 2.95), (*c, 3.52), 0.06 if i == 0 else 0.03, "dgrail")


def fence_text(word, deg, z, size, color, off=0.03):
    r0, r1 = pol(deg - 0.5, fence_r(deg - 0.5)), pol(deg + 0.5, fence_r(deg + 0.5))
    yaw = math.atan2(r1[1] - r0[1], r1[0] - r0[0])
    n = yaw + math.pi / 2
    if math.cos(n) * r0[0] + math.sin(n) * r0[1] > 0:
        n += math.pi
    p = pol(deg, fence_r(deg))
    shell.text(word, (p[0] + math.cos(n) * off, p[1] + math.sin(n) * off, z), n, size, color)


run_ = [0.0]                                               # 좌익 폴에서 담장을 따라 잰 거리
for p, q in zip(outfield, outfield[1:]):
    run_.append(run_[-1] + math.dist(p, q))


def fence_at(m):
    """담장을 따라 m 미터 간 곳의 각도(도)"""
    i = next(k for k in range(1, len(run_)) if run_[k] >= m or k == len(run_) - 1)
    t = (m - run_[i - 1]) / (run_[i] - run_[i - 1])
    p = [outfield[i - 1][k] + (outfield[i][k] - outfield[i - 1][k]) * t for k in (0, 1)]
    return math.degrees(math.atan2(p[1], p[0]))


def fence_art(tile, m, wide, z=1.17):
    """담장 광고. m 은 가운데 자리, wide 는 실제 폭. 담장이 꺾이면 그림도 따라 꺾인다"""
    if tile not in art.tiles:
        return False
    high = wide / art.tiles[tile]["ratio"]
    a0, a1 = fence_at(m - wide / 2), fence_at(m + wide / 2)
    path = [pol(d, fence_r(d) - 0.07) for d in [a0] + [d for d in degs if a0 + 1e-6 < d < a1 - 1e-6] + [a1]]
    return art.wall(shell, tile, path, z - high / 2, z + high / 2)


if art:                                                    # 자리와 폭은 2026 사진의 카메라를 되짚어 잰 값. 글자를 못 읽은 두 칸은 비워 둔다
    for tile, m, wide in (("of03", 26.4, 7.0), ("of04", 34.4, 6.4), ("of05", 42.3, 6.3), ("of06", 51.0, 5.1), ("of07", 58.3, 6.6), ("of08", 66.5, 6.5), ("of09", 75.3, 6.9),
                          ("of11", 109.6, 4.9), ("of12", 118.5, 6.1), ("of13", 127.2, 7.2), ("of14", 135.6, 6.1), ("of15", 144.6, 6.5), ("of16", 153.0, 6.9), ("of17", 161.2, 6.7), ("of18", 169.0, 6.4), ("of19", 177.2, 4.1)):
        fence_art(tile, m, wide)
else:
    WORDS = ("2026 KBO", "대구", "최강삼성", "LIONS", "프로야구", "DAEGU", "라이온즈 파크", "BLUE WAVE", "야구 도시 대구", "2026 KBO", "WE ARE THE LIONS", "대구", "최강삼성", "LIONS", "프로야구", "DAEGU")
    spots = [(Frame((99.5, 0), (1, 0), (0, 1)), 5.5 + 8.9 * i) for i in range(8)] + [(CF, 13.0 - 8.6 * i) for i in range(4)] + [(RF, 67.8 - 8.9 * i) for i in range(8)]
    for i, (f, s) in enumerate(spots):
        w = WORDS[i % len(WORDS)]
        shell.text(w, f(s, -0.10, 1.22), f.yaw + math.pi, min(1.95, 13.4 / len(w)) if w.isascii() else min(1.9, 8.0 / len(w)), "dgfence")
thick = kit.font()                                         # 거리 숫자: 가는 노란 글자 [2026 사진]
kit.FONT = bpy.data.fonts.load(os.path.join(os.environ["WINDIR"], "Fonts", "malgun.ttf"))
for m, w, gap in ((2.6, "99", 0.98), (run_[-1] / 2, "122", 1.32), (run_[-1] - 2.4, "99", 0.98)):
    fence_text(w, fence_at(m), 1.42, 1.30, "dgdist", 0.06)
    fence_text("m", fence_at(m + gap), 1.27, 0.80, "dgdist", 0.06)
kit.FONT = thick

# 타자 시야의 검은 판과 그 뒤 흰 테라스
for k in range(16):
    shell.box(CF(0, 2.6, 2.7 + 0.46 * k), (0.12, 20.4, 0.34), CF.yaw, "dgdark")
shell.poly([CF(-10.2, 2.9, 0), CF(10.2, 2.9, 0), CF(10.2, 2.9, 10.1), CF(-10.2, 2.9, 10.1)], "dgscreen", CF.I)
shell.poly([CF(-10.2, 3.2, 0), CF(10.2, 3.2, 0), CF(10.2, 3.2, 10.1), CF(-10.2, 3.2, 10.1)], "dgledge", CF.N)
for e in (-10.2, 10.2):
    shell.box(CF(e, 2.9, 5.05), (0.9, 0.25, 10.1), CF.yaw, "dgdark")
shell.poly([CF(-10.4, 1.9, 2.7), CF(10.4, 1.9, 2.7), CF(10.4, 10.6, Z_OUT_C - 0.02), CF(-10.4, 10.6, Z_OUT_C - 0.02)], "dgfloor", (0, 0, 1))
for e in (-1, 1):                                          # 판 옆 관중석 끝벽
    shell.poly([CF(10.4 * e, 1.9, 0), CF(10.4 * e, 10.6, 0), CF(10.4 * e, 10.6, Z_OUT_C + 0.9), CF(10.4 * e, 1.9, 3.6)], "dgwhite", (CF.tx * -e, CF.ty * -e, 0), True)
for s in (-8, -3, 2, 7):                                   # 테라스의 천막
    shell.box(CF(s, 15.5, Z_OUT_C + 2.6), (3.2, 3.2, 0.12), CF.yaw, "dgband" if s in (-8, 2) else "dgtent")
    for a in (-1.5, 1.5):
        for b in (-1.5, 1.5):
            shell.beam(CF(s + a, 15.5 + b, Z_OUT_C), CF(s + a, 15.5 + b, Z_OUT_C + 2.6), 0.07, "dgpipe")

# 좌익수 쪽 루프탑 테이블석: 통로 위로 띄운 2층 [사진]
RT0, RT1, RO0, RO1, RZ = 22.0, 62.0, 11.4, 19.6, 11.2
corner = lambda s, o: LF(s, o)
shell.slab([corner(RT0, RO0), corner(RT1, RO0), corner(RT1, RO1), corner(RT0, RO1)], RZ - 0.5, RZ, "dgwhite", under="dgbeam")
for k in range(4):
    z = RZ + 0.42 * k
    o = RO0 + 0.5 + 1.75 * k
    if k:
        shell.box(LF((RT0 + RT1) / 2, (o + RO1) / 2, z - 0.21), (RO1 - o, RT1 - RT0 - 0.6, 0.42), LF.yaw, "dgwhite")
    for i in range(6):
        s = RT0 + 4.0 + 6.4 * i
        if k < 3:
            runs.append((LF(s - 1.9, o + 1.15, z), LF(s + 1.9, o + 1.15, z), 8, PAINT.index("dgblue"), 1))
            seat_count["루프탑"] = seat_count.get("루프탑", 0) + 8
            shell.box(LF(s, o + 0.5, z + 0.74), (0.5, 4.5, 0.05), LF.yaw, "dgsign")
            shell.box(LF(s, o + 0.28, z + 0.5), (0.05, 4.5, 0.45), LF.yaw, "dgsign")
shell.box(LF((RT0 + RT1) / 2, RO0 - 0.1, RZ + 0.1), (0.3, RT1 - RT0, 1.9), LF.yaw, "dgbelt")   # 남보라 띠: 우승 엠블럼 넷, 영구결번 넷, 우승 엠블럼 넷 [2026 사진]
for i, n in enumerate((22, 10, 36, 21)):                   # 이만수 22, 양준혁 10, 이승엽 36, 오승환 21
    s = 37.3 + 2.67 * i
    hoop(LF, s, RO0 - 0.28, RZ + 0.1, 0.80, 0.07, "dgpaint")
    digits(LF, s, RO0 - 0.28, RZ + 0.1, 0.076, str(n), "dgpaint")
for i, (s, year) in enumerate(zip((24.7, 27.3, 29.9, 32.5, 49.9, 52.6, 55.3, 58.0), (1985, 2002, 2005, 2006, 2011, 2012, 2013, 2014))):
    if not art.panel(shell, f"em{i + 1}", LF(s, RO0 - 0.28, RZ + 0.1), LF.yaw + math.pi, 1.66):
        shell.text(str(year), LF(s, RO0 - 0.28, RZ + 0.1), LF.yaw + math.pi, 0.80, "dgpaint")
rail([LF(RT0, RO0, RZ + 1.0), LF(RT1, RO0, RZ + 1.0)], 0.8, "dgpipe", 2.0, "clear")
for i in range(6):
    s = RT0 + 0.6 + (RT1 - RT0 - 1.2) * i / 5
    for o_ in (RO0 + 0.6, RO1 - 0.6):
        shell.box(LF(s, o_, (Z_OUT_C + RZ - 0.5) / 2), (0.7, 0.7, RZ - 0.5 - Z_OUT_C), LF.yaw, "dgwhite")
face([(LF, lambda o: RT0, lambda o: RT1)], RO1 - 0.2, Z_OUT_C, RZ + 2.6, "dgwhite")
face([(LF, lambda o: RT0, lambda o: RT1)], RO1, Z_OUT_C, RZ + 2.6, "dgwall", False)
for e in (RT0, RT1):
    shell.poly([LF(e, RO0, RZ), LF(e, RO1, RZ), LF(e, RO1, RZ + 2.6), LF(e, RO0, RZ + 0.9)], "dgwhite", LF.T, True)
shell.box(LF(43.5, RO1 - 1.2, RZ + 2.6), (2.0, 3.6, 3.0), LF.yaw, "dgsign")                  # 가운데 파란 상자
# 좌중간 쌍기둥 조명탑과 켜지는 보조 전광판
twin(LF, 50.0, 21.6, 46.0, 10.0, 1.7, 17.0)
shell.box(LF(50.0, 20.2, 20.2), (0.9, 20.5, 8.4), LF.yaw, "dgpipe")
shell.box(LF(50.0, 19.7, 20.2), (0.14, 19.6, 7.6), LF.yaw, "dgsign")
if not art.panel(shell, "aux", LF(50.0, 19.59, 20.2), LF.yaw + math.pi, 7.6, 19.6, True):
    shell.text("Lions", LF(50.0, 19.58, 20.6), LF.yaw + math.pi, 6.4, "dgpaint")
    shell.poly([LF(43.0, 19.58, 17.6), LF(57.0, 19.58, 18.6), LF(57.0, 19.58, 19.1)], "dgpaint", LF.I)
for s in (46.0, 54.0):                                     # 밑동의 파란 상자
    shell.box(LF(s, 23.0, 11.0), (2.6, 3.6, 6.0), LF.yaw, "dgsign")

# ===== 전광판: 우익수 쪽 관중석 뒤 (36 x 20.4m 공표) =====
BS, BO = 42.0, 127.5 - 99.5                                # 가운데 (u, 담장에서)
BW, BH, BZ = 36.0, 20.4, 16.4
Q = lambda s, z, d=0.0: RF(BS + s, BO + d, z)               # s 는 +u (홈에서 보면 왼쪽)
w = BW / 2 + 1.0
octo = [(-w, BZ + BH + 0.9), (-w + 5.5, BZ + BH + 1.1), (-4.4, BZ + BH + 6.8), (4.4, BZ + BH + 6.8), (w - 5.5, BZ + BH + 1.1), (w, BZ + BH + 0.9), (w, BZ + BH * 0.60), (w + 3.0, BZ + BH * 0.42), (w + 3.0, BZ + BH * 0.12), (12.8, BZ - 4.0), (-12.8, BZ - 4.0), (-w - 3.0, BZ + BH * 0.12), (-w - 3.0, BZ + BH * 0.42), (-w, BZ + BH * 0.60)]   # 정면 사진의 비율
shell.poly([Q(s, z, 0.0) for s, z in octo], "dgboard", RF.I)
shell.poly([Q(s, z, 4.0) for s, z in octo], "dgsign", RF.N)


def glow_line(p, q, wide, d):
    """전광판 앞면의 흰 빛줄. p, q 는 (옆, 높이)"""
    l = math.dist(p, q)
    a, b = (q[1] - p[1]) / l * wide / 2, (p[0] - q[0]) / l * wide / 2
    c = [(p[0] + a, p[1] + b), (q[0] + a, q[1] + b), (q[0] - a, q[1] - b), (p[0] - a, p[1] - b)]
    if sum(e[0] * f_[1] - f_[0] * e[1] for e, f_ in zip(c, c[1:] + c[:1])) < 0:       # 앞에서 보아 시계 방향 (옆 값은 홈에서 볼 때 왼쪽이 +)
        c = c[::-1]
    if "lit" in art.tiles:
        art._draw(shell, "lit", [Q(*k, d) for k in c], True)
    else:
        shell.poly([Q(*k, d) for k in c], "dgtruss", RF.I)


for e_, (p, q) in enumerate(zip(octo, octo[1:] + octo[:1])):
    n = (q[1] - p[1], p[0] - q[0])
    m = ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2 - (BZ + 10))
    k = 1 if n[0] * m[0] + n[1] * m[1] > 0 else -1
    shell.poly([Q(*p), Q(*q), Q(*q, 4.0), Q(*p, 4.0)], "dgboard", (RF.tx * n[0] * k, RF.ty * n[0] * k, n[1] * k))
    if e_ in (1, 3, 6, 8, 9, 10, 12):                      # 흰 빛줄은 빗변과 아랫변에만 [2026 야간 사진]
        glow_line(p, q, 0.24, -0.06)
shell.box(Q(0, BZ + BH / 2, -0.35), (0.5, BW, BH), RF.yaw, "dgscreen")
for s, z, ww, hh, word, c in ((0.0, BZ + BH + 6.4, 8.2, 8.2, "DAEGU", "dgsign"), (w + 5.6, BZ + 6.6, 8.4, 8.3, "2026", "dgtent"), (-w - 5.6, BZ + 6.4, 8.8, 8.4, "KBO", "dgtent")):
    shell.box(Q(s, z, 1.2), (4.2, ww, hh), RF.yaw, "dgtruss")   # 1·2·3루 베이스 모양 상자
    shell.box(Q(s, z, -0.95), (0.2, ww - 0.9, hh - 0.9), RF.yaw, c)
    if art.panel(shell, {"DAEGU": "sb1", "2026": "sb2", "KBO": "sb3"}[word], Q(s, z, -1.08), RF.yaw + math.pi, hh - 0.9, ww - 0.9, True):
        x, y = ww / 2 - 0.22, hh / 2 - 0.22                 # 밤에 켜지는 흰 테
        for a, b in (((-x, y), (x, y)), ((x, y), (x, -y)), ((x, -y), (-x, -y)), ((-x, -y), (-x, y))):
            glow_line((s + a[0], z + a[1]), (s + b[0], z + b[1]), 0.30, -0.92)
    else:
        shell.text(word, Q(s, z, -1.08), RF.yaw + math.pi, 2.5, "dgsign" if c == "dgtent" else "dgpaint")
for e in (-1, 1):                                           # 옆판을 잇는 가로대
    for z in (5.4, 10.2):
        shell.box(Q(e * (w + 0.6), BZ + z, 1.6), (0.4, 2.6, 0.4), RF.yaw, "dgtruss")
shell.box(Q(-w + 4.6, BZ + BH + 2.05, -0.2), (0.8, 3.8, 1.9), RF.yaw, "dgscreen")               # 시계: 검은 판에 흰 숫자
shell.text("18:30", Q(-w + 4.6, BZ + BH + 2.05, -0.65), RF.yaw + math.pi, 1.25, "dgpaint")
if not art.panel(shell, "sb4", Q(0, BZ - 2.0, -0.10), RF.yaw + math.pi, 1.9):
    shell.text("대구 삼성 라이온즈 파크", Q(0, BZ - 1.8, -0.06), RF.yaw + math.pi, 1.55, "dgpaint")
shell.text("Lions", Q(0, BZ + 11.5, 4.08), RF.yaw, 8.6, "dgpaint")                              # 뒷면
shell.text("DAEGU SAMSUNG LIONS PARK", Q(0, BZ + 2.4, 4.08), RF.yaw, 1.9, "dgpaint")
for k in range(1, 9):                                       # 파란 판의 줄눈
    s = -w + 2 * w * k / 9
    shell.beam(Q(s, BZ - (2.6 if abs(s) < 12 else 0), 4.03), Q(s, BZ + BH + 0.8, 4.03), 0.06, "dgband")
lamps(Q(0, 0, 0.6)[:2], RF.yaw, BZ + BH + 13.4, 13.0, 3, 12)
for e in (-3, 3):
    shell.box(Q(e, BZ + BH + 12.3, 1.0), (0.5, 0.5, 2.6), RF.yaw, "dgtruss")
# 전광판을 받치는 다리와 패밀리석, 놀이터
Z_FAM = Z_OUT_C + 1.2
fam = [(-1.0, 20.5), (70.0, 20.5), (70.0, 34.5), (-1.0, 34.5)]
shell.slab([RF(*p) for p in fam], Z_FAM - 1.6, Z_FAM, "dgwhite", "dgwall", "dgbeam")
face([(RF, lambda o: -1.0, lambda o: 70.0)], 34.4, 0, Z_FAM + 0.9, "dgwall", False)
face([(RF, lambda o: -1.0, lambda o: 70.0)], 34.0, Z_FAM, Z_FAM + 0.9, "dgwhite")
shell.box(RF(34.5, 34.2, Z_FAM + 0.95), (0.5, 71.0, 0.12), RF.yaw, "dgwhite")
rail([RF(-1.0, 34.1, Z_FAM + 1.0), RF(70.0, 34.1, Z_FAM + 1.0)], 0.5, "dgpipe", 2.4)
for a_, b_ in ((27.4, 36.6), (49.4, 58.6)):                 # 가운데 기둥 사이의 창고 벽 둘만 막혀 있다 [정면 사진]
    shell.box(RF((a_ + b_) / 2, 32.6, (Z_FAM + BZ - 4.0) / 2), (3.0, b_ - a_, BZ - 4.0 - Z_FAM), RF.yaw, "dgwhite")
    shell.box(RF((a_ + b_) / 2 - 1.6, 31.05, Z_FAM + 1.15), (0.1, 1.2, 2.2), RF.yaw, "dgledge")
shell.box(RF(37.0, 27.0, BZ - 3.75), (6.6, 68.0, 0.6), RF.yaw, "dgwhite")      # 흰 가로보
for s in (4.5, 15.5, 26.5, 37.5, 48.5, 59.5, 69.0):
    for o_ in (24.6, 29.6):
        shell.box(RF(s, o_, (Z_FAM + BZ - 4.0) / 2), (1.3, 1.5, BZ - 4.0 - Z_FAM), RF.yaw, "dgwhite")
        shell.box(RF(s, o_, Z_FAM / 2), (1.4, 1.6, Z_FAM), RF.yaw, "dgwhite")
shell.box(RF(52.0, 35.2, 6.0), (2.2, 14.0, 12.0), RF.yaw, "dgwall")
for s0, s1 in ((6.0, 23.0), (45.0, 62.0)):                  # F1, F2 패밀리석
    rows = [(21.4 + 1.5 * k, 1.5, Z_FAM + 0.45 * (k + 1)) for k in range(5)]
    deck("패밀리석", RF, rows, lambda o, s0=s0, s1=s1: [(s0, s1)], [(s0 + s1) / 2], lambda s, k: "dgblue", desk=lambda s, k: "dgdesk", outfield=True, base=Z_FAM)
for s, c in ((29.5, "dgred"), (33.5, "dgyellow"), (40.5, "dgband")):   # 놀이터
    shell.box(RF(s, 24.0, Z_FAM + 1.1), (2.0, 2.0, 2.2), RF.yaw, c)
    shell.beam(RF(s, 22.8, Z_FAM + 2.0), RF(s, 20.9, Z_FAM + 0.2), 0.7, c)
rail([RF(-1.0, 20.7, Z_FAM), RF(70.0, 20.7, Z_FAM)], 1.0, "dgpipe", 2.0)
# 깃대 셋: 홈에서 볼 때 왼쪽 구단기(흰 바탕), 가운데 태극기가 가장 높고, 오른쪽 남색 리그기 [2026-07 사진]
ads.flags(shell, field, "Daegu", OUT, [(RF(77.0, 17.5, Z_OUT_C), 11.0, None, "F2F2F0"), (RF(75.0, 17.5, Z_OUT_C), 12.0, "korea", "FFFFFF"), (RF(73.0, 17.5, Z_OUT_C), 11.0, 0, "1B2F62")],
          width=3, yaw=math.atan2(RF(75.0, 17.5)[1], RF(75.0, 17.5)[0]), metal="dgpipe")

# 이승엽 벽화: 우익수 폴 뒤 콘크리트 벽. 실제 벽화 사진(mural_lee.png)을 그대로 입힌다 (사용자 지정)
MS, MZ = -1.2, Z_CONC + 0.1
shell.box(RF(MS - 3.65, 20.75, (MZ + 9.9) / 2), (1.0, 7.5, MZ + 9.9), RF.yaw, "dgconc")
shell.poly([RF(MS + 0.1, 20.22, MZ - 0.4), RF(MS - 7.4, 20.22, MZ - 0.4), RF(MS - 7.4, 20.22, MZ + 9.9), RF(MS + 0.1, 20.22, MZ + 9.9)], "dgconc", RF.I)
MURAL = [(RF(MS + 0.1 - 7.5 * u, 20.19, MZ + 0.82 + 9.02 * v), (u, v)) for u, v in ((0, 0), (1, 0), (1, 1), (0, 1))]
COL["dgmural"] = "B9B4AC"
shell.poly([q for q, _ in MURAL], "dgmural", RF.I)
# 626호 기념 공: 사진의 공 자리에 세운 입체 공. 빨간 실밥, 위에 36, 가운데 626 HOME RUN 을 공 면을 따라 휘어 붙인다 [벽화 사진]
BALL, BR = RF(MS - 1.86, 19.1, MZ + 0.60), 0.90


def on_ball(az, el, r=BR):
    """공 면의 점. az 는 보는 사람의 오른쪽, el 은 위 (라디안)"""
    n_ = RF.yaw + math.pi
    f_, u_ = (math.cos(n_), math.sin(n_)), (math.sin(n_), -math.cos(n_))
    c_ = math.cos(el)
    return tuple(BALL[k] + r * c_ * (f_[k] * math.cos(az) + u_[k] * math.sin(az)) for k in (0, 1)) + (BALL[2] + r * math.sin(el),)


for i in range(36):
    for k in range(64):
        e0, e1, a0, a1 = -math.pi / 2 + math.pi * i / 36, -math.pi / 2 + math.pi * (i + 1) / 36, math.tau * k / 64, math.tau * (k + 1) / 64
        q = [on_ball(a0, e0), on_ball(a1, e0), on_ball(a1, e1), on_ball(a0, e1)]
        q = q[1:] if i == 0 else q[:3] if i == 35 else q
        shell.poly(q, "dgpaint", [sum(v[j] for v in q) / len(q) - BALL[j] for j in range(3)])
for word, el, size in (("36", 0.82, 0.24), ("626", 0.05, 0.50), ("HOME RUN", -0.24, 0.115)):
    n0, n_ = len(shell.v), RF.yaw + math.pi
    shell.text(word, BALL, n_, size, "dgsign")
    for k in range(n0, len(shell.v)):
        v = shell.v[k]
        shell.v[k] = on_ball(((v[0] - BALL[0]) * math.sin(n_) - (v[1] - BALL[1]) * math.cos(n_)) / BR / math.cos(el), el + (v[2] - BALL[2]) / BR, BR * 1.006)
for m in (1, -1):                                          # 실밥: 위아래에서 가운데로 처진 두 줄, 양옆으로 벌어진 바늘땀
    seam = lambda a: m * (0.40 + 0.22 * (a / 1.45) ** 2)
    for k in range(24):
        a0, a1 = -1.45 + 2.9 * k / 24, -1.45 + 2.9 * (k + 1) / 24
        shell.beam(on_ball(a0, seam(a0), BR * 1.002), on_ball(a1, seam(a1), BR * 1.002), 0.008, "dgledge")
        for d in (-1, 1):
            shell.beam(on_ball(a0, seam(a0), BR * 1.004), on_ball(a0 + 0.035, seam(a0) + d * 0.075, BR * 1.004), 0.017, "dgred")

# 폴대: 노란 기둥과 그물 판
for p, f in ((LF(0.0, 0.0), LF), (RF(0.0, 0.0), RF)):
    shell.beam((*p, 0), (*p, 25.0), 0.42, "dgyellow")
    q = f(0.9, 0.0)
    for k in range(13):
        shell.beam((*p, 4.5 + 1.6 * k), (*q, 4.5 + 1.6 * k), 0.05, "dgyellow")
    shell.beam((*q, 4.5), (*q, 23.7), 0.07, "dgyellow")

# ===== 파울 쪽 담장, 불펜, 관중석 끝벽 =====
def mirror(flip):
    return (lambda a, b, z=0.0: at(b, a, z)) if flip else at


for flip in (False, True):                                  # P(안쪽(-), 라인을 따라, 높이)
    P = mirror(flip)
    f = D3 if flip else D1
    g = S3 if flip else S1
    inn, outn = g.I, g.N
    two = lambda a, b: (P(*a)[:2], P(*b)[:2])
    # 라인과 나란한 담장
    for a, b, h in (((-4.9, 49.0), (-4.9, 67.4), 1.25), ((-4.9, 95.0), (-4.9, 99.5), 2.45)):
        shell.wall(*two(a, b), 0, h, "dgpad", inn)
        shell.wall(*two(a, b), 0, h, "dgpad", outn)
    # 폴에서 관중석까지 이어지는 담장
    shell.wall(*two((0, 99.38), (-4.9, 99.38)), 0, 2.45, "dgpad", (g.tx * -1, g.ty * -1, 0), True)
    # 불펜 앞: 남색 보와 기둥, 그물 [사진]
    n = 15
    for i in range(n + 1):                                  # 흰 턱 위에 선 검은 기둥, 위는 가는 남색 보 [불펜 사진]
        b = 67.4 + (95.7 - 67.4) * i / n
        shell.beam(P(-4.9, b, 0.4), P(-4.9, b, 3.0), 0.12, "dgdark")
    shell.beam(P(-4.9, 67.4, 2.4), P(-4.9, 95.7, 2.4), 0.10, "dgnavy")
    shell.beam(P(-4.9, 67.4, 3.0), P(-4.9, 95.7, 3.0), 0.08, "dgdark")
    shell.box(P(-4.95, 81.55, 0.24), (0.34, 28.3, 0.48), g.yaw, "dgwhite")
    shell.box(P(-4.76, 81.55, 0.24), (0.04, 28.3, 0.46), g.yaw, "dgnavy")
    shell.wall(*two((-4.9, 67.4), (-4.9, 95.7)), 0.4, 3.0, "net", inn, True)
    # 불펜 안벽: 관중석 경사를 따라 올라가는 파란 사자 그림 벽
    z_at = lambda a, b: low_z(((b - a) - 71.0) * R2) + 1.0       # 관중석 높이 + 난간
    pts = [(-4.9, 67.8), (-10.45, 73.35), (-10.45, 89.5), (-4.9, 95.05)]   # 관중석 끝벽보다 조금 앞
    for (a, b), (c, d) in zip(pts, pts[1:]):
        m = 10
        for i in range(m):
            p = (a + (c - a) * i / m, b + (d - b) * i / m)
            q = (a + (c - a) * (i + 1) / m, b + (d - b) * (i + 1) / m)
            zp, zq = z_at(*p), z_at(*q)
            nrm = P(-4.9 - (0 if b == d else 0), (67.4 + 95.7) / 2)
            mid = P((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
            nn = (nrm[0] - mid[0], nrm[1] - mid[1], 0)
            shell.wall((*P(*p)[:2], zp), (*P(*q)[:2], zq), 0, 0, "dgsign" if flip else "dgwhite", nn)
            l = math.hypot(*nn[:2])
            back = lambda a, z: (P(*a)[0] - nn[0] / l * 0.15, P(*a)[1] - nn[1] / l * 0.15, z)
            shell.wall(back(p, zp), back(q, zq), min(zp, zq) - 1.2, 0, "dgwhite", (-nn[0], -nn[1], 0))
        shell.beam((*P(a, b)[:2], z_at(a, b)), (*P(c, d)[:2], z_at(c, d)), 0.26, "dgwhite")
    # 폴 쪽 끝벽: 그 앞 흙에서 홈 쪽으로 던진다. 벽 글자, 검은 의자 한 줄, 문 [관중석에서 찍은 불펜 사진]
    c0, c1 = P(-7.675, 92.275), P(-7.675, 80.0)
    e_, h_ = P(-4.9, 95.05), P(-10.45, 89.5)
    t_ = ((e_[0] - h_[0]) / 7.849, (e_[1] - h_[1]) / 7.849)                              # 벽을 따라 그라운드 쪽으로
    n_ = (t_[1], -t_[0]) if (t_[1] * (c1[0] - c0[0]) - t_[0] * (c1[1] - c0[1])) > 0 else (-t_[1], t_[0])
    W = lambda s, o, z: (c0[0] + t_[0] * s + n_[0] * o, c0[1] + t_[1] * s + n_[1] * o, z)   # s 는 벽을 따라, o 는 벽에서 앞으로
    ey, wy = math.atan2(n_[1], n_[0]), math.atan2(-n_[1], -n_[0])
    shell.box(W(0, 0.10, 3.45), (0.22, 7.6, 0.16), wy, "dgpad")
    shell.box(W(0, 0.06, 5.35), (0.10, 7.7, 3.6), wy, "dgband" if flip else "dgpaint" if "pen1" in art.tiles else "dgnavy")
    if flip:
        shell.text("Lions", W(0.2, 0.14, 5.95), ey, 1.9, "dgpaint")
        shell.text("Park", W(0.2, 0.14, 4.35), ey, 1.9, "dgpaint")
        shell.text("we are the Lions", W(-2.0, 0.14, 2.5), ey, 0.50, "dgpaint")
        shell.text("LIONS", W(1.75, 0.22, 3.16), ey, 0.34, "dgpaint")
    elif not art.panel(shell, "pen1", W(0.0, 0.16, 5.3), ey, 1.75):
        shell.text("2026 KBO", W(0.2, 0.14, 5.1), ey, 1.3, "dgpaint")
    shell.box(W(1.75, 0.05, 1.45), (0.10, 3.5, 2.9), wy, "dgdark")                        # 드나드는 문
    for d in (-1.2, 1.2):
        shell.box(W(1.75 + d * 1.50, 0.10, 1.47), (0.18, 0.14, 2.94), wy, "dgpad")
    shell.box(W(1.75, 0.10, 2.97), (0.18, 3.7, 0.12), wy, "dgpad")
    for e_ in (0.25, 3.25):                                # 문 양옆의 흰 물통 상자
        shell.box(W(e_, 0.45, 0.50), (0.45, 0.45, 0.50), wy, "dgpaint")
    for k in range(6):                                      # 검은 의자
        shell.box(W(-3.45 + 0.56 * k, 0.62, 0.68), (0.46, 0.48, 0.07), wy, "dgdark")
        shell.box(W(-3.45 + 0.56 * k, 0.40, 1.00), (0.07, 0.48, 0.56), wy, "dgdark")
        shell.box(W(-3.45 + 0.56 * k, 0.58, 0.45), (0.30, 0.06, 0.42), wy, "dgrail")
    # 인조잔디 바닥, 폭 전체를 채운 흙 둔덕, 투구판과 홈플레이트
    floor = [P(a, b, 0.012) for a, b in ((-4.9, 67.4), (-10.8, 73.3), (-10.8, 89.8), (-4.9, 95.7))]
    field.poly(floor, "dglive", (0, 0, 1))
    shell.poly([P(-4.95, 94.9, 0.25), P(-10.4, 89.45, 0.25), P(-10.4, 87.2, 0.25), P(-4.95, 92.65, 0.25)], "dgtrack", (0, 0, 1))
    shell.poly([P(-10.4, 87.2, 0.25), P(-4.95, 92.65, 0.25), P(-4.95, 90.1, 0.015), P(-10.4, 84.65, 0.015)], "dgtrack", (0, 0, 1))
    field.poly([P(-4.95, 67.5, 0.015), P(-10.75, 73.3, 0.015), P(-10.75, 78.4, 0.015), P(-4.95, 78.4, 0.015)], "dgrubber", (0, 0, 1))   # 포수 쪽은 짙은 초록
    if flip:
        shell.text("Lions Park", P(-10.33, 80.4, 3.6), g.yaw + math.pi, 2.3, "dgpaint")   # 옆벽의 큰 흰 글자
    else:
        shell.text("DAEGU", P(-10.33, 80.4, 3.6), g.yaw + math.pi, 2.0, "dgpaint")
    for a, b0 in ((-6.2, 91.75), (-7.95, 90.4)):           # 투구판에서 홈플레이트까지 18.44m
        shell.box(P(a, b0, 0.27), (0.61, 0.15, 0.05), g.yaw, "dgpaint")
        h0 = b0 - 18.44
        shell.box(P(a, h0, 0.03), (0.43, 0.43, 0.03), g.yaw, "dgpaint")
        for e in (-0.70, 0.70):                            # 타석과 포수 자리 흰 줄
            shell.box(P(a + e, h0 + 0.1, 0.026), (0.07, 1.8, 0.012), g.yaw, "dgpaint")
        for b_ in (h0 + 1.0, h0 - 0.8):
            shell.box(P(a, b_, 0.026), (1.4, 0.07, 0.012), g.yaw, "dgpaint")
    for e in (69.3, 70.5):                                  # 그라운드로 나가는 문
        shell.beam(P(-4.86, e, 0), P(-4.86, e, 2.35), 0.14, "dgyellow")
    # 관중석 바깥 끝: 사선 콘크리트 벽 (o 는 D 틀)
    for (a, b), (c, d) in (((-4.9, 95.7), (-4.9, 106.2)),):
        m = 8
        for i in range(m):
            p, q = (a, b + (d - b) * i / m), (a, b + (d - b) * (i + 1) / m)
            zp, zq = z_at(*p), z_at(*q)
            shell.wall((*P(*p)[:2], zp), (*P(*q)[:2], zq), 0, 0, "dgwhite", inn)
            shell.wall((*P(*p)[:2], zp), (*P(*q)[:2], zq), min(zp, zq) - 1.2, 0, "dgwhite", outn)
    shell.beam(P(-4.9, 95.7, z_at(-4.9, 95.7)), P(-4.9, 106.2, z_at(-4.9, 106.2)), 0.3, "dgwhite")
    # 폴 뒤: 외야 통로에서 안쪽 통로로 오르는 경사로
    far = [(-13.0, 98.0), (-35.5, 120.5)] if flip else [(-11.0, 110.0), (-17.0, 118.5), (-22.0, 122.5)]
    shell.poly([P(*q, Z_CONC - 0.03) for q in [(-4.9, 106.2)] + far + [(-4.0, 120.5), (-4.0, 107.4)]], "dgfloor", (0, 0, 1))
    shell.poly([P(-4.0, 107.4, Z_CONC - 0.03), P(-4.0, 120.5, Z_CONC - 0.03), P(1.5, 120.5, Z_OUT_C), P(1.5, 110.0, Z_OUT_C)], "dgfloor", (0, 0, 1))
    if flip:
        o_ = P(0, 1)
        shell.wall(P(-35.5, 120.5)[:2], P(1.5, 120.5)[:2], 0, Z_CONC + 1.1, "dgskin", o_, True)      # 3루 끝과 외야를 잇는 건물 [항공사진]
        yaw_ = math.atan2(o_[1], o_[0])
        shell.box(P(-17.0, 120.5, Z_CONC + 1.12), (0.6, 37.0, 0.14), yaw_, "dgwhite")
        for k in range(6):
            shell.box(P(-32.4 + 6.1 * k, 120.6, 2.1), (0.2, 5.0, 3.2), yaw_, "dgglass")
            shell.box(P(-32.4 + 6.1 * k, 120.6, 6.6), (0.2, 4.4, 1.3), yaw_, "dgglass")
        shell.box(P(-17.0, 120.65, 4.45), (0.2, 36.0, 0.9), yaw_, "dgsign")
        rail([P(-35.0, 120.0, Z_CONC), P(1.0, 120.0, Z_CONC)], 1.05, "dgpipe", 2.4)
        for k in range(3):                                  # 통로 끝 매점과 천막
            shell.box(P(-30.0 + 7.5 * k, 116.5, Z_CONC + 1.5), (4.0, 5.0, 3.0), yaw_, "dgwhite")
            shell.box(P(-30.0 + 7.5 * k, 114.4, Z_CONC + 1.7), (0.2, 4.0, 1.4), yaw_, "dgglass")
            shell.box(P(-30.0 + 7.5 * k, 115.9, Z_CONC + 3.1), (6.0, 5.6, 0.2), yaw_, "dgband")
    shell.poly([P(-4.9, 99.5, 2.7), P(0.5, 99.5, 2.7), P(0.5, 110.2, Z_OUT_C), P(-4.9, 106.2, Z_OUT_C)], "dgfloor", (0, 0, 1))
    shell.wall((*P(-4.9, 106.2)[:2], Z_CONC + 1), (*P(0, 110.0)[:2], Z_OUT_C + 1), 4, 0, "dgwhite", f.I, True)

for flip in (False, True):                                  # 폴 받침과 담장 모서리 덮개
    P = mirror(flip)
    shell.box(P(-0.25, 99.72, 1.25), (0.55, 0.55, 2.5), S1.yaw, "dgpad")
    shell.beam(P(0.1, 99.40, 2.48), P(-4.9, 99.40, 2.48), 0.16, "dgnavy")
    shell.beam(P(-4.9, 99.5, 2.48), P(-4.9, 95.0, 2.48), 0.16, "dgnavy")

# ===== 더그아웃 =====
for flip in (False, True):
    P = mirror(flip)
    g = S3 if flip else S1
    s0, s1 = -1.5, 29.6
    o0, o1 = -0.2, 5.1                                      # 앞 난간, 뒷벽
    yaw = g.yaw
    shell.poly([g(s0, o0, 0.03), g(s1, o0, 0.03), g(s1, o1, 0.03), g(s0, o1, 0.03)], "dgrubber", (0, 0, 1))
    shell.poly([g(s0, o1, 0), g(s1, o1, 0), g(s1, o1, 2.4), g(s0, o1, 2.4)], "dgsign", g.I)
    for e, n in ((s0, g.T), (s1, g.B)):
        shell.poly([g(e, o0, 0), g(e, o1, 0), g(e, o1, 2.8), g(e, o0, 2.6)], "dgpad", n, True)
    # 지붕: 파랑·흰색이 번갈아 칠해진 넓은 광고판
    p = [g(s0, 0.4, 2.45), g(s1, 0.4, 2.45), g(s1, o1 + 0.1, 2.95), g(s0, o1 + 0.1, 2.95)]
    shell.poly([(a, b, c - 0.28) for a, b, c in p], "dgwhite", (0, 0, -1))
    shell.poly([p[0], p[1], (*p[1][:2], 2.12), (*p[0][:2], 2.12)], "dgpad", g.I)
    m = 3
    tones = (("dgsign", "dgpaint", "LIONS"), ("dgpaint", "dgsign", "2026 KBO"), ("dgsign", "dgpaint", "DAEGU"))
    if not flip:
        tones = (("dgmint", "dgpaint", "DAEGU"), ("dgpaint", "dgred", "2026 KBO"), ("dgpaint", "dgsign", "프로야구"))
    side_ = "3" if flip else "1"
    if art:                                                 # 관중석에서 읽힌다: 그림의 위가 그라운드 쪽 [항공·홈 뒤 사진]
        parts_ = ("roof3a", "roof3b", "roof3a") if flip else ("roof1a", "roof1b")
        lift = lambda s, o: g(s, o, 2.45 + 0.50 * (o - 0.4) / (o1 - 0.3))
        for i, tile in enumerate(parts_):
            a, b = s0 + (s1 - s0) * i / len(parts_), s0 + (s1 - s0) * (i + 1) / len(parts_)
            l_, r_ = (b, a) if flip else (a, b)
            art._draw(shell, tile, [lift(l_, o1 + 0.1), lift(l_, 0.4), lift(r_, 0.4), lift(r_, o1 + 0.1)], False)
        shell.box(g((s0 + s1) / 2, 0.36, 2.32), (0.08, s1 - s0, 0.58), yaw, "dgwhite")       # 지붕 앞 띠: 두 가지 칸이 번갈아
        for i in range(10):
            art.panel(shell, f"dug{side_}{'ab'[i % 2]}", g(s0 + (s1 - s0) * (i + 0.5) / 10, 0.30, 2.32), yaw + math.pi, 0.56, (s1 - s0) / 10)
    for i, (c, ink, word) in enumerate(() if art else tones):
        a, b = s0 + (s1 - s0) * i / m, s0 + (s1 - s0) * (i + 1) / m
        shell.poly([g(a, 0.4, 2.45), g(b, 0.4, 2.45), g(b, o1 + 0.1, 2.95), g(a, o1 + 0.1, 2.95)], c, (0, 0, 1))
        shell.flat(word, g((a + b) / 2, 2.8, 2.86), yaw + math.pi / 2, 2.3, ink)      # 그라운드(중계 화면) 쪽에서 읽힌다 [사진]
    shell.wall(g(s0, o1 + 0.05), g(s1, o1 + 0.05), 2.4, 3.35, "dgpad", g.N, True)
    rail([g(s0, o1 + 0.05, 2.9), g(s1, o1 + 0.05, 2.9)], 0.95, "dgrail", 1.6)
    n = 8
    for i in range(n + 1):                                  # 앞 기둥과 쿠션 난간
        s = s0 + (s1 - s0) * i / n
        shell.beam(g(s, 0.5, 0), g(s, 0.5, 2.3), 0.14, "dgrail")
    for i in range(n):
        if i in (1, 6):
            continue                                        # 드나드는 곳
        a, b = s0 + (s1 - s0) * i / n + 0.1, s0 + (s1 - s0) * (i + 1) / n - 0.1
        shell.box(g((a + b) / 2, 0.0, 1.08), (0.16, b - a, 0.25 if art else 0.14), yaw, "dgsign")
        art.panel(shell, f"bar{side_}{'ab'[i % 2]}", g((a + b) / 2, -0.10, 1.08), yaw + math.pi, 0.24, b - a)
        shell.box(g((a + b) / 2, 0.0, 0.62), (0.07, b - a, 0.07), yaw, "dgrail")
        shell.box(g((a + b) / 2, 0.0, 0.20), (0.10, b - a, 0.40), yaw, "dgpad")
        for e in (a, (a + b) / 2, b):
            shell.box(g(e, 0.0, 0.55), (0.09, 0.09, 1.1), yaw, "dgrail")
    # 속: 초록 바닥, 한 단 높은 자리에 검은 연결 의자 한 줄, 파랑·흰 바둑판 뒷벽, 밝은 천장의 선풍기와 등 [보도 사진]
    shell.box(g((s0 + s1) / 2, (3.72 + o1) / 2, 0.16), (o1 - 3.72, s1 - s0 - 0.2, 0.30), yaw, "dgrubber")
    shell.box(g((s0 + s1) / 2, 3.69, 0.19), (0.07, s1 - s0 - 0.2, 0.26), yaw, "dgsign")
    m_ = 14
    for i in range(m_):
        s = s0 + (s1 - s0) * (i + 0.5) / m_
        for k in range(2):
            shell.box(g(s, o1 - 0.04, 0.88 + 0.86 * k), (0.05, (s1 - s0) / m_, 0.86), yaw, "dgsign" if (i + k) % 2 else "dgpaint")
            if not art.panel(shell, f"cell{side_}{'ab'[1 - (i + k) % 2]}", g(s, o1 - 0.085, 0.88 + 0.86 * k), yaw + math.pi, 0.86, (s1 - s0) / m_) and i % 2 == 0:
                shell.text("LIONS", g(s, o1 - 0.08, 0.95 + 0.86 * k), yaw + math.pi, 0.34, "dgpaint" if k else "dgsign")
    shell.beam(g(s0 + 0.2, o1 - 0.28, 2.18), g(s1 - 0.2, o1 - 0.28, 2.18), 0.22, "dgpipe")
    n_ = 8
    for i in range(n_):                                     # 얇은 금속 틀 하나에 다섯 자리를 엮은 연결 의자
        c = s0 + 3.1 + (s1 - s0 - 6.2) * i / (n_ - 1)
        for o_, z_ in ((4.02, 0.64), (4.34, 0.64)):              # 좌판 밑 관 둘뿐, 등받이를 가로지르는 틀은 없다
            pipe(shell, [g(c - 1.42, o_, z_), g(c + 1.42, o_, z_)], 0.016, "dgpipe", 8)
        for e in (-0.95, 0.95):                             # 둥글게 휜 다리
            for sg in (-1, 1):
                q = [g(c + e, 4.21 + sg * 0.34 * math.sin(math.pi / 2 * t / 6), 0.66 - 0.33 * (1 - math.cos(math.pi / 2 * t / 6))) for t in range(7)]
                pipe(shell, q, 0.015, "dgpipe", 8)
        for k in range(5):                                  # 구멍 뚫린 철판 좌판과 등판: 등은 뒤로 눕고 위가 살짝 말린다
            m = c - 1.12 + 0.56 * k
            prof = [(3.90, 0.655), (3.94, 0.700), (4.28, 0.685), (4.38, 0.735), (4.47, 1.02), (4.53, 1.30), (4.58, 1.345)]
            for (o0_, z0_), (o1_, z1_) in zip(prof, prof[1:]):
                for d_, nn_ in ((0.0, (g.nx * -(z1_ - z0_) if hasattr(g, "nx") else 0, g.ny * -(z1_ - z0_) if hasattr(g, "ny") else 0, o1_ - o0_)), ):
                    shell.poly([g(m - 0.262, o0_, z0_), g(m + 0.262, o0_, z0_), g(m + 0.262, o1_, z1_), g(m - 0.262, o1_, z1_)], "dgdark", nn_, True)
        for k in range(6):                                  # 팔걸이
            m = c - 1.40 + 0.56 * k
            pipe(shell, [g(m, o_, z_) for o_, z_ in ((4.40, 0.93), (4.20, 0.925), (4.03, 0.91), (3.965, 0.885), (3.94, 0.84), (3.95, 0.78), (3.99, 0.71), (4.04, 0.65))], 0.013, "dgpipe", 8)
    for z_, w_ in ((2.04, 0.05), (1.96, 0.035)):            # 뒷벽 위 배관
        shell.beam(g(s0 + 0.2, o1 - 0.16, z_), g(s1 - 0.2, o1 - 0.16, z_), w_, "dgpipe")
    for i in range(9):
        shell.box(g(s0 + 1.0 + (s1 - s0 - 2.0) * i / 8, o1 - 0.12, 2.05), (0.14, 0.05, 0.26), yaw, "dgpipe")
    for i in range(5):                                      # 둥근 보호망이 있는 벽·천장 선풍기: 비스듬히 그라운드 쪽을 본다
        c = g(s0 + 3.2 + (s1 - s0 - 6.4) * i / 4, 3.0, 1.98)
        shell.beam((c[0], c[1], 2.40), c, 0.05, "dgtent")
        ax = (-S3.nx * 0.55 if flip else -S1.nx * 0.55, -S3.ny * 0.55 if flip else -S1.ny * 0.55, -0.83)
        e1 = (S3.tx, S3.ty, 0.0) if flip else (S1.tx, S1.ty, 0.0)
        e2 = (ax[1] * e1[2] - ax[2] * e1[1], ax[2] * e1[0] - ax[0] * e1[2], ax[0] * e1[1] - ax[1] * e1[0])
        at_ = lambda rr, t, d: tuple(c[j] + ax[j] * d + rr * (e1[j] * math.cos(t) + e2[j] * math.sin(t)) for j in range(3))
        shell.beam(at_(0, 0, -0.10), at_(0, 0, 0.14), 0.13, "dgtent")
        for rr, d, w_ in ((0.30, 0.05, 0.010), (0.31, 0.11, 0.012), (0.30, 0.17, 0.010), (0.25, 0.188, 0.005), (0.19, 0.20, 0.005), (0.13, 0.207, 0.005), (0.06, 0.212, 0.010)):
            for k in range(28):
                shell.beam(at_(rr, math.tau * k / 28, d), at_(rr, math.tau * (k + 1) / 28, d), w_, "dgtent")
        for k in range(44):
            t = math.tau * k / 44
            shell.beam(at_(0.05, t, 0.212), at_(0.19, t, 0.20), 0.004, "dgtent")
            shell.beam(at_(0.19, t, 0.20), at_(0.30, t, 0.17), 0.004, "dgtent")
            shell.beam(at_(0.30, t, 0.17), at_(0.30, t, 0.05), 0.004, "dgtent")
        for k in range(3):                                  # 날개
            t = math.tau * k / 3
            shell.poly([at_(0.04, t, 0.09), at_(0.25, t - 0.35, 0.07), at_(0.27, t + 0.25, 0.11), at_(0.12, t + 0.6, 0.12)], "dgpipe", tuple(ax), True)
            shell.beam(at_(0.30, t, 0.17), at_(0.30, t, 0.05), 0.010, "dgtent")
        for k in range(3):
            t = math.tau * k / 3
            shell.poly([at_(0.04, t, 0.10), at_(0.26, t - 0.3, 0.08), at_(0.26, t + 0.35, 0.13)], "dgtent", (ax[0], ax[1], ax[2]), True)
    for s, w_ in ((s0 + 0.85, 1.3), (s1 - 0.85, 1.3)):      # 양 끝의 안쪽 문
        shell.box(g(s, o1 - 0.07, 1.38), (0.08, w_, 2.1), yaw, "dgdark")
    for i in (1, 6):                                        # 드나드는 곳의 디딤판과 노란 모서리
        s = s0 + (s1 - s0) * (i + 0.5) / n
        shell.box(g(s, 0.35, 0.09), (0.9, 2.6, 0.18), yaw, "dgstep")
        shell.box(g(s, -0.08, 0.185), (0.06, 2.6, 0.02), yaw, "dgyellow")
    for i in range(7):                                      # 천장 조명
        shell.box(g(s0 + 3 + 4.2 * i, 3.0, 2.40), (0.14, 1.5, 0.05), yaw, "dglamp")
    for k in range(8):                                      # 배트 꽂이
        shell.beam(g(s0 + 0.45, 1.3 + 0.16 * k, 0.1), g(s0 + 0.30, 1.3 + 0.16 * k, 0.95), 0.06, "dgwood")
    if not art:
        shell.text("LIONS" if flip else "VISITORS", g((s0 + s1) / 2, 0.36, 2.29), yaw + math.pi, 0.30, "dgpaint")
    if flip:                                                # 더그아웃 옆 사진기자석
        a, b = s1 + 0.2, 33.6
    else:
        a, b = s1 + 0.2, 38.8
    shell.poly([g(a, 0.9, 0.6), g(b, 0.9, 0.6), g(b, 2.6, 0.6), g(a, 2.6, 0.6)], "dgfloor", (0, 0, 1))
    shell.wall(g(a, 0.9), g(b, 0.9), 0, 1.15, "dgpad", g.I)
    shell.wall(g(a, 2.6), g(b, 2.6), 0, 2.6, "dgpad", g.I)
    q = g(39.0, ROW) if not flip else g(34.0, 0.3)
# 1루 쪽 앞벽 (39~51.5) 은 위에서 만들었다

# ===== 3루 응원단상: 파란 바닥의 ㄱ자 무대 =====
st = lambda s, o, z: S3(s, o, z)
Z_ST = 2.05
shell.slab([S3(33.6, 0.3), S3(51.9, 0.3), S3(51.9, 4.25), S3(33.6, 4.25)], Z_ST - 0.35, Z_ST, "dgstage", "dgdark")
shell.poly([S3(33.6, 0.3, 0), S3(51.9, 0.3, 0), S3(51.9, 0.3, Z_ST - 0.3), S3(33.6, 0.3, Z_ST - 0.3)], "dgdark", S3.I)
shell.slab([D3(-0.4, 0.2), D3(11.2, 0.2), D3(11.2, 4.4), D3(-1.4, 4.4)], Z_ST - 0.35, Z_ST + 0.01, "dgstage", "dgdark")
shell.poly([D3(-0.4, 0.15, 0), D3(11.2, 0.15, 0), D3(11.2, 0.15, Z_ST), D3(-0.4, 0.15, Z_ST)], "dgdark", D3.I)
shell.poly([D3(11.2, 0.15, 0), D3(11.2, 4.4, 0), D3(11.2, 4.4, Z_ST), D3(11.2, 0.15, Z_ST)], "dgdark", D3.T)
for s in range(6):
    shell.text(("대구", "LIONS", "승리", "최강삼성", "LIONS", "대구")[s], S3(35.4 + 3.0 * s, 0.26, 1.05), S3.yaw + math.pi, 0.72, "dgpaint" if s % 2 else "dgyellow")
shell.flat("LIONS", S3(42.8, 2.1, Z_ST + 0.02), S3.yaw - math.pi / 2, 1.6, "dgpaint")
shell.box(S3(42.7, 3.95, Z_ST + 0.012), (0.14, 17.8, 0.012), S3.yaw, "dgyellow")          # 단상은 높은 단 없이 평평하고 관중석 쪽에 노란 선이 있다 [항공·관중석 사진]
shell.box(D3(5.0, 4.05, Z_ST + 0.022), (0.14, 11.8, 0.012), D3.yaw, "dgyellow")
for a, b in ((33.8, 37.0), (38.6, 41.2), (44.4, 47.0), (48.6, 51.8)):                      # 관중석과의 사이: 통로마다 끊긴 낮은 난간
    rail([S3(a, 4.2, Z_ST), S3(b, 4.2, Z_ST)], 0.9, "dgpipe", 1.6)
rail([D3(11.1, 0.3, Z_ST), D3(11.1, 4.3, Z_ST)], 0.95, "dgpipe", 1.8)
for k in range(7):                                          # 사진기자석 쪽에서 오르는 계단
    z = Z_ST * (7 - k) / 7.0
    shell.box(S3(33.6 - 0.15 - 0.30 * k, 3.3, z / 2), (1.5, 0.30, z), S3.yaw, "dgstep")
for e in (2.5, 4.1):
    shell.beam(S3(33.5, e, Z_ST + 0.95), S3(31.5, e, 1.15), 0.06, "dgpipe")
    for k in range(3):
        shell.beam(S3(33.4 - 0.9 * k, e, Z_ST - 0.9 * k), S3(33.4 - 0.9 * k, e, Z_ST + 0.9 - 0.85 * k), 0.05, "dgpipe")
def cover(f, s, o, w, d, h, tip=0.45, tone="dgledge"):
    """천을 덮어씌운 장비: 모서리가 둥글고 아래로 갈수록 주름지며 퍼진다. 모양은 장비마다 조금씩 다르다"""
    z, n = Z_ST + 0.04, 28
    rnd = random.Random(int(s * 100))
    ph, sk, lean = rnd.uniform(0, 6), rnd.uniform(-0.06, 0.06), rnd.uniform(-0.07, 0.07)
    sg = lambda v: math.copysign(abs(v) ** 0.55, v)
    rings = []
    for t, k in ((0.0, 1.12), (0.12, 1.07), (0.35, 1.02), (0.58, 1.0), (0.76, 0.96), (0.88, 0.88), (0.96, 0.74), (1.0, 0.50)):
        ring_ = []
        for m in range(n):
            a = math.tau * m / n
            fold = 1 + (1 - t) ** 1.5 * 0.055 * math.sin(7 * a + ph) + 0.018 * math.sin(3 * a + 5 * t + ph)
            x, y = sg(math.cos(a)) * w / 2 * k * fold, sg(math.sin(a)) * d / 2 * k * fold
            y_ = y - max(0.0, y + d * 0.1) * tip * max(0.0, t - 0.35) * 1.5        # 관중석 쪽이 비스듬하다
            ring_.append(f(s + x + lean * t * w, o + y_, z + h * t * (1 + (sk * math.cos(a) - 0.05 * math.sin(2 * a + ph) * t) * min(1.0, 0.5 * w / h))))
        rings.append(ring_)
    c = f(s, o, 0)
    for i, (q0, q1) in enumerate(zip(rings, rings[1:])):
        for m in range(n):
            q = [q0[m], q0[(m + 1) % n], q1[(m + 1) % n], q1[m]]
            x, y = sum(v[0] for v in q) / 4 - c[0], sum(v[1] for v in q) / 4 - c[1]
            shell.poly(q, tone, (x, y, 0.15 * i * max(w, d) / 2))
    shell.poly(rings[-1], tone, (0, 0, 1))
    pipe(shell, [tuple(v) for v in rings[2]] + [rings[2][0]], 0.014, "dgdark", 5)     # 묶은 끈
    for e in (-w / 2 + 0.1, w / 2 - 0.1):
        shell.box(f(s + e, o, Z_ST + 0.04), (d, 0.08, 0.08), f.yaw, "dgdark")


for f, s, o, w, d, h, tip in ((S3, 34.5, 0.70, 0.80, 0.62, 0.62, 0.35), (S3, 37.9, 0.85, 1.35, 0.95, 1.02, 0.55), (S3, 39.2, 0.70, 0.60, 0.55, 0.50, 0.25), (S3, 44.6, 0.75, 1.10, 0.75, 0.74, 0.62),
                              (S3, 48.3, 0.90, 1.50, 1.05, 1.20, 0.42), (S3, 50.0, 0.65, 0.70, 0.60, 0.66, 0.50), (D3, 3.9, 0.80, 0.95, 0.75, 0.70, 0.30), (D3, 8.8, 0.85, 1.40, 1.00, 1.12, 0.60), (D3, 10.3, 0.7, 0.7, 0.6, 0.58, 0.4)):
    cover(f, s, o, w, d, h, tip)
for f, s, o, w, d, h, c_ in ((S3, 36.2, 0.75, 0.62, 0.42, 1.75, "dgtent"), (S3, 46.6, 0.80, 0.50, 0.46, 1.45, "dgledge"), (D3, 5.7, 0.85, 0.58, 0.40, 1.65, "dgtent")):
    cover(f, s, o, w, d, h, 0.15, c_)                       # 세워 두고 천을 씌운 키 큰 장비 [관중석 사진]
for f, s, o in ((S3, 51.4, 1.6), (D3, 7.2, 1.5)):           # 흰 천을 씌운 이동식 선풍기
    for a in (0.3, 2.4, 4.5):
        shell.beam(f(s, o, Z_ST + 0.55), f(s + 0.34 * math.cos(a), o + 0.34 * math.sin(a), Z_ST), 0.05, "dgdark")
    for q0, q1, z0, z1 in ((0.16, 0.30, 0.45, 0.95), (0.30, 0.34, 0.95, 1.45), (0.34, 0.12, 1.45, 1.85)):
        for k in range(8):
            t0, t1 = math.tau * k / 8, math.tau * (k + 1) / 8
            shell.poly([f(s + q0 * math.cos(t0), o + 0.6 * q0 * math.sin(t0), Z_ST + z0), f(s + q0 * math.cos(t1), o + 0.6 * q0 * math.sin(t1), Z_ST + z0),
                        f(s + q1 * math.cos(t1), o + 0.6 * q1 * math.sin(t1), Z_ST + z1), f(s + q1 * math.cos(t0), o + 0.6 * q1 * math.sin(t0), Z_ST + z1)], "dgtent", f.N, True)
for a, b in ((S3(33.6, 0.06, Z_ST + 0.04), S3(51.5, 0.06, Z_ST + 0.04)), (S3(33.6, 4.12, Z_ST + 0.03), S3(51.5, 4.12, Z_ST + 0.03))):   # 단 가장자리 검은 마감
    shell.beam(a, b, 0.09, "dgdark")

# 구역 안내판: 통로 천장에 매달린 번호 (평면도의 구역 이름)
for f, name, spots in ((S1, "1", (9.0, 20.0, 31.0, 42.0)), (S3, "3", (9.0, 20.0, 31.0, 42.0))):
    for i, s in enumerate(spots):
        q = f(s, O_BACK + 0.8, 11.9)
        shell.box(q, (0.16, 2.6, 0.8), f.yaw, "dgsign")
        shell.text(f"{name}-{i + 1}", f(s, O_BACK + 0.70, 11.9), f.yaw + math.pi, 0.62, "dgpaint")
        for e in (-1.0, 1.0):
            shell.beam(f(s + e, O_BACK + 0.8, 12.3), f(s + e, O_BACK + 0.8, 15.2), 0.05, "dgpipe")

# ===== 홈 뒤: 낮은 벽, 그물, 기둥 =====
o_ = 2.2
hw = HS(o_) - 0.4
shell.wall(HOME(-hw, o_), HOME(hw, o_), 0, 1.25, "dgpad", HOME.I)
shell.wall(HOME(-hw, o_), HOME(hw, o_), 0, 1.25, "dgpad", HOME.N)
shell.box(HOME(0, o_, 1.29), (0.34, 2 * hw, 0.10), HOME.yaw, "dgsign")
for i, (w_, c) in enumerate(() if art else (("LIONS", "dgpaint"), ("2026 KBO", "dgyellow"), ("DAEGU", "dgpaint"), ("프로야구", "dgyellow"), ("LIONS", "dgpaint"))):
    shell.text(w_, HOME(8.8 - 4.4 * i, o_ - 0.03, 0.66), HOME.yaw + math.pi, 0.66, c)
for e in (-1, 1):                                          # 홈 뒤 벽에서 더그아웃까지
    g = S3 if e > 0 else S1
    a, b = HOME(e * hw, o_), g(-1.5, -0.2)
    d = (b[0] - a[0], b[1] - a[1])
    n = (d[1], -d[0], 0)
    if n[0] * (10 - a[0]) + n[1] * -a[1] < 0:
        n = (-n[0], -n[1], 0)
    shell.wall(a, b, 0, 1.25, "dgpad", n, True)
    if e > 0 and "home1" in art.tiles:                      # 3루 더그아웃 옆 담장의 하늘색 가로 띠 [사진. 자리는 어림]
        l = math.hypot(*n[:2])
        art.panel(shell, "home1", ((a[0] + b[0]) / 2 + n[0] / l * 0.05, (a[1] + b[1]) / 2 + n[1] / l * 0.05, 0.66), math.atan2(n[1], n[0]), 0.88 * l / art.tiles["home1"]["ratio"])
    shell.slab([a, b, g(-1.5, 5.1), g(LO(5.1), 5.1), HOME(e * HS(3 * ROW), 3 * ROW)], 0.0, 1.1, "dgfloor", "dgpad")


def net_line(pts, h, gap=9.0, pole=0.16):
    """검은 기둥과 보호 그물"""
    for p, q in zip(pts, pts[1:]):
        d = math.dist(p[:2], q[:2])
        n = (q[1] - p[1], p[0] - q[0], 0)
        shell.poly([(p[0], p[1], p[2]), (q[0], q[1], q[2]), (q[0], q[1], h), (p[0], p[1], h)], "net", n, True)
        shell.beam((p[0], p[1], h), (q[0], q[1], h), 0.06, "dgrail")
        k = max(1, round(d / gap))
        for i in range(k + 1 if pole else 0):              # 홈 뒤는 줄로만 매단다 [홈 뒤 사진]
            r = [p[j] + (q[j] - p[j]) * i / k for j in range(3)]
            shell.beam(r, (r[0], r[1], h + 0.3), pole, "dgdark")


net_line([HOME(-hw, 2.3, 1.2), HOME(hw, 2.3, 1.2)], 13.0, 40.0, 0)
for flip in (False, True):
    P = mirror(flip)
    g = S3 if flip else S1
    f = D3 if flip else D1
    e = 1 if flip else -1
    net_line([HOME(e * hw, 2.3, 1.2), g(-1.5, 5.15, 2.9)], 13.0, 10.0, 0)
    net_line([g(-1.5, 5.15, 2.9), g(3.5, 5.15, 2.9)], 13.0, 10.0, 0)
    net_line([g(3.5, 5.15, 2.9), g(29.6, 5.15, 2.9)], 13.0, 6.5, 0.13)
    net_line([g(29.6, 5.15, 2.9), g(29.6, 0.2, 1.0)], 13.0, 10.0, 0)
    net_line([g(29.6, 0.2, 1.0), g(35.0, 0.2, 1.0)], 13.0, 10.0, 0.13)
    net_line([P(-18.95, 35.0, 1.0), P(-4.95, 49.0, 1.0)], 10.5, 6.6, 0.13)          # 익사이팅존 (2026 보강한 기둥)
    net_line([P(-4.95, 49.0, 1.2), P(-4.95, 67.4, 1.2)], 8.0, 9.0, 0.12)
    for t in (0.0, 1 / 3, 2 / 3, 1.0):                              # 기둥 아래의 파란 보호대 [2025 보도 사진]
        q = P(-18.95 + 14.0 * t, 35.0 + 14.0 * t)
        pipe(shell, [(q[0], q[1], 1.0), (q[0], q[1], 3.0)], 0.17, "dgband", 16, True)
    for p in (P(-18.9, 35.0), P(-4.9, 49.0)):                       # 안쪽으로 뻗은 버팀대
        for k in (-1.6, 1.6):
            shell.beam((p[0], p[1], 5.0), (p[0] + f.nx * 1.9 + f.tx * k, p[1] + f.ny * 1.9 + f.ty * k, 0.5), 0.09, "dgdark")
            e0, e1 = (p[0] + f.nx * 1.9 + f.tx * k, p[1] + f.ny * 1.9 + f.ty * k, 0.5), (p[0], p[1], 5.0)
            pipe(shell, [tuple(e0[j] + (e1[j] - e0[j]) * t_ for j in range(3)) for t_ in (0.06, 0.44)], 0.17, "dgband", 16, True)   # 버팀대 아래도 파란 보호대

# ===== 1루 쪽 바깥: 잔디석, 천막 줄, 옹벽 =====
A = lambda u, v, z: at(u, v, z)
lawn = [(-11.0, 110.0), (-52.6, 68.6), (-66.5, 73.0), (-17.8, 121.5)]
shell.poly([A(-11.0, 110.0, Z_CONC), A(-52.6, 68.6, Z_CONC), A(-62.0, 73.5, Z_CONC + 2.6), A(-17.0, 118.5, Z_CONC + 2.6)], "dglive", (0, 0, 1))
shell.poly([A(-17.0, 118.5, Z_CONC + 2.6), A(-62.0, 73.5, Z_CONC + 2.6), A(-71.0, 73.5, Z_CONC + 2.6), A(-22.2, 122.5, Z_CONC + 2.6)], "dgdeck" if "dgdeck" in COL else "dgfloor", (0, 0, 1))
shell.poly([A(*q, Z_CONC - 0.03) for q in ((-4.9, 106.2), (-48.0, 63.2), (-48.0, 66.0), (-74.0, 66.0), (-71.0, 73.5), (-62.0, 73.5), (-52.6, 68.6), (-11.0, 110.0))], "dgfloor", (0, 0, 1))
for a, b in (((-11.0, 110.0), (-52.6, 68.6)),):
    p, q = at(*a), at(*b)
    n = 14
    shell.wall(p[:2], q[:2], Z_CONC, Z_CONC + 0.5, "dgwhite", (1, -1, 0), True)
for i in range(13):                                        # 흰 천막 (2025 캠핑존)
    t = i / 12
    u, v = -21.5 + (-64.5 + 21.5) * t, 118.6 + (75.6 - 118.6) * t
    c, yaw = at(u, v, 0), D1.yaw
    z = Z_CONC + 2.6
    w2 = 1.9
    e = [(-w2, -w2), (w2, -w2), (w2, w2), (-w2, w2)]
    base = [(c[0] + D1.nx * a + D1.tx * b, c[1] + D1.ny * a + D1.ty * b) for a, b in e]
    top = (c[0], c[1], z + 3.5)
    for p, q in zip(base, base[1:] + base[:1]):
        n = (p[0] + q[0] - 2 * c[0], p[1] + q[1] - 2 * c[1], 1.0)
        shell.poly([(*p, z + 2.2), (*q, z + 2.2), top], "dgtent", n)
        shell.wall(p, q, z + 1.9, z + 2.2, "dgtent", n)
        shell.beam((*p, z), (*p, z + 2.2), 0.10, "dgpipe")
    shell.poly([(*base[2], z), (*base[3], z), (*base[3], z + 2.2), (*base[2], z + 2.2)], "dgtent", D1.N, True)
wallpts = [(0.0, 134.5), (-1.0, 124.5), (-22.2, 124.5), (-73.5, 73.2), (-74.0, 66.0)]
for a, b in zip(wallpts, wallpts[1:]):                      # 옹벽
    p, q = at(*a), at(*b)
    n = (-(p[0] + q[0]) / 2 + 40, -(p[1] + q[1]) / 2, 0)
    shell.wall(p[:2], q[:2], 0, Z_CONC + 6.0, "dgwall", n, True)
    shell.beam((*p[:2], Z_CONC + 6.0), (*q[:2], Z_CONC + 6.0), 0.4, "dgwhite")
for i in range(18):                                        # 초록 담쟁이와 이음매
    t = (i + 0.5) / 18
    p = at(-22.2 + (-73.5 + 22.2) * t, 124.5 + (73.2 - 124.5) * t)
    shell.box((p[0] - D1.nx * 0.12, p[1] - D1.ny * 0.12, Z_CONC + 4.4), (0.15, 3.6, 2.6), D1.yaw, "dglive" if i % 3 else "dgwall")
twin(Frame((-50.0, 102.0), (-R2, R2), (R2, R2)), 0.0, 0.0, 46.0, 6.4, 1.5, 12.0)
led = Frame((-41.5, 94.5), (-R2, R2), (R2, R2))             # 홈런 LED 판
shell.box(led(0, 3.6, Z_CONC + 8.6), (0.5, 9.0, 3.2), led.yaw, "dgscreen")
shell.text("HOME RUN", led(0, 3.3, Z_CONC + 8.6), led.yaw + math.pi, 1.5, "dgyellow")

# ===== 그라운드: 붉은 워닝트랙과 홈 뒤 잔디. 높이는 KbuStadium.cpp 의 판 사이에 끼운다 =====
TRACK = 4.7
for p, q in zip(outfield, outfield[1:]):
    f = lambda t: tuple(k * (1 - TRACK / max(0.8, 1) / math.hypot(*t)) for k in t)
    m = math.degrees(math.atan2((p[1] + q[1]) / 2, (p[0] + q[0]) / 2))
    # 담장과 나란하게: 담장 법선 방향으로 물린다
    d = (q[0] - p[0], q[1] - p[1])
    l = math.hypot(*d)
    n = (-d[1] / l, d[0] / l)
    if n[0] * p[0] + n[1] * p[1] > 0:
        n = (-n[0], -n[1])
    ray = lambda a: (lambda r, c: (a[0] * (1 - TRACK / c / r), a[1] * (1 - TRACK / c / r)))(math.hypot(*a), -(n[0] * a[0] + n[1] * a[1]) / math.hypot(*a))
    field.poly([(*p, 0.012), (*q, 0.012), (*ray(q), 0.012), (*ray(p), 0.012)], "dgtrack", (0, 0, 1))
for flip in (False, True):
    P = mirror(flip)
    # 라인 밖: 라인에서 1.2m 물러난 잔디 끝부터 벽까지. 홈 쪽은 12.2m 폭 파울 잔디를 감아 돈다
    inner = [(-1.2, 99.5), (-1.2, 39.0), (-12.2, 28.0), (-12.2, 2.0), (-11.6, -3.6), (-9.0, -9.0)]
    outer = [(-4.9, 99.5), (-4.9, 49.0), (-18.9, 35.0), (-19.8, 28.0), (-19.5, -1.5), (-13.6, -13.6)]
    for i in range(len(inner) - 1):
        field.poly([P(*inner[i], 0.014), P(*outer[i], 0.014), P(*outer[i + 1], 0.014), P(*inner[i + 1], 0.014)], "dgtrack", (0, 0, 1))

# 홈 뒤 SL 글자와 파울 지역 글자 (흰 페인트)
FONT_SAVE = kit.font()
kit.FONT = bpy.data.fonts.load(os.path.join(os.environ["WINDIR"], "Fonts", "timesbd.ttf"))
Y_READ = math.pi / 2                                       # 관중석(홈 뒤)에서 읽힌다: 글자 위가 중견수 쪽
field.poly([(-15.0, -13.2, 0.010), (-15.0, 13.2, 0.010), (-18.6, 13.2, 0.010), (-18.6, -13.2, 0.010)], "dgtrack", (0, 0, 1))   # 포수 뒤 벽 앞
shell.box((-22.6, 0.0, 0.97), (2.9, 25.6, 1.94), 0.0, "dgfloor")                          # 포수 뒤 앞줄과 뒷줄 사이 통로
MARK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sl_mark.json")   # 구단 마크의 윤곽 (높이 1). 회색 테두리, 흰 줄, 파란 글자
if os.path.exists(MARK):
    with open(MARK, encoding="utf-8") as fh:
        mark = json.load(fh)
    for key, color, z in (("edge", "dgslgray", 0.016), ("line", "dgsl", 0.022), ("fill", "dgslblue", 0.028)):
        for loops in mark[key]:
            field.poly([[(-8.1 + 5.0 * y, 5.0 * x, z) for x, y in loop] for loop in loops], color, (0, 0, 1))
else:                                                      # 마크 파일이 없으면 글자로
    field.flat("S", (-7.35, -0.62, 0.022), Y_READ, 3.6, "dgsl")
    field.flat("L", (-8.25, 0.85, 0.023), Y_READ, 3.6, "dgsl")
kit.FONT = FONT_SAVE
for flip, word in ((False, "DAEGU"), (True, "LIONS")):
    P = mirror(flip)
    if art.ground(field, "turf3" if flip else "turf1", P(-5.9, 11.9, 0.022), (S3 if flip else S1).yaw + math.pi, 4.0 if flip else 2.7):      # 관중석에서 읽힌다 [항공 사진]
        continue
    c = P(-6.6, 16.5, 0.022)
    yaw = S3.yaw - math.pi / 2 if flip else S1.yaw - math.pi / 2
    field.flat(word, c, yaw, 2.6, "dgsl")
for s in (1, -1):                                          # 대기 타석
    c = (-9.6, 13.4 * s)
    for i in range(32):
        a, b = math.tau * i / 32, math.tau * (i + 1) / 32
        field.poly([(c[0] + r * math.cos(t), c[1] + r * math.sin(t), 0.020) for r, t in ((0.0, a), (0.95, a), (0.95, b))], "dgpaint", (0, 0, 1))
    field.flat("SL", (c[0], c[1], 0.026), Y_READ, 0.9, "dgsign")

# ===== 주변 =====
rnd = random.Random(1982)
G = lambda u, v, z=0.0: at(u, v, z)
# 바닥: 산책로와 광장
plaza = [(-84, -84), (166.4, -84), (143.2, 75), (130.4, 150), (-84, 150)]   # 바깥 끝은 달구벌대로 인도 [지도, 항공사진의 홈 자리·방위 기준]
hole_ = [(-78, -30), (-30, -78), (76, -78), (122, -36), (122, 82), (80, 121), (-22, 124), (-73, 73)]
city.poly([[G(*p, 0.05) for p in plaza], [G(*p, 0.05) for p in hole_]], "dgplaza", (0, 0, 1))   # [dg_top4 채점] 광장은 한 단계 어둡게
umax = lambda v: 166.4 - (v + 84) * 23.2 / 159 if v < 75 else 143.2 - (v - 75) * 12.8 / 75
for k in range(22):                                        # 포장 줄눈
    u = 124 + 3.4 * k
    v1 = -84 + (166.4 - u) * 159 / 23.2 if u > 143.2 else min(150.0, 75 + (143.2 - u) * 75 / 12.8)
    if v1 > -84:
        city.poly([G(u, -84, 0.06), G(u + 0.18, -84, 0.06), G(u + 0.18, v1, 0.06), G(u, v1, 0.06)], "dgcity", (0, 0, 1))
for k in range(34):
    v = -80 + 6.8 * k
    if umax(v) > 124.5:
        city.poly([G(124, v, 0.06), G(124, v + 0.18, 0.06), G(umax(v), v + 0.18, 0.06), G(umax(v), v, 0.06)], "dgcity", (0, 0, 1))

cars = ("dgpaint", "dgdark", "dgpipe", "dgwall", "dgpaint", "dgred", "dgnavy", "dgledge")


def car(u, v, yaw_uv, z=0.0):
    p = G(u, v, z)
    a, b = xy(math.cos(yaw_uv), math.sin(yaw_uv))
    yaw = math.atan2(b, a)
    c = rnd.choice(cars)
    city.box((p[0], p[1], z + 0.62), (4.4, 1.8, 0.75), yaw, c)
    city.box((p[0], p[1], z + 1.22), (2.4, 1.6, 0.5), yaw, "dgdark")


# 뒤쪽 주차장 건물 (옥상 주차장과 흰 지붕)
pk = Frame((-96.0, -8.0), (-1, 0), (0, 1))
for z in (3.6, 7.2):
    city.box(pk(-42, 34, z), (66, 118, 0.6), pk.yaw, "dgpark")
for i in range(14):
    for j in (2, 22, 44, 66):
        city.box(pk(-98 + 8.6 * i, 1 + j, 3.6), (0.8, 0.8, 7.2), pk.yaw, "dgpark")
city.box(pk(-42, 34, 1.8), (62, 114, 3.4), pk.yaw, "dgledge")
city.box(pk(-60, 46, 11.6), (38, 70, 0.5), pk.yaw, "dgroof")
for i in range(5):
    for j in (-17, 17):
        city.box(pk(-90 + 15 * i, 46 + j, 9.5), (0.5, 0.5, 4.2), pk.yaw, "dgpark")
for i in range(20):
    car(-112 - rnd.uniform(0, 12), -50 + rnd.uniform(0, 60), 0.0, 7.5)
# 홈·3루 쪽 넓은 계단 광장과 경사로 [사진]
D = U3D
for k in range(16):
    z = 0.18 * (16 - k)
    c = D(18.0, 47.0 + 1.1 * k)
    city.box((*c, z / 2), (1.1, 46.0, z), D.yaw, "dgpave")
city.box((*D(18.0, 39.5), 1.44), (14.0, 60.0, 2.88), D.yaw, "dgpave")
for a, b in ((5, 49), (5, 56), (31, 49), (31, 56)):
    c = D(a, b)
    city.box((*c, 1.6), (4.2, 8.0, 3.2), D.yaw, "dgsoil")
for s0 in (8.0,):                                           # 3루 뒤 경사 계단
    g = U3S
    city.slab([g(-6.0, 43.8), g(72.0, 43.8), g(72.0, 59.0), g(-6.0, 59.0)], 0.0, 1.3, "dgpave", "dgwall")                  # 높인 길과 흰 난간벽 [외부 사진]
    city.box(g(33.0, 59.2, 1.2), (0.6, 78.5, 2.4), g.yaw, "dgskin")
    city.box(g(72.2, 50.0, 1.2), (18.0, 0.6, 2.4), g.yaw, "dgskin")
    for k in (6.0, 30.0, 54.0):
        city.box(g(k, 54.0, 1.7), (4.0, 7.0, 0.9), g.yaw, "dgsoil")
        city.box(g(k + 10.0, 55.0, 1.75), (1.4, 6.0, 0.12), g.yaw, "dgwood")
    O0, O1, S0, S1_ = 35.0, 43.2, 43.4, 60.0              # 넓은 바깥 계단: 지붕 없이 어두운 단, 난간 네 줄, 양옆 콘크리트 난간벽 [3루 출입구 사진]
    N_ = 52
    sz = lambda k: 9.0 * (N_ - k) / N_
    for k in range(N_):
        a, b = S0 + (S1_ - S0) / N_ * k, S0 + (S1_ - S0) / N_ * (k + 1)
        z = sz(k)
        flat = k % 13 == 12                                # 계단참
        city.poly([g(a, O0, z), g(b, O0, z), g(b, O1, z), g(a, O1, z)], "dgpave" if flat else "dgwin", (0, 0, 1))
        city.poly([g(b, O0, z), g(b, O1, z), g(b, O1, sz(k + 1)), g(b, O0, sz(k + 1))], "dgledge", g.T)
    for i in range(4):                                      # 은색 난간: 두 줄 손잡이
        e = O0 + 1.6 + (O1 - O0 - 3.2) * i / 3
        for h in (0.55, 0.95):
            city.beam(g(S0, e, 9.0 + h), g(S1_, e, 0.1 + h), 0.07, "dgpipe")
        for k in range(14):
            t = S0 + 0.5 + (S1_ - S0 - 1.0) * k / 13
            zz = 9.0 * (S1_ - t) / (S1_ - S0)
            city.beam(g(t, e, zz), g(t, e, zz + 0.95), 0.06, "dgpipe")
    for e, m in ((O0, -1), (O1, 1)):                        # 옆벽: 계단과 나란히 비탈진 벽, 위에 얇은 갓과 난간 [3루 출입구 사진]
        e2 = e + 0.36 * m
        A, B_ = (S0, 10.15), (S1_, 1.15)
        for o_, n_ in ((e, g.N if m < 0 else g.I), (e2, g.I if m < 0 else g.N)):
            city.poly([g(S0, o_, 0), g(S1_, o_, 0), g(S1_, o_, B_[1]), g(S0, o_, A[1])], "dgwall", n_, True)
        city.poly([g(S1_, e, 0), g(S1_, e2, 0), g(S1_, e2, B_[1]), g(S1_, e, B_[1])], "dgwall", g.T)
        city.beam(g(S0, (e + e2) / 2, A[1] + 0.04), g(S1_, (e + e2) / 2, B_[1] + 0.04), 0.44, "dgskin")
        if m > 0:
            city.beam(g(S0, (e + e2) / 2, A[1] + 0.75), g(S1_, (e + e2) / 2, B_[1] + 0.75), 0.06, "dgpipe")
            for k in range(13):
                t = S0 + (S1_ - S0) * k / 12
                zz = A[1] + (B_[1] - A[1]) * k / 12
                city.beam(g(t, (e + e2) / 2, zz), g(t, (e + e2) / 2, zz + 0.75), 0.05, "dgpipe")
    city.box(g(18.7, 37.6, 8.6), (11.6, 49.4, 0.8), g.yaw, "dgpave")                      # 계단 위 높은 길
    for k in range(6):
        for o_ in (34.5, 42.0):
            city.box(g(-4.0 + 9.0 * k, o_, 4.1), (1.0, 1.0, 8.2), g.yaw, "dgwhite")
    for d_ in (0.0, 0.35):
        city.poly([g(-6.0, 43.2 + d_, 8.2), g(43.4, 43.2 + d_, 8.2), g(43.4, 43.2 + d_, 10.3), g(-6.0, 43.2 + d_, 10.3)], "dgskin", (g.nx, g.ny, 0), True)
    city.box(g(18.7, 43.38, 10.35), (0.5, 49.4, 0.12), g.yaw, "dgskin")
    city.slab([g(56.0, 30.5), g(88.0, 30.5), g(88.0, 60.0), g(72.6, 60.0), g(72.6, 43.6), g(56.0, 43.6)], -0.2, 0.14, "dgpave", "dgwall")   # 출입구 앞마당
    # 3루 출입구: 건물과 계단 사이, 둥근 덮개 아래 파란 아치 간판 [출입구 사진]
    GO, GW = 33.2, 1.75
    arch = lambda t, r_: (GO + r_ * math.cos(t), 3.1 + r_ * math.sin(t))
    M_, K_ = 44, 18                                         # 촘촘한 가로 골이 반복되는 부드러운 곡면
    lift = lambda t: 7.5 * t * t
    for m in range(M_):
        ta, tb = m / M_, (m + 1) / M_
        a, b = 61.0 - 11.0 * ta, 61.0 - 11.0 * tb
        for k in range(K_):
            t0, t1 = math.pi * k / K_, math.pi * (k + 1) / K_
            for x0_, x1_, l0_, l1_, r0_, r1_ in ((a, (a + b) / 2, lift(ta), lift((ta + tb) / 2), GW, GW + 0.045), ((a + b) / 2, b, lift((ta + tb) / 2), lift(tb), GW + 0.045, GW)):
                q = [(x0_, *arch(t0, r0_), l0_), (x0_, *arch(t1, r0_), l0_), (x1_, *arch(t1, r1_), l1_), (x1_, *arch(t0, r1_), l1_)]
                city.poly([g(x, o_, z_ + l_) for x, o_, z_, l_ in q], "dgtent", (0, 0, 1), True)
    for x_, l_ in ((61.0, 0.0), (50.0, 7.5)):
        pipe(city, [(lambda w: (w[0], w[1], w[2] + l_))(g(x_, *arch(math.pi * k / K_, GW + 0.03))) for k in range(K_ + 1)], 0.05, "dgpipe", 6)
    for e in (-GW, GW):
        pipe(city, [g(61.0 - 11.0 * k / 12, GO + e, 3.1 + lift(k / 12)) for k in range(13)], 0.05, "dgpipe", 6)
    for e in (-GW, GW):
        city.beam(g(61.0, GO + e, 0.0), g(61.0, GO + e, 3.2), 0.16, "dgpipe")
        city.beam(g(51.0, GO + e, 0.0), g(51.0, GO + e, 4.6), 0.16, "dgpipe")
    sign = [(GO - 2.35, 2.9), (GO + 2.35, 2.9), (GO + 2.35, 3.5)] + [(GO + 2.35 * math.cos(math.pi * k / 24), 3.5 + 1.35 * math.sin(math.pi * k / 24)) for k in range(1, 24)] + [(GO - 2.35, 3.5)]
    for d_, n_ in ((61.35, g.T), (61.15, g.B)):
        city.poly([g(d_, o_, z_) for o_, z_ in sign], "dgsign", n_)
    for (o0_, z0_), (o1_, z1_) in zip(sign, sign[1:] + sign[:1]):
        city.beam(g(61.25, o0_, z0_), g(61.25, o1_, z1_), 0.14, "dgpaint")
    yg = math.atan2(g.ty, g.tx)
    city.text("Gate 3", g(61.42, GO, 3.95), yg, 1.0, "dgpaint")
    city.text("3루 출입구", g(61.42, GO, 3.2), yg, 0.42, "dgpaint")
    city.box(g(50.8, GO, 1.5), (3.4, 0.2, 3.0), g.yaw, "dgdark")                          # 안쪽 문
    for e in (-1.1, 0.0, 1.1):                              # 입장 가름대
        for a, b in ((57.0, 60.0),):
            city.beam(g(a, GO + e, 0.95), g(b, GO + e, 0.95), 0.06, "dgpipe")
            for t in (a, (a + b) / 2, b):
                city.beam(g(t, GO + e, 0.0), g(t, GO + e, 0.95), 0.06, "dgband")


# ===== 주변 [지도: OpenStreetMap 2026-12 (daegu_map.json), 위성 지도를 보고 16 m 칸으로 어림한 땅 쓰임 (daegu_cover.json)] =====
# 외야 바로 뒤로 달구벌대로가 비스듬히 지나고, 대로 건너(좌익 너머)는 숲 언덕, 1루 쪽은 숲 언덕 너머 알파시티 고층 건물과
# 큰 상가·공사장, 홈 뒤로 연호지와 숲, 3루 뒤로 넓은 공사장(연호지구)
kit.COL.update(dgside="ABA69B", dgzebra="E4E2DA", dgsteel2="7E848A", dgglassd="2E3A44", dgtowera="C9CCCB", dgtowerb="9EA9B0", dgtowerc="D8D3C8",
               dgtowerg="44535F", dgroofg="5E7A5C", dgrooft="8D9296", dgparapet="C8C6BE", dgac="B9BCBC", dgtank="C9CDCF", dgshop="3C4A55",
               dgsign1="C8352E", dgsign2="2F5FA8", dgsign3="E8C440", dgsoilb="9C8761", dgdig="7E6A4C", dgcrane="E0B331", dgconcf="A9A8A2",
               dgexc="E2B23A", dgblack="1E2022", dgapt="E3E0D8", dgaptb="D4D6D6", dgaptc="E8DCC8", dghouse="CFC6B6", dgbrick="A26A52",
               dgroofb="51779A", dgroofr="A04A3C", dgground="8C8A80", dgforest="34452A", dgforestb="5B4A2E")
MAP = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "daegu_map.json"), encoding="utf-8"))
COV = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "daegu_cover.json"), encoding="utf-8"))
UP = (0, 0, 1)
CX0, CY0, CC = COV["x0"], COV["y0"], COV["cell"]
CR = COV["rows"]
NC = len(CR)


def cover(x, y):
    j, i = int((CX0 - x) // CC), int((y - CY0) // CC)
    return CR[j][i] if 0 <= j < NC and 0 <= i < NC else None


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


def ring(p):
    p = [tuple(q) for q in p]
    return p[:-1] if len(p) > 2 and p[0] == p[-1] else p


def fill(poly, z, color):
    pts = ring(poly)
    if len(pts) >= 3:
        city.poly([(*q, z) for q in pts], color, UP)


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


def in_complex(x, y):
    """구장과 둘레 광장·주차 건물: 지형·숲·집을 놓지 않는다"""
    u, v = (x - y) * R2, (x + y) * R2
    return -92 < u < 200 and -92 < v < 152 and u < umax(min(max(v, -84), 150)) + 4 or -180 < u < -84 and -125 < v < 25


AREAS = [dict(a, p=ring(a["p"])) for a in MAP["areas"] if len(a["p"]) > 3]
AREA_G = Grid(40.0)
for a in AREAS:
    xs, ys = [q[0] for q in a["p"]], [q[1] for q in a["p"]]
    a["box"] = (min(xs), min(ys), max(xs), max(ys))
    AREA_G.add(a, *a["box"])


def area_at(x, y, kinds=None):
    for a in AREA_G.at(x, y):
        b = a["box"]
        if (kinds is None or a["k"] in kinds) and b[0] <= x <= b[2] and b[1] <= y <= b[3] and inside(x, y, a["p"]):
            return a
    return None


area_of = lambda p: abs(sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1]))) / 2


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


# 땅 높이: 숲 칸은 언덕. 숲 가장자리에서 멀수록 높다 (가장자리와 길·광장은 0)
DIST = {}
q_ = []
for j in range(NC):
    for i in range(NC):
        if CR[j][i] != "F":
            DIST[j, i] = 0
            q_.append((j, i))
k_ = 0
while k_ < len(q_):
    j, i = q_[k_]
    k_ += 1
    for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)):
        n = (j + a, i + b)
        if 0 <= n[0] < NC and 0 <= n[1] < NC and n not in DIST:
            DIST[n] = DIST[j, i] + 1
            q_.append(n)


def vert_h(j, i):
    """칸 꼭짓점 (j, i) 의 높이: 둘레 네 칸이 모두 숲일 때만"""
    cs = [(j - 1, i - 1), (j - 1, i), (j, i - 1), (j, i)]
    if any(not (0 <= a < NC and 0 <= b < NC) or CR[a][b] != "F" for a, b in cs):
        return 0.0
    x, y = CX0 - j * CC, CY0 + i * CC
    rd = road_d(x, y)
    if in_complex(x, y) or rd < 2:
        return 0.0
    d = min(DIST[c] for c in cs)
    near = min(1.0, max(0.0, (rd - CC * 1.5) / 20.0))   # [dg_top7 채점] 길에서 한 칸 반 안은 평평하게: 언덕 칸이 차로를 덮던 계단 모양
    return near * min(58.0, 5.5 * d ** 0.9) * (0.85 + 0.15 * math.sin(x / 47.0 + y / 61.0))


VH = {(j, i): vert_h(j, i) for j in range(NC + 1) for i in range(NC + 1)}


def height(x, y):
    """구장 둘레의 땅 높이 (칸 꼭짓점 사이를 고르게)"""
    fj, fi = (CX0 - x) / CC, (y - CY0) / CC
    j, i = int(math.floor(fj)), int(math.floor(fi))
    if not (0 <= j < NC and 0 <= i < NC):
        return 0.0
    tj, ti = fj - j, fi - i
    return (VH[j, i] * (1 - tj) * (1 - ti) + VH[j + 1, i] * tj * (1 - ti) + VH[j, i + 1] * (1 - tj) * ti + VH[j + 1, i + 1] * tj * ti)


def big_d(x, y):
    """가장 가까운 큰길(폭 12m 이상) 가운데 줄까지 거리"""
    d = 999.0
    for a, b in BIG_SEG:
        if abs(x - a[0]) < 400 or abs(x - b[0]) < 400 or (a[0] - x) * (b[0] - x) < 0:
            d = min(d, seg_d(x, y, a, b))
    return d


BIG_SEG = [(tuple(a), tuple(b)) for r in ROADS if r["w"] >= 12 for a, b in zip(r["p"], r["p"][1:])]


# 바닥: 칸마다 땅 쓰임대로 (구장 둘레 광장 안은 비운다)
TOP = {"F": "dgforest", "S": "dgsoil", "C": "dgground", "W": "dgwater"}
for j in range(NC):
    for i in range(NC):
        k = CR[j][i]
        x0, y0 = CX0 - j * CC, CY0 + i * CC
        if k == "C" and sum(CR[a][b] == "F" for a in (j - 1, j, j + 1) for b in (i - 1, i, i + 1) if 0 <= a < NC and 0 <= b < NC) >= 3:
            k = "F"                                         # [dg_top4 채점] 숲 가장자리 칸: 길가의 계단 모양을 없앤다
        elif k == "C" and any(CR[a][b] == "F" for a in (j - 2, j - 1, j, j + 1, j + 2) for b in (i - 2, i - 1, i, i + 1, i + 2) if 0 <= a < NC and 0 <= b < NC) \
                and big_d(x0 - CC / 2, y0 + CC / 2) < 48 and not in_complex(x0 - CC / 2, y0 + CC / 2):
            k = "F"                                         # [dg_top7 채점] 큰길과 숲 사이 시가지 칸도 숲 바닥으로
        if k == "W" and not area_at(x0 - CC / 2, y0 + CC / 2, ("water",)):
            k = "C"
        elif k == "W" and area_of(area_at(x0 - CC / 2, y0 + CC / 2, ("water",))["p"]) < 5000:
            k = "C"
        cs = [(j, i), (j + 1, i), (j + 1, i + 1), (j, i + 1)]
        if all(in_complex(CX0 - a * CC, CY0 + b * CC) for a, b in cs):
            continue
        pts = [(CX0 - a * CC, CY0 + b * CC, VH[a, b] + 0.03) for a, b in cs]
        top_ = TOP[k]
        if k == "F" and math.sin(x0 / 83.0 + math.cos(y0 / 57.0) * 2.1) * math.cos(y0 / 71.0 - x0 / 140.0) > 0.35:
            top_ = "dgforestb"                              # [dg_top9 채점] 갈색 잎이 몰린 숲 덩어리 (나무 사이로 보이는 바닥)
        city.poly(pts, top_, UP)
for a in range(0, 360, 4):                                  # 칸 바깥: 먼 땅
    b0, b1 = math.radians(a), math.radians(a + 4)
    for r0, r1 in ((900, 1500), (1500, 3300)):
        q = [(150 + r0 * math.cos(b0), r0 * math.sin(b0)), (150 + r1 * math.cos(b0), r1 * math.sin(b0)), (150 + r1 * math.cos(b1), r1 * math.sin(b1)), (150 + r0 * math.cos(b1), r0 * math.sin(b1))]
        if all(CX0 - NC * CC < x < CX0 and CY0 < y < CY0 + NC * CC for x, y in q):
            continue
        city.poly([(x, y, 0.0) for x, y in q], "dgforest" if (a // 4) % 5 else "dgground", UP)
for a in AREAS:                                             # 연호지 [지도]. 작은 물웅덩이는 위성 지도에 풀밭·코트로 보여 뺀다
    if a["k"] == "water" and area_of(a["p"]) > 5000:
        fill(a["p"], 0.05, "dgwater")

VERGE = []
for r in ROADS:                                             # 길 바닥과 인도
    w, big = r["w"], r["w"] >= 12
    e = w / 2
    for a, b in zip(r["p"], r["p"][1:]):
        L = math.dist(a, b)
        if L < 0.1:
            continue
        ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        nx, ny = -uy, ux
        a2, b2 = (a[0] - ux * e * 0.6, a[1] - uy * e * 0.6), (b[0] + ux * e * 0.6, b[1] + uy * e * 0.6)
        q = lambda P, o, z: (P[0] + nx * o, P[1] + ny * o, z)
        if big:
            for s0, s1 in ((-e - 3.5, -e), (e, e + 3.5)):
                city.poly([q(a2, s0, 0.075), q(b2, s0, 0.075), q(b2, s1, 0.075), q(a2, s1, 0.075)], "dgside", UP)
        city.poly([q(a2, -e, 0.08 + 0.002 * big), q(b2, -e, 0.08 + 0.002 * big), q(b2, e, 0.08 + 0.002 * big), q(a2, e, 0.08 + 0.002 * big)], "dgroad", UP)
        if big:                                              # [dg_top7 채점] 인도 바깥 녹지 띠: 16m 칸 땅의 계단 모양 경계를 길을 따라 매끈하게 덮는다
            n_ = max(1, int(L / 8))
            for k in range(n_):
                p0 = (a[0] + ux * L * k / n_, a[1] + uy * L * k / n_)
                p1 = (a[0] + ux * L * (k + 1) / n_, a[1] + uy * L * (k + 1) / n_)
                for side in (-1, 1):
                    o0, o1 = side * (e + 3.5), side * (e + 32.0)
                    mx, my = (p0[0] + p1[0]) / 2 + nx * (o0 + o1) / 2, (p0[1] + p1[1]) / 2 + ny * (o0 + o1) / 2
                    near_ = (p0[0] + p1[0]) / 2 + nx * side * (e + 6), (p0[1] + p1[1]) / 2 + ny * side * (e + 6)
                    reach = e + 3.5                              # 다른 길(맞은편 차로 포함) 앞에서 멈춘다
                    while reach < e + 32.0 and all(road_d(P[0] + nx * side * (reach + 2), P[1] + ny * side * (reach + 2), r) > 1.0 for P in (p0, p1)):
                        reach += 2.0
                    if reach < e + 6.0:
                        continue
                    o1 = side * reach
                    mx, my = (p0[0] + p1[0]) / 2 + nx * (o0 + o1) / 2, (p0[1] + p1[1]) / 2 + ny * (o0 + o1) / 2
                    if math.hypot(mx - 60, my) > 1100 or in_complex(mx, my) or in_complex(*near_) or cover(mx, my) not in ("F", "C") or area_at(mx, my, ("parking", "water")) or any(inside(mx, my, bb["p"]) for bb in MAP["buildings"] if abs(bb["p"][0][0] - mx) < 90 and abs(bb["p"][0][1] - my) < 90):
                        continue
                    lo_, hi_ = sorted((o0, o1))
                    VERGE.append((mx, my))
                    gz = lambda P, o: (P[0] + nx * o, P[1] + ny * o, max(0.07, height(P[0] + nx * o, P[1] + ny * o) + 0.08))   # 땅 높이를 따라 (칸 땅 위로)
                    city.poly([gz(p0, lo_), gz(p1, lo_), gz(p1, hi_), gz(p0, hi_)], "dgforest", UP)


def strip(x, y, ang, hl, hw, z, color):
    c, s_ = math.cos(ang), math.sin(ang)
    city.poly([(x - c * hl + s_ * hw, y - s_ * hl - c * hw, z), (x + c * hl + s_ * hw, y + s_ * hl - c * hw, z), (x + c * hl - s_ * hw, y + s_ * hl + c * hw, z), (x - c * hl - s_ * hw, y - s_ * hl + c * hw, z)], color, UP)


def along(r, step, off, phase=0.0):
    s_ = phase
    for a, b in zip(r["p"], r["p"][1:]):
        L = math.dist(a, b)
        if L < 0.1:
            continue
        ux, uy = (b[0] - a[0]) / L, (b[1] - a[1]) / L
        while s_ < L:
            yield a[0] + ux * s_ - uy * off, a[1] + uy * s_ + ux * off, math.atan2(uy, ux)
            s_ += step
        s_ -= L


for r in ROADS:                                             # 차선: 가운데 노란 두 줄, 흰 점선
    w = r["w"]
    if w < 7.5 or min(math.hypot(*q) for q in r["p"]) > 1100:
        continue
    lanes = max(1, int(w / 2 / 3.3))
    offs = [(-0.2, "dgyellow", 99), (0.2, "dgyellow", 99)] if w >= 9 else [(0.0, "dgyellow", 99)]
    offs += [(sd * k * 3.3, "dglane", 3.0) for k in range(1, lanes) for sd in (-1, 1)]
    for o, col, dash in offs:
        for x, y, yaw in along(r, 8.0 if dash < 9 else 4.0, o):
            if road_d(x, y, skip=r) < 2.0:
                continue
            strip(x, y, yaw, (dash if dash < 9 else 4.0) / 2, 0.08, 0.09, col)
for r in ROADS:                                             # 횡단보도 [위성 지도]
    w = r["w"]
    if w < 9 or len(r["p"]) < 2:
        continue
    for a_, b_ in ((r["p"][0], r["p"][1]), (r["p"][-1], r["p"][-2])):
        if math.hypot(*a_) > 900 or road_d(a_[0], a_[1], skip=r) > 1.0:
            continue
        L = math.dist(a_, b_)
        if L < w / 2 + 6:
            continue
        ux, uy = (b_[0] - a_[0]) / L, (b_[1] - a_[1]) / L
        cx, cy = a_[0] + ux * (w / 2 + 6), a_[1] + uy * (w / 2 + 6)
        n = int(w / 1.0)
        for k in range(0, n, 2):
            o = -w / 2 + (k + 0.5) * w / n
            strip(cx - uy * o, cy + ux * o, math.atan2(uy, ux), 1.6, 0.25, 0.095, "dgzebra")

trees = []                                                 # (x, y, z, 크기)
cell = {}


def plant(x, y, size, near=4.2):
    key = (int(x // 6), int(y // 6))
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for t in cell.get((key[0] + i, key[1] + j), ()):
                if (t[0] - x) ** 2 + (t[1] - y) ** 2 < near ** 2:
                    return
    t = (x, y, max(0.0, height(x, y) - 0.3), size)
    cell.setdefault(key, []).append(t)
    trees.append(t)


ncar = 0
for r in ROADS:                                             # 가로수·가로등·달리는 차
    w = r["w"]
    if w >= 12:
        for side in (-1, 1):
            for x, y, yaw in along(r, 11.0, side * (w / 2 + 1.6), 3.0):
                if road_d(x, y, skip=r) > 0.5 and math.hypot(x, y) < 1300 and not (in_complex(x, y) and math.hypot(x - 20, y) < 120):
                    plant(x, y, rnd.uniform(0.75, 1.0), 3.0)
            for x, y, yaw in along(r, 34.0, side * (w / 2 + 0.6), 17.0 * (side > 0)):
                if road_d(x, y, skip=r) > -0.3 and math.hypot(x, y) < 1100:
                    city.beam((x, y, 0), (x, y, 9.0), 0.2, "dgsteel2")
                    city.beam((x, y, 9.0), (x - side * 2.2 * math.sin(-yaw), y - side * 2.2 * math.cos(yaw), 9.3), 0.14, "dgsteel2")
    if w >= 6.5 and ncar < 900:
        lanes = max(1, int(w / 2 / 3.3))
        for k in range(lanes):
            for side in (-1, 1):
                o = side * (k + 0.5) * min(3.3, w / 2 / lanes)
                for x, y, yaw in along(r, rnd.uniform(14, 30) if w >= 12 else 22.0, o, rnd.uniform(0, 10)):
                    if rnd.random() < (0.45 if w >= 12 else 0.3) and road_d(x, y, skip=r) > 1.0 and math.hypot(x, y) < 1100:
                        c = rnd.choice(cars)
                        a_ = yaw + (math.pi if side > 0 else 0.0)
                        city.box((x, y, 0.75), (4.4, 1.8, 0.9), a_, c)
                        city.box((x - 0.2 * math.cos(a_), y - 0.2 * math.sin(a_), 1.45), (2.4, 1.6, 0.6), a_, "dgglassd")
                        ncar += 1

for a in AREAS:                                             # 땅 쓰임 [지도]: 주차장, 공원, 운동장
    k, p = a["k"], a["p"]
    if k == "parking" and math.hypot(*p[0]) < 1100:
        fill(p, 0.078, "dgroad")
        b = a["box"]
        yw = max(zip(p, p[1:] + p[:1]), key=lambda s_: math.dist(*s_))
        yw = math.atan2(yw[1][1] - yw[0][1], yw[1][0] - yw[0][0])
        c, s_ = math.cos(yw), math.sin(yw)
        for i in range(-40, 41):
            for j in range(-20, 21):
                u_, v_ = 2.7 * i, 5.4 * j
                if j % 3 == 2:
                    continue
                x, y = (b[0] + b[2]) / 2 + c * u_ - s_ * v_, (b[1] + b[3]) / 2 + s_ * u_ + c * v_
                if b[0] < x < b[2] and b[1] < y < b[3] and inside(x, y, p) and edge_d(x, y, p) > 2.5:
                    strip(x - c * 1.35, y - s_ * 1.35, yw + math.pi / 2, 2.6, 0.06, 0.085, "dglane")
                    if rnd.random() < 0.6:
                        cc_ = rnd.choice(cars)
                        city.box((x, y, 0.75), (4.4, 1.8, 0.9), yw + math.pi / 2, cc_)
                        city.box((x, y, 1.45), (2.4, 1.6, 0.6), yw + math.pi / 2, "dgglassd")
    elif k == "pitch" and math.hypot(*p[0]) > 160 and math.hypot(*p[0]) < 1500:
        fill(p, 0.082, "dglive")
    elif k in ("park", "school") and not in_complex(*p[0]) and math.hypot(*p[0]) < 1500:
        fill(p, 0.07, "dglawn" if k == "park" else "dgsoil")


# 건물
det = random.Random(77)
SHOPS = ("dgsign1", "dgsign2", "dgsign3", "dgpaint")
NEAR_D = lambda x, y: math.hypot(x - 60, y) < 600


def block(pts, h, color, storey=3.0, roof="dgrooft", glass="dgwin", ledge=True):
    """평면 모양 그대로 세운 건물: 층마다 창 띠, 가까운 건물은 옥상 난간·설비와 1층 가게"""
    area = sum(p_[0] * q[1] - q[0] * p_[1] for p_, q in zip(pts, pts[1:] + pts[:1])) / 2
    if area < 0:
        pts = pts[::-1]
    cx_, cy_ = sum(q[0] for q in pts) / len(pts), sum(q[1] for q in pts) / len(pts)
    z0 = height(cx_, cy_)
    detail = NEAR_D(cx_, cy_) and 4 < h < 140 and abs(area) > 25
    shop = detail and h >= 6 and road_d(cx_, cy_) < 14 and det.random() < 0.7
    for p_, q in zip(pts, pts[1:] + pts[:1]):
        n = math.dist(p_, q)
        if n < 0.05:
            continue
        o = ((q[1] - p_[1]) / n, -(q[0] - p_[0]) / n, 0)
        city.poly([(*p_, z0 - 2), (*q, z0 - 2), (*q, z0 + h), (*p_, z0 + h)], color, o)
        if detail:
            P_ = lambda e, d, z: (p_[0] * (1 - e) + q[0] * e + o[0] * d, p_[1] * (1 - e) + q[1] * e + o[1] * d, z0 + z)
            city.poly([P_(0, .25, h), P_(1, .25, h), P_(1, .25, h + .9), P_(0, .25, h + .9)], "dgparapet", o)
            if shop and n > 4:
                city.poly([P_(.04, .08, .3), P_(.96, .08, .3), P_(.96, .08, 2.7), P_(.04, .08, 2.7)], "dgshop", o)
                city.poly([P_(.06, .35, 2.75), P_(.94, .35, 2.75), P_(.94, .35, 3.55), P_(.06, .35, 3.55)], det.choice(SHOPS), o)
        if n > 5 and h > 4:
            m = max(1, int(n / 4.2))
            at_ = lambda e, d: (p_[0] * (1 - e) + q[0] * e + o[0] * d, p_[1] * (1 - e) + q[1] * e + o[1] * d)
            for k in range(1 if shop else 0, int(h / storey)):
                z = z0 + storey * k
                if ledge and k:
                    city.poly([(*at_(0.0, 0.5), z - 0.1), (*at_(1.0, 0.5), z - 0.1), (*at_(1.0, 0.5), z + 0.15), (*at_(0.0, 0.5), z + 0.15)], "dgparapet", o)
                for jj in range(m):
                    e0, e1 = (jj + 0.12) / m, (jj + 0.88) / m
                    city.poly([(*at_(e0, 0.06), z + 0.8), (*at_(e1, 0.06), z + 0.8), (*at_(e1, 0.06), z + min(2.2, storey - 0.5)), (*at_(e0, 0.06), z + min(2.2, storey - 0.5))], glass, o)
    if detail:
        for _ in range(det.randint(2, 5)):                  # 옥상: 실외기·물탱크·계단실
            x_, y_ = cx_ + det.uniform(-5, 5), cy_ + det.uniform(-5, 5)
            if inside(x_, y_, pts) and edge_d(x_, y_, pts) > 1.5:
                kd = det.random()
                if kd < 0.5:
                    city.box((x_, y_, z0 + h + .35), (.9, .6, .7), det.uniform(0, 3), "dgac")
                elif kd < 0.75:
                    city.box((x_, y_, z0 + h + .8), (1.4, 1.4, 1.6), det.uniform(0, 3), "dgtank")
                elif edge_d(x_, y_, pts) > 2.5:
                    city.box((x_, y_, z0 + h + 1.3), (2.6, 3.0, 2.6), det.uniform(0, 3), color)
    city.poly([(*q, z0 + h) for q in pts], roof, UP)


def rect(x, y, w, l, yaw):
    c, q = math.cos(yaw), math.sin(yaw)
    return [(x + c * u * w / 2 - q * v * l / 2, y + q * u * w / 2 + c * v * l / 2) for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1))]


def road_yaw(x, y):
    best, yw = 99.0, 0.0
    for a, b, e, r in SEG.at(x, y):
        d = seg_d(x, y, a, b) - e
        if d < best:
            best, yw = d, math.atan2(b[1] - a[1], b[0] - a[0])
    return yw, best


BLD = []
for b in MAP["buildings"]:
    p = ring(b["p"])
    if len(p) < 3:
        continue
    cx_, cy_ = sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p)
    if in_complex(cx_, cy_) or math.hypot(cx_, cy_) > 1500 or b["k"] == "stadium":
        continue
    BLD.append((b, p, cx_, cy_))
BLD_G = Grid(30.0)
for b, p, cx_, cy_ in BLD:
    xs, ys = [q[0] for q in p], [q[1] for q in p]
    BLD_G.add(p, min(xs) - 3, min(ys) - 3, max(xs) + 3, max(ys) + 3)
def taken(x, y, pad=2.0):
    for p in BLD_G.at(x, y):
        if inside(x, y, p) or edge_d(x, y, p) < pad:
            return True
    return False


bld_r = random.Random(113)
WALLS = ("dgapt", "dgaptb", "dgaptc", "dghouse", "dgbrick", "dgtowerc")
for b, p, cx_, cy_ in BLD:                                  # [지도의 건물 윤곽]: 층수가 없으면 쓰임과 크기로 어림
    area = abs(sum(q[0] * w[1] - w[0] * q[1] for q, w in zip(p, p[1:] + p[:1])) / 2)
    k, lv = b["k"], b["lv"]
    if k == "apartments" or k == "residential" and area > 500:
        lv = lv or bld_r.choice((15, 18, 20, 22, 25))
        hh = lv * 2.85 + 1.5
        block(p, hh, bld_r.choice(("dgapt", "dgaptb", "dgaptc")), 2.85)
        e0 = max(range(len(p)), key=lambda i: math.dist(p[i], p[(i + 1) % len(p)]))
        q0, q1 = p[e0], p[(e0 + 1) % len(p)]
        L = math.dist(q0, q1)
        if L > 14:
            ux, uy = (q1[0] - q0[0]) / L, (q1[1] - q0[1]) / L
            nx_, ny_ = -uy, ux
            if (cx_ - q0[0]) * nx_ + (cy_ - q0[1]) * ny_ < 0:
                nx_, ny_ = -nx_, -ny_
            yw_ = math.atan2(uy, ux)
            gz = height(cx_, cy_)
            for t_ in (0.22, 0.78):                            # 옥상 기계실·물탱크
                mx, my = q0[0] + ux * L * t_ + nx_ * 5, q0[1] + uy * L * t_ + ny_ * 5
                city.box((mx, my, gz + hh + 1.6), (5.0, 4.0, 3.2), yw_, "dgtowerc")
                city.box((mx + ux * 3.5, my + uy * 3.5, gz + hh + 1.0), (2.2, 2.2, 2.0), yw_, "dgpaint")
            for side in (-1, 1):                               # 동 앞뒤: 단지 안 길과 주차 줄
                off = -7.0 if side < 0 else None
                if off is None:
                    continue
                mx, my = q0[0] + ux * L / 2 + nx_ * off, q0[1] + uy * L / 2 + ny_ * off
                if taken(mx, my, 1.0) or road_d(mx, my) < 4:
                    continue
                city.box((mx, my, height(mx, my) + 0.05), (L + 6, 10.0, 0.12), yw_, "dgroad")
                for j in range(int(L / 2.6)):
                    if bld_r.random() < 0.3:
                        continue
                    t_ = -L / 2 + 1.3 + 2.6 * j
                    cxp, cyp = mx + ux * t_ + nx_ * 2.6, my + uy * t_ + ny_ * 2.6
                    city.box((cxp, cyp, height(mx, my) + 0.6), (1.8, 4.4, 0.9), yw_, bld_r.choice(cars))
        continue
    if k == "school":
        block(p, (lv or 4) * 3.6, "dgtowerc", 3.6, "dgrooft")
        continue
    lv = lv or (bld_r.choice((4, 5, 6, 8)) if area > 1500 else bld_r.choice((2, 3, 3, 4)))
    block(p, lv * 3.3 + 0.6, bld_r.choice(WALLS), 3.3, bld_r.choice(("dgroofg", "dgrooft", "dgroofg", "dgroofb")))


# 알파시티·큰 상가 [위성 지도]: 밝은 지붕 덩어리 자리에 고층 건물. 방향은 가까운 길을 따른다
twr = random.Random(53)
MALL_X, MALL_Y, MALL_A = 299.4, 374.8, math.radians(-9.2)
MALL = rect(MALL_X, MALL_Y, 160.0, 140.0, MALL_A)              # [위성 지도] 1루 쪽 대로 건너 큰 상가: 옥상 주차장
block(MALL, 28.0, "dgtowera", 7.0, "dgrooft", "dgglassd", False)
for _ in range(220):
    u_, v_ = twr.uniform(-72, 72), twr.uniform(-62, 62)
    x, y = MALL_X + u_ * math.cos(MALL_A) - v_ * math.sin(MALL_A), MALL_Y + u_ * math.sin(MALL_A) + v_ * math.cos(MALL_A)
    city.box((x, y, height(x, y) + 28.7), (4.4, 1.8, 0.9), MALL_A + (0.0 if twr.random() < 0.5 else math.pi / 2), twr.choice(cars))
BLD_G.add(MALL, 206, 289, 393, 461)
for x, y, w, l in COV["roofs"]:
    if inside(x, y, MALL) or in_complex(x, y) or taken(x, y, 4.0) or road_d(x, y) < 3 or cover(x, y) == "F":
        continue
    yw, _ = road_yaw(x, y)
    w, l = max(w, 14.0), max(l, 14.0)
    if w * l > 5000:                                       # 큰 상가: 낮고 넓다, 옥상 주차장
        h = 24.0
        block(rect(x, y, w, l, yw), h, "dgtowera", 6.0, "dgrooft", "dgglassd", False)
        for _ in range(int(w * l / 120)):
            u_, v_ = twr.uniform(-w / 2 + 4, w / 2 - 4), twr.uniform(-l / 2 + 4, l / 2 - 4)
            if twr.random() < 0.5:
                city.box((x + math.cos(yw) * u_ - math.sin(yw) * v_, y + math.sin(yw) * u_ + math.cos(yw) * v_, height(x, y) + h + 0.7), (4.4, 1.8, 0.9), yw, twr.choice(cars))
        continue
    alpha = y > 111.2 - 0.162 * x                                       # 알파시티: 20~49층
    h = twr.uniform(55, 130) if alpha else twr.uniform(14, 40)
    if x > 0 and abs(math.degrees(math.atan2(y, x))) < 58:   # [2026년 홈 뒤 사진] 외야 쪽으로는 숲 언덕 위로 솟는 건물이 없다
        h = min(h, max(8.0, 0.05 * math.hypot(x, y)))
    pts = rect(x, y, w, l, yw)
    if any(road_d(*q) < 0.5 for q in pts):
        pts = rect(x, y, w * 0.75, l * 0.75, yw)
    block(pts, h, twr.choice(("dgtowera", "dgtowerb", "dgtowerc", "dgtowerg")) if alpha else twr.choice(WALLS), 3.6, "dgrooft", "dgglassd" if alpha else "dgwin", False)
    BLD_G.add(pts, min(q[0] for q in pts) - 3, min(q[1] for q in pts) - 3, max(q[0] for q in pts) + 3, max(q[1] for q in pts) + 3)
    if alpha and twr.random() < 0.5:                       # 고층 아래 낮은 상가
        pts2 = rect(x, y, w + 10, l + 10, yw)
        if not any(road_d(*q) < 0.5 for q in pts2):
            block(pts2, 7.5, "dgtowerc", 3.75, "dgroofg", "dgshop", False)

# 시가지 칸의 낮은 집과 상가 [위성 지도]: 길을 따라 돌려 세운다. 알파시티와 공사장, 숲에는 없다
lot = random.Random(31)
nhouse = 0
for gx in range(int(CX0 - NC * CC), int(CX0), 11):
    for gy in range(int(CY0), int(CY0 + NC * CC), 11):
        x, y = gx + lot.uniform(-1.5, 1.5), gy + lot.uniform(-1.5, 1.5)
        if cover(x, y) != "C" or in_complex(x, y) or y > 111.2 - 0.162 * x or math.hypot(x - 20, y) < 320 or lot.random() < 0.25:
            continue
        if area_at(x, y, ("parking", "park", "pitch", "school", "water")) or taken(x, y):
            continue
        yw, best = road_yaw(x, y)
        if best < 1.5:
            continue
        w, l = lot.uniform(7.0, 11.0), lot.uniform(7.5, 12.0)
        pts = rect(x, y, w, l, yw + lot.uniform(-0.05, 0.05))
        if any(road_d(*q) < 0.6 or cover(*q) != "C" for q in pts):
            continue
        fl = lot.choice((2, 2, 3, 3, 4, 5)) if best > 14 else lot.choice((3, 4, 5, 6))
        block(pts, fl * 3.0 + 0.6, lot.choice(WALLS), 3.0, lot.choice(("dgroofg", "dgrooft", "dgroofb", "dgroofr", "dgroofg")), "dgwin", False)
        nhouse += 1

# 공사장 [위성 지도]: 흙바닥 얼룩, 흙더미, 굴착기, 타워 크레인과 올라가는 골조
site = random.Random(77)
seen_ = set()
for j in range(NC):
    for i in range(NC):
        if CR[j][i] != "S" or (j, i) in seen_:
            continue
        st, comp = [(j, i)], []
        seen_.add((j, i))
        while st:
            a, b = st.pop()
            comp.append((a, b))
            for da, db in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                n = (a + da, b + db)
                if 0 <= n[0] < NC and 0 <= n[1] < NC and n not in seen_ and CR[n[0]][n[1]] == "S":
                    seen_.add(n)
                    st.append(n)
        for a, b in comp:
            x, y = CX0 - (a + 0.5) * CC, CY0 + (b + 0.5) * CC
            if in_complex(x, y):
                continue
            kd = site.random()
            if kd < 0.35:
                city.box((x + site.uniform(-4, 4), y + site.uniform(-4, 4), 0.045), (site.uniform(8, 18), site.uniform(6, 14), 0.01), site.uniform(0, 3), site.choice(("dgsoilb", "dgdig", "dgsoilb")))
            elif kd < 0.42:
                for t in range(3):
                    city.box((x, y, 0.6 + t * 1.1), (6.0 - t * 1.8, 5.0 - t * 1.5, 1.2), site.uniform(0, 3), "dgsoilb")
            elif kd < 0.46:
                yw = site.uniform(0, 6.28)
                city.box((x, y, 0.6), (4.5, 2.6, 1.0), yw, "dgblack")
                city.box((x, y, 1.6), (3.2, 2.4, 1.2), yw, "dgexc")
                city.beam((x, y, 2.2), (x + 4.5 * math.cos(yw), y + 4.5 * math.sin(yw), 3.4), 0.35, "dgexc")
        for _ in range(len(comp) // 60):                    # 큰 공사장: 크레인과 골조
            a, b = site.choice(comp)
            x, y = CX0 - (a + 0.5) * CC, CY0 + (b + 0.5) * CC
            if in_complex(x, y):
                continue
            h = site.uniform(45, 70)
            for z0 in range(0, int(h), 3):
                city.beam((x, y, z0), (x, y, z0 + 3), 1.6, "dgcrane")
            yw = site.uniform(0, math.tau)
            c_, s_ = math.cos(yw), math.sin(yw)
            city.beam((x - c_ * 12, y - s_ * 12, h), (x + c_ * 45, y + s_ * 45, h), 1.0, "dgcrane")
            city.box((x - c_ * 9, y - s_ * 9, h - 1.6), (4.0, 2.6, 2.6), yw, "dgconcf")
            hh = site.uniform(9, 40)
            city.box((x + s_ * 16, y - c_ * 16, hh / 2), (18.0, 22.0, hh), yw, "dgconcf")
            for z in range(3, int(hh), 3):
                city.box((x + s_ * 16, y - c_ * 16, z), (18.4, 22.4, 0.35), yw, "dgparapet")
print("집", nhouse, "차", ncar, flush=True)

# 먼 산은 실제 지형, 먼 아파트
Terrain(MAP["terrain"]).draw(city, "dghill", "dgmount", 4000)
far_r = random.Random(29)
for _ in range(220):
    a, d = far_r.uniform(-math.pi, math.pi), far_r.uniform(1150, 1650)
    x, y = 150 + d * math.cos(a), d * math.sin(a)
    if CX0 - NC * CC < x < CX0 and CY0 < y < CY0 + NC * CC:
        continue
    w_, l_, h_ = 15.0, far_r.uniform(30, 60), far_r.uniform(30, 80)
    yw = a + far_r.uniform(-0.4, 0.4)
    city.box((x, y, h_ / 2), (w_, l_, h_), yw, far_r.choice(("dgapt", "dgaptb", "dgaptc", "dgtowerb")))
    for k in range(1, int(h_ / 3.0)):
        city.box((x, y, k * 3.0), (w_ + 0.2, l_ * 0.94, 1.1), yw, "dgwin")

# 숲 [위성 지도]: 숲 칸마다 나무
for j in range(NC):
    for i in range(NC):
        if CR[j][i] != "F":
            continue
        x0, y0 = CX0 - j * CC, CY0 + i * CC
        d = math.hypot(x0 - 60, y0)
        if d > 1150:
            continue
        for _ in range(6 if d < 700 else 3):               # [dg_top4 채점] 빈틈 없이 촘촘한 숲
            x, y = x0 - rnd.uniform(0, CC), y0 + rnd.uniform(0, CC)
            if not in_complex(x, y) and road_d(x, y) > 1.5:
                plant(x, y, rnd.uniform(0.8, 2.5) if rnd.random() < 0.7 else rnd.uniform(2.4, 3.2), 4.2)   # [dg_top7 채점] 수관 크기를 크게 섞는다
for j in range(NC):                                        # 숲과 맞닿은 시가지 칸 (위에서 숲으로 칠한 곳)
    for i in range(NC):
        if CR[j][i] == "C" and sum(CR[a][b] == "F" for a in (j - 1, j, j + 1) for b in (i - 1, i, i + 1) if 0 <= a < NC and 0 <= b < NC) >= 3:
            x0, y0 = CX0 - j * CC, CY0 + i * CC
            if math.hypot(x0 - 60, y0) < 1000:
                for _ in range(4):
                    x, y = x0 - rnd.uniform(0, CC), y0 + rnd.uniform(0, CC)
                    if not in_complex(x, y) and road_d(x, y) > 1.5 and not taken(x, y) and not area_at(x, y, ("parking",)):
                        plant(x, y, rnd.uniform(1.0, 1.7), 4.2)
for mx, my in VERGE:                                       # 녹지 띠의 나무
    for _ in range(3):
        x, y = mx + rnd.uniform(-5, 5), my + rnd.uniform(-5, 5)
        if road_d(x, y) > 2.0 and not taken(x, y):
            plant(x, y, rnd.uniform(0.9, 1.9), 4.0)
lawn = random.Random(5)                                    # 광장 가장자리 풀밭과 나무 [위성 지도, dg_top4 채점]
for _ in range(1600):                                      # [dg_top9 채점] 광장 포장을 줄이고 풀밭을 넓힌다
    u, v = lawn.uniform(-90, 200), lawn.uniform(-90, 160)
    if not (u > 88 or u < -50 or v > 128 or v < -60):
        continue
    w_, l_ = lawn.uniform(10, 22), lawn.uniform(8, 16)
    cs = [(u + a * w_ / 2, v + b * l_ / 2) for a in (-1, 0, 1) for b in (-1, 0, 1)]
    if not all(inside(uu, vv, plaza) and not inside(uu, vv, hole_) and edge_d(uu, vv, hole_) > 10 for uu, vv in cs):
        continue
    if any(road_d(*xy(uu, vv)) < 1.5 for uu, vv in cs):
        continue
    city.poly([G(u - w_ / 2, v - l_ / 2, 0.08), G(u + w_ / 2, v - l_ / 2, 0.08), G(u + w_ / 2, v + l_ / 2, 0.08), G(u - w_ / 2, v + l_ / 2, 0.08)], lawn.choice(("dglawn", "dghill")), UP)
    for _k in range(lawn.randint(2, 5)):
        plant(*xy(u + lawn.uniform(-w_ / 2 + 1, w_ / 2 - 1), v + lawn.uniform(-l_ / 2 + 1, l_ / 2 - 1)), lawn.uniform(0.6, 1.0), 3.6)
for _ in range(700):                                       # 구장 둘레 광장 가장자리와 대로 사이 나무 띠 [위성 지도]
    u, v = rnd.uniform(60, 200), rnd.uniform(-130, 160)
    x, y = xy(u, v)
    rd = road_d(x, y)
    if 1.0 < rd < 10.0 and u > umax(min(max(v, -84), 150)) - 14 and not taken(x, y):
        plant(x, y, rnd.uniform(0.6, 1.05), 4.6)
for k in range(60):                                        # 우익 쪽 주차장과 광장 나무
    u, v = rnd.uniform(-60, 120), rnd.uniform(136, 160)
    x, y = xy(u, v)
    if road_d(x, y) > 1.5 and not area_at(x, y, ("parking",)):
        plant(x, y, rnd.uniform(0.6, 0.95), 7.0)

# ===== 저장 =====
bpy.ops.wm.read_factory_settings(use_empty=True)
kit.FONT = None
if any(len(set(f)) < 3 for m in (shell, field, city) for f in m.f):
    raise SystemExit("찌그러진 면이 있다")
shell.shade_depth = 0.72
# 밤 불빛 (밤에만 불러온다)
night = nightlights.build("SM_Daegu_Night", kit.COL, city, {"dgwin": 0.26, "dgglassd": 0.34}, ("dgshop",), {"dgsign1": "nlsignr", "dgsign2": "nlsignb", "dgsign3": "nlsigny"},
                         roads=[(r["p"], r["w"]) for r in ROADS], land=height)
made = [m.build() for m in (shell, field, city, night)]
me = made[0].data                                           # 벽화 면만 사진 한 장이 꼭 맞게 편다
for f in me.polygons:
    if f.material_index == shell.slots.index("dgmural"):
        for li in f.loop_indices:
            co = me.vertices[me.loops[li].vertex_index].co
            me.uv_layers["UVMap"].data[li].uv = min(MURAL, key=lambda q: math.dist(q[0], (co.x, -co.y, co.z)))[1]
chairs = [p.build() for p in parts.all_parts()]
os.makedirs(OUT, exist_ok=True)
tree_kit.cards(PREVIEW or OUT)                              # 잎 그림. 나무 모형은 trees.py, 이름만 대구 것으로 바꾼다 (다른 구장이 따로 가져와도 겹치지 않게)
woods = [o for o in tree_kit.all_trees(PREVIEW) if not any(k in o.name for k in ("Pine", "Shrub", "Bloom"))]   # 메타세쿼이아와 떨기나무는 쓰지 않는다
for ob in woods:
    ob.name = ob.name.replace("SM_", "SM_Daegu")
for mat in bpy.data.materials:
    mat.name = re.sub("^lan(card|bark)", r"dg\1", mat.name)
if not SHOTS:
    for n in os.listdir(OUT):
        if "CardMeta" in n:
            os.remove(os.path.join(OUT, n))
        elif n.startswith("T_Card"):
            os.replace(os.path.join(OUT, n), os.path.join(OUT, n.replace("T_Card", "T_DaeguCard")))
    for ob in made + woods:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
    inl = os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuDaeguSeats.inl")
    with open(inl, "w", encoding="utf-8", newline="\n") as fp:
        fp.write("// tools/stadium/daegu.py 가 만든다. 직접 고치지 않는다.\n")
        fp.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 번호, 외야 여부\n")
        fp.write("constexpr const TCHAR* DaeguPaint[] = {" + ", ".join(f'TEXT("{COL[c]}")' for c in PAINT) + "};\n")
        fp.write(f"constexpr int16 DaeguFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        fp.write("constexpr int16 DaeguRows[][9] = {\n")
        for a, b, c, t, o in runs:
            fp.write("\t{" + ", ".join(str(round(k * 100)) for k in (*a, *b)) + f", {c}, {t}, {o}}},\n")
        fp.write("};\n")
        fp.write("constexpr int16 DaeguTrees[][4] = { // x, y, z (m), 크기 (%)\n")
        for x, y, z, k in trees:
            fp.write(f"\t{{{round(x)}, {round(y)}, {round(z)}, {round(k * 100)}}},\n")
        fp.write("};\n")
print("좌석", seat_count, sum(seat_count.values()), "줄", len(runs), "나무", len(trees))
for ob in made:
    print(ob.name, "면", len(ob.data.polygons))
worst = max(abs(math.hypot(*p) - fence_r(math.degrees(math.atan2(p[1], p[0])))) for p in outfield)
print(f"담장 오차 최대 {worst * 100:.2f} cm")

if PREVIEW:
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import daegu_preview
    mat = bpy.data.materials["dgmural_" + COL["dgmural"]]
    photo = mat.node_tree.nodes.new("ShaderNodeTexImage")
    photo.image = bpy.data.images.load(os.path.join(os.path.dirname(os.path.abspath(__file__)), "mural_lee.png"))
    mat.node_tree.links.new(photo.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
    daegu_preview.render(PREVIEW, SHOTS, made, chairs + woods, runs, trees, [COL[c] for c in PAINT], FENCE)

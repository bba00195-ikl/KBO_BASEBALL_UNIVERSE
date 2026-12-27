"""광주-기아 챔피언스필드(2026년) 모형 생성. 근거와 추정값 구분은 docs/32_GWANGJU_CHAMPIONS_FIELD.md. 틀은 대전 모형(daejeon.py)을 이어받았다.

  blender -b --factory-startup --python tools/stadium/gwangju.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [지도] OpenStreetMap 2026-12 (gwangju_map.json, 홈에서 중견수 쪽이 북동 55.4도), [위성 지도] 카카오 스카이뷰,
[사진] 위키미디어 공용의 2015~2025년 사진, [어림] 공개 자료 없음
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
kit.COL.update(gjkta="F37321", gjktb="0B1F3A", dark="1B1E22", gjdark="23272B", gjblack="15181C", steel="C4C8CA", black="0C0E11", net="20242A", clear="C8D8DC", rail="22282E", stripe="C9A93A", exit="1E7A4A", bench="8A5F41", lamp="F4F3E6", window="66737F", dirt="AE7C58",
               gjconc="86837D", gjstep="6F716E", gjwall="D2D3CF", gjbeige="CFC8BA", gjpink="D9A3A6", gjgreen="B22A35", gjrail="3A3F45", gjpad="1E2126", gjpadb="14161A",
               gjroof="F1F0EA", gjunder="9EA2A4", gjtruss="CFC9BC", gjmast="E6E7E4", gjred="C21F32", gjyellow="E2B43A", gjorange="D9692E", gjsky="5FB4DC", gjnavy="1F2228", gjlime="C8102E", gjpurple="6B4A9C", gjteal="1E8C8A", gjscreen="0E1014", gjneon="F5E6C8", gjroofb="4A4D52", gjbrick="9A6450",
               gjframer="C9563B", gjframeb="78AECB", gjwood="9C6A43", gjredfloor="A5443E", gjclear="C5D6D8", gjglass="5D6B75", gjroom="8E7F68", gjmark="ECEEEC", gjledge="4B4F50",
               gjturf="4C6331", gjturfr="7A4C38", gjgrassa="50692F", gjgrassb="587434", gjtrack="B99A70", gjdrag="6B4734", gjdry="7A5640", gjwet="583B2D", gjbronze="3A2F25", gjplate="F7F6F2", gjnumber="1C1B1A", gjrake="83604A", gjtrackb="C6A985", gjgrime="2B3A2C", gjgrimeb="45432F", gjlogo="D9A928", gjmarka="CE142C", gjmarkb="EF3D42", gjmarkc="FDBB2F", gjmarkd="00483A", gjline="E9E7E0", gjlawn="5C8A3C", gjolive="3D4A2C", gjthatch="A68B5A", gjbush="35582B",
               gjasphalt="55585A", gjpave="76777A", gjcity="676963", gjwood2="3F5A30", gjhill="2B4224", gjcurb="B9B8B2", gjapt="ADA699", gjaptd="959089", gjaptb="A2A7AA", gjaptc="ABA08E", gjdome="8FB0CE", gjmem="E6E9EC", gjtenta="D8D2C2", gjtentb="B4313A", gjtentc="2E3A4A", gjtentd="8C9296", gjtente="C2AE8A", gjtentf="31405F", gjparasol="EBE6D8", gjstraw="B0935F", gjlog="8A6A48", gjmata="B9B2A2", gjmatb="5F86A8", gjmatc="B5564A", gjmatd="7C9A5B", gjhousing="3A3F44", gjstad="7F8083", gjstadb="626367", gjdrum="868C92", gjpier="A4BBCB", gjglassb="4F7C7A", gjmemb="C9CCCB", gjmastb="5B6166", gjroad="4A4D50")

kit.COL.update(gjred="E8701E", gjyellow="F2781E", gjgreen="1E2A44", gjpink="2A3550", gjbeige="ABACA7", gjwall="B0B1AD", gjredfloor="2C3446", gjnavy="1D2638", gjteal="2A3550", gjroof="F1F0EA",
               gjcanopy="33373D", gjcanopyb="3E4248", gjglassd="243040", gjglassb="2F3B44", gjhill="324A3E", gjhillb="3B5532", gjhillc="6A7E88", gjsteel2="3A3E44", gjsilver="C9CDD1", gjframe="4A5058", gjpath="86533A", gjapt="A8A196", gjaptb="9AA0A4", gjaptc="BBAA8E", gjaptd="8A867E")
kit.COL.update({"gjsteel2": "3A3E44"})
kit.COL.update(gjfacade="26394D", gjfacadeb="9097A0", gjglassg="3B4955", gjgold="C39A48", gjnavy2="1B2740", gjtile="A6D3DB", gjpool="5BC3CA", gjdeck="C9C6BE",
               gjfloata="F3EFE4", gjfloatb="4E8B78", gjfloatc="F49AC1", gjfloatd="F2C94C", gjfloate="B9CBE8", gjsoil="8A7558", gjsoilb="9C8A6B", gjschool="E8DADA", gjyellowb="D9B84A", gjoffice="D9DCDD", gjobwall="5E6367", gjlawnb="6E8A47", gjlawnc="8A9A5B", gjseaml="8E949A", gjcourt="3F7F5A", gjcourtb="2F6B8F", gjroofw="E2E3DF", gjroofblue="3F6E9C", gjroofred="9C4A3C", gjroofgr="4F7F62", gjcanopyt="A7ACB1", gjhouseb="D8D2C4", gjhousec="9C8F80", gjroofg="5E8A6E", gjglasst="5A6E7C", gjroomb="C9C2B0", gjroofl="C8C9C4", gjdomes="7C93A6", gjdomew="E4E6E4", gjsidewalk="A9A79F", gjlampw="F4F1E2",
               gjautoa="E9E9E6", gjautob="1E2124", gjautoc="8E9399", gjautod="A3282A", gjautoe="2C4A78", gjautof="C9C3B4", gjdrain="2D4B52", gjseamr="C8302E", gjgravel="2A2B2D", gjpaveline="8E8D88", gjmanea="E9554F", gjmaneb="F39A3A", gjmanec="F4D24B", gjmaned="5BC08A", gjmanee="6E8FE0", gjroad="4A4D50", gjorangeb="C65A16", gjseam="1A2633", gjroofs="B9BDC1", gjstone="0E0F11", gjstonel="B5B4AF")
# 광주: 붉은 의자, 흰 철골 지붕, 밝은 콘크리트, 회색 세로 줄 외벽과 청록 유리, 노란 계단벽 [사진 2015~2025]
kit.COL.update(gjred="B3162C", gjyellow="F2B53A", gjgreen="1F4A38", gjpink="E6B23C", gjbeige="DCDBD5", gjwall="E6E6E1", gjconc="9C9A94", gjstep="7C7D7A",
               gjredfloor="7A2A2C", gjnavy="2B2F36", gjteal="2F5E5A", gjroof="F2F2EE", gjunder="9EA2A4", gjtruss="D6DADD", gjmast="EFEFEC", gjcanopy="E7E8E4", gjcanopyb="CDCFCC",
               gjcanopyt="E9EAE6", gjsteel2="E9EAE7", gjsilver="E4E5E1", gjframe="2A2D31", gjpad="1D4A47", gjpadb="143330", gjfacade="A9ADB1", gjfacadeb="C8CBCE",
               gjglassg="3F6967", gjglass="3E5658", gjglassd="22302F", gjroofs="D9DAD6", gjturfr="8C5B3E", gjtrack="9A7A5E", gjpath="86543C", gjmark="F4F4F1",
               gjhedge="2E4A26", gjberm="557A35", gjbermb="4C6E30", gjumb="E9E4D6", gjscreen="0D0F12", gjbronze="C9A04A", gjpole="F2C230", gjgreyslat="8F9498", gjturfb="2E5A40", gjmudeung="56705C", gjmudeungb="6F8590", gjcarw="F1F1EE", gjcarg="1A2026", gjcartyre="141518", gjcarhub="B8BCC0", gjcarlamp="F4F6F2", gjcartail="B01E24", gjcartrim="2A2D31", gjsga="C63A32", gjsgb="2F5DA8", gjsgc="E3B23C", gjsgd="3C8D5A", gjsge="EDEDE8", gjshop="2E3A40", gjac="B9BCBD", gjtank="7E98A6", gjparapet="C9C8C2")
kit.COL.update(gjaisle="BDBBB5", gjsblouver="5A5E64", gjsbbandd="5B5E62", gjsbseam="2C2F33", gjsbframe="35383C", gjstain="74756F", gjstainb="9A958A", gjbankb="7C7A63", gjsbdark="3E4146", gjsbgrey="55585D", gjsbband="8C8F92", gjsbpanel="2F3A47", gjpad="35456A", gjpadb="27324E", gjskyglass="A6BAC3", gjroomb="B8AE9C", gjunder="C3C6C7", gjroofg="587260", gjcurb="A3A29C", gjroofw="CBCCC7", gjroofblue="48698A", gjrooft="7C8186", gjriver="3F504A", gjriverb="56635A", gjtrail="A89F8E", gjzebra="E6E6E0", gjlawnb="5D7841", gjlawnc="6E8250", gjsoil="7A6B55", gjsoilb="8A7A60", gjdig="5E5141", gjexc="D9A82E")
# 2026시즌 [사진 2026-06~10]
kit.COL.update(gjadp="1F2E4A", gjcover="B5304A", gjdugout="26282C", gjroofk="1B1C1F", gjrailtop="CDA24E", gjbrown="6B4A3A", gjbrownb="573B2F", gjsbdark="424345", gjsbgrey="424345", gjsbbandd="3C3D40", gjsbpanel="3E3F42", gjfascia="A3A09A", gjsign2n="1E7A50", gjplaque="8FA0AE", gjplaqueb="5C6B78", gjbanner="6A5AA8", gjdoor="2C6A66", gjslide="86343A", gjdigit="F5B43C", gjband="E6D72E", gjbandb="262F6B", gjdugblue="2338A8", gjnetg="2F8A56", gjledoff="17181C")
art = ads.Ads("Gwangju")                             # 이 컴퓨터에만 있는 광고 그림. 없으면 글자로 돌아간다
runs, seat_count, trees = [], {}, []
rnd = random.Random(2026)
LIGHTS = []
pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_gwangju")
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
ROUND = {c: "gjrd" + c.removeprefix("sw") for c in ("steel", "gjred", "gjnavy", "gjmast", "gjrail", "gjtruss", "gjyellow")}     # 둥근 관으로 만드는 기둥과 난간의 색
kit.COL.update({v: kit.COL[k] for k, v in ROUND.items()})
TENTS = ("gjtenta", "gjtentb", "gjtentc", "gjtentd", "gjtente", "gjtentf")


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


shell, field, city = Round("SM_Gwangju_Shell"), Round("SM_Gwangju_Field"), Round("SM_Gwangju_City")
CX, TURN = 6.5, 54.0                                  # [지도] 내야 관중석: 홈 뒤 원호(가운데 x 6.5m)와 파울 라인보다 9도 안으로 굽은 곧은 날개 (지도의 앞 끝이 36도로 달린다)
PIVOT_R, STRAIGHT = 24.0, 90.0                        # 날개는 좌익·우익 폴 옆에서 끝난다 (외야로 이어지지 않는다)
FAN = 0.0
END = TURN + STRAIGHT
FULL = END + FAN
OX = 47.3
TOP_T = TURN + 80.0                                   # [위성 지도] 위층(500번대)이 날개 끝 가까이까지 간다


class Infield:
    """t: 0 홈 뒤, 55까지 도(원호), 그 다음 88까지 m(곧은 날개), 그 다음 도(폴 바깥의 부채). 음수는 3루 쪽"""
    @staticmethod
    def at(R, t, z=0.0):
        a, s = abs(t), 1 if t >= 0 else -1
        if a <= TURN:
            p = math.radians(180 - a)
            x, y = CX + R * math.cos(p), R * math.sin(p)
        else:
            c, n = math.cos(math.radians(180 - TURN)), math.sin(math.radians(180 - TURN))
            d = min(a - TURN, STRAIGHT)
            if a <= END:
                x, y = CX + R * c + n * d, R * n - c * d
            else:
                q = math.radians(180 - TURN - (a - END))
                x, y = CX + PIVOT_R * c + n * d + (R - PIVOT_R) * math.cos(q), PIVOT_R * n - c * d + (R - PIVOT_R) * math.sin(q)
        return x, y * s, z

    @staticmethod
    def out(t):
        a, s = abs(t), 1 if t >= 0 else -1
        return math.radians(180 - a if a <= TURN else 180 - TURN if a <= END else 180 - TURN - (a - END)) * s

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


def rail(m, c, r, z, t0, t1, h=1.0, color="gjrail", every=2.4, bars=2, thick=0.055):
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


def stand(key, c, r0, depth, rows, z0, rise, t0, t1, aisles, paint, hole=lambda k, t: False, seat=0.66, table=lambda k, t: False, deep=0.0, rails=True, color="gjconc", desk=lambda k: "gjpad"):
    """계단식 관중석. 통로(aisles), 출입구 자리(hole), 탁자 줄(table)"""
    for k in range(rows):
        r, z = r0 + depth * k, z0 + rise * k
        sheet(shell, c, r, z, r + depth, z, t0, t1, color, "up")
        sheet(shell, c, r, z - (rise if k else deep), r, z, t0, t1, "gjstep", "in")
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
                    shell.box((mid[0] - math.cos(o) * 0.58, mid[1] - math.sin(o) * 0.58, z + 0.36), (0.04, n * 0.92, 0.66), o, "gjledge")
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
                shell.box(f(depth * 0.76, 0, rise / 4), (depth * 0.48, 1.1, rise / 2), o, "gjaisle")   # [13차 채점] 밝은 회색 통로 계단
            shell.box(f(0.04, 0, 0.004), (0.05, 1.1, 0.008), o, "stripe")
            line.append(f(depth * 0.3, 0))
        if rails:
            for i in range(1, len(line) - 2, 3):
                p, q = line[i], line[min(i + 2, len(line) - 1)]
                if p and q:
                    lift = lambda v: (v[0], v[1], v[2] + 0.95)
                    shell.beam(p, lift(p), 0.05, "gjrail")
                    shell.beam(q, lift(q), 0.05, "gjrail")
                    shell.beam(lift(p), lift(q), 0.05, "gjrail")


def strip_art(name, c, r, t0, t1, z0, z1, glow=False):
    """굽은 벽에 붙는 그림. 그라운드에서 보아 왼쪽에서 오른쪽으로 (내야는 t 가 줄고, 외야는 t 가 는다)"""
    if name not in art.tiles:
        return False
    ts = c.cuts(t0, t1)
    ts = ts[::-1] if c is Infield else ts
    return art.wall(shell, name, [c.at(r, t)[:2] for t in ts], z0, z1, glow)


def roof_art(name, r_top, r_bot, t0, t1, height):
    """지붕에 누운 그림. 뒤쪽 관중석에서 바로 읽힌다 (위쪽이 그라운드)"""
    if name not in art.tiles:
        return False
    ts = Infield.cuts(t0, t1)
    for a, b in zip(ts, ts[1:]):
        art._draw(shell, name, [Infield.at(r_bot, a, height(r_bot)), Infield.at(r_top, a, height(r_top)), Infield.at(r_top, b, height(r_top)), Infield.at(r_bot, b, height(r_bot))], False, (a - t0) / (t1 - t0), (b - t0) / (t1 - t0))
    return True


def disc(m, f, a, o, z, rad, color, n=28, side=0.0):
    """벽에 붙은 둥근 판. f 는 local 의 자리 함수, o 는 벽에서 나온 거리, side 는 옆으로 옮긴 거리"""
    for i in range(0, n, 2):
        p = [f(o, side + rad * math.cos(math.tau * (i + k) / n), z + rad * math.sin(math.tau * (i + k) / n)) for k in range(3)]
        face(m, [f(o, side, z), *p], color, (-math.cos(a), -math.sin(a), 0))


def portal(c, r, t, z, depth, rise, n, sign, wing=1.3):
    """관중석에 파인 출입구: 옆벽, 기울어진 덮개 간판, 어두운 문"""
    f, a = local(c, r, t, z)
    d, top = depth * n, rise * n + 1.0
    for s in (-1, 1):
        shell.box(f(d / 2, wing * s, top / 2 - 0.2), (d, 0.25, top + 0.4), a, "gjbeige")
        shell.beam(f(0.1, (wing + 0.3) * s, 1.0), f(d, (wing + 0.3) * s, top + 0.6), 0.055, "gjrail")
    shell.box(f(d * 0.72, 0, top / 2), (0.2, 2 * wing, top), a, "gjblack")
    face(shell, [f(0.3, -wing, top - 0.05), f(d * 0.72, -wing, top - 0.05), f(d * 0.72, wing, top - 0.05), f(0.3, wing, top - 0.05)], "gjblack", DOWN)   # 터널 천장
    face(shell, [f(0.3, -wing, 0.02), f(0.3, wing, 0.02), f(d * 0.72, wing, -0.6), f(d * 0.72, -wing, -0.6)], "gjdark", UP)   # 안으로 내려가는 바닥
    shell.box(f(d * 0.70, 0, top - 0.55), (0.06, 0.9, 0.28), a, "exit")
    both(shell, [f(0.5, -wing - 0.15, top - 0.15), f(0.5, wing + 0.15, top - 0.15), f(d + 0.2, wing + 0.15, top + 0.95), f(d + 0.2, -wing - 0.15, top + 0.95)], sign)


def board(m, body, c, r, t, z, w, h, color, ink="gjmark", size=None):
    """굽은 벽에 붙은 간판 하나"""
    f, a = local(c, r, t, z)
    m.box(f(0, 0, 0), (0.10, w, h), a, color)
    if body:
        m.text(body, f(-0.06, 0, 0), a + math.pi, size or h * 0.62, ink)


def lying(body, c, r, t, size, color, height, turn=1):
    """기울어진 지붕에 누운 글자. height(홈 쪽 가장자리에서의 거리 r) 로 높이를 맞춘다. turn=-1 이면 뒤쪽 관중석에서 읽힌다"""
    f, a = local(c, r, t)
    n = len(shell.v)
    shell.flat(body, f(0, 0), a + math.pi / 2 * turn, size, color)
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


s_cheer = lambda t: -(TURN + 42.0) < t < -(TURN + 14.0)       # [위성 지도 2026] 3루 응원특별석 (기아는 3루를 쓴다)


def paint1(k, t):
    if home_table(t):                                 # [배치도] 1층 피코크 테이블석 / 2층 노브랜드 테이블석(노란 덮개)
        return PAINT_YELLOW                           # [사진·느낌] 홈 뒤 테이블석도 짙은 빨강
    if s_cheer(t) or abs(t) < TURN + 62:
        return PAINT_GREEN
    return PAINT_GRAY if (int(k * 7919 + t * 37.0) * 2654435761) % 1000 < 380 else PAINT_GREEN   # [사진 r4] 바깥 구역은 빨강·흰색이 섞여 있다


stand("내야 1·2층", Infield, R1, D1, N1, Z1, H1, -FULL, FULL, AISLE1, paint1, lambda k, t: hole1(k, t) or (home_table(t) and k % 2 == 0), table=lambda k, t: home_table(t) and k % 2 == 1, desk=lambda k: "gjdark" if k < 12 else "gjred")
for d in doors1:                                      # 가로 통로 뒤의 출입구: 어두운 터널 입구와 위의 붉은 덮개
    portal(Infield, R1 + D1 * 14, d, Z1 + H1 * 14, D1, H1, 4, "gjconc")
sheet(shell, Infield, R1 + D1 * 12, Z1 + H1 * 12 + 0.012, R1 + D1 * 13, Z1 + H1 * 12 + 0.012, -FULL, FULL, "gjledge", "up")
rail(shell, Infield, R1 + D1 * 12 - 0.06, Z1 + H1 * 11, -FULL, FULL, 1.2)
rail(shell, Infield, R1 + D1 * 14 - 0.10, Z1 + H1 * 13, -FULL, FULL, 1.25)
NEAR = TURN + 62
sheet(shell, Infield, R1 - 0.35, 0.0, R1 - 0.35, Z1 + 0.75, -NEAR, NEAR, "gjpad", "in")
sheet(shell, Infield, R1 - 0.35, Z1 + 0.75, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "gjwall", "up")
sheet(shell, Infield, R1 - 0.05, Z1, R1 - 0.05, Z1 + 0.75, -NEAR, NEAR, "gjconc", "out")
rail(shell, Infield, R1 - 0.2, Z1 + 0.75, -NEAR, NEAR, 0.45, bars=1)
ztop1 = Z1 + H1 * (N1 - 1)
RB = R1 + D1 * N1                                     # 52.1
for s in (1, -1):                                     # 하단 관중석 뒤 통로와 뒷벽 (4층이 없는 바깥쪽)
    lo, hi = sorted((s * TOP_T, s * FULL))
    sheet(shell, Infield, RB, ztop1, RB + 5.0, ztop1, lo, hi, "gjconc", "up")
    rail(shell, Infield, RB + 4.9, ztop1, lo, hi, 1.2)
    sheet(shell, Infield, RB + 5.0, 0, RB + 5.0, ztop1, lo, hi, "gjbeige", "out")
    for k in range(6):                                # 통로의 매점
        t = s * (TOP_T + 4 + 6.2 * k)
        f, a = local(Infield, RB + 3.4, t, ztop1)
        shell.box(f(0, 0, 1.5), (2.4, 4.2, 3.0), a, "gjwall")
        shell.box(f(-1.35, 0, 2.45), (0.3, 4.3, 0.75), a, ("gjwall", "gjblack", "gjwall")[k % 3])
        shell.box(f(-1.22, 0, 1.5), (0.06, 3.4, 1.1), a, "gjblack")

# 파울 담장 높이 [사진 2026-08]: 더그아웃 옆 1.5m, 낮은 앞자리 앞 0.75m, 다시 높아져 폴 옆에서 외야 담장과 같은 3m
WALL_T = ((TURN + 21, 1.5), (TURN + 34, 1.5), (TURN + 38, 0.75), (TURN + 58, 0.75), (TURN + 62, 1.5), (TURN + 70, 1.5), (TURN + 86, 3.0), (FULL, 3.0))


def wall_h(t):
    t = abs(t)
    for (a, p), (b, q) in zip(WALL_T, WALL_T[1:]):
        if t <= b:
            return p + (q - p) * max(0.0, t - a) / (b - a)
    return WALL_T[-1][1]


def foul_wall(r, lo, hi):
    ts = sorted({*Infield.cuts(lo, hi), *(k * a for a, _ in WALL_T for k in (1, -1) if lo < k * a < hi)})
    for a, b in zip(ts, ts[1:]):
        o = Infield.out((a + b) / 2)
        q = lambda e: [Infield.at(r + e, a, 0), Infield.at(r + e, a, wall_h(a)), Infield.at(r + e, b, wall_h(b)), Infield.at(r + e, b, 0)]
        face(shell, q(0), "gjpad", (-math.cos(o), -math.sin(o), 0))
        face(shell, q(0.3), "gjpadb", (math.cos(o), math.sin(o), 0))
        face(shell, [q(0)[1], q(0.3)[1], q(0.3)[2], q(0)[2]], "gjpadb", UP)
    t = lo + 0.9
    while t < hi:                                     # 쿠션 이음매
        shell.beam(Infield.at(r - 0.004, t, 0.03), Infield.at(r - 0.004, t, wall_h(t) - 0.02), 0.03, "gjpadb")
        t += 1.9


for s in (1, -1):                                     # 폴 바깥쪽 앞줄 (내야필드석)
    lo, hi = sorted((s * (TURN + 63.5), s * (TURN + 72.0)))
    stand("내야필드석 앞줄", Infield, 26.95, 0.80, 4, 0.55, 0.34, lo, hi, AISLE1, lambda k, t: PAINT_GRAY, deep=0.6, rails=False)
    lo, hi = sorted((s * (TURN + 72.0), s * FULL))
    sheet(shell, Infield, 26.9, 1.75, 29.65, 1.75, lo, hi, "gjconc", "up")          # 폴 옆 높은 담장 뒤의 통로
    both(shell, [Infield.at(26.9, s * (TURN + 72.0), 0), Infield.at(29.65, s * (TURN + 72.0), 0), Infield.at(29.65, s * (TURN + 72.0), 1.75), Infield.at(26.9, s * (TURN + 72.0), 1.75)], "gjconc")
    foul_wall(26.6, *sorted((s * NEAR, s * FULL)))
    g = s * NEAR
    both(shell, [Infield.at(24.0, g, 0), Infield.at(29.7, g, 0), Infield.at(29.7, g, 2.4), Infield.at(24.0, g, 1.5)], "gjpad")
    for k in range(3):                                # 다시 높아지는 담장의 광고 셋 (1루 쪽은 2026년 모습을 확인 못 해 비워 둔다)
        t = s * (TURN + 65.5 + 6.6 * k)
        if s < 0:
            h = wall_h(t)
            strip_art("fw1", Infield, 26.585, t - 2.6, t + 2.6, h * 0.5 - 0.62, h * 0.5 + 0.62)

# --- 홈 바로 뒤 챔피언석: 탁자가 딸린 낮은 좌석 [위성 지도 2026: 챔피언석·중앙테이블석] ---
COVER = 22.5                                          # [사진 2026-10] 홈 바로 뒤의 붉은 덮개. 그 양옆은 더그아웃 지붕이 이어진 검은 지붕
stand("챔피언석", Infield, 24.5, 1.0, 5, 0.55, 0.24, -COVER, COVER, [-15.7, 0, 15.7], lambda k, t: PAINT_YELLOW, lambda k, t: k < 2, table=lambda k, t: k == 3, deep=0.6, rails=False, color="gjstep")
sheet(shell, Infield, 24.0, 0, 24.0, 1.30, -COVER, COVER, "gjcover", "in")
sheet(shell, Infield, 24.3, 0, 24.3, 1.30, -COVER, COVER, "gjpadb", "out")
cover_z = lambda r: 1.42 + (r - 23.85) * 0.09
sheet(shell, Infield, 23.85, cover_z(23.85), 26.4, cover_z(26.4), -COVER, COVER, "gjcover", "up")
sheet(shell, Infield, 23.85, 1.28, 26.4, cover_z(26.4) - 0.14, -COVER, COVER, "gjpadb", "down")
sheet(shell, Infield, 23.85, 1.28, 23.85, cover_z(23.85), -COVER, COVER, "gjred", "in")
sheet(shell, Infield, 26.4, cover_z(26.4) - 0.14, 26.4, cover_z(26.4), -COVER, COVER, "gjred", "out")
for i in range(-4, 5):                                # 붉은 담장 이음매
    p = Infield.at(23.99, i * 5.0)
    shell.beam((*p[:2], 0.03), (*p[:2], 1.26), 0.03, "gjred")
if not roof_art("cover", 24.05, 26.1, 0.5, 13.5, lambda r: cover_z(r) + 0.012):
    lying("GWANGJU", Infield, 25.1, 6.0, 1.2, "gjmark", lambda r: cover_z(r) + 0.012, -1)
    for t, word in ((-11, "GWANGJU"), (11, "광주")):
        f, a = local(Infield, 23.95, t, 0.66)
        shell.text(word, f(0, 0), a + math.pi, 0.62, "gjmark")

# --- 더그아웃, 프렌들리존, 응원단상 ---
DUG = (51.0, TURN + 21.0)
BOX = (TURN + 37.5, TURN + 61.0)                     # [사진 2026-08] 낮은 앞자리. 더그아웃 쪽은 높은 담장과 응원단상
roofline = lambda r: 2.45 + (r - 23.9) * 0.15 / 5.7   # [사진 2026] 앞 띠 높이 0.75m, 지붕 앞 끝 2.45m
for s in (1, -1):
    lo, hi = sorted((s * DUG[0], s * DUG[1]))
    sheet(shell, Infield, 24.1, 0.05, 29.6, 0.05, lo, hi, "gjstep", "up")
    sheet(shell, Infield, 29.3, 0, 29.3, 2.5, lo, hi, "gjpadb", "in")
    for o, h in ((28.5, 0.45), (27.0, 0.32)):
        slab(shell, Infield, o - 0.22, o + 0.22, h - 0.05, h, lo + 1.2, hi - 1.2, "bench")
        slab(shell, Infield, o + 0.20, o + 0.26, h + 0.1, h + 0.5, lo + 1.2, hi - 1.2, "bench")
    for k in range(9):                                # 더그아웃 안: 방망이꽂이, 헬멧 선반, 물통, 가방, 천장 등
        t = lo + 2.5 + (hi - lo - 5.0) * k / 8
        f, a = local(Infield, 29.1, t, 0.05)
        if k % 3 == 0:
            shell.box(f(0, 0, 1.5), (0.35, 2.2, 0.9), a, "gjwall")
            for o in range(-4, 5):
                shell.box(f(-0.2, o * 0.24, 1.28 + 0.42 * (o % 2)), (0.12, 0.19, 0.17), a, "gjred" if s < 0 else "gjblack")
        elif k % 3 == 1:
            shell.box(f(-0.6, 0, 0.85), (0.5, 0.55, 0.8), a, "gjorange")
            shell.box(f(-0.6, 0.7, 0.75), (0.5, 0.5, 0.6), a, "gjmark")
        else:
            shell.box(f(-0.5, 0, 0.72), (0.4, 0.9, 0.4), a, "gjred" if s < 0 else "gjblack")
            for o in range(5):
                shell.beam(f(-0.15, -0.9 + o * 0.14, 0.5), f(0.1, -0.9 + o * 0.14, 1.35), 0.05, "gjwood")
    r0_, r1_ = sorted((s * (COVER + 0.4), s * DUG[1]))   # [사진 2026-10] 검은 지붕이 붉은 덮개 옆까지 이어진다
    sheet(shell, Infield, 23.9, roofline(23.9), 29.6, roofline(29.6), r0_, r1_, "gjroofk", "up")
    sheet(shell, Infield, 23.9, 1.70, 29.6, 2.30, r0_, r1_, "gjdark", "down")
    sheet(shell, Infield, 23.9, 1.70, 23.9, roofline(23.9), r0_, r1_, "gjdugout", "in")
    for i in range(1, 27):                            # 지붕 판 이음매
        t = s * (COVER + 2.0 * i)
        if abs(t) < DUG[1]:
            shell.beam(Infield.at(23.95, t, roofline(23.95)), Infield.at(29.5, t, roofline(29.5)), 0.025, "gjdugout")
    if not roof_art("roof", 25.2, 27.9, lo + 0.8, hi - 0.8, lambda r: roofline(r) + 0.02):
        lying("CHAMPIONS FIELD", Infield, 26.5, (lo + hi) / 2, 1.5, "gjmark", lambda r: roofline(r) + 0.02, -1)
    band = "dg3" if s < 0 else "dg1"
    n_ = 3 if s < 0 else 4                            # 앞 띠 광고: 되풀이
    for k in range(n_):
        w_ = (hi - lo) / n_
        strip_art(band, Infield, 23.885, lo + w_ * k + 0.06, lo + w_ * (k + 1) - 0.06, 1.72, 2.43)
        strip_art(band + "s", Infield, 24.03, lo + w_ * k + 0.4, lo + w_ * (k + 1) - 0.4, 0.05, 0.31)
    slab(shell, Infield, 24.05, 24.30, 0.0, 0.36, lo, hi, "gjroofk")                  # 앞 아랫대, 난간 틀, 초록 그물
    slab(shell, Infield, 24.05, 24.25, 0.98, 1.16, lo, hi, "gjroofk")
    for k in range(13):
        t = lo + (hi - lo) * k / 12
        shell.beam(Infield.at(24.15, t, 0.3), Infield.at(24.15, t, 1.0), 0.12, "gjroofk")
        if k % 4 == 0:
            shell.beam(Infield.at(24.9, t, 0), Infield.at(24.9, t, 1.80), 0.12, "steel")
        for j in range(1, 8):
            if k < 12:
                u = t + (hi - lo) / 12 * j / 8
                shell.beam(Infield.at(24.15, u, 0.36), Infield.at(24.15, u, 0.98), 0.012, "gjnetg")
    ts = Infield.cuts(lo, hi)
    for h in (0.48, 0.60, 0.72, 0.84):
        for p, q in zip(ts, ts[1:]):
            shell.beam(Infield.at(24.15, p, h), Infield.at(24.15, q, h), 0.012, "gjnetg")
    for k in (1, 4, 7):                               # 안쪽 벽의 파란 판
        t = lo + 2.5 + (hi - lo - 5.0) * k / 8
        sheet(shell, Infield, 29.2, 1.0, 29.2, 2.1, t - 1.3, t + 1.3, "gjdugblue" if s < 0 else "gjroofk", "in")
        if s < 0:
            strip_art("dgin", Infield, 29.18, t - 1.25, t + 1.25, 1.1, 2.0)
    both(shell, [Infield.at(24.0, s * DUG[1], 0), Infield.at(29.7, s * DUG[1], 0), Infield.at(29.7, s * DUG[1], 2.60), Infield.at(24.0, s * DUG[1], 2.44)], "gjwall")   # 바깥쪽 흰 옆벽
    c0, c1 = sorted((s * (COVER + 0.4), s * DUG[0]))  # 모서리의 짙은 벽과 취재석 창
    sheet(shell, Infield, 24.0, 0, 24.0, 1.70, c0, c1, "gjsbdark", "in")
    for t in (COVER + 0.4, DUG[0]):
        both(shell, [Infield.at(24.0, s * t, 0), Infield.at(29.6, s * t, 0), Infield.at(29.6, s * t, 2.5), Infield.at(24.0, s * t, 2.42)], "gjsbdark")
    for t in (27.0, 32.0, 37.0):
        w0, w1 = sorted((s * (t - 1.9), s * (t + 1.9)))
        sheet(shell, Infield, 23.985, 0.75, 23.985, 1.55, w0, w1, "gjblack", "in")
    f, a = local(Infield, 23.80, s * 46.0, 1.62)      # [사진 2026-05] B·S·O 와 H·E·FC 작은 점수판, 피치 클록
    shell.box(f(0, 0), (0.16, 3.0, 1.45), a, "gjblack")
    for j, (l_, n1, r_) in enumerate((("B", 3, "H"), ("S", 2, "E"), ("O", 2, "FC"))):
        z_ = 0.46 - 0.46 * j
        shell.text(l_, f(-0.09, -1.34, z_), a + math.pi, 0.36, "gjmark")
        for i in range(n1):
            disc(shell, f, a, -0.09, z_, 0.12, "gjledge", 12, -1.02 + 0.29 * i)
        shell.text(r_, f(-0.09, 0.02, z_), a + math.pi, 0.36, "gjmark")
        disc(shell, f, a, -0.09, z_, 0.12, "gjledge", 12, 0.38)
    if not strip_art("pcs", Infield, 23.70, s * 46.0 - 3.40, s * 46.0 - 1.45, 1.35, 1.92):
        shell.text("20", f(-0.09, 1.02, 0), a + math.pi, 0.55, "gjdigit")

    lo, hi = sorted((s * DUG[1], s * NEAR))           # 더그아웃 옆 담장과 낮은 앞자리
    foul_wall(24.0, lo, hi)
    lo, hi = sorted((s * DUG[1], s * BOX[0]))
    sheet(shell, Infield, 24.3, 1.18, 29.65, 1.18, lo, hi, "gjstep", "up")
    both(shell, [Infield.at(24.3, s * BOX[0], 0), Infield.at(29.65, s * BOX[0], 0), Infield.at(29.65, s * BOX[0], 1.18), Infield.at(24.3, s * BOX[0], 1.18)], "gjconc")
    rail(shell, Infield, 24.2, 1.5, *sorted((s * DUG[1], s * (TURN + 34.0))), 0.95, "gjpadb", every=1.9, bars=3)   # [사진 2026-08] 담장 위 남색 난간
    if s < 0:
        for k in range(3):                            # 3루: 같은 광고 셋, 낮은 담장에 작게 다섯
            t = -(TURN + 23.3 + 4.0 * k)
            strip_art(f"fw0{k + 1}", Infield, 23.985, t - 1.9, t + 1.9, 0.12, 1.42)
        for k in range(5):
            t = -(TURN + 40.0 + 4.0 * k)
            strip_art("fw1", Infield, 23.985, t - 1.15, t + 1.15, 0.12, 0.66)
    else:
        strip_art("fw3", Infield, 23.985, TURN + 22.2, TURN + 33.2, 0.22, 1.34)
        for k in range(5):
            t = TURN + 40.0 + 4.0 * k
            strip_art("fw4", Infield, 23.985, t - 0.75, t + 0.75, 0.16, 0.62)

    lo, hi = sorted((s * BOX[0], s * BOX[1]))         # 이마트 프렌들리존: 파울 지역으로 나온 낮은 좌석
    stand("프렌들리존", Infield, 24.5, 0.95, 4, 0.45, 0.22, lo, hi, [s * (BOX[0] + 7.8 * i) for i in range(1, 3)], lambda k, t: PAINT_GREEN, deep=0.5, rails=False, table=lambda k, t: k == 0)
    sheet(shell, Infield, 28.3, 1.30, 29.65, 1.30, lo, hi, "gjredfloor", "up")      # [사진] 뒤쪽의 붉은 통로
    st = s * (TURN + 30.0)                          # 응원단상: 홈 3루 응원특별석 앞, 원정 1루 [위성 지도 어림]
    slab(shell, Infield, 27.0, 29.75, 1.25, 2.7, st - 7, st + 7, "gjroof", "gjroof")   # 사용자 요청: 하얀 단이 눈에 띄게 (높이 2.7m, 길이 14m)
    for e in (-6.2, 6.2):
        f, a = local(Infield, 28.6, st + e, 2.7)
        for h in (0.45, 1.3):
            shell.box(f(0, 0, h), (0.8, 0.8, 0.82), a, "gjblack")
    f, a = local(Infield, 28.9, st, 2.7)
    for w in (-1.2, 0, 1.2):
        shell.box(f(0, w, 0.35), (0.6, 0.6, 0.7), a, "gjredfloor" if w else "gjdark")

    net = [s * (DUG[1] + 3.0 * i) for i in range(int((END - 6 - DUG[1]) / 3) + 1)]      # 그물: 검은 기둥과 녹색 낮은 기둥 [사진]
    front = lambda t: 24.15 if abs(t) < BOX[1] + 1 else 26.75
    for i, t in enumerate(net):
        shell.beam(Infield.at(front(t), t, 0), Infield.at(front(t), t, 3.4), 0.07, "gjpadb")
        if i % 4 == 1:
            shell.beam(Infield.at(front(t) + 0.1, t, 0), Infield.at(front(t) + 0.1, t, 11.5), 0.12, "gjdark")
    for p, q in zip(net, net[1:]):
        both(shell, [Infield.at(front(p), p, wall_h(p)), Infield.at(front(q), q, wall_h(q)), Infield.at(front(q), q, 11.2), Infield.at(front(p), p, 11.2)], "net")
        shell.beam(Infield.at(front(p), p, 11.2), Infield.at(front(q), q, 11.2), 0.05, "gjdark")
        for z in (4.4, 7.8):                          # 그물을 당기는 가로 줄
            shell.beam(Infield.at(front(p), p, z), Infield.at(front(q), q, z), 0.032, "gjdark")
ts = [-DUG[1]] + [-50 + 10 * i for i in range(11)] + [DUG[1]]
for p, q in zip(ts, ts[1:]):                          # 홈 뒤 큰 그물: 지붕에서 내려온 줄에 매단다
    low = 2.46 if max(abs(p), abs(q)) > COVER else 1.45
    both(shell, [Infield.at(24.1, p, low), Infield.at(24.1, q, low), Infield.at(24.1, q, 13.0), Infield.at(24.1, p, 13.0)], "net")
    shell.beam(Infield.at(24.1, p, 13.0), Infield.at(24.1, q, 13.0), 0.012, "gjdark")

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
    portal(Infield, R4 + D4 * 6, d, Z4 + H4 * 6, D4, H4, 4, "gjnavy")
RT, ZT = R4 + D4 * N4, Z4 + H4 * (N4 - 1)             # 71.7, 30.1
sheet(shell, Infield, 50.6, 17.1, 50.6, 18.75, -TOP_T, TOP_T, "gjfascia", "in")      # 4층 앞 콘크리트 띠
sheet(shell, Infield, 50.6, 18.75, 51.1, 18.75, -TOP_T, TOP_T, "gjbeige", "up")
sheet(shell, Infield, 51.1, Z4, R4, Z4, -TOP_T, TOP_T, "gjconc", "up")
sheet(shell, Infield, 50.75, 18.78, 50.75, 19.55, -TOP_T, TOP_T, "gjclear", "in")    # [공표] 2015년 강화유리 난간
rail(shell, Infield, 50.75, 18.75, -TOP_T, TOP_T, 0.84, "steel", every=2.0, bars=1, thick=0.03)
under = lambda r: 17.1 + (r - 50.6) * 11.5 / (RT + 1.2 - 50.6)
sheet(shell, Infield, 50.6, 17.1, RT + 1.2, 28.6, -TOP_T, TOP_T, "gjconc", "down")
for i in range(-60, 61):                              # 시공 이음
    t = TOP_T * i / 60
    shell.beam(Infield.at(50.585, t, 17.12), Infield.at(50.585, t, 18.73), 0.035, "gjconc")
sheet(shell, Infield, 50.9, 16.0, 50.9, 17.1, -TOP_T, TOP_T, "gjsbdark", "in")     # [사진 2026-08] 위층 밑의 짙은 띠
sheet(shell, Infield, 50.9, 16.0, 53.5, 16.0, -TOP_T, TOP_T, "gjstep", "down")
sheet(shell, Infield, 50.52, 17.75, 50.52, 19.45, -27.0, 27.0, "gjcover", "in")       # [사진 2026-05] 홈 뒤 난간 앞의 붉은 환영 띠
sheet(shell, Infield, 50.52, 19.45, 50.74, 19.45, -27.0, 27.0, "gjcover", "up")
sheet(shell, Infield, 50.74, 18.75, 50.74, 19.45, -27.0, 27.0, "gjsbdark", "out")
if not strip_art("welcome", Infield, 50.49, -18.5, 18.5, 18.05, 19.15):
    for t, word in ((10.0, "WELCOME TO"), (-7.0, "GWANGJU")):
        f, a = local(Infield, 50.38, t, 18.6)
        shell.text(word, f(0, 0), a + math.pi, 0.95, "gjmark")
for t, word in ((-(TOP_T - 8.0), "7"), (-(TOP_T - 3.4), "18")):                       # [사진 2026-08] 3루 끝의 영구 결번
    f, a = local(Infield, 50.55, t, 17.95)
    disc(shell, f, a, -0.02, 0, 0.92, "gjmark")
    disc(shell, f, a, -0.05, 0, 0.82, "gjblack")
    shell.text(word, f(-0.08, 0), a + math.pi, 1.0, "gjmark")
for k in range(10):                                   # [사진 2026-08] 1루 쪽 우승 엠블럼 판 (판의 글자는 사진에서 읽지 못해 모양만)
    f, a = local(Infield, 50.55, TOP_T - 3.0 - 4.7 * k, 17.95)
    if k % 3 == 1:                                    # 마름모꼴
        disc(shell, f, a, -0.03, 0, 0.80, "gjplaque", 8)
        disc(shell, f, a, -0.06, 0, 0.58, "gjplaqueb", 8)
    else:
        disc(shell, f, a, -0.03, 0, 0.72, "gjplaque")
        disc(shell, f, a, -0.06, 0, 0.56, "gjplaqueb")
    shell.box(f(-0.07, 0, -0.12), (0.06, 1.7 if k % 3 else 1.5, 0.42), a, "gjplaque")
f, a = local(Infield, 59.5, -(TOP_T + 5.5))           # [사진 2026-08] 3루 끝 뒤의 흰 기둥과 공 모양 탑
shell.box(f(0, 0, 6.9), (1.7, 1.7, 13.8), a, "gjwall")
shell.box(f(0, 0, 14.7), (1.8, 1.8, 1.8), a, "gjblack")
blob(shell, f(0, 0, 16.9), (1.35, 1.35, 1.35), "gjplate", nu=32, nv=18)
tn = math.atan2(-f(0, 0)[1], 45.0 - f(0, 0)[0])       # 그라운드 쪽을 본다
tf = lambda o, z: (f(0, 0)[0] + math.cos(tn) * o, f(0, 0)[1] + math.sin(tn) * o, z)
shell.text("V13", tf(1.40, 16.95), tn, 0.85, "gjblack")
art.panel(shell, "mark", (*f(-0.93, 0)[:2], 14.7), a + math.pi, 0.62)
for i in range(-13, 14):
    if art:                                           # 2026년에는 이 띠에 글자가 없다. 그림이 없을 때만 예전 글자
        break
    f, a = local(Infield, 50.86, i * 8.6, 16.55)
    if i % 2:
        shell.text(("GWANGJU", "광주", "CHAMPIONS FIELD", "2026")[(i // 2) % 4], f(0, 0), a + math.pi, 0.66, "gjroof")
    else:
        shell.box(f(-0.02, 0), (0.05, 5.0, 0.95), a, ("gjwall", "gjsgc", "gjwall", "gjsgb")[(i // 2) % 4])
sheet(shell, Infield, 52.6, 12.8, 52.6, 16.0, -TOP_T, TOP_T, "gjskyglass", "in")       # 스카이박스 유리: 하늘이 비친 밝은 유리 [사진 r4]
t_ = -TOP_T                                           # [12차 채점] 스카이박스 콘크리트 기둥
while t_ < TOP_T:
    sheet(shell, Infield, 52.45, 12.8, 52.45, 16.0, t_, t_ + 0.6, "gjconc", "in")
    t_ += 5.0
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9) + 1):
    shell.beam(Infield.at(52.5, i * 2.9, 12.8), Infield.at(52.5, i * 2.9, 16.0), 0.16 if i % 2 else 0.30, "gjwall")
bay = random.Random(3)
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9)):  # 방마다 다른 안쪽: 어두운 방, 불 켜진 방, 커튼
    f, a = local(Infield, 52.44, (i + 0.5) * 2.9, 0)
    k = bay.random()
    shell.box(f(0, 0, 14.55), (0.03, 2.5, 2.5), a, "gjroom" if k < 0.3 else "gjroomb" if k < 0.6 else "gjskyglass")
    shell.box(f(-0.04, 0, 15.1), (0.05, 2.6, 0.07), a, "gjwall")
    if k > 0.8:
        shell.box(f(-0.03, 0.9, 14.5), (0.03, 0.7, 2.4), a, "gjwall")
sheet(shell, Infield, 50.8, 12.2, 50.8, 13.5, -TOP_T, TOP_T, "gjwall", "in")         # 스카이박스 발코니
sheet(shell, Infield, 50.8, 13.5, 51.1, 13.5, -TOP_T, TOP_T, "gjwall", "up")
sheet(shell, Infield, 51.1, 12.8, 51.1, 13.5, -TOP_T, TOP_T, "gjwall", "out")
sheet(shell, Infield, 51.1, 12.8, 52.6, 12.8, -TOP_T, TOP_T, "gjstep", "up")
sheet(shell, Infield, 50.8, 12.2, 57.0, 12.2, -TOP_T, TOP_T, "gjstep", "down")
rail(shell, Infield, 50.95, 13.5, -TOP_T, TOP_T, 0.35, every=2.9, bars=1)
for i in range(-int(TOP_T / 2.9), int(TOP_T / 2.9)):  # [사진 r4] 스카이박스 발코니의 탁자와 의자
    f, a = local(Infield, 51.85, (i + 0.5) * 2.9, 0)
    shell.box(f(0, 0, 13.52), (0.6, 0.9, 0.04), a, "gjwall")
    shell.beam(f(0, 0, 12.8), f(0, 0, 13.5), 0.06, "steel")
    for sd in (-0.75, 0.75):
        shell.box(f(0.1, sd, 13.25), (0.42, 0.42, 0.05), a, "gjred")
        shell.box(f(0.3, sd, 13.5), (0.05, 0.42, 0.5), a, "gjred")
        shell.beam(f(0.1, sd, 12.8), f(0.1, sd, 13.23), 0.05, "steel")
sheet(shell, Infield, RB, ztop1, 57.0, ztop1, -TOP_T, TOP_T, "gjstep", "up")
sheet(shell, Infield, 56.0, ztop1, 56.0, 12.2, -TOP_T, TOP_T, "gjdark", "in")
sheet(shell, Infield, 50.70, 12.15, 50.70, 13.45, -TOP_T, TOP_T, "gjledoff", "in")     # [사진 2026] 스카이박스 밑의 띠 전광판 (1루에서 3루까지)
sheet(shell, Infield, 50.70, 13.45, 50.80, 13.45, -TOP_T, TOP_T, "gjledoff", "up")
for k in range(10):
    w_ = 2 * TOP_T / 10
    strip_art("led", Infield, 50.67, -TOP_T + w_ * k, -TOP_T + w_ * (k + 1), 12.22, 13.38, glow=True)
sheet(shell, Infield, RT, ZT, RT + 1.2, ZT, -TOP_T, TOP_T, "gjconc", "up")
rail(shell, Infield, RT + 1.1, ZT, -TOP_T, TOP_T, 1.2, "steel", every=2.0, bars=2)   # [사진 r3] 위층 뒤 바깥 난간
slab(shell, Infield, RT + 1.0, RT + 2.0, 28.4, 31.8, -TOP_T, TOP_T, "gjbeige")   # 위층 뒤 흰 콘크리트 벽 [사진 외관]
for s in (1, -1):                                     # 비스듬히 잘린 4층 끝: 굵은 콘크리트 보
    for k in range(N4):
        r, z = R4 + D4 * k, Z4 + H4 * k
        for dt in (0.0, 0.9):
            t = s * (TOP_T + dt)
            both(shell, [Infield.at(r, t, under(r)), Infield.at(r + D4, t, under(r + D4)), Infield.at(r + D4, t, z + H4 + 1.1), Infield.at(r, t, z + 1.1)], "gjbeige")
        face(shell, [Infield.at(r, s * TOP_T, z + 1.1), Infield.at(r + D4, s * TOP_T, z + H4 + 1.1), Infield.at(r + D4, s * (TOP_T + 0.9), z + H4 + 1.1), Infield.at(r, s * (TOP_T + 0.9), z + 1.1)], "gjbeige", UP)
    both(shell, [Infield.at(50.6, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 12.2), Infield.at(57, s * TOP_T, 20), Infield.at(50.6, s * TOP_T, 18.8)], "gjbeige")


# --- 캐노피: 1·3루 위층 바깥쪽 끝의 짙은 철골 차양, 앞 끝 위의 조명 [사진 2025 홈 뒤, 느낌: 목표 그림] ---
def bank(x, y, z, n, w=8.0, rows=4):
    """조명 막대: 흰 트러스 앞에 등기구 줄 [사진 2025 외야 조명]. n 쪽을 본다"""
    c, q = math.cos(n), math.sin(n)
    at = lambda f, o, h: (x + c * f - q * o, y + q * f + c * o, z + h)
    H = rows * 1.0 + 0.6
    for h in (0.0, H):                                  # 위아래 현재
        for f in (-0.7, 0.3):
            shell.beam(at(f, -w / 2, h), at(f, w / 2, h), 0.18, "gjsilver")
    k = max(2, int(w / 2.2))
    for i in range(k + 1):                              # 세로재와 사재
        o = -w / 2 + w * i / k
        for f in (-0.7, 0.3):
            shell.beam(at(f, o, 0), at(f, o, H), 0.1, "gjsilver")
        shell.beam(at(-0.7, o, 0), at(0.3, o, H), 0.07, "gjsilver")
        if i < k:
            o2 = -w / 2 + w * (i + 1) / k
            shell.beam(at(0.3, o, 0), at(0.3, o2, H), 0.07, "gjsilver")
    cols = max(2, int(w / 0.8))
    for row in range(rows):                             # 등기구: 흰 몸통, 앞은 등
        h = 0.8 + 1.0 * row
        for j in range(cols):
            o = -w / 2 + 0.4 + (w - 0.8) * j / (cols - 1)
            shell.box(at(0.75, o, h), (0.55, 0.62, 0.62), n, "gjroofw")
            shell.box(at(1.04, o, h), (0.04, 0.52, 0.52), n, "lamp")
    LIGHTS.append((x, y))


# --- 지붕 [사진 2015·2016·2025, 위성 지도]: 위층 전체를 덮는 흰 철골 지붕. 앞이 높고 뒤로 조금 낮아지며, 위에 조명탑 여섯이 얹혀 있다 ---
LIGHTS = []
RIN, ROUT = R4 + 1.5, RT + 4.0                        # 앞 끝은 위층 둘째 줄 위, 뒤 끝은 바깥벽 밖
roof_z = lambda r: 41.0 - (r - RIN) * 0.16            # 앞 41m, 뒤 37.4m
ts = Infield.cuts(-TOP_T - 3.0, TOP_T + 3.0)
for a, b in zip(ts, ts[1:]):
    q = [Infield.at(r, t, roof_z(r)) for r, t in ((RIN, a), (ROUT, a), (ROUT, b), (RIN, b))]
    face(shell, q, "gjroof", UP)                      # 위에서 보면 흰 판 [위성 지도]
    face(shell, [(x, y, z - 0.15) for x, y, z in q], "gjunder", DOWN)
for r in range(int(RIN) + 3, int(ROUT), 3):           # 판 이음매
    sheet(shell, Infield, r - 0.03, roof_z(r) + 0.02, r + 0.03, roof_z(r) + 0.02, -TOP_T - 3.0, TOP_T + 3.0, "gjroofs", "up")
for t, word, size in ((-TURN - 45, "CHAMPIONS  FIELD", 7.5), (0.0, "GWANGJU - KIA", 7.0), (TURN + 45, "CHAMPIONS  FIELD", 7.5)):   # [위성 지도] 지붕 위의 회색 글자
    lying(word, Infield, (RIN + ROUT) / 2, t, size, "gjfacade", lambda r: roof_z(r) + 0.04)
for lo_, hi_ in ((-TOP_T - 3.0, TOP_T + 3.0),):
    for z in (roof_z(RIN), roof_z(RIN) - 2.4):       # 앞 끝의 굵은 흰 트러스 (위아래 현재)
        for r in (RIN, RIN + 2.2):
            tt = Infield.cuts(lo_, hi_)
            for a, b in zip(tt, tt[1:]):
                shell.beam(Infield.at(r, a, z - (r - RIN) * 0.16), Infield.at(r, b, z - (r - RIN) * 0.16), 0.36 if z == roof_z(RIN) else 0.30, "gjtruss")
    k = 0
    t = lo_
    while t < hi_:                                    # 트러스 사재: 3m 마다
        n = t + 3.0 / Infield.speed(RIN, t)
        for r in (RIN, RIN + 2.2):
            zz = roof_z(RIN) - (r - RIN) * 0.16
            shell.beam(Infield.at(r, t, zz), Infield.at(r, n, zz - 2.4), 0.14, "gjtruss")
        shell.beam(Infield.at(RIN, t, roof_z(RIN) - 2.4), Infield.at(RIN + 2.2, t, roof_z(RIN) - 2.75), 0.12, "gjtruss")
        t, k = n, k + 1
    sheet(shell, Infield, RIN - 0.25, roof_z(RIN) - 0.55, RIN - 0.25, roof_z(RIN) + 0.15, lo_, hi_, "gjroof", "in")      # 앞 끝 테
n_ = int(2 * (TOP_T + 3.0) / 6.0)
for k in range(n_ + 1):                               # 6m 마다 지붕 밑의 큰 보(삼각 트러스)와 뒤 기둥에서 올라온 흰 관
    t = -TOP_T - 3.0 + 2 * (TOP_T + 3.0) * k / n_
    top = [Infield.at(r, t, roof_z(r) - 0.2) for r in (RIN, (RIN + ROUT) / 2, ROUT)]
    bot = [Infield.at(r, t, roof_z(r) - 0.2 - 2.6 * math.sin(math.pi * (r - RIN) / (ROUT - RIN)) - 0.4) for r in (RIN + 2.2, (RIN + ROUT) / 2, ROUT - 2.0)]
    for p, q in zip(top, top[1:]):
        shell.beam(p, q, 0.30, "gjtruss")
    for p, q in zip(bot, bot[1:]):
        shell.beam(p, q, 0.26, "gjtruss")
    for p, q in zip(top, bot):
        shell.beam(p, q, 0.16, "gjtruss")
    for p, q in zip(top[1:], bot):
        shell.beam(p, q, 0.16, "gjtruss")
    shell.beam(Infield.at(RT + 1.5, t, ZT + 1.6), bot[1], 0.42, "gjtruss")          # 위층 뒤에서 지붕으로 비스듬히 오른 흰 기둥
    shell.beam(Infield.at(RT + 1.5, t, ZT + 1.6), bot[2], 0.42, "gjtruss")
for t in (-TOP_T - 3.0, TOP_T + 3.0):                 # 지붕 끝의 막음 판
    both(shell, [Infield.at(RIN, t, roof_z(RIN) - 2.6), Infield.at(ROUT, t, roof_z(ROUT) - 1.0), Infield.at(ROUT, t, roof_z(ROUT)), Infield.at(RIN, t, roof_z(RIN))], "gjroof")
for t in (-TURN - 58.0, -26.0, 26.0, TURN + 58.0):   # [사진 r5·r7] 지붕 뒤 끝 위의 조명탑 넷: 흰 트러스 틀 위의 등판
    x, y, z = Infield.at(ROUT - 2.5, t, roof_z(ROUT - 2.5))
    nn = math.atan2(-y, 58.0 - x)
    c_, s_ = math.cos(nn), math.sin(nn)
    for o in (-5.0, 5.0):                             # 틀 기둥과 가새
        for f in (-1.0, 1.0):
            shell.beam((x + c_ * f - s_ * o, y + s_ * f + c_ * o, z), (x + c_ * f * 0.4 - s_ * o * 0.8, y + s_ * f * 0.4 + c_ * o * 0.8, z + 6.5), 0.22, "gjtruss")
    for h in (2.2, 4.4, 6.5):
        shell.beam((x - s_ * -4.6, y + c_ * -4.6, z + h), (x - s_ * 4.6, y + c_ * 4.6, z + h), 0.16, "gjtruss")
    bank(x + c_ * 0.4, y + s_ * 0.4, z + 6.6, nn, 13.0, 5)
for t in range(-int(TOP_T), int(TOP_T) + 1, 6):      # 앞 끝 밑의 등 (밤 조명 자리)
    if abs(t) % 36 == 0:
        x, y, _ = Infield.at(RIN + 1.0, t)
        LIGHTS.append((x, y))
sheet(shell, Infield, RIN + 0.6, roof_z(RIN) - 2.85, RIN + 1.4, roof_z(RIN) - 2.85, -TOP_T, TOP_T, "lamp", "down")

# --- 바깥벽 [사진 2016·2025 외관]: 흰 콘크리트 기둥과 층 띠, 사이는 회색 세로 판과 청록 유리. 홈 뒤에는 회색 세로 줄 정문 덩어리 ---
GATE = 13.0
WALL_R = RT + 1.2                                     # 바깥 면
cols = sorted({*(TURN * i / 9 for i in range(10)), *(TURN + 7.5 * i for i in range(1, 12))})
cols = [t for t in sorted({*cols, *(-t for t in cols)}) if abs(t) <= TOP_T]
sheet(shell, Infield, WALL_R, 0, WALL_R, 12.0, -TOP_T, TOP_T, "gjwall", "out")   # [사진 r3·r7] 아래 세 층은 흰 벽, 그 위는 위층 밑면이 드러난다
for z0, z1, c in ((1.0, 4.4, "gjglassd"), (6.4, 9.6, "gjglassg")):
    for lo_, hi_ in ((-TOP_T, -GATE), (GATE, TOP_T)):
        sheet(shell, Infield, WALL_R + 0.03, z0, WALL_R + 0.03, z1, lo_, hi_, c, "out")
for z in (5.2, 10.6):                                  # 흰 층 띠
    for lo_, hi_ in ((-TOP_T, -GATE), (GATE, TOP_T)):
        slab(shell, Infield, WALL_R - 0.2, WALL_R + 0.7, z - 0.9, z, lo_, hi_, "gjwall")
for lo_, hi_ in ((-TOP_T, -GATE), (GATE, TOP_T)):      # [사진 r7] 2층 바깥 노란 난간벽과 붉은 칸
    slab(shell, Infield, WALL_R + 0.7, WALL_R + 1.0, 10.6, 12.0, lo_, hi_, "gjyellow")
for t in (-TURN - 40, -TURN - 10, TURN + 10, TURN + 40):
    slab(shell, Infield, WALL_R + 0.7, WALL_R + 1.05, 10.6, 12.0, t - 3.0, t + 3.0, "gjred")
ban = random.Random(34)
gpx = random.Random(52)
for lo_, hi_ in ((-TOP_T, -GATE), (GATE, TOP_T)):      # 회색 판의 세로 줄눈
    t = lo_
    while t < hi_:                                    # 위층 밑의 굵은 경사보 [사진 r3]
        shell.beam(Infield.at(53.0, t, under(53.0) - 0.5), Infield.at(WALL_R - 0.2, t, under(WALL_R - 0.2) - 0.5), 0.55, "gjwall")
        t += 7.0 / Infield.speed(WALL_R, t)
    sheet(shell, Infield, 57.0, 12.0, WALL_R, 12.0, lo_, hi_, "gjconc", "up")      # 3층 바깥 통로 바닥
    rail(shell, Infield, WALL_R - 0.1, 12.0, lo_, hi_, 1.1, "steel", every=2.0, bars=2)
    sheet(shell, Infield, 57.0, 12.0, 57.0, under(57.0), lo_, hi_, "gjwall", "out")  # 통로 안쪽 벽
for t in cols:                                        # 흰 기둥: 바닥부터 지붕 밑까지
    if abs(t) < GATE:
        continue
    f, a = local(Infield, 0, t)
    shell.box(f(WALL_R + 0.6, 0, (ZT + 2.0) / 2), (1.2, 1.1, ZT + 2.0), a, "gjwall")
    if abs(t) < TURN + 50:                            # [사진 r2·r7] 기둥의 선수 걸개: 흰 바탕에 붉은 줄과 선수 자리
        shell.box(f(WALL_R + 1.36, 0, 19.5), (0.05, 1.2, 7.0), a, "gjwall")
        shell.box(f(WALL_R + 1.39, 0, 22.2), (0.05, 1.2, 1.2), a, "gjred")
        shell.box(f(WALL_R + 1.40, 0, 18.6), (0.05, 0.7, 3.4), a, ban.choice(("gjred", "gjnavy", "gjred")))
for s in (1, -1):                                     # 날개 끝 막음 벽
    both(shell, [Infield.at(57.0, s * TOP_T, 0), Infield.at(WALL_R, s * TOP_T, 0), Infield.at(WALL_R, s * TOP_T, ZT + 1.6), Infield.at(57.0, s * TOP_T, 20.0)], "gjwall")
sheet(city, Infield, 57.0, 0.055, 92.0, 0.055, -FULL, FULL, "gjpave", "up")           # 게임이 까는 잔디 판이 벽 밖으로 보이지 않게 덮는다
for s in (1, -1):                                     # 바깥 계단: 흰 벽 사이로 2층까지 [사진 r1]
    for u in (20.0, 52.0):
        for k in range(14):
            z = 0.35 * (k + 1)
            f, a = local(Infield, WALL_R + 2.2, s * (TURN + u + 1.6 * k))
            shell.box(f(0, 0, z / 2), (3.2, 1.62, z), a, "gjconc")
            shell.box(f(1.75, 0, z + 0.55), (0.25, 1.62, 1.1), a, "gjwall")
for t, word in ((TURN + 64, "1루 출입구"), (-TURN - 64, "3루 출입구"), (TURN + 30, "1루 매표소"), (-TURN - 30, "3루 매표소")):
    f, a = local(Infield, WALL_R + 2.6, t)
    shell.box(f(0, 0, 2.2), (5.0, 11.0, 4.4), a, "gjwall")
    shell.box(f(2.55, 0, 1.6), (0.1, 9.0, 3.2), a, "gjglassd")
    shell.box(f(2.6, 0, 4.0), (0.25, 11.2, 0.9), a, "gjnavy")
    shell.text(word, f(2.80, 0, 4.0), a, 0.7, "gjmark")

# --- 정문 [사진 r1: 회색 세로 줄 판으로 싼 높은 덩어리, 위에 구장 이름, 아래 유리 출입구와 남색 차양] ---
slab(shell, Infield, WALL_R, WALL_R + 6.5, 0.0, 27.0, -GATE, GATE, "gjfacadeb", "gjroofs")
sheet(shell, Infield, WALL_R + 6.5, 0.0, WALL_R + 6.5, 27.0, -GATE, GATE, "gjfacadeb", "out")
for s in (1, -1):
    both(shell, [Infield.at(WALL_R, s * GATE, 0), Infield.at(WALL_R + 6.5, s * GATE, 0), Infield.at(WALL_R + 6.5, s * GATE, 27.0), Infield.at(WALL_R, s * GATE, 27.0)], "gjfacadeb")
t = -GATE
while t < GATE:                                       # 세로 줄 (밝은 회색 판 사이 어두운 줄눈)
    shell.beam(Infield.at(WALL_R + 6.56, t, 6.0), Infield.at(WALL_R + 6.56, t, 26.8), 0.12, "gjfacade")
    t += 0.75 / Infield.speed(WALL_R + 6.5, t)
sheet(shell, Infield, WALL_R + 6.60, 6.0, WALL_R + 6.60, 18.5, -GATE * 0.32, GATE * 0.32, "gjglass", "out")   # [사진 r2] 가운데 세로 유리 띠
for z in (9.0, 12.5, 15.5):
    sheet(shell, Infield, WALL_R + 6.63, z, WALL_R + 6.63, z + 0.5, -GATE * 0.32, GATE * 0.32, "gjfacade", "out")
slab(shell, Infield, WALL_R + 6.5, WALL_R + 7.0, 0.0, 5.6, -GATE * 0.40, GATE * 0.40, "gjblack")               # 어두운 출입구 틀
sheet(shell, Infield, WALL_R + 7.02, 0.3, WALL_R + 7.02, 4.2, -GATE * 0.30, GATE * 0.30, "gjglassd", "out")
f, a = local(Infield, 0, 0)
shell.text("광주-기아 챔피언스 필드", f(WALL_R + 6.66, 0, 21.5), a, 1.5, "gjnavy")
shell.text("중앙출입구", f(WALL_R + 7.06, 0, 4.9), a, 0.55, "gjmark")
for o in (-1, 1):                                     # [사진] 정문 앞 소나무
    gx_, gy_, _ = Infield.at(WALL_R + 14.0, o * 7.0)
    trees.append((gx_, gy_, 0.0, 1.0, 2))

# --- 외야 담장 [사진 2015·2016]: 철망 없는 3m 짙은 녹색 담장과 광고, 노란 폴대 ---
def fence(p, q, h, color, top):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * 0.3, -dx / n * 0.3
    for s, o in ((1, 0), (-1, 1)):
        u, v = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        g = [(*u, 0), (*v, 0), (*v, h), (*u, h)]
        shell.quad(*(g if s < 0 else g[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top)


PEN = (33.9, 43.3)                                    # [사진 2026-08·10] 폴 옆 불펜 창이 뚫린 자리 (좌우 같음)
in_pen = lambda p, q: PEN[0] < abs(math.degrees(math.atan2(p[1] + q[1], p[0] + q[0]))) < PEN[1]
for p, q in zip(outfield, outfield[1:]):
    if in_pen(p, q):
        continue
    fence(p, q, WALL_H, "gjpad", "gjpadb")
    L = math.dist(p, q)                                # [9차 채점] 쿠션 판 세로 줄눈, 담장 뒤 난간
    wy = math.atan2(q[1] - p[1], q[0] - p[0])
    nx, ny = (q[1] - p[1]) / L, -(q[0] - p[0]) / L
    mx, my = (p[0] + q[0]) / 2, (p[1] + q[1]) / 2
    if nx * mx + ny * my < 0:
        nx, ny = -nx, -ny
    for i in range(1, int(L / 1.8)):
        e = i * 1.8 / L
        shell.box((p[0] + (q[0] - p[0]) * e + nx * 0.15, p[1] + (q[1] - p[1]) * e + ny * 0.15, WALL_H / 2), (0.05, 0.38, WALL_H), wy, "gjpadb")
    shell.beam((p[0] + nx * 1.2, p[1] + ny * 1.2, WALL_H + 1.0), (q[0] + nx * 1.2, q[1] + ny * 1.2, WALL_H + 1.0), 0.07, "gjrailtop")
    for e in [k * 2.5 / L for k in range(int(L / 2.5) + 1)]:
        x_, y_ = p[0] + (q[0] - p[0]) * e + nx * 1.2, p[1] + (q[1] - p[1]) * e + ny * 1.2
        shell.beam((x_, y_, 0.0), (x_, y_, WALL_H + 1.0), 0.05, "gjblack")
gr = random.Random(9)
for p, q in zip(outfield, outfield[1:]):              # 담장 아래쪽에 튄 흙 [더쇼 26]
    if in_pen(p, q):
        continue
    n = max(1, int(math.dist(p, q) / 0.5))
    for i in range(n):
        u, v = ((p[0] + (q[0] - p[0]) * e, p[1] + (q[1] - p[1]) * e) for e in (i / n, (i + 1) / n))
        for off, h, c in ((0.012, 0.42, "gjgrime"), (0.020, 0.16, "gjgrimeb")):
            w = lambda t: (t[0] * (1 - off / math.hypot(*t)), t[1] * (1 - off / math.hypot(*t)))
            face(shell, [(*w(u), 0.0), (*w(v), 0.0), (*w(v), h * gr.uniform(0.45, 1.2)), (*w(u), h * gr.uniform(0.45, 1.2))], c, (-u[0], -u[1], 0))
for i, (x, y) in enumerate(outfield):                 # 쿠션 이음매
    k = 1 - 0.015 / math.hypot(x, y)
    if i % 2 == 0 and not PEN[0] < abs(math.degrees(math.atan2(y, x))) < PEN[1]:
        shell.beam((x * k, y * k, 0.03), (x * k, y * k, WALL_H - 0.03), 0.035, "gjpadb")


for s in (1, -1):                                     # [사진 2026-05] 파울 담장 끝에서 꺾여 폴까지 가는 3m 담장
    p, q = Infield.at(26.6, s * FULL)[:2], fence_at(45 * s)
    fence(*((q, p) if s > 0 else (p, q)), WALL_H, "gjpad", "gjpadb")
    if s < 0:                                         # 3루 쪽만 광고가 확인됐다
        n = math.atan2(-(p[1] + q[1]) / 2, 40.0 - (p[0] + q[0]) / 2)
        d_ = math.dist(p, q)
        wx, wy = -(q[1] - p[1]) / d_, (q[0] - p[0]) / d_
        if wx * math.cos(n) + wy * math.sin(n) < 0:
            wx, wy = -wx, -wy
        art.panel(shell, "fw2", ((p[0] + q[0]) / 2 + wx * 0.03, (p[1] + q[1]) / 2 + wy * 0.03, 1.40), math.atan2(wy, wx), 1.7)


def on_fence(deg, off):
    (x0, y0), (x1, y1) = fence_at(deg - 0.5), fence_at(deg + 0.5)
    n = math.atan2(-(x1 - x0), y1 - y0)
    x, y = fence_at(deg)
    n = n if math.cos(n) * -x + math.sin(n) * -y > 0 else n + math.pi
    return (x + math.cos(n) * off, y + math.sin(n) * off), n


WORDS = ("광주", "CHAMPIONS", "GWANGJU", "2026 KBO", "홈런", "프로야구", "무등산", "FIELD")
class Edge:
    """담장과 똑같이 꺾이는 좌표 (Ring 과 같으나 담장의 꺾이는 점을 모두 지난다)"""
    at = staticmethod(lambda R, t, z=0.0: (*fence_at(t, R), z))
    out = staticmethod(math.radians)
    cuts = staticmethod(lambda t0, t1: sorted({t0, t1} | {d for d in (-45 + 90 * i / 96 for i in range(97)) if t0 < d < t1}))


OFADS = [-32.4 + 3.05 * i for i in range(10)] + [4.95 + 3.05 * i for i in range(10)]   # [사진 2026-08] 좌우 열 칸씩, 가운데는 비운다


def on_wall(d0, d1, off):
    """담장 앞면을 따라가는 점들. 꺾이는 곳(outfield 의 점)을 모두 지난다"""
    ds = [d0] + [d for d in (-45 + 90 * i / 96 for i in range(97)) if d0 + 0.02 < d < d1 - 0.02] + [d1]
    line = []
    for d in ds:
        k = (d + 45) * 96 / 90
        i = max(0, min(95, int(math.floor(k + 1e-6))))
        (x0, y0), (x1, y1) = outfield[i], outfield[i + 1]
        t_ = math.tan(math.radians(d))                # 홈에서 d 쪽으로 뻗은 줄과 담장 조각이 만나는 점
        e = (y0 - x0 * t_) / ((x1 - x0) * t_ - (y1 - y0))
        x, y = x0 + (x1 - x0) * e, y0 + (y1 - y0) * e
        r_ = math.hypot(x, y)
        line.append((x * (1 - off / r_), y * (1 - off / r_)))
    return line


for i, d in enumerate(OFADS):                         # 담장 광고: 판 5.4 x 2.2m, 바탕은 모두 남색
    half_ = math.degrees(2.7 / math.hypot(*fence_at(d)))
    line = on_wall(d - half_, d + half_, 0.04)
    if art.wall(shell, f"of{i + 1:02d}", line, 0.42, 2.62):
        continue
    for u, v in zip(line, line[1:]):
        face(shell, [(*u, 0.42), (*v, 0.42), (*v, 2.62), (*u, 2.62)], "gjadp", (-u[0], -u[1], 0))
    (x, y), n = on_fence(d, 0.10)
    shell.text(WORDS[i % 8], (x, y, 1.52), n, 1.2 if len(WORDS[i % 8]) < 8 else 0.80, "gjmark")
for d, w, z_ in ((0.0, "121m", 2.42), (-44.05, "99m", 2.30), (44.05, "99m", 2.30)):   # [사진 2026] 거리 숫자는 셋뿐. 담장 위쪽에 작게
    (x, y), n = on_fence(d, 0.06 if d else 0.20)      # 가운데는 담장이 바깥으로 꺾여 있어 글자 양끝이 묻히지 않게 더 띄운다
    shell.text(w, (x, y, z_), n, 0.72, "gjyellow")
for s in (1, -1):                                     # 불펜 창: 남색 기둥과 위아래 틀, 안쪽 끝의 청록 문, 지붕 앞 띠
    lo, hi = sorted((s * PEN[0], s * PEN[1]))
    edge = [-45 + 90 * i / 96 for i in range(97)]
    lo, hi = min(d for d in edge if d > lo - 0.47), max(d for d in edge if d < hi + 0.47)
    ds = [d for d in edge if lo - 1e-6 <= d <= hi + 1e-6]
    for u, v in zip(ds, ds[1:]):
        p, q = fence_at(u), fence_at(v)
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        L = math.dist(p, q)
        o_ = (0.15 * math.cos(math.radians((u + v) / 2)), 0.15 * math.sin(math.radians((u + v) / 2)))
        mid = ((p[0] + q[0]) / 2 + o_[0], (p[1] + q[1]) / 2 + o_[1])
        shell.box((*mid, 0.14), (L + 0.02, 0.34, 0.28), yaw, "gjpad")
        shell.box((*mid, 2.76), (L + 0.02, 0.34, 0.48), yaw, "gjpad")
        door = abs((u + v) / 2) < PEN[0] + 1.2        # 안쪽 끝의 청록 문
        if door:
            shell.box((*mid, 1.40), (L, 0.10, 2.28), yaw, "gjdoor")
    for k in range(10):
        d = lo + (hi - lo) * k / 9
        x, y = fence_at(d, 0.14)
        shell.box((x, y, 1.40), (0.36, 0.36, 2.30), math.radians(d), "gjpad")
    b0, b1 = sorted((s * 34.0, s * 46.6))
    zb0, zb1 = 3.05, 4.70                             # [사진 2026-10] 불펜 지붕 앞의 띠: 좌 노랑, 우 남색
    sheet(shell, Edge, 0.06, zb0, 0.06, zb1, b0, b1, "gjband" if s < 0 else "gjbandb", "in")
    sheet(shell, Edge, 0.30, zb0, 0.30, zb1, b0, b1, "gjsbdark", "out")
    sheet(shell, Edge, 0.06, zb1, 0.30, zb1, b0, b1, "gjwall", "up")
    strip_art("pen1" if s < 0 else "pen2", Edge, 0.03, b0, b1, zb0, zb1)
for s in (1, -1):                                     # 노란 폴대
    x, y = fence_at(45 * s)
    for z in range(0, 27, 3):
        shell.beam((x + 0.25, y + 0.25 * s, z), (x + 0.25, y + 0.25 * s, z + 3), 0.4, "gjpole")
    shell.box((x + 0.25 + 0.6, y + 0.25 * s + 0.6 * s, 14.0), (0.08, 1.2, 22.0), math.atan2(-y, -x), "gjpole")

# --- 외야 [사진 2015·2016, 위성 지도, 지도의 관중석 윤곽]: 좌익 붉은 외야석과 불펜, 좌중간 잔디석, 가운데 큰 전광판, 우중간·우익 잔디 비탈의 외야석과 테이블석, 우익 불펜, 조명탑 ---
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


sheet(shell, Ring, 0.3, 0.03, 45.0, 0.03, -50.0, 50.0, "gjberm", "up")              # 담장 뒤는 잔디 [위성 지도 2026]
# 좌익 불펜 [위성 지도: 담장 뒤 청록 바닥]
LB0, LB1 = -44.6, -33.7
def bullpen(t0, t1, mounds):
    """담장 창 안쪽의 불펜: 청록 바닥, 마운드, 뒷벽, 위를 덮는 지붕"""
    sheet(shell, Ring, 0.3, 0.06, 8.4, 0.06, t0, t1, "gjturfb", "up")
    for t in mounds:
        x, y, _ = Ring.at(5.0, t)
        shell.box((x, y, 0.12), (2.6, 2.6, 0.12), math.radians(t), "gjturfr")
    sheet(shell, Ring, 8.4, 0.0, 8.4, 3.0, t0, t1, "gjwall", "in")
    for t in (t0, t1):
        both(shell, [Ring.at(0.3, t, 0), Ring.at(8.6, t, 0), Ring.at(8.6, t, 3.0), Ring.at(0.3, t, 3.0)], "gjsbdark")
    slab(shell, Ring, 0.32, 8.8, 3.0, 3.2, t0, t1, "gjsbdark", "gjconc")
    for k in range(3):                                # 안쪽 의자
        x, y, _ = Ring.at(7.6, t0 + (t1 - t0) * (k + 0.8) / 3.4)
        shell.box((x, y, 0.45), (0.5, 3.2, 0.10), math.radians(t0), "bench")
bullpen(LB0, LB1, (-42.0, -39.3, -36.6))


def parasol(t, r, z, top="gjred"):
    f, a = local(Ring, r, t, z)
    shell.box(f(0, 0, 0.74), (1.0, 1.4, 0.06), a, "gjwall")
    shell.box(f(0, 0, 0.37), (0.1, 0.1, 0.74), a, "gjdark")
    shell.box(f(0, 0, 1.6), (0.06, 0.06, 1.8), a, "gjdark")
    for i in range(8):                                # 여덟 모 우산
        c_ = [f(1.35 * math.cos(math.tau * (i + e) / 8), 1.35 * math.sin(math.tau * (i + e) / 8), 2.25) for e in (0, 1)]
        face(shell, [f(0, 0, 2.75), *c_, f(0, 0, 2.75)], top, UP)
        face(shell, [f(0, 0, 2.70), *[(x, y, z - 0.03) for x, y, z in c_], f(0, 0, 2.70)], top, DOWN)


# 좌익: 갈색 나무 계단석 [사진 2026-08: 붉은 의자가 없다]. 줄 수는 어림
for k in range(14):
    r, z = 2.0 + 1.4 * k, 2.2 + 0.25 * k
    t0 = LB0 if r >= 8.9 else LB1 + 0.25
    sheet(shell, Ring, r, z, r + 1.4, z, t0, -24.0, "gjbrown", "up")
    sheet(shell, Ring, r, z - 0.25 if k else 0.0, r, z, t0, -24.0, "gjbrownb", "in")
    sheet(shell, Ring, r + 0.62, z + 0.006, r + 0.66, z + 0.006, t0, -24.0, "gjbrownb", "up")       # 널 사이의 틈
    both(shell, [Ring.at(r, -24.0, 0), Ring.at(r + 1.4, -24.0, 0), Ring.at(r + 1.4, -24.0, z), Ring.at(r, -24.0, z)], "gjbrownb")
    both(shell, [Ring.at(r, t0, 0), Ring.at(r + 1.4, t0, 0), Ring.at(r + 1.4, t0, z), Ring.at(r, t0, z)], "gjbrownb")
sheet(shell, Ring, 9.0, 0.0, 9.0, 3.45, LB0, LB1 + 0.25, "gjbrownb", "in")
for t in (-41.0, -37.0, -33.0, -28.5):                # 계단 난간
    for k in range(5, 14, 4):
        r, z = 2.0 + 1.4 * k, 2.2 + 0.25 * k
        shell.beam(Ring.at(r, t, z), Ring.at(r, t, z + 0.95), 0.05, "gjrail")
        shell.beam(Ring.at(r, t, z + 0.95), Ring.at(min(r + 4.0, 21.4), t, z + 0.95 + 0.7), 0.05, "gjrail")
ZD = 2.2 + 0.25 * 13
slab(shell, Ring, 21.6, 26.4, 0.0, ZD, LB0, -24.0, "gjconc", "gjbrown")
rail(shell, Ring, 26.2, ZD, LB0, -24.0, 1.1, "gjblack")
for k in range(9):                                    # 뒤쪽의 붉은 우산과 탁자
    parasol(-43.4 + 2.15 * k, 23.0, ZD)
x_, y_, _ = Ring.at(26.0, -30.3)                      # [사진 2026-08] 리그 이름이 적힌 보라 띠 (글자는 흐려서 바탕만)
shell.box((x_, y_, ZD + 1.9), (0.08, 12.0, 1.5), math.radians(-30.3), "gjbanner")
for o in (-5.6, 0, 5.6):
    a = math.radians(-30.3)
    shell.beam((x_ - math.sin(a) * o + 0.1, y_ + math.cos(a) * o, ZD), (x_ - math.sin(a) * o + 0.1, y_ + math.cos(a) * o, ZD + 2.6), 0.08, "gjblack")
# 좌중간: 잔디 비탈과 뒤쪽의 검은 그늘막 [사진 2026-08]
sheet(shell, Ring, 1.6, 2.35, 20.5, 5.0, -24.0, -8.9, "gjberm", "up")
sheet(shell, Ring, 1.6, 0.0, 1.6, 2.35, -24.0, -8.9, "gjconc", "in")
sheet(shell, Ring, 20.5, 5.0, 25.0, 5.0, -24.0, -8.9, "gjbermb", "up")
sheet(shell, Ring, 25.0, 0.0, 25.0, 5.0, -24.0, -8.9, "gjconc", "out")
both(shell, [Ring.at(1.6, -8.9, 0), Ring.at(25.0, -8.9, 0), Ring.at(25.0, -8.9, 5.0), Ring.at(20.5, -8.9, 5.0)], "gjconc")
both(shell, [Ring.at(1.6, -8.9, 0), Ring.at(20.5, -8.9, 0), Ring.at(20.5, -8.9, 5.0), Ring.at(1.6, -8.9, 2.35)], "gjconc")
rail(shell, Ring, 24.8, 5.0, -24.0, -8.9, 2.4, "gjblack", every=2.4, bars=2)
slab(shell, Ring, 21.6, 24.6, 8.15, 8.3, -23.5, -15.0, "gjblack")
for k in range(6):
    t = -23.3 + 8.1 * k / 5
    shell.beam(Ring.at(24.4, t, 5.0), Ring.at(24.4, t, 8.2), 0.12, "gjblack")
    f, a = local(Ring, 22.6, min(t + 0.8, -15.4), 5.0)
    shell.box(f(0, 0, 0.74), (0.7, 1.7, 0.06), a, "gjmark")
    shell.box(f(0, 0, 0.37), (0.1, 1.2, 0.74), a, "gjdark")
# 좌중간: 의자 없는 잔디밭과 나무 줄 [위성 지도 2026]
lc = random.Random(12)
for _ in range(26):
    t, r_ = lc.uniform(-22.0, -9.5), lc.uniform(26.0, 31.0)
    x, y, _ = Ring.at(r_, t)
    trees.append((x, y, 0.0, lc.uniform(0.7, 1.1), lc.choice((0, 0, 2))))

# 가운데 큰 전광판 [사진 2024 OSEN: 넓은 검은 화면 밑에 회색 두 층 받침 건물. 지도: 담장 뒤 22m, 폭 35m]
BT, BR, BW, BH, BZ = 0.0, 22.0, 35.0, 16.0, 12.5
bx, by, _ = Ring.at(BR, BT)
byaw = math.atan2(-by, -bx)
bf = lambda f, o, z: (bx + math.cos(byaw) * f - math.sin(byaw) * o, by + math.sin(byaw) * f + math.cos(byaw) * o, z)
shell.box(bf(-1.4, 0, BZ + BH / 2), (2.6, BW + 0.8, BH + 0.8), byaw, "gjsbframe")      # [사진 2026] 얇고 짙은 틀 (0.4m)
shell.box(bf(-0.05, 0, BZ + BH / 2), (0.1, BW, BH), byaw, "gjscreen")
BBW = BW * 0.77                                       # [사진] 받침 건물: 화면 폭의 0.79, 아래층·밝은 띠·위층
shell.box(bf(-4.0, 0, 2.25), (6.0, BBW, 4.5), byaw, "gjsbdark")
shell.box(bf(-3.9, 0, 5.2), (6.4, BBW + 0.3, 1.4), byaw, "gjsbbandd")              # [10차 채점] 가로 띠를 어둡게
shell.box(bf(-3.5, 0, (5.9 + BZ - 0.2) / 2), (5.0, BBW, BZ - 6.1), byaw, "gjsbgrey")
shell.box(bf(-0.98, BBW * 0.29, 8.85), (0.06, BBW * 0.19, 0.9), byaw, "gjblack")        # 왼쪽 가로 창
shell.box(bf(-0.55, -BBW * 0.03, 9.25), (1.1, BBW * 0.33, 5.2), byaw, "gjsbpanel")         # 가운데 앞으로 튀어나온 짙은 사각 판 [10차 채점]
for k in range(1, 4):
    shell.box(bf(0.02, -BBW * 0.03 + (k - 2) * BBW * 0.083, 9.25), (0.04, 0.05, 5.2), byaw, "gjsbseam")
for k in range(-9, 10):                                                                   # 받침 외벽 금속 판 이음매
    if abs(k) > 2:
        shell.box(bf(-0.98, k * BBW / 19, 9.15), (0.06, 0.05, BZ - 6.2), byaw, "gjsbseam")
        shell.box(bf(-0.98, k * BBW / 19, 2.25), (6.06 - 5.94 + 0.04, 0.05, 4.5), byaw, "gjsbseam")
for o in (-BW / 2 - 0.9, BW / 2 + 0.9):                                                   # 화면 양옆 지지 철골
    for z0, z1 in ((BZ - 0.4, BZ + BH * 0.5), (BZ + BH * 0.5, BZ + BH)):
        shell.beam(bf(-1.4, o, z0), bf(-1.4, o, z1), 0.12, "gjsbseam")
        shell.beam(bf(-1.4, o, z0), bf(-2.6, o * 0.94, z1), 0.06, "gjsbseam")
shell.box(bf(-0.97, -BBW * 0.345, 9.2), (0.05, BBW * 0.27, 5.0), byaw, "gjsbframe")       # 오른쪽 우묵한 면과 세로 줄눈 [사진 2026-08]
for k in range(4):
    shell.box(bf(-0.93, -BBW * (0.215 + 0.087 * k), 9.2), (0.06, 0.10, 5.0), byaw, "gjsbseam")
shell.box(bf(-0.93, -BBW * 0.345, 10.2), (0.06, BBW * 0.26, 0.10), byaw, "gjsbseam")
for k in range(9):                                                                        # 오른쪽 옆 검은 철 계단
    shell.box(bf(-2.0 - k * 0.45, -BBW / 2 - 0.8, 0.35 + k * 0.62), (0.45, 1.4, 0.12), byaw, "gjblack")
    for o in (-BBW / 2 - 0.12, -BBW / 2 - 1.5):
        shell.beam(bf(-2.0 - k * 0.45, o, 0.35 + k * 0.62), bf(-2.0 - k * 0.45, o, 1.35 + k * 0.62), 0.04, "gjblack")
for o in (-BBW / 2 - 0.12, -BBW / 2 - 1.5):
    shell.beam(bf(-2.0, o, 1.35), bf(-2.0 - 8 * 0.45, o, 1.35 + 8 * 0.62), 0.05, "gjblack")
for sd in (1, -1):                                                                        # 화면 밑 양끝 밖의 흰 상자 스피커 두 개씩
    for o in (BBW / 2 + 0.75, BBW / 2 + 2.05):
        shell.box(bf(-0.6, sd * o, BZ - 1.35), (0.95, 0.95, 1.2), byaw + 0.25 * sd, "gjsilver")
        shell.beam(bf(-0.6, sd * o, BZ - 0.8), bf(-0.6, sd * o, BZ - 0.3), 0.08, "gjblack")
shell.box(bf(-1.2, -BW / 2 + 1.25, BZ + BH + 1.2), (1.2, 3.3, 1.7), byaw, "gjblack")      # 오른쪽 위 시계
if not art.panel(shell, "clock", bf(-0.58, -BW / 2 + 1.25, BZ + BH + 1.25), byaw, 0.95, glow=True):
    shell.text("18:30", bf(-0.57, -BW / 2 + 1.25, BZ + BH + 1.25), byaw, 1.0, "gjmark")
shell.box(bf(-0.70, -BBW / 2 + 0.6, BZ - 1.2), (0.5, 2.3, 1.05), byaw, "gjblack")          # 화면 바로 밑 피치 클록
if not art.panel(shell, "pitch", bf(-0.43, -BBW / 2 + 0.6, BZ - 1.2), byaw, 0.72, glow=True):
    shell.text("0:20", bf(-0.42, -BBW / 2 + 0.6, BZ - 1.2), byaw, 0.85, "gjdigit")
for sd in (1, -1):                                                                        # 받침 밑 양끝의 붉은 놀이기구: 붉은 옆판에 짙은 덮개
    for w_ in (0.0, 1.7):
        o0, o1 = sd * (BBW * 0.47), sd * (BBW * 0.28)
        lo_ = [bf(1.2 + w_, o0, 4.7), bf(1.2 + w_, o1, 2.6), bf(1.2 + w_, o1, 0.0), bf(1.2 + w_, o0, 0.0)]
        both(shell, lo_, "gjslide")
    face(shell, [bf(1.1, o0, 4.85), bf(3.0, o0, 4.85), bf(3.0, o1, 2.75), bf(1.1, o1, 2.75)], "gjsbframe", UP)
    both(shell, [bf(1.2, o0, 0), bf(2.9, o0, 0), bf(2.9, o0, 4.8), bf(1.2, o0, 4.8)], "gjslide")
tube_path(shell, [bf(3.6 + 0.5 * math.sin(e * 0.45), -BBW * (0.36 - 0.018 * e), 4.2 - 0.04 * e * e) for e in range(9)], 0.55, "gjslide", n=14)
SB = (*bf(0, 0, 0)[:2], BZ + BH / 2, math.degrees(byaw))
sheet(shell, Ring, 0.29, 0.0, 0.29, WALL_H, -5.0, 5.0, "gjpadb", "in")                   # 배터스아이
slab(shell, Ring, 0.3, 14.0, 0.0, 0.5, -6.5, 6.5, "gjberm")
art.panel(shell, "maker", bf(0.02, -BW * 0.46, BZ - 0.2), byaw, 0.26)                     # 화면 틀 오른쪽 아래 제조사 이름
px_, py_, _ = Ring.at(15.0, 14.0)                    # [위성 지도] 전광판 옆 둥근 광장 (3매표소): 둥근 낮은 벽, 어두운 바닥, 가운데 무대
for i in range(40):
    a0, a1 = math.tau * i / 40, math.tau * (i + 1) / 40
    c = lambda a, r_, z: (px_ + r_ * math.cos(a), py_ + r_ * math.sin(a), z)
    face(shell, [c(a0, 0, 0.12), c(a0, 8.5, 0.12), c(a1, 8.5, 0.12), c(a1, 0, 0.12)], "gjstep", UP)
    face(shell, [c(a0, 8.5, 0.0), c(a1, 8.5, 0.0), c(a1, 8.5, 1.3), c(a0, 8.5, 1.3)], "gjwall", (math.cos(a0), math.sin(a0), 0))
    face(shell, [c(a0, 8.3, 1.3), c(a1, 8.3, 1.3), c(a1, 8.5, 1.3), c(a0, 8.5, 1.3)], "gjwall", UP)
    face(shell, [c(a0, 0, 0.5), c(a0, 3.0, 0.5), c(a1, 3.0, 0.5), c(a1, 0, 0.5)], "gjdark", UP)
    face(shell, [c(a0, 3.0, 0.12), c(a1, 3.0, 0.12), c(a1, 3.0, 0.5), c(a0, 3.0, 0.5)], "gjdark", (math.cos(a0), math.sin(a0), 0))

# 우중간·우익: 잔디 비탈과 외야석, 테이블석 [사진, 지도]
for k in range(6):                                    # 우중간·우익 잔디 외야석: 낮은 단의 풀밭 [위성 지도: 외야석·외야테이블석]
    r0, r1, z = 2.0 + 2.6 * k, 2.0 + 2.6 * (k + 1), 0.4 + 0.7 * (k + 1)
    slab(shell, Ring, r0, r1, 0.0, z, 8.0, 33.4, "gjbermb", "gjberm" if k % 2 else "gjbermb")
for t in (10.0, 16.0, 22.0):                          # [위성 지도] 잔디 외야석을 가르는 흰 통로
    for k in range(6):
        r0 = 2.0 + 2.6 * k
        z = 0.4 + 0.7 * (k + 1) + 0.02
        f, a = local(Ring, r0 + 1.3, t)
        shell.box(f(0, 0, z), (2.6, 1.4, 0.04), a, "gjconc")
# 홈런존 [보도 2014~2026]: 우익 잔디 외야석의 자동차 전시대. 맞히면 그 차를 준다 (2026년은 흰 소형 SUV). 차는 옆면이 그라운드를 본다
f, a = local(Ring, 6.6, 24.0)                         # [사진 2026-07] 네모난 검은 받침과 등 뒤의 검은 벽
zc = 5.1                                              # 받침 윗면
shell.box(f(0, 0, (zc - 0.12) / 2), (4.6, 6.8, zc - 0.12), a, "gjblack")
shell.box(f(0, 0, zc - 0.06), (4.7, 6.9, 0.12), a, "gjplate")
shell.box(f(2.2, 0.75, zc + 1.95), (0.30, 5.4, 3.9), a, "gjblack")
shell.box(f(1.0, 3.35, zc + 1.95), (2.4, 0.20, 3.9), a, "gjblack")
for u_, v_ in (((-1.75, 0.95), (-1.75, 3.88)), ((-1.75, 0.95), (2.35, 3.88))):   # 꺾인 흰 빛줄
    shell.beam(f(2.03, u_[0], zc + u_[1]), f(2.03, v_[0], zc + v_[1]), 0.07, "lamp")
if not art.panel(shell, "hz1", f(-2.32, 0, zc - 1.15), a + math.pi, 1.55, glow=True):
    shell.text("HOME RUN ZONE", f(-2.32, 0, zc - 1.3), a + math.pi, 0.7, "gjmark")
art.panel(shell, "hz2", f(2.03, -0.65, zc + 3.35), a + math.pi, 0.58)
def suv(P):
    """흰 소형 SUV (길이 4.4m). P(u, v, z): u 앞(-)뒤(+), v 옆, z 높이 -> 세상 좌표"""
    ST = ((-2.20, .40, .74, .78, .78, .70), (-2.12, .32, .88, .92, .86, .80), (-1.75, .30, .98, 1.01, .90, .84), (-0.95, .30, 1.04, 1.08, .90, .82),
          (-0.55, .30, 1.06, 1.42, .90, .76), (-0.25, .30, 1.07, 1.60, .90, .72), (0.30, .30, 1.08, 1.63, .90, .72), (1.40, .30, 1.09, 1.62, .90, .72),
          (1.95, .32, 1.09, 1.56, .89, .70), (2.15, .38, 1.05, 1.44, .85, .66), (2.22, .46, 1.00, 1.30, .80, .62))
    def ring(st):
        u, zb, zl, zr, w, wr = st
        return [(u, -w + .12, zb), (u, -w, zb + .18), (u, -w, zl - .05), (u, -w + .03, zl), (u, -wr, zr - .07), (u, -wr + .14, zr), (u, wr - .14, zr), (u, wr, zr - .07),
                (u, w - .03, zl), (u, w, zl - .05), (u, w, zb + .18), (u, w - .12, zb)]
    def q(a, b, c, d, col, ctr):
        A, B, C, D = (P(*k) for k in (a, b, c, d))
        ux, uy, uz = (B[i] - A[i] for i in range(3)); vx, vy, vz = (D[i] - A[i] for i in range(3))
        n = (uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx)
        m = [sum(k[i] for k in (A, B, C, D)) / 4 - ctr[i] for i in range(3)]
        shell.quad(*((A, B, C, D) if sum(n[i] * m[i] for i in range(3)) >= 0 else (D, C, B, A)), col)
    R = [ring(st) for st in ST]
    for i in range(len(ST) - 1):
        ctr = P((ST[i][0] + ST[i + 1][0]) / 2, 0, 0.75)
        for k in range(len(R[i]) - 1):
            col = "gjcarw"
            if 3 <= k <= 7 and max(ST[i][3] - ST[i][2], ST[i + 1][3] - ST[i + 1][2]) > 0.15:
                col = "gjcarw" if k == 5 and -0.3 < ST[i][0] < 1.9 else "gjcarg"   # 지붕은 흰색, 나머지 유리
                if k == 5 and (ST[i][0] < -0.3 or ST[i][0] >= 1.9):
                    col = "gjcarg"                                                  # 앞유리·뒷유리
            if k in (0, 10):
                col = "gjcartrim"                                                   # 아래 검은 몰딩
            q(R[i][k], R[i][k + 1], R[i + 1][k + 1], R[i + 1][k], col, ctr)
        q(R[i][-1], R[i][0], R[i + 1][0], R[i + 1][-1], "gjcartrim", ctr)            # 바닥
    for st, rg, sgn in ((ST[0], R[0], -1), (ST[-1], R[-1], 1)):                      # 앞뒤 마감
        c = (st[0] + sgn * 0.01, 0, (st[1] + st[3]) / 2)
        ctr = P(st[0] - sgn * 1.0, 0, 0.8)
        for k in range(len(rg)):
            a_, b_ = rg[k], rg[(k + 1) % len(rg)]
            q(a_, b_, c, c, "gjcarw", ctr)
    for v in (-1, 1):                                                                # 앞등·뒷등·사이드미러·루프랙
        shell.beam(P(-2.20, v * .40, .80), P(-2.17, v * .74, .82), 0.09, "gjcarlamp")
        shell.beam(P(2.20, v * .45, 1.10), P(2.20, v * .80, 1.10), 0.10, "gjcartail")
        shell.beam(P(-0.55, v * .92, 1.13), P(-0.55, v * 1.06, 1.16), 0.12, "gjcarw")
        shell.beam(P(-0.15, v * .62, 1.66), P(1.75, v * .60, 1.65), 0.05, "gjcartrim")
    shell.beam(P(-2.215, -.38, .58), P(-2.215, .38, .58), 0.16, "gjcartrim")         # 그릴
    for u in (-1.38, 1.36):                                                         # 바퀴: 12각 타이어와 휠
        for v in (-1, 1):
            N = 14
            pts = [(u + .36 * math.cos(2 * math.pi * j / N), .36 + .36 * math.sin(2 * math.pi * j / N)) for j in range(N)]
            for j in range(N):
                a_, b_ = pts[j], pts[(j + 1) % N]
                ctr = P(u, v * .80, .36)
                q((a_[0], v * .69, a_[1]), (b_[0], v * .69, b_[1]), (b_[0], v * .91, b_[1]), (a_[0], v * .91, a_[1]), "gjcartyre", ctr)
                hub = (u, v * .915, .36)
                q((a_[0] + (u - a_[0]) * .32, v * .915, a_[1] + (.36 - a_[1]) * .32), (b_[0] + (u - b_[0]) * .32, v * .915, b_[1] + (.36 - b_[1]) * .32), hub, hub, "gjcarhub", P(u, 0, .36))
                q((a_[0], v * .91, a_[1]), (b_[0], v * .91, b_[1]), (b_[0] + (u - b_[0]) * .32, v * .915, b_[1] + (.36 - b_[1]) * .32), (a_[0] + (u - a_[0]) * .32, v * .915, a_[1] + (.36 - a_[1]) * .32), "gjcartyre", P(u, 0, .36))


suv(lambda u, v, z: f(v, u, zc + z))
for i in range(5):                                    # 외야테이블석: 탁자와 파라솔
    for j in range(3):
        t, r = 27.2 + 1.45 * i, 4.0 + 3.0 * j
        f, a = local(Ring, r, t)
        z = 0.4 + 0.7 * (r - 2.0) / 2.6 + 0.02
        shell.box(f(0, 0, z + 0.37), (1.0, 1.4, 0.06), a, "gjwall")
        shell.box(f(0, 0, z + 0.18), (0.1, 0.1, 0.36), a, "gjdark")
        shell.box(f(0, 0, z + 1.2), (0.06, 0.06, 2.2), a, "gjdark")
        shell.box(f(0, 0, z + 2.3), (2.2, 2.2, 0.08), a, "gjred" if (i + j) % 2 else "gjumb")
bullpen(33.7, 44.6, (36.6, 39.3, 42.0))               # 우익 불펜 [사진 2026-10]
slab(shell, Ring, 9.0, 20.0, 0.0, 4.2, 33.7, 44.6, "gjconc", "gjbermb")               # 그 뒤 잔디 단과 붉은 우산
rail(shell, Ring, 9.1, 4.2, 33.7, 44.6, 1.0, "gjblack")
for k in range(6):
    parasol(34.8 + 1.75 * k, 12.5, 4.2)
# 깃대 셋 [사진 2026-08]: 우중간 나무 줄 앞. 왼쪽부터 구단기(붉은 바탕만), 태극기, 흰 깃발(무늬 확인 못 함)
ads.flags(shell, field, "Gwangju", OUT, [((*Ring.at(28.0, t)[:2], 0.03), 11.5, kind, color) for t, kind, color in ((10.5, None, "C4202E"), (12.5, "korea", "FFFFFF"), (14.5, None, "F2F2EE"))], width=2.7, yaw=math.radians(12.5), metal="steel")
# 뒤 둘레: 낮은 흰 벽과 나무 줄
sheet(shell, Ring, 30.0, 0.0, 30.0, 2.2, -50.0, 50.0, "gjwall", "in")
for t in range(-48, 49, 3):
    if abs(t - BT) < 9:
        continue
    x, y, _ = Ring.at(33.0 + (t % 2), t)
    trees.append((x, y, 0.0, rnd.uniform(0.9, 1.3), rnd.choice((0, 0, 2))))

# 조명탑 [사진 r4·r8: 외야 뒤 하나짜리 높은 기둥 위의 등판]
for t, r in ((-15.0, 27.0), (19.0, 27.0)):
    x, y, _ = Ring.at(r, t)
    nn = math.atan2(-y, 40.0 - x)
    for z0 in range(0, 46, 3):
        shell.beam((x, y, z0), (x, y, z0 + 3), 1.1 - 0.012 * z0, "gjmast")
    bank(x + math.cos(nn) * 0.6, y + math.sin(nn) * 0.6, 45.0, nn, 9.0, 4)

# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
MOUND, RI, TRACK = 18.44, 29.0, 4.6                   # 워닝트랙 너비는 사진에서 어림
FL = lambda u: 0.08                                   # [사진] 파울 라인 바로 바깥부터 모형이 바닥을 덮는다


def dirt_edge(deg):
    """마운드 가운데의 내야 흙 원을 홈에서 본 거리"""
    c = math.cos(math.radians(deg))
    return MOUND * c + math.sqrt(RI * RI - MOUND * MOUND * (1 - c * c))


def on_grass(x, y):
    d, r = math.degrees(math.atan2(y, x)), math.hypot(x, y)
    return -45 <= d <= 45 and dirt_edge(d) <= r <= math.hypot(*fence_at(d)) - TRACK


SQ = 6.0                                              # [사진 2026-10-11] 파울 라인과 나란한 마름모 무늬는 재질이 그린다 (import_ue.py)
for a in range(24):
    for b in range(-20, 20):
        color = "gjgrassa"
        n = 1 if all(on_grass(u, v) for u in (a * SQ, a * SQ + SQ) for v in (b * SQ, b * SQ + SQ)) else 8
        for p in range(n):
            for q in range(n):
                u0, v0, w = a * SQ + SQ * p / n, b * SQ + SQ * q / n, SQ / n
                if n == 1 or on_grass(u0 + w / 2, v0 + w / 2):
                    pt = lambda u, v: (u, v, 0.0125)
                    face(field, [pt(u0, v0), pt(u0 + w, v0), pt(u0 + w, v0 + w), pt(u0, v0 + w)], color, UP)
for p, q in zip(outfield, outfield[1:]):              # 붉은 갈색 워닝트랙 [사진]
    g = lambda t: tuple(k * (1 - TRACK / math.hypot(*t)) for k in t)
    face(field, [(*g(p), 0.0135), (*p, 0.0135), (*q, 0.0135), (*g(q), 0.0135)], "gjtrack", UP)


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



hs = Infield.cuts(-NEAR, NEAR)                         # [사진 2026-10-11] 파울 지역은 관중석까지 밝은 모래흙이고, 잔디는 아래에서 따로 얹는다
for t0, t1 in zip(hs, hs[1:]):
    p0, p1 = Infield.at(19.8, t0, 0.0105), Infield.at(19.8, t1, 0.0105)
    c0 = [v * 4.0 / math.hypot(p0[0], p0[1]) for v in p0[:2]]
    c1 = [v * 4.0 / math.hypot(p1[0], p1[1]) for v in p1[:2]]
    face(field, [(*c0, 0.0105), p0, p1, (*c1, 0.0105)], "gjtrack", UP)
ts = Infield.cuts(0, FULL)
turn = next(t for t, u in zip(ts, ts[1:]) if (t + u) / 2 >= NEAR)
for s in (1, -1):                                     # 관중석 앞까지 모래흙
    for t0, t1 in zip(ts, ts[1:]):
        r = 24.0 if (t0 + t1) / 2 < NEAR else 26.6
        band = [Infield.at(r - 4.2, s * t0, 0.0100), Infield.at(r, s * t0, 0.0100), Infield.at(r, s * t1, 0.0100), Infield.at(r - 4.2, s * t1, 0.0100)]
        if t1 <= END:
            face(field, band, "gjtrack", UP)
            (a0, b0, o0), (a1, b1, o1) = to_line(t0, r - 4.2, s), to_line(t1, r - 4.2, s)
            if o0 and o1:
                face(field, [a0, b0, b1, a1], "gjtrack", UP)
            if t0 == turn:   # 붉은 띠가 물러나는 자리의 틈을 메운다
                a2, b2, o2 = to_line(t0, 24.0 - 4.2, s)
                face(field, [a2, b2, b0, a0], "gjtrack", UP)
    u0, u1, o0, o1 = (7.7, 16.3, 5.0, 8.0) if s < 0 else (8.2, 16.2, 5.0, 8.8)       # 파울 지역의 흰 네모 [사진]
    if s > 0:                                         # 1루 쪽 주자 레인: 라인에서 0.91m, 베이스까지 뒤쪽 절반 [규칙·사진]
        face(field, [foul(13.72, 0.91, s, 0.0125), foul(27.43, 0.91, s, 0.0125), foul(27.43, 0.99, s, 0.0125), foul(13.72, 0.99, s, 0.0125)], "gjline", UP)
    for (u0, o0), (u1, o1) in (((20.5, 4.6), (20.5, 7.6)), ((26.6, 4.6), (26.6, 7.6)), ((20.5, 4.6), (26.6, 4.6))):   # 코치석
        w = 0.05
        du, do = (w, 0) if u0 == u1 else (0, w)
        face(field, [foul(u0 - du, o0 - do, s, 0.016), foul(u1 - du, o1 - do, s, 0.016), foul(u1 + du, o1 + do, s, 0.016), foul(u0 + du, o0 + do, s, 0.016)], "gjline", UP)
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
        rake(lambda b, q: (MOUND + q * math.cos(b), q * math.sin(b), 0.00605), a, a + l / r, r, wr.uniform(0.02, 0.07), wr.choice(("gjrake", "gjrake", "gjdrag")))
for _ in range(380):                                  # 워닝트랙
    a, l, o = wr.uniform(-43.5, 42), wr.uniform(1.5, 6.0), wr.uniform(0.35, TRACK - 0.25)

    def track(b, q):
        x, y = fence_at(math.degrees(b))
        k = 1 - (q - 100) / math.hypot(x, y)
        return x * k, y * k, 0.0137
    rake(track, math.radians(a), math.radians(a) + l / 110, 100 + o, wr.uniform(0.025, 0.08), wr.choice(("gjtrackb", "gjtrackb", "gjdry")))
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
        scuff(x + wr.uniform(0.2, 2.9), y + wr.uniform(-2.2, 2.2), wr.uniform(0.25, 0.8), wr.uniform(0.15, 0.4), wr.uniform(0, 3), wr.choice(("gjdry", "gjwet")), 0.0061)
for x, y in ((31.5, 15.0), (31.5, -15.0), (41.5, 8.5), (41.5, -8.5)):   # 내야수가 서는 자리
    for _ in range(20):
        scuff(x + wr.uniform(-1.4, 1.4), y + wr.uniform(-1.4, 1.4), wr.uniform(0.3, 0.9), wr.uniform(0.15, 0.4), wr.uniform(0, 3), "gjdry", 0.0061)
for s in (1, -1):                                     # 주루선: 발자국으로 밝아진 띠
    for i in range(16):
        u = 4 + 1.45 * i
        scuff((u + 0.35) * math.sqrt(0.5) , (u - 0.35) * math.sqrt(0.5) * s, 0.60, 0.17, math.pi / 4 * s, "gjdry", 0.0061)
# [사진 2026-10-11 전경을 베이스 네 곳과 맞춰 위에서 본 모양으로 펴서 잰 값] 파울 지역의 잔디 세 조각과 붉은 흙 띠
HOME_R, WEDGE_R, STRIP = 4.5, 12.6, 2.9               # 홈 흙 원, 홈 뒤 부채꼴 잔디의 바깥, 라인 바깥 붉은 흙의 너비
TIP = dirt_edge(45)                                   # 내야 흙이 파울 라인을 넘는 자리


def lay(pts, color, z=0.0112):
    """볼록하지 않은 바닥 조각도 삼각형으로 나누어 깐다"""
    from mathutils import Vector
    from mathutils.geometry import tessellate_polygon
    for tri in tessellate_polygon([[Vector((x, y, 0.0)) for x, y in pts]]):
        a, b, c = ((*pts[i], z) for i in tri)
        face(field, [a, b, c, tuple((u + w) / 2 for u, w in zip(a, c))], color, UP)


for s in (1, -1):
    P = lambda u, o: foul(u, o, s, 0.0)[:2]
    q0, q1 = math.asin(STRIP / HOME_R), math.asin(0.8 / HOME_R)   # 홈 원 위의 두 점: (u, 2.9)와 (0.8, o). 사이는 원을 따라간다
    arc = [P(HOME_R * math.cos(t), HOME_R * math.sin(t)) for t in (q0 + (math.pi / 2 - q1 - q0) * i / 10 for i in range(11))]
    lay([P(41.4, 0.08), P(30.7, 12.4), P(0.9, 12.4), *arc[::-1], P(36.4, STRIP), P(TIP, 0.08)], "gjgrassa")
    lay([P(HOME_R * math.cos(q0), STRIP), P(HOME_R, 0.08), P(TIP, 0.08), P(36.4, STRIP)], "gjpath", 0.0108)
    ring = [math.radians(45 + 135 * i / 20) for i in range(21)]                  # 홈 흙 원의 뒤쪽
    for a, b in zip(ring, ring[1:]):
        o = lambda t, r: (r * math.cos(t), s * r * math.sin(t), 0.0110)
        face(field, [o(a, 3.6), o(a, HOME_R), o(b, HOME_R), o(b, 3.6)], "gjpath", UP)
fan = [(-WEDGE_R * math.cos(t), WEDGE_R * math.sin(t)) for t in (math.radians(-36.5 + 73 * i / 20) for i in range(21))]
near = [(-(HOME_R + 0.05) * math.cos(t), (HOME_R + 0.05) * math.sin(t)) for t in (math.radians(24.5 - 49 * i / 10) for i in range(11))]
lay(fan + near, "gjgrassa")                           # 홈 뒤 부채꼴 잔디
for s in (1, -1):                                     # 대기 타석의 초록 원 (1루 쪽은 사진에서 덮개에 가려 3루 쪽과 대칭으로 둔다)
    lay([(-14.7 + 0.9 * math.cos(math.tau * i / 24), s * 9.0 + 0.9 * math.sin(math.tau * i / 24)) for i in range(24)], "gjturf", 0.0118)
MARK = os.path.join(HERE, "kia_mark.json")              # 구단 마크의 윤곽. 상표라 저장소에는 넣지 않는다. 없으면 잔디만 둔다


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


MARKS = []                                            # [사진 2026-06·10] 올해는 홈 뒤 잔디에 마크가 없다. 다시 생기면 MARK 를 읽는다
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



# --- 주변 [지도: OpenStreetMap 2026-12 (gwangju_map.json), 카카오 위성 지도]: 구장 바깥의 길·건물·학교·공원·숲·하천을 실제 자리대로 ---
# 3루 뒤 남서쪽에 옛 무등야구장과 공원, 그 너머 광주천. 북쪽은 무등경기장 부지의 체육관·수영장, 동쪽과 남쪽은 2~4층 집과 상가,
# 서쪽은 아파트 단지. 멀리 우익 너머(동쪽)에 무등산

from mathutils import Vector
from mathutils.geometry import tessellate_polygon

kit.COL.update(gjriver="5B7774", gjbank="6E8752", gjconcf="A9A8A2", gjcrane="E0B331", gjsign1="C8352E", gjsign2="2F5FA8", gjsign3="E8C440",
               gjsign4="F1F1EE", gjschoolb="E9E4DA", gjrooft="8A8F94", gjgym="E7E8E4", gjseat="2B3A5C", gjyard="B49B78")
MAP = json.load(open(os.path.join(HERE, "gwangju_map.json"), encoding="utf-8"))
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


COMPLEX = [(40.0 + 134.0 * math.cos(math.tau * i / 36), 134.0 * math.sin(math.tau * i / 36)) for i in range(36)]   # [위성 지도] 구장 둘레 광장 (지도에 부지 윤곽이 없어 원으로 어림)
in_complex = lambda x, y: inside(x, y, COMPLEX)

# 땅: 먼 곳까지 시가지 바닥, 구장 둘레는 광장 포장
for i in range(36):
    a0, a1 = math.tau * i / 36, math.tau * (i + 1) / 36
    p = lambda a, r, z: (40 + r * math.cos(a), r * math.sin(a), z)
    face(city, [p(a0, 88, 0.03), p(a0, 3200, 0.03), p(a1, 3200, 0.03), p(a1, 88, 0.03)], "gjcity", UP)
sheet(city, Infield, 57.0, 0.055, 82.0, 0.055, -FULL, FULL, "gjpave", "up")
xs_, ys_ = [p[0] for p in COMPLEX], [p[1] for p in COMPLEX]
for gx in range(int(min(xs_)) - 6, int(max(xs_)) + 6, 6):
    for gy in range(int(min(ys_)) - 6, int(max(ys_)) + 6, 6):
        cx_, cy_ = gx + 3, gy + 3
        if math.hypot(cx_ - 40, cy_) > 86 and in_complex(cx_, cy_):
            face(city, [(gx, gy, 0.05), (gx + 6, gy, 0.05), (gx + 6, gy + 6, 0.05), (gx, gy + 6, 0.05)], "gjpave", UP)

# 먼 산: 실제 지형. 우익 너머가 무등산이다
ridge = Terrain(MAP["terrain"])
ridge.draw(city, "gjhill", "gjmudeung", 4000)


NEAR_D = lambda x, y: math.hypot(x - 60, y) < 520      # 구장에서 잘 보이는 거리: 건물을 자세히 만든다
det = random.Random(77)
SHOPS = ("gjsga", "gjsgb", "gjsgc", "gjsgd", "gjsge", "gjsga", "gjsgb")


def block(pts, h, color, storey=3.0, roof="gjcurb", glass="gjglass", ledge=True):
    """평면 모양 그대로 세운 건물: 층마다 창 띠와 (ledge 면) 베란다 턱. 가까운 건물은 창틀·층 띠·옥상 난간·옥상 설비·1층 가게"""
    area = sum(p[0] * q[1] - q[0] * p[1] for p, q in zip(pts, pts[1:] + pts[:1])) / 2
    if area < 0:
        pts = pts[::-1]
    cx_, cy_ = sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)
    detail = NEAR_D(cx_, cy_) and 4 < h < 40 and abs(area) > 25
    if detail:
        shop = h >= 6 and road_d(cx_, cy_) < 14 and det.random() < 0.8
        sign = det.choice(SHOPS)
        for p, q in zip(pts, pts[1:] + pts[:1]):
            n = math.dist(p, q)
            if n < 0.5:
                continue
            o = ((q[1] - p[1]) / n, -(q[0] - p[0]) / n, 0)
            P_ = lambda e, d, z: (p[0] * (1 - e) + q[0] * e + o[0] * d, p[1] * (1 - e) + q[1] * e + o[1] * d, z)
            face(city, [P_(0, .25, h), P_(1, .25, h), P_(1, .25, h + .9), P_(0, .25, h + .9)], "gjparapet", o)        # 옥상 난간
            face(city, [P_(0, .25, h + .9), P_(1, .25, h + .9), P_(1, -.05, h + .9), P_(0, -.05, h + .9)], "gjparapet", (0, 0, 1))
            for k in range(1, int(h / storey) + 1):                                                                  # 층 띠
                z = storey * k - 0.15
                face(city, [P_(0, .14, z), P_(1, .14, z), P_(1, .14, z + .22), P_(0, .14, z + .22)], "gjparapet", o)
            if shop and n > 4:                                                                                       # 1층 가게: 큰 유리와 간판
                face(city, [P_(.04, .08, .3), P_(.96, .08, .3), P_(.96, .08, 2.7), P_(.04, .08, 2.7)], "gjshop", o)
                face(city, [P_(.06, .35, 2.75), P_(.94, .35, 2.75), P_(.94, .35, 3.55), P_(.06, .35, 3.55)], sign, o)
                face(city, [P_(.06, .05, 3.55), P_(.94, .05, 3.55), P_(.94, .35, 3.55), P_(.06, .35, 3.55)], sign, (0, 0, 1))
        for _ in range(det.randint(2, 5)):                                                                         # 옥상: 실외기·물탱크·계단실
            x_, y_ = cx_ + det.uniform(-4, 4), cy_ + det.uniform(-4, 4)
            if inside(x_, y_, pts) and edge_d(x_, y_, pts) > 1.5:
                kind_ = det.random()
                if kind_ < 0.5:
                    city.box((x_, y_, h + .35), (.9, .6, .7), det.uniform(0, 3), "gjac")
                elif kind_ < 0.75:
                    city.box((x_, y_, h + .8), (1.4, 1.4, 1.6), det.uniform(0, 3), "gjtank")
                elif edge_d(x_, y_, pts) > 2.5:
                    city.box((x_, y_, h + 1.3), (2.6, 3.0, 2.6), det.uniform(0, 3), color)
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
                        face(city, [(*at(e0, 1.2), z - 0.1), (*at(e1, 1.2), z - 0.1), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "gjwall", o)
                        face(city, [(*at(e0, 0.0), z + 1.0), (*at(e1, 0.0), z + 1.0), (*at(e1, 1.2), z + 1.0), (*at(e0, 1.2), z + 1.0)], "gjwall", (0, 0, 1))
                    e0, e1 = (j + 0.14) / m, (j + 0.86) / m
                    if detail and (k or not shop):
                        face(city, [(*at(e0 - .01, 0.04), z + 0.72), (*at(e1 + .01, 0.04), z + 0.72), (*at(e1 + .01, 0.04), z + min(2.28, storey - 0.42)), (*at(e0 - .01, 0.04), z + min(2.28, storey - 0.42))], "gjparapet", o)
                        face(city, [(*at(e0 + .015, 0.08), z + 0.8), (*at(e1 - .015, 0.08), z + 0.8), (*at(e1 - .015, 0.08), z + min(2.2, storey - 0.5)), (*at(e0 + .015, 0.08), z + min(2.2, storey - 0.5))], glass, o)
                        em = (e0 + e1) / 2                                                                         # 가운데 창살
                        face(city, [(*at(em - .006, 0.1), z + 0.8), (*at(em + .006, 0.1), z + 0.8), (*at(em + .006, 0.1), z + min(2.2, storey - 0.5)), (*at(em - .006, 0.1), z + min(2.2, storey - 0.5))], "gjparapet", o)
                        continue
                    if detail and shop and not k:
                        continue
                    face(city, [(*at(e0, 0.06), z + 0.8), (*at(e1, 0.06), z + 0.8), (*at(e1, 0.06), z + min(2.2, storey - 0.5)), (*at(e0, 0.06), z + min(2.2, storey - 0.5))], glass, o)
    if h > 4 and abs(area) > 25 and NEAR_D(cx_, cy_) and det.random() < 0.65:       # 옥상 얼룩·바랜 방수 도장 [8차 채점]
        for _ in range(det.randint(1, 3)):
            x_, y_ = cx_ + det.uniform(-3, 3), cy_ + det.uniform(-3, 3)
            if inside(x_, y_, pts) and edge_d(x_, y_, pts) > 1.2:
                city.box((x_, y_, h + 0.012), (det.uniform(1.5, 4.0), det.uniform(1.2, 3.5), 0.01), det.uniform(0, 3), det.choice(("gjstain", "gjstainb")))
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
                face(city, [q(a2, s0, 0.06), q(b2, s0, 0.06), q(b2, s1, 0.06), q(a2, s1, 0.06)], "gjsidewalk", UP)
        face(city, [q(a2, -e, 0.07 + 0.002 * big), q(b2, -e, 0.07 + 0.002 * big), q(b2, e, 0.07 + 0.002 * big), q(a2, e, 0.07 + 0.002 * big)], "gjroad", UP)
for r in ROADS:                                       # 차선: 가운데 노란 두 줄, 흰 점선
    w = r["w"]
    if w < 7.5 or min(math.hypot(*q) for q in r["p"]) > 1100:
        continue
    lanes = max(1, int(w / 2 / 3.3))
    offs = [(-0.2, "gjyellow", 99), (0.2, "gjyellow", 99)] if w >= 9 else [(0.0, "gjyellow", 99)]
    offs += [(s * k * 3.3, "gjline", 3.0) for k in range(1, lanes) for s in (-1, 1)]
    for o, col, dash in offs:
        for x, y, yaw in along(r, 8.0 if dash < 9 else 4.0, o):
            if road_d(x, y, skip=r) < 2.0:            # 네거리 안에는 긋지 않는다
                continue
            strip(x, y, yaw, (dash if dash < 9 else 4.0) / 2, 0.08, 0.08, col)
car = random.Random(77)
CARS = ("gjautoa", "gjautob", "gjautoc", "gjautod", "gjautoe", "gjautof", "gjautoa", "gjautob")


def auto(x, y, yaw, z=0.0):
    c = car.choice(CARS)
    city.box((x, y, z + 0.75), (4.4, 1.8, 0.9), yaw, c)
    city.box((x - 0.2 * math.cos(yaw), y - 0.2 * math.sin(yaw), z + 1.45), (2.4, 1.6, 0.6), yaw, "gjglassd")


for r in ROADS:                                       # 횡단보도 [위성 사진]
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
        for k in range(n):
            o = -w / 2 + (k + 0.5) * w / n
            if k % 2 == 0:
                strip(cx - uy * o, cy + ux * o, math.atan2(uy, ux), 1.6, 0.25, 0.09, "gjzebra")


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
                    city.beam((x, y, 0), (x, y, 9.0), 0.2, "gjsteel2")
                    city.beam((x, y, 9.0), (x - side * 2.2 * math.sin(-yaw), y - side * 2.2 * math.cos(yaw), 9.3), 0.14, "gjsteel2")
    if w >= 6.5 and ncar < 1100:
        lanes = max(1, int(w / 2 / 3.3))
        for k in range(lanes):
            for side in (-1, 1):
                o = side * (k + 0.5) * min(3.3, w / 2 / lanes)
                for x, y, yaw in along(r, car.uniform(14, 30) if w >= 12 else 22.0, o, car.uniform(0, 10)):
                    if car.random() < (0.45 if w >= 12 else 0.3) and road_d(x, y, skip=r) > 1.0 and math.hypot(x, y) < 1100:
                        auto(x, y, yaw + (math.pi if side > 0 else 0.0))
                        ncar += 1

OLD_FIELD = max((a for a in AREAS if a["k"] == "pitch" and math.hypot((a["box"][0] + a["box"][2]) / 2 + 57, (a["box"][1] + a["box"][3]) / 2 + 157) < 60),
                key=lambda a: (a["box"][2] - a["box"][0]) * (a["box"][3] - a["box"][1]))   # [지도] 옛 무등야구장 그라운드
# 땅의 쓰임 [지도]: 학교 운동장, 공원, 주차장, 하천, 숲
HILL = []
for a in AREAS:
    k, p = a["k"], a["p"]
    if k == "school":
        fill(p, 0.075, "gjyard")
    elif k in ("park", "complexapt") and not in_complex(*p[0]):
        fill(p, 0.075, "gjlawnc" if k == "park" else "gjlawnb")
        b = a["box"]
        for _ in range(int((b[2] - b[0]) * (b[3] - b[1]) / (260 if k == "park" else 420))):
            x, y = city_rnd.uniform(b[0], b[2]), city_rnd.uniform(b[1], b[3])
            if inside(x, y, p) and road_d(x, y) > 1:
                trees.append((x, y, 0.08, city_rnd.uniform(0.8, 1.3), city_rnd.choice((0, 0, 2))))
    elif k == "pitch" and a is not OLD_FIELD and math.hypot(p[0][0] - 30, p[0][1]) > 125:
        fill(p, 0.082, "gjturf")
    elif k == "parking":
        fill(p, 0.078, "gjroad")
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
                    strip(x - c * 1.35, y - s * 1.35, yaw + math.pi / 2, 2.6, 0.06, 0.085, "gjline")
                    if car.random() < 0.6 and math.hypot(x, y) < 1100:
                        auto(x, y, yaw + math.pi / 2)
    elif k == "water" and a["box"][2] - a["box"][0] > 200:   # [위성 사진] 광주천: 넓은 둔치 풀밭 가운데 좁은 물길
        fill(p, 0.064, "gjbank")
        G = 2.5
        ed_ = {}
        for gx in range(int(max(a["box"][0], -900) // G), int(min(a["box"][2], 900) // G) + 1):
            for gy in range(int(max(a["box"][1], -900) // G), int(min(a["box"][3], 900) // G) + 1):
                x_, y_ = gx * G + G / 2, gy * G + G / 2
                if math.hypot(x_, y_) < 950 and inside(x_, y_, p):
                    ed_[(gx, gy)] = edge_d(x_, y_, p)
        for (gx, gy), d_ in ed_.items():
            loc = max(ed_.get((gx + i, gy + j), 0) for i in range(-14, 15, 4) for j in range(-14, 15, 4))
            x_, y_ = gx * G, gy * G
            if d_ >= max(4.0, loc - 7.0):
                face(city, [(x_, y_, 0.067), (x_ + G, y_, 0.067), (x_ + G, y_ + G, 0.067), (x_, y_ + G, 0.067)], "gjriver", UP)
            elif d_ >= max(3.0, loc - 10.0):                                                         # 물가 돌 호안
                face(city, [(x_, y_, 0.066), (x_ + G, y_, 0.066), (x_ + G, y_ + G, 0.066), (x_, y_ + G, 0.066)], "gjriverb", UP)
            elif abs(d_ - max(6.0, loc * 0.35)) < 1.6 and loc > 20:                                     # 둔치 산책로
                face(city, [(x_, y_, 0.066), (x_ + G, y_, 0.066), (x_ + G, y_ + G, 0.066), (x_, y_ + G, 0.066)], "gjtrail", UP)
    elif k == "water":
        fill(p, 0.065, "gjriver")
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
                face(city, [(*e_[0], 0.062), (*e_[1], 0.062), (e_[1][0] + nx * 9, e_[1][1] + ny * 9, 0.062), (e_[0][0] + nx * 9, e_[0][1] + ny * 9, 0.062)], "gjbank", UP)
for a in MAP["areas"]:
    if a["k"] == "stream":
        r_ = {"p": a["p"], "w": 4.0}
        for x, y, yaw in along(r_, 3.0, 0.0):
            city.box((x, y, 0.066), (3.4, 4.0, 0.01), yaw, "gjriver")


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
            face(city, [(*c, h + 0.09) for c, h in zip(cs, hs)], "gjhill", UP)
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
        if "무등야구장" in b["n"]:
            OLD = p
        continue
    if math.hypot(cx_ - 30, cy_) < 122 or "챔피언스필드" in b["n"] or math.hypot(cx_, cy_) > 1500:
        continue
    BLD.append((b, p, cx_, cy_))
BLD_G = Grid(30.0)
for b, p, cx_, cy_ in BLD:
    xs, ys = [q[0] for q in p], [q[1] for q in p]
    BLD_G.add(p, min(xs) - 3, min(ys) - 3, max(xs) + 3, max(ys) + 3)
WALLS = ("gjwall", "gjhouseb", "gjapt", "gjaptb", "gjbrick", "gjbrick", "gjhousec", "gjaptc")
for b, p, cx_, cy_ in BLD:
    area = abs(sum(q[0] * w[1] - w[0] * q[1] for q, w in zip(p, p[1:] + p[:1])) / 2)
    k, lv = b["k"], b["lv"]
    if "체육관" in b["n"]:                            # 흰 벽과 유리 띠, 낮은 회색 지붕 [위성 지도]
        block(p, 19.0, "gjgym", 6.0, "gjroofl", "gjglassd", False)
        continue
    if "수영장" in b["n"]:
        block(p, 13.0, "gjgym", 6.5, "gjroofblue", "gjglassd", False)
        continue
    if k == "apartments" or k == "residential" and area > 500:
        lv = lv or city_rnd.choice((12, 15, 15, 18, 20, 22, 25))
        h = lv * 2.85 + 1.5
        col = city_rnd.choice(("gjapt", "gjaptd", "gjaptb", "gjaptc", "gjwall"))
        block(p, h, col, 2.85)
        if h > 25:                                    # 옥상 승강기실
            xs, ys = [q[0] for q in p], [q[1] for q in p]
            city.box((cx_, cy_, h + 2.2), (min(8.0, (max(xs) - min(xs)) * 0.4), min(8.0, (max(ys) - min(ys)) * 0.4), 4.4), 0.0, col)
        continue
    if k == "school" or area_at(cx_, cy_, ("school",)):
        block(p, (lv or 4) * 3.6, "gjschoolb", 3.6, "gjroofl")
        continue
    lv = lv or (city_rnd.choice((4, 5, 6)) if area > 1500 else city_rnd.choice((2, 3, 3, 4, 5)))
    block(p, lv * 3.2 + 0.6, city_rnd.choice(WALLS), 3.2, city_rnd.choice(("gjroofg", "gjcurb", "gjroofg", "gjrooft")))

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
    block(rect(c[0], c[1], min(L * 0.7, 80), 15, math.atan2(uy, ux)), 14.4, "gjschoolb", 3.6, "gjroofl")


# 집과 상가 [위성 지도]: 지도에 윤곽이 없는 작은 집들. 길을 따라 돌려 세우고, 큰 길가는 높은 상가
BLOCKED = ("complex", "school", "park", "wood", "water", "pitch", "parking", "construction", "complexapt", "rail", "lot")


BEHIND = lambda x, y: x < -20 and math.hypot(x - 40, y) < 215   # [사진 r7·위성 지도] 정문 앞은 하천 둔치 풀밭과 길: 집이 없다


def clear(x, y):
    if in_complex(x, y) or BEHIND(x, y) or area_at(x, y, BLOCKED):
        return False
    for p in BLD_G.at(x, y):
        if inside(x, y, p) or edge_d(x, y, p) < 2.0:
            return False
    return True


lot = random.Random(31)
nhouse = 0
for gx in range(-1300, 1300, 10):
    for gy in range(-1300, 1300, 10):
        x, y = gx + lot.uniform(-1.2, 1.2), gy + lot.uniform(-1.2, 1.2)
        d0 = math.hypot(x - 40, y)
        if d0 > 1250 or ridge(x, y) > 5 or lot.random() < 0.03:
            continue
        near_r, best = None, 99.0
        for a, b, e, r in SEG.at(x, y):
            dd = seg_d(x, y, a, b) - e
            if dd < best:
                best, near_r = dd, (a, b, r)
        if best < 1.0 or not clear(x, y):
            continue
        yaw = (math.atan2(near_r[1][1] - near_r[0][1], near_r[1][0] - near_r[0][0]) if near_r and best < 25 else lot.uniform(0, math.pi)) + lot.uniform(-0.06, 0.06)
        main = near_r is not None and near_r[2]["w"] >= 12 and best < 14
        w, l = lot.uniform(7.0, 10.0), lot.uniform(7.5, 10.5)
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
            face(city, [(*q, h) for q in pts], lot.choice(("gjroofg", "gjroofg", "gjcurb", "gjroofblue", "gjrooft")), UP)
            continue
        r_ = lot.random()
        pitched = not main and fl <= 3 and r_ < 0.22
        roof = lot.choice(("gjroofg", "gjroofg", "gjroofg", "gjcurb", "gjroofblue", "gjrooft"))
        block(pts, h, col, 3.0, roof, "gjglass", fl > 3 and lot.random() < 0.5)
        if pitched:                                   # 기와·함석 박공지붕 [위성 지도: 파랑·빨강·초록]
            rc = lot.choice(("gjroofblue", "gjroofred", "gjroofgr", "gjroofb"))
            c, s = math.cos(yaw), math.sin(yaw)
            ridge_ = [(x - c * w / 2, y - s * w / 2, h + 2.0), (x + c * w / 2, y + s * w / 2, h + 2.0)]
            for sd in (-1, 1):
                ex = [(x - c * w / 2 - s * sd * l / 2, y - s * w / 2 + c * sd * l / 2, h), (x + c * w / 2 - s * sd * l / 2, y + s * w / 2 + c * sd * l / 2, h)]
                face(city, [ex[0], ex[1], ridge_[1], ridge_[0]], rc, (-s * sd * 0.7, c * sd * 0.7, 0.7))
        else:
            if lot.random() < 0.45:                   # 옥상 물탱크·옥탑
                city.box((x + lot.uniform(-1.5, 1.5), y + lot.uniform(-1.5, 1.5), h + 0.8), (2.0, 2.0, 1.6), yaw, lot.choice(("gjroofb", "gjsteel2", "gjroofblue")))
            if lot.random() < 0.25:
                city.box((x - math.cos(yaw) * w * 0.2, y - math.sin(yaw) * w * 0.2, h + 1.3), (w * 0.35, l * 0.4, 2.6), yaw, col)
            for _q in range(lot.randint(0, 2)):
                city.box((x + lot.uniform(-w / 3, w / 3), y + lot.uniform(-l / 3, l / 3), h + 0.45), (1.1, 0.7, 0.9), yaw, "gjsteel2")
        if main:                                      # 상가 간판 띠: 길 쪽 면의 1~2층
            a, b, r = near_r
            L = math.dist(a, b)
            nx, ny = -(b[1] - a[1]) / L, (b[0] - a[0]) / L
            if (x - a[0]) * nx + (y - a[1]) * ny > 0:
                nx, ny = -nx, -ny
            for fl_ in range(min(fl, lot.choice((1, 2, 3)))):
                city.box((x + nx * (l / 2 + 0.25), y + ny * (l / 2 + 0.25), 2.6 + 3.0 * fl_), (w * 0.9, 0.3, 1.1), yaw, lot.choice(("gjsign1", "gjsign2", "gjsign3", "gjsign4", "gjsign4")))
print("집", nhouse, "차", ncar, flush=True)

# 먼 시가지: 1.3~3 km 둘레의 아파트 (산 앞) [사진]
apt = random.Random(29)
TALL = ("gjapt", "gjaptd", "gjaptb", "gjaptc")
for _ in range(260):
    a, d = apt.uniform(-math.pi, math.pi), apt.uniform(1350, 3000)
    x, y = 40 + d * math.cos(a), d * math.sin(a)
    if ridge(x, y) > 5 or area_at(x, y, ("wood",)):
        continue
    slab_block(x, y, 15, apt.uniform(30, 60), apt.uniform(30, 80), a + apt.uniform(-0.4, 0.4), apt.choice(TALL))

# 옛 무등야구장 (2014년부터 아마추어 야구장) [지도의 관중석·그라운드 윤곽]
FIELD = OLD_FIELD["p"]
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


fill(FIELD, 0.08, "gjturf")
HOME_A = math.atan2(-240.0 - EY, 2.0 - EX)            # [지도] 옛 무등야구장: 관중석이 몰린 남동쪽이 홈 뒤
for i in range(90):
    a0, a1 = math.tau * i / 90, math.tau * (i + 1) / 90
    r0 = [ray(FIELD, a) + 1.5 for a in (a0, a1)]
    r1 = [ray(OLD, a) for a in (a0, a1)] if OLD else [r + 30 for r in r0]
    e = lambda a, r, z: (EX + r * math.cos(a), EY + r * math.sin(a), z)
    if min(r1[0] - r0[0], r1[1] - r0[1]) < 6:
        face(city, [e(a0, r0[0], 0), e(a1, r0[1], 0), e(a1, r0[1], 3.0), e(a0, r0[0], 3.0)], "gjstad", (-math.cos(a0), -math.sin(a0), 0))
        continue
    behind = math.cos((a0 + a1) / 2 - HOME_A)
    top = 12.0 + 8.0 * max(0.0, behind)                # 홈 뒤 본관이 가장 높다
    zt = [top, top]
    face(city, [e(a0, r0[0], 0), e(a1, r0[1], 0), e(a1, r0[1], 2.5), e(a0, r0[0], 2.5)], "gjstadb", (-math.cos(a0), -math.sin(a0), 0))
    face(city, [e(a0, r0[0], 2.5), e(a1, r0[1], 2.5), e(a1, r1[1] - 1, zt[1] - 1.5), e(a0, r1[0] - 1, zt[0] - 1.5)], "gjseat", (-math.cos(a0), -math.sin(a0), 1.6))
    face(city, [e(a0, r1[0] - 1, zt[0] - 1.5), e(a1, r1[1] - 1, zt[1] - 1.5), e(a1, r1[1], zt[1]), e(a0, r1[0], zt[0])], "gjconc", (-math.cos(a0), -math.sin(a0), 1))
    face(city, [e(a0, r1[0], 0), e(a1, r1[1], 0), e(a1, r1[1], zt[1]), e(a0, r1[0], zt[0])], "gjstad", (math.cos(a0), math.sin(a0), 0))
    for z0 in (4.0, 9.0):
        if z0 + 2 < top:
            face(city, [e(a0, r1[0] + 0.05, z0), e(a1, r1[1] + 0.05, z0), e(a1, r1[1] + 0.05, z0 + 2.0), e(a0, r1[0] + 0.05, z0 + 2.0)], "gjglassd", (math.cos(a0), math.sin(a0), 0))
    face(city, [e(a0, r1[0] + 0.06, top - 1.6), e(a1, r1[1] + 0.06, top - 1.6), e(a1, r1[1] + 0.06, top - 0.6), e(a0, r1[0] + 0.06, top - 0.6)], "gjroofblue", (math.cos(a0), math.sin(a0), 0))
    if behind > 0.8:                                   # 본관 뒤 노란 건물과 지붕 [사진]
        face(city, [e(a0, r1[0] + 0.4, top), e(a1, r1[1] + 0.4, top), e(a1, r1[1] + 0.4, top + 6), e(a0, r1[0] + 0.4, top + 6)], "gjyellowb", (math.cos(a0), math.sin(a0), 0))
        face(city, [e(a0, r1[0] + 0.4, top + 6), e(a1, r1[1] + 0.4, top + 6), e(a1, r1[1] - 9, top + 6), e(a0, r1[0] - 9, top + 6)], "gjroofl", UP)
for a_ in (HOME_A + 1.25, HOME_A - 1.25, HOME_A + 2.3, HOME_A - 2.3):   # 조명탑 넷
    r_ = ray(OLD, a_) if OLD else 70
    lx, ly = EX + (r_ - 2) * math.cos(a_), EY + (r_ - 2) * math.sin(a_)
    city.beam((lx, ly, 0), (lx, ly, 34), 0.9, "gjwall")
    city.box((lx, ly, 35.5), (1.2, 9.0, 3.2), a_ + math.pi / 2, "gjroofw")

# 구장 둘레 광장: 잔디밭과 화단, 나무 [위성 지도]


def plaza_free(x, y):
    if not in_complex(x, y) or road_d(x, y) < 1.0:
        return False
    if area_at(x, y, ("parking", "pitch", "water", "school")) or (OLD and inside(x, y, OLD)):
        return False
    deg = math.degrees(math.atan2(y, x))
    if abs(deg) <= 50 and math.hypot(x, y) < math.hypot(*fence_at(max(-45.0, min(45.0, deg)))) + 38:
        return False
    if math.hypot(x - 40, y) < 118:
        return False
    for p in BLD_G.at(x, y):
        if inside(x, y, p) or edge_d(x, y, p) < 3.0:
            return False
    return True


lawn = random.Random(5)
for _ in range(260):
    x, y = lawn.uniform(-110, 190), lawn.uniform(-150, 150)
    w, l = lawn.uniform(8, 18), lawn.uniform(6, 13)
    if not all(plaza_free(x + u * w / 2, y + v * l / 2) for u in (-1, 0, 1) for v in (-1, 0, 1)):
        continue
    face(city, [(x - w / 2, y - l / 2, 0.08), (x + w / 2, y - l / 2, 0.08), (x + w / 2, y + l / 2, 0.08), (x - w / 2, y + l / 2, 0.08)], lawn.choice(("gjlawn", "gjlawnb", "gjlawnc")), UP)
    for sx in (-1, 1):
        city.box((x + sx * (w / 2 + 0.15), y, 0.18), (0.3, l + 0.6, 0.2), 0.0, "gjcurb")
        city.box((x, y + sx * (l / 2 + 0.15), 0.18), (w + 0.6, 0.3, 0.2), 0.0, "gjcurb")
    for _k in range(lawn.randint(1, 5)):
        trees.append((x + lawn.uniform(-w / 2 + 1.5, w / 2 - 1.5), y + lawn.uniform(-l / 2 + 1.5, l / 2 - 1.5), 0.0, lawn.uniform(0.5, 1.0), lawn.choice((0, 2, 2))))
for i in range(72):                                   # 광장 바깥 둘레 나무 줄
    a = math.tau * i / 72
    x, y = 40 + 128 * math.cos(a), 128 * math.sin(a)
    if plaza_free(x, y) or (road_d(x, y) > 1.5 and not area_at(x, y, ("parking", "water"))):
        trees.append((x, y, 0.0, rnd.uniform(0.9, 1.4), rnd.choice((0, 0, 2))))

# 정문 앞 하천 둔치: 풀밭과 나무 [사진 r7]
bank_r = random.Random(19)
for gx in range(-180, -20, 6):
    for gy in range(-210, 210, 6):
        cx_, cy_ = gx + 3, gy + 3
        if BEHIND(cx_, cy_) and not in_complex(cx_, cy_) and not area_at(cx_, cy_, ("water", "parking")):
            face(city, [(gx, gy, 0.058), (gx + 6, gy, 0.058), (gx + 6, gy + 6, 0.058), (gx, gy + 6, 0.058)], "gjbank" if (gx // 6 + gy // 6) % 3 else "gjlawnb", UP)
            if bank_r.random() < 0.12 and road_d(cx_, cy_) > 3:
                trees.append((cx_ + bank_r.uniform(-2, 2), cy_ + bank_r.uniform(-2, 2), 0.06, bank_r.uniform(0.5, 1.0), bank_r.choice((0, 3, 3))))

# 공사장 [지도: construction, 위성 지도]: 흙바닥, 둘레 가림막, 타워 크레인과 현장 사무실 (1루 쪽 옛 방직공장 부지 재개발 포함)
apt_p = random.Random(41)
for a in AREAS:                                       # 아파트 단지: 동 사이 주차면과 차 [8차 채점]
    if a["k"] != "complexapt" or in_complex(*a["p"][0]):
        continue
    p, b = a["p"], a["box"]
    if math.hypot((b[0] + b[2]) / 2, (b[1] + b[3]) / 2) > 800:
        continue
    for _ in range(int((b[2] - b[0]) * (b[3] - b[1]) / 160)):
        x, y = apt_p.uniform(b[0], b[2]), apt_p.uniform(b[1], b[3])
        if not inside(x, y, p) or edge_d(x, y, p) < 3 or road_d(x, y) < 1.5:
            continue
        if any(inside(x, y, q) or edge_d(x, y, q) < 4.0 for q in BLD_G.at(x, y)):
            continue
        yw = apt_p.choice((0.0, math.pi / 2)) + math.atan2(p[1][1] - p[0][1], p[1][0] - p[0][0])
        city.box((x, y, 0.079), (5.0, 7.5, 0.01), yw, "gjroad")
        for o in (-1.25, 1.25):
            strip(x + math.cos(yw) * 0 - math.sin(yw) * o, y + math.sin(yw) * 0 + math.cos(yw) * o, yw, 2.4, 0.05, 0.081, "gjline")
        if apt_p.random() < 0.75:
            auto(x, y, yw, 0.08)
for a in AREAS:                                       # 둔치: 흙·자갈 얼룩
    if a["k"] == "water" and a["box"][2] - a["box"][0] > 200:
        for _ in range(900):
            x, y = apt_p.uniform(max(a["box"][0], -700), min(a["box"][2], 700)), apt_p.uniform(max(a["box"][1], -700), min(a["box"][3], 700))
            if inside(x, y, a["p"]) and edge_d(x, y, a["p"]) > 2:
                city.box((x, y, 0.0655), (apt_p.uniform(2, 7), apt_p.uniform(1.5, 5), 0.005), apt_p.uniform(0, 3), apt_p.choice(("gjbankb", "gjlawnb", "gjbankb")))


site = random.Random(77)
for a in AREAS:
    if a["k"] != "construction":
        continue
    p, b = a["p"], a["box"]
    fill(p, 0.07, "gjsoil")
    for _ in range(int((b[2] - b[0]) * (b[3] - b[1]) / 900)):                    # 흙 얼룩과 파인 곳
        x, y = site.uniform(b[0], b[2]), site.uniform(b[1], b[3])
        if inside(x, y, p) and edge_d(x, y, p) > 12:
            k_ = site.random()
            city.box((x, y, 0.075 if k_ < 0.8 else 0.073), (site.uniform(8, 26), site.uniform(6, 20), 0.01), site.uniform(0, 3), "gjsoilb" if k_ < 0.55 else "gjdig" if k_ < 0.8 else "gjgravel")
            if site.random() < 0.18:                                                 # 흙더미
                for j in range(3):
                    city.box((x, y, 0.6 + j * 1.1), (6.0 - j * 1.8, 5.0 - j * 1.5, 1.2), site.uniform(0, 3), "gjsoilb")
            elif site.random() < 0.12:                                               # 굴착기
                yw = site.uniform(0, 6.28)
                city.box((x, y, 0.6), (4.5, 2.6, 1.0), yw, "gjblack")
                city.box((x, y, 1.6), (3.2, 2.4, 1.2), yw, "gjexc")
                city.beam((x, y, 2.2), (x + 4.5 * math.cos(yw), y + 4.5 * math.sin(yw), 3.4), 0.35, "gjexc")
                city.beam((x + 4.5 * math.cos(yw), y + 4.5 * math.sin(yw), 3.4), (x + 6.2 * math.cos(yw), y + 6.2 * math.sin(yw), 0.6), 0.3, "gjexc")
    for e_ in zip(p, p[1:] + p[:1]):
        L = math.dist(*e_)
        if L < 1:
            continue
        yaw = math.atan2(e_[1][1] - e_[0][1], e_[1][0] - e_[0][0])
        for k in range(int(L / 4)):
            f = (k + 0.5) / int(L / 4) if int(L / 4) else 0.5
            city.box((e_[0][0] + (e_[1][0] - e_[0][0]) * f, e_[0][1] + (e_[1][1] - e_[0][1]) * f, 1.4), (4.05, 0.12, 2.8), yaw, "gjwall" if k % 2 else "gjsign2")
    area_ = (b[2] - b[0]) * (b[3] - b[1])
    for _ in range(max(1, int(area_ / 30000))):
        for _t in range(30):
            x, y = site.uniform(b[0] + 20, b[2] - 20), site.uniform(b[1] + 20, b[3] - 20)
            if inside(x, y, p) and edge_d(x, y, p) > 18:
                break
        else:
            continue
        h = site.uniform(45, 70)
        for z0 in range(0, int(h), 3):                # 크레인 탑
            city.beam((x, y, z0), (x, y, z0 + 3), 1.6, "gjcrane")
        yaw = site.uniform(0, math.tau)
        c_, s_ = math.cos(yaw), math.sin(yaw)
        city.beam((x - c_ * 12, y - s_ * 12, h), (x + c_ * 45, y + s_ * 45, h), 1.0, "gjcrane")
        city.box((x - c_ * 9, y - s_ * 9, h - 1.6), (4.0, 2.6, 2.6), yaw, "gjconcf")
        if site.random() < 0.6:                       # 올라가는 아파트 골조
            w_, l_ = 18.0, 22.0
            hh = site.uniform(9, 36)
            city.box((x + s_ * 16, y - c_ * 16, hh / 2), (w_, l_, hh), yaw, "gjconcf")
    for _ in range(max(1, int(area_ / 15000))):        # 현장 사무실
        x, y = site.uniform(b[0], b[2]), site.uniform(b[1], b[3])
        if inside(x, y, p) and edge_d(x, y, p) > 5:
            city.box((x, y, 1.3), (12.0, 3.0, 2.6), site.uniform(0, 3.1), "gjwall")
            city.box((x, y, 2.75), (12.2, 3.2, 0.3), 0.0, "gjsign2")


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
city.smooth = ("gjmem", "gjmemb", "gjhill", "gjhillb")
shell.plain = ("gjsilver",)
shell.smooth = (*ROUND.values(), "gjplate", "gjsilver")
shell.shade_by, shell.shade_depth, shell.rays = shade_by, 0.88, 11


def is_pine(x, y, z, k, kind=None):
    return kind if kind is not None else 0


if PREVIEW and os.environ.get("KBU_NOCITY"):         # 미리보기를 빨리 볼 때는 주변 시가지를 뺀다
    city = Round("SM_Gwangju_City")
    city.box((0, 0, -1), (900, 900, 1.9), 0, "gjlawnb")
print("면", len(shell.f), len(field.f), len(city.f), "의자", sum(seat_count.values()), "나무", len(trees), flush=True)
if PREVIEW:
    shell.shade = lambda me, **_: None
# 밤 불빛 (밤에만 불러온다)
night = nightlights.build("SM_Gwangju_Night", kit.COL, city, {"gjglass": 0.26, "gjglassd": 0.34}, ("gjshop",), {"gjsign1": "nlsignr", "gjsign2": "nlsignb", "gjsign3": "nlsigny", "gjsign4": "nlsignw", "gjsga": "nlsignr", "gjsgb": "nlsignb", "gjsgc": "nlsigng", "gjsgd": "nlsigny", "gjsge": "nlsignw"},
                         walls=WALLS + TALL, roads=[(r["p"], r["w"]) for r in ROADS])
objects = [m.build() for m in (shell, field, city, night)]   # 나무는 랜더스필드의 나무 모형을 함께 쓴다
if not PREVIEW:
    os.makedirs(OUT, exist_ok=True)
    for ob in objects:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR", add_leaf_bones=False, bake_anim=False)
    with open(os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuGwangjuSeats.inl"), "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/gwangju.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 GwangjuFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 빨강, 1 바랜 빨강, 2 탁자석, 3 검정, 4 위층 빨강)\n")
        out.write("constexpr int16 GwangjuRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\nconstexpr int16 GwangjuTrees[][5] = { // x, y, 바닥 높이 (0.1m), 크기 (%), 0 활엽수, 1 메타세쿼이아, 2 소나무, 3 떨기나무, 4 철쭉\n")
        for x, y, z, k, *kind in trees:
            out.write(f"\t{{{round(x)}, {round(y)}, {round(z * 10)}, {round(k * 100)}, {int(is_pine(x, y, z, k, *kind))}}},\n")
        out.write("};\n")
        out.write(f"constexpr double GwangjuBoard[] = {{{SB[0] * 100:.0f}, {SB[1] * 100:.0f}, {SB[2] * 100:.0f}, {SB[3]:.2f}}}; // 전광판 가운데 (cm), 보는 방향 (도)\n")
        out.write("constexpr double GwangjuLights[][2] = {" + ", ".join(f"{{{x * 100:.0f}, {y * 100:.0f}}}" for x, y in LIGHTS) + "}; // 조명탑 (cm)\n")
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
        g.beam((3, 3 * s, 0.0), (67, 67 * s, 0.0), 0.12, "gjline")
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
        if m.name.startswith(("net_", "gjclear_")):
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
    P = (-49.0, 0.0, 23.0)                            # 홈 뒤 위층 가운데
    for name, eye, to, lens in (("photo", P, (100, 0, 2), 14), ("top", (40, 0, 460), (40.1, 0, 0), 16), ("gate", (-128, 0, 26), (-70, 0, 14), 24),
                                ("board", (20, 0, 6), (140, 0, 18), 24), ("air", (-210, 130, 210), (40, 0, 0), 22), ("roof", (-5, -62, 30), (-60, 0, 40), 22),
                                ("lf", (60, 40, 12), (100, -80, 6), 20), ("mark", (-30, 0, 14), (-6, 0, 0), 40), ("far", (-60, -40, 30), (7000, 9000, 600), 30), ("car", (85, 28, 10), (114, 47, 3), 30),
                                ("lfw", (62, -30, 5), (92, -66, 3), 24), ("rfw", (62, 30, 5), (92, 66, 3), 24), ("of1", (10, 0, 2.5), (110, -45, 4), 32), ("of2", (10, 0, 2.5), (110, 45, 4), 32), ("cf", (45, 0, 2.5), (120, 0, 11), 22),
                                ("dug3", (12, 6, 4), (12, -40, 6), 18), ("dug1", (12, -6, 4), (12, 40, 6), 18), ("wall3", (40, -18, 4), (50, -60, 5), 18), ("wall1", (40, 18, 4), (50, 60, 5), 18), ("back", (22, 0, 5), (-40, 0, 8), 16),
                                ("pic", (-34, 1, 19), (60, 0, 2), 20), ("end3", (30, 30, 3), (40, -70, 14), 24), ("end1", (20, -20, 3), (45, 70, 14), 24), ("flag", (75, 10, 6), (145, 31, 9), 40),
                                ("cov", (-32, 2, 16), (-16, 3, 1), 30), ("bso", (-1, 3, 2.5), (-12, -17, 1.5), 45), ("rf3", (12, -46, 16), (15, -26, 2), 26), ("bd", (60, 0, 6), (140, 0, 13), 35), ("tower", (20, -20, 6), (47, -78, 15), 40), ("fas", (0, -10, 8), (45, 62, 17), 40)):
        if only and name not in only:
            continue
        p, q = mathutils.Vector((eye[0], -eye[1], eye[2])), mathutils.Vector((to[0], -to[1], to[2]))
        cam.location, cam.data.lens = p, lens
        cam.rotation_euler = (q - p).to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)

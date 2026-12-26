"""사직야구장 모형 생성. 근거와 추정값 구분은 docs/23_SAJIK_STADIUM.md.

  blender -b --factory-startup --python tools/stadium/sajik.py -- <저장소> <출력 폴더> [미리보기 폴더]

좌표: 홈플레이트 원점, +x 중견수 쪽, +y 1루 쪽, +z 위 (m). 외야 담장은 데이터 팩의 펜스 값을 그대로 따른다.
근거 표시: [지도] OpenStreetMap 윤곽, [사진] 홈 뒤 관중석과 외야 위 항공 사진에서 잰 값, [어림] 확인하지 못한 값
"""
import bisect
import json
import math
import os
import random
import sys

import bpy

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cars as carkit  # noqa: E402
import kit  # noqa: E402
from kit import Mesh  # noqa: E402

REPO, OUT, *REST = sys.argv[sys.argv.index("--") + 1:]
PREVIEW = REST[0] if REST else None
HERE = os.path.dirname(os.path.abspath(__file__))

# 잠실에 없는 색은 이름에 saj 를 붙인다 (같은 이름의 재질은 구장끼리 함께 쓴다)
kit.COL.update(concrete="8C9092", white="D9DCDD", dark="1B1E22", steel="C4C8CA", black="0C0E11", net="20242A", rail="22282E", step="6F7476", stripe="C9A93A",
               exit="1E7A4A", bench="8A5F41", tabletop="C9C5BA", dirt="AE7C58", turf="35603C", lamp="F4F3E6", yellow="E0A91C", road="6A6C6C", paving="7F7E7C",
               window="66737F", tower="B9BEC2", glasswall="6C8296", lawn="4E6B36",
               sajaisle="C2C6C5", sajplush="3A4258", sajstage="E4E5E1", sajtable="A0142A", sajboard="C8302F", sajdirt="523A31", sajgrassl="374F2E", sajgrassr="374F2E", sajpad="24453E", sajgreen="2A604A", sajtrack="6E2826", sajwall="C9C6BD", sajnavy="14294F", sajred="C0272D", sajrubber="2B2E30",
               sajrim="E6E6E2", sajpool="2C5386", sajgym="6E7785", sajgymroof="5C7089", sajshell="ECEDEA", sajdeck="A88F82", sajasphalt="55585B",
               sajwood="2E3D26", sajfar="2B3B2C", sajcity="8B8D8A", sajclay="A8744A", sajapt="A9A8A2", sajaptb="9CA3A9", sajaptc="AFA89C",
               sajrooftop="4C8A70", sajroofgray="9A9C9B", sajbrick="A5705A", sajglass="39536E",
               sajblue="2456A6", sajwoodbrown="5E4436", sajcreamwall="E3DCC4", sajtarp="1C6655", sajlime="A9C77A", sajsoffit="B9BCB6", sajsoffit2="8F938F", sajfin="C6C9C7", sajcream="D8CDB0", sajstone="A6A49E", sajsky="7FB2D9", sajbronze="5B4A36", sajbrickpave="72736F", sajconc="7B8386", sajstep="4E5558", sajturf="46614B", sajcedar="2C4730", sajtan="BCA68A", sajdug="66727C", sajworn="4C5A30", sajgap="85796A", sajframe="343B40", sajclock="F0924A", sajlogo="C8102E", sajwarn="5B3D30", sajseam="444C57", sajlamp="8A9093", sajcore="97948C",
               sajgold="B7964A", sajads="8A8A8A", sajpaint="E8E8E2", sajkhaki="625F4E", sajnight="161D2B", sajroom="CFC6B0", sajsign="B4243A", sajpine="C89A5E", sajplate="7A1E3C", sajplaterim="4A5670", sajmint="58AFA0", sajorange="D8432F", sajviolet="4A46B0", sajmaroon="3A2226", sajtruss="8E989D", sajtower="B9C0C1", sajbeacon="FF2A1E",
               sajwina="66737F", sajwinb="66737F", sajwinc="66737F", sajedge="A9A8A2", sajcrown="9A9C9B", sajsodium="E9D9B4", sajneonr="B8322C", sajneonw="E8E8E4", sajneonb="2C5FB0", sajneong="2F8A5C", sajhead="F1F0E8", sajtail="8E1C1A")

pack = json.load(open(os.path.join(REPO, "data/packs/kbo_2026/stadiums.json"), encoding="utf-8"))["stadiums"]
park = next(s for s in pack if s["id"] == "kbo:stadium_sajik")
FENCE = [(f["angleDeg"], f["distanceCm"] / 100) for f in park["fence"]]
WALL_H = max(f["heightCm"] for f in park["fence"]) / 100
MAP = json.load(open(os.path.join(HERE, "sajik_map.json"), encoding="utf-8"))

# --- 구장 윤곽 ---
CX = 40.0                                                             # 각도를 재는 중심 (홈에서)
OUTLINE = [(-64.8, -1.1), (-63.1, 22.6), (-54.2, 44.2), (-42.4, 58.8), (-33.4, 67.0), (-21.0, 74.6), (-2.7, 83.3), (21.2, 90.2), (39.5, 92.5), (53.3, 92.1),
           (73.8, 89.5), (90.5, 83.3), (106.8, 73.0), (117.6, 61.9), (128.3, 47.3), (136.0, 31.1), (140.0, 15.7), (140.8, 3.9), (139.8, -11.9), (134.7, -29.7),
           (128.1, -43.2), (114.2, -61.6), (99.8, -73.2), (82.4, -82.7), (64.5, -87.2), (45.2, -88.9), (26.2, -86.4), (7.3, -81.6), (-12.6, -73.4), (-31.1, -62.4),
           (-48.6, -45.4), (-59.7, -24.8)]                            # [지도] 건물 윤곽
# 내야 관중석은 2026-08-06 폭염 취소일에 위에서 찍은 빈 관중석 사진(부산일보)을 좌표로 풀어 쟀다. 카메라는 베이스 여섯 점으로 풀었고 오차는 0.4픽셀, 1루와 3루의 평균을 쓴다
DUG0, DUG1 = (-7.9, 21.2), (9.0, 29.2)                                # 더그아웃 앞선의 두 끝
PEN0, PEN1 = (14.0, 31.6), (38.6, 45.4)                               # 불펜 앞벽의 두 끝
FOUL_WALL = [(56.0, 61.5), (41.2, 53.0), PEN1, PEN0, DUG1, DUG0, (-8.7, 19.3), (-13.5, 6.3), (-18.0, 5.2), (-18.0, 0.0)]   # 파울 지역 담장
BACK = [(56.0, 61.5), (47.0, 55.8), (40.4, 52.6), (32.2, 47.8), (21.6, 41.4), (12.4, 35.2), (5.0, 33.4), (-10.0, 26.6), (-14.0, 20.0)]   # 더그아웃·불펜의 뒷벽
FRONT_T = [(66.5, 74.9), (75, 64.5), (84, 57.3), (88.5, 55.0), (94, 52.4), (100, 50.8), (104, 50.0), (114, 48.4), (122, 47.1), (131, 47.2), (143, 50.4), (149, 54.4), (153, 59.4), (180, 60.5)]   # 관중석 앞줄
RING_T = [(66.5, 79.0), (73, 76.0), (80, 73.0), (88, 70.5), (92, 69.4), (98, 67.6), (104, 66.0), (110, 64.5), (116, 62.9), (123, 61.5), (130, 60.4), (138, 59.4), (145, 59.2), (152, 60.0), (160, 60.8), (180, 60.9)]   # 낮은 통로. 홈 뒤에서는 관중석 첫 줄
LOW_PITCH = 0.79                                                      # 아래 관중석 한 줄의 깊이
LOW_RISE = 0.225                                                       # 아래 관중석 한 줄의 단차: 실제로도 매우 완만하다 [자료]
PITCH = 0.78                                                          # 한 줄의 깊이
TOP = 0.9                                                             # 맨 윗줄과 바깥 테두리 사이
T0 = 66.5                                                             # 외야석과 내야석이 갈리는 각도 (폴대 뒤)


def lerp(table, x):
    xs = [p[0] for p in table]
    i = bisect.bisect_right(xs, x)
    if i == 0:
        return table[0][1]
    if i == len(xs):
        return table[-1][1]
    (a, p), (b, q) = table[i - 1], table[i]
    return p + (q - p) * (x - a) / (b - a)


def fence_at(deg, off=0.0):
    r = lerp(FENCE, deg) + off
    return r * math.cos(math.radians(deg)), r * math.sin(math.radians(deg))


def polar(points):
    return sorted((math.degrees(math.atan2(y, x - CX)) % 360, math.hypot(x - CX, y)) for x, y in points)


def ray(poly, deg):
    """중심에서 deg 방향으로 본 닫힌 선까지의 거리"""
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    best = 0.0
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        dx, dy, ox, oy = x1 - x0, y1 - y0, x0 - CX, y0
        det = dx * s - dy * c
        if abs(det) < 1e-9:
            continue
        r, u = (dx * oy - dy * ox) / det, (c * oy - s * ox) / det
        if -1e-6 <= u <= 1 + 1e-6 and r > best:
            best = r
    return best


mirror = lambda half: half + [(x, -y) for x, y in half[::-1] if y > 0]
outfield = [fence_at(-45 + 90 * i / 96) for i in range(97)]
N = 720                                                               # 반 도마다 잰 표
rim_raw = [(x, y - 1.8) for x, y in OUTLINE]                         # 지도 윤곽의 가운데를 홈~중견수 선에 맞춘다 (홈을 항공사진 자리로 옮긴 뒤 어긋남은 5.45 m 에서 1.8 m 로 줄었다)
rim_t = [(ray(rim_raw, i / 2) + ray(rim_raw, -i / 2)) / 2 for i in range(N)]
wall_t = [ray(outfield + FOUL_WALL + [(x, -y) for x, y in FOUL_WALL[-2::-1]], i / 2) for i in range(N)]
soft = lambda t, w: [sum(t[(i + k) % N] for k in range(-w, w + 1)) / (2 * w + 1) for i in range(N)]
rim_t = soft(soft(rim_t, 8), 8)


mirrored = lambda t: [lerp(t, abs((i / 2 + 180) % 360 - 180)) for i in range(N)]
ring_t = soft(soft(mirrored(RING_T), 5), 5)
front_t = soft([f + (1.5 if 97 < i / 2 < 123.5 else 0.0) for i, f in enumerate(mirrored(FRONT_T))], 4)   # 1루는 응원단상 자리만큼 앞줄이 물러난다
back_t = [ray(BACK + [(x, -y) for x, y in BACK[::-1]], i / 2) if 75 < abs((i / 2 + 180) % 360 - 180) < 152 else 59.5 if abs((i / 2 + 180) % 360 - 180) > 154 else 99.0 if abs((i / 2 + 180) % 360 - 180) >= 152 else 0.0 for i in range(N)]   # 152~154도는 앞줄 바로 앞: 0 이면 벽이 더그아웃 앞선까지 튀어나온다
back_t = [min(f - 0.5, max(w + 0.05, b)) for f, w, b in zip(front_t, wall_t, back_t)]


def look(table, deg):
    f = (deg % 360) * 2
    i = int(f)
    return table[i % N] + (table[(i + 1) % N] - table[i % N]) * (f - i)


rim, wall, front, ring_, rear = (lambda d, t=t: look(t, d) for t in (rim_t, wall_t, front_t, ring_t, back_t))
turn = lambda d: abs((d + 180) % 360 - 180)                            # 중견수 방향에서 벌어진 각
home = lambda d: abs(d % 360 - 180)                                    # 홈 뒤에서 벌어진 각


def at(r, deg, z=0.0):
    a = math.radians(deg)
    return CX + r * math.cos(a), r * math.sin(a), z


# 높이. 사진의 테두리 점들을 지도 윤곽과 맞춰 풀면 중견수 쪽에서 116도 17m, 138도 19m, 145도 22m, 158도 25m, 171도 29m 로 나온다 (오차 약 2m)
lerp2 = lambda t, d: lerp(t, turn(d))
Z_RING = [(66, 5.2), (90, 5.6), (138, 5.6), (170, 3.4), (180, 3.4)]
z_ring = lambda d: lerp2(Z_RING, d)
B1, C1, B2, C2, B3 = 1.6, 9.40, 10.45, 17.47, 18.50                   # 낮은 통로에서 잰 자리: 1단 첫 줄, 가로 통로, 2단 첫 줄, 가로 통로, 3단 첫 줄
R1, R2, R3 = 0.29, 0.33, 0.35                                         # 단마다 한 줄의 단차
LOW_WALL = 0.6                                                        # 낮은 통로 뒤의 낮은 턱. 1루와 3루 쪽에는 이보다 높은 벽이 없다
DECK0, DECK_R, DECK_X0, DECK_X1, Z_DECK = 141.1, 82.6, 89.62, 90.7, 13.2   # 홈 뒤 위층: 시작하는 각, 첫 줄, 가로 통로, 높이
DECK_RISE = [(141, 0.37), (150, 0.42), (158, 0.47), (180, 0.51)]
deck_rise = lambda d: lerp2(DECK_RISE, d)


def z_bowl(d, u):
    """낮은 통로에서 바깥으로 u 만큼 간 곳의 좌석 높이 (줄 사이를 이은 값)"""
    z = z_ring(d)
    if u < B1:
        return z
    z += LOW_WALL + R1 * min(9.0, (u - B1) / PITCH)
    if u >= C1:
        z += 0.4
    if u >= B2:
        z += R2 * min(8.0, (u - B2) / PITCH)
    if u >= C2:
        z += 0.4
    return z + R3 * max(0.0, u - B3) / PITCH


z_deck = lambda d, r: Z_DECK + deck_rise(d) * max(0.0, r - DECK_R) / PITCH
deck_edge = lambda r: 142.8 + 0.08 * (r - 104)                         # 위층의 옆 경계는 조금 비스듬하다
on_deck = lambda d, r: r >= 81.6 and turn(d) > deck_edge(r)


def z_in(d):
    r = rim(d) - TOP
    side = z_bowl(d, r - ring_(d)) + 0.2
    t = min(1.0, max(0.0, (turn(d) - 142.0) / 1.6))
    return side * (1 - t) + z_deck(d, r) * t


OUT_RISE = 0.303
z_out = lambda d: WALL_H + 0.1 + OUT_RISE * (rim(d) - TOP - wall(d) - 0.8) / PITCH
blend = lambda d: min(1.0, max(0.0, (turn(d) - 60) / 14))
z_rim = lambda d: z_out(d) * (1 - blend(d)) + z_in(d) * blend(d)

shell, field, city = Mesh("SM_Sajik_Shell"), Mesh("SM_Sajik_Field"), Mesh("SM_Sajik_City")
runs, seat_count = [], {}


def val(v, d):
    return v(d) if callable(v) else v


def span(d0, d1, step=0.75):
    n = max(1, round((d1 - d0) / step))
    return [(d0 + (d1 - d0) * i / n, d0 + (d1 - d0) * (i + 1) / n) for i in range(n)]


def band(m, r, z0, z1, color, inward=True, d0=0.0, d1=360.0, skip=lambda d: False, step=1.5):
    for a, b in span(d0, d1, step):
        if not skip((a + b) / 2):
            q = [at(val(r, b), b, val(z0, b)), at(val(r, a), a, val(z0, a)), at(val(r, a), a, val(z1, a)), at(val(r, b), b, val(z1, b))]
            m.quad(*(q if inward else q[::-1]), color)


def ring(m, r0, r1, z0, z1, color, up=True, d0=0.0, d1=360.0, skip=lambda d: False, step=1.5):
    for a, b in span(d0, d1, step):
        if not skip((a + b) / 2):
            q = [at(val(r0, a), a, val(z0, a)), at(val(r1, a), a, val(z1, a)), at(val(r1, b), b, val(z1, b)), at(val(r0, b), b, val(z0, b))]
            m.quad(*(q if up else q[::-1]), color)


def both(m, q, color):
    """양면 판. 두 면을 3cm 띄운다"""
    u, v = [q[2][i] - q[0][i] for i in range(3)], [q[3][i] - q[1][i] for i in range(3)]
    n = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
    k = 0.015 / (math.hypot(*n) or 1.0)
    m.quad(*[tuple(p[i] + n[i] * k for i in range(3)) for p in q], color)
    m.quad(*[tuple(p[i] - n[i] * k for i in range(3)) for p in q[::-1]], color)


def local(r, deg, z=0.0):
    """(바깥, 옆, 위) 자리를 세계 좌표로 바꾸는 함수와 바깥 방향"""
    p, a = at(r, deg), math.radians(deg)
    return (lambda o, s, h=0.0: (p[0] + math.cos(a) * o - math.sin(a) * s, p[1] + math.sin(a) * o + math.cos(a) * s, z + h)), a


# --- 광고 ---
ADS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sajik_ads.json")   # 2026년 실제 광고. 상표라 저장소에는 넣지 않는다. 없으면 일반 낱말
ADS = json.load(open(ADS_FILE, encoding="utf-8")) if os.path.exists(ADS_FILE) else {}
AD_UV = {}                                                            # 광고 면의 꼭짓점 번호 -> 그림 자리


def ad(key, at_, n, w, h):
    """광고 그림 한 칸. at_ 을 가운데로, n(라디안) 쪽에서 똑바로 읽힌다"""
    ux, uy = math.sin(n) * w / 2, -math.cos(n) * w / 2
    u0, v0, u1, v1 = ADS["uv"][key]
    for i, q in enumerate(((u1, v0), (u0, v0), (u0, v1), (u1, v1))):
        AD_UV[len(shell.v) + i] = q
    x, y, z = at_
    shell.quad((x + ux, y + uy, z - h / 2), (x - ux, y - uy, z - h / 2), (x - ux, y - uy, z + h / 2), (x + ux, y + uy, z + h / 2), "sajads")


# --- 관중석 ---
EYE = 12.0                                                            # [사진] 백스크린 반너비
BX, BOARD_W, BOARD_H, BOARD_Z = 130.0, 35.0, 16.4, 12.1              # 화면 너비 35m [자료: 2014년 교체], 자리와 높이 [사진]
def zone(key, d, k):
    """탁자석 구역. (의자 색, 탁자 색) [2026-08-06 사진: 홈 뒤 빨간 탁자, 1루 옅은 파란 보라 탁자 두 칸, 3루 파란 탁자 네 칸, 남색 벽 앞의 빨간 긴 탁자, 우측 외야]"""
    if key == "위층" and k < 2 and home(d) > 11:                       # 가운데 방 위에는 탁자가 없다
        return 2, "sajboard"
    if key == "단3" and turn(d) > 137.8:
        return 2, "sajboard"
    if key in ("단1", "단2"):
        if home(d) < 29:
            return (4 if home(d) < 17 else 0), "sajtable"
        if 137.8 < d < 152:                                            # 1루 응원 탁자석: 옅은 녹색 의자와 보라색 탁자
            return 4, "sajviolet"
        if 208 < d < 236.2:
            return 3, "sajblue"
    if key == "외야" and 41.6 < d < 58.1:
        return 3, "sajtable"
    return None


DECK_ZONE = lambda d, k: -58.2 < d < -41.4 and k >= 10                 # 좌측 외야 위쪽: 의자 대신 갈색 데크와 천막 [사진]
mint = lambda key, d, k: key in ("단2", "단3") and 277 < d < 360 - T0 or key == "외야" and -T0 < d < -58.2 and k < 9   # [2026년 사진] 좌측 폴대 둘레의 옅은 녹색 의자
near = lambda d, o: abs((d - o + 180) % 360 - 180)
half = [66.5, 73.5, 80.5, 86.8, 92.3, 98.3, 104.1, 110.5, 117.0, 123.5, 130.2, 137.0]   # 통로 계단의 각도. 낮은 통로에서 잰 값
low_edges = half + [145.0]
in_edges = half + [144.3, 151.0, 155.9, 160.8, 167.2, 173.6, 180.0]
in_edges += [360 - e for e in in_edges[-2::-1]]
deck_edges = [142.8, 150.0, 156.7, 163.4, 170.0, 176.6]
deck_edges += [360 - e for e in deck_edges[::-1]]
out_edges = [-T0 + 2 * T0 * i / 16 for i in range(17)]


def table_gaps(key, m):
    """중앙탁자석 한 칸의 탁자 사이 틈 [2026-08-06 항공 사진]: 아래 단은 3·2·3명, 위 단은 3·3·3명"""
    sets = ((3, 3, 3) if key == "단2" and m >= 11 else (3, 2, 3)) if m >= 10 else (3, 3) if m >= 7 else (2, 2) if m >= 5 else (min(m, 3),)
    i, seats = (m - sum(sets) - len(sets) + 1) // 2, set()
    for n in sets:
        seats |= set(range(i, i + n))
        i += n + 1
    return set(range(m)) - seats


def tier(key, edges, rows_of, spot, skip, paint, hole=lambda d, k: False):
    """rows_of(각): 줄 수, spot(각, 줄): (줄 앞 거리, 높이, 실제 각도). 통로 계단이 비스듬해서 각도가 줄마다 조금 다르다"""
    for a, b in span(edges[0], edges[-1]):
        mid = (a + b) / 2
        if skip(mid, 0):
            continue
        first, n = rows_of(mid)
        for k in range(first, n):
            if skip(mid, k) or hole(mid, k):
                continue
            (ra, za, aa), (rb, zb, ab) = spot(a, k), spot(b, k)
            (rna, zna, ana), (rnb, znb, anb) = spot(a, k + 1), spot(b, k + 1)
            if k + 1 == n:
                rna, rnb = rna + 0.06, rnb + 0.06
            shell.quad(at(ra, aa, za), at(rna, ana, za), at(rnb, anb, zb), at(rb, ab, zb), "sajaisle" if key in ("단1", "단2") and home(mid) < 17 else "sajstep")   # [2026-08-06 사진] 홈 뒤 가운데 탁자석은 바닥이 밝다
            if k + 1 < n:
                shell.quad(at(rnb, anb, zb), at(rna, ana, za), at(rna, ana, zna), at(rnb, anb, znb), "sajstep")
    last = max(rows_of(e)[1] for e in edges)
    for b, (lo, hi) in enumerate(zip(edges, edges[1:])):
        for k in range(last):
            (r0, _, a0), (r1, _, a1) = spot(lo, k), spot(hi, k)
            length = math.dist(at(r0, a0), at(r1, a1))
            m, chunk, kind = int((length - (1.40 if key == "외야" else 1.15)) / 0.525), [], None
            gaps = table_gaps(key, m) if key in ("단1", "단2") and home((lo + hi) / 2) < 29 else ()
            for i in range(m + 1):
                d = lo + (hi - lo) * (0.5 + (i - (m - 1) / 2) * 0.525 / length)
                f, n = rows_of(d)
                ok = i < m and i not in gaps and f <= k < n and not skip(d, k) and not hole(d, k) and not (zone(key, d, k) and k % 2 == 0)
                c = (zone(key, d, k) or (paint(d, k), 0))[0] if ok else None
                if chunk and (not ok or len(chunk) == 8 or c != kind):
                    runs.append((chunk[0], chunk[-1], len(chunk), kind))
                    seat_count[key] = seat_count.get(key, 0) + len(chunk)
                    if tint:                                      # 탁자석: 의자 앞의 긴 탁자
                        u, v = chunk[0], chunk[-1]
                        a = math.radians(d)
                        wide, sets = math.dist(u, v) + 0.45, max(1, round(len(chunk) / (4 if tint in ("sajviolet", "sajboard", "sajblue") else 3 if key != "외야" else 2)))
                        for j in range(sets):                          # 두 사람에 하나씩 놓인 탁자: 상판, 짧은 앞판, 다리
                            t = (j + 0.5) / sets
                            x, y = u[0] + (v[0] - u[0]) * t - math.cos(a) * 0.52, u[1] + (v[1] - u[1]) * t - math.sin(a) * 0.52
                            back, w_ = (0.16 if key != "외야" else 0.0), wide / sets - 0.36 + (0.30 if tint == "sajtable" and key != "외야" else 0.0)
                            x, y = x - math.cos(a) * back, y - math.sin(a) * back
                            deep, long_ = 0.34 + back * 1.6, tint in ("sajviolet", "sajboard", "sajblue") or key != "외야"   # [2026-07 사진] 1루는 네 사람 폭의 높은 앞판
                            shell.box((x, y, u[2] + 0.70), (deep + 0.04, w_ + 0.04, 0.05), a, "sajrubber")   # [2026-06-11 사진] 빨간 상판, 검은 테두리, 구멍 뚫린 검은 앞판
                            shell.box((x, y, u[2] + 0.73), (deep, w_, 0.03), a, "sajsky" if tint == "sajviolet" else tint)   # [2026-08-06 사진] 1루 상판은 옅은 파랑, 앞판만 보라 [2026-07-09 사진]
                            out_ = deep * 0.5 + 0.06 if long_ else deep * 0.47
                            shell.box((x - math.cos(a) * out_, y - math.sin(a) * out_, u[2] + (0.56 if long_ else 0.55)), (0.04, w_ + (0.10 if long_ else 0.0), 0.56 if long_ else 0.28), a, tint if long_ else "sajrubber")
                            if ADS and tint in ("sajblue", "sajtable") and key != "외야":   # [2026년 사진, 영상] 3루 파란 탁자와 홈 뒤 빨간 탁자의 앞판 광고
                                e = out_ + 0.03
                                ad("mediheal" if tint == "sajblue" else "capital", (x - math.cos(a) * e, y - math.sin(a) * e, u[2] + 0.56), a + math.pi, w_ + 0.08, 0.54)
                            for s_ in (-1, 1):
                                shell.box((x - math.sin(a) * s_ * w_ * 0.46, y + math.cos(a) * s_ * w_ * 0.46, u[2] + 0.35), (0.06, 0.05, 0.70), a, "sajrubber")
                    chunk = []
                if ok:
                    r, z, e = spot(d, k)
                    chunk.append(at(r + PITCH * 0.62, e, z))
                    kind, tint = c, (zone(key, d, k) or (0, 0))[1]
    for d in edges[1:-1]:                                             # 통로: 반 계단, 노란 선, 난간
        f, n = rows_of(d)
        line = []
        for k in range(f, n):
            if skip(d, k) or hole(d, k):
                continue
            (r, z, e), (_, zn, _) = spot(d, k), spot(d, k + 1)
            a = math.radians(e)
            if k + 1 < n:
                shell.box(at(r + PITCH * 0.76, e, z + (zn - z) / 4), (PITCH * 0.52, 1.62 if key == "외야" else 1.25, (zn - z) / 2), a, "sajaisle")
            wide = 1.62 if key == "외야" else 1.25
            drop = z - spot(d, k - 1)[1] if k > f else OUT_RISE
            shell.box(at(r + PITCH * 0.27, e, z - drop * 0.26 + 0.02), (PITCH * 0.58, wide, drop * 0.52 + 0.04), a, "sajaisle")   # [사진] 좌석 사이의 밝은 회색 계단
            if key != "외야":
                shell.box(at(r + 0.05, e, z + 0.044), (0.04, wide, 0.008), a, "stripe")
            line.append(at(r + 0.3, e, z))
        for i in range(0, len(line) - 1, 4):
            p, q = line[i], line[min(i + 4, len(line) - 1)]
            up = lambda v: (v[0], v[1], v[2] + 0.95)
            shell.beam(p, up(p), 0.05, "rail")
            shell.beam(up(p), up(q), 0.05, "rail")


def out_rows(d):
    return 0, int((rim(d) - TOP - wall(d) - 0.8) / PITCH + 1e-6)


def out_spot(d, k):
    return wall(d) + 0.8 + PITCH * k, WALL_H + 0.1 + OUT_RISE * k, d


LAND = 8                                                              # [2026-08-02 사진] 전광판 아래 구역은 이 줄부터 좌석이 없고 난간 달린 단이다


def out_skip(d, k):
    x, y, _ = at(wall(d) + 0.8 + PITCH * k, d)
    return DECK_ZONE((d + 180) % 360 - 180, k) or turn(d) < out_edges[10] - 1e-6 and k >= LAND or turn(d) < 40 and (abs(y) < EYE or abs(y) < BOARD_W / 2 + 5.6 and x > BX - 3.2)


LOW_N = 30                                                            # 아래 관중석의 줄 번호는 낮은 통로에서 거꾸로 맞춘다. 줄은 낮은 통로와 나란하고 앞쪽 끝이 담장에 잘린다 [2026-08-06 사진]
SKEW = [(66.5, 0.35), (80, 0.5), (131, 0.5), (138, 0.42), (145, 0.10)]      # 앞으로 1m 올 때마다 통로 계단이 도는 각도
WARP = [(66.5, 0.0), (80, 0.06), (117, 0.09), (130, 0.10), (137, 0.155), (144, 0.07), (151, 0.0)]
side_ = lambda d: 1 if d < 180 else -1


def low_spot(d, k):
    s = (LOW_N - k) * LOW_PITCH
    return ring_(d) - s, z_ring(d) - LOW_RISE * (LOW_N - k), d - side_(d) * lerp2(SKEW, d) * s


def low_rows(d):
    k = 0
    while k < LOW_N and (lambda r, _, e: r < front(e) + 0.05)(*low_spot(d, k)):
        k += 1
    return k, LOW_N


def bowl(start, z0, rise):
    def spot(d, k):
        u = start + PITCH * k
        return ring_(d) + u, z_ring(d) + z0 + rise * k, d + side_(d) * lerp2(WARP, d) * u
    return spot


Z1 = LOW_WALL
Z2 = Z1 + R1 * 9 + 0.4
Z3 = Z2 + R2 * 8 + 0.4
spot1, spot2, spot3 = bowl(B1, Z1, R1), bowl(B2, Z2, R2), bowl(B3, Z3, R3)
deck_spot = lambda d, k: (lambda r: (r, z_deck(d, r), d + side_(d) * lerp2([(142.8, 0.08), (150, 0.0)], d) * (r - 104)))(DECK_R + PITCH * k + (DECK_X1 - DECK_X0 if k >= 9 else 0.0))


def fit(spot, most):
    """테두리나 남색 벽에 닿기 전까지의 줄 수"""
    def rows(d):
        n = 0
        while n < most(d):
            r, _, e = spot(d, n)
            if r + PITCH > (81.3 if turn(e) > deck_edge(81.6) else rim(e) - TOP):
                break
            n += 1
        return 0, n
    return rows


DECK3 = 155.9                                                         # 여기부터 가운데는 3단 없이 2단이 방 앞까지 여섯 탁자 줄로 이어진다 [2026-08-06 항공 사진]
rows1, rows2, rows3 = fit(spot1, lambda d: 10), fit(spot2, lambda d: 9 if turn(d) < DECK3 else 12), fit(spot3, lambda d: 40 if turn(d) < DECK3 else 0)
deck_rows = lambda d: (0, int((rim(deck_spot(d, 12)[2]) - TOP - DECK_X1) / PITCH + 9 + 1e-6))
pair = lambda *t: [e for d in t for e in (d, 360 - d)]
D1, D2, D3 = pair(75.5, 89.5, 103.0, 119.0, 134.3, 157.5), pair(77.0, 90.0, 103.6, 116.6, 129.0, 149.6, 171.8), pair(141.0)   # 출입구의 각도
DK1, DK2 = pair(158.0, 178.0), pair(171.8)
DOOR = 0.95
cutter = lambda doors, k0, k1: (lambda d, k: k0 <= k < k1 and min(near(d, o) for o in doors) < DOOR + 0.05)
never = lambda d, k: False
out_doors = [(a + b) / 2 for a, b in list(zip(out_edges, out_edges[1:])) if abs(a + b) > 34][::2]                                            # [사진] 외야석 가운데 줄의 출입구
OUT0, OUT1 = 5, 9
out_hole = lambda d, k: OUT0 <= k < OUT1 and min(abs(d - o) for o in out_doors) < 0.95
tier("외야", out_edges, out_rows, out_spot, out_skip, lambda d, k: 4 if mint("외야", d, k) else 0, out_hole)
tier("아래", low_edges, low_rows, low_spot, never, lambda d, k: 0)
tier("아래", [360 - e for e in low_edges[::-1]], low_rows, low_spot, never, lambda d, k: 0)
green = lambda key: (lambda d, k: 4 if mint(key, d, k) else 0)
tier("단1", in_edges, rows1, spot1, never, green("단1"), cutter(D1, 0, 4))
tier("단2", in_edges, rows2, spot2, never, green("단2"), cutter(D2, 0, 4))
tier("단3", in_edges, rows3, spot3, never, green("단3"), cutter(D3, 0, 4))
tier("위층", deck_edges, deck_rows, deck_spot, never, lambda d, k: 1, lambda d, k: cutter(DK1, 0, 4)(d, k) or cutter(DK2, 9, 13)(d, k))   # [2026-08-06 사진] 위층 중앙은 햇볕에 바랜 모랫빛

IN = dict(d0=T0, d1=360 - T0)
low_curve = []                                                        # 앞줄의 높이: (각, 높이)
for i in range(66, 146):
    s = next(s / 20 for s in range(0, 700) if (lambda e: ring_(i) - s / 20 <= front(e))(i - lerp2(SKEW, i) * s / 20))
    low_curve.append((i - lerp2(SKEW, i) * s, z_ring(i) - LOW_RISE * s / LOW_PITCH))
low_curve = sorted(low_curve) + [(146.5, low_curve[-1][1]), (152.5, z_ring(153)), (180, z_ring(180))]
z_front = lambda d: lerp2(low_curve, d)
ring(shell, lambda d: rear(d) - 0.05, front, z_front, z_front, "sajaisle", **IN)     # 담장 바로 뒤의 밝은 바닥
HOME0, HOME1 = 154.0, 206.0                                           # 홈 뒤 탁자석 앞은 벽이 낮고 그 위가 트인 난간이다 [2026-06-11 사진]
for e0, e1, h in ((T0, HOME0, 0.95), (HOME0, HOME1, 0.14), (HOME1, 360 - T0, 0.95)):
    lip = lambda d, h=h: z_front(d) + h
    band(shell, lambda d: rear(d) - 0.04, 0.0, lip, "sajgreen", d0=e0, d1=e1)
    band(shell, lambda d: rear(d) + 0.10, z_front, lip, "sajgreen", False, d0=e0, d1=e1)
    ring(shell, lambda d: rear(d) - 0.14, lambda d: rear(d) + 0.12, lip, lip, "sajrim", d0=e0, d1=e1)
for a, b in span(HOME0, HOME1, 1.0):
    p, q = ((lambda h, e=e: at(rear(e), e, z_front(e) + h)) for e in (a, b))
    for h, w in ((0.22, 0.05), (0.60, 0.04), (1.0, 0.07)):
        shell.beam(p(h), q(h), w, "sajgreen")
    shell.beam(p(0.1), p(1.0), 0.06, "sajgreen")
    for k in range(1, 7):                                             # 촘촘한 세로 살
        m = lambda h: tuple(x + (y - x) * k / 7 for x, y in zip(p(h), q(h)))
        shell.beam(m(0.22), m(1.0), 0.018, "rail")
for d0, d1 in ((low_edges[0], low_edges[-1]), (360 - low_edges[-1], 360 - low_edges[0])):
    for a, b in span(d0, d1):                                         # 앞줄과 바닥 사이: 줄이 담장에 계단처럼 잘린다
        k = low_rows((a + b) / 2)[0]
        (ra, za, ea), (rb, zb, eb) = low_spot(a, k), low_spot(b, k)
        fa, fb = min(ra, front(ea)), min(rb, front(eb))
        shell.quad(at(fa, ea, z_front(ea)), at(ra + 0.02, ea, z_front(ea)), at(rb + 0.02, eb, z_front(eb)), at(fb, eb, z_front(eb)), "sajaisle")
        (qa, _, wa), (qb, _, wb) = low_spot(a, LOW_N), low_spot(b, LOW_N)   # 맨 윗줄과 낮은 통로 사이의 턱
        shell.quad(at(qb, wb, z_ring(wb) - LOW_RISE - 0.02), at(qa, wa, z_ring(wa) - LOW_RISE - 0.02), at(qa, wa, z_ring(wa)), at(qb, wb, z_ring(wb)), "sajaisle")
        shell.quad(at(rb, eb, z_front(eb) - 0.1), at(ra, ea, z_front(ea) - 0.1), at(ra, ea, za), at(rb, eb, zb), "sajstep")
ring(shell, lambda d: front(d) - 0.02, lambda d: ring_(d) + 0.02, lambda d: z_ring(d) - 0.01, lambda d: z_ring(d) - 0.01, "sajaisle", d0=152.6, d1=207.4)   # 홈 뒤 첫 줄 앞의 바닥
for s in (0, 1):                                                      # 더그아웃 끝의 흰 단: 의자 없이 네 단 [2026-08-06 사진]
    e0, e1 = (143.8, 153.0) if not s else (207.0, 216.2)
    for k in range(4):
        z_ = lambda d, k=k: z_front(d) + (z_ring(d) - z_front(d)) * (k + 1) / 4
        r_ = lambda d, k=k: front(d) + (ring_(d) - front(d)) * k / 4
        ring(shell, r_, lambda d, k=k: r_(d, k + 1), z_, z_, "sajrim", d0=e0, d1=e1)
        band(shell, r_, lambda d, k=k: z_front(d) + (z_ring(d) - z_front(d)) * k / 4 - 0.05, z_, "sajconc", d0=e0, d1=e1)
    for e in (e0 + 2.4, e1 - 2.4):                                    # 흰 단의 계단 난간
        p, q = at(front(e) + 0.1, e, z_front(e)), at(ring_(e), e, z_ring(e))
        up = lambda v: (v[0], v[1], v[2] + 0.95)
        shell.beam(up(p), up(q), 0.05, "rail")
        for v in (p, q):
            shell.beam(v, up(v), 0.05, "rail")
    for e in (e0, e1):
        both(shell, [at(front(e), e, 0.2), at(ring_(e), e, 0.2), at(ring_(e), e, z_ring(e)), at(front(e), e, z_front(e))], "sajrim")


def gap(cols, d0, d1, u0, u1, z0, z1, color, rail_):
    """단과 단 사이의 가로 통로 바닥과 그 뒤의 턱. cols: 통로에서 잰 거리"""
    for a, b in span(d0, d1):
        ea, eb = ((lambda u, e=e: e + side_(e) * lerp2(WARP, e) * u) for e in (a, b))
        if max(u1 + ring_(a), u1 + ring_(b)) > min(rim(a), rim(b)) - TOP:
            continue
        (za, zb), (ya, yb) = [[z_ring(e) + z for e in (a, b)] for z in (z0, z1)]
        shell.quad(at(ring_(a) + u0, ea(u0), za), at(ring_(a) + u1, ea(u1), za), at(ring_(b) + u1, eb(u1), zb), at(ring_(b) + u0, eb(u0), zb), color)
        if min(near((a + b) / 2, o) for o in cols) < DOOR:
            continue
        shell.quad(at(ring_(b) + u1, eb(u1), zb), at(ring_(a) + u1, ea(u1), za), at(ring_(a) + u1, ea(u1), ya), at(ring_(b) + u1, eb(u1), yb), "sajrim")
        if min(near((a + b) / 2, o) for o in in_edges) > 0.8:
            p, q = at(ring_(a) + u1 + 0.04, ea(u1), ya), at(ring_(b) + u1 + 0.04, eb(u1), yb)
            for h in (0.45, 0.9):
                shell.beam((p[0], p[1], p[2] + h), (q[0], q[1], q[2] + h), 0.045, "rail")
            if rail_(a):
                shell.beam(p, (p[0], p[1], p[2] + 0.9), 0.045, "rail")


every = lambda a: round(a / 0.75) % 2 == 0
gap(D1, T0, 360 - T0, -0.02, B1, 0.0, Z1, "sajaisle", every)
gap(D2, T0, 360 - T0, C1 - 0.02, B2, Z1 + R1 * 9, Z2, "sajaisle", every)
gap(D3, T0, DECK3, C2 - 0.02, B3, Z2 + R2 * 8, Z3, "sajaisle", every)
gap(D3, 192.8, 360 - T0, C2 - 0.02, B3, Z2 + R2 * 8, Z3, "sajaisle", every)
for s in (1, -1):                                                     # 단이 끝나는 곳부터 테두리나 남색 벽까지의 바닥: 줄이 테두리에 계단처럼 잘린다
    for a, b in span(T0, 180.0):
        a, b = (a, b) if s > 0 else (360 - b, 360 - a)
        m = (a + b) / 2
        spot, n = next(((t, r(m)[1]) for t, r in ((spot3, rows3), (spot2, rows2), (spot1, rows1)) if r(m)[1]), (spot1, 0))
        (ra, za, ea), (rb, zb, eb) = spot(a, n), spot(b, n)
        za, zb = (z - {spot1: R1, spot2: R2, spot3: R3}[spot] for z in (za, zb))
        oa, ob = (81.6 if turn(e) > deck_edge(81.6) else rim(e) - TOP + 0.12 for e in (ea, eb))
        if min(oa, ob) > max(ra, rb) - 0.5:
            shell.quad(at(ra, ea, za), at(max(ra, oa), ea, za), at(max(rb, ob), eb, zb), at(rb, eb, zb), "sajstep")

NAVY = 81.6                                                           # 홈 뒤 위층 앞의 벽
wall_top = Z_DECK + 0.95
deck_lo = lambda d: z_bowl(d, NAVY - ring_(d)) - 1.2
e0 = deck_edge(NAVY)
band(shell, NAVY, deck_lo, wall_top, "sajwall", d0=e0, d1=360 - e0, step=0.75)
band(shell, NAVY + 0.16, Z_DECK, wall_top, "sajwall", False, d0=e0, d1=360 - e0, step=0.75)
ring(shell, NAVY, NAVY + 0.16, wall_top, wall_top, "sajwall", d0=e0, d1=360 - e0, step=0.75)
ring(shell, NAVY + 0.1, DECK_R + 0.02, Z_DECK, Z_DECK, "sajstep", d0=e0, d1=360 - e0, step=0.75)
for a, b in span(e0, 360 - e0, 1.5):
    for h in (0.22, 0.42):
        shell.beam(at(NAVY + 0.08, a, wall_top + h), at(NAVY + 0.08, b, wall_top + h), 0.045, "rail")
    shell.beam(at(NAVY + 0.08, a, wall_top), at(NAVY + 0.08, a, wall_top + 0.42), 0.04, "rail")
for a, b in span(deck_edges[0], deck_edges[-1]):                       # 위층의 가로 통로와 맨 윗줄 뒤
    n = deck_rows((a + b) / 2)[1]
    (pa, ya, ua), (pb, yb, ub) = deck_spot(a, 8), deck_spot(b, 8)
    (qa, va, wa), (qb, vb, wb) = deck_spot(a, 9), deck_spot(b, 9)
    shell.quad(at(DECK_X0, ua, ya), at(DECK_X1, wa, ya), at(DECK_X1, wb, yb), at(DECK_X0, ub, yb), "sajaisle")
    shell.quad(at(DECK_X1, wb, yb), at(DECK_X1, wa, ya), at(DECK_X1, wa, va), at(DECK_X1, wb, vb), "sajrim")
    (ra, za, ea), (rb, zb, eb) = deck_spot(a, n), deck_spot(b, n)
    za, zb = za - deck_rise(a), zb - deck_rise(b)
    shell.quad(at(ra, ea, za), at(rim(ea) - TOP + 0.12, ea, za), at(rim(eb) - TOP + 0.12, eb, zb), at(rb, eb, zb), "sajstep")
for s in (1, -1):                                                     # 위층 옆면: 1루·3루 3단과 위층의 높이 차를 막는 벽
    rs = [NAVY + i * (rim(142.8) - TOP - NAVY) / 24 for i in range(25)]
    for r0, r1 in zip(rs, rs[1:]):
        g = lambda r: deck_edge(r) if s > 0 else 360 - deck_edge(r)
        lo = lambda r: min(z_bowl(g(r), r - ring_(g(r))), z_deck(g(r), r)) - 0.8
        both(shell, [at(r0, g(r0), lo(r0)), at(r1, g(r1), lo(r1)), at(r1, g(r1), z_deck(g(r1), r1) + 0.75), at(r0, g(r0), z_deck(g(r0), r0) + 0.75)], "sajconc")
BANNER = ((143.4, 168.8), (191.2, 216.6))                             # [2025·2026년 사진] 위층 앞의 남색 현수막. 높이 1.3m
BAN0, BAN1 = wall_top - 1.30, wall_top - 0.04
strip = lambda r, e0, e1, z0, z1, c: band(shell, r, z0, z1, c, d0=e0, d1=e1, step=0.75)
for d0, d1 in BANNER:
    r_, at_ = NAVY - 0.06, (lambda t, d0=d0, d1=d1: d0 + (d1 - d0) * t)
    strip(r_, d0, d1, BAN0, BAN1, "sajnavy")
    for t0, t1 in ((0.0, 0.13), (0.87, 1.0)):                         # 양 끝의 빨강·하양·파랑 줄
        for z0, z1, c in ((0.74, 0.98, "sajboard"), (0.60, 0.67, "white"), (0.44, 0.58, "sajblue")):
            strip(r_ - 0.02, at_(t0), at_(t1), BAN0 + z0, BAN0 + z1, c)
    if ADS.get("banner"):
        continue                                                      # 글씨는 아래 curved() 에서 붙인다
    words, d = ("WELCOME", "TO", "SAJIK", "BASEBALL", "STADIUM"), at_(0.24)
    total = sum(len(w) + 1 for w in words)
    for w in words:
        wide = (d1 - d0) * 0.56 * len(w) / total
        for i, c in enumerate(w):                                     # 벽이 휘어 있어 글자마다 벽의 방향을 따라 붙인다
            e = d + wide * (i + 0.5) / len(w)
            shell.text(c, at(r_ - 0.05, e, (BAN0 + BAN1) / 2), math.radians(e) + math.pi, 0.95, "white")
        d += wide + (d1 - d0) * 0.56 / total
FACE = 81.0                                                           # 가운데 방들의 앞벽: 청회색 벽, 어두운 창 [2025·2026년 사진]
for m0, m1 in ((deck_edge(NAVY) + 0.3, 157.0), (203.0, 359.7 - deck_edge(NAVY))):
    strip(NAVY - 0.04, m0, m1, deck_lo, BAN0, "sajgymroof")
strip(FACE, 169.0, 191.0, 9.9, wall_top - 0.5, "sajgymroof")
for e0_, e1_, parts in ((169.8, 175.9, 4), (184.1, 190.2, 4)):        # 양옆의 창
    strip(FACE - 0.02, e0_, e1_, 12.05, 13.35, "sajnight")
    for i in range(parts + 1):
        e = e0_ + (e1_ - e0_) * i / parts
        shell.beam(at(FACE - 0.04, e, 12.05), at(FACE - 0.04, e, 13.35), 0.07, "sajrim")
strip(FACE - 0.02, 176.7, 183.3, 12.0, 13.5, "sajnight")              # 가운데는 트인 방: 남색 앞판과 밝은 탁자
strip(FACE - 0.02, 176.7, 183.3, 10.5, 12.0, "sajnavy")
strip(FACE - 0.05, 177.2, 182.6, 12.15, 12.30, "sajrim")
for e in (176.4, 183.6):
    shell.beam(at(80.75, e, 10.5), at(80.75, e, wall_top - 0.6), 0.14, "sajrim")
for s_, e_in in ((-1, 168.9), (1, 191.1)):                            # 현수막 밑의 낮은 방 둘: 창 네 칸과 그 밑의 짙은 녹색 간판
    span_ = lambda t0, t1: sorted((e_in + s_ * 11.9 * t0, e_in + s_ * 11.9 * t1))
    strip(FACE, *span_(0, 1), 9.9, BAN0, "sajgymroof")
    both(shell, [at(FACE, span_(1, 1)[0], 9.9), at(NAVY, span_(1, 1)[0], 9.9), at(NAVY, span_(1, 1)[0], BAN0), at(FACE, span_(1, 1)[0], BAN0)], "sajgymroof")
    ring(shell, FACE - 0.15, NAVY, BAN0 - 0.06, BAN0 - 0.06, "sajrim", d0=span_(0, 1)[0], d1=span_(0, 1)[1])
    band(shell, FACE - 0.15, BAN0 - 0.16, BAN0 - 0.06, "sajrim", d0=span_(0, 1)[0], d1=span_(0, 1)[1])
    for i in range(4):
        strip(FACE - 0.02, *span_(0.05 + i * 0.215, 0.05 + (i + 1) * 0.215 - 0.012), 12.14, 12.67, "sajglass" if i == 0 else "sajnight")
    strip(FACE - 0.04, *span_(0.03, 0.72), 11.52, 12.06, "sajgreen")
    for i, c in enumerate("대한민국 No.1" if ADS else "SAJIK"):
        e = (span_(0.03, 0.72)[0] + 0.9) + i * 0.40
        shell.text(c, at(FACE - 0.08, e, 11.79), math.radians(e) + math.pi, 0.38, "white")
top = wall_top - 0.35                                                 # 가운데 방의 청회색 지붕
ring(shell, 79.9, NAVY + 0.02, top, top + 0.12, "sajgymroof", d0=168.9, d1=191.1)
ring(shell, 79.9, NAVY + 0.02, top - 0.28, top - 0.16, "sajgymroof", False, d0=168.9, d1=191.1)
band(shell, 79.9, top - 0.28, top, "sajgymroof", d0=168.9, d1=191.1)
for e in (168.9, 191.1):
    both(shell, [at(79.9, e, top - 0.28), at(NAVY, e, top - 0.16), at(NAVY, e, top + 0.12), at(79.9, e, top)], "sajgymroof")

for o, spot, k0, k1 in [(o, t, a, a + 4) for ds, t, a in ((D1, spot1, 0), (D2, spot2, 0), (D3, spot3, 0), (DK1, deck_spot, 0), (DK2, deck_spot, 9)) for o in ds if t(o, a + 4)[0] < rim(o) - TOP] + [(o, out_spot, OUT0, OUT1) for o in out_doors]:   # 관중석 출입구
    (r0, z0, e0), (r1, z1, _) = spot(o, k0), spot(o, k1)
    if spot not in (out_spot, deck_spot):                              # 통로 높이에서 들어간다
        z0 -= LOW_WALL if spot is spot1 else 0.4
    f, a = local(r0, e0, z0)
    wing, top, low, R = math.radians(0.95) * r0 + 0.1, z1 - z0 + 0.10, spot(o, k0)[1] - z0 + 0.30, r1 - r0   # 옆벽은 좌석을 따라 비스듬히 올라간다 [2026-08-06 사진: 좌석 사이에 파묻힌 네모난 구멍]
    for s in (-1, 1):
        y = wing * s
        both(shell, [f(0, y, -0.2), f(R, y, -0.2), f(R, y, top + 0.2), f(0, y, low)], "sajpad")
        shell.beam(f(0, y, low), f(R, y, top + 0.2), 0.12, "sajconc")
        for h in (0.45, 0.85):                                        # 벽 위의 금속 난간
            shell.beam(f(0, y, low + h), f(R, y, top + 0.2 + h), 0.045, "steel")
        for q in (0.0, 0.33, 0.67, 1.0):
            z = low + (top + 0.2 - low) * q
            shell.beam(f(R * q, y, z), f(R * q, y, z + 0.85), 0.045, "steel")
    for h in (0.65, 1.05):
        shell.beam(f(R, -wing, top + h), f(R, wing, top + h), 0.045, "steel")
    shell.box(f(R / 2 - 0.15, 0, -0.06), (R + 0.3, wing * 2, 0.12), a, "sajaisle")   # 문턱이 통로 바닥과 겹치게
    shell.box(f(R * 0.72, 0, top), (R * 0.56, wing * 2, 0.12), a, "dark")
    shell.box(f(R - 0.1, 0, top / 2), (0.2, wing * 2, top), a, "dark")
    shell.box(f(R * 0.43, 0, top - 0.25), (0.06, 1.0, 0.3), a, "exit")

for a, b in zip(out_edges, out_edges[1:]):                             # [사진] 외야석: 앞줄의 노란 난간과 가운데 통로의 검은 난간
    for u0, u1 in span(a + 0.4, b - 0.4, 1.4):
        mid = (u0 + u1) / 2
        for k, c in ((0, "yellow"), (OUT1, "rail")):
            if out_skip(mid, k) or DECK_ZONE(mid, OUT1 + 1) and k:
                continue
            (p, zp, _), (q, zq, _) = (out_spot(u, k) for u in (u0, u1))
            for h in (0.55, 0.95):
                shell.beam(at(p + 0.05, u0, zp + h), at(q + 0.05, u1, zq + h), 0.05, c)
            shell.beam(at(p + 0.05, u0, zp), at(p + 0.05, u0, zp + 0.95), 0.05, c)
zd = lambda u, k: out_spot(u, 10)[1] + (3.3 if k else 1.5)             # 좌측 외야 데크: 두 단
for u0, u1 in span(-58.2, -41.4):
    top = out_rows((u0 + u1) / 2)[1]
    cut = [out_spot(u0, 10)[0], out_spot(u0, 10 + (top - 10) * 0.5)[0], rim(u0) - TOP], [out_spot(u1, 10)[0], out_spot(u1, 10 + (top - 10) * 0.5)[0], rim(u1) - TOP]
    for k in (0, 1):
        z0, low = zd(u0, k), zd(u0, 0) if k else zd(u0, 0) - 2.6
        shell.quad(at(cut[0][k], u0, z0), at(cut[0][k + 1], u0, z0), at(cut[1][k + 1], u1, z0), at(cut[1][k], u1, z0), "sajwoodbrown")
        shell.quad(at(cut[1][k], u1, low), at(cut[0][k], u0, low), at(cut[0][k], u0, z0 + 0.95), at(cut[1][k], u1, z0 + 0.95), "sajmaroon")
        shell.beam(at(cut[0][k] - 0.05, u0, z0 + 0.95), at(cut[1][k] - 0.05, u1, z0 + 0.95), 0.34, "sajnavy")
for k, d in [(0, -56.2 + 4.2 * i) for i in range(4)] + [(1, -55.4 + 4.2 * i) for i in range(4)]:
    f, a = local(out_spot(d, 10 + (out_rows(d)[1] - 10) * 0.5 * k)[0] + 2.6, d, zd(d, k))
    for x in (-1.4, 1.4):
        for y in (-1.5, 1.5):
            shell.beam(f(x, y, 0), f(x, y, 2.2), 0.10, "white")
    shell.box(f(0, 0, 2.45), (3.3, 3.5, 0.12), a, "sajorange")
    shell.box(f(0, 0, 2.6), (2.0, 2.1, 0.22), a, "sajorange")
    shell.box(f(1.35, 0, 1.2), (0.06, 3.0, 2.2), a, "white")
    shell.box(f(0, 0, 0.7), (0.9, 1.8, 0.06), a, "tabletop")
f, a = local(out_spot(-50, 10)[0] - 0.55, -50, zd(-50, 0) - 0.15)
if ADS:                                                               # [2026-08-02 사진] 파라솔 자리 앞면
    ad("renault", f(-0.75, 0, -0.2), a + math.pi, 11.5, 1.92)
else:
    shell.text("외야 캠핑존", f(0, 0, 0), a + math.pi, 1.7, "white")

for s in (-1, 1):                                                     # 외야석과 내야석 사이의 벽
    d = s * T0
    f, a = local(wall(d), d)
    n = rim(d) - wall(d)
    for i in range(10):
        h = WALL_H + 0.9 + (z_rim(d) + 0.6 - WALL_H - 0.9) * (i + 0.5) / 10      # 좌석 높이를 따라 오르는 낮은 난간벽
        shell.box(f(n * (i + 0.5) / 10, 0, h / 2), (n / 10 + 0.02, 0.30, h), a, "sajgreen")

# 테두리와 바깥 [사진: 정문 외관]. 흰 테두리와 연두색 줄, 관중석 밑면이 그대로 드러난 골 진 경사, 바깥으로 기운 청회색 기둥, 2층 남색 차양
DECK = 5.4                                                            # 2층 바닥 높이 [사진: 기둥 간격과의 비율]
band(shell, lambda d: rim(d) - TOP + 0.02, lambda d: z_rim(d) - 1.6, lambda d: z_rim(d) + 1.05, "sajconc")   # [2026-07 사진] 회색 콘크리트
ring(shell, lambda d: rim(d) - TOP, lambda d: rim(d) + 1.5, lambda d: z_rim(d) + 1.05, lambda d: z_rim(d) + 1.05, "sajconc")
for i in range(60):                                                   # [2026-07 사진] 안쪽 벽에서 조금 튀어나온 기둥
    f, a = local(rim(6.0 * i) - TOP - 0.06, 6.0 * i, z_rim(6.0 * i))
    shell.box(f(0, 0, 0.32), (0.22, 0.45, 1.75), a, "sajconc")
band(shell, lambda d: rim(d) + 1.5, lambda d: z_rim(d) - 0.75, lambda d: z_rim(d) + 1.05, "sajrim", False)
band(shell, lambda d: rim(d) + 1.5, lambda d: z_rim(d) - 1.05, lambda d: z_rim(d) - 0.75, "sajlime", False)
band(shell, lambda d: rim(d) + 1.52, lambda d: z_rim(d) - 0.62, lambda d: z_rim(d) + 0.82, "sajtan", False)   # [자료] 테두리의 옅은 황갈색 벽돌 띠
for k in range(4):                                                    # 벽돌의 가로 줄눈
    band(shell, lambda d: rim(d) + 1.53, lambda d: z_rim(d) - 0.33 + 0.29 * k, lambda d: z_rim(d) - 0.30 + 0.29 * k, "sajwall", False)
for i in range(160):                                                  # 콘크리트 이음매
    d = 2.25 * i + 1.1
    f, a = local(rim(d) + 1.5, d, z_rim(d))
    shell.box(f(0.03, 0, 0.0), (0.08, 0.10, 2.05), a, "sajwall")
    shell.box(local(rim(d) + 2.42, d, DECK)[0](0, 0, 0.1), (0.06, 0.08, 1.9), a, "sajsoffit2")
for a_, b_ in span(0, 360, 1.5):                                      # 2층 난간
    if home((a_ + b_) / 2) > 22:
        shell.beam(at(rim(a_) + 2.2, a_, DECK + 1.5), at(rim(b_) + 2.2, b_, DECK + 1.5), 0.07, "steel")
        shell.beam(at(rim(a_) + 2.2, a_, DECK + 1.1), at(rim(a_) + 2.2, a_, DECK + 1.5), 0.06, "steel")
ring(shell, lambda d: rim(d) + 0.2, lambda d: rim(d) + 1.5, lambda d: z_rim(d) - 1.05, lambda d: z_rim(d) - 1.05, "sajsoffit", False)
for a, b in span(0, 360, 1.5):                                        # 테두리 위의 금속 난간 [2026-08-28 사진]
    for h in (1.42, 1.80):
        shell.beam(at(rim(a) + 1.1, a, z_rim(a) + h), at(rim(b) + 1.1, b, z_rim(b) + h), 0.06, "steel")
    shell.beam(at(rim(a) + 1.1, a, z_rim(a) + 1.0), at(rim(a) + 1.1, a, z_rim(a) + 1.82), 0.07, "steel")
slope = lambda d: (OUT_RISE * (1 - blend(d)) + (deck_rise(d) if turn(d) > 142.8 else R3) * blend(d)) / PITCH
depth = lambda d: min(21.0, max(4.0, (z_rim(d) - 1.3 - DECK - 3.4) / slope(d)), rim(d) - wall(d) - 2.0)
under = lambda d, o: z_rim(d) - 1.3 - slope(d) * o                     # 테두리에서 안쪽으로 o 만큼 들어간 곳의 밑면 높이
for a, b in span(0, 360):
    m = (a + b) / 2
    n = int(depth(m) / PITCH)
    for k in range(n):                                                # 계단식 관중석의 밑면: 가로로 골이 진다
        o0, o1 = PITCH * k - 0.2, PITCH * (k + 1) - 0.2
        za, zb = under(a, o0), under(b, o0)
        shell.quad(at(rim(a) - o1, a, za), at(rim(b) - o1, b, zb), at(rim(b) - o0, b, zb), at(rim(a) - o0, a, za), "sajsoffit")
        shell.quad(at(rim(a) - o1, a, under(a, o1)), at(rim(b) - o1, b, under(b, o1)), at(rim(b) - o1, b, zb), at(rim(a) - o1, a, za), "sajsoffit2")
back = lambda d: rim(d) - PITCH * int(depth(d) / PITCH) + 0.2
for a, b in span(0, 360):                                             # 안쪽 벽: 2층은 밝은 벽과 창, 1층은 어두운 복도
    m = (a + b) / 2
    o = PITCH * int(depth(m) / PITCH) - 0.2
    ra, rb = rim(a) - o, rim(b) - o
    shell.quad(at(ra, a, DECK), at(rb, b, DECK), at(rb, b, under(b, o)), at(ra, a, under(a, o)), "sajwall")
    shell.quad(at(rim(a) - 5.0, a, 0), at(rim(b) - 5.0, b, 0), at(rim(b) - 5.0, b, DECK - 0.9), at(rim(a) - 5.0, a, DECK - 0.9), "dark")
    if int(a / 1.5) % 4 != 0 and under(m, o) > DECK + 3:
        shell.quad(at(ra + 0.05, a, DECK + 0.9), at(rb + 0.05, b, DECK + 0.9), at(rb + 0.05, b, DECK + 2.7), at(ra + 0.05, a, DECK + 2.7), "sajglass")
    shell.quad(at(ra, a, DECK), at(rim(a) + 2.4, a, DECK), at(rim(b) + 2.4, b, DECK), at(rb, b, DECK), "sajdeck")
ring(shell, lambda d: rim(d) - 5.0, lambda d: rim(d) + 2.4, DECK - 0.9, DECK - 0.9, "sajwall", False)
band(shell, lambda d: rim(d) + 2.4, DECK - 0.9, DECK + 1.1, "sajwall", False)
band(shell, lambda d: rim(d) + 2.3, DECK, DECK + 1.1, "sajwall")
ring(shell, lambda d: rim(d) + 2.3, lambda d: rim(d) + 2.4, DECK + 1.1, DECK + 1.1, "sajrim")
for i in range(80):                                                   # 기둥 [사진: 정문 쪽 테두리에서 약 8m 간격]
    d = 4.5 * i + 2.25
    f, a = local(rim(d), d)
    o, w = depth(d) - 0.6, 0.34                                       # 두께 약 0.7m [2026-08-28 사진에서 잰 값]
    foot = -min(o * 0.55, 9.0)                                        # 2층 바닥에 닿는 자리
    tip, high = (0.75, z_rim(d) - 1.15), z_rim(d) - 1.15 - DECK
    bend = (foot * 0.86, DECK + 0.60 * high)                          # 거의 곧게 서다가 위에서 바깥으로 휜다
    leg = []
    for k in range(11):
        t = k / 10
        x, z = [(1 - t) ** 2 * p + 2 * t * (1 - t) * q + t * t * r for p, q, r in zip((foot, DECK), bend, tip)]
        ux, uz = [2 * (1 - t) * (q - p) + 2 * t * (r - q) for p, q, r in zip((foot, DECK), bend, tip)]
        n, thick = math.hypot(ux, uz), 0.78 - 0.62 * t + 0.36 * t * t  # 발치가 조금 굵고 위로 갈수록 가늘다
        leg.append(((x + uz / n * thick, z - ux / n * thick), (x - uz / n * thick, min(z + ux / n * thick, under(d, max(0.0, -(x - uz / n * thick))) + 0.1))))
    deep = min(1.0, 0.14 * high)
    beam = [((-o * t, under(d, o * t) - deep * (1.0 - 0.35 * t)), (-o * t, under(d, o * t) + 0.12)) for t in (0.0, 0.5, 1.0)]   # 관중석 밑면을 받치는 보
    for line in (leg, beam):
        for (b0, t0), (b1, t1) in zip(line, line[1:]):
            for s in (-w, w):
                both(shell, [f(x, s, z) for x, z in (b0, b1, t1, t0)], "sajfin")
            for (x0, h0), (x1, h1) in ((b0, b1), (t0, t1)):
                both(shell, [f(x0, -w, h0), f(x0, w, h0), f(x1, w, h1), f(x1, -w, h1)], "sajfin")
    for k in range(8):                                                # 1층의 크림색 원기둥
        t0, t1 = math.tau * k / 8, math.tau * (k + 1) / 8
        shell.quad(f(1.0 + 0.5 * math.cos(t0), 0.5 * math.sin(t0), 0), f(1.0 + 0.5 * math.cos(t1), 0.5 * math.sin(t1), 0),
                   f(1.0 + 0.5 * math.cos(t1), 0.5 * math.sin(t1), DECK - 0.9), f(1.0 + 0.5 * math.cos(t0), 0.5 * math.sin(t0), DECK - 0.9), "sajcream")
    if home(d + 2.25) > 20:                                           # 1층: 기둥 사이의 매점 창구, 철문, 열린 통로가 번갈아 있다 [어림]
        h, b = local(rim(d + 2.25) - 1.2, d + 2.25)
        wide = math.radians(4.5) * rim(d) - 1.6
        if i % 4 != 2:
            shell.box(h(0, 0, DECK - 1.35), (0.25, wide, 0.9), b, "sajcreamwall")
            for s in (-1, 1):
                shell.box(h(0, s * (wide / 2 - 0.35), (DECK - 0.9) / 2), (0.3, 0.7, DECK - 0.9), b, "sajcreamwall")
        if i % 4 == 0:
            shell.box(h(0, 0, 0.55), (0.3, wide - 1.4, 1.1), b, "sajcreamwall")
            shell.box(h(-0.1, 0, 2.2), (0.1, wide - 1.4, 2.2), b, "sajglass")
            for k in range(3):
                shell.box(h(0, (wide - 1.4) * (k - 1) / 3, 2.2), (0.2, 0.12, 2.2), b, "steel")
        elif i % 4 == 1:
            shell.box(h(-0.05, 0, 1.8), (0.12, wide - 1.4, 3.6), b, "sajroofgray")
            for k in range(8):
                shell.box(h(0.03, 0, 0.3 + 0.42 * k), (0.06, wide - 1.4, 0.04), b, "sajconc")
        elif i % 4 == 3:
            for k in range(int(wide / 0.5)):
                shell.beam(h(0, -wide / 2 + 0.8 + 0.5 * k, 0), h(0, -wide / 2 + 0.8 + 0.5 * k, 2.4), 0.05, "rail")
            shell.beam(h(0, -wide / 2 + 0.7, 2.4), h(0, wide / 2 - 0.7, 2.4), 0.08, "rail")
    if i % 2 == 0:                                                    # 테두리 위 깃대 받침 [사진]
        shell.beam(f(0.6, 0, z_rim(d) + 1.0), f(0.6, 0, z_rim(d) + 3.0), 0.12, "sajrim")
for k in range(4):                                                    # 중앙 테두리의 띄어 쓴 글자 [사진]
    if k < 3:
        d = 180 + (1 - k) * 7.5
        f, a = local(rim(d) + 1.5, d)
        shell.text("야구장"[k], f(0.16, 0, z_rim(d) + 0.10), a, 1.45, "sajnavy")
    d = 180 - (16 + k * 4.2) * 1
    f, a = local(rim(d) + 1.5, d)
    shell.text(("BASE", "BALL", "STAD", "IUM")[k], f(0.16, 0, z_rim(d) + 0.10), a, 1.05, "sajnavy")


def steps(d, half, width, n):
    """광장에서 1층으로 오르는 낮은 계단"""
    f, a = local(rim(d), d)
    for k in range(n):
        shell.box(f(half + 0.4 * (n - k), 0, 0.075 * (k + 1)), (0.8, width, 0.15 * (k + 1)), a, "sajstone")


GATES = [(140, "1루 출입구"), (220, "3루 출입구"), (78, "1루 외야 출입구"), (282, "3루 외야 출입구")]   # [어림] 이름과 자리
for d, word in GATES:
    f, a = local(rim(d) + 2.4, d)
    shell.box(f(0.6, 0, DECK + 0.1), (1.8, 13.0, 1.9), a, "sajnavy")
    shell.text(word, f(1.56, 0, DECK + 0.1), a, 1.15, "white")
    for k in range(-2, 3):                                            # 개찰구
        shell.box(f(-1.0, 2.2 * k, 0.55), (1.4, 0.35, 1.1), a, "steel")
    for s in (-1, 1):
        shell.box(f(-0.2, 5.8 * s, 2.2), (0.5, 0.5, 4.4), a, "sajnavy")

for d in (112, 248):                                                  # 광장에서 2층으로 오르는 바깥 계단 [어림: 자리]
    f, a = local(rim(d) + 2.6, d)
    for k in range(27):
        shell.box(f(1.6, -6.0 + 0.42 * k, 0.1 * (k + 1)), (3.0, 0.44, 0.2 * (k + 1)), a, "sajstone")
    for o in (0.15, 3.05):
        shell.beam(f(o, -6.0, 1.1), f(o, 5.2, DECK + 1.1), 0.08, "steel")
        for k in range(6):
            shell.beam(f(o, -6.0 + 2.2 * k, 1.08 * k), f(o, -6.0 + 2.2 * k, 1.08 * k + 1.1), 0.06, "steel")

# 정문 [2026-08-28 사진에 시점을 맞춰 잰 값]: 폭 31m 남짓한 남색 차양, 그 위 현수막 세 장, 남색 굽이 있는 흰 기둥, 어두운 안쪽, 3루 쪽으로 휘어 내려오는 경사로
f, a = local(rim(180), 180)                                           # f(바깥, 옆, 위). 옆의 - 는 1루 쪽이고, 광장에서 보면 + 가 왼쪽이다
z0, z1, o1, half = DECK + 0.1, DECK + 2.2, 7.4, 15.7
shell.box(f(o1 / 2, 0, (z0 + z1) / 2), (o1, 2 * half, z1 - z0), a, "sajnavy")
shell.box(f(o1 / 2 + 0.05, 0, z1 + 0.06), (o1 + 0.3, 2 * half + 0.3, 0.14), a, "sajrim")
shell.box(f(o1 / 2 - 0.1, 0, z0 - 0.12), (o1 - 0.5, 2 * half - 0.5, 0.22), a, "sajcreamwall")
shell.text("SAJIK", f(o1 + 0.08, 8.0, DECK + 1.15), a, 1.15, "white")
shell.text("BUSAN 1985", f(o1 + 0.08, -8.0, DECK + 1.15), a, 1.15, "white")
shell.text("사직", f(o1 + 0.08, 0, DECK + 1.15), a, 1.5, "white")
for s in (-1, 1):                                                     # 글자 바깥의 가는 흰 줄
    shell.box(f(o1 + 0.04, s * 14.0, DECK + 1.15), (0.06, 2.2, 0.10), a, "white")
for s in (-13.3, -9.0, -4.5, 4.5, 9.0, 13.3):
    for o in (o1 - 0.9, 2.4):
        for r, za, zb, c in ((0.36, 1.5, z0, "sajrim"), (0.40, 0.3, 1.5, "sajnavy")):
            for k in range(10):
                t0, t1 = math.tau * k / 10, math.tau * (k + 1) / 10
                shell.quad(f(o + r * math.cos(t0), s + r * math.sin(t0), za), f(o + r * math.cos(t1), s + r * math.sin(t1), za),
                           f(o + r * math.cos(t1), s + r * math.sin(t1), zb), f(o + r * math.cos(t0), s + r * math.sin(t0), zb), c)
for s, c, ink, words in ((9.3, "sajrim", "sajrubber", ("부산", "야구")), (0.0, "sajsky", "white", ("BUSAN", "KOREA")), (-9.3, "sajrubber", "white", ("사직", "1985"))):
    z0, z1 = DECK + 2.6, z_rim(180) - 7.2
    shell.box(f(-2.6, s, (z0 + z1) / 2), (0.12, 5.2, z1 - z0), a, c)
    for k, w in enumerate(words):
        shell.text(w, f(-2.5, s, z1 - 2.6 - 3.4 * k), a, 1.3, ink)
    for t in (-2.3, 2.3):
        shell.beam(f(-2.6, s + t, z1), f(-4.2, s + t, under(180, 4.2)), 0.06, "steel")
ramp = []                                                             # 2층에서 광장으로 휘어 내려오는 콘크리트 경사로 [사진: 3루 쪽]
for k in range(25):
    t = k / 24
    d = 188.6 + 15.5 * t
    ramp.append((d, rim(d) + 2.5 + 2.2 * math.sin(math.pi * t) + 1.6 * t, DECK * (1 - t * t * (3 - 2 * t)) + 0.05))
for (d0, r0, h0), (d1, r1, h1) in zip(ramp, ramp[1:]):
    p0, p1, q0, q1 = (lambda o, h: at(r0 + o, d0, h0 + h)), (lambda o, h: at(r1 + o, d1, h1 + h)), None, None
    both(shell, [p0(0, 0), p0(3.4, 0), p1(3.4, 0), p1(0, 0)], "sajconc")
    for o in (0.0, 3.4):                                              # 난간벽과 옆보
        both(shell, [p0(o, -0.55), p1(o, -0.55), p1(o, 1.05), p0(o, 1.05)], "sajwall")
        both(shell, [p0(o - 0.1, 1.05), p0(o + 0.1, 1.05), p1(o + 0.1, 1.05), p1(o - 0.1, 1.05)], "sajrim")
for d, r, h in ramp[3:20:4]:                                          # 받침 기둥: 아래는 남색
    g, b = local(r + 1.7, d)
    if h > 1.2:
        shell.box(g(0, 0, (h - 0.1) / 2), (0.7, 0.7, h - 0.1), b, "sajrim")
        shell.box(g(0, 0, min(1.3, h - 0.3) / 2), (0.78, 0.78, min(1.3, h - 0.3)), b, "sajnavy")
for s in (-12.0, 12.0):                                               # 안쪽 벽의 벽돌 마감 [자료: 2025년 고침]
    shell.box(f(-4.6, s, 2.2), (0.2, 4.6, 4.4), a, "sajbrick")
for k in range(-6, 7):                                                # 1층 유리문
    if k % 4:
        shell.box(f(-4.8, 2.1 * k, 1.7), (0.12, 2.0, 3.0), a, "sajglass")
        shell.box(f(-4.72, 2.1 * k + 1.0, 1.7), (0.12, 0.1, 3.0), a, "steel")
for s in (-1, 1):                                                     # 매표소 창구와 구단 상점 [사진: 3루 쪽 붉은 상점 건물, 자리는 어림]
    for k in range(5):
        shell.box(f(-4.7, s * (17.5 + 2.6 * k), 1.9), (0.5, 2.2, 1.5), a, "sajglass")
        shell.box(f(-4.5, s * (17.5 + 2.6 * k), 2.95), (0.9, 2.3, 0.5), a, "sajnavy")
g, b = local(rim(157) + 8.5, 157)
shell.box(g(0, 0, 2.3), (6.5, 15.0, 4.6), b, "sajtruss")   # [2026 사진] 짙은 회색 건물
shell.box(g(3.3, 0, 1.75), (0.1, 13.6, 2.9), b, "sajglass")
shell.box(g(0, 0, 4.9), (6.9, 15.4, 0.6), b, "sajrubber")
shell.text("구단 상점", g(3.42, 0, 3.95), b, 0.95, "white")
shell.box(f(33.3, 0, 0.32), (3.4, 27.0, 0.64), a, "sajroofgray")         # 큰 글자의 받침
for k, ch in enumerate("사직야구장"):                                  # [사진] 사람보다 큰 회색 입체 글자. 두께를 주려고 여러 겹 겹친다
    for j in range(7):
        shell.text(ch, f(33.0 + 0.09 * j, 9.6 - 4.8 * k, 2.62), a, 4.3, "sajrim" if j == 6 else "sajtruss")
for k in range(3):                                                    # 광장에서 정문으로 오르는 계단 세 단
    shell.box(f(11.0 - 0.45 * k, 0, 0.07 + 0.075 * k), (1.0, 46.0, 0.14 + 0.15 * k), a, "sajstone")
shell.box(f(5.4, 0, 0.22), (10.0, 46.0, 0.44), a, "sajstone")
ENTRY_TREES = []
for s in (-1, 1):                                                     # 돌 화단과 소나무
    for o, u in ((33.0, 17.5), (27.0, 30.0), (14.0, 36.0)):
        shell.box(f(o, s * u, 0.65), (4.2, 5.2, 1.3), a, "sajstone")
        shell.box(f(o, s * u, 1.33), (3.7, 4.7, 0.10), a, "sajwood")
        ENTRY_TREES.append(f(o, s * u)[:2])
shell.box(f(31.0, 0, 0.11), (40.0, 66.0, 0.22), a, "sajbrickpave")    # 벽돌 바닥과 밝은 띠 [사진]
for o in range(8):
    shell.box(f(13.0 + 5.2 * o, 0, 0.222), (0.35, 66.0, 0.02), a, "paving")
for k in range(-6, 7):
    shell.box(f(31.0, 5.2 * k, 0.226), (40.0, 0.35, 0.02), a, "paving")
for k in range(-9, 10):                                               # 차를 막는 말뚝
    if abs(k) > 1:
        shell.beam(f(45.0, 3.2 * k, 0), f(45.0, 3.2 * k, 0.8), 0.22, "steel")
g, b = local(rim(203) + 17, 203)                                      # [자료] 광장 서쪽 녹지의 투수 동상 (높이 2.4m). 누구인지 적지 않는다
shell.box(g(0, 0, 0.6), (2.6, 2.2, 1.2), b, "sajstone")
bronze = lambda p, q, w: shell.beam(g(*p), g(*q), w, "sajbronze")
bronze((0.0, 0.0, 2.2), (0.1, 0.0, 3.0), 0.42)
bronze((0.0, 0.1, 2.2), (-0.75, 0.15, 1.25), 0.24)
bronze((0.0, -0.1, 2.2), (0.75, -0.1, 1.25), 0.24)
bronze((0.1, 0.2, 2.9), (-0.35, 0.75, 3.45), 0.17)
bronze((0.1, -0.2, 2.9), (0.75, -0.45, 2.75), 0.17)
bronze((0.15, 0.0, 3.05), (0.2, 0.0, 3.4), 0.30)


# --- 담장 ---
def fence(p, q, h, color, top=None, thick=0.3):
    dx, dy = q[0] - p[0], q[1] - p[1]
    n = math.hypot(dx, dy)
    ox, oy = dy / n * thick, -dx / n * thick
    for s, o in ((1, 0), (-1, 1)):
        u, v = (p[0] + ox * o, p[1] + oy * o), (q[0] + ox * o, q[1] + oy * o)
        g = [(*u, 0), (*v, 0), (*v, h), (*u, h)]
        shell.quad(*(g if s < 0 else g[::-1]), color)
    shell.quad((*p, h), (p[0] + ox, p[1] + oy, h), (q[0] + ox, q[1] + oy, h), (*q, h), top or color)


for p, q in zip(outfield, outfield[1:]):
    fence(p, q, WALL_H, "sajpad", "yellow")
side = [outfield[-1]] + FOUL_WALL
for k, (p, q) in enumerate(zip(side, side[1:])):
    if (p, q) in ((DUG1, DUG0), (DUG0, (-8.7, 19.3))) or q[0] == -18.0:   # 포수 뒤에는 옆벽이 없고 광고판만 선다 [2026-07 영상]
        continue
    h = WALL_H - 1.6 if k == 0 else 0.95 if p == (-8.7, 19.3) else 1.25   # 포수 뒤 특별석 앞벽은 낮다
    fence(p, q, h, "sajpad")
    fence((q[0], -q[1]), (p[0], -p[1]), h, "sajpad")
ring(shell, wall, front, 0.03, 0.03, "sajconc", **IN)
ring(shell, wall, lambda d: wall(d) + 0.82, WALL_H + 0.1, WALL_H + 0.1, "sajconc", d0=-T0, d1=T0)
for x, y in outfield[::2]:                                            # 쿠션 이음매
    k = 1 - 0.03 / math.hypot(x, y)
    shell.beam((x * k, y * k, 0.05), (x * k, y * k, WALL_H - 0.05), 0.05, "dark")
WORDS = ("사직", "부산", "SAJIK", "프로야구", "BUSAN", "2027 KBO", "홈런", "야구사랑", "STADIUM")
wall_ads = iter(ADS.get("wall", []))
for i in range(25):                                                   # [사진] 녹색 담장에 바로 적은 흰 글자. 실제 광고 대신 일반 낱말
    mid = -43 + 3.583 * i
    if abs(mid) < 4:
        continue
    (x0, y0), (x1, y1) = fence_at(mid - 0.5), fence_at(mid + 0.5)
    n = math.atan2(-(x1 - x0), y1 - y0)
    n = n if math.cos(n) * -x0 + math.sin(n) * -y0 > 0 else n + math.pi
    x, y = fence_at(mid)
    shell.box((x + math.cos(n) * 0.07, y + math.sin(n) * 0.07, 2.0), (0.12, 6.4, 2.5), n, "sajrubber")   # [2026년 사진] 검은 판
    if ADS:
        ad(next(wall_ads), (x + math.cos(n) * 0.32, y + math.sin(n) * 0.32, 2.0), n, 6.2, 2.41)   # 휜 담장에 끝이 묻히지 않게 조금 앞으로
        continue
    shell.text(WORDS[i % 9], (x + math.cos(n) * 0.16, y + math.sin(n) * 0.16, 2.0), n, (2.3, 2.05, 1.85)[i % 3] if len(WORDS[i % 9]) < 5 else 1.6, "white")
for d in (-43.2, -22.5, 22.5, 43.2, -5.6, 5.6):                             # 거리 표시
    r = FENCE[0][1] if abs(d) > 40 else lerp(FENCE, d) if abs(d) > 10 else lerp(FENCE, 0)
    (x0, y0), (x1, y1), (x, y) = fence_at(d - 0.5), fence_at(d + 0.5), fence_at(d)
    n = math.atan2(-(x1 - x0), y1 - y0)
    n = n if math.cos(n) * -x0 + math.sin(n) * -y0 > 0 else n + math.pi
    shell.text(f"{r:g}m", (x + math.cos(n) * 0.16, y + math.sin(n) * 0.16, 4.0), n, 0.85, "yellow")
for s in (-1, 1):                                                     # [사진] 폴대: 노란 기둥과 안쪽 그물. 높이 약 27m
    x, y = fence_at(45 * s, 0.15)
    shell.beam((x, y, 0), (x, y, 27.0), 0.42, "yellow")
    both(shell, [(x, y, 6.0), (x - 0.7, y - 0.7 * s, 6.0), (x - 0.7, y - 0.7 * s, 26.5), (x, y, 26.5)], "yellow")

# --- 백스크린과 전광판 [사진] ---
for k in range(6):                                                    # 담장 뒤로 한 단씩 높아지는 녹색 판
    x = lerp(FENCE, 0) + 0.5 + 1.5 * k
    z = WALL_H + 0.2 + 0.75 * k
    shell.box((x + 0.75, 0, z / 2), (1.5, 2 * EYE - 0.1, z), 0, "sajpad")
shell.box((lerp(FENCE, 0) + 0.62, 0, WALL_H + 1.25), (0.06, 2 * EYE - 0.4, 2.3), 0, "sajgreen")   # 아래쪽의 녹색 차폐막
for k in range(13):                                                   # [2026-06-11 사진] 화면 밑 녹색 구조물: 그물을 친 앞면의 기둥, 가로대, 비스듬한 살
    x, y, z0, z1 = lerp(FENCE, 0) + 0.45, -EYE + 2 * EYE * k / 12, WALL_H + 0.1, WALL_H + 3.5
    shell.beam((x, y, z0), (x, y, z1), 0.16, "sajgreen")
    if k < 12:
        y1 = y + EYE / 6
        for z in (z0 + 0.1, (z0 + z1) / 2, z1):
            shell.beam((x, y, z), (x, y1, z), 0.12, "sajgreen")
        for q0, q1 in ((y, y1), (y1, y)):                             # 엇갈린 살
            shell.beam((x - 0.04, q0, z0), (x - 0.04, q1, z1), 0.13, "sajtarp")
full_w, full_h, full_z = 43.0, 20.6, 8.4                              # [2026-06-11 사진] 전체 너비:높이 2.1, 화면 너비:높이 2.13
shell.box((BX + 1.3, 0, full_z + full_h / 2), (2.2, full_w, full_h), 0, "sajframe")
for k, (word, c) in enumerate((("2027 KBO", "sajrubber"), ("BUSAN", "sajgold"), ("프로야구", "sajgreen"))):   # [사진] 화면 아래 세 칸: 검정, 금색, 녹색 (2026년)
    y, w = (k - 1) * full_w / 3, full_w / 3
    shell.box((BX + 0.05, y, full_z + 1.80), (0.14, w - 0.08, 3.4), 0, c)
    if ADS:
        ad(ADS["bottom"][k], (BX - 0.05, y, full_z + 1.80), math.pi, w - 0.08, 3.4)
        continue
    shell.text(word, (BX - 0.05, y, full_z + 1.80), math.pi, 2.1, "white")
for s, c, word in ((-1, "sajboard", "부산사직"), (1, "sajblue", "야구의날")):      # 화면 왼쪽 빨강, 오른쪽 파랑 세로 판
    shell.box((BX + 0.05, s * 19.5, BOARD_Z + BOARD_H / 2), (0.14, 3.8, BOARD_H + 0.1), 0, c)
    if ADS:
        ad(ADS["side"][s > 0], (BX - 0.05, s * 19.5, BOARD_Z + BOARD_H / 2), math.pi, 3.8, BOARD_H + 0.1)
    for j, ch in enumerate("" if ADS else word):
        shell.text(ch, (BX - 0.05, s * 19.5, BOARD_Z + BOARD_H - 2.4 - 3.8 * j), math.pi, 2.2, "white")
    high = full_z + full_h + 1.0                                       # 양옆의 은색 철탑: 세 기둥을 3.5m 마다 삼각 테로 묶고 안쪽 기둥에 사다리 [2026-08-02 사진]
    posts = ((BX + 0.5, s * 21.9), (BX + 0.5, s * 23.5), (BX + 1.9, s * 22.7))
    for x, y in posts:
        shell.beam((x, y, 0), (x, y, high), 0.30, "sajtower")
        shell.beam((x, y, high), (x, y, high + 1.0), 0.07, "sajtower")
        shell.box((x, y, high - 10.5), (0.46, 0.46, 0.36), 0, "sajtower")
    for k in range(18):
        z = high - 1.0 - 1.75 * k
        if z < 0.5:
            break
        for u, v in ((0, 1), (1, 2), (2, 0))[k % 2:]:
            shell.beam((*posts[u], z), (*posts[v], z), 0.13 if k % 2 == 0 else 0.08, "sajtower")
    for j in (-0.18, 0.18):
        shell.beam((BX + 0.22, s * 22.05 + j, 8.0), (BX + 0.22, s * 22.05 + j, high - 0.6), 0.04, "sajtower")
    for k in range(int((high - 9.0) / 0.4)):
        shell.beam((BX + 0.22, s * 22.05 - 0.18, 8.2 + 0.4 * k), (BX + 0.22, s * 22.05 + 0.18, 8.2 + 0.4 * k), 0.03, "sajtower")
for side_, number, c, rim_c, y, z in ((-1, "11", "sajsky", "sajnavy", -22.7, full_z + 0.05), (1, "10", "sajplate", "sajplaterim", 22.45, full_z - 0.1)):
    # 영구결번 동판: 전광판 왼쪽 아래 11번(최동원), 오른쪽 아래 10번(이대호). 자리는 [2026-08-02 사진], 지름 1.8m 는 [이대호가 옆에 선 사진의 비율]
    e = lambda r, t, x: (x, y + r * math.cos(t), z + r * math.sin(t))
    x0 = BX - 0.16
    for i in range(48):
        t0, t1 = math.tau * i / 48, math.tau * (i + 1) / 48
        t = (t0 + t1) / 2
        if ADS:
            u0, v0, u1, v1 = ADS["uv"]["p" + number]
            for j, (r, q) in enumerate(((0, 0), (1, t1), (1, t), (1, t0))):
                AD_UV[len(shell.v) + j] = ((u0 + u1) / 2 + (u1 - u0) / 2 * r * math.cos(q), (v0 + v1) / 2 + (v1 - v0) / 2 * r * math.sin(q))
        shell.quad((x0, y, z), e(0.90, t1, x0), e(0.90, t, x0), e(0.90, t0, x0), "sajads" if ADS else c)
        for r0, x_0, r1, x_1 in ((0.87, x0, 0.87, x0 - 0.05), (0.87, x0 - 0.05, 0.92, x0 - 0.05), (0.92, x0 - 0.05, 0.92, x0 + 0.22)):      # 앞으로 조금 나온 테와 옆면
            both(shell, [e(r0, t0, x_0), e(r1, t0, x_1), e(r1, t1, x_1), e(r0, t1, x_0)], rim_c)
        both(shell, [(x0 + 0.22, y, z), e(0.92, t0, x0 + 0.22), e(0.92, t, x0 + 0.22), e(0.92, t1, x0 + 0.22)], "steel")
    if not ADS:
        shell.text(number, (x0 - 0.03, y, z), math.pi, 1.1, "sajboard" if number == "11" else "white")
    for h in (-0.5, 0.5):                                              # 철탑에 붙잡아 매는 가로대
        shell.beam((x0 + 0.26, y - 0.85, z + h), (x0 + 0.26, y + 0.85, z + h), 0.09, "steel")
        shell.beam((x0 + 0.26, y, z + h), (BX + 0.4, y, z + h), 0.09, "steel")
land_z, land_x = out_spot(0, LAND)[1], BX + 2.5                         # [2026-08-02 사진] 전광판 아래의 단: 낮은 턱과 검은 난간, 뒤는 콘크리트 벽
C0 = at(0, 0)[0]
for s in (-1, 1):
    for a, b in span(8.5, out_edges[10], 0.8):
        p, q = ((out_spot(e, LAND)[0], s * e) for e in (a, b))
        (pi, pa), (qi, qa) = p, q
        po, qo = ((land_x - C0) / math.cos(math.radians(e)) for e in (a, b))
        both(shell, [at(pi, pa, land_z), at(po, pa, land_z), at(qo, qa, land_z), at(qi, qa, land_z)], "sajaisle")
        both(shell, [at(pi, pa, land_z - 0.35), at(qi, qa, land_z - 0.35), at(qi, qa, land_z + 0.12), at(pi, pa, land_z + 0.12)], "sajrim")
        both(shell, [at(po, pa, land_z), at(qo, qa, land_z), at(qo, qa, 12.4), at(po, pa, 12.4)], "sajconc")
        for h in (0.55, 0.95):
            shell.beam(at(pi + 0.1, pa, land_z + h), at(qi + 0.1, qa, land_z + h), 0.05, "rail")
        shell.beam(at(pi + 0.1, pa, land_z), at(pi + 0.1, pa, land_z + 0.95), 0.05, "rail")
    e = s * out_edges[10]                                              # 옆 구역 좌석이 더 높으니 그 옆면을 막는다
    for k in range(LAND, out_rows(e)[1]):
        (r0, z0, _), (r1, _, _) = out_spot(e, k), out_spot(e, k + 1)
        both(shell, [at(r0, e, land_z - 0.3), at(r1, e, land_z - 0.3), at(r1, e, z0), at(r0, e, z0)], "sajconc")
    shell.box((BX + 0.75, s * 22.6, land_z + 0.13), (1.9, 2.1, 0.26), 0, "sajrim")      # 동판과 철탑을 받치는 흰 받침
top = full_z + full_h
shell.box((BX + 1.0, 0, top + 1.15), (0.9, 5.2, 2.0), 0, "black")      # 시계
shell.text("18:30", (BX + 0.5, 0, top + 1.15), math.pi, 2.15, "sajclock")
SIGN_Z, SIGN_W = top + 3.5, 16.4                                       # 틀 없이 세운 붉은 글자. 두 주탑 사이를 채우는 너비 [2026-08-02, 10-07 사진]
if not ADS.get("sign"):
    shell.text("BUSAN SAJIK", (BX + 0.9, 0, SIGN_Z), math.pi, 2.3, "sajsign")
bx = BX + 1.6                                                          # [2026-08-02 낮, 08-29·10-07 밤 사진] 글자 뒤에 선 현수교 모양의 은색 철골. 치수는 글자 너비 16.4m 에 맞춰 잰 값
def pylon(ys, high, rungs, lamp, whip):
    """세 기둥 탑. ys 는 앞의 두 기둥과 뒤 기둥의 자리, lamp 는 빨간 등이 달린 앞 기둥, whip 은 다른 앞 기둥 끝의 피뢰침 길이"""
    p, q, back = (bx, ys[0]), (bx, ys[1]), (bx + 0.95, ys[2])
    for (x, y), w, h in ((p, 0.19, high), (q, 0.19, high), (back, 0.14, high - 0.35)):
        shell.beam((x, y, top), (x, y, top + h), w, "sajtruss")
        shell.box((x, y, top + 0.05), (0.36, 0.36, 0.10), 0, "sajtruss")
    shell.beam((*back, top + high - 0.35), (*back, top + high + 0.75), 0.06, "sajtruss")
    for i, k in enumerate((p, q)):
        if i == lamp:
            shell.beam((*k, top + high), (*k, top + high + 1.15), 0.09, "sajtruss")
            shell.box((*k, top + high + 1.22), (0.24, 0.24, 0.16), 0, "sajbeacon")
        else:
            shell.beam((*k, top + high), (*k, top + high + min(whip, 1.0)), 0.09, "sajtruss")
            if whip > 1.0:
                shell.beam((*k, top + high + 1.0), (*k, top + high + whip), 0.035, "sajtruss")
    for z in rungs:                                                    # 세 기둥을 묶는 삼각 테
        for u, v in ((p, q), (q, back), (back, p)):
            shell.beam((*u, top + z), (*v, top + z), 0.08, "sajtruss")
OUTER = ((8.5, 7.45), (9.67, 5.4), (11.08, 4.1), (12.35, 3.25), (13.6, 2.77), (15.1, 2.45))      # 늘어진 줄이 지나는 자리 (옆, 높이)
INNER = ((7.05, 7.45), (6.2, 6.5), (5.34, 5.7), (4.4, 5.0), (3.57, 4.5), (2.7, 4.12), (1.6, 3.8), (0.0, 3.65))
for s in (-1, 1):
    pylon((s * 8.42, s * 7.14, s * 7.72), 7.9, (2.9, 5.2, 7.45), 1, 2.6)
    pylon((s * 16.4, s * 15.1, s * 15.65), 3.1, (2.45,), 0, 1.0)
    for line in (OUTER, INNER):
        for (y0, z0), (y1, z1) in zip(line, line[1:]):
            shell.beam((bx, s * y0, top + z0), (bx, s * y1, top + z1), 0.085, "sajtruss")
    for y, z in OUTER[1:5] + ((5.34, 5.7), (3.57, 4.5)):               # 줄에서 내려온 가는 기둥
        shell.beam((bx, s * y, top), (bx, s * y, top + z), 0.07, "sajtruss")
    for y in (5.34, 3.57, 1.75):                                       # 글자를 받치는 뒤쪽 기둥
        shell.beam((bx + 0.5, s * y, top), (bx + 0.5, s * y, top + 3.9), 0.09, "sajtruss")
    shell.beam((bx, s * 8.42, top + 3.12), (bx, s * 12.55, top + 3.12), 0.07, "sajtruss")
    shell.beam((bx, s * 7.14, top + 5.4), (bx, s * 5.34, top + 5.4), 0.07, "sajtruss")
    for j in (-0.09, 0.09):                                            # 안쪽 기둥의 사다리
        shell.beam((bx - 0.16, s * 6.98 + j, top + 0.3), (bx - 0.16, s * 6.98 + j, top + 7.3), 0.03, "sajtruss")
    for k in range(20):
        shell.beam((bx - 0.16, s * 6.98 - 0.09, top + 0.5 + 0.35 * k), (bx - 0.16, s * 6.98 + 0.09, top + 0.5 + 0.35 * k), 0.025, "sajtruss")
for x, z in ((0.0, 1.70), (0.5, 1.42), (0.0, 2.62), (0.5, 2.45), (0.0, 3.62)):      # 두 주탑을 잇는 가로대
    shell.beam((bx + x, -7.14, top + z), (bx + x, 7.14, top + z), 0.07, "sajtruss")
for y in (-0.85, -0.25, 0.28, 0.84):                                   # 마크를 받치는 가는 기둥 넷
    shell.beam((BX + 1.25, y, top + 1.9), (BX + 1.25, y, top + 5.9 - 0.5 * abs(y)), 0.05, "sajtruss")
for i in range(8):                                                    # 뒤쪽 철골 [사진: 항공]
    y = -21.0 + 6.0 * i
    shell.beam((BX + 2.2, y, 0), (BX + 2.2, y, full_z + full_h), 0.40, "steel")
    shell.beam((BX + 5.6, y, 5.0), (BX + 5.6, y, 22.0), 0.35, "steel")
    shell.beam((BX + 5.6, y, 22.0), (BX + 2.2, y, full_z + full_h - 0.5), 0.30, "steel")
    for k in range(4):
        z = 5.0 + 4.25 * k
        shell.beam((BX + (2.2 if k % 2 else 5.6), y, z), (BX + (5.6 if k % 2 else 2.2), y, z + 4.25), 0.18, "steel")
        if i < 7:
            shell.beam((BX + 5.6, y, z), (BX + 5.6, y + 6.0, z + 4.25), 0.18, "steel")
for z in (9.2, 13.5, 17.7, 22.0):
    shell.box((BX + 4.0, 0, z), (3.4, 43.0, 0.12), 0, "steel")
for s, row in ((-1, (("부산", "sajmint", "white"), ("사직", "yellow", "sajrubber"), ("SAJIK", "sajorange", "white"), ("프로야구", "white", "sajnavy"))),
               (1, (("부산", "sajmint", "white"), ("BUSAN", "white", "sajnavy"), ("2027 KBO", "white", "sajnavy"), ("야구사랑", "sajsky", "white")))):   # [2026년 사진] 색의 차례
    for j, (off, (word, c, ink)) in enumerate(zip((14.8, 21.0, 29.6, 39.0), row)):     # [사진] 외야 테두리 위에 줄지어 선 광고판. 왼쪽 넷, 오른쪽 넷
        d = s * off * 1.42
        f, a = local(rim(d) - 0.2, d, z_rim(d) + 1.2)
        shell.box(f(0.2, 0, 3.1), (0.5, 11.8, 5.6), a, "sajrim")
        shell.box(f(-0.08, 0, 3.1), (0.10, 11.4, 5.2), a, c)
        if ADS:
            ad(ADS["rim"][str(s)][j], f(-0.16, 0, 3.1), a + math.pi, 11.4, 5.2)
        else:
            shell.text(word, f(-0.16, 0, 3.1), a + math.pi, 2.4 if len(word) < 6 else 1.9, ink)
        for w in (-4.4, 0.0, 4.4):
            shell.beam(f(0.5, w, -1.0), f(0.5, w, 0.6), 0.25, "steel")
            shell.beam(f(2.2, w, -0.2), f(0.5, w, 5.0), 0.16, "steel")
for s in (-1, 1):                                                     # [사진] 광고판 아래 테두리 안쪽을 따라 이어지는 검은 띠와 흰 글자
    e = sorted((s * 16.0, s * 64.0))
    band(shell, lambda d: rim(d) - TOP - 0.06, lambda d: z_rim(d) - 0.35, lambda d: z_rim(d) + 1.12, "sajrubber", d0=e[0], d1=e[1])
    for k in range(10):
        d = s * (19.0 + 4.6 * k)
        f, a = local(rim(d) - TOP - 0.1, d, z_rim(d) + 0.38)
        shell.text(ADS.get("band") or WORDS[(k * 2 + 1) % 9], f(0, 0, 0), a + math.pi, 0.62 if ADS else 0.95, "white")

# --- 조명탑 여섯 기 [사진: 흰 격자 기둥 위에 뒤집힌 피라미드] ---
LIGHTS = [(s * d) % 360 for d in (30.5, 88.0, 147.0) for s in (1, -1)]
for d in LIGHTS:
    f, a = local(rim(d) + 6.5, d)
    neck, top, half = 32.5, 41.0, 6.4
    if home(d) < 60:
        neck, top = 39.0, 47.0
    for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):                  # [사진] 가새 없이 곧은 흰 강관 네 개와 가로대
        shell.beam(f(u * 0.95, v * 1.15, 0), f(u * 0.95, v * 1.15, neck + 1.5), 0.50, "sajrim")
    for k in range(1, int(neck / 4.2) + 1):
        z = 4.2 * k
        for v in (-1.15, 1.15):
            shell.beam(f(-0.95, v, z), f(0.95, v, z), 0.20, "sajrim")
        for u in (-0.95, 0.95):
            shell.beam(f(u, -1.15, z), f(u, 1.15, z), 0.20, "sajrim")
    to_mound = math.atan2(0 - f(0, 0)[1], 25 - f(0, 0)[0]) - a
    high = top - neck
    levels = [(neck, 2.0), (neck + high * 0.30, half * 0.70), (neck + high * 0.64, half * 1.08), (neck + high * 0.95, half * 0.60), (top + 0.5, 0.1)]   # 여섯 모 깔때기, 위는 낮은 고깔
    FLAT = 0.36                                                       # [사진] 앞뒤로 얕은 머리: 그라운드 쪽 깊이는 너비의 36%
    def g(r, t, z):
        u, v = r * math.cos(t - to_mound) * FLAT, r * math.sin(t - to_mound)
        return f(u * math.cos(to_mound) - v * math.sin(to_mound), u * math.sin(to_mound) + v * math.cos(to_mound), z)
    for (z0, r0), (z1, r1) in zip(levels, levels[1:]):
        for i in range(12):
            t0, t1 = to_mound + math.tau * i / 12, to_mound + math.tau * (i + 1) / 12
            shell.beam(g(r0, t0, z0), g(r1, t0, z1), 0.15 if i % 2 == 0 else 0.10, "sajrim")
            shell.beam(g(r0, t0, z0), g(r1, t1, z1), 0.08, "sajrim")
            shell.beam(g(r1, t0, z1), g(r1, t1, z1), 0.15, "sajrim")
    edge = lambda z: lerp([(h, r) for h, r in levels], z)
    for row in range(9):                                               # 그라운드를 보는 면을 가득 채운 등 [사진]
        z = neck + high * (0.06 + 0.10 * row)
        r = edge(z) + 0.15
        n = max(3, int(r * math.radians(230) / 1.42))
        for i in range(n):
            t = to_mound + math.radians(-115 + 230 * (i + 0.5) / n)
            p = g(r, t, z)
            t = to_mound + math.remainder(t - to_mound, math.tau) * 0.55   # 등은 그라운드 쪽을 본다
            shell.box(p, (0.32, 0.54, 0.48), t + a, "sajlamp")
            shell.box((p[0] + math.cos(t + a) * 0.20, p[1] + math.sin(t + a) * 0.20, p[2]), (0.06, 0.45, 0.39), t + a, "lamp")


# --- 파울 지역: 더그아웃과 불펜 [사진] ---
def along(p, q, s):
    """선 p→q 를 따라 (나아간 거리, 바깥, 높이) 자리와 방향"""
    n = math.dist(p, q)
    ux, uy = (q[0] - p[0]) / n, (q[1] - p[1]) / n
    ox, oy = (-uy, ux) if -uy * (-40) + ux * p[1] > 0 else (uy, -ux)
    if ox * (p[0] - 25) + oy * p[1] < 0:
        ox, oy = -ox, -oy
    return (lambda u, o, z: (p[0] + ux * u + ox * o, (p[1] + uy * u + oy * o) * s, z)), math.atan2(uy * s, ux), math.atan2(-oy * s, -ox), n


for s in (1, -1):
    name = "1루" if s > 0 else "3루"
    g, yaw, inward, n = along(DUG0, DUG1, s)           # 더그아웃: 약 19m. [2026-05-01, 07-28, 09-05, 09-20 사진]
    a, gate = 3.4, 6.0                                                # 지붕이 시작하는 곳, 앞 난간이 시작하는 곳 (그 사이는 드나드는 문)
    c, w = (a + n) / 2, n - a
    shell.box(g(c, 2.75, 3.16), (w, 5.0, 0.14), yaw, "sajdug")
    shell.box(g(c, 0.16, 2.92), (w, 0.14, 0.70), yaw, "sajplush")
    shell.box(g(c, 2.70, 3.26), (w, 5.1, 0.06), yaw, "sajcream")       # 지붕 윗면은 크림색
    shell.box(g(c, 4.7, 1.55), (w, 0.1, 3.1), yaw, "sajpad")
    shell.box(g(c, 2.8, 0.07), (w, 5.0, 0.08), yaw, "sajrubber")
    for u in (a, n - 0.1):
        shell.box(g(u, 2.8, 1.55), (0.2, 5.0, 3.1), yaw, "sajdug")
    if ADS:
        for k in range(3):                                            # 지붕 앞의 광고 띠
            ad("d_band", g(a + w * (k + 0.5) / 3, 0.06, 2.92), inward, w / 3, 0.68)
        for k in range(3):                                            # 뒷벽의 바둑무늬 배경막
            ad("d_back", g(a + w * (k + 0.5) / 3, 4.62, 2.07), inward, w / 3, 1.94)
    else:
        shell.text(f"{name} 더그아웃", g(c, 0.05, 2.92), inward, 0.46, "white")
    shell.box(g(c, 2.55, 3.075), (w - 0.4, 4.5, 0.03), yaw, "sajrim")   # [더그아웃 안 사진] 흰 천장판과 네모난 작은 등
    for k in range(6):
        for o in (1.5, 3.3):
            shell.box(g(a + w * (k + 0.5) / 6, o, 3.05), (0.42, 0.26, 0.03), yaw, "lamp")
    shell.box(g(c, 4.45, 0.62), (w - 0.4, 0.34, 0.95), yaw, "sajgreen")   # 배경막 아래의 녹색 턱
    shell.box(g((gate + n) / 2, 0.16, 1.16), (n - gate, 0.24, 0.20), yaw, "sajrubber")      # 검은 쿠션을 씌운 앞 난간, 윗면은 밝다
    shell.box(g((gate + n) / 2, 0.16, 1.27), (n - gate, 0.26, 0.03), yaw, "sajrim")
    if ADS:
        for k in range(3):
            ad("d_rail", g(gate + (n - gate) * (k + 0.5) / 3, 0.02, 1.16), inward, (n - gate) / 3, 0.17)
    shell.box(g((gate + n) / 2, 0.16, 0.10), (n - gate, 0.18, 0.20), yaw, "sajkhaki")
    for z, h in ((1.12, 0.16), (0.10, 0.20)):                          # 세로판 옆의 올리브색 문짝
        shell.box(g(a + 0.75, 0.16, z), (1.3, 0.20, h), yaw, "sajkhaki")
    for u in (a + 0.2, a + 0.55, a + 0.9, a + 1.28):
        shell.box(g(u, 0.16, 0.60), (0.16 if a + 0.3 < u < a + 1.2 else 0.26, 0.16, 0.90), yaw, "sajkhaki")
    for k in range(8):
        shell.box(g(gate + 0.12 + (n - gate - 0.24) * k / 7, 0.16, 0.56), (0.24 if k else 0.34, 0.18, 1.02), yaw, "sajkhaki")
    for k in (5, 6):                                                  # 외야 쪽 두 칸은 난간 바로 뒤에 흰 의자 셋씩
        u = gate + 0.12 + (n - gate - 0.24) * (k + 0.5) / 7
        for j in (-0.52, 0.0, 0.52):
            shell.box(g(u + j, 1.05, 0.46), (0.48, 0.46, 0.05), yaw, "sajrim")
            shell.box(g(u + j, 0.80, 0.72), (0.48, 0.05, 0.42), yaw, "sajrim")
        shell.box(g(u, 1.05, 0.28), (1.4, 0.08, 0.30), yaw, "steel")
    shell.box(g((gate + n) / 2, 3.75, 0.24), (n - gate, 1.3, 0.28), yaw, "sajnavy")      # [더그아웃 안 사진] 남색 단 위에 파란 어깨의 높은 의자
    for k in range(13):
        u = gate + (n - gate) * (k + 0.5) / 13
        shell.box(g(u, 3.55, 0.66), (0.56, 0.56, 0.16), yaw, "sajplush")
        shell.box(g(u, 3.55, 0.46), (0.24, 0.30, 0.22), yaw, "steel")
        for j in (-0.27, 0.27):
            shell.box(g(u + j, 3.55, 0.74), (0.08, 0.50, 0.12), yaw, "sajnavy")
        for w_, z0, z1, n_ in ((0.50, 0.74, 1.16, 2), (0.56, 1.16, 1.44, 1), (0.34, 1.44, 1.64, 0)):   # 등받이: 몸통, 어깨, 머리
            shell.box(g(u, 3.86, (z0 + z1) / 2), (w_, 0.12, z1 - z0), yaw, ("sajplush", "sajsky", "sajplush")[n_])
            if ADS:
                ad(f"chair{n_}", g(u, 3.78, (z0 + z1) / 2), inward, w_, z1 - z0)
    for k in range(5):                                                # 가운데 줄: 검은 등받이에 구멍 뚫린 은색 자리의 긴 의자, 사이마다 밝은 나무 상자
        u0 = gate + 0.3 + (n - gate - 0.5) * k / 5
        shell.box(g(u0 + 0.85, 2.35, 0.50), (1.55, 0.50, 0.05), yaw, "steel")
        shell.box(g(u0 + 0.85, 2.62, 0.82), (1.55, 0.07, 0.42), yaw, "sajplush")
        shell.box(g(u0 + 0.85, 2.25, 0.54), (1.50, 0.34, 0.04), yaw, "sajplush")
        for j in (0.05, 0.85, 1.65):
            shell.box(g(u0 + j, 2.35, 0.36), (0.05, 0.46, 0.60), yaw, "steel")
        shell.box(g(u0 + 2.05, 2.35, 0.38), (0.62, 0.60, 0.60), yaw, "sajpine")
        for j in (-0.29, 0.29):
            shell.box(g(u0 + 2.05 + j, 2.35, 0.73), (0.04, 0.60, 0.10), yaw, "sajpine")
        shell.box(g(u0 + 2.05, 2.63, 0.73), (0.62, 0.04, 0.10), yaw, "sajpine")
    shell.box(g(gate + 3.2, 1.0, 0.38), (1.9, 0.5, 0.55), yaw, "sajgreen")            # 난간 안쪽에 놓인 녹색 상자
    for z in (3.65, 4.10):                                            # 지붕 뒤의 난간
        shell.beam(g(a, 5.1, z), g(n - 0.1, 5.1, z), 0.05, "sajgreen")
    for k in range(13):
        u = a + (w - 0.1) * k / 12
        shell.beam(g(u, 5.1, 3.1), g(u, 5.1, 4.10), 0.045, "sajgreen")
    shell.box(g(0.2, 1.32, 1.65), (4.4, 0.16, 3.3), yaw, "sajnavy")    # 홈 쪽 옆의 남색 벽: 불꽃 문장과 갈매기
    shell.box(g(a - 0.5, 0.45, 1.60), (1.0, 0.7, 3.2), yaw, "sajviolet")
    if ADS:
        ad("d_emblem", g(0.2, 1.20, 1.65), inward, 4.3, 3.2)
        ad("d_panel", g(a - 0.5, 0.07, 1.60), inward, 0.98, 3.1)
    h_, yaw_, _, m = along((-13.5, 6.3), (-8.7, 19.3), s)              # 홈 뒤 특별석 앞의 올리브색 쿠션 벽
    for k in range(10):
        shell.box(h_(m * (k + 0.5) / 10, -0.03, 0.54), (m / 10 - 0.03, 0.22, 1.06), yaw_, "sajkhaki")
    g, yaw, inward, n = along(PEN0, PEN1, s)           # 불펜: 녹색 벽으로 두른 약 28 x 6m
    u0, u1, o0, o1 = 0.1, 28.1, 0.2, 5.6
    mu, mo = (u0 + u1) / 2, (o0 + o1) / 2
    shell.box(g(mu, mo, 0.06), (u1 - u0, o1 - o0, 0.08), yaw, "turf")
    shell.box(g(mu, o1, 1.6), (u1 - u0 + 0.4, 0.14, 3.2), yaw, "sajgreen")
    for u in (u0, u1):
        shell.box(g(u, mo, 1.0), (0.12, o1 - o0, 2.0), yaw, "sajgreen")
        both(shell, [g(u, o0, 2.0), g(u, o1, 2.0), g(u, o1, 4.2), g(u, o0, 4.2)], "net")
        shell.beam(g(u, o0, 4.2), g(u, o1, 4.2), 0.07, "rail")
        shell.beam(g(u, o1, 0), g(u, o1, 4.2), 0.10, "rail")
    for o in (mo - 1.6, mo + 1.6):
        shell.box(g(u0 + 2.8, o, 0.14), (2.8, 1.8, 0.16), yaw, "dirt")
        shell.box(g(u0 + 2.8, o, 0.23), (0.15, 0.61, 0.04), yaw, "white")
        shell.box(g(u0 + 21.24, o, 0.11), (1.8, 1.9, 0.04), yaw, "dirt")
        shell.box(g(u0 + 21.24, o, 0.14), (0.43, 0.43, 0.03), yaw, "white")
    shell.box(g(mu, o1 - 0.7, 0.45), (8.0, 0.45, 0.08), yaw, "bench")
    shell.text(f"{name} 불펜", g(mu, o1 - 0.2, 2.2), inward, 0.9, "white")
    for k in range(10):
        u = u0 + (u1 - u0) * k / 9
        shell.beam(g(u, o0, 1.2), g(u, o0, 4.2), 0.08, "rail")
    both(shell, [g(u0, o0, 1.25), g(u1, o0, 1.25), g(u1, o0, 4.2), g(u0, o0, 4.2)], "net")
    for k in range(1, 7):                                             # 그물의 가로줄
        shell.beam(g(u0, o0, 1.25 + 0.42 * k), g(u1, o0, 1.25 + 0.42 * k), 0.018, "rail")
    for k in range(1, 50):
        shell.beam(g(u0 + 0.5 * k, o0, 1.25), g(u0 + 0.5 * k, o0, 4.2), 0.015, "rail")
    shell.beam(g(u0, o0, 4.2), g(u1, o0, 4.2), 0.07, "rail")
    g, yaw, inward, n = along(DUG1, PEN0, s)
    shell.box(g(n * 0.40, 2.6, 2.75), (n * 0.62, 2.6, 0.08), yaw, "sajmint")   # 옅은 청록 가림막
    for u in (n * 0.11, n * 0.69):
        for o in (1.4, 3.8):
            shell.beam(g(u, o, 1.0), g(u, o, 2.75), 0.06, "steel")
    g, yaw, inward, n = along(DUG1, PEN0, s)                           # [2026-08-06 사진] 더그아웃과 불펜 사이의 녹색 중계 카메라 자리
    shell.box(g(n / 2, 2.0, 0.5), (n - 0.3, 3.6, 1.0), yaw, "sajconc")
    for o in (0.3, 3.8):
        shell.box(g(n / 2, o, 1.0), (n - 0.2, 0.12, 2.0), yaw, "sajgreen")
    for u in (0.3, n - 0.3):
        shell.beam(g(u, 0.3, 0), g(u, 0.3, 3.2), 0.10, "sajgreen")
        shell.beam(g(u, 3.8, 0), g(u, 3.8, 3.2), 0.10, "sajgreen")
        shell.beam(g(u, 0.3, 3.2), g(u, 3.8, 3.2), 0.10, "sajgreen")
    for k in range(2):
        u = n * (0.32 + 0.36 * k)
        shell.beam(g(u, 1.8, 1.0), g(u, 1.8, 2.3), 0.10, "sajrubber")
        shell.box(g(u, 1.8, 2.5), (0.35, 0.9, 0.40), yaw, "sajrubber")

# 1루 응원단상 [2026-08-06 사진]: 불펜 뒷벽 바로 뒤에 길게 깐 흰 바닥, 양 끝의 검은 스피커, 앞쪽의 낮은 난간. 길이 약 22m, 폭 4m
ST0, ST1 = 98.0, 122.5
lift = lambda d: z_front(d) + 1.0
ring(shell, lambda d: rear(d) + 0.08, lambda d: front(d) - 0.35, lift, lift, "sajstage", d0=ST0, d1=ST1, step=0.75)
band(shell, lambda d: front(d) - 0.35, z_front, lift, "sajrim", False, d0=ST0, d1=ST1, step=0.75)
for e in (ST0, ST1):
    both(shell, [at(rear(e) + 0.25, e, z_front(e)), at(front(e) - 0.35, e, z_front(e)), at(front(e) - 0.35, e, lift(e)), at(rear(e) + 0.25, e, lift(e))], "sajrim")
mid_ = lambda d: (rear(d) + front(d)) / 2
for e, word in ((104.0, "사직"), (112.5, "부산")):                       # 바닥의 빨간 동그라미와 글자: 실제 광고 대신 일반 낱말
    f, a = local(mid_(e), e, lift(e))
    for i in range(20):
        t0, t1 = math.tau * i / 20, math.tau * (i + 1) / 20
        shell.quad(f(0.70 * math.cos(t0), 0.70 * math.sin(t0), 0.015), f(0.95 * math.cos(t0), 0.95 * math.sin(t0), 0.015), f(0.95 * math.cos(t1), 0.95 * math.sin(t1), 0.015), f(0.70 * math.cos(t1), 0.70 * math.sin(t1), 0.015), "sajboard")
for e in (ST0 + 0.9, 108.2, ST1 - 0.9):                                 # 스피커 묶음
    f, a = local(rear(e) + 0.95, e, lift(e))
    for w in (-0.55, 0.55):
        for h in (0.45, 1.35):
            shell.box(f(0, w, h), (0.85, 0.95, 0.88), a, "sajrubber")
for e in (101.0, 116.5):                                              # 녹색 덮개를 씌운 장비
    f, a = local(front(e) - 1.0, e, lift(e))
    shell.box(f(0, 0, 0.45), (0.9, 2.2, 0.9), a, "sajtarp")
f, a = local(rear(241.0) + 1.5, 241.0, z_front(241.0))                  # 3루 원정 응원단상: 작은 흰 단
shell.box(f(0, 0, 0.22), (2.4, 3.8, 0.44), a, "sajstage")
shell.box(f(0.4, 1.2, 0.8), (0.8, 0.8, 0.8), a, "sajrubber")

for s in (1, -1):                                                     # [2026-08-06 사진] 홈 뒤 양옆의 청록 차양: 관중석 앞벽에서 그라운드 쪽으로 낮아진다
    fr, bk = [(-8.6, 19.2), (-13.4, 6.4)], [(-15.6, 22.2), (-18.6, 6.8)]
    up = lambda v, z: (v[0], v[1] * s, z)
    both(shell, [up(fr[0], 2.95), up(fr[1], 2.95), up(bk[1], 3.90), up(bk[0], 3.90)], "sajtarp")
    both(shell, [up(fr[0], 2.60), up(fr[1], 2.60), up(fr[1], 2.97), up(fr[0], 2.97)], "sajtarp")
    for f_, b_ in zip(fr, bk):
        both(shell, [up(f_, 2.60), up(b_, 3.55), up(b_, 3.92), up(f_, 2.97)], "sajtarp")
    # 포수 바로 뒤 특별석 91석 (1루 39, 3루 52) [2026-03-15 기사와 구단 사진]: 차양 아래 짙은 남색 가죽 의자 세 줄, 뒤의 통로, 창이 난 녹색 뒷벽, 검은 철골
    g, yaw, inward, n = along((-13.5, 6.3), (-8.7, 19.3), s)           # u 는 홈 뒤에서 더그아웃 쪽, o 는 관중석 쪽
    g = (lambda g0: lambda u, o, z: g0(u, o, z))(g)
    wallback = lambda u: 5.15 + 1.25 * u / n
    for o0, o1, z in ((0.15, 1.75, 0.25), (1.75, 2.85, 0.55), (2.85, None, 0.85)):      # 세 단의 바닥
        a_, b_ = (o1 or wallback(0.0)), (o1 or wallback(n))
        both(shell, [g(0.0, o0, z), g(0.0, a_, z), g(n, b_, z), g(n, o0, z)], "sajwoodbrown")
        both(shell, [g(0.0, o0, 0.0), g(n, o0, 0.0), g(n, o0, z), g(0.0, o0, z)], "sajconc")
    for r_, (o, z) in enumerate(((1.15, 0.25), (2.30, 0.55), (3.40, 0.85))):
        many = 13 if s > 0 else (18, 17, 17)[r_]
        wide = min(0.86, (n - 0.8) / many)
        for k in range(many):
            u = n / 2 + (k - (many - 1) / 2) * wide
            w = wide - 0.08
            shell.box(g(u, o, z + 0.36), (w - 0.14, 0.50, 0.20), yaw, "sajplush")
            shell.box(g(u, o + 0.27, z + 0.66), (w, 0.14, 0.86), yaw, "sajplush")
            shell.box(g(u, o + 0.02, z + 0.14), (w - 0.2, 0.40, 0.28), yaw, "sajrubber")
            for e in (-1, 1):
                shell.box(g(u + e * (w / 2 - 0.04), o - 0.02, z + 0.40), (0.08, 0.52, 0.42), yaw, "sajplush")
        seat_count["포수 뒤"] = seat_count.get("포수 뒤", 0) + many
    both(shell, [g(0.0, wallback(0.0), 0.0), g(n, wallback(n), 0.0), g(n, wallback(n), 3.85), g(0.0, wallback(0.0), 3.85)], "sajgreen")
    for k in range(6):                                                # 뒷벽의 창
        u0, u1 = n * (k + 0.12) / 6, n * (k + 0.88) / 6
        both(shell, [g(u0, wallback(u0) - 0.06, 1.95), g(u1, wallback(u1) - 0.06, 1.95), g(u1, wallback(u1) - 0.06, 3.0), g(u0, wallback(u0) - 0.06, 3.0)], "sajglass")
    for u in (0.0, n):                                                # 옆의 낮은 벽
        both(shell, [g(u, 0.1, 0.0), g(u, wallback(u), 0.0), g(u, wallback(u), 1.25), g(u, 0.1, 1.25)], "sajpad")
    for k in range(5):                                                # 검은 기둥 두 줄과 지붕 밑 철골
        u = 0.1 + (n - 0.2) * k / 4
        shell.beam(g(u, 0.30, 0.0), g(u, 0.30, 2.98), 0.14, "sajrubber")
        shell.beam(g(u, 4.05, 0.4), g(u, 4.05, 3.40), 0.14, "sajrubber")
        shell.beam(g(u, 0.30, 2.80), g(u, wallback(u) - 0.1, 3.55), 0.10, "sajrubber")
    for o, z in ((0.30, 2.80), (2.2, 3.00), (4.05, 3.28)):
        shell.beam(g(0.0, o, z), g(n, o, z), 0.09, "sajrubber")
for i, (p, q) in ((1, ((-13.9, -3.25), (-13.9, 5.65))),):   # 양옆 차양의 앞선과 나란하고 1루 쪽으로 치우쳐 있다 [2026-08-06 항공, 2026-07 영상]
    # [자료] 2026년에 LED 로 바뀐 홈 뒤 하단 광고판. 낱말은 일반 낱말
    n, yaw = math.dist(p, q), math.atan2(q[1] - p[1], q[0] - p[0])
    face = yaw - math.pi / 2
    mid = ((p[0] + q[0]) / 2 + math.cos(face) * 0.2, (p[1] + q[1]) / 2 + math.sin(face) * 0.2)
    shell.box((*mid, 0.72), (n - 0.1, 0.10, 0.96), yaw, "sajrubber" if ADS else "sajblue")
    if ADS:                                                           # [2026-08-02 경기 영상] 아래 큰 LED, 가운데 LED, 맨 위 고정판
        # [2026시즌 중계 화면] 아래 LED 세 칸(8.9m), 그 위에 좁은 두 줄(6.9m). 타자 키로 잰 값
        fx = mid[0] + math.cos(face) * 0.07
        shell.box((p[0] - 0.12, mid[1], 0.90), (0.40, n + 0.1, 1.80), 0, "sajrubber")
        for key, y, z, w, h in ADS["home"]:                           # y 는 투수 쪽에서 본 오른쪽이 +
            ad(key, (fx, mid[1] - y, z), face, w, h)
        for y in (mid[1] - 3.95, mid[1] + 3.95):                                       # 좁은 두 줄 옆의 검은 스피커 상자
            shell.box((p[0] + 0.12, y, 1.33), (0.16, 0.7, 0.72), 0, "sajrubber")
            for j in (-0.17, 0.17):
                shell.box((p[0] + 0.22, y + j, 1.36), (0.03, 0.09, 0.09), 0, "sajrim")
        wx = max(at(rear(180.0 + e), 180.0 + e)[0] for e in (-6.2, 0.0, 6.2)) + 0.10      # 관중석 바로 아래의 어두운 유리 방. 3루 쪽은 불 켜진 기록실
        pane = lambda y0, y1, z0, z1, c, k=0.0: both(shell, [(wx + k, y0, z0), (wx + k, y1, z0), (wx + k, y1, z1), (wx + k, y0, z1)], c)
        pane(-6.3, 6.3, 0.0, 1.62, "sajrubber")
        pane(-6.3, 6.3, 1.60, 3.55, "sajnight")
        pane(-6.0, -1.05, 1.95, 2.75, "sajroom", 0.02)
        pane(-0.85, -0.42, 1.72, 2.75, "sajroom", 0.02)
        for y0, y1, z0, z1, c in ((-2.35, -2.05, 2.45, 2.72, "sajblue"), (-3.1, -2.5, 1.97, 2.12, "sajrubber"), (-1.9, -1.5, 1.97, 2.16, "sajrim"), (-5.2, -4.4, 1.97, 2.15, "sajrubber"), (-6.0, -1.05, 1.90, 1.97, "sajwoodbrown")):
            pane(y0, y1, z0, z1, c, 0.05)
        for y, w in ((-6.25, 0.14), (-3.6, 0.10), (-0.95, 0.16), (-0.32, 0.22), (1.92, 0.42), (3.06, 0.24), (4.6, 0.22), (6.25, 0.14)):
            shell.box((wx + 0.06, y, 2.55), (0.14, w, 1.90), 0, "sajrubber")
        shell.box((wx + 0.06, 0, 1.66), (0.14, 12.6, 0.12), 0, "sajrubber")
        both(shell, [(wx + 1.0, -6.3, 3.55), (wx + 1.0, 6.3, 3.55), (wx - 0.1, 6.3, 3.92), (wx - 0.1, -6.3, 3.92)], "sajtarp")   # 난간 바로 밑의 좁은 청록 차양
        both(shell, [(wx + 1.0, -6.3, 3.28), (wx + 1.0, 6.3, 3.28), (wx + 1.0, 6.3, 3.57), (wx + 1.0, -6.3, 3.57)], "sajtarp")
        continue
    shell.text(("BUSAN", "2027 KBO", "SAJIK")[i], (mid[0] + math.cos(face) * 0.07, mid[1] + math.sin(face) * 0.07, 0.72), face, 0.62, "white")
net_line = [PEN0, DUG1, DUG0, (-13.9, 6.1)]                             # 보호 그물. 포수 뒤에는 기둥이 없다 [2026-07 영상, 2026-08-06 항공]
net_line = net_line + [(x, -y) for x, y in net_line[::-1]]
for p, q in zip(net_line, net_line[1:]):
    both(shell, [(p[0] - 0.2, p[1], 1.2), (q[0] - 0.2, q[1], 1.2), (q[0] - 0.2, q[1], 11.5), (p[0] - 0.2, p[1], 11.5)], "net")
    shell.beam((p[0] - 0.2, p[1], 11.5), (q[0] - 0.2, q[1], 11.5), 0.04, "dark")
for x, y in net_line:
    if abs(y) > 10:
        shell.beam((x - 0.2, y, 0), (x - 0.2, y, 11.7), 0.22, "dark")
for s in (1, -1):                                                     # 1·3루 쪽 그물: 기둥이 폴대까지 이어진다
    pts = [PEN0, (14.4, 36.9), (25.5, 43.9), (35.5, 49.9), (47.0, 56.0), (56.0, 61.7), (65.0, 66.8)]   # 불펜 뒤쪽 벽을 따라간다
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        both(shell, [(x0, y0 * s, 1.2), (x1, y1 * s, 1.2), (x1, y1 * s, 10.5), (x0, y0 * s, 10.5)], "net")
        shell.beam((x0, y0 * s, 10.5), (x1, y1 * s, 10.5), 0.04, "dark")
    for x, y in pts[1:]:
        shell.beam((x, y * s, 0), (x, y * s, 14.5), 0.24, "dark")

# --- 그라운드: 높이는 KbuStadium.cpp 의 판 사이에 끼운다 ---
TRACK = 4.6                                                           # [사진] 담장을 따라 도는 갈색 흙 띠
for p, q in zip(outfield, outfield[1:]):
    g = lambda t: tuple(k * (1 - TRACK / math.hypot(*t)) for k in t)
    field.quad((*g(p), 0.012), (*p, 0.012), (*q, 0.012), (*g(q), 0.012), "sajwarn")
ragged = random.Random(26)
for r0, reach, part in ((2.80, 0.75, 1.0), (3.75, 0.45, 0.45), (4.5, 0.35, 0.22)):   # [2026-08-06 사진] 마운드 둘레에 닳은 잔디: 안쪽은 이어지고 바깥으로 갈수록 드문드문하다
    for i in range(160):
        if ragged.random() > part:
            continue
        t0, t1 = math.tau * i / 160, math.tau * (i + 1) / 160
        a_, b_ = (r0 + (ragged.uniform(0.0, 0.35) if part < 1 else 0.0)), r0 + reach * ragged.uniform(0.45, 1.25)
        g = lambda r, t: (18.44 + r * math.cos(t), r * math.sin(t), 0.0092)
        if b_ > a_ + 0.05:
            field.quad(g(a_, t0), g(b_, t0), g(b_, t1), g(a_, t1), "sajworn")


def plate(points, z, c):
    q = [(x, y, z) for x, y in points]
    area = sum(q[k][0] * q[(k + 1) % 4][1] - q[(k + 1) % 4][0] * q[k][1] for k in range(4))
    field.quad(*(q if area > 0 else q[::-1]), c)


for s in (1, -1):
    spot = lambda u, o: ((u - o) * math.sqrt(0.5), (u + o) * math.sqrt(0.5) * s)
    line = lambda u0, o0, u1, o1: plate([spot(u0, o0), spot(u1, o0), spot(u1, o1), spot(u0, o1)], 0.017, "white")
    line(20.4, 5.4, 26.5, 5.56)                                       # 코치석 [사진: 자리]
    line(20.4, 5.4, 20.56, 8.8)
    line(26.34, 5.4, 26.5, 8.8)
    if s > 0:
        line(13.7, 0.84, 27.4, 0.96)                                  # 1루 주자 길
    if ADS:                                                           # [2026-08-02 사진] 3루 쪽과 1루 쪽 파울 지역의 흰 글자
        continue
    field.flat("SAJIK" if s > 0 else "BUSAN", (6.6, 13.2 * s, 0.016), math.radians(45) if s > 0 else math.radians(135), 3.4, "white")   # [사진] 파울 지역의 흰 글자

for s, key in ((-1, "sajgrassl"), (1, "sajgrassr")):                     # [사진] 외야 좌우는 가운데와 다른 방향으로 깎는다
    near_ = lambda d: 18.44 * math.cos(math.radians(d)) + math.sqrt(29.05 ** 2 - (18.44 * math.sin(math.radians(d))) ** 2)
    for i in range(32):
        d0, d1 = 13.0 + i, 14.0 + i
        ray = lambda d, t: (near_(d) + (lerp(FENCE, d * s) - 2.0 - near_(d)) * t)
        pos = lambda d, t: (ray(d, t) * math.cos(math.radians(d)), ray(d, t) * math.sin(math.radians(d)) * s)
        for j in range(4):
            plate([pos(d0, j / 4), pos(d0, (j + 1) / 4), pos(d1, (j + 1) / 4), pos(d1, j / 4)], 0.0062, key)
for bx, by, t_, n in ((19.4, 19.4, -135, 12), (19.4, -19.4, -45, 12), (38.8, 0.0, 0, 24)):   # 베이스 둘레: 잔디 모서리를 둥글게 파낸 흙. 1·3루는 안쪽 반원만 [2026-08-06 사진: 반지름 5m]
    e = lambda t: (bx + 5.0 * math.cos(math.radians(t_ + t)), by + 5.0 * math.sin(math.radians(t_ + t)), 0.0098)
    for i in range(n):
        field.quad((bx, by, 0.0098), e(15 * i), e(15 * i + 7.5), e(15 * i + 15), "sajdirt")

mark = (-8.8, 0.0)
MARK = os.path.join(os.path.dirname(os.path.abspath(__file__)), "g_mark.json")   # 구단 마크의 윤곽. 상표라 저장소에는 넣지 않는다. 없으면 바닥만 둔다
LOGO = json.load(open(MARK, encoding="utf-8")) if os.path.exists(MARK) else []
LOGO_SIZE = 6.4                                                       # 홈플레이트 뒤 붉은 G: 사용자가 준 그림의 윤곽을 그대로 땄다. 홈 뒤 관중석에서 똑바로 읽힌다
# --- 주변 [지도] ---
rnd = random.Random(1985)
GROUND, STEP, HALF = MAP["ground"], MAP["step"], MAP["half"]


def land(x, y):
    """실제 지형의 높이 (구장 둘레는 평지)"""
    u, v = (min(max(k, -HALF), HALF - 0.01) + HALF for k in (x, y))
    i, j = int(u // STEP), int(v // STEP)
    f, g = u / STEP - i, v / STEP - j
    return (GROUND[i][j] * (1 - f) + GROUND[i + 1][j] * f) * (1 - g) + (GROUND[i][j + 1] * (1 - f) + GROUND[i + 1][j + 1] * f) * g


def inside(p, x, y):
    c = False
    for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1]):
        if (y0 > y) != (y1 > y) and x < (x1 - x0) * (y - y0) / (y1 - y0) + x0:
            c = not c
    return c


def area_of(p):
    return sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(p, p[1:] + p[:1])) / 2


taken = {}                                                            # 10m 칸: 건물·길·주차장이 있는 자리


def occupy(p, what, grow=0.0):
    xs, ys = [k[0] for k in p], [k[1] for k in p]
    for i in range(int((min(xs) - grow) // 10), int((max(xs) + grow) // 10) + 1):
        for j in range(int((min(ys) - grow) // 10), int((max(ys) + grow) // 10) + 1):
            x, y = i * 10 + 5, j * 10 + 5
            if inside(p, x, y) or any(math.dist((x, y), k) < 7 + grow for k in p):
                taken[i, j] = what


free = lambda x, y: (int(x // 10), int(y // 10)) not in taken
bowl = [at(rim(d) + (14 if home(d) < 50 else 5), d)[:2] for d in range(0, 360, 6)]
occupy(bowl, "구장")
occupy([(CX - rim(180) + 2, -32), (CX - rim(180) + 2, 32), (CX - rim(180) - 62, 32), (CX - rim(180) - 62, -32)], "광장")


def flat_poly(m, p, z, color):
    """오목할 수도 있는 바닥. 귀 자르기로 세모로 나눈다"""
    p = [tuple(k) for k in p]
    p = p if area_of(p) > 0 else p[::-1]
    guard = 0
    while len(p) > 2 and guard < 4000:
        for i in range(len(p)):
            guard += 1
            a, b, c = p[i - 1], p[i], p[(i + 1) % len(p)]
            if (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) <= 1e-6:
                continue
            if any(inside([a, b, c], *k) for k in p if k not in (a, b, c)):
                continue
            m.quad((*a, z), (*b, z), (*c, z), (*((c[0] + a[0]) / 2, (c[1] + a[1]) / 2), z), color)
            p.pop(i)
            break
        else:
            break


def walls(m, p, z0, z1, color):
    p = p if area_of(p) > 0 else p[::-1]
    for a, b in zip(p, p[1:] + p[:1]):
        m.quad((*b, z1), (*a, z1), (*a, z0), (*b, z0), color)


night = random.Random(39)                                             # 밤 불빛만 고르는 난수. 건물과 나무 배치는 그대로 둔다
street = []                                                           # 가로등: x, y, 높이, 0 주황 1 흰색


def pane(shop=False):
    """밤에 불이 켜질 창을 고른다 [2026년 야간 항공 사진: 아파트는 넷에 하나쯤, 가게는 대부분]"""
    r = night.random() * (0.36 if shop else 1.0)
    return "sajwina" if r < 0.13 else "sajwinb" if r < 0.21 else "sajwinc" if r < 0.28 else "window"


def windows(p, z, floors, h, close, look=0):
    """층마다 이어진 창. 가까운 건물은 세대마다 나눈다"""
    p = p if area_of(p) > 0 else p[::-1]
    for a, b in zip(p, p[1:] + p[:1]):
        n = math.dist(a, b)
        if n < 5:
            continue
        ux, uy = (b[0] - a[0]) / n, (b[1] - a[1]) / n
        ox, oy = uy * 0.12, -ux * 0.12
        parts = max(1, round(n / 9)) if close or floors > 9 else max(1, round(n / 26))
        for k in range(parts):
            if floors > 9:                                            # [사진] 아파트: 층마다의 창이 세로로 이어져 보인다. 동마다 생김새가 다르다
                cuts = (((0.10, 0.24), (0.36, 0.50)), ((0.12, 0.36), (0.50, 0.62)), ((0.08, 0.20), (0.32, 0.44), (0.58, 0.70)))[look]
                low, up_ = ((0.34, 0.78), (0.30, 0.80), (0.36, 0.76))[look]
                for a0, a1 in cuts:
                    for f in range(floors):
                        q = lambda u, w: (a[0] + ux * u + ox, a[1] + uy * u + oy, w)
                        u0, u1, w0, w1 = n * (k + a0) / parts, n * (k + a1) / parts, z + h * (f + low), z + h * (f + up_)
                        m_quad(q(u1, w1), q(u0, w1), q(u0, w0), q(u1, w0), pane())
                continue
            u0, u1 = n * (k + 0.14) / parts, n * (k + 0.86) / parts
            for f in range(floors):
                w0, w1 = z + h * (f + 0.36), z + h * (f + 0.80)
                q = lambda u, w: (a[0] + ux * u + ox, a[1] + uy * u + oy, w)
                m_quad(q(u1, w1), q(u0, w1), q(u0, w0), q(u1, w0), pane(f == 0))


def smooth(p, cut):
    """모서리를 둥글린다. cut: 꼭짓점 번호 → 깎기 시작하는 거리 (m)"""
    out = []
    for i, b in enumerate(p):
        a, c, r = p[i - 1], p[(i + 1) % len(p)], cut.get(i)
        if not r:
            out.append(b)
            continue
        u, v = [tuple(b[k] + (e[k] - b[k]) * min(0.45, r / math.dist(b, e)) for k in (0, 1)) for e in (a, c)]
        out += [tuple((1 - t) ** 2 * u[k] + 2 * t * (1 - t) * b[k] + t * t * v[k] for k in (0, 1)) for t in (0, 0.2, 0.4, 0.6, 0.8, 1)]
    return out


m_quad = city.quad
for s in (1, -1):                                                     # [사진] 파울 지역: 인조잔디는 폴대에 못 미쳐 뾰족하게 끝나고, 그 뒤는 갈색 흙, 더그아웃과 불펜 앞은 붉은 길이다
    arc = [(4.05 * math.cos(math.radians(a)), 4.05 * math.sin(math.radians(a))) for a in range(50, 181, 10)]   # 홈 둘레 흙(반지름 4m)에 바로 붙는다
    flat_poly(field, [(x, y * s) for x, y in [(67.70, 67.80), (30.0, 30.10), (3.2, 3.3)] + arc[1:] + [(-18.0, 0.0), (-18.0, 5.2), (-13.5, 6.3), (-8.7, 19.3), DUG0, DUG1, PEN0, PEN1, (41.2, 53.0), (56.0, 61.5)]], 0.0105, "sajturf")
    flat_poly(field, [(x, y * s) for x, y in smooth([(41.6, 41.8), PEN1, PEN0, DUG1, DUG0, (-12.6, 14.7), (-3.3, 2.6), (-0.5, 3.95), (-4.7, 15.8), (17.5, 27.4), (39.0, 40.9)], {0: 1.0, 5: 2.6, 8: 4.5, 9: 6.0})], 0.0125, "sajtrack")   # [2026-06-11 사진]
    flat_poly(field, [(x, y * s) for x, y in ((41.6, 41.8), (67.70, 67.80), (56.0, 61.5), (41.2, 53.0), PEN1)], 0.0135, "sajwarn")
    flat_poly(field, [(x, y * s) for x, y in smooth([(-9.2, 10.7), (-12.3, 6.4), (-12.5, 0.0), (-18.0, 0.0), (-18.0, 5.2), (-13.5, 6.3), (-8.7, 19.3)], {1: 2.0})], 0.0128, "sajtrack")   # [2026-08-06 사진] 홈 뒤 담장 앞도 붉은 길
    for i in range(24):                                               # 대기 타석의 흰 원
        e = lambda r, t: (-7.2 + r * math.cos(math.tau * t / 24), (14.1 + r * math.sin(math.tau * t / 24)) * s, 0.0165)
        q = [e(0.68, i), e(0.78, i), e(0.78, i + 1), e(0.68, i + 1)]
        field.quad(*(q if s > 0 else q[::-1]), "white")
MOUND_Z = 0.019
def standing(parts, x0, z0, size, deep, color, side):
    """홈에서 읽히는 두께 있는 글자. parts 는 (가로, 세로) 윤곽들"""
    for part in parts:
        first, f_ = len(shell.v), len(shell.f)
        flat_poly(shell, [(v * size, u * size) for u, v in part], 0.0, color)
        shell.v[first:] = [(x0, y, z0 + x) for x, y, _ in shell.v[first:]]
        faces, n_ = list(zip(shell.f[f_:], shell.m[f_:])), len(shell.v) - first      # 뒤에서도 보이는 뒷면
        shell.v += [(x + deep, y, z) for x, y, z in shell.v[first:]]
        for f, m in faces:
            shell.f.append(tuple(i + n_ for i in f)[::-1])
            shell.m.append(m)
        for (u0, v0), (u1, v1) in zip(part, part[1:] + part[:1]):
            p, q = (u0 * size, z0 + v0 * size), (u1 * size, z0 + v1 * size)
            both(shell, [(x0, *p), (x0, *q), (x0 + deep, *q), (x0 + deep, *p)], side)
if ADS.get("sign"):                                                    # 전광판 위 구단 이름과 모서리가 둥근 마름모 마크
    standing(ADS["sign"], BX + 0.75, SIGN_Z, SIGN_W, 0.35, "sajsign", "sajboard")
    standing(ADS["mark"], BX + 0.65, SIGN_Z + 3.0, 3.3, 0.03, "white", "white")
    standing(ADS["plate"], BX + 0.72, SIGN_Z + 3.0, 3.3, 0.40, "sajsign", "sajboard")
for s in (-1, 1) if ADS else ():                                      # 파울 라인과 나란히, 홈 뒤에서 읽힌다
    t = math.radians(45 * s)
    ex, ey = (math.cos(t), math.sin(t)) if s > 0 else (-math.cos(t), -math.sin(t))      # 글자의 오른쪽
    for part in ADS["ground"][str(s)]:
        flat_poly(field, [(9.8 + (ex * u + ey * v) * 9.0, 17.4 * s + (ey * u - ex * v) * 9.0) for u, v in part], 0.0185, "sajpaint")
def curved(parts, dc, z, size, r, color):
    """휜 벽을 따라 붙는 글자. size 는 글자 줄의 너비"""
    for part in parts:
        first = len(shell.v)
        flat_poly(shell, [(v * size, u * size) for u, v in part], 0.0, color)
        shell.v[first:] = [at(r, dc + math.degrees(y / r), z + x) for x, y, _ in shell.v[first:]]


if ADS and ADS.get("banner"):                                         # 현수막 글씨: (윤곽, 높이/너비) 네 줄
    (w1, h1), (w2, h2), (est, h3), (bus, h4) = ADS["banner"]
    cap, small, mid_z = 0.74, 0.40, (BAN0 + BAN1) / 2
    for d0, d1 in BANNER:
        a1, a2, sp = cap / h1, cap / h2, 0.42
        deg = lambda m: math.degrees(m / NAVY)
        c0 = d0 + (d1 - d0) * 0.52 - deg((a1 + a2 + sp) / 2)
        curved(w1, c0 + deg(a1 / 2), mid_z, a1, NAVY - 0.10, "white")
        curved(w2, c0 + deg(a1 + sp + a2 / 2), mid_z, a2, NAVY - 0.10, "white")
        curved(est, c0 - deg(0.9 + small / h3 / 2), mid_z, small / h3, NAVY - 0.10, "white")
        curved(bus, c0 + deg(a1 + a2 + sp + 0.9 + small / h4 / 2), mid_z, small / h4, NAVY - 0.10, "white")
for part in ADS.get("mound", ()):                                     # [2026시즌 중계 화면] 마운드 뒤쪽의 흰 마크. 외야에서 바로 읽힌다
    flat_poly(field, [(18.44 + 1.35 - v * 0.62, -0.04 - u * 0.62) for u, v in part], MOUND_Z, "sajpaint")
for part in LOGO:
    flat_poly(field, [(mark[0] + v * LOGO_SIZE, mark[1] + u * LOGO_SIZE) for u, v in part], 0.0185, "sajlogo")
GYM, POOL = 175902779, 398183434
gym = pool = None
tall = {}
for b in MAP["buildings"]:
    p, kind = [tuple(k) for k in b["p"]], b["kind"]
    if len(p) < 3:
        continue
    if b["id"] == GYM:
        gym = p
        occupy(p, "체육관", 10)
        continue
    if b["id"] == POOL:
        pool = p
        occupy(p, "수영장", 10)
        continue
    cx, cy = sum(k[0] for k in p) / len(p), sum(k[1] for k in p) / len(p)
    size, h = abs(area_of(p)), b["h"]
    if not h:                                                         # 높이가 지도에 없는 건물: 종류와 넓이로 어림
        h = (91 if cx > 540 and -330 < cy < 80 else 60) if kind == "apartments" else 14 if kind == "school" else 4 if kind == "roof" else 10 if size < 200 else 14 if size < 600 else 20
    z = land(cx, cy)
    high = h > 30
    color = rnd.choice(("sajapt", "sajapt", "sajaptb", "sajaptc")) if high or kind == "apartments" else "sajapt" if cx > 380 and size > 900 else "sajbrick" if kind == "school" else rnd.choice(("sajapt", "sajaptb", "sajaptc", "sajcity", "sajbrick"))
    walls(city, p, z - 14, z + h, color)
    flat_poly(city, p, z + h, "sajroofgray" if high else rnd.choice(("sajrooftop", "sajrooftop", "sajroofgray")))
    windows(p, z, max(1, int(h / 2.95)), 2.95, math.hypot(cx - 40, cy) < 750, b["id"] % 3)
    far_ = math.hypot(cx - 40, cy)
    ccw = p if area_of(p) > 0 else p[::-1]
    if not high and kind not in ("apartments", "school", "roof") and far_ < 1300 and h > 5:   # [야간 항공 사진] 큰길가 가게의 켜진 간판
        for a_, b_ in zip(ccw, ccw[1:] + ccw[:1]):
            n = math.dist(a_, b_)
            if n < 6 or night.random() > 0.72:
                continue
            ux, uy = (b_[0] - a_[0]) / n, (b_[1] - a_[1]) / n
            for f in range(1 + (h > 9) + (h > 14)):
                if f and night.random() > 0.65:
                    continue
                w_ = min(n * 0.8, night.uniform(3.0, 8.0))
                u = n / 2 + (n * 0.86 - w_) * (night.random() - 0.5)
                city.box((a_[0] + ux * u + uy * 0.2, a_[1] + uy * u - ux * 0.2, z + 3.3 + 3.2 * f), (w_, 0.25, night.uniform(0.7, 1.1)), math.atan2(uy, ux), night.choice(("sajneonr", "sajneonr", "sajneonw", "sajneonw", "sajneonb", "sajneong")))
    if high and far_ < 1500:                                          # [야간 사진] 지붕 둘레의 불빛, 좌측 외야 뒤 고층 아파트 모서리의 주황 세로 조명과 꼭대기의 빨간 이름
        towers = cx > 540 and -330 < cy < 80
        crown = towers or b["id"] % 3 == 0
        longest = max(zip(ccw, ccw[1:] + ccw[:1]), key=lambda e: math.dist(*e))
        for a_, b_ in zip(ccw, ccw[1:] + ccw[:1]):
            n = math.dist(a_, b_)
            if n < 5:
                continue
            ux, uy = (b_[0] - a_[0]) / n, (b_[1] - a_[1]) / n
            yaw = math.atan2(uy, ux)
            if crown:
                city.box((a_[0] + ux * n / 2 + uy * 0.32, a_[1] + uy * n / 2 - ux * 0.32, z + h - 0.35), (n * 0.96, 0.16, 0.35), yaw, "sajcrown")
            if towers and n > 12:
                city.box((a_[0] + ux * 0.4 + uy * 0.2, a_[1] + uy * 0.4 - ux * 0.2, z + h * 0.52), (0.38, 0.22, h * 0.94), yaw, "sajedge")
            if towers and (a_, b_) == longest and b["id"] % 2 == 0:
                city.box((a_[0] + ux * n / 2 + uy * 0.4, a_[1] + uy * n / 2 - ux * 0.4, z + h + 2.2), (min(11.0, n * 0.6), 0.3, 1.9), yaw, "sajneonr")
    if high:                                                          # 옥상 기계실과 옥탑 장식
        q = p if area_of(p) > 0 else p[::-1]
        kind_, near = b["id"] % 5, math.hypot(cx - 40, cy) < 1100
        accent = ("sajroofgray", "sajcore", "sajaptc", "sajgap", "sajcreamwall")[kind_]
        for a_, b_ in zip(q, q[1:] + q[:1]):
            n = math.dist(a_, b_)
            if n < 4:
                continue
            ux, uy = (b_[0] - a_[0]) / n, (b_[1] - a_[1]) / n
            yaw = math.atan2(uy, ux)
            on = lambda u, o, w: (a_[0] + ux * u + uy * o, a_[1] + uy * u - ux * o, z + w)
            city.box(on(n / 2, 0.05, h + 0.5), (n, 0.3, 1.2), yaw, accent if kind_ in (0, 3) else color)   # 옥상 난간벽
            if n < 17 and kind_ in (1, 2, 4):                         # 좁은 옆벽의 세로 색 띠
                city.box(on(n / 2, 0.06, h / 2), (n * 0.34, 0.22, h), yaw, accent)
                city.box(on(n / 2, 0.06, h * 0.90), (n * 0.96, 0.26, h * 0.10), yaw, accent)
            elif n > 22 and near:                                     # 긴 앞면: 층마다 나온 발코니 바닥
                floors = int(h / 2.95)
                step_ = 1 if kind_ != 3 else 2
                for k in range(1, floors, step_):
                    city.box(on(n / 2, 0.16, 2.95 * k), (n * 0.98, 0.42, 0.22), yaw, "sajcore" if kind_ % 2 else color)
        for a, b in zip(q, q[1:] + q[:1]):
            n = math.dist(a, b)
            if n < 9:
                continue
            ux, uy = (b[0] - a[0]) / n, (b[1] - a[1]) / n
            m, yaw = max(1, round(n / 13)), math.atan2(uy, ux)
            for i in range(m):                                        # [사진] 세대 사이의 깊은 세로 홈과 지붕 위로 솟은 승강기 탑
                u = n * (i + (0.5 if m == 1 else 0.0)) / m
                if i or m == 1:
                    city.box((a[0] + ux * u + uy * 0.05, a[1] + uy * u - ux * 0.05, z + h / 2), (1.3, 0.5, h), yaw, "sajgap")
                u = n * (i + 0.5) / m
                if n > 14 and (i + len(q)) % 2 == 0:
                    t = 5.0 + 2.5 * ((i * 7 + len(q)) % 3)
                    city.box((a[0] + ux * u - uy * 1.6, a[1] + uy * u + ux * 1.6, z + (h + t) / 2), (4.4, 5.0, h + t), yaw, "sajcore")   # [사진] 땅에서 지붕 위까지 곧게 솟은 탑
                    for k in range(int((h + t) / 2.95)):
                        city.box((a[0] + ux * u + uy * 0.95, a[1] + uy * u - ux * 0.95, z + 1.7 + 2.95 * k), (1.1, 0.10, 1.1), yaw, "sajwinc" if k % 2 else "window")   # 승강기 홀의 창
    occupy(p, "건물", 3)

WIDE = {"primary": 24, "secondary": 18, "secondary_link": 8, "tertiary": 11, "residential": 7, "unclassified": 7, "service": 5.5, "pedestrian": 6, "footway": 2.6, "path": 2, "steps": 3}
cars = []


CAR_PICK = [k for k, (_, _, n) in enumerate(carkit.KINDS) for _ in range(n)]


def car(x, y, yaw, z=0.0):
    """차는 게임에서 나무처럼 따로 놓는다. 여기서는 자리와 방향, 차종만 적는다"""
    cars.append((x, y, z, yaw, rnd.choice(CAR_PICK)))


for i, r in enumerate(MAP["roads"]):
    w = WIDE.get(r["kind"], 5) / 2
    color = "paving" if r["kind"] in ("footway", "pedestrian", "path", "steps") else "sajasphalt"
    lift = 0.10 + 0.002 * (i % 20) + (0.0 if w < 5 else 0.05)
    for part, (p, q) in enumerate(zip(r["p"], r["p"][1:])):
        n = math.dist(p, q)
        if n < 0.5 or not free((p[0] + q[0]) / 2, (p[1] + q[1]) / 2) and taken[int((p[0] + q[0]) / 2 // 10), int((p[1] + q[1]) / 2 // 10)] == "구장":
            continue
        ux, uy = (q[0] - p[0]) / n, (q[1] - p[1]) / n
        steps = max(1, int(n / 30))
        for k in range(steps):
            a, b = [(p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t) for t in (k / steps, (k + 1) / steps)]
            za, zb, e = land(*a) + lift, land(*b) + lift, 0.5
            za, zb = (v + 0.004 * ((part + k) % 3) for v in (za, zb))    # 이음새에서 겹친 면이 같은 높이가 되지 않게
            a, b = (a[0] - ux * e, a[1] - uy * e), (b[0] + ux * e, b[1] + uy * e)
            city.quad((a[0] + uy * w, a[1] - ux * w, za), (b[0] + uy * w, b[1] - ux * w, zb), (b[0] - uy * w, b[1] + ux * w, zb), (a[0] - uy * w, a[1] + ux * w, za), color)
            if w >= 5:
                occupy([a, b], "길", w)
        if w >= 3.4 and math.hypot((p[0] + q[0]) / 2 - 40, (p[1] + q[1]) / 2) < 1100:   # [야간 항공 사진] 길가의 주황 가로등
            for k in range(int(n / 32) + (1 if n > 14 else 0)):
                s_ = 1 if (k + part + i) % 2 else -1
                t = min(n - 1, 32 * k + 8)
                x, y = p[0] + ux * t - uy * s_ * (w + 0.8), p[1] + uy * t + ux * s_ * (w + 0.8)
                g_ = land(x, y)
                city.beam((x, y, g_), (x, y, g_ + 8.4), 0.15, "sajroofgray")
                head = (x + uy * s_ * 1.7, y - ux * s_ * 1.7, g_ + 8.7)
                city.beam((x, y, g_ + 8.4), head, 0.09, "sajroofgray")
                city.box((head[0], head[1], head[2] - 0.05), (0.42, 0.85, 0.14), math.atan2(uy, ux), "sajsodium")
                street.append((*head, 0))
        if w >= 5:
            for k in range(int(n / 9)):
                for o in (-w / 2, 0, w / 2):
                    x, y = p[0] + ux * (9 * k + 4) - uy * o, p[1] + uy * (9 * k + 4) + ux * o
                    city.box((x, y, land(x, y) + lift + 0.02), (3.5, 0.16, 0.03), math.atan2(uy, ux), "stripe" if o == 0 else "white")
                if rnd.random() < 0.30:
                    o = rnd.choice((-0.75, -0.28, 0.28, 0.75)) * w
                    x, y = p[0] + ux * 9 * k - uy * o, p[1] + uy * 9 * k + ux * o
                    car(x, y, math.atan2(uy, ux), land(x, y) + lift)
                    for t_, c in ((2.32, "sajhead"), (-2.32, "sajtail")):   # 달리는 차의 앞뒤 등
                        for o_ in (-0.62, 0.62):
                            city.box((x + ux * t_ - uy * o_, y + uy * t_ + ux * o_, land(x, y) + lift + 0.72), (0.10, 0.34, 0.16), math.atan2(uy, ux), c)

park_trees = []
for k, a in enumerate(MAP["areas"]):
    p = [tuple(q) for q in a["p"]]
    if len(p) < 3:
        continue
    kind = a["kind"]
    far = math.hypot(sum(q[0] for q in p) / len(p) - 40, sum(q[1] for q in p) / len(p)) > 240
    z = land(*[sum(q[i] for q in p) / len(p) for i in (0, 1)]) + 0.2 + 0.01 * k if far else 0.07 + 0.002 * k
    flat_poly(city, p, z, {"parking": "sajasphalt", "soccer": "lawn", "tennis": "sajclay"}.get(kind, "sajclay"))
    if kind == "tennis":
        bx0, bx1, by0, by1 = min(q[0] for q in p) + 2, max(q[0] for q in p) - 2, min(q[1] for q in p) + 2, max(q[1] for q in p) - 2
        mid_ = (bx0 + bx1) / 2
        for x0, x1 in ((bx0, mid_ - 1.5), (mid_ + 1.5, bx1)):
            for k2 in range(3):                                       # 한 면에 코트 세 개
                y0 = by0 + (by1 - by0) * k2 / 3 + 5.5
                cx0, cx1, cy0, cy1 = (x0 + x1) / 2 - 11.9, (x0 + x1) / 2 + 11.9, y0, y0 + 11.0
                for u0, v0, u1, v1 in ((cx0, cy0, cx1, cy0), (cx0, cy1, cx1, cy1), (cx0, cy0, cx0, cy1), (cx1, cy0, cx1, cy1), (cx0 + 5.5, cy0, cx0 + 5.5, cy1), (cx1 - 5.5, cy0, cx1 - 5.5, cy1)):
                    city.beam((u0, v0, z + 0.05), (u1, v1, z + 0.05), 0.12, "white")
                city.box(((cx0 + cx1) / 2, (cy0 + cy1) / 2, z + 0.5), (0.06, 12.6, 1.0), 0, "sajrubber")
        city.box((mid_, (by0 + by1) / 2, z + 1.2), (1.6, by1 - by0, 2.4), 0, "sajwood")
        for u0, v0, u1, v1 in ((bx0, by0, bx1, by0), (bx1, by0, bx1, by1), (bx1, by1, bx0, by1), (bx0, by1, bx0, by0)):
            for h in (0.2, 1.8, 3.4):
                city.beam((u0, v0, h), (u1, v1, h), 0.08, "sajgreen")
            for k2 in range(16):
                t = k2 / 15
                city.beam((u0 + (u1 - u0) * t, v0 + (v1 - v0) * t, 0), (u0 + (u1 - u0) * t, v0 + (v1 - v0) * t, 3.5), 0.10, "sajgreen")
        city.quad((-22, -156, 0.12), (13, -156, 0.12), (13, -122, 0.12), (-22, -122, 0.12), "sajgreen")
        occupy([(-22, -156), (13, -156), (13, -122), (-22, -122)], "마당")
    occupy(p, "마당")
    if kind != "parking":
        continue
    # 주차 줄 [MLB The Show 26 의 구장 바깥을 본떴다]: 마주 댄 두 줄과 넓은 길이 되풀이되고, 줄 사이사이와 끝에 둥근 화단, 두 갈래 가로등이 일정하게 선다
    (x0, y0), (x1, y1) = max(zip(p, p[1:] + p[:1]), key=lambda e: math.dist(*e))   # 가장 긴 변에 나란한 줄
    n = math.dist((x0, y0), (x1, y1))
    ux, uy = (x1 - x0) / n, (y1 - y0) / n
    if not inside(p, (x0 + x1) / 2 - uy, (y0 + y1) / 2 + ux):         # 옆 방향(-uy, ux)이 안쪽을 보게 한다
        ux, uy, x0, y0 = -ux, -uy, x1, y1
    deep, stall, aisle_w, yaw = 5.1, 2.5, 6.6, math.atan2(uy, ux)
    spot = lambda u, o, h=0.0: (x0 + ux * u - uy * o, y0 + uy * u + ux * o, z + h)
    fits = lambda u, o: all(inside(p, *spot(u + du, o + do)[:2]) for du in (-1.5, 1.5) for do in (-deep / 2 - 0.4, deep / 2 + 0.4))
    cells = int(260 / stall)
    for i in range(0, 34):
        mid_ = 1.2 + deep + i * (2 * deep + aisle_w)                  # 마주 댄 두 줄의 가운데
        full = 0
        for j in range(-cells, cells):
            u = stall * (j + 0.5)
            ok = [fits(u, mid_ + s * deep / 2) for s in (-1, 1)]
            if not any(ok):
                full = 0
                continue
            island = j % 16 == 0 or full == 0                         # 줄의 첫 칸과 열여섯 칸마다 화단
            full += 1
            if island and all(ok):
                long = 2 * deep - 0.5
                city.box(spot(u, mid_, 0.08), (stall - 0.35, long - 1.6, 0.16), yaw, "sajstone")
                city.box(spot(u, mid_, 0.10), (stall - 0.75, long - 1.9, 0.18), yaw, "lawn")
                for s in (-1, 1):                                     # 둥근 끝
                    c0 = spot(u, mid_ + s * (long / 2 - 0.82), 0.16)
                    for k in range(6):
                        t0, t1 = [yaw + (0 if s > 0 else math.pi) + math.pi * q / 6 for q in (k, k + 1)]
                        r0 = stall / 2 - 0.18
                        a_, b_ = [(c0[0] + r0 * math.cos(t), c0[1] + r0 * math.sin(t)) for t in (t0, t1)]
                        city.quad((*c0[:2], c0[2]), (*a_, c0[2]), (*b_, c0[2]), (*c0[:2], c0[2]), "sajstone")
                        city.quad((*a_, z), (*b_, z), (*b_, c0[2]), (*a_, c0[2]), "sajstone")
                if (j // 16 + i) % 2:
                    foot_, head = spot(u, mid_), spot(u, mid_, 9.0)
                    city.beam(foot_, head, 0.16, "sajroofgray")
                    for s in (-1, 1):                                 # 두 갈래 가로등
                        tip_ = spot(u, mid_ + s * 2.6, 9.7)
                        city.beam(head, tip_, 0.10, "sajroofgray")
                        city.box((tip_[0], tip_[1], tip_[2] + 0.02), (0.36, 0.95, 0.12), yaw, "sajsodium")
                    street.append((*spot(u, mid_, 9.4), 0))
                else:
                    park_trees.append((*spot(u, mid_)[:2], rnd.uniform(0.42, 0.62)))
                continue
            gate = math.dist(spot(u, mid_)[:2], (-30, 0))             # 정문에서 멀수록 빈자리가 많다
            busy = 0.93 - min(0.45, max(0.0, gate - 120) / 600) - (0.18 if math.sin(j * 0.37 + i * 2.1) > 0.75 else 0.0)
            for s, good in zip((-1, 1), ok):
                if good:
                    o = mid_ + s * deep / 2
                    city.box(spot(u - stall / 2, o, 0.02), (0.11, deep, 0.03), yaw, "white")
                    city.box(spot(u, mid_ + s * 0.55, 0.07), (1.7, 0.16, 0.12), yaw, "sajroofgray")      # 바퀴 멈춤턱
                    if rnd.random() < busy:
                        flip = s if rnd.random() < 0.7 else -s        # 앞으로 댄 차가 많다
                        car(*spot(u + rnd.uniform(-0.12, 0.12), o + s * rnd.uniform(0.1, 0.35))[:2], yaw - flip * math.pi / 2 + rnd.uniform(-0.025, 0.025), z)
            if all(ok):
                city.box(spot(u, mid_, 0.02), (stall, 0.11, 0.03), yaw, "white")
            lane_ = mid_ + deep + aisle_w / 2
            if j % 8 == 4 and fits(u, lane_):                         # 길바닥의 화살표
                way = 1 if i % 2 else -1
                city.box(spot(u, lane_, 0.02), (2.2, 0.18, 0.03), yaw, "white")
                a_, b_, c_ = spot(u + way * 2.0, lane_, 0.036), spot(u + way * 1.0, lane_ + 0.5, 0.036), spot(u + way * 1.0, lane_ - 0.5, 0.036)
                city.quad(*((a_, b_, c_, a_) if way > 0 else (a_, c_, b_, a_)), "white")

for d in range(150, 212, 6):                                          # [야간 항공 사진] 정문 광장의 흰 등
    x, y, _ = at(rim(d) + 17.0, d)
    if free(x, y) or taken.get((int(x // 10), int(y // 10))) == "마당":
        city.beam((x, y, 0), (x, y, 5.2), 0.12, "sajroofgray")
        city.box((x, y, 5.35), (0.5, 0.5, 0.3), 0, "lamp")
    street.append((x, y, 5.4, 1))

for d in [*range(0, 150, 12), *range(216, 360, 12)]:                 # [야간 항공 사진] 구장을 도는 길의 주황 가로등
    x, y, _ = at(rim(d) + 11.0, d)
    city.beam((x, y, 0), (x, y, 6.6), 0.13, "sajroofgray")
    city.box((x, y, 6.7), (0.6, 0.6, 0.2), 0, "sajsodium")
    street.append((x, y, 6.5, 0))

# 실내체육관 [지도: 윤곽, 사진: 가로 띠가 층층이 놓인 흰 벽과 완만한 은색 지붕]
gx, gy = (min(k[0] for k in gym) + max(k[0] for k in gym)) / 2, (min(k[1] for k in gym) + max(k[1] for k in gym)) / 2
scale = lambda p, f: [(gx + (x - gx) * f, gy + (y - gy) * f) for x, y in p]
gym = gym if area_of(gym) > 0 else gym[::-1]
walls(city, scale(gym, 0.90), 0, 25, "sajseam")


def panels(ringp, z0, z1):
    """띠를 이루는 금속 패널의 세로 이음매"""
    for a, b in zip(ringp, ringp[1:] + ringp[:1]):
        n = max(1, round(math.dist(a, b) / 5.5))
        for i in range(n):
            x, y = a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n
            city.beam((x, y, z0), (x, y, z1), 0.05, "sajseam")


for k in range(8):                                                    # 위로 갈수록 조금씩 내미는 은회색 띠
    f, z = 0.945 + 0.055 * min(1.0, k / 5), 5.4 + 2.35 * k
    ringp, under_ = scale(gym, f), scale(gym, f - 0.018)
    for a, b, c, d in zip(ringp, ringp[1:] + ringp[:1], under_, under_[1:] + under_[:1]):
        city.quad((*b, z + 1.72), (*a, z + 1.72), (*c, z), (*d, z), "sajgym")       # 아래로 갈수록 안으로 기운 패널
    flat_poly(city, ringp, z + 1.72, "sajgym")
    panels(ringp, z, z + 1.72)
walls(city, gym, 24.2, 27.6, "sajgym")                                # 맨 위의 넓은 띠
panels(gym, 24.2, 27.6)
TIERS = [(1.0 - 0.092 * k, 27.6 + 1.52 * k) for k in range(10)]        # 지붕: 한 단씩 겹치며 올라간다
for (f0, z0), (f1, z1) in zip(TIERS, TIERS[1:]):
    for a, b in zip(gym, gym[1:] + gym[:1]):
        n = max(1, round(math.dist(a, b) / 14))
        for i in range(n):
            u, v = [tuple(a[j] + (b[j] - a[j]) * t for j in (0, 1)) for t in (i / n, (i + 1) / n)]
            (u0, v0), (u1, v1) = scale([u, v], f0), scale([u, v], f1)
            city.quad((*u0, z0), (*v0, z0), (*v1, z1 - 0.55), (*u1, z1 - 0.55), "sajgymroof")
            city.quad((*u1, z1 - 0.55), (*v1, z1 - 0.55), (*v1, z1), (*u1, z1), "sajseam")
cap = scale(gym, TIERS[-1][0])
walls(city, cap, TIERS[-1][1], TIERS[-1][1] + 1.6, "sajseam")
flat_poly(city, cap, TIERS[-1][1] + 1.6, "sajgymroof")
for a, b in zip(gym, gym[1:] + gym[:1]):                              # 아래층 기둥
    for i in range(max(1, round(math.dist(a, b) / 9))):
        t = i / max(1, round(math.dist(a, b) / 9))
        x, y = scale([(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)], 0.95)[0]
        city.beam((x, y, 0), (x, y, 6.2), 1.1, "sajgym")
PLAZA = 5.0                                                           # [사진] 구장 외야와 이어지는 체육관 둘레의 높은 보행 광장
deck = scale([(x, y) for x, y in gym], 1.22)
walls(city, deck, 0, PLAZA, "sajwall")
flat_poly(city, deck, PLAZA, "sajdeck")
walls(city, deck, PLAZA, PLAZA + 1.1, "sajrim")
occupy(deck, "체육관", 4)
bd = 33.0                                                             # 구장에서 광장으로 건너가는 다리
p0, p1 = at(rim(bd) + 4.5, bd), (gx - (gx - at(rim(bd), bd)[0]) * 0.62, gy - (gy - at(rim(bd), bd)[1]) * 0.62)
n = math.dist(p0[:2], p1)
yaw = math.atan2(p1[1] - p0[1], p1[0] - p0[0])
city.box(((p0[0] + p1[0]) / 2, (p0[1] + p1[1]) / 2, PLAZA - 0.35), (n, 16.0, 0.8), yaw, "sajdeck")
occupy([(p[0] - math.sin(yaw) * 8 * s, p[1] + math.cos(yaw) * 8 * s) for p, s in ((p0, -1), (p1, -1), (p1, 1), (p0, 1))], "다리", 2)
for s in (-1, 1):
    city.box(((p0[0] + p1[0]) / 2 - math.sin(yaw) * 8 * s, (p0[1] + p1[1]) / 2 + math.cos(yaw) * 8 * s, PLAZA + 0.5), (n, 0.3, 1.1), yaw, "sajrim")
    for k in range(3):
        u = n * (k + 0.5) / 3
        city.beam((p0[0] + math.cos(yaw) * u - math.sin(yaw) * 6 * s, p0[1] + math.sin(yaw) * u + math.cos(yaw) * 6 * s, 0), (p0[0] + math.cos(yaw) * u - math.sin(yaw) * 6 * s, p0[1] + math.sin(yaw) * u + math.cos(yaw) * 6 * s, PLAZA), 1.2, "sajwall")

# 실내수영장 [지도: 윤곽, 사진: 흰 벽과 낮게 솟은 하늘색 지붕]
pool = pool if area_of(pool) > 0 else pool[::-1]
px, py = (min(k[0] for k in pool) + max(k[0] for k in pool)) / 2, (min(k[1] for k in pool) + max(k[1] for k in pool)) / 2
walls(city, pool, 0, 6.5, "sajcreamwall")                              # 낮은 딸린 건물
flat_poly(city, pool, 6.5, "sajroofgray")
POOL_AT, POOL_A, POOL_B, POOL_TILT = (px - 6, py + 8), 66.0, 40.0, math.atan2(0.55, 0.835)
ca, sa = math.cos(POOL_TILT), math.sin(POOL_TILT)


def shell_at(u, v, grow=0.0):
    """u: 긴 쪽 -1~1, v: 짧은 쪽 -1~1. 가장자리는 낮고 가운데가 완만하게 솟은 껍질"""
    x, y = u * (POOL_A + grow), v * math.sqrt(max(0.0, 1 - u * u)) * (POOL_B + grow)
    z = 12.4 + 9.0 * max(0.0, 1 - u * u) ** 0.42 * max(0.0, 1 - v * v) ** 0.75
    return POOL_AT[0] + x * ca - y * sa, POOL_AT[1] + x * sa + y * ca, z


ell = lambda g: [(POOL_AT[0] + (POOL_A + g) * math.cos(t) * ca - (POOL_B + g) * math.sin(t) * sa, POOL_AT[1] + (POOL_A + g) * math.cos(t) * sa + (POOL_B + g) * math.sin(t) * ca) for t in (math.tau * i / 48 for i in range(48))]
walls(city, ell(-4.0), 0, 11.0, "sajcreamwall")
walls(city, ell(-3.8), 4.6, 7.8, "sajglass")
walls(city, ell(1.2), 9.8, 12.4, "sajrim")                             # [사진] 두꺼운 흰 처마
cuts_u, cuts_v = [math.sin(math.pi / 2 * (-1 + i / 12)) for i in range(25)], [-1, -0.75, -0.5, -0.30, -0.10, 0.15, 0.4, 0.65, 0.85, 1]
for u0, u1 in zip(cuts_u, cuts_u[1:]):
    for k, (v0, v1) in enumerate(zip(cuts_v, cuts_v[1:])):
        q = [shell_at(u0, v0, 1.2), shell_at(u1, v0, 1.2), shell_at(u1, v1, 1.2), shell_at(u0, v1, 1.2)]
        city.quad(*q, "sajseam" if k == 3 else "sajpool")                 # 띠 사이의 어두운 홈
    for v in (-0.30, -0.10):
        city.beam(shell_at(u0, v, 1.2), shell_at(u1, v, 1.2), 2.4, "sajrim")
    for v in (-0.65, 0.3, 0.75):
        city.beam(shell_at(u0, v, 1.2), shell_at(u1, v, 1.2), 0.25, "sajgym")
for u in (-0.62, 0.0, 0.62):
    for v0, v1 in zip(cuts_v, cuts_v[1:]):
        city.beam(shell_at(u, v0, 1.2), shell_at(u, v1, 1.2), 0.5, "sajrim")
wing_ = [(px + 33 + 27 * math.cos(math.tau * i / 14), py - 31 + 23 * math.sin(math.tau * i / 14)) for i in range(14)]
walls(city, wing_, 6.0, 9.5, "sajcreamwall")
flat_poly(city, wing_, 9.5, "sajpool")

# 중견수 뒤 정원 [위성 사진]: 둥근 분수와 열십자 길
GX, GY = 246.0, 4.0
disk = lambda r, z, c, n=36: [city.quad((GX, GY, z), (GX + r * math.cos(math.tau * i / n), GY + r * math.sin(math.tau * i / n), z), (GX + r * math.cos(math.tau * (i + 0.5) / n), GY + r * math.sin(math.tau * (i + 0.5) / n), z), (GX + r * math.cos(math.tau * (i + 1) / n), GY + r * math.sin(math.tau * (i + 1) / n), z), c) for i in range(n)]
disk(17.0, 0.20, "sajbrickpave")
disk(9.0, 0.45, "sajrim")
disk(8.2, 0.50, "sajglass")
disk(2.6, 1.10, "sajrim")
for x0, y0, x1, y1 in ((GX - 42, GY - 2.2, GX + 42, GY + 2.2), (GX - 2.2, GY - 22, GX + 2.2, GY + 22)):
    city.quad((x0, y0, 0.19), (x1, y0, 0.19), (x1, y1, 0.19), (x0, y1, 0.19), "sajbrickpave")
occupy([(GX - 18, GY - 18), (GX + 18, GY - 18), (GX + 18, GY + 18), (GX - 18, GY + 18)], "정원")


cedars = []


def cedar(x, y, z, h):
    """[사진] 외야 오른쪽 뒤에 줄지어 선 뾰족한 나무. 모형은 foliage.py"""
    cedars.append((x, y, z, h))


for k in range(16):
    d = 41 + 1.35 * k
    cedar(*at(rim(d) + (8.5 if k % 2 else 12.5), d, 0.0), rnd.uniform(22.0, 26.5))

# 아시아드주경기장 [지도: 그라운드 자리, 사진: 지붕 너비와 높이]. 흰 막 지붕과 벽을 따라 도는 아치
AX, AY, AA, AB = 403.0, 387.0, 146.0, 132.0
base = land(AX, AY)
oval = lambda f, t, z: (AX + AA * f * math.cos(t), AY + AB * f * math.sin(t), base + z)
occupy([oval(1.06, math.tau * i / 40, 0)[:2] for i in range(40)], "주경기장", 4)
bays = 48
for i in range(bays):
    t0, t1 = math.tau * i / bays, math.tau * (i + 1) / bays
    both(city, [oval(0.90, t0, -3), oval(0.90, t1, -3), oval(0.90, t1, 24), oval(0.90, t0, 24)], "sajrubber")
    cols = 8
    for k in range(cols):                                             # 아치: 기둥 사이가 둥글게 뚫린 벽
        u0, u1 = t0 + (t1 - t0) * k / cols, t0 + (t1 - t0) * (k + 1) / cols
        arch = lambda u: 5.0 + 13.0 * math.sqrt(max(0.0, 1 - ((u - (t0 + t1) / 2) / ((t1 - t0) * 0.43)) ** 2)) if abs(u - (t0 + t1) / 2) < (t1 - t0) * 0.43 else -3.0
        both(city, [oval(1.0, u0, arch(u0)), oval(1.0, u1, arch(u1)), oval(1.0, u1, 24.5), oval(1.0, u0, 24.5)], "sajshell")
    city.quad(oval(0.90, t0, 5.0), oval(1.04, t0, 5.0), oval(1.04, t1, 5.0), oval(0.90, t1, 5.0), "sajdeck")
    both(city, [oval(1.04, t0, -3), oval(1.04, t1, -3), oval(1.04, t1, 6.0), oval(1.04, t0, 6.0)], "sajwall")
    prof = [(1.0, 24.5), (0.97, 31.0), (0.90, 38.5), (0.80, 44.5), (0.69, 48.5), (0.58, 50.0)]
    mid = (t0 + t1) / 2
    for (f0, z0), (f1, z1) in zip(prof, prof[1:]):                    # 이랑이 진 막 지붕
        sag = 1.3
        both(city, [oval(f0, t0, z0), oval(f0, mid, z0 - sag), oval(f1, mid, z1 - sag), oval(f1, t0, z1)], "sajshell")
        both(city, [oval(f0, mid, z0 - sag), oval(f0, t1, z0), oval(f1, t1, z1), oval(f1, mid, z1 - sag)], "sajshell")
        city.beam(oval(f0, t0, z0 + 0.3), oval(f1, t0, z1 + 0.3), 0.55, "sajgym")
    for f0, z0, f1, z1 in ((0.55, 3.0, 0.88, 27.0),):
        city.quad(oval(f0, t0, z0), oval(f1, t0, z1), oval(f1, t1, z1), oval(f0, t1, z0), "sajpool")
    city.quad(oval(0.30, t0, 0.6), oval(0.55, t0, 0.6), oval(0.55, t1, 0.6), oval(0.30, t1, 0.6), "sajtrack")
    city.quad(oval(0.0, t0, 0.5), oval(0.42, t0, 0.5), oval(0.42, t1, 0.5), oval(0.0, t1, 0.5), "lawn")

# 땅: 구장 둘레 공원, 시내, 산. 나무가 우거진 곳은 잘게 나눠 숲처럼 울퉁불퉁하게 한다
woods = lambda x, y, z: z > 24 or y > 0 and z > 7
trees = [t for t in park_trees] + [(x, y, 0.62) for x, y in ENTRY_TREES]


def ground_quad(x0, y0, x1, y1, color, rough=0.0, lift=0.0):
    e = lambda x, y: (x, y, land(x, y) + lift + (rough * (0.5 + 0.5 * math.sin(x * 0.31 + 1.7 * math.sin(y * 0.17)) * math.sin(y * 0.27 + x * 0.05)) if rough else 0.0))
    city.quad(e(x0, y0), e(x1, y0), e(x1, y1), e(x0, y1), color)


hole = [(x, y) for x, y in bowl]
for i in range(len(GROUND) - 1):
    for j in range(len(GROUND) - 1):
        x, y = -HALF + STEP * i, -HALF + STEP * j
        cx, cy = x + STEP / 2, y + STEP / 2
        r, z = math.hypot(cx - 40, cy), land(cx, cy)
        if woods(cx, cy, z):
            n = 6 if r < 1500 else 5 if r < 2600 else 2
            for a in range(n):
                for b in range(n):
                    u, v, e = x + STEP * a / n, y + STEP * b / n, STEP / n
                    clear = r > 1500 or all(free(u + e * p, v + e * q) for p in (0.1, 0.5, 0.9) for q in (0.1, 0.5, 0.9))   # 길·건물 자리에는 숲을 올리지 않는다
                    ground_quad(u, v, u + e, v + e, "lawn" if not clear else "sajwood" if r < 1500 else "sajfar", 0.0 if not clear else 1.2 if r < 1500 else 4.0)
        elif r < 130 + STEP:                                           # 구장 밑은 비운다 (그라운드 판이 따로 있다)
            for a in range(6):
                for b in range(6):
                    u, v = x + 10 * a, y + 10 * b
                    if not inside(hole, u + 5, v + 5):
                        ground_quad(u, v, u + 10, v + 10, "lawn", lift=0.04)
        else:
            green = -120 < cx < 520 and -260 < cy < 340
            ground_quad(x, y, x + STEP, y + STEP, "lawn" if green else "sajcity", lift=0.03)
ring(city, lambda d: rim(d) - 7.0, lambda d: rim(d) + (26 if home(d) < 42 else 12.5), 0.045, 0.045, "paving", step=3)

def house(x, y, w, l, yaw, h):
    z = land(x, y)
    city.box((x, y, z + h / 2 - 1), (w, l, h + 2), yaw, rnd.choice(("sajapt", "sajaptb", "sajaptc", "sajbrick", "sajcity")))
    city.box((x, y, z + h + 0.05), (w - 0.7, l - 0.7, 0.14), yaw, rnd.choice(("sajrooftop", "sajrooftop", "sajroofgray")))
    for k in range(int(h / 3) if math.hypot(x, y) < 1000 else 0):
        city.box((x, y, z + 1.8 + 3 * k), (w + 0.16, l * 0.72, 1.2), yaw, pane())
        if math.hypot(x, y) < 450:
            city.box((x, y, z + 1.8 + 3 * k), (w * 0.72, l + 0.16, 1.2), yaw, pane())
    occupy([(x - 5, y - 5), (x + 5, y - 5), (x + 5, y + 5), (x - 5, y + 5)], "집")


LOTS_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sajik_lots.json")
LOTS = json.load(open(LOTS_FILE, encoding="utf-8"))["lots"] if os.path.exists(LOTS_FILE) else []
for x, y, w, l, deg in LOTS:                                          # [연속지적도 2026-12-08] 지도에 건물이 없는 집터마다 터의 크기와 방향대로 한 채. 층수는 터 넓이로 어림
    if math.hypot(x - 40, y) > 150:
        house(x, y, w, l, math.radians(deg), rnd.choice((6, 9, 9, 12, 12) if w * l < 130 else (12, 12, 15, 15, 18)))
for _ in range(26000):                                                 # 지적도 바깥, 지도에 빠진 낮은 집들 [사진: 홈 뒤 서쪽 주택가의 녹색 옥상]
    x, y = rnd.triangular(-1500, 900, -380), rnd.triangular(-1300, 1300, -80)
    if -125 < x < 560 and -235 < y < 620 or land(x, y) > 22 or math.hypot(x, y) < (1580 if LOTS else 170):
        continue
    w, l, yaw = rnd.uniform(8, 13), rnd.uniform(8, 13), rnd.choice((0.03, 0.03, 0.08))
    if all(free(x + dx, y + dy) for dx in (-5, 0, 5) for dy in (-5, 0, 5)):
        house(x, y, w, l, yaw, rnd.choice((6, 9, 9, 12, 12, 15, 18)))


def plant(n, x0, x1, y0, y1, gap, k0=0.7, k1=1.3, ok=lambda x, y: True):
    cell = {}
    for x, y, _ in trees:
        cell.setdefault((int(x // 12), int(y // 12)), []).append((x, y))
    for _ in range(n * 12):
        if n == 0:
            break
        x, y = rnd.uniform(x0, x1), rnd.uniform(y0, y1)
        if not free(x, y) or not ok(x, y):
            continue
        i, j = int(x // 12), int(y // 12)
        if any((x - a) ** 2 + (y - b) ** 2 < gap * gap for u in (-1, 0, 1) for v in (-1, 0, 1) for a, b in cell.get((i + u, j + v), ())):
            continue
        cell.setdefault((i, j), []).append((x, y))
        trees.append((x, y, rnd.uniform(k0, k1)))
        n -= 1


belt = lambda x, y: (lambda d, r: home(d) > 46 and 13.5 < r - rim(d) < 46)(math.degrees(math.atan2(y, x - CX)) % 360, math.hypot(x - CX, y))
plant(330, -80, 190, -150, 150, 5.4, 0.75, 1.35, belt)                 # [위성 사진] 구장을 두른 짙은 나무 띠
far_enough = lambda x, y: not inside([at(rim(d) + 20, d)[:2] for d in range(0, 360, 10)], x, y)
plant(700, -120, 330, -240, 230, 4.2, 0.45, 1.25, far_enough)            # 공원과 주차장 둘레
plant(420, 150, 330, 190, 330, 4.5, 0.9, 1.5)                          # [사진] 체육관 오른쪽의 짙은 나무
plant(8200, 300, 1250, 60, 1050, 4.6, 0.6, 1.9, lambda x, y: woods(x, y, land(x, y)))   # 뒷산의 앞쪽 비탈
plant(6500, -420, 320, 190, 820, 4.6, 0.8, 1.9, lambda x, y: woods(x, y, land(x, y)))   # [사진] 1루 뒤 숲 언덕
plant(5200, -760, 330, 560, 1290, 7.0, 1.2, 2.2, lambda x, y: woods(x, y, land(x, y)) and (y > 815 or x < -415))   # 그 뒤의 봉우리까지
plant(500, -900, -150, -900, 900, 9.0, 0.5, 0.9)
for x0, x1, y0, y1 in ((-900, 1400, 1000, 2300), (1150, 2300, -200, 1500)):   # 먼 산
    plant(3000, x0, x1, y0, y1, 13.0, 1.7, 3.0, lambda x, y: woods(x, y, land(x, y)))
for r in MAP["roads"]:                                                # 가로수
    if r["kind"] in ("secondary", "tertiary"):
        w = WIDE[r["kind"]] / 2 + 3.5
        for p, q in zip(r["p"], r["p"][1:]):
            n = math.dist(p, q)
            for k in range(int(n / 9)):
                for s in (-1, 1):
                    x, y = p[0] + (q[0] - p[0]) * 9 * k / n - (q[1] - p[1]) / n * w * s, p[1] + (q[1] - p[1]) * 9 * k / n + (q[0] - p[0]) / n * w * s
                    if (int(x // 10), int(y // 10)) not in taken or taken[int(x // 10), int(y // 10)] == "길":
                        trees.append((x, y, rnd.uniform(0.7, 1.05)))

# --- 저장 ---
bad = [(d, round(front(d), 1), round(rear(d), 1), round(wall(d), 1)) for d in range(int(T0) + 1, 360 - int(T0)) if not front(d) > rear(d) >= wall(d) - 0.3]
assert not bad, f"관중석 앞줄이 담장보다 안쪽이다 {bad}"
bpy.ops.wm.read_factory_settings(use_empty=True)
objects = [m.build() for m in ((shell, field) if PREVIEW and os.environ.get("SAJIK_FAST") else (shell, field, city))]
if ADS:                                                               # 광고 면마다 그림의 제 칸을 편다
    data = objects[0].data
    for loop, spot in zip(data.loops, data.uv_layers["UVMap"].data):
        spot.uv = AD_UV.get(loop.vertex_index, spot.uv)
    for f in data.polygons:                                           # 게임은 뒷면을 그리지 않는다. 광고 면이 모두 그라운드를 보는지 확인
        assert f.vertices[0] not in AD_UV or f.normal.x * (40 - f.center.x) - f.normal.y * f.center.y > 0, ("뒤집힌 광고 면", tuple(f.center))
    if PREVIEW:
        mat = bpy.data.materials["sajads_" + kit.COL["sajads"]]
        photo = mat.node_tree.nodes.new("ShaderNodeTexImage")
        photo.image = bpy.data.images.load(ADS_FILE[:-4] + "png")
        mat.node_tree.links.new(photo.outputs["Color"], mat.node_tree.nodes["Principled BSDF"].inputs["Base Color"])
os.makedirs(OUT, exist_ok=True)
if not PREVIEW:
    import foliage
    foliage.export(OUT)                                               # 잎이 보이는 나무 네 가지
    carkit.export(OUT)                                                # 자동차
    for ob in objects:
        bpy.ops.object.select_all(action="DESELECT")
        ob.select_set(True)
        bpy.context.view_layer.objects.active = ob
        bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, ob.name + ".fbx"), use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR",
                                 add_leaf_bones=False, bake_anim=False)
    inl = os.path.join(REPO, "unreal/KBOBaseballUniverse/Source/KBOBaseballUniverse/KbuSajikSeats.inl")
    with open(inl, "w", encoding="utf-8", newline="\n") as out:
        out.write("// tools/stadium/sajik.py 가 만든다. 직접 고치지 않는다.\n")
        out.write(f"constexpr int16 SajikFence[] = {{{', '.join(str(round(r * 100)) for _, r in FENCE)}}}; // 이 모형을 만든 담장 거리\n")
        out.write("// 의자가 이어진 구간: 시작 x, y, z, 끝 x, y, z (cm), 의자 수, 색 (0 녹색, 1 주황, 2 탁자석, 3 외야 단체석, 4 옅은 녹색)\n")
        out.write("constexpr int16 SajikRows[][8] = {\n")
        for p, q, c, t in runs:
            out.write("\t{" + ", ".join(str(round(k * 100)) for k in (*p, *q)) + f", {c}, {t}}},\n")
        out.write("};\nconstexpr int16 SajikTrees[][5] = { // x, y (m), 크기 (%), 땅 높이 (m), 나무 (0 느티나무, 1 벚나무, 2 소나무, 3 메타세쿼이아)\n")
        for x, y, k in trees:
            h, u = land(x, y), random.Random(f"{x:.2f} {y:.2f}").random()
            kind = (2 if u < 0.38 else 0 if u < 0.80 else 1) if h > 12 else (2 if u < 0.10 else 0 if u < 0.60 else 1)   # 뒷산은 소나무가 섞인 숲 [어림]
            out.write(f"\t{{{round(x)}, {round(y)}, {round(k * 100)}, {round(h)}, {kind}}},\n")
        for x, y, z, h in cedars:
            out.write(f"\t{{{round(x)}, {round(y)}, {round(h * 10)}, {round(z)}, 3}},\n")
        out.write("};\n")
        out.write("constexpr int16 SajikLamps[][4] = { // 밤에 바닥을 비추는 가로등: x, y, 높이 (10cm), 0 주황 1 흰색. 구장에서 가까운 차례\n")
        for x, y, z, k in sorted(street, key=lambda t: math.hypot(t[0] - 40, t[1]) - 200 * t[3])[:130]:
            out.write(f"\t{{{round(x * 10)}, {round(y * 10)}, {round(z * 10)}, {k}}},\n")
        out.write("};\n")
        out.write("constexpr int16 SajikCars[][5] = { // x, y, 땅 높이 (10cm), 방향 (도), 차종과 색 (tools/stadium/cars.py 의 KINDS)\n")
        for x, y, z, yaw, k in cars:
            out.write(f"\t{{{round(x * 10)}, {round(y * 10)}, {round(z * 10)}, {round(math.degrees(yaw)) % 360}, {k}}},\n")
        out.write("};\n")
print("좌석", seat_count, "합계", sum(seat_count.values()), "구간", len(runs), "나무", len(trees), "차", len(cars))
for d in (0, 34, 66, 90, 120, 150, 180):
    print(f"각 {d}: 담장 {wall(d):.1f} 앞줄 {front(d):.1f} 통로 {ring_(d):.1f} 테두리 {rim(d):.1f} 높이 {z_rim(d):.1f}")
for ob in objects:
    print(ob.name, "면", len(ob.data.polygons), "재질", len(ob.data.materials))
worst = max(abs(math.hypot(*p) - lerp(FENCE, math.degrees(math.atan2(p[1], p[0])))) for p in outfield)
print(f"담장 오차 최대 {worst * 100:.2f} cm")
assert worst < 0.01

if PREVIEW:
    if os.environ.get("SAJIK_FAST"):                                   # 구장만 빨리 볼 때
        trees, cedars, cars = [], [], []
    import mathutils
    kit.COL.update(grass="4F7F35", grassb="466F30", soil="A9694A", seat0="2F6B52", seat1="BFB096", seat2="2F6B5A", seat3="2456A6", seat4="6FA593", treeleaf="3F6232", under="4E6B36")
    g, chairs, leaves, pick = Mesh("ground"), Mesh("chairs"), Mesh("leaves"), random.Random(1)
    for i in range(-10, 10):
        g.quad((-30, i * 8, 0), (125, i * 8, 0), (125, i * 8 + 8, 0), (-30, i * 8 + 8, 0), "grass" if i % 2 else "grassb")
    for c, r, z in (((18.44, 0), 29, 0.008), ((0, 0), 4, 0.04)):
        for i in range(48):
            p, q = [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in (math.tau * i / 48, math.tau * (i + 1) / 48)]
            if p[0] > abs(p[1]) - 3 or r < 5:
                g.quad((*c, z), p, q, (*c, z), "soil")
    g.quad((1.5, 0, 0.02), (19.4, -17.9, 0.02), (37.3, 0, 0.02), (19.4, 17.9, 0.02), "grass")
    for i in range(24):
        p, q = [(18.44 + 2.75 * math.cos(t), 2.75 * math.sin(t), 0.06) for t in (math.tau * i / 24, math.tau * (i + 1) / 24)]
        g.quad((18.44, 0, 0.06), p, q, (18.44, 0, 0.06), "soil")
    for p, q, n, t in runs:
        yaw = math.atan2(q[1] - p[1], q[0] - p[0])
        for i in range(n):
            f = i / max(1, n - 1)
            x, y, z = (p[k] + (q[k] - p[k]) * f for k in range(3))
            chairs.box((x, y, z + 0.45), (0.44, 0.22, 0.75), yaw, f"seat{t}")
    for x, y, k in trees:
        z = land(x, y)
        leaves.box((x, y, z + 4.2 * k), (4.6 * k, 4.6 * k, 5.4 * k), x, "treeleaf")
        leaves.box((x, y, z + 6.4 * k), (3.0 * k, 3.0 * k, 3.4 * k), x + 0.7, "treeleaf")
    for x, y, z, h in cedars:
        leaves.beam((x, y, z), (x, y, z + h), h * 0.22, "treeleaf")
    stock = {}
    for x, y, z, yaw, k in cars:                                      # 미리보기에도 실제로 놓일 차를 세운다
        if k not in stock:
            stock[k] = carkit.car(f"car{k}", *carkit.KINDS[k][:2]).build()
            stock[k].location = (0, 0, -50)
        ob = bpy.data.objects.new("c", stock[k].data)
        ob.location, ob.rotation_euler = (x, -y, z), (0, 0, -yaw)
        bpy.context.collection.objects.link(ob)
    for m in (g, chairs, leaves):
        m.build()
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples, scene.cycles.use_denoising, scene.cycles.max_bounces = 20, True, 3
    scene.render.resolution_x, scene.render.resolution_y = 1000, 666
    scene.view_settings.view_transform = "Standard"
    w = scene.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (0.72, 0.80, 0.90, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = 0.75
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle = 2.4, 0.02
    sun.rotation_euler = (math.radians(42), 0, math.radians(120))
    scene.collection.objects.link(sun)
    glass = bpy.data.materials.get("net_20242A")
    if glass:
        glass.node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = 0.06
    cam = scene.camera = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    cam.data.clip_end, cam.data.sensor_width = 9000, 36
    os.makedirs(PREVIEW, exist_ok=True)
    only = os.environ.get("SAJIK_SHOTS", "")
    for name, eye, to, lens, shift in (
            ("1_photo", (-63.9, 0, 33.4), (100, 0, 33.4), 36 * 566 / 1000, -0.121),          # 받은 사진 1과 같은 카메라
            ("2_aerial", (330, -55, 178), (28, 4, 0), 30, 0),                                 # 받은 사진 2와 비슷한 자리
            ("3_outside", (-190, -60, 40), (30, 0, 8), 30, 0),
            ("4_home", (-13, -2, 1.8), (90, 4, 9), 24, 0),
            ("5_first", (20, -8, 8), (14, 55, 5), 24, 0),
            ("6_top", (40, 0, 420), (40.1, 0, 0), 40, 0),
            ("7_gate", (-113, 3, 1.7), (-60, 0, 10.5), 20, 0),                                  # 정문 광장에 선 사람 눈높이
            ("9_left", (25, 20, 14), (95, -62, 8), 45, 0),
            ("0_right", (25, -20, 14), (95, 62, 8), 45, 0),
            ("g_gate2026", (-95, 0, 0.5), (-60, 0, 11.0), 36 * 230 / 625, 0),                      # 2026-08-28 정문 사진과 같은 자리
            ("c_cars", (2, 128, 13.0), (34, 163, 0.0), 24, 0),                                  # 1루 쪽 주차장
            ("h_hill", (20, -8, 8), (40, 55, 14), 24, 0),
            ("s_stage", at(34, 120, 8), at(50, 108, 2), 24, 0),
            ("i_seats", (14, 8, 4), (0, 46, 6), 24, 0),
            ("k_1st", (9.5, 30, 7.5), (-14, 52, 8.5), 24, 0),
            ("u_empty2026", (85.85, 7.65, 126.6), (25.42, 3.33, 47.04), 30, 0),                          # 2026-08-06 빈 관중석을 위에서 찍은 사진과 같은 자리 [베이스 여섯 점으로 풂, 오차 0.4픽셀]
            ("a_behind", (-1, 5, 2.2), (-14.5, 14, 1.4), 26, 0),                                   # 포수 뒤 특별석
            ("i_table", (-33, 6, 9), (-12, 0, 1), 26, 0),
            ("8_side", (-62, 72, 1.7), (-30, 45, 11), 20, 0)):
        if only and name[0] not in only:
            continue
        cam.location = (eye[0], -eye[1], eye[2])
        cam.rotation_euler = (mathutils.Vector((to[0], -to[1], to[2])) - cam.location).to_track_quat("-Z", "Y").to_euler()
        if name[0] == "u":
            cam.rotation_euler = (cam.rotation_euler.to_matrix() @ mathutils.Matrix.Rotation(0.047, 3, "Z")).to_euler()
        cam.data.lens, cam.data.shift_y = lens, shift
        scene.render.filepath = os.path.join(PREVIEW, name + ".png")
        bpy.ops.render.render(write_still=True)
        print("미리보기", name)

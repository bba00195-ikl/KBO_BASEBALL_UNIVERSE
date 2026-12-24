# 컨퀘스트 남한 육각형 지도 (docs/35): core/src/cards/conquest_map.inc 를 만든다.
# python tools/conquest/make_map.py  →  칸(행·열·화면 x·y)과 구단 본거지 칸
# 컨퀘스트 한반도 육각형 지도 시안 (out/conquest/컨퀘스트_한반도_시안.png)
import math, sys
sys.stdout.reconfigure(encoding="utf-8")

# 남한 해안선·군사분계선 (경도, 위도) 대략
OUT = [(126.15,37.72),(126.45,37.82),(126.68,37.93),(127.05,38.25),(127.6,38.32),(128.1,38.32),(128.36,38.62),
       (128.65,38.1),(129.05,37.6),(129.4,37.0),(129.45,36.5),(129.55,36.0),(129.4,35.5),(129.1,35.1),(128.8,35.0),(128.4,34.85),
       (127.8,34.8),(127.4,34.55),(126.9,34.4),(126.35,34.35),(126.25,34.6),(126.35,35.1),(126.6,35.55),(126.5,36.05),(126.15,36.6),
       (126.3,36.85),(126.8,37.0),(126.6,37.45)]
JEJU = (126.55, 33.85)  # 제주: 지도를 크게 보이려고 실제보다 북쪽으로 당김
DMZ = 38.0  # 대략 군사분계선 (지도 장식용 구분)
KX = math.cos(math.radians(37.5))

def inside(x, y, poly):
    c = False
    for i in range(len(poly)):
        x1, y1 = poly[i]; x2, y2 = poly[i - 1]
        if (y1 > y) != (y2 > y) and x < (x2 - x1) * (y - y1) / (y2 - y1) + x1:
            c = not c
    return c

R = 0.145  # 육각형 반지름 (위도 단위)
W = math.sqrt(3) * R  # 가로 간격 (투영 좌표)
cells = {}
for row in range(-5, 80):
    lat = 33.0 + row * 1.5 * R
    for col in range(-5, 60):
        px = col * W + (W / 2 if row % 2 else 0)
        lon = 124.0 + px / KX
        if inside(lon, lat, OUT) or (abs(lon - JEJU[0]) < 0.33 and abs(lat - JEJU[1]) < 0.16):
            cells[(row, col)] = (lon, lat)

def nbrs(rc):
    r, c = rc
    d = [(0, -1), (0, 1), (-1, 0), (1, 0), (-1, -1), (1, -1)] if r % 2 == 0 else [(0, -1), (0, 1), (-1, 0), (1, 0), (-1, 1), (1, 1)]
    return [(r + a, c + b) for a, b in d if (r + a, c + b) in cells]

TEAMS = [  # 이름, 연고 (경도, 위도), 색
    ("LG", (127.07, 37.53), (195, 10, 75)), ("두산", (127.10, 37.49), (19, 18, 48)), ("키움", (126.87, 37.50), (130, 0, 36)),
    ("SSG", (126.65, 37.44), (206, 14, 45)), ("KT", (127.01, 37.29), (35, 31, 32)), ("한화", (127.43, 36.32), (255, 102, 0)),
    ("삼성", (128.68, 35.84), (7, 76, 161)), ("KIA", (126.89, 35.17), (234, 0, 41)), ("롯데", (129.06, 35.19), (4, 30, 66)),
    ("NC", (128.58, 35.22), (49, 82, 136)),
]
def cube(rc):
    r, c = rc
    q = c - (r - (r & 1)) // 2
    return q, r
def dist(a, b):
    (q1, r1), (q2, r2) = cube(a), cube(b)
    return (abs(q1 - q2) + abs(r1 - r2) + abs(q1 + r1 - q2 - r2)) // 2
MIN = 3  # 본거지끼리 사이에 빈 칸 2개 (서울 3팀도 1~2칸 띄움)
home = {}
METRO = {"LG", "두산", "키움", "SSG", "KT"}  # 수도권끼리는 빈 칸 1개, 나머지는 2개
for name, (lo, la), col in sorted(TEAMS, key=lambda t: t[0] in METRO):  # 지방 구단 먼저 제자리에
    best = sorted((((lo - v[0]) * KX) ** 2 + (la - v[1]) ** 2, k) for k, v in cells.items()
                  if all(dist(k, h) >= (2 if name in METRO and o in METRO else MIN) for o, h in home.items()))
    home[name] = best[0][1]

ORG = {"KIA": "kia", "LG": "lg", "한화": "hanwha", "키움": "kiwoom", "NC": "nc", "삼성": "samsung", "롯데": "lotte", "두산": "doosan", "SSG": "ssg", "KT": "kt"}
keys = sorted(cells, key=lambda k: (-k[0], k[1]))  # 위(북)에서 아래로
idx = {k: i for i, k in enumerate(keys)}
xs = [(cells[k][0] - 124) * KX for k in keys]; ys = [cells[k][1] for k in keys]
x0, x1, y0, y1 = min(xs) - W / 2, max(xs) + W / 2, min(ys) - R, max(ys) + R
wide, tall = x1 - x0, y1 - y0
out = ["// tools/conquest/make_map.py 가 만든 파일. 손으로 고치지 않는다", f"// 칸 {len(keys)}개, 화면 비율 가로/세로 {wide / tall:.4f}, 육각형 반지름(세로 비율) {R / tall:.5f}",
       f"constexpr double kMapAspect = {wide / tall:.5f};", f"constexpr double kMapHex = {R / tall:.5f};", "constexpr MapCell kMapCells[] = {"]
for k in keys:
    out.append(f"    {{{k[0]}, {k[1]}, {(xs[idx[k]] - x0) / wide:.4f}, {(y1 - ys[idx[k]]) / tall:.4f}}},")
out.append("};")
order = ["KIA", "LG", "한화", "키움", "NC", "삼성", "롯데", "두산", "SSG", "KT"]
out.append("constexpr int kMapHomes[] = {" + ", ".join(str(idx[home[n]]) for n in order) + "}; // ConquestOrgs 순서")
import os
p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "core", "src", "cards", "conquest_map.inc")
open(p, "w", encoding="utf-8", newline="\n").write("\n".join(out) + "\n")
print("칸", len(keys), "본거지", {n: idx[home[n]] for n in order})

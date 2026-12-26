"""연속지적도에서 사직야구장 둘레의 집터(지목 '대')를 골라, 지도에 건물이 없는 집터마다 집 한 채의 자리를 sajik_lots.json 으로 저장한다 (docs/23).

  python sajik_lots.py <부산 연속지적도 zip> <출력>

자료: 국토교통부 연속지적도형정보(브이월드, AL_D002_26, 2026-12-08). 좌표계 EPSG:5186. 필요한 것: numpy, opencv-python, pyproj
"""
import json
import os
import struct
import sys
import zipfile

import cv2
import numpy as np
from pyproj import Transformer

from sajik_map import LAT0, LON0, local

R, S = 1650.0, 2                                          # 둘레 (m), 건물 겹침을 재는 그림의 1m 당 칸
to_tm = Transformer.from_crs(4326, 5186, always_xy=True)
to_deg = Transformer.from_crs(5186, 4326, always_xy=True)


def parcels(path):
    """(지번, 바깥 테두리) 둘레 안의 필지"""
    cx, cy = to_tm.transform(LON0, LAT0)
    z = zipfile.ZipFile(path)
    for name in [n for n in z.namelist() if n.endswith(".shp")]:
        b, pos, row, keep = z.read(name), 100, 0, {}
        while pos < len(b):
            size, p = struct.unpack_from(">i", b, pos + 4)[0] * 2, pos + 8
            if struct.unpack_from("<i", b, p)[0] in (5, 15):
                x0, y0, x1, y1 = struct.unpack_from("<4d", b, p + 4)
                if x0 < cx + R and x1 > cx - R and y0 < cy + R and y1 > cy - R:
                    k, m = struct.unpack_from("<2i", b, p + 36)
                    end = struct.unpack_from("<i", b, p + 48)[0] if k > 1 else m
                    q = np.frombuffer(b, "<f8", 2 * end, p + 44 + 4 * k).reshape(-1, 2)
                    keep[row] = np.array([local(*t) for t in zip(*to_deg.transform(q[:, 0], q[:, 1]))])
            pos, row = pos + 8 + size, row + 1
        with z.open(name[:-3] + "dbf") as f:
            _, head, wide = struct.unpack("<IHH", f.read(32)[4:12])
            table, at, i, fields = f.read(head - 32), 1, 0, {}
            while table[i] != 13:
                fields[table[i:i + 11].split(b"\0")[0].decode()] = (at, table[i + 16])
                at, i = at + table[i + 16], i + 32
            a, n = fields["A5"]
            done = 0
            for r in sorted(keep):
                skip = (r - done) * wide
                while skip:
                    skip -= len(f.read(min(skip, 1 << 24)))
                line, done = f.read(wide), r + 1
                yield line[a:a + n].decode("cp949", "ignore").strip(), keep[r]


here = os.path.dirname(os.path.abspath(__file__))
half = int((R + 100) * S)
grid = np.zeros((2 * half, 2 * half), "uint8")
px = lambda p: np.round(np.asarray(p, float) * S + half).astype("int32")
town = json.load(open(os.path.join(here, "sajik_map.json"), encoding="utf-8"))
way = np.zeros_like(grid)
for r in town["roads"]:
    cv2.polylines(way, [px(r["p"])], False, 1, 3 * S)
for b in town["buildings"]:
    if len(b["p"]) > 2:
        cv2.fillPoly(grid, [px(b["p"])], 1)
lots, seen = [], 0
for name, p in parcels(sys.argv[1]):
    if not name.endswith("대"):
        continue
    size = cv2.contourArea(p.astype("float32"))
    if not 45 < size < 1500:
        continue
    seen += 1
    q = px(p)
    x, y, w, h = cv2.boundingRect(q)
    if x < 0 or y < 0 or x + w > 2 * half or y + h > 2 * half:
        continue
    m = np.zeros((h, w), "uint8")
    cv2.fillPoly(m, [q - [x, y]], 1)
    if (grid[y:y + h, x:x + w] * m).sum() > 0.10 * m.sum():
        continue                                          # 지도에 이미 건물이 있다
    (cx, cy), (a, b), deg = cv2.minAreaRect(p.astype("float32"))
    k = min(0.88, (0.62 * size / (a * b)) ** 0.5)         # 집은 터의 6할 남짓 [어림: 건폐율 60%]
    if min(a, b) * k < 4:
        continue
    c = px(cv2.boxPoints(((cx, cy), (a * k, b * k), deg)))
    x, y, w, h = cv2.boundingRect(c)
    m = np.zeros((h, w), "uint8")
    cv2.fillPoly(m, [c - [x, y]], 1)
    if (way[y:y + h, x:x + w] * m).sum() > 0.03 * m.sum():
        continue                                          # 길 위에는 세우지 않는다
    lots.append([round(cx, 1), round(cy, 1), round(a * k, 1), round(b * k, 1), round(deg % 180, 1)])
json.dump({"source": "국토교통부 연속지적도형정보 2026-12-08 (브이월드)", "lots": lots}, open(sys.argv[2], "w", encoding="utf-8"), ensure_ascii=False, separators=(",", ":"))
print("집터", seen, "집을 세울 곳", len(lots))

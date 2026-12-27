"""사직야구장 둘레의 지도 자료를 모형 좌표로 바꿔 sajik_map.json 으로 저장한다. 지도가 바뀌었을 때만 다시 돌린다 (docs/23).

  python sajik_map.py <건물 json> <길 json> <지형 타일 폴더> <출력>

건물·길: OpenStreetMap Overpass 결과 (© OpenStreetMap 기여자, ODbL). 지형: AWS Terrain Tiles (terrarium, z13).
모형 좌표: 홈플레이트 원점, +x 중견수, +y 1루 (m). 홈의 자리와 방향은 홈 뒤에서 찍은 사진에 카메라를 맞춰 구했다.
"""
import json
import math
import os
import struct
import sys
import zlib

LAT0, LON0 = 35.1940, 129.0615
HOME, HEAD = (-9.94, 58.099), math.radians(-13.887)     # 기준점에서 홈까지 (동, 북 m), 중견수 방향 (정남에서 서쪽으로). 항공사진(카카오맵 2026-12)의 베이스 네 개로 잼. 예전 값 (-17.118, 54.059), -14.799 는 사진 카메라 맞춤이라 8.3m 어긋났다
FX, FY = -math.sin(HEAD), -math.cos(HEAD)
RX, RY = FY, -FX
TILES = (7032, 7033.999, 3239, 3242.999)                       # 받은 지형 타일의 범위
SKIP = {398183433}                                        # 건물이 아닌 테니스장
FLAT, EDGE = 230.0, 420.0                                # 구장 둘레는 평지로 두고 그 바깥에서 실제 높이로 이어 준다


def local(lon, lat):
    x, y = (lon - LON0) * 91000 - HOME[0], (lat - LAT0) * 110940 - HOME[1]
    return round(x * FX + y * FY, 1), round(x * RX + y * RY, 1)


def world(x, y):
    e, n = HOME[0] + x * FX + y * RX, HOME[1] + x * FY + y * RY
    return LON0 + e / 91000, LAT0 + n / 110940


def png(path):
    """8비트 RGB(A) PNG 를 푼다"""
    b, pos, data = open(path, "rb").read(), 8, b""
    while pos < len(b):
        n, kind = struct.unpack(">I4s", b[pos:pos + 8])
        if kind == b"IHDR":
            w, h, _, ct = struct.unpack(">IIBB", b[pos + 8:pos + 18])
        elif kind == b"IDAT":
            data += b[pos + 8:pos + 8 + n]
        pos += 12 + n
    c = 4 if ct == 6 else 3
    raw, prev, rows = zlib.decompress(data), bytearray(w * c), []
    for y in range(h):
        kind, line = raw[y * (w * c + 1)], bytearray(raw[y * (w * c + 1) + 1:(y + 1) * (w * c + 1)])
        for i in range(w * c):
            a, u = line[i - c] if i >= c else 0, prev[i]
            q = prev[i - c] if i >= c else 0
            if kind == 1:
                line[i] = (line[i] + a) & 255
            elif kind == 2:
                line[i] = (line[i] + u) & 255
            elif kind == 3:
                line[i] = (line[i] + (a + u) // 2) & 255
            elif kind == 4:
                p = a + u - q
                d = abs(p - a), abs(p - u), abs(p - q)
                line[i] = (line[i] + (a if d[0] <= d[1] and d[0] <= d[2] else u if d[1] <= d[2] else q)) & 255
        rows.append(line)
        prev = line
    return rows, c


def main(buildings, ground, tiles, out):
    cache = {}

    def height(x, y):
        lon, lat = world(x, y)
        n = 2 ** 13
        u, v = (lon + 180) / 360 * n, (1 - math.asinh(math.tan(math.radians(lat))) / math.pi) / 2 * n
        u, v = min(max(u, TILES[0]), TILES[1]), min(max(v, TILES[2]), TILES[3])      # 받은 타일 안으로
        key = int(u), int(v)
        if key not in cache:
            cache[key] = png(os.path.join(tiles, f"t_{key[0]}_{key[1]}.png"))
        rows, c = cache[key]
        i, j = int((u % 1) * 256) * c, int((v % 1) * 256)
        return rows[j][i] * 256 + rows[j][i + 1] + rows[j][i + 2] / 256 - 32768

    base = sorted(height(x, y) for x in range(-60, 140, 20) for y in range(-80, 90, 20))[40]
    step, half = 60, 2400
    side = range(-half, half + 1, step)

    def ease(x, y):
        k = min(1.0, max(0.0, (math.hypot(x - 40, y) - FLAT) / (EDGE - FLAT)))
        return round(max(0.0, height(x, y) - base) * k * k * (3 - 2 * k), 1)

    doc = {"source": "© OpenStreetMap contributors (ODbL), AWS Terrain Tiles", "base": round(base, 1), "step": step, "half": half,
           "ground": [[ease(x, y) for y in side] for x in side], "buildings": [], "roads": [], "areas": []}
    for e in json.load(open(buildings, encoding="utf8"))["elements"]:
        t = e.get("tags", {})
        if e["type"] != "way" or "building" not in t and t.get("leisure") != "pitch":
            continue
        p = [local(q["lon"], q["lat"]) for q in e["geometry"]][:-1]
        if t.get("leisure") == "pitch":
            doc["areas"].append({"kind": t.get("sport", "pitch"), "p": p})
        if "building" in t and e["id"] not in SKIP:
            h = float(t["height"]) if t.get("height", "").replace(".", "").isdigit() else 2.95 * float(t["building:levels"]) if t.get("building:levels", "").isdigit() else 0
            doc["buildings"].append({"id": e["id"], "kind": t["building"], "name": t.get("name", ""), "h": round(h, 1), "p": p})
    for e in json.load(open(ground, encoding="utf8"))["elements"]:
        t = e.get("tags", {})
        if e["type"] != "way" or "geometry" not in e:
            continue
        p = [local(q["lon"], q["lat"]) for q in e["geometry"]]
        if "highway" in t:
            doc["roads"].append({"kind": t["highway"], "lanes": t.get("lanes", ""), "p": p})
        elif t.get("amenity") == "parking":
            doc["areas"].append({"kind": "parking", "p": p[:-1]})
    with open(out, "w", encoding="utf8", newline="\n") as f:
        json.dump(doc, f, ensure_ascii=False, separators=(",", ":"))
    print("기준 높이", doc["base"], "건물", len(doc["buildings"]), "길", len(doc["roads"]), "바닥", len(doc["areas"]), "높이 없는 건물", sum(b["h"] == 0 for b in doc["buildings"]))
    print("가장 높은 곳", max(max(r) for r in doc["ground"]))


if __name__ == "__main__":
    main(*sys.argv[1:])

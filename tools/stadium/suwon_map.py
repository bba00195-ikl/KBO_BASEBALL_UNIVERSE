"""수원 구장 둘레의 지도 자료를 모형 좌표로 바꿔 suwon_map.json 으로 저장한다 (docs/28). 쓰는 법과 자료 출처는 sajik_map.py 와 같다.

홈의 자리와 방위는 항공사진(카카오맵 2026-12)의 베이스에서 쟀다 (어림 오차 0.5m, 1도).
"""
import json
import math
import sys

import sajik_map as m

LAT, LON, EAST, NORTH = 37.300234, 127.009633, 88660, 110983                              # 홈의 자리, 1도의 길이 (m)
AZ = math.radians(170.8)                                   # 홈에서 중견수를 보는 방위
FE, FN = math.sin(AZ), math.cos(AZ)


def local(lon, lat):
    e, n = (lon - LON) * EAST, (lat - LAT) * NORTH
    return round(e * FE + n * FN, 1), round(e * FN - n * FE, 1)


def world(x, y):
    return LON + (x * FE + y * FN) / EAST, LAT + (x * FN - y * FE) / NORTH


m.local, m.world = local, world
m.TILES = (6985, 6986.999, 3179, 3180.999)
m.SKIP = {7031781}

if __name__ == "__main__":
    m.main(*sys.argv[1:])
    doc = json.load(open(sys.argv[4], encoding="utf8"))
    for e in json.load(open(sys.argv[2], encoding="utf8"))["elements"]:      # 물, 공원, 철길
        t = e.get("tags", {})
        p = [local(q["lon"], q["lat"]) for q in e.get("geometry", [])]
        if t.get("natural") == "water" or t.get("leisure") == "park":
            doc["areas"].append({"kind": "water" if t.get("natural") == "water" else "park", "p": p[:-1]})
        elif "waterway" in t or t.get("railway") in ("rail", "subway"):
            doc["roads"].append({"kind": t.get("waterway") or t["railway"], "lanes": "", "p": p, "tunnel": t.get("tunnel", ""), "bridge": t.get("bridge", "")})
    for e in doc["buildings"]:      # 이름은 쓰지 않는다
        e.pop("name", None)
    with open(sys.argv[4], "w", encoding="utf8", newline="\n") as f:
        json.dump(doc, f, ensure_ascii=False, separators=(",", ":"))

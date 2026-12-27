"""잠실야구장 둘레의 지도 자료를 모형 좌표로 바꿔 jamsil_map.json 으로 저장한다. 지도가 바뀌었을 때만 다시 돌린다 (docs/21).

  python jamsil_map.py <오버패스 json> <서울시 가로수 xlsx> <출력>

건물·길·물·숲: OpenStreetMap (© OpenStreetMap 기여자, ODbL). 가로수: 서울 열린데이터광장 '서울시 가로수 위치정보' 2026.
모형 좌표: 홈플레이트 원점, +x 중견수, +y 1루 (m). 홈의 자리와 방향은 카카오맵 항공사진(0.25 m/px)의 베이스 넷에 맞춰 구했다 (오차 0.24 m).
"""
import json
import math
import sys

from pyproj import Transformer

HOME = (206368.19, 545900.14)                       # EPSG:5186 (m)
AZ = math.radians(196.10)               # 중견수 방향의 방위각
CENTER, FAR = (43.6, 0.0), 1700.0       # 이 반지름 안의 것만
STADIUM = 60.0                          # 야구장 건물 자신은 뺀다 (모형이 있다)
to_m = Transformer.from_crs(4326, 5186, always_xy=True)
HEIGHT = {"apartments": 39.0, "commercial": 17.0, "office": 30.0, "hotel": 32.0, "retail": 9.0, "residential": 11.0, "house": 7.0,
          "school": 14.0, "church": 14.0, "public": 12.0, "roof": 5.0, "yes": 11.0}


KNOWN = {"올림픽 주경기장": 45.0, "잠실체육관": 27.0, "서울특별시 학생체육관": 24.0, "잠실실내수영장": 23.0, "잠실보조수영장": 12.0}   # 사진 어림


def local(lon, lat):
    e, n = to_m.transform(lon, lat)
    e, n = e - HOME[0], n - HOME[1]
    return round(e * math.sin(AZ) + n * math.cos(AZ), 1), round(e * math.cos(AZ) - n * math.sin(AZ), 1)


def number(text):
    try:
        return float(str(text).replace("m", "").strip())
    except ValueError:
        return 0.0


def near(p, r=FAR):
    return any(math.hypot(x - CENTER[0], y - CENTER[1]) < r for x, y in p)


def join(lines):
    """관계(relation)의 끊어진 바깥선들을 이어 고리로 만든다"""
    lines, done = [list(l) for l in lines if len(l) > 1], []
    while lines:
        a = lines.pop()
        while a[0] != a[-1]:
            k = next((i for i, l in enumerate(lines) if a[-1] in (l[0], l[-1])), None)
            if k is None:
                break
            l = lines.pop(k)
            a += (l if l[0] == a[-1] else l[::-1])[1:]
        done.append(a)
    return done


def clip(p, half=2600.0):
    """닫힌 고리를 네모 안으로 자른다 (강처럼 아주 큰 면)"""
    p = p[:-1]
    for axis, sign in ((0, 1), (0, -1), (1, 1), (1, -1)):
        q, inside = [], lambda a: a[axis] * sign <= half
        for a, b in zip(p, p[1:] + p[:1]):
            if inside(a):
                q.append(a)
            if inside(a) != inside(b):
                t = (half * sign - a[axis]) / (b[axis] - a[axis])
                q.append((round(a[0] + (b[0] - a[0]) * t, 1), round(a[1] + (b[1] - a[1]) * t, 1)))
        p = q
        if not p:
            return []
    return p + p[:1]


def main(osm, trees, out):
    doc = {"note": "© OpenStreetMap contributors (ODbL) 2026-12-26, 서울시 가로수 위치정보 2026 (서울 열린데이터광장)",
           "roads": [], "foot": [], "areas": [], "buildings": [], "trees": []}
    for e in json.load(open(osm, encoding="utf8"))["elements"]:
        t = e.get("tags", {})
        if e["type"] == "node":
            continue
        rings = [e["geometry"]] if e["type"] == "way" and "geometry" in e else [m["geometry"] for m in e.get("members", []) if m.get("role") == "outer" and "geometry" in m]
        for p in join([[local(q["lon"], q["lat"]) for q in g if q] for g in rings]):
            if p[0] == p[-1] and "building" not in t and "highway" not in t:
                p = clip(p)
            if len(p) < 2 or not near(p):
                continue
            if t.get("building", "no") != "no":
                cx, cy = sum(x for x, _ in p) / len(p), sum(y for _, y in p) / len(p)
                if math.hypot(cx - CENTER[0], cy - CENTER[1]) < STADIUM or len(p) < 4:
                    continue
                h = KNOWN.get(t.get("name", "")) or number(t.get("height", 0)) or 3.0 * number(t.get("building:levels", 0))
                doc["buildings"].append({"n": t.get("name", ""), "k": t["building"], "h": round(h or HEIGHT.get(t["building"], 11.0), 1), "known": int(h > 0), "p": p[:-1]})
            elif "highway" in t:
                if t["highway"] in ("construction", "proposed", "raceway") or t.get("area") == "yes":
                    continue
                r = {"k": t["highway"], "n": t.get("name", ""), "lanes": int(number(t.get("lanes", 0))), "bridge": int(t.get("bridge", "no") != "no"), "tunnel": int(t.get("tunnel", "no") != "no"), "layer": int(number(t.get("layer", 0))), "p": p}
                doc["foot" if t["highway"] in ("footway", "path", "steps", "cycleway", "pedestrian") else "roads"].append(r)
            else:
                k = t.get("waterway") or t.get("natural") or t.get("leisure") or t.get("landuse") or t.get("man_made")
                if k and not (k in ("river", "stream", "drain") and p[0] != p[-1] and max(map(abs, p[0] + p[-1])) > 9000) and k not in ("tree_row", "sports_centre", "embankment"):
                    doc["areas"].append({"k": k, "n": t.get("name", ""), "sport": t.get("sport", ""), "closed": int(p[0] == p[-1]), "p": p})
    import openpyxl
    book = openpyxl.load_workbook(trees, read_only=True)
    for sheet in book:
        rows = sheet.iter_rows(values_only=True)
        a, b, s = 5, 6, 2               # 표 셋째 줄이 머리글: 좌표(경도), 좌표(위도), 수종
        for row in rows:
            lon, lat = number(row[a]), number(row[b])
            if 127.05 < lon < 127.09 and 37.50 < lat < 37.53:
                x, y = local(lon, lat)
                if near([(x, y)], 800.0) and not near([(x, y)], 101.0):
                    doc["trees"].append([x, y, str(row[s])])
    with open(out, "w", encoding="utf8", newline="\n") as f:
        json.dump(doc, f, ensure_ascii=False, separators=(",", ":"))
    print({k: len(v) for k, v in doc.items()}, "높이가 지도에 있는 건물", sum(b["known"] for b in doc["buildings"]))


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8")
    main(*sys.argv[1:])

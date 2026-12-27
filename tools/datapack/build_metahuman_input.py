"""메타휴먼 입력 자료 만들기 (docs/33 §4).

사용: python tools/datapack/build_metahuman_input.py <looks.jsonl> <출력 폴더>
  looks.jsonl = `kbu looks --save <저장파일>` 출력 (코어 MakePlayerLook 값·OVR·소속)

출력 폴더는 로컬 전용이다 (실명·사진이 들어가므로 저장소에 넣지 않는다).
"""
import json
import sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "data" / "packs" / "kbo_2026"
KBO_ORGS = ["kbo:team_lg", "kbo:team_hanwha", "kbo:team_ssg", "kbo:team_samsung", "kbo:team_nc",
            "kbo:team_kt", "kbo:team_lotte", "kbo:team_kia", "kbo:team_doosan", "kbo:team_kiwoom"]
S_PER_TEAM = 10  # 결정 2 (기본안): 구단별 OVR 상위 10명
POS_KO = {"P": "투수", "C": "포수", "1B": "1루수", "2B": "2루수", "3B": "3루수", "SS": "유격수",
          "LF": "좌익수", "CF": "중견수", "RF": "우익수", "DH": "지명타자"}


def build_class(bmi):
    return "마름" if bmi < 22 else "보통" if bmi < 25 else "건장" if bmi < 28 else "큼"


def main(looks_path, out_dir):
    sys.stdout.reconfigure(encoding="utf-8")
    out = Path(out_dir)
    out.mkdir(parents=True, exist_ok=True)
    players = {p["id"]: p for p in json.load(open(PACK / "players.json", encoding="utf-8"))["players"]}
    teams = json.load(open(PACK / "teams.json", encoding="utf-8"))["teams"]
    appearance = json.load(open(PACK / "appearance.json", encoding="utf-8"))
    looks = {}
    for line in open(looks_path, encoding="utf-8-sig"):
        line = line.strip()
        if line.startswith("{"):
            r = json.loads(line)
            looks[r["id"]] = r

    first_team = {}
    team_name = {}
    for t in teams:
        team_name[t["id"]] = t["nameKo"]
        if t.get("level") == "first":
            for pid in t.get("roster", []):
                first_team[pid] = t["id"]

    rows = []
    for pid, lk in looks.items():
        if lk["org"] not in KBO_ORGS or pid not in players:
            continue
        p = players[pid]
        car = p.get("career") or {}
        rows.append({
            "id": pid,
            "nameKo": p["nameKo"],
            "org": lk["org"],
            "orgNameKo": team_name.get(lk["org"], ""),
            "level": "first" if pid in first_team else "futures",
            "origin": p.get("origin", "domestic"),
            "birthDate": p.get("birthDate"),
            "heightCm": p.get("heightCm"),
            "weightKg": p.get("weightKg"),
            "throws": p.get("throws"),
            "bats": p.get("bats"),
            "role": p.get("role"),
            "primaryPosition": p.get("primaryPosition"),
            "positionKo": POS_KO.get(p.get("primaryPosition"), p.get("primaryPosition")),
            "uniformNumber": car.get("uniformNumber"),
            "ovr": lk["ovr"],
            "inPop": lk["inPop"],
        })

    # 얼굴 등급: S = 구단별 OVR 상위 10명(1군) + 1군 외국인, A = 나머지 1군, B = 퓨처스 등
    by_org = defaultdict(list)
    for r in rows:
        if r["level"] == "first":
            by_org[r["org"]].append(r)
    s_ids = set()
    for org, lst in by_org.items():
        lst.sort(key=lambda r: -r["ovr"])
        s_ids.update(r["id"] for r in lst[:S_PER_TEAM])
        s_ids.update(r["id"] for r in lst if r["origin"] != "domestic")

    tiers, bodies = [], []
    for r in sorted(rows, key=lambda r: (r["org"], -r["ovr"])):
        lk = looks[r["id"]]
        tier = "S" if r["id"] in s_ids else "A" if r["level"] == "first" else "B"
        tiers.append({"id": r["id"], "nameKo": r["nameKo"], "org": r["org"], "tier": tier, "ovr": r["ovr"],
                      "foreign": r["origin"] != "domestic", "needsPhoto": tier == "S",
                      "faceAsset": lk["faceAsset"], "facePreset": lk["facePreset"], "skinTone": lk["skinTone"],
                      "hairStyle": lk["hairStyle"], "beardStyle": lk["beardStyle"]})
        h, w = r["heightCm"] or 180, r["weightKg"] or 80
        bmi = w / (h / 100) ** 2
        bodies.append({"id": r["id"], "heightCm": h, "weightKg": w, "bmi": round(bmi, 2),
                       "buildClass": build_class(bmi), "build": lk["build"],
                       "heightNorm": round(min(1, max(0, (h - 165) / 40)), 4),
                       "massNorm": round(min(1, max(0, (bmi - 18) / 16)), 4),
                       "shoulderScale": lk["shoulderScale"], "legScale": lk["legScale"],
                       "throws": r["throws"], "bats": r["bats"], "throwSlot": lk["throwSlot"],
                       "armAngleDeg": lk["armAngleDeg"], "stance": lk["stance"]})

    kits = []
    for k in appearance.get("teamKits", []):
        kits.append({**k, "orgNameKo": team_name.get(k["team"], ""),
                     "home": {"base": "#FFFFFF", "trim": k["primary"], "number": k["primary"], "name": k["primary"]},
                     "away": {"base": k["primary"], "trim": k["secondary"], "number": k["accent"], "name": k["accent"]},
                     "verified": False})

    note = "로컬 전용 (docs/33). 실명 포함, 저장소에 넣지 않는다."
    for name, data in (("players.json", rows), ("face_tiers.json", tiers), ("body_params.json", bodies),
                       ("team_kits.json", kits)):
        json.dump({"_note": note, "items": data}, open(out / name, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
    cnt = defaultdict(int)
    for t in tiers:
        cnt[t["tier"]] += 1
    print(f"선수 {len(rows)}명, 등급 {dict(cnt)}, 외국인 S {sum(1 for t in tiers if t['tier']=='S' and t['foreign'])}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

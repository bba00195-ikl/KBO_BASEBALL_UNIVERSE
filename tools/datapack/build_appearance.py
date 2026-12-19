"""data/packs/kbo_2026/appearance.json 생성 (20 문서 §3.3).

build_kbo_pack.py 다음에 실행한다.
- 투구 폼: 나무위키 분류(data/raw/arm_slots_namu.txt)로 사이드암·언더핸드를 구분해 적는다 (2026-12-19).
  그 자료에 없고 KBO 투타 표기가 "우언·좌언"이면 sidearm 으로 둔다.
  나머지 선수의 외형은 코어가 선수 ID 로 생성한다 (domain/appearance.cpp).
- 팀 색: 공식 색상 코드를 확인하지 못한 근사값이다 (2026-12-15). 7-4 유니폼 제작 때 확인한다.
"""
import json
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from build_kbo_pack import arm_slot  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
PACK = ROOT / "data" / "packs" / "kbo_2026"
RAW = ROOT / "data" / "raw" / "kbo_2026" / "players.json"

SUBMARINE: set[str] = set()  # 확인된 언더핸드 투수의 선수 ID ("kbo:p12345")

TEAM_COLORS = {  # (주색, 보조색, 강조색) — 미검증 근사값
    "kbo:team_lg": ("#C30452", "#000000", "#FFFFFF"),
    "kbo:team_doosan": ("#131230", "#ED1C24", "#FFFFFF"),
    "kbo:team_ssg": ("#CE0E2D", "#FFB81C", "#FFFFFF"),
    "kbo:team_kiwoom": ("#570514", "#B07F4A", "#FFFFFF"),
    "kbo:team_hanwha": ("#FC4E00", "#07111F", "#FFFFFF"),
    "kbo:team_samsung": ("#074CA1", "#C0C0C0", "#FFFFFF"),
    "kbo:team_kia": ("#EA0029", "#06141F", "#FFFFFF"),
    "kbo:team_lotte": ("#041E42", "#D00F31", "#FFFFFF"),
    "kbo:team_nc": ("#315288", "#AF917B", "#FFFFFF"),
    "kbo:team_kt": ("#000000", "#EB1C24", "#FFFFFF"),
}


def main() -> None:
    raw = json.loads(RAW.read_text(encoding="utf-8"))
    raw = raw if isinstance(raw, list) else list(raw.values())
    players = json.loads((PACK / "players.json").read_text(encoding="utf-8"))["players"]
    pitchers = {p["id"] for p in players if p["role"] != "fielder"}

    looks = {}
    for r in raw:
        pid = f"kbo:p{r['id']}"
        prof = r.get("profile") or {}
        handed = prof.get("handed") or ""
        if pid not in pitchers:
            continue
        # 실제 투구 폼 자료(data/raw/arm_slots_namu.txt)가 먼저, 없으면 KBO 표기 "우언" → 사이드암 (2026-12-19)
        slot = arm_slot(prof.get("name", ""), prof.get("birth", ""))
        if slot is None and len(handed) >= 2 and handed[1] == "언":
            slot = "sidearm"
        if pid in SUBMARINE:
            slot = "submarine"
        if slot:
            looks[pid] = {"id": pid, "throwSlot": slot}

    out = {
        "_note": "teamKits 색상은 공식 코드 미확인 근사값 (tools/datapack/build_appearance.py)",
        "players": [looks[k] for k in sorted(looks)],
        "teamKits": [
            {"team": t, "primary": a, "secondary": b, "accent": c} for t, (a, b, c) in sorted(TEAM_COLORS.items())
        ],
    }
    path = PACK / "appearance.json"
    path.write_text(json.dumps(out, ensure_ascii=False, indent=1) + "\n", encoding="utf-8", newline="\n")
    print(f"{path}: 투구 폼 {len(looks)}명, 팀 색 {len(TEAM_COLORS)}팀")


if __name__ == "__main__":
    main()

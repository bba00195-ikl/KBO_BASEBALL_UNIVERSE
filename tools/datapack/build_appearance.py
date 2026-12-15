"""data/packs/kbo_2026/appearance.json 생성 (20 문서 §3.3).

build_kbo_pack.py 다음에 실행한다.
- 투구 폼: KBO 공식 선수 정보의 투타 표기 "우언·좌언"(언더핸드 계열)만 적는다. 사이드암과 언더는
  자료에서 구분되지 않으므로 sidearm 으로 두고, 확인된 선수만 SUBMARINE 에 추가한다.
  나머지 선수의 외형은 코어가 선수 ID 로 생성한다 (domain/appearance.cpp).
- 팀 색: 공식 색상 코드를 확인하지 못한 근사값이다 (2026-12-15). 7-4 유니폼 제작 때 확인한다.
"""
import json
import pathlib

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
        handed = (r.get("profile") or {}).get("handed") or ""
        if pid in pitchers and len(handed) >= 2 and handed[1] == "언":
            looks[pid] = {"id": pid, "throwSlot": "submarine" if pid in SUBMARINE else "sidearm"}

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

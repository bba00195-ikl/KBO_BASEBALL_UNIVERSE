"""구단 로고를 KBO 공식 사이트에서 받아 data/logos/ 에 둔다 (개인 용도).

로고는 구단의 상표라 저장소에는 넣지 않는다 (.gitignore). 파일이 없으면 게임은 구단 색 줄만 보여 준다.
사용: python tools/datapack/fetch_logos.py
"""
import pathlib
import urllib.request

BASE = "https://6ptotvmi5753.edge.naverncp.com/KBO_IMAGE/KBOHome/resources/images/emblem/regular/"
LOGOS = {
    "lg": "2022/LG", "doosan": "2025/OB", "ssg": "2024/SK", "kiwoom": "2022/WO", "hanwha": "2025/HH",
    "samsung": "2022/SS", "kia": "2022/HT", "lotte": "2022/LT", "nc": "2022/NC", "kt": "2022/KT",
}
OUT = pathlib.Path(__file__).resolve().parents[2] / "data" / "logos"

OUT.mkdir(parents=True, exist_ok=True)
for team, path in LOGOS.items():
    with urllib.request.urlopen(f"{BASE}{path}.png", timeout=30) as r:
        data = r.read()
    if not data.startswith(b"\x89PNG"):
        raise SystemExit(f"{team}: PNG 가 아닙니다")
    (OUT / f"team_{team}.png").write_bytes(data)
    print(f"team_{team}.png {len(data)} B")

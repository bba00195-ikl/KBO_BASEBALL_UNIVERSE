"""가상 10구단 테스트 데이터 팩 생성기 (12 문서 §6.1).

실존 구단·선수와 무관한 가상 데이터를 만든다. 같은 시드 = 같은 결과.
생성 대상: players.json, teams.json, stadiums.json
직접 관리 대상(생성하지 않음): manifest.json, definitions.json, rulesets.json, calibration.json

사용법:
    python -I tools/datapack/gen_test_league.py --seed 20261214 --out data/packs/test_league
"""

from __future__ import annotations

import argparse
import json
import random
import sys
from pathlib import Path

SURNAMES = list("김이박최정강조윤장임한오서신권황안송전홍유고문양손배백허남심노하곽성차주우구민류나진지엄채원천방공현함변염여추도소석선설마길연위표명기반왕금옥육인맹제모탁국어은편용")
GIVEN_SYLLABLES = list("민준서현도윤하지우예건시영재성태한동진호석규찬혁수빈훈경원상용기철범선주승연우정환희택형광명")

TEAMS = [
    ("blue_hawks", "서울 블루호크스", "블루호크스"),
    ("seagulls", "인천 시걸스", "시걸스"),
    ("thunders", "수원 썬더스", "썬더스"),
    ("stars", "대전 스타즈", "스타즈"),
    ("phoenix", "광주 피닉스", "피닉스"),
    ("blazes", "대구 블레이즈", "블레이즈"),
    ("mariners", "부산 마리너스", "마리너스"),
    ("mountaineers", "창원 마운티니어스", "마운티니어스"),
    ("orcas", "울진 오르카스", "오르카스"),
    ("falcons", "청주 팰컨스", "팰컨스"),
]

# 월별 평균 기온(℃)과 경기일 강수 확률 — 한국 중부 기후를 단순화한 값
BASE_TEMP = [-2, 1, 7, 13, 18, 23, 26, 26, 21, 15, 8, 1]
BASE_RAIN = [0.05, 0.06, 0.10, 0.12, 0.13, 0.20, 0.33, 0.28, 0.16, 0.09, 0.08, 0.06]

BAT_KEYS = ["CON_L", "CON_R", "POW_L", "POW_R", "EYE", "DIS", "SPD", "BRS", "STL", "FLD_RANGE",
            "FLD_HANDS", "FLD_REACT", "ARM_STR", "ARM_ACC", "BNT", "LAU", "PUL", "BLK", "POP", "LED"]
PIT_KEYS = ["CTL", "CMD", "STF", "STA", "REC", "BRK", "CLU", "HLD", "PFD", "DEC", "VS_L", "VS_R"]
SECONDARY_PITCHES = ["SL", "CU", "CH", "FS", "FT", "FC", "FO", "SI", "SW", "KC"]


def clamp(v: float, lo: int = 15, hi: int = 95) -> int:
    return int(max(lo, min(hi, round(v))))


class Generator:
    def __init__(self, seed: int):
        self.rng = random.Random(seed)
        self.used_names: set[str] = set()
        self.player_count = 0

    def attr(self, mean: float = 50.0, sd: float = 12.0) -> int:
        return clamp(self.rng.gauss(mean, sd))

    def name(self) -> str:
        while True:
            n = (self.rng.choice(SURNAMES) + self.rng.choice(GIVEN_SYLLABLES)
                 + self.rng.choice(GIVEN_SYLLABLES))
            if n not in self.used_names:
                self.used_names.add(n)
                return n

    def birth_date(self) -> str:
        age = self.rng.randint(20, 37)
        year = 2026 - age
        return f"{year:04d}-{self.rng.randint(1, 12):02d}-{self.rng.randint(1, 28):02d}"

    def next_id(self) -> str:
        self.player_count += 1
        return f"test:player_{self.player_count:04d}"

    def batting(self, position: str, quality: float) -> dict[str, int]:
        b = {k: self.attr(50 + quality) for k in BAT_KEYS}
        con = self.attr(50 + quality)
        b["CON_L"] = clamp(con + self.rng.gauss(0, 5))
        b["CON_R"] = clamp(con + self.rng.gauss(0, 5))
        pw = self.attr(50 + quality)
        if position in ("1B", "LF", "RF", "3B"):
            pw = clamp(pw + 8)
        if position in ("SS", "2B", "CF", "C"):
            pw = clamp(pw - 6)
        b["POW_L"] = clamp(pw + self.rng.gauss(0, 5))
        b["POW_R"] = clamp(pw + self.rng.gauss(0, 5))
        if position in ("SS", "2B", "CF"):
            b["FLD_RANGE"] = clamp(b["FLD_RANGE"] + 10)
            b["SPD"] = clamp(b["SPD"] + 8)
        if position == "C":
            b["SPD"] = clamp(b["SPD"] - 15)
            b["BLK"] = self.attr(58)
            b["POP"] = self.attr(58)
            b["LED"] = self.attr(58)
        else:
            b["BLK"] = self.attr(30, 8)
            b["POP"] = self.attr(30, 8)
            b["LED"] = self.attr(30, 8)
        b["STL"] = clamp(b["SPD"] * 0.7 + self.rng.gauss(15, 8))
        b["LAU"] = self.attr(50, 10)
        b["PUL"] = self.attr(50, 10)
        return b

    def fielder(self, position: str, quality: float) -> dict:
        positions = {position: self.attr(68, 10)}
        alt = {"SS": ["2B", "3B"], "2B": ["SS", "1B"], "3B": ["1B", "SS"], "1B": ["LF", "RF"],
               "LF": ["RF", "1B"], "CF": ["LF", "RF"], "RF": ["LF", "1B"], "C": ["1B"]}[position]
        for p in alt:
            if self.rng.random() < 0.7:
                positions[p] = self.attr(52, 10)
        positions["DH"] = 60
        throws = "R" if (position in ("SS", "2B", "3B", "C") or self.rng.random() < 0.75) else "L"
        r = self.rng.random()
        bats = "L" if r < 0.35 else ("S" if r < 0.40 else "R")
        return {
            "id": self.next_id(), "nameKo": self.name(), "birthDate": self.birth_date(),
            "throws": throws, "bats": bats,
            "heightCm": clamp(self.rng.gauss(181, 5), 165, 198), "weightKg": clamp(self.rng.gauss(85, 8), 65, 115),
            "role": "fielder", "primaryPosition": position, "positions": positions,
            "batting": self.batting(position, quality), "pitching": None,
            "tendencies": {"tempo": 0.5},
        }

    def pitcher(self, starter: bool, quality: float) -> dict:
        p = {k: self.attr(50 + quality) for k in PIT_KEYS}
        p["STA"] = self.attr(68 if starter else 38, 10)
        p["VS_L"] = self.attr(50, 8)
        p["VS_R"] = self.attr(50, 8)
        throws = "L" if self.rng.random() < 0.3 else "R"
        arsenal = [{"type": "FF", "proficiency": self.attr(55 + quality)}]
        extra = self.rng.randint(2, 4) if starter else self.rng.randint(1, 3)
        for t in self.rng.sample(SECONDARY_PITCHES, extra):
            arsenal.append({"type": t, "proficiency": self.attr(50 + quality)})
        velo = self.rng.gauss(143.0 if starter else 145.0, 3.5) + quality * 0.15
        return {
            "id": self.next_id(), "nameKo": self.name(), "birthDate": self.birth_date(),
            "throws": throws, "bats": throws if self.rng.random() < 0.8 else ("L" if throws == "R" else "R"),
            "heightCm": clamp(self.rng.gauss(184, 5), 168, 200), "weightKg": clamp(self.rng.gauss(88, 8), 68, 120),
            "role": "pitcher", "primaryPosition": "P", "positions": {"P": self.attr(60, 10)},
            "batting": {k: self.attr(22, 6) for k in BAT_KEYS},
            "pitching": p, "fastballKmh": round(min(158.0, max(130.0, velo)), 1),
            "arsenal": arsenal, "tendencies": {"tempo": round(self.rng.uniform(0.2, 0.8), 2)},
        }

    def stadium(self, index: int, team_key: str, team_name: str) -> dict:
        line = self.rng.uniform(9500, 10000)
        gap = self.rng.uniform(11000, 11600)
        center = self.rng.uniform(11800, 12500)
        asym = self.rng.uniform(-200, 200)
        h = self.rng.uniform(250, 450)
        fence = []
        for angle, dist in ((-45, line + asym), (-22.5, gap + asym), (0, center), (22.5, gap - asym), (45, line - asym)):
            fence.append({"angleDeg": angle, "distanceCm": round(dist), "heightCm": round(h + self.rng.uniform(-30, 150))})
        dome = index == 7
        temps = [t + self.rng.uniform(-1.5, 1.5) for t in BASE_TEMP]
        rains = [r * self.rng.uniform(0.85, 1.15) for r in BASE_RAIN]
        return {
            "id": f"test:stadium_{team_key}", "nameKo": team_name.split()[0] + " 베이스볼파크",
            "foulTerritory": round(self.rng.uniform(0.85, 1.15), 2),
            "surface": "turf" if index in (3, 7) else "grass", "roof": "dome" if dome else "open",
            "capacity": self.rng.randrange(17000, 25001, 500), "fence": fence,
            "monthlyTempC": [round(22.0 if dome else t, 1) for t in temps],
            "monthlyRainProb": [0.0 if dome else round(r, 3) for r in rains],
        }

    def build(self) -> tuple[list, list, list]:
        players, teams, stadiums = [], [], []
        # 구단 전력 편차 (12 §6.1). 리그 평균이 50 이 되도록 평균을 0 으로 맞춘다.
        qualities = [self.rng.uniform(-3.0, 3.0) for _ in TEAMS]
        mean_q = sum(qualities) / len(qualities)
        qualities = [q - mean_q for q in qualities]
        for i, (key, name, short) in enumerate(TEAMS):
            quality = qualities[i]
            stadium = self.stadium(i, key, name)
            stadiums.append(stadium)
            roster = []
            for starter in [True] * 5 + [False] * 8:
                pl = self.pitcher(starter, quality)
                players.append(pl)
                roster.append(pl["id"])
            for pos in ["C", "C", "1B", "2B", "3B", "SS", "2B", "SS", "3B", "LF", "CF", "RF", "CF", "LF", "RF"]:
                pl = self.fielder(pos, quality)
                players.append(pl)
                roster.append(pl["id"])
            teams.append({
                "id": f"test:team_{key}", "nameKo": name, "shortName": short, "homeStadium": stadium["id"],
                "manager": {
                    "aggression": round(self.rng.uniform(0.3, 0.7), 2),
                    "buntTendency": round(self.rng.uniform(0.3, 0.7), 2),
                    "quickHook": round(self.rng.uniform(0.3, 0.7), 2),
                    "starterPitchLimit": self.rng.randint(95, 110),
                },
                "roster": roster,
            })
        return players, teams, stadiums


def write_json(path: Path, key: str, items: list) -> None:
    with path.open("w", encoding="utf-8", newline="\n") as f:
        json.dump({key: items}, f, ensure_ascii=False, indent=1)
        f.write("\n")


def main() -> None:
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--seed", type=int, default=20261214)
    parser.add_argument("--out", type=Path, default=Path("data/packs/test_league"))
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    players, teams, stadiums = Generator(args.seed).build()
    write_json(args.out / "players.json", "players", players)
    write_json(args.out / "teams.json", "teams", teams)
    write_json(args.out / "stadiums.json", "stadiums", stadiums)
    print(f"생성 완료: 선수 {len(players)}명, 구단 {len(teams)}개, 구장 {len(stadiums)}개 -> {args.out}")


if __name__ == "__main__":
    main()

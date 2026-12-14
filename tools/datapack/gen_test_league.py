"""가상 10구단 테스트 데이터 팩 생성기 (12 문서 §6.1).

실존 구단·선수와 무관한 가상 데이터를 만든다. 같은 시드 = 같은 결과.
생성 대상: players.json, teams.json, stadiums.json, generators.json
직접 관리 대상(생성하지 않음): manifest.json, definitions.json, rulesets.json, calibration.json, leagues.json,
stats_params.json, career_params.json, injuries.json

v2 (5단계 M2): 1군 선수 280명은 v1 과 같은 난수 순서로 먼저 만들고(4단계 보정 유지), 이후 별도 난수로
숨김 능력치·경력·외국인 지정, 퓨처스 선수·육성선수·군 복무 선수, 퓨처스 팀 10 + 군 팀 + 독립 구단을 더한다.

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


FOREIGN_GIVEN = ["제이크", "마이클", "라이언", "케빈", "타일러", "브랜든", "저스틴", "에릭", "카일", "닉",
                 "루이스", "카를로스", "호세", "미겔", "다니엘", "앤서니", "조던", "트래비스", "코디", "체이스"]
FOREIGN_FAMILY = ["하퍼", "월턴", "브룩스", "페어필드", "로웰", "그랜트", "케슬러", "마르티네스", "로드리게스",
                  "윈슬로", "카버", "던컨", "헤일", "모어랜드", "스펜서", "레이놀즈", "가르시아", "벨", "포드", "킨케이드"]
ASIA_GIVEN = ["다이키", "쇼타", "유토", "렌", "하야토", "웨이", "천위", "잭", "리암", "카이"]
ASIA_FAMILY = ["사토", "다카하시", "와타나베", "나카무라", "린", "천", "왕", "톰슨", "맥도널드", "하라다"]

# 5단계 v2: 퓨처스 팀 (모구단 키), 군 팀, 독립 구단, 퓨처스 지구 (05 §7)
FUTURES_NORTH = ["blue_hawks", "seagulls", "thunders", "stars", "falcons"]
FUTURES_SOUTH = ["phoenix", "blazes", "mariners", "mountaineers", "orcas"]
MILITARY_TEAM = ("military", "충무 레인저스", "레인저스")
INDEPENDENT_TEAM = ("independent", "포항 돌핀스", "돌핀스")


class DepthGenerator:
    """v2 확장: 기존 1군 선수·구단은 그대로 두고 별도 난수로 추가한다 (4단계 보정 유지)."""

    def __init__(self, base: Generator, seed: int):
        self.base = base
        self.rng = random.Random(seed * 31 + 7)
        base.rng = self.rng  # 이후 생성은 새 난수 스트림

    def age_birth(self, lo: int, hi: int) -> str:
        age = self.rng.randint(lo, hi)
        return f"{2026 - age:04d}-{self.rng.randint(1, 12):02d}-{self.rng.randint(1, 28):02d}"

    @staticmethod
    def age_of(p: dict) -> int:
        return 2026 - int(p["birthDate"][:4])

    def hidden(self, age: int, quality: float) -> dict:
        # POT: 전성기 예상 종합 수준 (50 = 1군 평균). 어릴수록 현재보다 높게.
        upside = max(0.0, (27 - age) * 2.2)
        pot = clamp(50 + quality + upside + self.rng.gauss(0, 7), 20, 95)
        return {"POT": pot, "DUR": clamp(self.rng.gauss(55, 12), 15, 95),
                "WRK": clamp(self.rng.gauss(55, 13), 15, 95), "MEN": clamp(self.rng.gauss(52, 12), 15, 95)}

    def entry(self, p: dict, age: int) -> None:
        college = self.rng.random() < 0.3
        p["entryPath"] = "college" if college else "highschool"
        p["entryYear"] = max(1990, 2026 - max(0, age - (23 if college else 19)))

    def military(self, age: int) -> str:
        r = self.rng.random()
        if age >= 28:
            return "completed" if r < 0.85 else "exempt"
        if age >= 24:
            return "pending" if r < 0.55 else ("completed" if r < 0.92 else "exempt")
        return "pending" if r < 0.93 else "exempt"

    def decorate_existing(self, players: list, teams: list) -> None:
        by_id = {p["id"]: p for p in players}
        for team in teams:
            numbers = list(range(1, 100))
            self.rng.shuffle(numbers)
            roster = [by_id[i] for i in team["roster"]]
            # 외국인: 선발 투수 2명 + 야수 1명(일반), 구원 투수 1명(아시아쿼터) — 3명 같은 포지션 금지 (05 §2.5)
            starters = [p for p in roster[:5]]
            relievers = [p for p in roster[5:13]]
            hitters = [p for p in roster[13:] if p["primaryPosition"] in ("1B", "LF", "RF", "3B")]
            foreign = starters[:2] + hitters[:1]
            asia = relievers[-1:]
            for p in roster:
                age = self.age_of(p)
                quality = 0.0
                p["hidden"] = self.hidden(age, quality)
                career = {"serviceDays": max(0, (age - 21) * 110 + self.rng.randint(-60, 60)),
                          "uniformNumber": numbers.pop(), "military": self.military(age)}
                if p in foreign or p in asia:
                    p["origin"] = "asia" if p in asia else "foreign"
                    p["entryPath"] = "foreign"
                    p["entryYear"] = 2026 - self.rng.randint(0, 2)
                    given, family = (ASIA_GIVEN, ASIA_FAMILY) if p in asia else (FOREIGN_GIVEN, FOREIGN_FAMILY)
                    while True:
                        n = self.rng.choice(given) + " " + self.rng.choice(family)
                        if n not in self.base.used_names:
                            self.base.used_names.add(n)
                            p["nameKo"] = n
                            break
                    career["military"] = "exempt"
                    career["serviceDays"] = self.rng.randint(0, 300)
                else:
                    p["origin"] = "domestic"
                    self.entry(p, age)
                p["career"] = career

    def depth_player(self, kind: str, pos: str | None, quality: float, lo: int, hi: int, starter: bool = False) -> dict:
        p = self.base.pitcher(starter, quality) if kind == "P" else self.base.fielder(pos, quality)
        p["birthDate"] = self.age_birth(lo, hi)
        age = self.age_of(p)
        p["hidden"] = self.hidden(age, quality + 4)
        p["origin"] = "domestic"
        self.entry(p, age)
        return p

    def futures_stadium(self, key: str, name: str) -> dict:
        s = self.base.stadium(0, key, name)
        s["id"] = f"test:stadium_{key}_futures"
        s["nameKo"] = name.split()[0] + " 퓨처스파크"
        s["capacity"] = self.rng.randrange(1000, 5001, 500)
        return s

    def build(self, players: list, teams: list, stadiums: list) -> None:
        self.decorate_existing(players, teams)
        firsts = list(teams)
        military_roster: list[str] = []
        for i, (key, name, short) in enumerate(TEAMS):
            team = firsts[i]
            team["level"] = "first"
            numbers = set(range(1, 100)) - {by["career"]["uniformNumber"] for by in players if by["id"] in team["roster"]}
            numbers = sorted(numbers)
            self.rng.shuffle(numbers)
            roster = []
            futures_quality = -12.0
            # 퓨처스 계약 선수: 투수 17, 야수 17
            for starter in [True] * 6 + [False] * 11:
                roster.append(self.depth_player("P", None, futures_quality + self.rng.gauss(0, 3), 19, 31, starter))
            for pos in ["C", "C", "C", "1B", "2B", "3B", "SS", "2B", "SS", "3B", "LF", "CF", "RF", "CF", "LF", "RF", "1B"]:
                roster.append(self.depth_player("F", pos, futures_quality + self.rng.gauss(0, 3), 19, 31))
            # 육성선수 6
            dev = []
            for k in range(6):
                kind = "P" if k < 3 else "F"
                pos = None if kind == "P" else self.rng.choice(["C", "2B", "SS", "CF", "RF", "3B"])
                pl = self.depth_player(kind, pos, -18.0 + self.rng.gauss(0, 3), 19, 24)
                dev.append(pl)
            for pl in roster + dev:
                age = self.age_of(pl)
                pl["career"] = {"serviceDays": max(0, self.rng.randint(0, 150) * (1 if age > 23 else 0)),
                                "uniformNumber": numbers.pop(), "military": self.military(age),
                                "developmental": pl in dev}
                players.append(pl)
            # 군 복무 중: 상무 4명 (2명은 2026년 6월 전역), 일반 복무 1명
            for k in range(5):
                kind = "P" if k % 2 == 0 else "F"
                pos = None if kind == "P" else self.rng.choice(["2B", "SS", "CF", "LF", "1B", "C"])
                pl = self.depth_player(kind, pos, -6.0 + self.rng.gauss(0, 4), 21, 26)
                if k < 4:
                    enlist, discharge = ("2024-12-01", "2026-06-15") if k < 2 else ("2025-12-01", "2027-06-15")
                    pl["career"] = {"military": "sangmu", "enlistDate": enlist, "dischargeDate": discharge,
                                    "org": team["id"], "serviceDays": self.rng.randint(0, 200)}
                    military_roster.append(pl["id"])
                else:
                    pl["career"] = {"military": "active", "enlistDate": "2025-07-14", "dischargeDate": "2027-01-13",
                                    "org": team["id"], "serviceDays": self.rng.randint(0, 200)}
                players.append(pl)
            fst = self.futures_stadium(key, name)
            stadiums.append(fst)
            teams.append({
                "id": f"test:team_{key}_futures", "nameKo": name + " 퓨처스", "shortName": short + "F",
                "homeStadium": fst["id"], "level": "futures", "parent": team["id"],
                "manager": {"aggression": round(self.rng.uniform(0.3, 0.7), 2),
                            "buntTendency": round(self.rng.uniform(0.3, 0.7), 2),
                            "quickHook": round(self.rng.uniform(0.3, 0.7), 2),
                            "starterPitchLimit": self.rng.randint(85, 100)},
                "roster": [p["id"] for p in roster + dev],
            })
        # 군 팀
        key, name, short = MILITARY_TEAM
        mst = self.futures_stadium(key, name)
        stadiums.append(mst)
        teams.append({"id": f"test:team_{key}", "nameKo": name, "shortName": short, "homeStadium": mst["id"],
                      "level": "military",
                      "manager": {"aggression": 0.5, "buntTendency": 0.5, "quickHook": 0.5, "starterPitchLimit": 95},
                      "roster": military_roster})
        # 독립 구단: 자체 선수 34명 (외국인 3명 허용)
        key, name, short = INDEPENDENT_TEAM
        ist = self.futures_stadium(key, name)
        stadiums.append(ist)
        roster = []
        for starter in [True] * 6 + [False] * 10:
            roster.append(self.depth_player("P", None, -16.0 + self.rng.gauss(0, 3), 20, 33, starter))
        for pos in ["C", "C", "1B", "2B", "3B", "SS", "2B", "SS", "3B", "LF", "CF", "RF", "CF", "LF", "RF", "1B", "C", "SS"]:
            roster.append(self.depth_player("F", pos, -16.0 + self.rng.gauss(0, 3), 20, 33))
        for k, pl in enumerate(roster):
            age = self.age_of(pl)
            pl["career"] = {"military": self.military(age), "uniformNumber": k + 1}
            if k in (0, 1, 20):
                pl["origin"] = "foreign"
                pl["entryPath"] = "foreign"
                pl["career"]["military"] = "exempt"
                while True:
                    n = self.rng.choice(FOREIGN_GIVEN) + " " + self.rng.choice(FOREIGN_FAMILY)
                    if n not in self.base.used_names:
                        self.base.used_names.add(n)
                        pl["nameKo"] = n
                        break
            else:
                pl["entryPath"] = "independent"
            players.append(pl)
        teams.append({"id": f"test:team_{key}", "nameKo": name, "shortName": short, "homeStadium": ist["id"],
                      "level": "independent",
                      "manager": {"aggression": 0.55, "buntTendency": 0.5, "quickHook": 0.5, "starterPitchLimit": 95},
                      "roster": [p["id"] for p in roster]})
        # 상무 2025년 입대 기수를 모집 인원(25명)까지: 야수 5명 추가 (앞 선수들의 난수열은 그대로 두려고 마지막에 생성)
        for k in range(5):
            pos = ["C", "SS", "CF", "3B", "RF"][k]
            pl = self.depth_player("F", pos, -6.0 + self.rng.gauss(0, 4), 21, 26)
            pl["career"] = {"military": "sangmu", "enlistDate": "2025-12-01", "dischargeDate": "2027-06-15",
                            "org": firsts[k]["id"], "serviceDays": self.rng.randint(0, 200)}
            military_roster.append(pl["id"])
            players.append(pl)


def write_generators(path: Path) -> None:
    data = {"surnames": SURNAMES, "givenSyllables": GIVEN_SYLLABLES, "foreignGiven": FOREIGN_GIVEN,
            "foreignFamily": FOREIGN_FAMILY, "asiaGiven": ASIA_GIVEN, "asiaFamily": ASIA_FAMILY}
    with path.open("w", encoding="utf-8", newline="\n") as f:
        json.dump(data, f, ensure_ascii=False, indent=1)
        f.write("\n")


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
    base = Generator(args.seed)
    players, teams, stadiums = base.build()
    DepthGenerator(base, args.seed).build(players, teams, stadiums)
    write_json(args.out / "players.json", "players", players)
    write_json(args.out / "teams.json", "teams", teams)
    write_json(args.out / "stadiums.json", "stadiums", stadiums)
    write_generators(args.out / "generators.json")
    print(f"생성 완료: 선수 {len(players)}명, 구단 {len(teams)}개, 구장 {len(stadiums)}개 -> {args.out}")


if __name__ == "__main__":
    main()

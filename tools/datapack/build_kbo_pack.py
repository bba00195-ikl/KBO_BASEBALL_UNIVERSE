"""실제 KBO 데이터 팩(kbo_2026) 생성기 — 개인 용도 (00 결정 기록 Q06 보완).

입력 (tools/datapack/kbo_fetch.py, kbo_defense.py 결과):
    data/raw/kbo_2026/players.json   선수 프로필 + 연도별 1군·퓨처스 기록
    data/raw/kbo_2026/defense.json   2025·2026 포지션별 수비 기록
출력: data/packs/kbo_2026/ (players, teams, stadiums, leagues, manifest + 규정·보정 파일은 test_league 에서 복사)

능력치 변환 원칙 (03 문서 스케일: 1~100, 50 = 1군 평균, 표준편차 ≈ 10~12):
  - 2024~2026 1군 기록을 최근 연도 가중(3:4:5)으로 합하고, 퓨처스 기록은 1군 수준으로 환산(가정 계수)해 절반 가중.
  - 비율 지표는 표본(타석·상대 타자)에 따라 리그 평균으로 회귀시킨 뒤, 1군 주전급 분포 기준 z 점수로 능력치를 만든다.
  - 기록이 없는 선수(신인·새 외국인)는 계약금·연봉·나이로 추정한다 (가정).
  - 구속·구종·좌우 상대 능력은 공식 기록이 없어 다른 지표로 추정한다 (가정, 에디터로 수정 가능).
결정론: 같은 입력이면 같은 출력 (난수 대신 선수 ID 기반 해시).

사용: python -I tools/datapack/build_kbo_pack.py
"""

from __future__ import annotations

import collections
import hashlib
import json
import math
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "data" / "raw" / "kbo_2026"
OUT = ROOT / "data" / "packs" / "kbo_2026"
SRC = ROOT / "data" / "packs" / "test_league"
START_YEAR = 2027  # 2026 시즌 종료 뒤 오프시즌 명단으로 2027 시즌을 시작한다

# 2026 시즌 성적 중심 (사용자 지시 2026-12-15). 이전 시즌은 표본 보충용으로만 약하게.
YEAR_W = {2026: 1.0, 2025: 0.25, 2024: 0.08}
# 평균자책·FIP·인플레이 피안타율을 같은 비중으로 보는 투수 (사용자 지시 2026-12-18: 비슬리는 불운 보정, WAR 비교 후 결정)
BALANCED_PIT = {"비슬리"}
FUT_W = 0.3  # 퓨처스 성적 (1군 환산 후) 비중
# 홈 구장 홈런 파크팩터 (가정: 공개 경향 근사). 기록을 구장 영향 없는 값으로 되돌릴 때 홈 경기 절반만 반영
PARK_HR = {"jamsil": 0.80, "gocheok": 0.90, "sajik": 0.85, "changwon": 1.00, "daegu": 1.25, "incheon": 1.20,
           "suwon": 1.05, "gwangju": 1.00, "daejeon": 0.95}

# 2026 시즌 수상 (KBO 시상식 2026-11-26, 골든글러브 2026-12-08, 수비상 2026-11-18). 오버롤 반영용 가산점.
# (구단 코드, 이름) → [(능력치 묶음, 가산)]
OFF = ["CON_L", "CON_R", "POW_L", "POW_R", "EYE"]
CONTACT = ["CON_L", "CON_R"]
POWER = ["POW_L", "POW_R"]
FLD = ["FLD_RANGE", "FLD_HANDS", "FLD_REACT"]
PITCH = ["STF", "CTL", "CMD", "BRK"]
# 2027 시즌 구단별 외국인 3명 + 아시아쿼터 1명 (2026-12-15까지 발표된 계약 기준)
# 아직 계약이 발표되지 않은 자리는 2026 시즌 종료 시점 선수를 그대로 둔다 (사용자 지시 2026-12-15)
FOREIGN_FINAL = {
    "LG": (["오스틴", "톨허스트", "벡"], "케네디"),            # 벡 신규, 오스틴·톨허스트·케네디 재계약
    "OB": (["수아레즈", "비벤스", "로클리어"], "타카다"),      # 수아레즈 신규, 타카다 재계약 / 비벤스·로클리어 계약 예상 반영 (사용자 지시 2026-12-15)
    "SK": (["아빌라", "리처드슨", "하인즈"], "이와시타"),      # 아빌라 재계약, 리처드슨·하인즈·이와시타 신규
    "WO": (["알칸타라", "히우라", "데이비슨"], "후쿠타니"),    # 3명 재계약, 후쿠타니 신규
    "HH": (["왓슨", "숄턴스", "페어차일드"], "왕옌청"),        # 왓슨·숄턴스 신규, 왕옌청 재계약 / 페라자 대신 스튜어트 페어차일드 (사용자 지시 2026-12-18)
    "SS": (["후라도", "디아즈", "마타"], "오러클린"),          # 오러클린 계약 / 후라도·디아즈 협상 중 → 유지 / 페덱 대신 브라이언 마타 (사용자 지시 2026-12-15)
    "HT": (["올러", "네일", "카스트로"], "시라카와"),          # 전원 재계약
    "LT": (["레이예스", "로드리게스", "비슬리"], "이이무라"),  # 전원 재계약
    "NC": (["알렉산더", "우드포드", "줄리엔"], "토다"),        # 토다 재계약 / 테일러 대신 제이크 우드포드 (2026-12-28 사용자 지시) / 라일리 대신 제이슨 알렉산더 / 블레인 대신 줄리엔 (사용자 지시 2026-12-18)
    "KT": (["힐리어드", "대니엘", "로렌젠"], "소프"),          # 힐리어드·대니엘 재계약, 소프 신규 / 로건 대신 마이클 로렌젠 (KT 발표 2026-12-22, 사용자 지시)
}

TRANSLATE_EXCLUDE = {"하인즈"}
# 구단 명단에서 빠졌지만 게임에 무소속(자유계약) 선수로 남기는 외국인 (사용자 지시 2026-12-18)
FREE_AGENT_FOREIGN = {("NC", "블레인")}
# 멀티 포지션: (구단, 이름) → {추가 포지션: 주 포지션 수비 대비 차이} (사용자 지시 2026-12-18: 줄리엔 1루·2루)
# 2026-12-23: 고승민 SS→LF, 노진혁 LF→SS, 조세진 CF 추가, KT 이정훈 C 추가, 포수 중 박세혁·김재성만 1B 유지
MULTI_POS = {("NC", "줄리엔"): {"1B": 0}, ("LT", "고승민"): {"LF": 6}, ("LT", "노진혁"): {"SS": 8},
             ("LT", "조세진"): {"CF": 7}, ("KT", "이정훈"): {"C": 10}, ("SS", "박세혁"): {"1B": 14},
             ("SS", "김재성"): {"1B": 14}, ("HH", "강백호"): {"C": 10}, ("SS", "김지찬"): {"2B": 5}, ("HT", "김도영"): {"SS": 8}}
# 멀티 포지션 빼기 (사용자 지시 2026-12-23)
DROP_POS = {("LT", "고승민"): ["SS"], ("LT", "노진혁"): ["LF"], ("LT", "전준우"): ["RF"],
            ("LG", "오스틴"): ["LF"], ("LG", "오지환"): ["2B", "3B"], ("LG", "신민재"): ["1B"],
            ("LG", "천성호"): ["LF", "RF"], ("HT", "박민"): ["2B"], ("LG", "손용준"): ["1B"],
            ("OB", "박찬호"): ["3B"], ("OB", "박준순"): ["SS"], ("OB", "김민석"): ["1B"], ("OB", "오명진"): ["SS"],
            ("OB", "강승호"): ["3B", "LF"], ("OB", "양석환"): ["LF"], ("OB", "박성재"): ["LF"],
            ("SK", "최정"): ["1B"], ("SK", "정준재"): ["1B"], ("SK", "고명준"): ["LF"], ("SK", "안상현"): ["1B"],
            ("WO", "서건창"): ["SS"], ("WO", "데이비슨"): ["LF"], ("WO", "안치홍"): ["SS"], ("WO", "최주환"): ["LF"],
            ("HH", "강백호"): ["LF"], ("HH", "심우준"): ["3B"], ("HH", "황영묵"): ["1B"],
            ("SS", "김지찬"): ["LF", "RF"], ("SS", "류지혁"): ["SS", "3B"],
            ("HT", "김도영"): ["1B"], ("HT", "김선빈"): ["SS", "1B"], ("HT", "김규성"): ["1B", "3B"], ("HT", "이호연"): ["LF"],
            ("NC", "박민우"): ["SS", "1B"], ("NC", "김주원"): ["3B"], ("NC", "줄리엔"): ["2B", "SS"],
            ("KT", "김상수"): ["1B"],
            ("KT", "최지만"): ["LF"]}  # 박민은 옛 소속(KIA) 키
# 주 포지션 수비 값 맞바꾸기: 김세민은 3루가 주 포지션 (사용자 지시 2026-12-23)
SWAP_POS = {("LT", "김세민"): ("SS", "3B"), ("LG", "천성호"): ("3B", "2B"), ("HT", "이호민"): ("SS", "3B")}
# 주 포지션 지정 (사용자 지시 2026-12-18: 줄리엔은 1루수 기준, 2루는 보조)
PRIMARY_POS = {("NC", "줄리엔"): "1B", ("LT", "전준우"): "DH", ("LT", "김세민"): "3B", ("LG", "천성호"): "2B", ("HT", "이호민"): "3B"}
# 기록 없는 신인 개별 보정 (사용자 지시 2026-12-18: 이호민 낮추고 박근서 올림)
ROOKIE_ADJ = {("HT", "이호민"): -5.0, ("LT", "박근서"): 5.0}
# 타격 능력치 개별 보정 (사용자 지시 2026-12-18: 데이비슨 삼진 많아 컨택 과소 → +7)
BAT_ADJ = {("WO", "데이비슨"): {"CON_L": 7, "CON_R": 7}}
# 투수 능력치 개별 보정 (사용자 지시 2026-12-20: 롯데 OVR 지정 — 이이무라·박세웅 65, 김진욱 68, 박정민 67)
# 구위·제구·변화구·커맨드를 같은 폭으로 올려 지정 OVR 에 맞춘다
PIT_ADJ = {("LT", "이이무라"): {"STF": 3, "CTL": 2, "BRK": 2, "CMD": 1}, ("LT", "박세웅"): {"STF": 1, "CTL": 1, "BRK": 2, "CMD": 1}, ("LT", "김진욱"): 2,
           ("LT", "박정민"): 2,
           # 로렌젠: 환산 OVR 72 → 로건 OVR 66 그대로 (사용자 지시 2026-12-22)
           ("KT", "로렌젠"): {"STF": -2, "CTL": -2, "CMD": -2, "BRK": -2}}

# KBO 기록이 없는 2027 신규 외국인 (가정: 생년·신장은 보도 기준 또는 추정, 능력치는 계약 총액으로 추정)
NEW_SIGNINGS = [
    # (구단, 이름, 투수/타자, 생년월일, 투타, 포지션, 신장, 체중, 총액 달러)
    ("LG", "벡", "P", "1996-06-24", "우투우타", "투수", 193, 91, 878000),
    ("OB", "수아레즈", "P", "1998-01-03", "좌투좌타", "투수", 178, 102, 1000000),
    ("SK", "리처드슨", "P", "1998-06-01", "우투우타", "투수", 190, 95, 1000000),
    ("SK", "하인즈", "H", "2000-06-01", "우투좌타", "외야수", 188, 95, 878000),
    ("SK", "이와시타", "P", "1997-06-01", "우투우타", "투수", 180, 80, 150000),
    ("WO", "후쿠타니", "P", "1991-01-09", "우투우타", "투수", 183, 88, 200000),
    ("HH", "왓슨", "P", "1997-06-01", "우투우타", "투수", 193, 100, 1000000),
    ("HH", "숄턴스", "P", "1994-04-21", "우투우타", "투수", 193, 101, 875000),
    ("KT", "소프", "P", "1995-11-23", "좌투좌타", "투수", 185, 99, 200000),
    ("SS", "마타", "P", "1999-05-03", "우투우타", "투수", 190, 108, 1000000),
    ("OB", "비벤스", "P", "1994-08-01", "우투우타", "투수", 196, 100, 1000000),
    ("OB", "로클리어", "H", "2000-11-24", "우투우타", "1루수", 185, 95, 1000000),
    # 계약 미발표 (사용자 지시 2026-12-18): 신장·체중은 MLB 프로필, 총액은 다른 예상 계약과 같은 100만 달러로 가정
    ("NC", "알렉산더", "P", "1993-03-01", "우투우타", "투수", 188, 103, 1000000),
    ("HH", "페어차일드", "H", "1996-03-17", "우투우타", "외야수", 180, 93, 1000000),
    # 에드워드 줄리엔: NC 총액 100만 달러 (계약금 20만·연봉 80만, SPOTV 김태우 기자 2026-12-18). 캐나다, 1999년생 내야수
    # 생년월일·투타·신장·체중은 MLB 프로필 기준 (가정: 1999-04-30, 우투좌타, 183cm 88kg, 주 포지션 2루)
    ("NC", "줄리엔", "H", "1999-04-30", "우투좌타", "2루수", 183, 88, 1000000),
    # 마이클 로렌젠: KT 총액 100만 달러 (계약금 20만·연봉 80만, 2026-12-22 발표, 사용자 지시). 34세 우완, 2026 콜로라도·토론토
    # 생년월일·투타·신장·체중은 MLB Stats API 프로필 (6피트 1인치, 210파운드)
    ("KT", "로렌젠", "P", "1992-01-04", "우투우타", "투수", 185, 95, 1000000),
    # 제이크 우드포드: NC 총액 90만 달러 (계약금 14만·연봉 56만·옵션 20만, SPOTV 김태우 기자 2026-12-28, 사용자 지시). 테일러 자리
    # 생년월일·투타·신장·체중은 MLB Stats API 프로필 (6피트 4인치, 215파운드)
    ("NC", "우드포드", "P", "1996-10-28", "우투우타", "투수", 193, 98, 900000),
]
# KBO 사이트에 아직 없는 국내 선수 (사용자 지시 2026-12-18, 프로필은 나무위키 기준)
# (번호, 구단, 이름, 투수/타자, 생년월일, 투타, 포지션, 신장, 체중, 계약금 만원, 입단 문구, 경력 문구, 군 복무)
NEW_DOMESTIC = [
    # 박영완: 롯데 2019 2차 5라운드, 2025-09 방출, 육군 만기전역(2023-01), 2027 NC 계약. 1군 1이닝뿐이라 계약금·나이로 추정
    (990101, "NC", "박영완", "P", "2000-07-22", "우투좌타", "투수", 183, 100, 6000,
     "19 롯데 2차 5라운드 48순위", "양덕초-마산동중-대구고-롯데-NC", "completed"),
]
NEW_DOMESTIC_MIL = {f"kbo:p{e[0]}": e[12] for e in NEW_DOMESTIC}

# 2027 신인 드래프트 (2026-09 지명, data/raw/kbo_2026/draft_2027.txt, 사용자 지시 2026-12-18)
# KBO 사이트에는 1월에 등록되므로 지명 결과로 직접 만든다. 기록이 없어 계약금·나이로 능력치를 추정 (가정)
DRAFT_ORDER = ["WO", "OB", "HT", "LT", "KT", "NC", "SS", "SK", "HH", "LG"]   # 2026 순위 역순
DRAFT_TEAM_KO = {"WO": "키움", "OB": "두산", "HT": "KIA", "LT": "롯데", "KT": "KT", "NC": "NC", "SS": "삼성",
                 "SK": "SSG", "HH": "한화", "LG": "LG"}
# 계약금(만원): 1라운드는 보도 금액 (LG 윤예성은 미공개라 2.5억 가정), 2라운드 이후는 라운드별 통상 수준 (가정)
DRAFT_BONUS_R1 = {"WO": 160000, "OB": 50000, "HT": 35000, "LT": 30000}
DRAFT_BONUS = {1: 25000, 2: 13000, 3: 10000, 4: 8000, 5: 7000, 6: 6000, 7: 5000, 8: 4500, 9: 4000, 10: 3500, 11: 3000}
TWO_YEAR_COLLEGE = ("부산과학기술대", "동의과학대", "동원과학기술대", "강릉영동대", "김포대")
DRAFT_EXISTING = {"최지만": ("UL", "KT")}   # 이미 데이터에 있는 선수는 새로 만들지 않고 옮긴다
ROOKIE_IDS = set()
# 확인된 신인 투타·생년 (2026-12-20 고교 기록 조사: 용석민 좌완, 김민준 2007-12-13)
DRAFT_FACTS = {"이승원": {"hand": "좌투좌타"},  # KT 1라운드, 사진에서 왼손 투구 (사용자 확인 2026-12-21)
               "용석민": {"hand": "좌투좌타", "birth": "2008-04-15"}, "김민준": {"birth": "2007-12-13"}}


def draft_2027_records():
    """드래프트 명단을 원본 데이터 형식으로 바꾼다. 생년은 학력으로 추정 (고졸 2008, 2년제 2006, 얼리 2005, 4년제 2004)."""
    path = RAW / "draft_2027.txt"
    if not path.exists():
        return []
    recs, n = [], 0
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        cells = [c.strip() for c in line.split("|")]
        rd = cells[0]
        if rd.startswith("3+"):
            picks = [("NC", cells[1], 3, 67)]
        else:
            r = int(rd)
            picks = [(DRAFT_ORDER[i], c, r, (r - 1) * 10 + i + 1) for i, c in enumerate(cells[1:]) if c != "-"]
        for org, cell, r, overall in picks:
            m = re.match(r"(\S+) \((.+) (\S+)\)$", cell)
            name, school, pos = m.group(1), m.group(2), m.group(3)
            if name in DRAFT_EXISTING:
                continue
            last = school.split("-")[-1]
            if "얼리" in last:
                birth = "2005-06-01"
            elif last in TWO_YEAR_COLLEGE:
                birth = "2006-06-01"
            elif last.endswith("대"):
                birth = "2004-06-01"
            else:
                birth = "2008-06-01"
            pos = "투수" if pos == "투타겸업" else pos   # 투타겸업 2명(하현승·김지우)은 투수로 (가정)
            bonus = DRAFT_BONUS_R1.get(org, DRAFT_BONUS[r]) if r == 1 else DRAFT_BONUS[r]
            n += 1
            nid = 990200 + n
            ROOKIE_IDS.add(f"kbo:p{nid}")
            draft = f"27 {DRAFT_TEAM_KO[org]} {r}라운드 {overall}순위"
            recs.append({"id": nid, "org": org, "kind": "P" if pos == "투수" else "H", "top": [], "futures": [],
                         "profile": {"name": name, "birth": DRAFT_FACTS.get(name, {}).get("birth", birth),
                                     "position": pos, "handed": DRAFT_FACTS.get(name, {}).get("hand", "우투우타"),
                                     "height": 182, "weight": 85, "bonus": bonus, "salary": 3000,
                                     "salaryUnit": "만원", "entry": draft, "draft": draft,
                                     "career": school.replace("얼리", "") + "-" + DRAFT_TEAM_KO[org]}})
    return recs


KO_TEAM_ORG = {v: k for k, v in DRAFT_TEAM_KO.items()}
DEV_MIL = set()


def dev_2027_records():
    """2027 육성선수 영입 명단 (data/raw/kbo_2026/dev_2027.txt). 등번호가 없어 육성선수로 들어간다 (가정: 생년은 6월 1일)."""
    path = RAW / "dev_2027.txt"
    if not path.exists():
        return []
    recs = []
    for i, line in enumerate(l for l in path.read_text(encoding="utf-8").splitlines() if l.strip() and not l.startswith("#")):
        team, name, pos, hand, school, year, mil = [c.strip() for c in line.split("|")]
        nid = 990401 + i
        if mil == "군필":
            DEV_MIL.add(f"kbo:p{nid}")
        org = KO_TEAM_ORG[team]
        recs.append({"id": nid, "org": org, "kind": "P" if pos == "투수" else "H", "top": [], "futures": [],
                     "profile": {"name": name, "birth": f"{year}-06-01", "position": pos, "handed": hand,
                                 "height": 182, "weight": 85, "bonus": 0, "salary": 3000, "salaryUnit": "만원",
                                 "entry": f"27 {team} 육성선수", "draft": f"27 {team} 육성선수",
                                 "career": f"{school}-{team}"}})
    return recs
AWARDS = {
    ("HT", "김도영"): [(OFF, 5), (POWER, 4), (FLD, 5)],            # MVP, 홈런·장타율, 3루 GG·수비상
    ("OB", "곽빈"): [(PITCH, 6), (["STF"], 3), (["STA"], 4)],         # 평균자책·탈삼진, 투수 GG·수비상
    ("HH", "허인서"): [(OFF, 3), (["POP", "BLK", "LED"], 6), (FLD, 3)],  # 신인상, 포수 GG·수비상
    ("LG", "오스틴"): [(OFF, 4), (FLD, 4)],                          # 1루 GG·수비상
    ("NC", "박민우"): [(OFF, 4)],                                    # 2루 GG
    ("SK", "박성한"): [(OFF, 3), (FLD, 5)],                          # 유격수 GG·수비상
    ("SS", "구자욱"): [(OFF, 4), (CONTACT, 4), (["EYE"], 3)],        # 외야 GG, 타율·출루율
    ("LT", "레이예스"): [(OFF, 4), (CONTACT, 5)],                    # 외야 GG, 최다 안타
    ("KT", "힐리어드"): [(OFF, 4), (POWER, 3)],                      # 외야 GG, 타점
    ("HH", "강백호"): [(OFF, 4)],                                    # 지명타자 GG
    ("LG", "임찬규"): [(PITCH, 3)], ("KT", "고영표"): [(PITCH, 3)],    # 다승
    ("SS", "김재윤"): [(PITCH, 3)],                                  # 세이브
    ("KT", "스기모토"): [(PITCH, 3)],                                # 홀드
    ("KT", "소형준"): [(PITCH, 3)],                                  # 승률
    ("KT", "최원준"): [(["EYE", "SPD"], 3)],                          # 득점
    ("LT", "황성빈"): [(["SPD", "STL"], 6)],                          # 도루
    ("SK", "정준재"): [(FLD, 5)], ("SK", "에레디아"): [(FLD, 5), (OFF, 2)],
    ("LG", "박해민"): [(FLD, 5)], ("SS", "김성윤"): [(FLD, 5)], ("LG", "구본혁"): [(FLD, 4)],  # 수비상
}
# 사용자 지정 구단 보정 (2026-12-15 "롯데 전반적으로 낮은데 다시 조정"): 해당 구단 선수 핵심 능력치 가산
TEAM_ADJ = {"LT": 1}

# 2026-27 스토브리그 타 구단 FA 이적 (KBO 등록 명단 미반영분): 구자욱 삼성 → SSG (8년 308억, 노컷뉴스 2026-12-08)
# 트레이드 (일간스포츠 2026-11-20): 정철원 롯데 → 키움, 임지열 키움 → 롯데 (1대1)
# 함덕주 LG 옵트아웃 → 키움 2년 12억 (뉴스엔·서울신문 2026-12-14)
# 홍창기 LG → KIA 4년 100억 FA (스포츠경향 2026-12-10 공식 발표, 사용자 지적 2026-12-18)
FA_MOVES = {("SS", "구자욱"): "SK", ("LT", "정철원"): "WO", ("WO", "임지열"): "LT", ("LG", "함덕주"): "WO",
            ("LG", "홍창기"): "HT",
            # 보류 제외 후 이적 (스포티비뉴스 2026-11-30, 사용자 지시 2026-12-18): 손아섭 두산 → NC, 김민식 SSG → LG
            ("OB", "손아섭"): "NC", ("SK", "김민식"): "LG",
            # 방출 후 새 구단 (2026-12-01 공식 발표): 김명신 두산 → SSG (머니투데이), 고종욱 KIA → 키움 (엑스포츠뉴스)
            ("OB", "김명신"): "SK", ("HT", "고종욱"): "WO",
            # 홍창기 FA 보상선수: 박민 KIA → LG (사용자 제공 2026-12-18. 정수빈은 두산 잔류 4년 44억이라 소속 그대로)
            ("HT", "박민"): "LG",
            # 김호령 KIA → 키움 FA 4년 최대 55억 (국민일보·스포티비뉴스 2026-12-20 공식 발표, 사용자 지시 2026-12-20)
            ("HT", "김호령"): "WO",
            # 구자욱 FA 보상선수: 박시후(좌완, 2001년생) SSG → 삼성 (스타뉴스·하이도민 2026-12-12, 사용자 지시 2026-12-20)
            ("SK", "박시후"): "SS",
            # 사인 앤드 트레이드 (두산 공식 발표 2026-12-21, 사용자 지시 2026-12-21): 배정대 KT → 두산 (KT 와 3년 최대 14억 FA 계약 승계),
            # 대가로 포수 김기연·외야수 천현재 두산 → KT (2대1)
            ("KT", "배정대"): "OB", ("OB", "김기연"): "KT", ("OB", "천현재"): "KT",
            # 박동원 LG → 두산 FA 4년 최대 50억 (스포츠경향·일간스포츠·스타뉴스 2026-12-21 공식 발표, 사용자 지시 2026-12-21)
            ("LG", "박동원"): "OB"}
# 정원 68 을 넘어 육성선수로 돌린 선수 (사용자 지시 2026-12-21: 배정대 트레이드로 KT 69명 → "OVR 제일 낮은 선수 육성선수로").
# KT 최저 OVR 41 셋 중 가치가 가장 낮은 김단(2027 신인, 라이브 카드 없음)
DEV_FORCE = {("KT", "김단")}
# 등록 명단에 남아 있지만 실제로는 떠난 선수 (2026-12-15 사용자 지적: 매닝은 스프링캠프 팔꿈치 수술로 방출)
# 2026 시즌 뒤 은퇴 (2027 보류선수 명단 제외, 스포티비뉴스 2026-11-30, 사용자 지시 2026-12-18):
# 백정현(삼성) 77446, 문상철(KT) 64007, 장시환(LG) 77318, 김민성(롯데) 77564, 김태혁(롯데) 76430, 이재원(한화) 76812
RELEASED = {56409, 77446, 64007, 77318, 77564, 76430, 76812,
            # 2026 시즌 뒤 은퇴 추가 (나무위키 2027 KBO 리그 은퇴 명단, 사용자 지시 2026-12-18)
            64768, 63894, 50622, 51665, 64793, 53105, 53298, 53202, 50811, 67900, 50868,
            69592, 62884, 50906, 69900, 50995, 52703, 50304, 78756, 74163}
# 같은 구단에 동명이인이 있어 KBO 번호로 옮기는 이적 (나무위키 2027 신규 영입, 사용자 지시 2026-12-18)
ID_MOVES = {"kbo:p51302": "SK",   # 이주형(2002, 내야수) 키움 → SSG 육성
            "kbo:p53702": "WO"}   # 김해찬 한화 → 키움
# 2026 아시안게임 금메달 병역 혜택 16명 (위키트리 2026-09-28): 예술체육요원 → 입대 대상 아님
AG_EXEMPT = {"배찬승", "최민석", "성영탁", "소형준", "최준용", "오원석", "김진욱", "김영우", "조형우", "김건희",
             "김도영", "이재현", "박준순", "정준재", "박재현", "문현빈"}

# 구단: (코드, id, 이름, 약칭, 1군 구장 key, 퓨처스 이름, 퓨처스 구장 key, 퓨처스 지구 0=북부 1=남부)
TEAMS = [
    ("LG", "lg", "LG 트윈스", "LG", "jamsil", "LG 퓨처스", "icheon_lg", 0),
    ("OB", "doosan", "두산 베어스", "두산", "jamsil", "두산 퓨처스", "icheon_doosan", 0),
    ("SK", "ssg", "SSG 랜더스", "SSG", "incheon", "SSG 퓨처스", "ganghwa", 0),
    ("WO", "kiwoom", "키움 히어로즈", "키움", "gocheok", "고양 히어로즈", "goyang", 0),
    ("HH", "hanwha", "한화 이글스", "한화", "daejeon", "한화 퓨처스", "seosan", 0),
    ("SS", "samsung", "삼성 라이온즈", "삼성", "daegu", "삼성 퓨처스", "gyeongsan", 1),
    ("HT", "kia", "KIA 타이거즈", "KIA", "gwangju", "KIA 퓨처스", "hampyeong", 1),
    ("LT", "lotte", "롯데 자이언츠", "롯데", "sajik", "롯데 퓨처스", "sangdong", 1),
    ("NC", "nc", "NC 다이노스", "NC", "changwon", "NC 퓨처스", "masan", 1),
    ("KT", "kt", "KT 위즈", "KT", "suwon", "KT 퓨처스", "iksan", 1),
]
TEAM_BY_CODE = {t[0]: t for t in TEAMS}
TEAM_BY_NAME = {"LG": "LG", "두산": "OB", "SSG": "SK", "SK": "SK", "키움": "WO", "넥센": "WO", "히어로즈": "WO",
                "한화": "HH", "삼성": "SS", "KIA": "HT", "롯데": "LT", "NC": "NC", "KT": "KT"}

# 구장 (공개 자료 기준 근사값, 가정): 좌·좌중·중·우중·우 거리(m), 펜스 높이(m), 관중, 지붕, 기온 보정
STADIUMS = {
    "jamsil": ("잠실야구장", (100, 110.3, 118.5, 123.4, 125, 123.4, 118.5, 110.3, 100), (2.7,) * 9, 23750, "open", 0.0, 1.15),
    "incheon": ("인천SSG랜더스필드", (95, 105.5, 113.3, 118.2, 120, 118.2, 113.3, 105.5, 95), (2.8,) * 9, 23000, "open", -0.5, 0.95),
    "gocheok": ("고척스카이돔", (99, 108.5, 115.9, 120.4, 122, 120.4, 115.9, 108.5, 99), (4.0,) * 9, 16000, "dome", 0.0, 1.0),
    "daejeon": ("대전한화생명볼파크", (99, 104.4, 115, 116.1, 122, 114.5, 112, 100.8, 95), (2.4, 2.4, 2.4, 2.4, 2.4, 2.4, 2.4, 8.0, 8.0), 17000, "open", 0.3, 0.95),
    "daegu": ("대구삼성라이온즈파크", (99.5, 107, 122.5, 107, 99.5), (3.6, 3.6, 3.6, 3.6, 3.6), 24000, "open", 1.2, 0.95),
    "gwangju": ("광주-기아챔피언스필드", (99, 115, 121, 115, 99), (3.0, 3.0, 3.0, 3.0, 3.0), 20500, "open", 1.0, 1.0),
    "sajik": ("사직야구장", (95.8, 113, 121, 113, 95.8), (4.8, 4.8, 4.8, 4.8, 4.8), 22990, "open", 1.3, 0.9),
    "changwon": ("창원NC파크", (101, 107, 122, 107, 101), (3.3, 3.3, 3.3, 3.3, 3.3), 17983, "open", 1.3, 1.0),
    "suwon": ("수원KT위즈파크", (98, 107.4, 115, 118.6, 120, 118.6, 115, 107.4, 98), (4.0,) * 9, 18700, "open", 0.0, 1.0),
    # 퓨처스 구장
    "icheon_lg": ("LG챔피언스파크(이천)", (100, 112, 122, 112, 100), (3.0,) * 5, 2000, "open", -0.5, 1.0),
    "icheon_doosan": ("이천베어스파크", (98, 112, 122, 112, 98), (3.0,) * 5, 2000, "open", -0.5, 1.0),
    "ganghwa": ("강화SSG퓨처스필드", (98, 110, 120, 110, 98), (3.0,) * 5, 2000, "open", -0.8, 1.0),
    "goyang": ("고양국가대표야구훈련장", (98, 110, 120, 110, 98), (3.0,) * 5, 2000, "open", -0.5, 1.0),
    "seosan": ("서산한화이글스2군전용훈련장", (98, 112, 121, 112, 98), (3.0,) * 5, 2000, "open", 0.0, 1.0),
    "gyeongsan": ("경산볼파크", (99, 112, 122, 112, 99), (3.0,) * 5, 2000, "open", 1.2, 1.0),
    "hampyeong": ("함평-기아챔피언스필드", (98, 112, 121, 112, 98), (3.0,) * 5, 2000, "open", 1.0, 1.0),
    "sangdong": ("김해상동야구장", (98, 112, 122, 112, 98), (3.0,) * 5, 2000, "open", 1.3, 1.0),
    "masan": ("마산야구장", (97, 110, 116, 110, 97), (3.0,) * 5, 2000, "open", 1.3, 1.0),
    "iksan": ("익산야구장", (98, 112, 121, 112, 98), (3.0,) * 5, 2000, "open", 0.8, 1.0),
    "mungyeong": ("문경상무야구장", (98, 112, 122, 112, 98), (3.0,) * 5, 2000, "open", -0.5, 1.0),
    "ulsan": ("울산문수야구장", (101, 114, 122, 114, 101), (3.0,) * 5, 12000, "open", 1.5, 1.0),
    # 2027~2031 LG·두산 임시 홈. 좌우 95m·중앙 124m 는 보도, 사이 거리는 공사 사진 측정, 높이 4m 는 추정 (docs/22_NEW_JAMSIL_STADIUM.md)
    "new_jamsil": ("New잠실", (95, 107, 116, 122, 124, 122, 116, 107, 95), (4.0,) * 9, 18000, "open", 0.0, 1.25),
}


def daegu_fence():
    """대구는 외야 담장이 곧은 팔각형이다: 폴 99.5m 에서 직각으로 나와 꼭짓점(약 124m)에서 45도 꺾이고, 가운데 벽은 홈에서 122.5m."""
    corner = math.degrees(math.atan2(99.5 * 2 - 122.5 * math.sqrt(2), 122.5 * math.sqrt(2)))
    right = [0, 4.25, round(corner, 2), 13, 17.5, 22.5, 27, 31.5, 36, 40.5, 45]
    wall = lambda a: 122.5 / math.cos(math.radians(a)) if a <= corner + 0.01 else 99.5 / math.cos(math.radians(45 - a))
    return [(a, round(wall(abs(a)), 2)) for a in [-k for k in right[:0:-1]] + right]


def changwon_fence():
    """창원은 폴 101m 에서 꼭짓점 123m 까지, 다시 가운데 122m 까지 곧은 담장이다. 이렇게 이으면 좌우 중간이 실제 값 107m 가 된다 (docs/27)."""
    corner = math.degrees(math.acos(122 / 123))
    (x0, y0), (x1, y1) = (101 * math.sqrt(0.5),) * 2, (122, 123 * math.sin(math.radians(corner)))
    nx, ny = y1 - y0, x0 - x1
    side = lambda a: (nx * x0 + ny * y0) / (nx * math.cos(math.radians(a)) + ny * math.sin(math.radians(a)))
    right = [0, 3.7, round(corner, 2), 11, 15, 20, 25, 30, 35, 40, 45]
    wall = lambda a: 122 / math.cos(math.radians(a)) if a <= corner + 0.01 else side(a)
    return [(a, round(wall(abs(a)), 2)) for a in [-k for k in right[:0:-1]] + right]


# 담장을 다섯 점보다 자세히 적는 구장: (각도, 거리)
FENCE_SHAPE = {"daegu": daegu_fence(), "changwon": changwon_fence()}

# 2026-12-07 상무 입대 (국군체육부대 2026-08-06 최종 합격 발표, 스타뉴스 2026-08-07 보도). (구단, 이름, 투타 조건)
# 최준용은 합격했으나 아시안게임 금메달(2026-09-27)로 입대 취소, 롯데 잔류
SANGMU_2026_DEC = [("HT", "정해영", None), ("HT", "한재승", None), ("HT", "윤도현", None),
                   ("LT", "이민석", None), ("LT", "이호준", None),
                   ("SS", "이승현", "좌"), ("SS", "함수호", None), ("SS", "심재훈", None),
                   ("OB", "최지강", None), ("WO", "원성준", None)]

# 상무 복무 기수 (사용자 지시 2026-12-18): 2025-12-15 입대 → 2027-06-14 전역 (MD 2025-08-14 보도, 기본값),
# 2026-04-27 입대 → 2027-10-26 전역 (미디어펜·SBS 2025-12-05 합격 발표), 2026-12-07 입대 → 2028-06-06 전역 (나무위키)
SANGMU_2026_APR = {("HT", "이호민"), ("LG", "박명근"), ("LG", "김종운"), ("LG", "박관우"), ("SS", "김대호"), ("KT", "김재원"),
                   ("SK", "송영진"), ("SK", "김규민"), ("SK", "이율예"), ("SK", "박지환"), ("HH", "이승현"), ("HH", "이민재"),
                   ("LT", "이태경")}
# 상무 복무 중 이적: 이상혁 한화 → 두산 (2025 KBO 2차 드래프트 4라운드, 2025-11-19)
SANGMU_ORG_FIX = {"이상혁": "OB"}
# 2026-11-11 상무 전역 (2025-05-12 입대 15명, 스포티비뉴스 2026-11-12). KBO 상무 명단에 남아 있어 원소속 구단으로 되돌린다 (사용자 지시 2026-12-18)
SANGMU_2026_NOV_OUT = {("SM", n): code for code, names in (
    ("WO", ("장재영", "이종민", "이승원")), ("LT", ("전미르", "진승현", "강성우")), ("HT", ("김민재", "김두현")),
    ("SK", ("신헌민", "정현승")), ("NC", ("박한결", "신용석")), ("LG", ("정지헌",)), ("SS", ("김호진",)),
    ("HH", ("김규연",))) for n in names}

BASE_TEMP = [-2, 1, 7, 13, 18, 23, 26, 26, 21, 15, 8, 1]
BASE_RAIN = [0.05, 0.06, 0.10, 0.12, 0.13, 0.20, 0.33, 0.28, 0.16, 0.09, 0.08, 0.06]

# 실제 우천 취소율 (2016~2025 KBO 정규시즌, tools/datapack/kbo_rain.py 집계, 돔 고척 제외) → 구장·월별 강수 확률.
# 경기 엔진: 경기 전 우천 취소 확률 = 강수 확률 × rainoutShare(calibration.json, 0.4) → 강수 확률 = 취소율 / 0.4
RAINOUT_SHARE = 0.4
# 시뮬 일정 보정: 8시즌 평균 53.6 → 실제 10시즌 평균 59.7 (올스타 휴식·더블헤더 2차전 제외 등 일정 차이)
RAIN_SCALE = 1.11
HOME_2027 = {"jamsil": "new_jamsil"}  # 기록 보정은 2026 구장, 새 시즌 홈은 2027 구장
PARK_RAIN_NAME = {  # 팩 구장 → KBO 일정 구장명 (퓨처스 구장은 가까운 1군 구장 기후)
    "jamsil": ["잠실"], "new_jamsil": ["잠실"], "incheon": ["문학"], "daejeon": ["한밭", "대전"], "daegu": ["대구"], "gwangju": ["광주"],
    "sajik": ["사직"], "changwon": ["창원", "마산"], "suwon": ["수원"], "ulsan": ["울산"],
    "icheon_lg": ["잠실", "수원"], "icheon_doosan": ["잠실", "수원"], "ganghwa": ["문학"], "goyang": ["잠실"],
    "seosan": ["한밭", "대전"], "gyeongsan": ["대구"], "hampyeong": ["광주"], "sangdong": ["사직"],
    "masan": ["창원", "마산"], "iksan": ["광주"], "mungyeong": ["대구"],
}


def rain_table():
    """구장 → 12개월 강수 확률. 집계 파일이 없으면 기본값."""
    path = ROOT / "data" / "raw" / "kbo_rain" / "summary.json"
    if not path.exists():
        return {}
    s = json.loads(path.read_text(encoding="utf-8"))
    dome = set(s["dome"])
    # 월별 실외 취소율
    month = {}
    for m in range(1, 13):
        g = r = 0
        for park, mm in s["byParkMonth"].items():
            if park in dome:
                continue
            d = mm.get(f"{m:02d}")
            if d:
                g += d["games"]
                r += d["rain"]
        month[m] = (r / g) if g >= 100 else None
    month[11] = month[10]  # 포스트시즌(11월): 10월 값
    out_g = sum(v["games"] for p, v in s["byPark"].items() if p not in dome)
    out_r = sum(v["rain"] for p, v in s["byPark"].items() if p not in dome)
    base = out_r / out_g
    table = {}
    for key, names in PARK_RAIN_NAME.items():
        g = sum(s["byPark"].get(n, {}).get("games", 0) for n in names)
        r = sum(s["byPark"].get(n, {}).get("rain", 0) for n in names)
        k = 300.0  # 구장 차이 표본 회귀 (경기 수)
        factor = ((r + k * base) / (g + k)) / base
        probs = []
        for m in range(1, 13):
            if month.get(m) is None:
                probs.append(0.0 if m in (1, 2, 12) else BASE_RAIN[m - 1])
            else:
                probs.append(round(min(0.95, month[m] * factor * RAIN_SCALE / RAINOUT_SHARE), 3))
        table[key] = probs
    return table

BAT_KEYS = ["CON_L", "CON_R", "POW_L", "POW_R", "EYE", "DIS", "SPD", "BRS", "STL", "FLD_RANGE",
            "FLD_HANDS", "FLD_REACT", "ARM_STR", "ARM_ACC", "BNT", "LAU", "PUL", "BLK", "POP", "LED"]
PIT_KEYS = ["CTL", "CMD", "STF", "STA", "REC", "BRK", "CLU", "HLD", "PFD", "DEC", "VS_L", "VS_R"]
POS_KO = {"투수": "P", "포수": "C", "1루수": "1B", "2루수": "2B", "3루수": "3B", "유격수": "SS",
          "좌익수": "LF", "중견수": "CF", "우익수": "RF"}


ARM_SLOTS_FILE = ROOT / "data" / "raw" / "arm_slots_namu.txt"
_ARM = None


def arm_slot(name: str, birth: str = "") -> str | None:
    """실제 투구 폼 (나무위키 분류, 2026-12-19 사용자 지시): "sidearm" / "submarine" / None(확인 안 됨).
    KBO 투타 표기는 사이드암·언더를 모두 "우언"으로 적고, 좌완 사이드나 일반 "우투"로 적힌 사이드암도 있다."""
    global _ARM
    if _ARM is None:
        _ARM = {}
        for line in ARM_SLOTS_FILE.read_text(encoding="utf-8").splitlines():
            if line.startswith("#") or "=" not in line:
                continue
            cat, names = line.split("=", 1)
            kind = "submarine" if ("언" in cat) else "sidearm"
            for n in names.split("|"):
                yr = re.search(r"\((\d{4})", n)
                _ARM.setdefault(re.sub(r"\(.*\)", "", n).strip(), []).append((kind, int(yr.group(1)) if yr else None))
    by = int(birth[:4]) if birth[:4].isdigit() else None
    kinds = {k for k, y in _ARM.get(name, []) if y is None or by is None or y == by}
    if "submarine" in kinds:
        return "submarine"
    return "sidearm" if kinds else None


STUFF_FILE = ROOT / "data" / "raw" / "kbostuff_2026.txt"
FOREIGN_MIX_FILE = ROOT / "data" / "raw" / "foreign_pitch_mix_2027.txt"


def _load_stuff() -> dict:
    """data/raw/kbostuff_2026.txt → {선수번호: {"season", "n", "pitches": [(구종, 구사율, 투구수, Stuff+, 구속)]}}"""
    out = {}
    # 새 외국인은 해외 자료를 같은 형식으로 (data/raw/foreign_pitch_mix_2027.txt, 2026-12-20 사용자 지시)
    lines = []
    for f in (STUFF_FILE, FOREIGN_MIX_FILE):
        if f.exists():
            lines += f.read_text(encoding="utf-8").splitlines()
    for line in lines:
        if not line or line.startswith("#"):
            continue
        head, body = line.split("|", 1)
        pid, season, n = head.split(":")
        rows = []
        for part in body.split(";"):
            m = re.match(r"([A-Z]{2})([\d.]+),(\d+),([\d.]+),([\d.]+)$", part)
            if m:
                rows.append((m.group(1), float(m.group(2)), int(m.group(3)),
                             float(m.group(4)) or 100.0, float(m.group(5))))  # Stuff+ 0 = 표본 부족 → 평균
        out[pid] = {"season": int(season), "n": int(n), "pitches": rows}
    return out


VELO_RATIO = {"FF": 1.0, "FT": 0.985, "SI": 0.98}
_STUFF = None


def real_arsenal(pid: str, pit: dict, guess: list) -> tuple[float, list] | None:
    """kbostuff.app 실측 구종 (2026-12-19 사용자 지시). 구사율 3% 이상 구종을 많이 던진 순으로 3~5개.
    숙련도 = 기존 기준값(직구 계열 48+0.4·(STF−50), 변화구 BRK) + (K-Stuff+ − 100)×1.5, 최다 구종 +3.
    직구 구속은 포심 실측(없으면 투심·싱커 실측 ÷ 구속 비율). 자료가 없거나 50구 미만이면 None."""
    global _STUFF
    if _STUFF is None:
        _STUFF = _load_stuff()
    r = _STUFF.get(str(pid).removeprefix("kbo:p"))
    if not r or r.get("n", 0) < 30:   # 2026-12-20: 50 → 30 (통산 투구가 적은 젊은 투수도 실측 구종으로)
        return None
    rows = sorted(r["pitches"], key=lambda x: -x[1])
    merged = {}
    for tp, use, cnt, stf, kmh in rows:
        if tp in merged:
            merged[tp]["usage"] += use
            continue
        merged[tp] = {"type": tp, "usage": use, "count": cnt, "stuffPlus": stf, "kmh": kmh}
    picks = [a for a in merged.values() if a["usage"] >= 3.0][:5]
    for a in merged.values():
        if len(picks) >= 3:
            break
        if a not in picks:
            picks.append(a)
    for g in guess:  # 실측 구종이 3개가 안 되면 추정 구종으로 채운다
        if len(picks) >= 3:
            break
        if g["type"] not in merged:
            picks.append({"type": g["type"], "usage": 0.0, "stuffPlus": 100.0, "kmh": None, "guess": g["proficiency"]})
    fb = merged.get("FF")
    if fb and fb["count"] >= 10:
        velo = fb["kmh"]
    else:
        alt = [a for a in merged.values() if a["type"] in ("FT", "SI") and a["count"] >= 10]
        velo = max((a["kmh"] / VELO_RATIO[a["type"]] for a in alt), default=None)
        if velo is None:
            return None
    out = []
    for i, a in enumerate(picks):
        if "guess" in a:
            out.append({"type": a["type"], "proficiency": a["guess"]})
            continue
        base = 48 + 0.4 * (pit["STF"] - 50) if a["type"] in VELO_RATIO else pit["BRK"]
        prof = clamp(base + (a["stuffPlus"] - 100) * 1.5 + (3 if i == 0 else 0))
        out.append({"type": a["type"], "proficiency": prof, "kmh": a["kmh"], "usage": round(a["usage"], 1),
                    "stuffPlus": a["stuffPlus"]})
    # 리그 균형 유지: 투수별 구종 숙련도 평균은 추정 구종 때와 같게 맞추고, 구종 사이의 차이만 실측을 따른다
    shift = sum(g["proficiency"] for g in guess) / len(guess) - sum(o["proficiency"] for o in out) / len(out)
    for o in out:
        o["proficiency"] = clamp(o["proficiency"] + shift)
    return round(max(120.0, min(165.0, velo)), 1), out


SCOUT_FILE = ROOT / "data" / "raw" / "pitch_scouting_2027.txt"
_SCOUT = None


def scouted_arsenal(org: str, name: str, pit: dict, guess: list, velo: float) -> tuple[float, list] | None:
    """실측 자료가 없는 신인·젊은 투수: 기사에 나온 구종·구속 (2026-12-20 사용자 지시).
    기사 순서대로 넣고 주무기(*)는 +6, 직구 계열은 48+0.4·(STF−50), 변화구는 BRK 기준.
    3개가 안 되면 추정 구종으로 채우고, 숙련도 평균은 추정 구종 때와 같게 맞춘다.
    구속은 평균 직구(없으면 최고 − 5), 기사에 구속이 없으면 기존 값."""
    global _SCOUT
    if _SCOUT is None:
        _SCOUT = {}
        if SCOUT_FILE.exists():
            for line in SCOUT_FILE.read_text(encoding="utf-8").splitlines():
                if line and not line.startswith("#"):
                    c = line.split("|")
                    _SCOUT[(c[1], c[0])] = (c[2].split(","), c[3], c[4])
    r = _SCOUT.get((org, name))
    if not r:
        return None
    codes, vmax, vavg = r
    out = []
    for code in codes[:5]:
        tp = code.rstrip("*")
        base = 48 + 0.4 * (pit["STF"] - 50) if tp in VELO_RATIO else pit["BRK"]
        e = {"type": tp, "proficiency": clamp(base + (6 if code.endswith("*") else 0))}
        if code.endswith("*"):
            e["main"] = True
        out.append(e)
    have = {o["type"] for o in out}
    for g in guess:
        if len(out) >= 3:
            break
        if g["type"] not in have:
            out.append({"type": g["type"], "proficiency": g["proficiency"]})
            have.add(g["type"])
    shift = sum(g["proficiency"] for g in guess) / len(guess) - sum(o["proficiency"] for o in out) / len(out)
    for o in out:
        o["proficiency"] = clamp(o["proficiency"] + shift)
    if vavg != "-":
        velo = float(vavg)
    elif vmax != "-":
        velo = float(vmax) - 5
    return round(velo, 1), out


TEAM_PITCH_FILE = ROOT / "data" / "raw" / "pitch_team_2027.txt"
_TEAM_PITCH = None
# kbostuff 실측은 이 구종들을 따로 나누지 않는다: 구단 자료의 구종이 실측의 어느 구종에 들어 있는지
TEAM_PITCH_SRC = {"FO": ["FS"], "FS": ["FO"], "KC": ["CU"], "CC": ["CH"], "VC": ["CH", "FS"], "FT": ["SI"],
                  "SI": ["FT"], "SV": ["SL", "CU"],
                  "TC": ["CU", "KC"], "CU": ["TC", "KC"], "CH": ["CC", "VC"]}


def team_arsenal(pid: str, pit: dict, arsenal: list, sub: bool = False) -> list | None:
    """구단이 밝힌 구종 (data/raw/pitch_team_2027.txt, 2026-12-24 사용자 지시). 실측·기사 구종보다 먼저 쓴다.
    구단 순서대로 넣고, 실측에 같은 공(또는 묶여 있던 공)이 있으면 그 능력치·구속·구사율을 옮긴다.
    실측에 없는 구종은 직구 계열 48+0.4·(STF−50), 변화구 BRK 에서 3 뺀 값. †(주무기)는 main.
    숙련도 평균은 바꾸기 전과 같게 맞춘다 (리그 균형).
    sub(사이드암·언더핸드)면 투심을 싱커로 적는다 (국내에선 같은 공을 투심이라 부름, 2026-12-24 사용자 지시)."""
    global _TEAM_PITCH
    if _TEAM_PITCH is None:
        _TEAM_PITCH = {}
        if TEAM_PITCH_FILE.exists():
            for line in TEAM_PITCH_FILE.read_text(encoding="utf-8").splitlines():
                if line and not line.startswith("#"):
                    c = line.split("|")
                    _TEAM_PITCH[c[0]] = c[2].split(",")
    codes = _TEAM_PITCH.get(str(pid).removeprefix("kbo:p"))
    if not codes:
        return None
    left = list(arsenal)
    out = []
    for code in codes[:6]:  # 6번째는 가끔 던지는 공 (예: 노경은 너클볼)
        tp = code.rstrip("†*")
        if sub and tp == "FT":
            tp = "SI"
        src = next((a for a in left if a["type"] == tp), None) or \
            next((a for a in left if a["type"] in TEAM_PITCH_SRC.get(tp, [])), None)
        if src:
            left.remove(src)
            e = dict(src, type=tp)
        else:
            base = 48 + 0.4 * (pit["STF"] - 50) if tp in VELO_RATIO else pit["BRK"]
            e = {"type": tp, "proficiency": clamp(base - 3)}
        e.pop("main", None)
        if "†" in code:
            e["main"] = True
        out.append(e)
    shift = sum(a["proficiency"] for a in arsenal) / len(arsenal) - sum(o["proficiency"] for o in out) / len(out)
    for o in out:
        o["proficiency"] = clamp(o["proficiency"] + shift)
    return out


def clamp(v: float, lo: int = 10, hi: int = 99) -> int:
    return int(max(lo, min(hi, round(v))))


def h01(*parts) -> float:
    """선수 ID 기반 결정론 난수 [0, 1)."""
    d = hashlib.sha256("|".join(str(p) for p in parts).encode()).digest()
    return int.from_bytes(d[:8], "big") / 2 ** 64


def hgauss(*parts) -> float:
    u1 = max(1e-12, h01(*parts, "a"))
    u2 = h01(*parts, "b")
    return math.sqrt(-2 * math.log(u1)) * math.cos(2 * math.pi * u2)


def age_of(birth: str, year: int = START_YEAR) -> int:
    return year - int(birth[:4]) if birth else 25


# ---------------------------------------------------------------- 기록 합산

HIT_FIELDS = ["PA", "AB", "H", "2B", "3B", "HR", "BB", "HBP", "SO", "SB", "CS", "GDP", "G"]
PIT_FIELDS = ["TBF", "IP", "H", "HR", "BB", "HBP", "SO", "G", "ER", "R"]
# 퓨처스 → 1군 환산 (가정): 퓨처스 성적은 1군에서 삼진이 늘고, 볼넷·장타·인플레이 안타가 줄어든다
FUT_HIT = {"SO": 1.18, "BB": 0.88, "HR": 0.62, "2B": 0.85, "3B": 0.85, "H": 0.90}
FUT_PIT = {"SO": 0.85, "BB": 1.12, "HR": 1.45, "H": 1.08}


def combine(rows_top, rows_fut, fields, fut_scale):
    tot = {f: 0.0 for f in fields}
    top_n = 0.0
    for rows, w_base, scale in ((rows_top, 1.0, None), (rows_fut, FUT_W, fut_scale)):
        for r in rows:
            w = YEAR_W.get(r.get("year"), 0.0)
            if w <= 0:
                continue
            w *= w_base
            for f in fields:
                v = r.get(f, 0) or 0
                if not isinstance(v, (int, float)):
                    v = 0
                if scale and f in scale:
                    v *= scale[f]
                tot[f] += w * v
            if scale is None:
                top_n += w * (r.get("PA", 0) or r.get("TBF", 0) or 0)
    tot["_topShare"] = top_n
    allw = tot.get("PA", 0) or tot.get("TBF", 0) or 0
    tot["_futShare"] = max(0.0, 1.0 - top_n / allw) if allw > 0 else 0.0
    return tot


def park_eff(p):
    """홈 구장 홈런 보정 계수 (홈 경기 절반 반영). 2026 마지막 1군 소속 기준."""
    code = p.get("org")
    if code not in TEAM_BY_CODE:
        return 1.0
    return (1.0 + PARK_HR.get(TEAM_BY_CODE[code][4], 1.0)) / 2.0


def reg(num, den, lg, k):
    return (num + lg * k) / (den + k) if den + k > 0 else lg


# ---------------------------------------------------------------- 메인 변환


class Builder:
    def __init__(self, raw, defense):
        self.raw = [p for p in raw if "error" not in p and p.get("profile", {}).get("name")]
        self.defense = defense
        self.lg_hit = {}
        self.lg_pit = {}
        self.sd = {}

    # 리그 평균·분포 (2026 1군, 타석·상대 타자 가중)
    def league(self):
        H = {f: 0.0 for f in HIT_FIELDS}
        P = {f: 0.0 for f in PIT_FIELDS}
        for p in self.raw:
            if p.get("_market"):
                continue  # 외국인 시장 후보의 예상 기록은 리그 평균에 넣지 않는다 (기존 선수 능력치 유지)
            for r in p.get("top", []):
                if r.get("year") != 2026:
                    continue
                src = HIT_FIELDS if p["kind"] == "H" else PIT_FIELDS
                tgt = H if p["kind"] == "H" else P
                for f in src:
                    v = r.get(f, 0)
                    tgt[f] += v if isinstance(v, (int, float)) else 0
        pa = H["PA"]
        ab = H["AB"]
        bip = ab - H["SO"] - H["HR"]
        self.lg_hit = {
            "k": H["SO"] / pa, "bb": (H["BB"] + H["HBP"]) / pa, "hr": H["HR"] / pa,
            "iso": (H["2B"] + 2 * H["3B"] + 3 * H["HR"]) / ab, "babip": (H["H"] - H["HR"]) / bip,
            "x3b": H["3B"] / pa, "sb": (H["SB"] + H["CS"]) / pa, "sbpct": H["SB"] / max(1, H["SB"] + H["CS"]),
            "gdp": H["GDP"] / pa, "sac": 0.006,
        }
        tbf = P["TBF"]
        self.lg_era = 9.0 * P["ER"] / max(1.0, P["IP"])
        self.lg_tot = P
        self.lg_pit = {"k": P["SO"] / tbf, "bb": (P["BB"] + P["HBP"]) / tbf, "hr": P["HR"] / tbf,
                       "h": (P["H"] - P["HR"]) / (tbf - P["SO"] - P["BB"] - P["HBP"] - P["HR"])}
        # 주전급 표준편차 (가정값: KBO 규정 타석·이닝 선수 분포 수준)
        self.sd = {"k": 0.045, "bb": 0.028, "hr": 0.014, "iso": 0.055, "babip": 0.030, "x3b": 0.004,
                   "sb": 0.022, "gdp": 0.010, "pk": 0.050, "pbb": 0.025, "phr": 0.010, "ph": 0.025}

    def defense_of(self, pid):
        rows = [r for r in self.defense if r["id"] == pid and r["pos"] != "투수"]
        agg = {}
        for r in rows:
            w = 1.0 if r["year"] == 2026 else 0.7
            a = agg.setdefault(POS_KO[r["pos"]], {"IP": 0.0, "PO": 0.0, "A": 0.0, "E": 0.0, "SB": 0.0, "CS": 0.0, "PB": 0.0})
            for k in a:
                a[k] += w * r.get(k, 0)
        return agg

    def pos_baselines(self):
        # 포지션별 리그 평균 (이닝당 처리, 실책률, 도루 저지)
        base = {}
        for r in self.defense:
            pos = POS_KO.get(r["pos"])
            if not pos or pos == "P":
                continue
            b = base.setdefault(pos, {"IP": 0.0, "PO": 0.0, "A": 0.0, "E": 0.0, "SB": 0.0, "CS": 0.0})
            for k in b:
                b[k] += r.get(k, 0)
        self.pos_base = base

    # ---------------------------------------------- 타자
    def hitter(self, p, quality_hint):
        prof = p["profile"]
        t = combine(p.get("top", []), p.get("futures", []), HIT_FIELDS, FUT_HIT)
        L, S = self.lg_hit, self.sd
        pf = park_eff(p)
        t["HR"] /= pf
        pa = t["PA"]
        ab = max(1.0, t["AB"])
        # 표본이 적으면 리그 평균이 아니라 대체 선수 수준으로 회귀 (퓨처스 소표본 과대평가 방지)
        R = {"k": L["k"] * 1.12, "bb": L["bb"] * 0.88, "hr": L["hr"] * 0.7, "iso": L["iso"] * 0.78,
             "babip": L["babip"] - 0.012}
        k = reg(t["SO"], pa, R["k"], 70)
        bb = reg(t["BB"] + t["HBP"], pa, R["bb"], 120)
        hr = reg(t["HR"], pa, R["hr"], 220)
        iso = reg(t["2B"] + 2 * t["3B"] + 3 * t["HR"], ab, R["iso"], 200)
        bip = max(1.0, t["AB"] - t["SO"] - t["HR"])
        babip = reg(t["H"] - t["HR"], bip, R["babip"], 600)
        x3b = reg(t["3B"], pa, L["x3b"], 400)
        sb = reg(t["SB"] + t["CS"], pa, L["sb"], 150)
        sbpct = reg(t["SB"], t["SB"] + t["CS"], L["sbpct"], 15)
        gdp = reg(t["GDP"], pa, L["gdp"], 300)
        sac = reg(max(0.0, t["PA"] - t["AB"] - t["BB"] - t["HBP"]), pa, L["sac"] + 0.008, 200)
        z = lambda v, key, inv=False: ((L[key] - v) if inv else (v - L[key])) / S[key]
        shrink = min(1.0, pa / 30.0)  # 기록이 거의 없는 선수(신인·새 외국인)만 추정치(quality_hint) 쪽으로
        base = 50 + quality_hint
        def mix(v):
            return base + (v - 50) * shrink if pa < 30 else v
        # 퓨처스 위주 기록은 수준 차이만큼 더 깎는다 (가정: 퓨처스만 뛴 선수 -6)
        fp = 6.0 * t["_futShare"]
        # 출전 기회: 1군 타석이 적은 선수는 구단 기용 자체가 수준을 말해 준다 (2026-12-15 사용자 지적, 김동혁 44타석)
        # 2026 타석 또는 2025 타석×0.8 중 큰 값이 300 미만이면 타격 능력치를 최대 5 깎는다 (기록이 아예 없는 신인·새 외국인 제외)
        pa26 = sum(r.get("PA", 0) for r in p.get("top", []) if r.get("year") == 2026)
        pa25 = sum(r.get("PA", 0) for r in p.get("top", []) if r.get("year") == 2025)
        top_pa = max(pa26, pa25 * 0.8)
        fp += 5.0 * max(0.0, 1.0 - top_pa / 300.0) if pa >= 30 else 0.0
        con = mix(50 + 10 * (0.5 * z(k, "k", True) + 0.5 * z(babip, "babip")) - fp)
        pw = mix(50 + 10 * (0.65 * z(iso, "iso") + 0.35 * z(hr, "hr")) - fp)
        eye = mix(50 + 10 * z(bb, "bb") - fp)
        dis = mix(50 + 10 * (0.5 * z(bb, "bb") + 0.5 * z(k, "k", True)) - fp)
        age = age_of(prof.get("birth", ""))
        spd = 50 + 10 * (0.55 * z(sb, "sb") + 0.35 * z(x3b, "x3b")) - max(0, age - 30) * 1.2
        stl = 50 + 10 * (0.6 * z(sb, "sb")) + (sbpct - L["sbpct"]) * 60
        hand = prof.get("handed", "우투우타")
        bats = "S" if "양타" in hand else ("L" if "좌타" in hand else "R")
        throws = "L" if hand.startswith("좌") else "R"
        n = lambda tag, sd=3.0: hgauss(p["id"], tag) * sd
        b = {}
        # 좌우 상대: 같은 손 투수에게 약하다 (공식 분할 기록 미수집, 가정)
        plat = 4.0
        b["CON_L"] = clamp(con - (plat if bats == "L" else -1 if bats == "R" else 0) + n("cl", 1.5))
        b["CON_R"] = clamp(con + (1 if bats == "L" else -plat * 0.5 if bats == "R" else 0) + n("cr", 1.5))
        b["POW_L"] = clamp(pw - (plat if bats == "L" else -1 if bats == "R" else 0) + n("pl", 1.5))
        b["POW_R"] = clamp(pw + (1 if bats == "L" else -plat * 0.5 if bats == "R" else 0) + n("pr", 1.5))
        b["EYE"] = clamp(eye)
        b["DIS"] = clamp(dis)
        b["SPD"] = clamp(spd + n("spd", 3))
        b["STL"] = clamp(stl + n("stl", 3))
        b["BRS"] = clamp(0.5 * b["SPD"] + 25 + 0.25 * (con - 50) + n("brs", 4))
        b["BNT"] = clamp(50 + 10 * (sac - L["sac"] - 0.008) / 0.008 * 0.5 + n("bnt", 5), 20, 90)
        b["LAU"] = clamp(50 + 6 * z(iso, "iso") - 6 * z(gdp, "gdp") + n("lau", 4))
        b["PUL"] = clamp(50 + 5 * z(hr, "hr") + n("pul", 5))
        # 수비
        dfn = self.defense_of(p["id"])
        prof_pos = prof.get("position", "")
        primary = None
        if dfn:
            primary = max(dfn, key=lambda q: dfn[q]["IP"])
        if not primary or dfn[primary]["IP"] < 20:
            primary = POS_KO.get(prof_pos) or {"포수": "C", "외야수": "LF" if h01(p["id"], "of") < 0.5 else "RF"}.get(
                prof_pos, "2B" if h01(p["id"], "if") < 0.4 else ("SS" if h01(p["id"], "if") < 0.65 else "3B"))
            if primary == "2B" and (prof.get("weight", 85) or 85) > 95:
                primary = "1B"
        rng_z, hands_z, arm_z = 0.0, 0.0, 0.0
        if primary in dfn and dfn[primary]["IP"] >= 50:
            d = dfn[primary]
            bp = self.pos_base.get(primary)
            ipw = d["IP"]
            if bp and bp["IP"] > 0:
                rf = (d["PO"] + d["A"]) / ipw * 9
                lrf = (bp["PO"] + bp["A"]) / bp["IP"] * 9
                rng_z = max(-2.5, min(2.5, (rf - lrf) / (0.12 * lrf) * min(1.0, ipw / 400)))
                ch = d["PO"] + d["A"] + d["E"]
                lerr = bp["E"] / max(1, bp["PO"] + bp["A"] + bp["E"])
                err = reg(d["E"], ch, lerr, 150)
                hands_z = max(-2.5, min(2.5, (lerr - err) / max(0.004, lerr * 0.35)))
                if primary == "C":
                    att = d["SB"] + d["CS"]
                    lcs = bp["CS"] / max(1, bp["SB"] + bp["CS"])
                    cs = reg(d["CS"], att, lcs, 40)
                    arm_z = max(-2.5, min(2.5, (cs - lcs) / 0.07))
                elif primary in ("LF", "CF", "RF"):
                    arm_z = max(-2, min(2, (d["A"] / ipw * 9 - bp["A"] / bp["IP"] * 9) / 0.03))
        arm_pos = {"SS": 8, "3B": 6, "RF": 6, "C": 4, "CF": 3, "2B": -2, "LF": -4, "1B": -8, "DH": -10}.get(primary, 0)
        b["FLD_RANGE"] = clamp(50 + 8 * rng_z + 0.25 * (b["SPD"] - 50) + n("rng", 3))
        b["FLD_HANDS"] = clamp(50 + 8 * hands_z + n("hnd", 3))
        b["FLD_REACT"] = clamp(50 + 4 * rng_z + 4 * hands_z + n("rct", 4))
        b["ARM_STR"] = clamp(50 + arm_pos + 6 * arm_z + n("arm", 5))
        b["ARM_ACC"] = clamp(50 + 4 * hands_z + n("acc", 5))
        if primary == "C":
            pb = dfn.get("C", {}).get("PB", 0)
            ipc = dfn.get("C", {}).get("IP", 0)
            b["BLK"] = clamp(58 - (pb / max(1, ipc) * 9 - 0.04) * 150 + n("blk", 4))
            b["POP"] = clamp(55 + 8 * arm_z + n("pop", 4))
            b["LED"] = clamp(55 + min(10, ipc / 150) + n("led", 5))
            b["SPD"] = clamp(b["SPD"] - 8)
        else:
            b["BLK"], b["POP"], b["LED"] = clamp(28 + n("b1", 5)), clamp(28 + n("b2", 5)), clamp(28 + n("b3", 5))
        # 포지션 숙련도
        positions = {}
        core = 62 + 0.35 * (b["FLD_RANGE"] - 50) + 0.25 * (b["FLD_HANDS"] - 50)
        positions[primary] = clamp(core, 35, 95)
        for pos, d in sorted(dfn.items()):
            if pos != primary and d["IP"] >= 30:
                positions[pos] = clamp(core - 8 + min(6, d["IP"] / 100), 30, 92)
        alt = {"SS": ["2B", "3B"], "2B": ["SS", "1B"], "3B": ["1B"], "1B": ["LF"], "LF": ["RF"], "CF": ["LF", "RF"],
               "RF": ["LF"], "C": ["1B"]}.get(primary, [])
        for a in alt:
            positions.setdefault(a, clamp(core - 14, 25, 85))
        if primary == "C":  # 포수는 멀티 포지션 없음 (사용자 지시 2026-12-23, 예외는 MULTI_POS 로 되살린다)
            positions = {"C": positions["C"]}
        positions["DH"] = 60
        quality = (con + pw + eye) / 3 - 50
        return b, positions, primary, throws, bats, quality, pa

    # ---------------------------------------------- 투수
    @staticmethod
    def _is_starter(p):
        recent = [r for r in p.get("top", []) + p.get("futures", []) if r.get("year") in (2025, 2026) and r.get("G")]
        ip = sum(r.get("IP", 0) for r in recent)
        g = sum(r.get("G", 0) for r in recent)
        return g > 0 and ip / g >= 3.3

    def pitcher(self, p, quality_hint):
        prof = p["profile"]
        t = combine(p.get("top", []), p.get("futures", []), PIT_FIELDS, FUT_PIT)
        L, S = self.lg_pit, self.sd
        t["HR"] /= park_eff(p)
        tbf = t["TBF"]
        R = {"k": L["k"] * 0.88, "bb": L["bb"] * 1.12, "hr": L["hr"] * 1.2, "h": L["h"] + 0.010}
        # 표본 회귀를 강하게 (2026-12-15: 시즌 중 합류·소표본 투수 과대평가 수정)
        k = reg(t["SO"], tbf, R["k"], 160)
        bb = reg(t["BB"] + t["HBP"], tbf, R["bb"], 260)
        hr = reg(t["HR"], tbf, R["hr"], 900)
        bip = max(1.0, tbf - t["SO"] - t["BB"] - t["HBP"] - t["HR"])
        hh = reg(t["H"] - t["HR"], bip, R["h"], 900)
        zk = (k - L["k"]) / S["pk"]
        zbb = (L["bb"] - bb) / S["pbb"]
        zhr = (L["hr"] - hr) / S["phr"]
        zh = (L["h"] - hh) / S["ph"]
        # 실점 억제 (평균자책점, 이닝 회귀): 구성 지표만으로는 결과가 평범한 투수가 과대평가된다
        er_w, ip_w = t.get("ER", 0.0), t.get("IP", 0.0)
        if not self._is_starter(p):
            # 구원투수: 한 시즌 60이닝 안팎이라 평균자책점 변동이 크다 → 2025 시즌도 2026의 60% 비중 (2026-12-15 사용자 지적: 김원중)
            for r in p.get("top", []):
                if r.get("year") == 2025:
                    er_w += 0.6 * r.get("ER", 0) - YEAR_W[2025] * r.get("ER", 0)
                    ip_w += 0.6 * r.get("IP", 0) - YEAR_W[2025] * r.get("IP", 0)
        era = reg(9.0 * er_w, ip_w, self.lg_era * 1.12, 70)
        zera = max(-2.5, min(2.5, (self.lg_era - era) / 0.9))
        # 노화: 35세 이후 구위·변화구 하락 (2027 시즌 나이 기준)
        old = max(0, age_of(prof.get("birth", "")) - 34) * 1.3
        shrink = min(1.0, tbf / 40.0)
        base = 50 + quality_hint
        def mix(v):
            return base + (v - 50) * shrink if tbf < 40 else v
        n = lambda tag, sd=3.0: hgauss(p["id"], tag) * sd
        pit = {}
        fp = 6.0 * t["_futShare"]
        # 구원 신뢰도: 세이브·홀드(2026 + 2025×0.6)는 구단이 승부처를 맡긴 기용 이력 → 최대 +4 (2026-12-15 사용자 지적)
        lev = 0.0
        if not self._is_starter(p):
            for r in p.get("top", []):
                w = 1.0 if r.get("year") == 2026 else (0.6 if r.get("year") == 2025 else 0.0)
                lev += w * ((r.get("SV", 0) or 0) + (r.get("HLD", 0) or 0))
        trust = min(4.0, lev / 10.0)
        fp -= trust
        if p["profile"]["name"] in BALANCED_PIT:
            # 평균자책·FIP·인플레이 피안타율을 같은 비중(각 12%)으로 보는 계산 (사용자 지시 2026-12-18)
            Lt = self.lg_tot
            cfip = self.lg_era - (13 * Lt["HR"] + 3 * (Lt["BB"] + Lt["HBP"]) - 2 * Lt["SO"]) / Lt["IP"]
            ipc = t.get("IP", 0.0)
            fip = reg(13 * t["HR"] + 3 * (t["BB"] + t["HBP"]) - 2 * t["SO"] + cfip * ipc, ipc, self.lg_era * 1.12, 70)
            zfip = max(-2.5, min(2.5, (self.lg_era - fip) / 0.9))
            res = 0.12 * zera + 0.12 * zfip + 0.12 * zh
            pit["STF"] = clamp(mix(50 + 10 * (0.64 * zk + res) - fp) - old)
            pit["CTL"] = clamp(mix(50 + 10 * (0.8 * zbb + 0.1 * zera + 0.1 * zfip) - fp))
            pit["CMD"] = clamp(mix(50 + 10 * (0.394 * zhr + 0.246 * zbb + res) - fp))
            pit["BRK"] = clamp(mix(50 + 10 * (0.64 * zk + res) - fp) - old * 0.7)
        else:
            pit["STF"] = clamp(mix(50 + 10 * (0.6 * zk + 0.15 * zh + 0.25 * zera) - fp) - old)
            pit["CTL"] = clamp(mix(50 + 10 * (0.8 * zbb + 0.2 * zera) - fp))
            pit["CMD"] = clamp(mix(50 + 10 * (0.4 * zhr + 0.25 * zbb + 0.1 * zh + 0.25 * zera) - fp))
            pit["BRK"] = clamp(mix(50 + 10 * (0.45 * zk + 0.3 * zh + 0.25 * zera) - fp) - old * 0.7)
        # 선발/구원: 최근 시즌 경기당 이닝
        recent = [r for r in p.get("top", []) + p.get("futures", []) if r.get("year") in (2025, 2026) and r.get("G")]
        ip = sum(r.get("IP", 0) for r in recent)
        g = sum(r.get("G", 0) for r in recent)
        ipg = ip / g if g else (5.0 if h01(p["id"], "sp") < 0.35 else 1.2)
        starter = ipg >= 3.3
        pit["STA"] = clamp((62 + (ipg - 5.3) * 7) if starter else (28 + ipg * 9) + n("sta", 3), 15, 95)
        pit["REC"] = clamp(50 + (0 if starter else min(15, g / 8)) + n("rec", 6))
        for key in ("CLU", "HLD", "PFD", "DEC"):
            pit[key] = clamp(50 + n(key.lower(), 7))
        pit["CLU"] = clamp(pit["CLU"] + 2 * trust)  # 위기관리: 승부처 기용 이력
        hand = prof.get("handed", "우투우타")
        throws = "L" if hand.startswith("좌") else "R"
        bats = "S" if "양타" in hand else ("L" if "좌타" in hand else "R")
        # 언더·사이드암: KBO 표기 "우언" 또는 실제 투구 폼 자료 (사이드 "사" 표기 포함)
        sub = "언" in hand[:2] or "사" in hand[:2] or arm_slot(prof.get("name", ""), prof.get("birth", "")) is not None
        pit["VS_L"] = clamp((56 if throws == "L" else 46 - (3 if sub else 0)) + n("vl", 3))
        pit["VS_R"] = clamp((46 if throws == "L" else 54 + (3 if sub else 0)) + n("vr", 3))
        # 구속 −8 은 원래 KBO "우언" 표기 선수에게만 (실제 투구 폼 자료로 새로 찾은 선수는 구속 추정을 바꾸지 않는다)
        velo = 142.5 + 2.2 * zk + (1.5 if not starter else 0) - (2.5 if throws == "L" else 0) - (8 if "언" in hand[:2] else 0) \
            - max(0, age_of(prof.get("birth", "")) - 33) * 0.6 + n("velo", 1.5)
        velo = round(max(125.0, min(158.0, velo)), 1)
        # 구종: 공식 기록 없음 → 유형별 가정 조합
        brk = pit["BRK"]
        pool = ["SL", "CH", "CU", "FS", "FC", "SI"] if throws == "R" else ["SL", "CH", "CU", "FC", "FS"]
        if sub:
            pool = ["SI", "SL", "CH", "CU"]
        count = 3 if starter else 2
        picks = sorted(pool, key=lambda tp: h01(p["id"], "pt", tp))[:count]
        arsenal = [{"type": "FF", "proficiency": clamp(48 + 0.4 * (pit["STF"] - 50) + n("ff", 4))}]
        for i, tp in enumerate(picks):
            arsenal.append({"type": tp, "proficiency": clamp(brk - i * 4 + n("p" + tp, 5))})
        real = real_arsenal(p["id"], pit, arsenal)
        if real:
            velo, arsenal = real
        else:
            sc = scouted_arsenal(p["org"], prof["name"], pit, arsenal, velo)
            if sc:
                velo, arsenal = sc
        team = team_arsenal(p["id"], pit, arsenal, sub)
        if team:
            arsenal = team
        quality =(pit["STF"] + pit["CTL"] + pit["BRK"]) / 3 - 50
        return pit, throws, bats, velo, arsenal, starter, quality, tbf

    # ---------------------------------------------- 공통
    def career(self, p, origin):
        prof = p["profile"]
        rows = [r for r in p.get("top", []) if not r.get("_expected")]  # 신규 외국인의 예상 기록은 등록일수에 넣지 않음
        days = 0
        for r in rows:
            g = r.get("G", 0) or 0
            days += 145 if g >= 90 else int(g * 1.6)
        career_txt = prof.get("career", "")
        age = age_of(prof.get("birth", ""))
        if origin != "domestic":
            mil = "exempt"
        elif p["org"] == "SM":
            mil = "sangmu"
        elif "상무" in career_txt or "경찰" in career_txt:
            mil = "completed"
        elif age >= 29:
            mil = "completed"
        elif age >= 26:
            mil = "completed" if h01(p["id"], "mil") < 0.55 else "pending"
        else:
            mil = "pending"
        entry = prof.get("entry", "")
        try:
            entry_year = 2000 + int(entry[:2]) if entry[:2].isdigit() else START_YEAR - 1
            if entry_year > START_YEAR:
                entry_year -= 100
        except ValueError:
            entry_year = START_YEAR - 1
        if origin != "domestic":
            path = "foreign"
        elif p["org"] == "UL":
            path = "independent"
        elif any(s.endswith("대") or "대학" in s for s in career_txt.split("-")):
            path = "college"
        else:
            path = "highschool"
        return days, mil, entry_year, path

    def quality_hint(self, p, origin, age):
        """기록이 적은 선수의 사전 추정 (가정): 계약금·연봉·나이·소속."""
        prof = p["profile"]
        if origin != "domestic":
            sal = prof.get("salary", 0) if prof.get("salaryUnit") == "달러" else 0
            if not p.get("top") and not p.get("futures"):
                # KBO 기록이 전혀 없는 2027 신규 외국인: 검증 전이라 기존 외국인 평균보다 약간 낮게 (가정)
                return -2.0 + 5.3 * min(1.0, sal / 1000000.0)
            return 4.0 + min(6.0, sal / 250000.0) if sal else 4.0
        bonus = prof.get("bonus", 0) or 0
        q = -14.0 + min(8.0, bonus / 3000.0)
        if bonus > 24000 and not p.get("top") and not p.get("futures"):
            # 기록 없는 신인의 고액 계약금 (2.4억 초과)은 상한 위로 더 반영 (사용자 지시 2026-12-18: 하현승 16억·김지우 5억)
            q += min(8.0, 3.0 * math.log2(bonus / 24000.0))
        q += ROOKIE_ADJ.get((p["org"], prof.get("name")), 0.0)
        if p["org"] == "UL":
            q -= 4.0
        if p["org"] == "SM":
            q += 3.0
        return q - max(0, 21 - age) * 0.5

    def build(self):
        self.league()
        self.pos_baselines()
        players = []
        for p in sorted(self.raw, key=lambda x: x["id"]):
            if p["id"] in RELEASED:
                continue
            prof = p["profile"]
            age = age_of(prof.get("birth", ""))
            foreign = prof.get("salaryUnit") == "달러"
            sal = prof.get("salary", 0) or 0
            origin = "domestic"
            if foreign:
                origin = "asia" if sal <= 200000 else "foreign"
            qh = self.quality_hint(p, origin, age)
            rec = {
                "id": f"kbo:p{p['id']}", "nameKo": prof["name"], "birthDate": prof.get("birth", f"{START_YEAR - 25}-01-01"),
                "heightCm": prof.get("height", 182), "weightKg": prof.get("weight", 85),
                "tendencies": {"tempo": round(0.3 + 0.4 * h01(p["id"], "tempo"), 2)},
            }
            if p["kind"] == "P":
                pit, throws, bats, velo, ars, starter, quality, sample = self.pitcher(p, qh)
                rec.update({"throws": throws, "bats": bats, "role": "pitcher", "primaryPosition": "P",
                            "positions": {"P": clamp(55 + hgauss(p["id"], "pfld") * 8)},
                            "batting": {k: clamp(22 + hgauss(p["id"], "pb", k) * 5) for k in BAT_KEYS},
                            "pitching": pit, "fastballKmh": velo, "arsenal": ars})
            else:
                bat, positions, primary, throws, bats, quality, sample = self.hitter(p, qh)
                starter = False
                rec.update({"throws": throws, "bats": bats, "role": "fielder", "primaryPosition": primary,
                            "positions": positions, "batting": bat, "pitching": None})
            days, mil, entry_year, path = self.career(p, origin)
            upside = max(0.0, (27 - age) * 2.4)
            pot = clamp(50 + quality + upside + hgauss(p["id"], "pot") * 5, 20, 95)
            rec["hidden"] = {"POT": pot, "DUR": clamp(55 + hgauss(p["id"], "dur") * 10, 20, 90),
                             "WRK": clamp(55 + hgauss(p["id"], "wrk") * 11, 20, 92),
                             "MEN": clamp(52 + hgauss(p["id"], "men") * 10, 20, 92)}
            rec["origin"] = origin
            rec["entryPath"] = path
            rec["entryYear"] = min(entry_year, START_YEAR - 1)
            num = prof.get("number", "")
            rec["career"] = {"serviceDays": days, "military": mil}
            if num.isdigit():
                rec["career"]["uniformNumber"] = int(num)
            rec["_org"] = p["org"]
            rec["_value"] = quality + (4 if p["kind"] == "P" and starter else 0)
            rec["_sample"] = sample
            rec["_starter"] = starter
            rec["_kid"] = p["id"]
            rec["_throws"] = rec["throws"]
            rec["_lastTeam"] = last_team(p)
            players.append(rec)
        return players


def last_team(p):
    rows = sorted(p.get("top", []) + p.get("futures", []), key=lambda r: r.get("year", 0))
    for r in reversed(rows):
        code = TEAM_BY_NAME.get(r.get("team", ""))
        if code:
            return code
    entry = p["profile"].get("entry", "")
    for name, code in TEAM_BY_NAME.items():
        if name in entry:
            return code
    return None


# ---------------------------------------------------------------- 구단·로스터


RAIN = {}


def stadium(key):
    global RAIN
    if not RAIN:
        RAIN = rain_table() or {"_": []}
    name, dist, height, cap, roof, tadj, foul = STADIUMS[key]
    angles = [-45 + 90 * i / (len(dist) - 1) for i in range(len(dist))]
    shape = [(a, d, height[0]) for a, d in FENCE_SHAPE[key]] if key in FENCE_SHAPE else zip(angles, dist, height)
    fence = [{"angleDeg": int(a) if a == int(a) else a, "distanceCm": round(d * 100), "heightCm": round(h * 100)} for a, d, h in shape]
    dome = roof == "dome"
    return {"id": f"kbo:stadium_{key}", "nameKo": name, "foulTerritory": foul,
            "surface": "turf" if key in ("gocheok",) else "grass", "roof": roof, "capacity": cap, "fence": fence,
            "monthlyTempC": [22.0 if dome else round(t + tadj, 1) for t in BASE_TEMP],
            "monthlyRainProb": [0.0 for _ in BASE_RAIN] if dome else RAIN.get(key, BASE_RAIN)}


def assign(players):
    teams, stadiums = [], {}
    by_org = {}
    for p in players:
        by_org.setdefault(p["_org"], []).append(p)
    used_stadiums = set()
    first_ids = {}
    league_first, fut_div = [], ([], [])
    notes = []
    for code, key, name, short, st, fname, fst, div in TEAMS:
        pool = by_org.get(code, [])
        # 외국인 정원: 일반 3명 + 아시아쿼터 1명. 2026 시즌 종료 시점 실제 보유 선수로 고정 (언론 보도 확인)
        final_f, final_a = FOREIGN_FINAL[code]
        outsiders = [p for p in pool if p["origin"] != "domestic"]
        by_name = {p["nameKo"]: p for p in outsiders}
        missing = [n for n in final_f + [final_a] if n not in by_name]
        if missing:
            raise SystemExit(f"{name}: 2026 종료 외국인 명단의 선수가 원본 데이터에 없음 {missing}")
        keep_f = [by_name[n] for n in final_f]
        for p in keep_f:
            p["origin"] = "foreign"
        by_name[final_a]["origin"] = "asia"
        cut = [p for p in outsiders if p not in keep_f and p is not by_name[final_a]]
        drop = set(id(p) for p in cut)
        for p in cut:
            if (code, p["nameKo"]) in FREE_AGENT_FOREIGN:
                # 구단 명단에는 넣지 않고 데이터에만 남긴다 → 게임 시작 때 무소속(자유계약) 선수
                p["_keep"] = True
                p["origin"] = "foreign"
                p["career"].pop("uniformNumber", None)
                p["career"]["developmental"] = False
                notes.append(f"{name}: 2027 외국인 명단 제외 → 자유계약(무소속) — {p['nameKo']}")
                continue
            notes.append(f"{name}: 2027 외국인 명단 제외(교체·방출·결별) — {p['nameKo']}")
        pool = [p for p in pool if id(p) not in drop]
        # 육성선수: 등번호 100 이상 또는 등번호 없음(국내) (가정)
        for p in pool:
            num = p["career"].get("uniformNumber")
            p["career"]["developmental"] = (p["origin"] == "domestic" and (num is None or num >= 100)
                                            and p["id"] not in ROOKIE_IDS)   # 2027 지명 신인은 소속선수
            if (code, p["nameKo"]) in DEV_FORCE:
                p["career"]["developmental"] = True
        regular = [p for p in pool if not p["career"]["developmental"]]
        # 소속선수 정원 68: 초과하면 가치가 낮은 순으로 육성 전환 (가정). 지명 신인은 정식 계약이라 남긴다
        regular.sort(key=lambda p: (p["id"] not in ROOKIE_IDS, -p["_value"]))
        for p in regular[68:]:
            p["career"]["developmental"] = True
        regular = regular[:68]
        # 1군 28명: 선발 5 + 구원 8 + 포수 2 + 야수 13
        pitchers = sorted([p for p in regular if p["role"] == "pitcher"], key=lambda p: -p["_value"])
        sp = [p for p in pitchers if p["_starter"]][:5]
        rp = [p for p in pitchers if p not in sp][:8]
        hit = sorted([p for p in regular if p["role"] == "fielder"], key=lambda p: -p["_value"])
        cs = [p for p in hit if p["primaryPosition"] == "C"][:2]
        rest = [p for p in hit if p not in cs][:13]
        first = sp + rp + cs + rest
        if code not in stadiums:
            pass
        home = HOME_2027.get(st, st)
        sid = f"kbo:stadium_{home}"
        used_stadiums.add(st)
        used_stadiums.add(home)
        used_stadiums.add(fst)
        tid = f"kbo:team_{key}"
        first_ids[code] = tid
        teams.append({"id": tid, "nameKo": name, "shortName": short, "homeStadium": sid, "level": "first",
                      "manager": manager(key), "roster": [p["id"] for p in first]})
        futures = [p for p in pool if p not in first]
        fid = f"kbo:team_{key}_futures"
        teams.append({"id": fid, "nameKo": fname, "shortName": short + "F", "homeStadium": f"kbo:stadium_{fst}",
                      "level": "futures", "parent": tid, "manager": manager(key + "_f", futures=True),
                      "roster": [p["id"] for p in futures]})
        league_first.append(tid)
        fut_div[div].append(fid)
        for p in pool:
            p["_keep"] = True
    # 상무: 원소속 구단은 최근 기록의 구단 (없으면 제외). 2026 시즌을 상무에서 뛴 선수 = 2025-12 입대 기수
    military = []
    for p in by_org.get("SM", []):
        org = SANGMU_ORG_FIX.get(p["nameKo"], p["_lastTeam"])
        if not org:
            notes.append(f"상무: 원소속 구단 미상으로 제외 — {p['nameKo']}")
            continue
        if (p["_lastTeam"], p["nameKo"]) in SANGMU_2026_APR:
            enlist, discharge = f"{START_YEAR - 1}-04-27", f"{START_YEAR}-10-26"
        else:
            enlist, discharge = f"{START_YEAR - 2}-12-15", f"{START_YEAR}-06-14"
        p["career"].update({"military": "sangmu", "enlistDate": enlist,
                            "dischargeDate": discharge, "org": first_ids[org]})
        p["_keep"] = True
        military.append(p["id"])
    # 2026-12-07 입대 기수: 구단 명단에서 상무로 옮긴다
    team_of = {t["id"]: t for t in teams}
    for code, name, hand in SANGMU_2026_DEC:
        cands = [p for p in by_org.get(code, []) if p["nameKo"] == name and p.get("_keep")
                 and (hand is None or p["_throws"] == ("L" if hand == "좌" else "R"))]
        if len(cands) != 1:
            notes.append(f"상무 2026-12 입대자 확인 실패 ({len(cands)}명): {code} {name}")
            continue
        p = cands[0]
        for t in teams:
            if p["id"] in t["roster"]:
                t["roster"].remove(p["id"])
        p["career"].update({"military": "sangmu", "enlistDate": f"{START_YEAR - 1}-12-07",
                            "dischargeDate": f"{START_YEAR + 1}-06-06", "org": first_ids[code],
                            "developmental": False})
        military.append(p["id"])
    teams.append({"id": "kbo:team_sangmu", "nameKo": "상무 피닉스", "shortName": "상무", "homeStadium": "kbo:stadium_mungyeong",
                  "level": "military", "manager": manager("sangmu", futures=True), "roster": military})
    used_stadiums.add("mungyeong")
    fut_div[0].insert(0, "kbo:team_sangmu")
    # 울산 웨일즈 (독립 구단, 퓨처스 남부)
    ul = by_org.get("UL", [])
    ul_f = sorted([p for p in ul if p["origin"] != "domestic"], key=lambda p: -p["_value"])
    for p in ul_f[3:]:
        notes.append(f"울산: 2027 외국인 명단 제외(교체·방출·결별) — {p['nameKo']}")
        ul.remove(p)
    for k, p in enumerate(ul):
        p["_keep"] = True
        if p["origin"] == "asia":
            p["origin"] = "foreign"
        p["career"].setdefault("uniformNumber", 90 + k % 9)
    teams.append({"id": "kbo:team_ulsan", "nameKo": "울산 웨일즈", "shortName": "울산", "homeStadium": "kbo:stadium_ulsan",
                  "level": "independent", "manager": manager("ulsan", futures=True), "roster": [p["id"] for p in ul]})
    used_stadiums.add("ulsan")
    fut_div[1].insert(0, "kbo:team_ulsan")
    # 등번호 없는 선수에게 빈 번호 (구단 안에서 겹치지 않게)
    for t in teams:
        if t["level"] in ("futures", "military"):
            continue
    stads = [stadium(k) for k in STADIUMS if k in used_stadiums]
    return teams, stads, league_first, fut_div, notes


def manager(key, futures=False):
    return {"aggression": round(0.35 + 0.3 * h01(key, "agg"), 2), "buntTendency": round(0.35 + 0.3 * h01(key, "bunt"), 2),
            "quickHook": round(0.35 + 0.3 * h01(key, "hook"), 2),
            "starterPitchLimit": (88 + int(12 * h01(key, "lim"))) if futures else (95 + int(15 * h01(key, "lim")))}


def fix_numbers(players, teams):
    by_id = {p["id"]: p for p in players}
    groups = {}
    for t in teams:
        org = t.get("parent", t["id"])
        if t["level"] == "military":
            continue
        groups.setdefault(org, []).extend(t["roster"])
    for org, ids in groups.items():
        used = set()
        for i in ids:
            n = by_id[i]["career"].get("uniformNumber")
            if n is not None and n not in used:
                used.add(n)
            else:
                by_id[i]["career"].pop("uniformNumber", None)
        free = [n for n in range(1, 130) if n not in used]
        for i in ids:
            if "uniformNumber" not in by_id[i]["career"]:
                by_id[i]["career"]["uniformNumber"] = free.pop(0)


def leagues_json(first, div):
    src = json.loads((SRC / "leagues.json").read_text(encoding="utf-8"))
    lf, lu = src["leagues"]
    lf["id"], lf["nameKo"], lf["teams"] = "kbo:league_kbo", "KBO 리그", first
    lu["id"], lu["nameKo"] = "kbo:league_futures", "KBO 퓨처스리그"
    lu["teams"] = div[0] + div[1]
    lu["divisions"] = [{"nameKo": "북부리그", "teams": div[0]}, {"nameKo": "남부리그", "teams": div[1]}]
    return src


def adjust_2026(players):
    """2026 수상 가산, 스토브리그 이적, 아시안게임 병역 혜택."""
    found = set()
    for p in players:
        key = (p["_org"], p["nameKo"])
        p["_award"] = False
        if key in AWARDS:
            found.add(key)
            total = 0
            for keys, pts in AWARDS[key]:
                for k in keys:
                    grp = "pitching" if k in PIT_KEYS and p["pitching"] else "batting"
                    if k in p[grp]:
                        p[grp][k] = clamp(p[grp][k] + pts)
                        total += pts
                if keys is FLD and p["role"] == "fielder":
                    pos = p["primaryPosition"]
                    p["positions"][pos] = clamp(p["positions"][pos] + pts, 30, 95)
            p["_value"] += 2 + total / 8.0
            p["_award"] = True
        if key in SANGMU_2026_NOV_OUT:
            p["_org"] = p["_lastTeam"] = SANGMU_2026_NOV_OUT[key]
            p["career"]["military"] = "completed"
            key = (p["_org"], p["nameKo"])
        adj = TEAM_ADJ.get(p["_org"], 0)
        if adj:
            for k in (["CON_L", "CON_R", "POW_L", "POW_R", "EYE", "DIS"] if p["role"] == "fielder" else PITCH):
                grp = "batting" if p["role"] == "fielder" else "pitching"
                p[grp][k] = clamp(p[grp][k] + adj)
            p["_value"] += adj
        if key in FA_MOVES:
            p["_org"] = FA_MOVES[key]
            p["_lastTeam"] = FA_MOVES[key]
        if p["id"] in ID_MOVES:
            p["_org"] = p["_lastTeam"] = ID_MOVES[p["id"]]
        if p["id"] in NEW_DOMESTIC_MIL:
            p["career"]["military"] = NEW_DOMESTIC_MIL[p["id"]]
        if p["id"] in DEV_MIL:
            p["career"]["military"] = "completed"
        if key in MULTI_POS and p["role"] == "fielder":
            main = p["positions"][p["primaryPosition"]]
            for pos, gap in MULTI_POS[key].items():
                p["positions"][pos] = max(p["positions"].get(pos, 0), main - gap)
        for pos in DROP_POS.get(key, []):
            p["positions"].pop(pos, None)
        if key in SWAP_POS:
            a, c = SWAP_POS[key]
            p["positions"][a], p["positions"][c] = p["positions"][c], p["positions"][a]
        for a, dv in BAT_ADJ.get(key, {}).items():
            p["batting"][a] = max(20, min(99, p["batting"][a] + dv))
        if key in PIT_ADJ and p.get("pitching"):
            adj = PIT_ADJ[key] if isinstance(PIT_ADJ[key], dict) else dict.fromkeys(("STF", "CTL", "BRK", "CMD"), PIT_ADJ[key])
            for a, dv in adj.items():
                p["pitching"][a] = max(20, min(99, p["pitching"][a] + dv))
        if key in PRIMARY_POS and p["role"] == "fielder":
            p["primaryPosition"] = PRIMARY_POS[key]
        if p["nameKo"] in AG_EXEMPT and p["origin"] == "domestic" and p["_org"] != "SM":
            p["career"]["military"] = "exempt"
    for key in AWARDS:
        if key not in found:
            print(f"  수상자 명단에 없음(미등록): {key[0]} {key[1]}")


# 외국인 시장 후보 (docs/30, tools/datapack/foreign_pool.py). 무소속으로 넣고 1군 OVR 순위 구간에서는 빠진다.
MARKET_POOL = ROOT / "data" / "raw" / "kbo_foreign" / "pool_2027.json"
MARKET_ID0 = 1100000
MARKET_POS = {"P": "투수", "C": "포수", "1B": "1루수", "2B": "2루수", "3B": "3루수", "SS": "유격수",
              "LF": "외야수", "CF": "외야수", "RF": "외야수", "OF": "외야수", "DH": "지명타자",
              "IF": "2루수"}  # ABL 은 내야수(IF)로만 적힌 선수가 있다: 2루수로 본다
# 후보의 사전 추정에 쓰는 가상 연봉 (가정: 실제 요구액을 모르므로 신규 외국인 상한의 절반)
MARKET_PRIOR_USD = 500000


def market_pool_records(MARKET_TAKEN_NAMES):
    if not MARKET_POOL.exists():
        return []
    data = json.loads(MARKET_POOL.read_text(encoding="utf-8"))
    names_path = MARKET_POOL.with_name("pool_names_ko.json")
    full = json.loads(names_path.read_text(encoding="utf-8")) if names_path.exists() else {}
    # KBO 보도 관례: 외국인은 성으로 부른다. 같은 성이 후보·기존 선수와 겹치면 이름 전체를 쓴다.
    # 일본 선수 이름은 "성 이름" 순서라 첫 낱말이 성, 대만 선수는 이름 전체(왕옌청)를 쓴다.
    def surname(c, fn):
        t = [x for x in fn.split(" ") if x not in ("주니어", "3세")]
        if c.get("country") == "Japan":
            return t[0]
        if c.get("country") == "Taiwan":
            return fn
        return t[-1]

    def key_of(c):
        return f"npb:{c['npbId']}" if c.get("npbId") else str(c.get("mlbId"))
    taken = collections.Counter(surname(c, full.get(key_of(c), c["eng"])) for c in data["pool"])
    names = {}
    for c in data["pool"]:
        key = key_of(c)
        fn = full.get(key, c["eng"])
        last = surname(c, fn)
        names[key] = last if taken[last] == 1 and last not in MARKET_TAKEN_NAMES else fn
    out = []
    for i, c in enumerate(data["pool"]):
        key = key_of(c)
        pr = {"pred": c["pred"]}
        asia = c["region"] == "asia"
        hand = ("좌투" if c.get("throws") == "L" else "우투") + {"L": "좌타", "S": "양타"}.get(c.get("bats"), "우타")
        pos = "투수" if c["kind"] == "P" else MARKET_POS.get(c.get("pos"), "외야수")
        out.append({"id": MARKET_ID0 + i, "org": "MARKET", "kind": c["kind"],
                    "top": [expected_line(pr, c["kind"], c["kind"] == "P" and not c.get("starter"), "")],
                    "futures": [], "_market": c,
                    "profile": {"name": names.get(key, c["eng"]), "birth": c["birth"], "position": pos, "handed": hand,
                                "height": c.get("height") or 185, "weight": c.get("weight") or 90,
                                "salary": 200000 if asia else MARKET_PRIOR_USD, "salaryUnit": "달러",
                                "entry": "시장 후보", "career": c.get("team2026", "")}})
    return out


def keep_market(players, market, notes):
    by_id = {f"kbo:p{r['id']}": r["_market"] for r in market}
    n = 0
    for p in players:
        c = by_id.get(p["id"])
        if c is None:
            continue
        p["_keep"] = True
        p["origin"] = "asia" if c["region"] == "asia" else "foreign"
        p["entryPath"] = "foreign"
        p["career"].pop("uniformNumber", None)
        p["career"]["developmental"] = False
        p["career"]["serviceDays"] = 0
        p["market"] = {"region": c["region"], "nameEn": c["eng"], "country": c.get("country"),
                       "league": c.get("league2026"), "team": c.get("team2026"), "line": c.get("line2026"),
                       "starter": c.get("starter", False)}
        n += 1
    notes.append(f"외국인 시장 후보 {n}명 (무소속, docs/30)")


def expected_line(pr, kind, asia_reliever, team):
    """환산된 KBO 예상 비율 → 빌더가 읽는 KBO 1시즌 기록 형식 (가상 표본: 타자 400타석, 선발 550타자, 구원 250타자)."""
    p = pr["pred"]
    if kind == "H":
        pa = 400.0
        so, bb, hr = p["k"] * pa, p["bb"] * pa * 0.9, p["hr"] * pa
        hbp = p["bb"] * pa * 0.1
        ab = pa - bb - hbp - 4
        h = hr + p["babip"] * (ab - so - hr)
        x = max(0.0, p["iso"] * ab - 3 * hr)
        b3 = 0.03 * x
        b2 = x - 2 * b3
        return {"year": 2026, "team": team, "G": 100, "PA": pa, "AB": ab, "H": h, "2B": b2, "3B": b3, "HR": hr,
                "BB": bb, "HBP": hbp, "SO": so, "SB": 5, "CS": 2, "GDP": 8, "R": 0, "RBI": 0, "TB": 0, "E": 0,
                "_expected": True}
    starter = not asia_reliever  # KBO 외국인 투수는 거의 선발 (아시아쿼터 소프는 구원 가정)
    tbf = 550.0 if starter else 250.0
    so, bbh, hr = p["k"] * tbf, p["bb"] * tbf, p["hr"] * tbf
    bb, hbp = bbh * 0.9, bbh * 0.1
    h = hr + p["h"] * (tbf - so - bbh - hr)
    ip = (tbf - h - bbh) / 3.0
    g = ip / 5.6 if starter else ip / 1.0
    return {"year": 2026, "team": team, "G": g, "GS": g if starter else 0, "TBF": tbf, "IP": ip, "H": h, "HR": hr,
            "BB": bb, "HBP": hbp, "SO": so, "ER": p["era"] * ip / 9.0, "R": p["era"] * ip / 9.0 * 1.08,
            "W": 0, "L": 0, "SV": 0, "HLD": 0, "_expected": True}


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    raw = json.loads((RAW / "players.json").read_text(encoding="utf-8"))
    # 신규 외국인: 미국 기록을 과거 외국인 평균 환산 비율로 바꾼 예상 KBO 1시즌 기록 (tools/datapack/foreign_translate.py)
    tr_path = ROOT / "data" / "raw" / "kbo_foreign" / "translation.json"
    preds = json.loads(tr_path.read_text(encoding="utf-8"))["new"] if tr_path.exists() else {}
    team_str = {}
    for r in raw:
        for t in r.get("top", []):
            if t.get("year") == 2026 and r["org"] not in team_str:
                team_str[r["org"]] = t["team"]
    for i, (org, name, kind, birth, hand, pos, ht, wt, sal) in enumerate(NEW_SIGNINGS):
        # 하인즈: 환산값(OVR 62) 대신 계약 총액 추정 OVR 유지 (2026-12-15 사용자 지시)
        pr = {} if name in TRANSLATE_EXCLUDE else preds.get(name, {})
        top = []
        if pr.get("pred") and all(v is not None for v in pr["pred"].values()):
            top = [expected_line(pr, kind, org in ("KT",) and sal <= 200000, team_str.get(org, ""))]
            if pr.get("birth"):
                birth = pr["birth"]
            if pr.get("throws"):
                hand = ("좌투" if pr["throws"] == "L" else "우투") + {"L": "좌타", "S": "양타"}.get(pr.get("bats"), "우타")
        raw.append({"id": 990001 + i, "org": org, "kind": kind, "top": top, "futures": [],
                    "profile": {"name": name, "birth": birth, "position": pos, "handed": hand, "height": ht,
                                "weight": wt, "salary": sal, "salaryUnit": "달러", "entry": "27신규",
                                "career": "2027 신규 외국인"}})
    for (nid, org, name, kind, birth, hand, pos, ht, wt, bonus, draft, car, _mil) in NEW_DOMESTIC:
        raw.append({"id": nid, "org": org, "kind": kind, "top": [], "futures": [],
                    "profile": {"name": name, "birth": birth, "position": pos, "handed": hand, "height": ht,
                                "weight": wt, "bonus": bonus, "salary": 3000, "salaryUnit": "만원",
                                "entry": draft, "draft": draft, "career": car}})
    raw.extend(draft_2027_records())
    raw.extend(dev_2027_records())
    market = market_pool_records({r["profile"]["name"] for r in raw})
    raw.extend(market)
    for r in raw:
        mv = DRAFT_EXISTING.get(r["profile"]["name"])
        if mv and r["org"] == mv[0]:
            r["org"] = mv[1]
            # 최지만: KBO 기록이 없어 미국(MLB·트리플A) 기록 환산값을 KBO 예상 1시즌으로 쓴다 (사용자 지시 2026-12-18)
            pr = preds.get(r["profile"]["name"], {})
            if not r.get("top") and pr.get("pred") and all(v is not None for v in pr["pred"].values()):
                r["top"] = [expected_line(pr, r["kind"], False, team_str.get(mv[1], ""))]
    defense = json.loads((RAW / "defense.json").read_text(encoding="utf-8"))
    b = Builder(raw, defense)
    players = b.build()
    adjust_2026(players)
    teams, stads, first, div, notes = assign(players)
    keep_market(players, market, notes)
    players = [p for p in players if p.get("_keep")]
    fix_numbers(players, teams)
    # 리그 평균 맞추기: 1군 등록 선수 핵심 능력치 평균을 50 으로 (가정: 50 = 1군 평균)
    first_ids = set(i for t in teams if t["level"] == "first" for i in t["roster"])
    for role, keys, group in (("fielder", ["CON_L", "CON_R", "POW_L", "POW_R", "EYE", "DIS"], "batting"),
                              ("pitcher", ["STF", "CTL", "CMD", "BRK"], "pitching")):
        for k in keys:
            vals = [p[group][k] for p in players if p["role"] == role and p["id"] in first_ids]
            shift = 50 - sum(vals) / len(vals)
            for p in players:
                if p["role"] == role:
                    p[group][k] = clamp(p[group][k] + shift)
    for p in players:
        for k in [k for k in p if k.startswith("_")]:
            del p[k]
    OUT.mkdir(parents=True, exist_ok=True)
    for name in ("rulesets.json", "definitions.json", "calibration.json", "career_params.json", "injuries.json",
                 "stats_params.json", "generators.json"):
        if name in ("calibration.json", "career_params.json") and (OUT / name).exists():
            continue  # 이 팩에 맞춰 보정한 값 유지 (경기 보정: tune.py, 생애 분포 보정: 15 §21)
        shutil.copyfile(SRC / name, OUT / name)
    def dump(name, obj):
        with (OUT / name).open("w", encoding="utf-8", newline="\n") as f:
            json.dump(obj, f, ensure_ascii=False, indent=1)
            f.write("\n")
    dump("players.json", {"players": players})
    dump("teams.json", {"teams": teams})
    dump("stadiums.json", {"stadiums": stads})
    dump("leagues.json", leagues_json(first, div))
    dump("manifest.json", {"packId": "kbo", "name": "KBO 리그 2026 (실제 구단·선수, 개인 용도)", "version": "1.0.0",
                           "schemaVersion": 1, "license": "personal-use", "startYear": START_YEAR,
                           "source": "KBO 공식 사이트 기록 (2026-12-15 수집)"})
    (OUT / "BUILD_NOTES.txt").write_text("\n".join(notes) + "\n", encoding="utf-8")
    print(f"생성: 선수 {len(players)}명, 구단 {len(teams)}개, 구장 {len(stads)}개")
    for n in notes:
        print(" ", n)


if __name__ == "__main__":
    main()

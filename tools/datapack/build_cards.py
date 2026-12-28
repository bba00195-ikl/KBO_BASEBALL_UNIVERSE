"""다이아몬드 클럽 카드 목록 만들기 (docs/31).

입력
  data/packs/kbo_2026/players.json, teams.json   현역 선수 능력치 (시즌 모드 팩)
  data/raw/kbo_2026/players.json, draft_2027.txt  2026 출전 기록, 2027 신인 라운드
  data/raw/kbo_2026/defense.json                  2026 수비 기록 (능력치 계산 기준용)
  data/raw/kbo_history/html/all_bat_*, all_pit_*  1982~2026 시즌 기록 (레전드 카드)
  data/records/kbo_team_ids.json                  team_id / org_team_id
출력
  data/packs/kbo_2026/cards/series.json            시리즈 목록
  data/packs/kbo_2026/cards/<시리즈>/cards.json    시리즈별 카드

카드 id: kbo:card:<시리즈>:<선수 id 의 p 번호>   예) kbo:card:live27:p76290
시리즈: live27 (라이브 2027, 576장), captain (CAPTAIN, 20장), collection (컬렉션 보상, 13장),
        original82 (원년 1982, 14장), newuniform27 (새 유니폼, 28장) — 두 시리즈는 시즌 1 보상 (docs/31 §17)
시즌 1 보상 길·프로그램·컬렉션·Chase 팩 목록: data/packs/kbo_2026/cards/season1.json

OVR: 게임 코어(core/src/universe/world.cpp)와 같은 방식. 종합 가치(CompositeValue)를
프로 구단 소속선수(1군+퓨처스, 육성 제외) 모집단 순위표로 바꾼다.
라이브 카드 OVR 은 그 결과 그대로, 레전드 카드는 정해 둔 OVR(docs/31 §7.1·§7.2)에 맞도록
대표 시즌 기록으로 만든 능력치를 한꺼번에 올리거나 내린다.
"""
from __future__ import annotations

import json
import math
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_kbo_pack as bk  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "data" / "packs" / "kbo_2026"
RAW = ROOT / "data" / "raw" / "kbo_2026"
HIST = ROOT / "data" / "raw" / "kbo_history" / "html"
TEAM_IDS = ROOT / "data" / "records" / "kbo_team_ids.json"
TEAM_COLORS = ROOT / "data" / "records" / "kbo_team_colors.json"  # 구단·연도별 유니폼 색
OUT = PACK / "cards"  # cards/series.json + cards/<시리즈>/cards.json

SERIES = [
    {"id": "live27", "nameKo": "라이브 2027", "kind": "live"},
    {"id": "captain", "nameKo": "CAPTAIN", "kind": "legend"},
    {"id": "collection", "nameKo": "컬렉션 보상", "kind": "legend"},
    # 시즌 1 주제 시리즈 (2026-12-20 사용자 결정, docs/31 §17). 더쇼 26 의 WBC / New Threads 자리
    {"id": "original82", "nameKo": "원년 1982", "kind": "legend", "season": 1, "release": "출시일"},
    {"id": "newuniform27", "nameKo": "새 유니폼", "kind": "special", "season": 1, "release": "2주차 (개막 직전)"},
    # 더쇼 26 시리즈 대응 레전드 시리즈 (2026-12-25 사용자 결정, 메모: 더쇼 Rookie·Breakout·All-Star·Veteran·Contributor·
    # 2nd Half Heroes·Postseason·Last Ride·Awards·Cornerstone). 받는 곳은 아직 정하지 않았다.
    {"id": "rookie", "nameKo": "루키", "kind": "legend"},
    {"id": "breakout", "nameKo": "브레이크스루", "kind": "legend"},
    {"id": "allstar", "nameKo": "올스타", "kind": "legend"},
    {"id": "veteran", "nameKo": "베테랑", "kind": "legend"},
    {"id": "franchise", "nameKo": "프랜차이즈", "kind": "legend"},
    {"id": "halfhero", "nameKo": "후반기 영웅", "kind": "legend"},
    {"id": "postseason", "nameKo": "포스트시즌", "kind": "legend"},
    {"id": "lastdance", "nameKo": "라스트 댄스", "kind": "legend"},
    {"id": "awards", "nameKo": "어워드", "kind": "legend"},
    {"id": "foundation", "nameKo": "파운데이션", "kind": "legend"},
    # 시즌 중 시리즈 (2026-12-28 사용자 확정). 더쇼 26 의 TOPPS NOW / Spotlight 자리. 자기 팩과 이적시장에서 얻는다
    {"id": "weekly27", "nameKo": "주간 명장면", "kind": "special", "season": 1, "release": "2027년 3월"},
    {"id": "spotlight27", "nameKo": "스포트라이트", "kind": "special", "season": 1, "release": "2027년 3월"},
]

TIERS = [(95, "legendary", "레전더리"), (85, "epic", "에픽"), (75, "rare", "레어"),
         (65, "special", "스페셜"), (55, "normal", "노말"), (0, "base", "베이스")]

# 레전드 카드 (docs/31). (시리즈, 묶음, 이름, 대표 시즌, 기록상 팀명, 포지션, 투타, 고정 OVR)
# 투타는 KBO 기록 페이지에 없어서 직접 적었다 (확인 필요 표시는 BUILD 출력에 남긴다).
LEGENDS = [
    ("captain", "kbo:team_kia", "김원섭", 2012, "KIA", "중견수", "우투좌타", 86),
    ("captain", "kbo:team_kia", "이대진", 1996, "해태", "투수", "우투우타", 85),
    ("captain", "kbo:team_samsung", "진갑용", 2004, "삼성", "포수", "우투우타", 85),
    ("captain", "kbo:team_samsung", "김시진", 1985, "삼성", "투수", "우투우타", 89),
    ("captain", "kbo:team_lotte", "조성환", 2008, "롯데", "2루수", "우투우타", 88),
    ("captain", "kbo:team_lotte", "주형광", 1999, "롯데", "투수", "좌투좌타", 86),
    ("captain", "kbo:team_doosan", "김동주", 2007, "두산", "3루수", "우투우타", 89),
    ("captain", "kbo:team_doosan", "김상진", 1995, "OB", "투수", "우투우타", 89),
    ("captain", "kbo:team_lg", "김재현", 1994, "LG", "좌익수", "좌투좌타", 87),
    ("captain", "kbo:team_lg", "하기룡", 1982, "MBC", "투수", "우투우타", 87),
    ("captain", "kbo:team_hanwha", "신경현", 2008, "한화", "포수", "우투우타", 85),
    ("captain", "kbo:team_hanwha", "한용덕", 1991, "빙그레", "투수", "우투우타", 88),
    ("captain", "kbo:team_ssg", "김기태", 1997, "쌍방울", "1루수", "좌투좌타", 89),
    ("captain", "kbo:team_ssg", "채병용", 2008, "SK", "투수", "우투우타", 86),
    ("captain", "kbo:team_kiwoom", "양승관", 1983, "삼미", "좌익수", "좌투좌타", 86),
    ("captain", "kbo:team_kiwoom", "박정현", 1989, "태평양", "투수", "우언우타", 87),  # 언더핸드 (나무위키 분류)
    ("captain", "kbo:team_nc", "모창민", 2019, "NC", "1루수", "우투우타", 85),
    ("captain", "kbo:team_nc", "원종현", 2016, "NC", "투수", "우사우타", 85),  # 사이드암 (나무위키 분류)
    ("captain", "kbo:team_kt", "유한준", 2018, "KT", "우익수", "우투우타", 86),
    ("captain", "kbo:team_kt", "피어밴드", 2017, "KT", "투수", "좌투좌타", 85),
    ("collection", "kbo:team_kia", "김성한", 1988, "해태", "1루수", "우투우타", 94),
    ("collection", "kbo:team_lg", "서용빈", 1994, "LG", "1루수", "좌투좌타", 92),
    ("collection", "kbo:team_hanwha", "강석천", 1990, "빙그레", "3루수", "우투우타", 92),
    ("collection", "kbo:team_kiwoom", "김수경", 2000, "현대", "투수", "우투우타", 93),   # 2000 올스타 시즌 (2026-12-20)
    ("collection", "kbo:team_nc", "해커", 2015, "NC", "투수", "우투우타", 94),
    ("collection", "kbo:team_samsung", "김한수", 1999, "삼성", "3루수", "우투우타", 93),
    ("collection", "kbo:team_lotte", "전준호", 1995, "롯데", "중견수", "좌투좌타", 92),
    ("collection", "kbo:team_doosan", "장호연", 1986, "OB", "투수", "우투우타", 93),
    ("collection", "kbo:team_ssg", "조규제", 1991, "쌍방울", "투수", "좌투좌타", 93),
    ("collection", "kbo:team_kt", "박경수", 2016, "KT", "2루수", "우투우타", 93),
    ("collection", "dream", "박경완", 2004, "SK", "포수", "우투우타", 96),
    ("collection", "nanum", "송진우", 2002, "한화", "투수", "좌투좌타", 96),
    ("collection", "all", "이승엽", 2003, "삼성", "1루수", "좌투좌타", 99),
]
# 더쇼 대응 레전드 시리즈 39장 (2026-12-25 사용자와 정함). (시리즈, 이름, 대표 시즌, 기록상 팀명, 포지션, 투타, 고정 OVR)
# 포지션·투타는 직접 적었다. 김동기 포수·김상호 외야 우투우타는 Baseball-Reference, 나머지는 알려진 값 (확인 필요)
THEME_LEGENDS = [
    ("rookie", "김동기", 1987, "청보", "포수", "우투우타", 88),
    ("rookie", "양준혁", 1993, "삼성", "좌익수", "우투좌타", 88),
    ("rookie", "염종석", 1992, "롯데", "투수", "우투우타", 88),
    ("rookie", "허인서", 2026, "한화", "포수", "우투우타", 84),
    ("breakout", "우즈", 1998, "OB", "1루수", "우투우타", 91),
    ("breakout", "장종훈", 1991, "빙그레", "유격수", "우투우타", 91),
    ("breakout", "배영수", 2004, "삼성", "투수", "우투우타", 90),
    ("breakout", "김상현", 2009, "KIA", "3루수", "우투우타", 89),
    ("breakout", "김현욱", 1997, "쌍방울", "투수", "우사우타", 88),
    ("allstar", "윤석민", 2011, "KIA", "투수", "우투우타", 92),
    ("allstar", "장명부", 1983, "삼미", "투수", "우투우타", 91),
    ("allstar", "로하스", 2020, "KT", "좌익수", "우투양타", 90),
    ("allstar", "김용수", 1994, "LG", "투수", "우투우타", 89),
    ("allstar", "박한이", 2003, "삼성", "중견수", "좌투좌타", 88),
    ("allstar", "이정훈", 1991, "빙그레", "중견수", "좌투좌타", 88),
    ("allstar", "정근우", 2009, "SK", "2루수", "우투우타", 88),
    ("allstar", "박명환", 2004, "두산", "투수", "우투우타", 88),
    ("allstar", "김재박", 1985, "MBC", "유격수", "우투우타", 87),
    ("veteran", "박용택", 2018, "LG", "좌익수", "우투좌타", 88),  # 사용자 확정 2026-12-25: 지명타자는 이호준 한 명
    ("veteran", "이호준", 2013, "NC", "지명타자", "우투우타", 87),
    ("veteran", "이진영", 2016, "KT", "우익수", "좌투좌타", 87),
    ("franchise", "장효조", 1987, "삼성", "좌익수", "좌투좌타", 92),
    ("franchise", "니퍼트", 2016, "두산", "투수", "우투우타", 92),
    ("franchise", "이병규", 1999, "LG", "중견수", "좌투좌타", 92),
    ("franchise", "김태균", 2008, "한화", "1루수", "우투우타", 91),
    ("franchise", "정민태", 1999, "현대", "투수", "우투우타", 91),
    ("franchise", "호세", 1999, "롯데", "우익수", "우투양타", 91),
    ("franchise", "나지완", 2009, "KIA", "좌익수", "우투우타", 89),
    ("halfhero", "심정수", 2007, "삼성", "우익수", "우투우타", 91),
    ("halfhero", "김상호", 1995, "OB", "좌익수", "우투우타", 89),
    ("halfhero", "박정권", 2009, "SK", "1루수", "좌투좌타", 88),
    ("halfhero", "쿠에바스", 2021, "KT", "투수", "우투우타", 87),
    ("halfhero", "손민한", 2015, "NC", "투수", "우투우타", 86),
    ("postseason", "최동원", 1984, "롯데", "투수", "우투우타", 94),
    ("postseason", "정명원", 1996, "현대", "투수", "우투우타", 90),
    ("postseason", "김정수", 1986, "해태", "투수", "좌투좌타", 89),
    ("lastdance", "이대호", 2022, "롯데", "1루수", "우투우타", 90),
    ("awards", "테임즈", 2015, "NC", "1루수", "좌투좌타", 93),
    ("foundation", "김강민", 2010, "SK", "중견수", "우투우타", 88),
]
COLLECTION_NAME = {"dream": "드림 리그", "nanum": "나눔 리그", "all": "전체"}
# 컬렉션 보상 카드가 보여 줄 레전드 시리즈 (2026-12-20 사용자 결정). 얻는 방법은 컬렉션, 카드 이름·모양은 이 시리즈.
# 컬렉션 카드는 OVR 92~99 고정 + 대표 시즌 한 해 기록 (프라임 3~5년 평균, 마일스톤 통산 99 규칙의 예외)
# 표시 이름: 전성기→프라임, 커리어→마일스톤, 대기록→레코드 (2026-12-20 사용자 결정)
CARD_SERIES = {"record": "레코드", "awards": "어워드", "retired": "영구결번", "prime": "프라임",
               "franchise": "프랜차이즈", "milestone": "마일스톤", "allstar": "올스타"}
COLLECTION_SERIES = {"이승엽": "record", "박경완": "awards", "송진우": "retired",
                     "김성한": "prime", "해커": "prime", "김한수": "prime",
                     "장호연": "franchise", "강석천": "franchise", "박경수": "franchise",
                     "전준호": "milestone", "김수경": "allstar", "조규제": "allstar", "서용빈": "allstar"}

# 레전드 투수 구종 (2026-12-19 사용자 결정): (구종, 시속 km/h, 능력치, 무브먼트 배율, 주무기)
# 주무기 변화구는 능력치를 올리고 무브먼트(1.00 = 보통)를 키웠다. 직구 계열 구속은 레전드에 맞게 올렸다.
# 김시진·김상진·하기룡·박정현은 구종 자료가 적어 알려진 주무기 기준 (확인 필요).
LEGEND_ARSENAL = {
    "이대진": [("FF", 152, 82, 1.0, True), ("SL", 134, 84, 1.15, True), ("CU", 120, 70, 1.0, False), ("CH", 128, 58, 1.0, False)],
    "김시진": [("FF", 150, 84, 1.0, True), ("CU", 120, 88, 1.20, True), ("SL", 131, 72, 1.0, False)],
    "주형광": [("FF", 149, 82, 1.0, True), ("SL", 131, 84, 1.15, True), ("CH", 126, 62, 1.0, False), ("TC", 117, 70, 1.0, False)],  # 2026-12-24 사용자: 포심·슬라이더·체인지업·12-6 커브
    "김상진": [("FF", 150, 84, 1.0, True), ("SL", 133, 86, 1.15, True), ("FO", 129, 78, 1.10, False), ("CU", 119, 66, 1.0, False)],
    "하기룡": [("FF", 147, 80, 1.0, True), ("CU", 118, 86, 1.15, True), ("SL", 128, 70, 1.0, False)],
    "한용덕": [("FF", 147, 80, 1.0, False), ("CU", 119, 88, 1.20, True), ("SL", 130, 78, 1.0, False), ("CH", 127, 66, 1.0, False)],
    "채병용": [("FF", 147, 78, 1.0, False), ("SL", 131, 85, 1.10, True), ("CU", 118, 72, 1.0, False), ("CH", 128, 70, 1.0, False),
              ("FT", 144, 68, 1.0, False)],
    "박정현": [("FF", 143, 76, 1.0, False), ("SI", 139, 88, 1.20, True), ("SL", 124, 84, 1.15, True), ("CU", 112, 64, 1.0, False)],
    "원종현": [("FF", 151, 84, 1.0, True), ("SL", 132, 84, 1.20, True), ("FO", 128, 66, 1.0, False)],
    "피어밴드": [("FF", 143, 70, 1.0, False), ("KN", 112, 88, 1.25, True), ("CH", 127, 72, 1.0, False), ("CU", 116, 64, 1.0, False)],
    "김수경": [("FF", 151, 86, 1.0, False), ("SL", 133, 96, 1.25, True), ("CU", 119, 76, 1.0, False), ("CH", 128, 64, 1.0, False)],
    "해커": [("FF", 148, 84, 1.0, False), ("FC", 137, 95, 1.15, True), ("FT", 146, 89, 1.15, False), ("SL", 130, 82, 1.0, False),
           ("CH", 130, 80, 1.0, False)],
    "장호연": [("FF", 142, 80, 1.0, False), ("SI", 140, 97, 1.25, True), ("SL", 126, 84, 1.0, False), ("CU", 113, 78, 1.0, False),
            ("CH", 124, 74, 1.0, False)],
    "조규제": [("FF", 152, 92, 1.0, True), ("SL", 133, 95, 1.20, True), ("CU", 118, 70, 1.0, False)],
    # 원년 1982 투수. 박철순: 직구·제구가 주무기, 팜볼(체인지업으로 둠)·포크 (위키백과·OSEN). 이선희·인호봉은 자료 없어 가정
    "박철순": [("FF", 149, 92, 1.0, True), ("CH", 125, 88, 1.15, True), ("FO", 128, 78, 1.0, False), ("CU", 117, 72, 1.0, False)],
    "이선희": [("FF", 145, 82, 1.0, True), ("CU", 117, 84, 1.15, True), ("SL", 128, 74, 1.0, False)],
    "인호봉": [("FF", 144, 76, 1.0, True), ("CU", 117, 80, 1.10, True), ("SL", 128, 70, 1.0, False)],
    # 더쇼 대응 시리즈 투수 (2026-12-25, 알려진 주무기 기준 · 확인 필요)
    "염종석": [("FF", 146, 82, 1.0, False), ("SL", 135, 90, 1.20, True), ("CU", 118, 70, 1.0, False), ("FO", 128, 66, 1.0, False)],
    "배영수": [("FF", 150, 86, 1.0, True), ("SL", 135, 86, 1.15, True), ("FO", 130, 70, 1.0, False), ("CU", 119, 64, 1.0, False)],
    "김현욱": [("FF", 140, 78, 1.0, False), ("SI", 136, 86, 1.20, True), ("SL", 124, 88, 1.20, True), ("CH", 122, 62, 1.0, False)],
    "윤석민": [("FF", 151, 88, 1.0, True), ("SL", 138, 94, 1.20, True), ("CU", 120, 74, 1.0, False), ("CH", 130, 74, 1.0, False)],
    "장명부": [("FF", 142, 78, 1.0, False), ("SI", 137, 88, 1.15, True), ("SL", 127, 86, 1.15, True), ("CU", 116, 76, 1.0, False),
            ("FO", 127, 70, 1.0, False)],
    "김용수": [("FF", 147, 86, 1.0, True), ("FO", 131, 90, 1.20, True), ("SL", 130, 72, 1.0, False)],
    "박명환": [("FF", 150, 86, 1.0, True), ("SL", 136, 90, 1.20, True), ("FO", 130, 72, 1.0, False)],
    "니퍼트": [("FF", 155, 94, 1.0, True), ("CH", 132, 86, 1.15, True), ("CU", 122, 76, 1.0, False), ("SL", 136, 74, 1.0, False)],
    "정민태": [("FF", 148, 86, 1.0, False), ("SL", 134, 90, 1.20, True), ("CU", 119, 80, 1.0, False), ("CH", 128, 70, 1.0, False)],
    "쿠에바스": [("FF", 148, 82, 1.0, False), ("FC", 140, 88, 1.15, True), ("CU", 122, 76, 1.0, False), ("CH", 131, 76, 1.0, False)],
    "손민한": [("FF", 141, 78, 1.0, False), ("FT", 139, 82, 1.0, False), ("SL", 128, 84, 1.10, False), ("CH", 125, 94, 1.20, True)],  # 2026-12-25 사용자: 체인지업이 주무기
    "최동원": [("FF", 152, 95, 1.0, True), ("TC", 120, 96, 1.25, True), ("SL", 131, 76, 1.0, False)],  # 2026-12-25 사용자: 커브는 12-6 커브
    "정명원": [("FF", 150, 88, 1.0, True), ("FO", 132, 92, 1.20, True), ("SL", 131, 72, 1.0, False)],
    "김정수": [("FF", 144, 82, 1.0, False), ("CU", 117, 90, 1.20, True), ("SL", 127, 80, 1.0, False), ("CH", 125, 68, 1.0, False)],
    "송진우": [("FF", 144, 84, 1.0, False), ("CH", 124, 97, 1.20, True), ("CU", 114, 95, 1.20, True), ("SL", 127, 84, 1.0, False),
            ("FT", 141, 78, 1.0, False)],
}
# ------------------------------------------------------------------ 시즌 1 (docs/31 §17, 2026-12-20 사용자 결정)
# 받는 곳 (acquire): xpPath = 1회 XP 보상 길 (xp), program = 시리즈 프로그램 (points), collection = 시리즈 컬렉션
# 보상 (count 장 모으면), chase = Chase 팩 특집, exchange = 교환 미션, shop = 상점 팩에서만.
# 시리즈 컬렉션에는 Chase 특집과 컬렉션 최종 보상을 넣지 않는다 (원년 12장, 새 유니폼 25장).
XP_BOSS = {"type": "xpPath", "path": 1, "xp": 500000, "boss": True}
# 원년 1982 (대표 시즌은 모두 1982). (이름, 기록상 팀명, 포지션, 투타, 고정 OVR, 받는 곳)
# 김재박·이해창은 1982 기록이 없거나(3경기) 없어 이종도·이광은으로 바꿨다 (2026-12-20 사용자 확정)
ORIGINAL82 = [
    ("김용희", "롯데", "3루수", "우투우타", 88, {"type": "xpPath", "path": 1, "xp": 55000}),
    ("김봉연", "해태", "1루수", "우투우타", 89, {"type": "xpPath", "path": 1, "xp": 140000}),
    ("이종도", "MBC", "좌익수", "우투우타", 90, {"type": "xpPath", "path": 1, "xp": 275000}),
    ("이만수", "삼성", "포수", "우투우타", 90, XP_BOSS),
    ("김일권", "해태", "중견수", "우투우타", 86, {"type": "program", "program": "original82", "points": 20}),
    ("윤동균", "OB", "좌익수", "좌투좌타", 87, {"type": "program", "program": "original82", "points": 40}),
    ("이선희", "삼성", "투수", "좌투좌타", 88, {"type": "program", "program": "original82", "points": 60}),
    ("김유동", "OB", "지명타자", "우투우타", 89, {"type": "program", "program": "original82", "points": 80}),
    ("이광은", "MBC", "3루수", "우투우타", 90, {"type": "program", "program": "original82", "points": 100}),
    ("김용철", "롯데", "지명타자", "우투우타", 87, {"type": "collection", "collection": "original82", "count": 4}),
    ("조흥운", "삼미", "유격수", "우투우타", 89, {"type": "collection", "collection": "original82", "count": 8}),
    ("박철순", "OB", "투수", "우투우타", 94, {"type": "collection", "collection": "original82", "count": 12}),
    ("백인천", "MBC", "지명타자", "우투우타", 91, {"type": "chase", "pack": "chase1"}),
    ("인호봉", "삼미", "투수", "우투우타", 87, {"type": "exchange"}),
]
# 투타·1982 포지션: 위키백과 1982 구단별 시즌 문서 명단·1982 베스트10 (2026-12-20 조사).
# 엇갈리는 것: 김봉연 (베스트10 1루수 / 명단 지명타자), 윤동균 (명단 좌익수 / 베스트10 우익수), 김유동·김용철 (명단 지명타자)
# 새 유니폼 (2027 소속, 대표 시즌 2027). (이름, 2027 구단, 전 구단, 이적 사유, 고정 OVR, 받는 곳)
NEW_UNIFORM = [
    ("구자욱", "kbo:team_ssg", "kbo:team_samsung", "FA 8년 308억", 91, {"type": "chase", "pack": "chase2"}),
    ("홍창기", "kbo:team_kia", "kbo:team_lg", "FA 4년 100억", 91, {"type": "collection", "collection": "newuniform27", "count": 27}),
    ("벡", "kbo:team_lg", None, "새 외국인", 90, XP_BOSS),
    ("숄턴스", "kbo:team_hanwha", None, "새 외국인", 90, {"type": "program", "program": "newuniform27", "points": 100}),
    ("페어차일드", "kbo:team_hanwha", None, "새 외국인", 90, {"type": "collection", "collection": "newuniform27", "count": 18}),
    ("수아레즈", "kbo:team_doosan", None, "새 외국인", 89, {"type": "program", "program": "newuniform27", "points": 80}),
    ("정철원", "kbo:team_kiwoom", "kbo:team_lotte", "트레이드", 89, {"type": "collection", "collection": "newuniform27", "count": 8}),
    ("비벤스", "kbo:team_doosan", None, "새 외국인", 88, {"type": "xpPath", "path": 1, "xp": 200000}),
    ("알렉산더", "kbo:team_nc", None, "새 외국인", 88, {"type": "program", "program": "newuniform27", "points": 60}),
    ("손아섭", "kbo:team_nc", "kbo:team_doosan", "방출 후 계약", 87, {"type": "xpPath", "path": 1, "xp": 100000}),
    ("임지열", "kbo:team_lotte", "kbo:team_kiwoom", "트레이드", 87, {"type": "program", "program": "newuniform27", "points": 40}),
    ("함덕주", "kbo:team_kiwoom", "kbo:team_lg", "옵트아웃 후 계약", 86, {"type": "program", "program": "newuniform27", "points": 20}),
    ("김호령", "kbo:team_kiwoom", "kbo:team_kia", "FA 4년 55억", 86, {"type": "shop"}),
    ("하인즈", "kbo:team_ssg", None, "새 외국인", 86, {"type": "shop"}),
    ("왓슨", "kbo:team_hanwha", None, "새 외국인", 86, {"type": "shop"}),
    ("박민", "kbo:team_lg", "kbo:team_kia", "FA 보상선수", 85, {"type": "xpPath", "path": 1, "xp": 22500}),
    ("리처드슨", "kbo:team_ssg", None, "새 외국인", 85, {"type": "shop"}),
    ("줄리엔", "kbo:team_nc", None, "새 외국인", 85, {"type": "shop"}),
    ("로클리어", "kbo:team_doosan", None, "새 외국인", 85, {"type": "shop"}),
    ("마타", "kbo:team_samsung", None, "새 외국인", 85, {"type": "shop"}),
    ("김민식", "kbo:team_lg", "kbo:team_ssg", "방출 후 계약", 82, {"type": "shop"}),
    ("이와시타", "kbo:team_ssg", None, "아시아쿼터", 82, {"type": "shop"}),
    ("소프", "kbo:team_kt", None, "아시아쿼터", 82, {"type": "shop"}),
    ("김명신", "kbo:team_ssg", "kbo:team_doosan", "방출 후 계약", 81, {"type": "shop"}),
    ("고종욱", "kbo:team_kiwoom", "kbo:team_kia", "방출 후 계약", 81, {"type": "shop"}),
    # 구자욱 FA 보상선수 박시후 SSG → 삼성 (2026-12-12, 사용자 지시 2026-12-20). 27번째 카드
    ("박시후", "kbo:team_samsung", "kbo:team_ssg", "FA 보상선수", 81, {"type": "shop"}),
    ("후쿠타니", "kbo:team_kiwoom", None, "아시아쿼터", 80, {"type": "shop"}),
    # 박동원 FA 보상선수 박지훈 두산 → LG (사용자 지시 2026-12-28). 28번째 카드, 컬렉션은 26장
    ("박지훈", "kbo:team_lg", "kbo:team_doosan", "FA 보상선수", 79, {"type": "shop"}),
    # NC 새 외국인 우드포드, 테일러 자리 (사용자 지시 2026-12-28). 29번째 카드, 컬렉션은 27장
    ("우드포드", "kbo:team_nc", None, "새 외국인", 86, {"type": "shop"}),
]
# 주간 명장면·스포트라이트 (2027 시즌 중 활약, 2026-12-28 사용자 확정). (시리즈, 이름, 구단, 고정 OVR, 카드에 적힌 활약)
MOMENTS = [
    ("weekly27", "최지만", "kbo:team_kt", 89, "3월 21일 데뷔 첫 홈런 9회말 끝내기 홈런"),
    ("weekly27", "윤예성", "kbo:team_lg", 88, "3월 25일 데뷔전 7이닝 1피안타 무실점 승"),
    ("weekly27", "박성한", "kbo:team_ssg", 88, "3월 24일 두산전 9회말 2사 끝내기 안타"),
    ("spotlight27", "하현승", "kbo:team_kiwoom", 90, "3월 21일 KIA전 데뷔 첫 승, 8이닝 1피안타 무실점 8탈삼진"),
    ("spotlight27", "최형우", "kbo:team_samsung", 90, "3월 25~27일 3경기 연속 홈런, 3월 25일 롯데전 8회 역전 2점 홈런"),
]
# 카드 사진·실제 자료에 맞춘 투타와 몸 (시즌 모드 명단은 아직 임시 값이다)
MOMENT_REAL = {("spotlight27", "하현승"): {"throws": "L", "bats": "L", "birthDate": "2008-03-09", "heightCm": 194}}
# 카드 모드에서만 구단을 옮긴 선수 (시즌 모드 명단에는 전 구단에 있다)
CARD_ONLY_MOVE = {("박지훈", "kbo:team_lg"): "kbo:p50204"}
# 1회 XP 보상 길에서 카드 말고 주는 것 (선수 보상 칸만 적는다. 나머지 칸은 팩·스텁, 상점 시세와 함께 정한다)
# 1회 XP 보상 길의 카드 아닌 칸 (docs/31 §17.1): 더쇼 26 1st Inning 40칸을 따라 팩·코인으로 채운다
# The Show 팩 → normal, Ballin' 팩 → tier_rare (24만 5천·31만 5천·37만 5천은 headliner01), WBC 골드 선수 팩 → tier_rare, WBC 디럭스·프리미어 → deluxe_newuniform27, 스텁 → 코인
_P = lambda pack, n=1: {"type": "pack", "pack": pack, "count": n}
_C = lambda n: {"type": "coins", "amount": n}
XP_PATH_EXTRA = [
    {"xp": 3000, "reward": _P("normal")},
    {"xp": 7500, "reward": _P("tier_rare")},
    {"xp": 12500, "reward": _P("normal")},
    {"xp": 17500, "reward": _C(500)},
    {"xp": 27500, "reward": _P("tier_rare")},
    {"xp": 32500, "reward": _C(500)},
    {"xp": 40000, "reward": _P("normal")},
    {"xp": 47500, "reward": _P("tier_rare")},
    {"xp": 62500, "reward": _P("normal")},
    {"xp": 70000, "reward": _P("tier_rare")},
    {"xp": 77500, "reward": _C(750)},
    {"xp": 85000, "reward": _P("tier_rare")},
    {"xp": 92500, "reward": _P("normal", 5)},
    {"xp": 110000, "reward": _P("tier_rare")},
    {"xp": 120000, "reward": _C(750)},
    {"xp": 130000, "reward": _P("normal")},
    {"xp": 150000, "reward": _P("tier_rare")},
    {"xp": 160000, "reward": _P("normal")},
    {"xp": 170000, "reward": _C(750)},
    {"xp": 185000, "reward": _P("normal", 5)},
    {"xp": 215000, "reward": _P("normal")},
    {"xp": 230000, "reward": _C(1000)},
    {"xp": 245000, "reward": _P("headliner01")},
    {"xp": 260000, "reward": _P("normal")},
    {"xp": 295000, "reward": _P("normal")},
    {"xp": 315000, "reward": _P("headliner01")},
    {"xp": 335000, "reward": _P("deluxe_newuniform27")},
    {"xp": 355000, "reward": _P("normal")},
    {"xp": 375000, "reward": _P("headliner01")},
    {"xp": 400000, "reward": _C(1500)},
    {"xp": 425000, "reward": _P("deluxe_newuniform27", 2)},
    {"xp": 450000, "reward": _P("normal")},
    {"xp": 475000, "reward": _C(2000)},
]
CHASE_PACKS = [
    {"id": "chase1", "nameKo": "Chase 팩 1", "release": "출시일", "guarantee": "epic", "series": "original82"},
    {"id": "chase2", "nameKo": "Chase 팩 2", "release": "2주차 (개막 직전)", "guarantee": "epic", "series": "newuniform27"},
]
# 새 시리즈 투수 구종 (2026-12-25 사용자 표): 제1구종부터 순서대로, 주무기는 제1·제2구종.
# 무브먼트는 직구 계열 1.00, 변화구는 숙련 82 넘는 만큼 키움 (최대 1.25). 위 표의 같은 선수 줄을 덮어쓴다.
LEGEND_ARSENAL.update({
    "염종석": [("FF", 146, 82, 1.0, True), ("SL", 135, 90, 1.14, True), ("SW", 129, 84, 1.03, False), ("CU", 118, 65, 1.0, False)],
    "배영수": [("FF", 150, 86, 1.0, True), ("SL", 138, 88, 1.1, True), ("FO", 135, 80, 1.0, False), ("CH", 130, 72, 1.0, False), ("CU", 119, 64, 1.0, False)],
    "김현욱": [("FF", 140, 78, 1.0, True), ("SI", 134, 88, 1.0, True), ("CU", 117, 86, 1.07, False)],
    "윤석민": [("FF", 151, 88, 1.0, True), ("SL", 138, 94, 1.21, True), ("CC", 130, 80, 1.0, False), ("CU", 120, 74, 1.0, False)],
    "장명부": [("FF", 142, 78, 1.0, True), ("CU", 116, 88, 1.1, True), ("SL", 127, 86, 1.07, False), ("TC", 109, 84, 1.03, False)],
    "김용수": [("FF", 147, 86, 1.0, True), ("FS", 131, 90, 1.14, True), ("SL", 130, 72, 1.0, False)],
    "박명환": [("FF", 150, 86, 1.0, True), ("SL", 139, 90, 1.14, True), ("SW", 130, 82, 1.0, False), ("CH", 130, 72, 1.0, False)],
    "니퍼트": [("FF", 155, 94, 1.0, True), ("SL", 136, 86, 1.07, True), ("CH", 132, 84, 1.03, False), ("CU", 122, 76, 1.0, False)],
    "정민태": [("FF", 148, 86, 1.0, True), ("SL", 134, 90, 1.14, True), ("FS", 133, 82, 1.0, False), ("CU", 119, 80, 1.0, False), ("CH", 128, 70, 1.0, False)],
    "쿠에바스": [("FF", 148, 82, 1.0, True), ("FC", 140, 88, 1.1, True), ("FT", 145, 80, 1.0, False), ("CH", 131, 76, 1.0, False), ("CU", 124, 85, 1.05, False)],
    "손민한": [("FT", 139, 88, 1.0, True), ("SL", 128, 85, 1.05, True), ("FF", 141, 78, 1.0, False), ("FO", 127, 88, 1.1, False), ("CU", 116, 70, 1.0, False)],
    "최동원": [("FF", 152, 95, 1.0, True), ("CU", 120, 96, 1.25, True), ("TC", 113, 92, 1.18, False), ("SL", 131, 76, 1.0, False)],
    "정명원": [("FF", 150, 88, 1.0, True), ("FO", 132, 92, 1.18, True), ("SL", 127, 72, 1.0, False)],
    "김정수": [("FF", 144, 82, 1.0, True), ("CU", 117, 90, 1.14, True), ("SL", 127, 80, 1.0, False)],
})

# 투수 역할 (SP 선발 / RP 중계 / CP 마무리, 2026-12-25 사용자 지시). 카드에 pitcherRole 로 적는다.
# 사용자가 정한 선수는 아래 표, 나머지는 기록 시즌의 경기당 이닝(3.3 이상 선발)과 세이브로 정한다.
PITCHER_ROLE_FIX = {"김현욱": "RP", "정명원": "CP", "김용수": "CP", "김정수": "RP",
                    "염종석": "SP", "배영수": "SP", "윤석민": "SP", "장명부": "SP", "박명환": "SP", "니퍼트": "SP",
                    "정민태": "SP", "쿠에바스": "SP", "손민한": "SP", "최동원": "SP"}
ROLE_BY_CARD = {}  # (선수 id, 시즌) → 기록으로 정한 역할


def role_from_lines(lines):
    """기록 줄들에서 역할: 경기당 3.3이닝 이상이면 SP, 아니면 세이브 10개 이상이고 홀드보다 많으면 CP, 나머지 RP."""
    g = sum(r.get("G", 0) or 0 for r in lines)
    if not g:
        return None
    ip = sum(r.get("IP", 0) or 0 for r in lines)
    sv = sum(r.get("SV", 0) or 0 for r in lines)
    hld = sum(r.get("HLD", 0) or 0 for r in lines)
    if ip / g >= 3.3:
        return "SP"
    if sv >= 10 and sv > hld:
        return "CP"
    return "RP"


PROGRAM_EXTRA = {95: {"type": "pack", "packKo": "디럭스 팩"}}

PITCH_DEF = {}  # 구종 key → definitions.json 의 pitchTypes 항목 (이름·직구 대비 구속 비율)


def pitch_entry(tp, kmh, prof, move=1.0, main=False):
    """카드 구종 한 칸: 구종, 이름, 시속, 능력치(숙련도), 무브먼트 배율, 주무기."""
    # 최고 구속 (2026-12-20 사용자 지시): 실측 자료에 최고 구속이 없어 평균 + 5 (직구 계열) / + 3 (변화구) 로 추정.
    # 경기 계산은 평균(kmh)을 쓰고 투구마다 흔들림(veloSdKmh)으로 시즌 중 이 근처까지 나온다.
    top = MAX_OVER_AVG_FB if PITCH_DEF[tp]["isFastball"] else MAX_OVER_AVG_BRK
    return {"type": tp, "nameKo": PITCH_DEF[tp]["nameKo"], "kmh": round(float(kmh), 1),
            "maxKmh": round(float(kmh) + top, 1), "proficiency": int(prof),
            "movement": round(float(move), 2), "main": bool(main)}


MAX_OVER_AVG_FB = 5.0
MAX_OVER_AVG_BRK = 3.0


def full_arsenal(p):
    """현역 카드: 팩의 구종(종류·능력치)에 구속(직구 × 구종 비율)과 무브먼트 1.00 을 붙인다.
    주무기는 능력치가 가장 높은 변화구. (현역 실제 구종·구속은 kbostuff 자료로 바꿀 예정)"""
    ars = p.get("arsenal") or []
    fb = p.get("fastballKmh") or 0
    if any("usage" in a for a in ars):
        # kbostuff.app 실제 구종 (2026-12-19): 구속은 실측, 무브먼트는 K-Stuff+ 로, 주무기는 최다 구사 + 가장 좋은 변화구
        top = max(ars, key=lambda a: a.get("usage", 0))
        brk = [a for a in ars if not PITCH_DEF[a["type"]]["isFastball"] and a.get("usage", 0) >= 10]
        best = max(brk, key=lambda a: a.get("stuffPlus", 100), default=None)
        # 구단 발표 구종 (data/raw/pitch_team_2027.txt) 에 주무기(†)가 있으면 맨 앞 구종 + 그 주무기
        mains = [a for a in ars if a.get("main")]
        if mains:
            top, best = ars[0], None
        return [pitch_entry(a["type"], a.get("kmh") or fb * PITCH_DEF[a["type"]]["veloRatio"], a["proficiency"],
                            round(min(1.15, max(0.90, 1 + (a.get("stuffPlus", 100) - 100) * 0.01)), 2),
                            a is top or a is best or a in mains) for a in ars]
    best = max((a for a in ars if not PITCH_DEF[a["type"]]["isFastball"]), key=lambda a: a["proficiency"], default=None)
    if any(a.get("main") for a in ars):
        # 기사 조사 구종 (data/raw/pitch_scouting_2027.txt): 기사에 나온 주무기를 그대로 쓴다
        best = next(a for a in ars if a.get("main"))
    return [pitch_entry(a["type"], fb * PITCH_DEF[a["type"]]["veloRatio"], a["proficiency"], 1.0,
                        a["type"] == "FF" or a is best or bool(a.get("main"))) for a in ars]

POS_KEYS = ["P", "C", "1B", "2B", "3B", "SS", "LF", "CF", "RF", "DH"]
POS_ADJ = {"C": 3.0, "SS": 3.0, "CF": 2.0, "2B": 1.5, "3B": 1.0, "LF": -1.0, "RF": -1.0, "1B": -2.5, "DH": -3.5}
TOP17 = [92, 91, 90, 89, 89, 88, 88, 88, 87, 87, 87, 86, 86, 86, 85, 85, 85]
BANDS = [(0.075, 84.0, 75.0), (0.177, 74.0, 65.0), (0.547, 64.0, 55.0), (1.0, 54.0, 40.0)]


def load(path):
    return json.load(open(path, encoding="utf-8"))


# ------------------------------------------------------------------ OVR (core/src/universe/world.cpp 와 같은 계산)

def composite(p):
    if p["role"] == "pitcher":
        q = p["pitching"]
        return 0.3 * q["STF"] + 0.25 * q["CTL"] + 0.2 * q["BRK"] + 0.15 * q["CMD"] + 0.1 * max(q["STA"], 55)
    b = p["batting"]
    fld = max([v for k, v in p["positions"].items() if k not in ("P", "DH")] or [0])
    off = 0.25 * b["CON_R"] + 0.1 * b["CON_L"] + 0.25 * b["POW_R"] + 0.05 * b["POW_L"] + 0.15 * b["EYE"] + 0.1 * b["SPD"]
    return off + 0.1 * fld + POS_ADJ.get(p["primaryPosition"], 0.0)


def build_curve(values):
    v = sorted(values, reverse=True)
    n = float(len(v))
    frm = len(TOP17) / n
    knots = []
    for r, x in enumerate(v):
        if r < len(TOP17):
            ovr = TOP17[r]
        else:
            f = (r + 0.5) / n
            lo = frm
            for i, (upto, hi, low) in enumerate(BANDS):
                if f <= upto or i == len(BANDS) - 1:
                    t = min(1.0, max(0.0, (f - lo) / max(1e-9, upto - lo)))
                    ovr = hi - t * (hi - low)
                    break
                lo = upto
        if knots and abs(knots[-1][0] - x) < 1e-12:
            continue
        knots.append((x, ovr))
    knots.reverse()
    return knots


def ovr_of(k, value):
    if value <= k[0][0]:
        o = k[0][1] - (k[0][0] - value) * 0.8
    elif value >= k[-1][0]:
        ref = len(k) - 17 if len(k) > 17 else 0
        slope = (k[-1][1] - k[ref][1]) / max(1e-6, k[-1][0] - k[ref][0])
        o = k[-1][1] + (value - k[-1][0]) * slope
    else:
        lo_i = next(i for i in range(1, len(k)) if k[i][0] >= value)
        hi, lo = k[lo_i], k[lo_i - 1]
        t = (value - lo[0]) / max(1e-9, hi[0] - lo[0])
        o = lo[1] + t * (hi[1] - lo[1])
    return int(math.floor(min(99.0, max(40.0, o)) + 0.5))  # std::lround 와 같게 (반올림)


def tier_of(ovr):
    for lo, key, ko in TIERS:
        if ovr >= lo:
            return key, ko
    return "base", "베이스"


# ------------------------------------------------------------------ 구단·심볼

TEAM_COLOR = {}  # team_id → 기본 구단 색 (kbo_team_ids.json 의 teamColor, 연도별 색이 없을 때만)
TEAM_COLOR_ERAS = {}  # team_id → [{years, color, accent, note}] 그 시절 유니폼 색 (kbo_team_colors.json)


def team_tables():
    ids = load(TEAM_IDS)["teams"]
    for t in ids:
        TEAM_COLOR[t["team_id"]] = t["teamColor"]
    if TEAM_COLORS.exists():
        TEAM_COLOR_ERAS.update(load(TEAM_COLORS)["teams"])
    return ids


def team_colors(team_id, season):
    """카드 연도에 그 팀이 입던 유니폼 색 (색, 보조색). 연도별 표에 없으면 기본 구단 색."""
    for era in TEAM_COLOR_ERAS.get(team_id, []):
        if era["years"][0] <= season <= era["years"][1]:
            return era["color"], era.get("accent")
    return TEAM_COLOR.get(team_id), None


def record_team_id(ids, rec_name, year):
    for t in ids:
        if t["recordName"] == rec_name and t["years"][0] <= year <= t["years"][1]:
            return t["team_id"], t["org_team_id"]
    raise SystemExit(f"구단 id 없음: {rec_name} {year}")


def symbol_file(team_id, year):
    """카드 왼쪽 아래 모자 심볼 (data/cards/teams/<폴더>/<시작>_<끝>.png, 이 컴퓨터에만 둠)."""
    folder = team_id.split(":", 1)[1]
    root = ROOT / "data" / "cards" / "teams" / folder
    alt = ROOT / "out" / "card_assets" / "teams" / folder
    names = []
    for d in (root, alt):
        if d.is_dir():
            names = [f.stem for f in d.glob("*.png")]
            break
    best = None
    for s in names:
        m = re.match(r"(\d{4})_(\d{4})$", s)
        if not m:
            continue
        a, b = int(m.group(1)), int(m.group(2))
        if b == 2026:
            b = 9999  # _2026 은 지금까지 쓰는 심볼
        if a <= year <= b:
            best = s
    return f"teams/{folder}/{best}.png" if best else None


# ------------------------------------------------------------------ 라이브 카드 576장 (docs/31 §4.1)

def rookie_rounds():
    order_existing = {"최지만"}
    rnd, n = {}, 0
    for line in open(RAW / "draft_2027.txt", encoding="utf-8").read().splitlines():
        if not line.strip() or line.startswith("#"):
            continue
        cells = [c.strip() for c in line.split("|")]
        if cells[0].startswith("3+"):
            picks = [(cells[1], 3)]
        else:
            r = int(cells[0])
            picks = [(c, r) for c in cells[1:] if c != "-"]
        for cell, r in picks:
            name = re.match(r"(\S+) \(", cell).group(1)
            if name in order_existing:
                rnd[name] = r
                continue
            n += 1
            rnd[f"kbo:p{990200 + n}"] = r
    return rnd


CURVE_FILE = PACK / "cards" / "ovr_curve.json"


# 라이브 카드에서 뺀 선수 (사용자 지시 2026-12-21: 그림이 없거나 실루엣만 있음). 시즌 모드 선수로는 남는다
LIVE_DROP = {"kbo:p50205",  # 박강민 두산 P (그림 없음)
             "kbo:p53893",  # 김민준 SSG SS 51 (그림 없음, 63 김민준 p56840 과 다른 선수)
             "kbo:p65269"}  # 김민혁 두산 1B 40 (실루엣)
# 육성선수지만 라이브 카드를 만드는 선수 (사용자 지시 2026-12-28: 새 유니폼 카드가 있으면 라이브 카드도 있어야 함)
LIVE_KEEP = {"kbo:p62864"}  # 김민식 LG C

# 라이브 카드 그림(클라우드에서 만든 C:\live27_cards_20261221, 2026-12-21)에 찍힌 OVR 로 맞춘다 (사용자 지시 2026-12-21:
# "게임 데이터를 카드 그림 OVR 에 맞춰 고쳐"). 그림을 만든 뒤 구속 기준 보정 등으로 1씩 달라진 39장. 능력치는 fit_to_ovr 로 같은 폭 조정.
LIVE_PICTURE_OVR = {
    "kbo:p990217": 46,  # 곽도현
    "kbo:p69100": 64,  # 구본혁
    "kbo:p63963": 65,  # 권희동
    "kbo:p53554": 64,  # 김민석
    "kbo:p990220": 44,  # 김민준
    "kbo:p78603": 70,  # 김선빈
    "kbo:p55167": 64,  # 김영우
    "kbo:p68130": 46,  # 김영준
    "kbo:p65898": 64,  # 김웅빈
    "kbo:p50157": 48,  # 김윤식
    "kbo:p53400": 48,  # 김재상
    "kbo:p62931": 53,  # 노진혁
    "kbo:p53036": 66,  # 류현인
    "kbo:p990204": 64,  # 박근서
    "kbo:p53204": 45,  # 박민준
    "kbo:p55636": 65,  # 박재현
    "kbo:p990227": 44,  # 박찬희
    "kbo:p63145": 46,  # 배재준
    "kbo:p53428": 46,  # 서현원
    "kbo:p68159": 45,  # 성동현
    "kbo:p51528": 70,  # 손성빈
    "kbo:p67116": 53,  # 오석주
    "kbo:p54702": 51,  # 원종혁
    "kbo:p52868": 45,  # 이기순
    "kbo:p51648": 49,  # 이의리
    "kbo:p67644": 57,  # 이정훈
    "kbo:p990218": 46,  # 이준우
    "kbo:p990223": 46,  # 이현민
    "kbo:p54236": 51,  # 임종성
    "kbo:p990225": 44,  # 임준원
    "kbo:p52902": 62,  # 임지민
    "kbo:p990219": 46,  # 임호윤
    "kbo:p68507": 66,  # 장두성
    "kbo:p55743": 57,  # 정우주
    "kbo:p53659": 46,  # 정해원
    "kbo:p68036": 51,  # 최이준
    "kbo:p990201": 66,  # 하현승
    "kbo:p61643": 57,  # 홍건희
    "kbo:p54795": 65,  # 황영묵
}


def live_cards(players, teams, curve, ids):
    raw = {f"kbo:p{r['id']}": r for r in load(RAW / "players.json")}
    for k, r in raw.items():
        if "error" not in r:
            # 가장 최근 1군 시즌(2026, 없으면 2025), 1군 기록이 없으면 2026·2025 퓨처스 (마무리는 구단당 1명 꼴)
            rl = next((ls for ls in ([x for x in r.get("top", []) if x.get("year") == y] for y in (2026, 2025)) if ls),
                      [x for x in r.get("futures", []) if x.get("year") in (2025, 2026)])
            role = role_from_lines(rl)
            if role:
                ROLE_BY_CARD[(k, 2027)] = role
    for k, r in raw.items():
        RAW_HANDED[k] = (r.get("profile") or {}).get("handed") or ""
    rnd = rookie_rounds()
    out, skipped = [], {"rookie4+": 0, "no2026": 0, "dropped": 0}
    for t in teams:
        if t.get("level") not in ("first", "futures"):
            continue
        club = t.get("parent") or t["id"]
        for pid in t["roster"]:
            p = players[pid]
            if p.get("career", {}).get("developmental") and pid not in LIVE_KEEP:
                continue
            if pid in LIVE_DROP:
                skipped["dropped"] += 1
                continue
            nm = p["nameKo"]
            r = rnd.get(pid, rnd.get(nm) if nm in rnd else None)
            kind = "played"
            if r is not None:
                if r > 3:
                    skipped["rookie4+"] += 1
                    continue
                kind = "rookie"
            else:
                rr = raw.get(pid)
                if rr is None:
                    kind = "newForeign"  # 2027 새 외국인 (2026 KBO 기록 없음, 예외로 남김)
                elif not any(x.get("year") == 2026 and (x.get("G") or 0) > 0 for x in rr.get("top", []) + rr.get("futures", [])):
                    skipped["no2026"] += 1
                    continue
            ovr = ovr_of(curve, composite(p))
            if pid in LIVE_PICTURE_OVR and ovr != LIVE_PICTURE_OVR[pid]:
                p, ovr, _ = fit_to_ovr(p, LIVE_PICTURE_OVR[pid], curve)
            tk, tko = tier_of(ovr)
            out.append(card_record("live27", pid, p, ovr, tk, tko, 2027, club, club, entry=kind))
    return out, skipped


RAW_HANDED = {}  # kbo:pNNNN → KBO 투타 표기 (우언우타 등)
HAND_KO = {"R": "우", "L": "좌", "S": "양"}


def arm_slot_of(pid, p, hand_text=""):
    """투구 폼: overhand / sidearm / submarine. 실제 자료(arm_slots_namu.txt) → KBO "우언" 표기 → 오버핸드."""
    if p["role"] != "pitcher":
        return None
    if "사" in hand_text[:2]:
        return "sidearm"
    slot = bk.arm_slot(p["nameKo"], p.get("birthDate") or "")
    if slot:
        return slot
    h = hand_text or RAW_HANDED.get(pid, "")
    if "언" in h[:2]:
        return "submarine" if hand_text else "sidearm"
    return "overhand"


def hand_ko(p, slot):
    """카드에 쓰는 투타 글자: 우투우타 / 우사우타(사이드암) / 우언우타(언더핸드)."""
    mid = {"sidearm": "사", "submarine": "언"}.get(slot, "투")
    return f"{HAND_KO[p['throws']]}{mid}{HAND_KO[p['bats']]}타"


def pitcher_role(pid, p, season):
    """투수 카드 역할 SP/RP/CP. 야수는 None. 정한 표 → 기록 → 체력(STA 55 이상 선발) 순."""
    if p["role"] != "pitcher":
        return None
    if p["nameKo"] in PITCHER_ROLE_FIX:
        return PITCHER_ROLE_FIX[p["nameKo"]]
    r = ROLE_BY_CARD.get((pid, season))
    if r:
        return r
    return "SP" if (p.get("pitching") or {}).get("STA", 0) >= 55 else "RP"


def card_record(series, pid, p, ovr, tier, tier_ko, season, team_id, org_id, entry=None, legend=None, hand_text=""):
    num = pid.split(":p", 1)[1]
    slot = arm_slot_of(pid, p, hand_text)
    c = {
        "cardId": f"kbo:card:{series}:p{num}",
        "series": series,
        "playerId": pid,
        "nameKo": p["nameKo"],
        "season": season,
        "teamId": team_id,
        "orgTeamId": org_id,
        "symbol": symbol_file(team_id, season),
        "teamColor": team_colors(team_id, season)[0],
        "teamAccent": team_colors(team_id, season)[1],
        "ovr": ovr,
        "tier": tier,
        "tierKo": tier_ko,
        "role": p["role"],
        "primaryPosition": p["primaryPosition"],
        "pitcherRole": pitcher_role(pid, p, season),
        "positions": p["positions"],
        "throws": p["throws"],
        "bats": p["bats"],
        "armSlot": slot,
        "handKo": hand_ko(p, slot),
        "batting": p["batting"],
        "pitching": p["pitching"],
    }
    if p.get("fastballKmh"):
        ars = p["arsenal"] if p["arsenal"] and "nameKo" in p["arsenal"][0] else full_arsenal(p)  # 레전드는 이미 카드 형식
        c["fastballKmh"] = next((a["kmh"] for a in ars if a["type"] == "FF"), p["fastballKmh"])
        for a in ars:
            a.setdefault("maxKmh", round(a["kmh"] + (MAX_OVER_AVG_FB if PITCH_DEF[a["type"]]["isFastball"]
                                                       else MAX_OVER_AVG_BRK), 1))
        # 카드에 크게 보여 줄 최고 구속: 직구 계열 중 가장 빠른 공의 최고 구속
        c["fastballMaxKmh"] = max((a["maxKmh"] for a in ars if PITCH_DEF[a["type"]]["isFastball"]),
                                  default=round(c["fastballKmh"] + MAX_OVER_AVG_FB, 1))
        c["arsenal"] = ars
    if entry:
        c["entry"] = entry
    if legend:
        c.update(legend)
    return c


# ------------------------------------------------------------------ 레전드 카드 33장

def ip_of(x):
    m = re.match(r"(\d+)(?: (\d)/3)?", str(x).strip())
    return int(m.group(1)) + (int(m.group(2)) / 3 if m.group(2) else 0) if m else 0.0


def num(x):
    try:
        return float(x)
    except (TypeError, ValueError):
        return 0.0


def season_league(year):
    b = load(HIST / f"all_bat_{year}.json")
    p = load(HIST / f"all_pit_{year}.json")
    H = {k: sum(num(r[k]) for r in b) for k in ("PA", "AB", "H", "2B", "3B", "HR", "BB", "HBP", "SO", "SB", "CS")}
    P = {k: sum(num(r[k]) for r in p) for k in ("TBF", "H", "HR", "BB", "HBP", "SO", "ER")}
    P["IP"] = sum(ip_of(r["IP"]) for r in p)
    bip = H["AB"] - H["SO"] - H["HR"]
    pbip = P["TBF"] - P["SO"] - P["BB"] - P["HBP"] - P["HR"]
    return b, p, {
        "k": H["SO"] / H["PA"], "bb": (H["BB"] + H["HBP"]) / H["PA"], "hr": H["HR"] / H["PA"],
        "xbh": (H["2B"] + H["3B"]) / H["AB"], "babip": (H["H"] - H["HR"]) / bip,
        "sb": (H["SB"] + H["CS"]) / H["PA"],
        "pk": P["SO"] / P["TBF"], "pbb": (P["BB"] + P["HBP"]) / P["TBF"], "phr": P["HR"] / P["TBF"],
        "ph": (P["H"] - P["HR"]) / pbip, "era": 9 * P["ER"] / P["IP"],
    }


def birth_of(name, kbo_id):
    f = HIST / f"search_{name}.html"
    if f.exists():
        t = f.read_text(encoding="utf-8")
        m = re.search(rf"playerId={kbo_id}'>[^<]+</a></td>\s*<td>[^<]*</td>\s*<td>[^<]*</td>\s*<td>(\d{{4}}-\d\d-\d\d)", t)
        if m:
            return m.group(1)
    for kind in ("Hitter", "Pitcher"):
        f = HIST / f"p_{kbo_id}_{kind}.html"
        if f.exists():
            m = re.search(r"생년월일:\s*(?:<[^>]+>\s*)*(\d{4})년\s*(\d\d)월\s*(\d\d)일", f.read_text(encoding="utf-8"))
            if m:
                return f"{m.group(1)}-{m.group(2)}-{m.group(3)}"
    return None


# KBO 기록실에 체격이 없는 선수의 키·몸무게 (2026-12-26 확인)
BODY_FIX = {"kbo:p83999": (182, 91),  # 장명부 (나무위키)
            "kbo:p82234": (182, 70),  # 박철순 (나무위키)
            "kbo:p80079": (176, 94),  # 윤동균 (위키백과)
            "kbo:p82616": (170, 68),  # 김일권 (1983 해태 홈런콘 카드. 다른 1983 카드는 171/74)
            "kbo:p82004": (177, 80),  # 김유동 (1983 해태 홈런콘 카드)
            "kbo:p80536": (180, 70),  # 조흥운 (1982 삼미 선수 소개 책자)
            "kbo:p82954": (178, 72),  # 인호봉 (1983 선수 카드)
            "kbo:p86312": (180, 85)}  # 김동기 (1992 태평양 팬북)


def add_body(cards, players):
    """모든 카드에 생년월일·키·몸무게를 넣는다 (자료만, 화면·경기에는 쓰지 않음. 사용자 지시 2026-12-26).
    현역은 시즌 모드 팩, 나머지는 KBO 선수 검색 쪽(kbo_history 의 search_*.html). 없으면 None."""
    active = {p["id"]: p for p in players}
    for i, c in enumerate(cards):
        p = active.get(c["playerId"])
        if p:
            body = (p["birthDate"], p["heightCm"], p["weightKg"])
        else:
            kid = c["playerId"].split(":p")[1]
            f = HIST / f"search_{c['nameKo']}.html"
            page = f.read_text(encoding="utf-8") if f.exists() else ""
            row = next((r for r in re.findall(r"<tr>.*?</tr>", page, re.S) if f"playerId={kid}'" in r), "")
            m = re.search(r"(\d{3})\s*cm\s*,\s*(\d{2,3})\s*kg", row)
            body = (birth_of(c["nameKo"], kid) or c.get("birthDate"), *((int(m[1]), int(m[2])) if m else BODY_FIX.get(c["playerId"], (None, None))))
        out = {}
        for k, v in c.items():
            if k not in ("birthDate", "heightCm", "weightKg"):
                out[k] = v
            if k == "handKo":
                out["birthDate"], out["heightCm"], out["weightKg"] = body
        cards[i] = out


def legend_raw(name, year, rec_team, pos, hand, now_lg):
    """대표 시즌 한 줄을 2026 리그 수준으로 옮긴 기록 (비율 = 선수/그해 리그 × 2026 리그)."""
    bat, pit, L = season_league(year)
    kind = "P" if pos == "투수" else "H"
    rows = [r for r in (pit if kind == "P" else bat) if r["선수명"] == name and r["팀명"] == rec_team]
    if not rows:
        raise SystemExit(f"기록 없음: {name} {year} {rec_team}")
    r = max(rows, key=lambda x: num(x.get("PA") or x.get("TBF")))
    kid = r["id"]
    if kind == "H":
        pa, ab = num(r["PA"]), num(r["AB"])
        so = num(r["SO"]) * now_lg["k"] / L["k"]
        bb = num(r["BB"]) * now_lg["bb"] / L["bb"]
        hbp = num(r["HBP"]) * now_lg["bb"] / L["bb"]
        hr = num(r["HR"]) * now_lg["hr"] / L["hr"]
        d2 = num(r["2B"]) * now_lg["xbh"] / L["xbh"]
        d3 = num(r["3B"]) * now_lg["xbh"] / L["xbh"]
        bip_old = max(1.0, ab - num(r["SO"]) - num(r["HR"]))
        babip = (num(r["H"]) - num(r["HR"])) / bip_old * now_lg["babip"] / L["babip"]
        h = hr + babip * max(1.0, ab - so - hr)
        sb = num(r["SB"]) * now_lg["sb"] / max(1e-6, L["sb"])
        cs = num(r["CS"]) * now_lg["sb"] / max(1e-6, L["sb"])
        line = {"year": 2026, "G": num(r["G"]), "PA": pa, "AB": ab, "H": h, "2B": d2, "3B": d3, "HR": hr, "BB": bb,
                "HBP": hbp, "SO": so, "SB": sb, "CS": cs, "GDP": num(r["GDP"])}
    else:
        tbf, ip = num(r["TBF"]), ip_of(r["IP"])
        so = num(r["SO"]) * now_lg["pk"] / L["pk"]
        bb = num(r["BB"]) * now_lg["pbb"] / L["pbb"]
        hbp = num(r["HBP"]) * now_lg["pbb"] / L["pbb"]
        hr = num(r["HR"]) * now_lg["phr"] / L["phr"]
        bip_old = max(1.0, tbf - num(r["SO"]) - num(r["BB"]) - num(r["HBP"]) - num(r["HR"]))
        hh = (num(r["H"]) - num(r["HR"])) / bip_old * now_lg["ph"] / L["ph"]
        h = hr + hh * max(1.0, tbf - so - bb - hbp - hr)
        er = num(r["ER"]) * now_lg["era"] / L["era"]
        line = {"year": 2026, "G": num(r["G"]), "TBF": tbf, "IP": ip, "H": h, "HR": hr, "BB": bb, "HBP": hbp,
                "SO": so, "ER": er, "R": er, "SV": num(r["SV"]), "HLD": num(r["HLD"])}
    birth = birth_of(name, kid)
    # 카드 시즌 때 나이가 2027 기준 나이와 같도록 생일을 옮긴다 (노화 보정이 그 시즌 나이로 걸리게)
    fake_birth = f"{int(birth[:4]) + (2027 - year)}{birth[4:]}" if birth else f"{2027 - 28}-06-01"
    prof = {"name": name, "birth": fake_birth, "handed": hand, "position": pos, "height": 182, "weight": 85,
            "salaryUnit": "", "bonus": 30000}
    return {"id": int(kid), "kind": kind, "profile": prof, "org": None, "top": [line], "futures": []}, kid, birth


SHIFT_BAT = {"CON_L": 1.0, "CON_R": 1.0, "POW_L": 1.0, "POW_R": 1.0, "EYE": 1.0, "DIS": 0.6}
SHIFT_PIT = {"STF": 1.0, "CTL": 1.0, "BRK": 1.0, "CMD": 1.0}


def fit_to_ovr(p, target, curve):
    """정해 둔 OVR 이 나오도록 핵심 능력치를 같은 폭으로 올리거나 내린다 (능력치 모양은 유지)."""
    base_b = dict(p["batting"]) if p["role"] != "pitcher" else None
    base_p = dict(p["pitching"]) if p["role"] == "pitcher" else None
    base_pos = dict(p["positions"])

    def apply(d):
        q = dict(p)
        if base_p:
            q["pitching"] = {k: (bk.clamp(v + d * SHIFT_PIT.get(k, 0)) if k in SHIFT_PIT else v) for k, v in base_p.items()}
        else:
            q["batting"] = {k: (bk.clamp(v + d * SHIFT_BAT[k]) if k in SHIFT_BAT else v) for k, v in base_b.items()}
            q["positions"] = {k: (bk.clamp(v + d * 0.5, 25, 95) if k not in ("DH",) else v) for k, v in base_pos.items()}
        return q

    lo, hi = -40.0, 60.0  # 목표 OVR 이 처음 나오는 가장 작은 폭을 찾는다
    for _ in range(60):
        mid = (lo + hi) / 2
        if ovr_of(curve, composite(apply(mid))) >= target:
            hi = mid
        else:
            lo = mid
    q = apply(hi)
    o = ovr_of(curve, composite(q))
    if o > target:  # 능력치가 정수라 한 칸 올릴 때 OVR 이 2 뛰는 경우: 비중 작은 능력치부터 1씩 내려 맞춘다
        grp, keys = ("pitching", ["CMD", "BRK", "CTL", "STF"]) if base_p else \
            ("batting", ["SPD", "POW_L", "CON_L", "EYE", "CON_R", "POW_R"])
        for d in (1, 2):
            for k in keys:
                r = dict(q)
                r[grp] = dict(q[grp], **{k: q[grp][k] - d})
                if ovr_of(curve, composite(r)) == target:
                    return r, target, hi
    return q, o, hi


# 레전드 카드 멀티 포지션 빼기: (시리즈, 이름) → 뺄 포지션 (사용자 지시 2026-12-23)
LEGEND_DROP_POS = {("captain", "조성환"): ["SS", "1B"], ("original82", "김용철"): ["SS"],
                   ("veteran", "이호준"): ["2B", "SS"]}  # 이호준: 기록에 수비 자리가 없어 내야로 잡힘, 1루·지명만


# 카드별 포지션 지정: (시리즈, 이름) → (주 포지션, 포지션 수비 값) (사용자 지시 2026-12-23, 라이브 카드는 건드리지 않음)
CARD_POS = {
    # 라이브 카드 그림에 적힌 포지션에 맞춤 (사용자 지시, 수비 점수만으로 정하면 그림과 달라짐)
    ("live27", "전준우"): ("LF", {"LF": 58, "DH": 60}),
    ("live27", "이호민"): ("SS", {"3B": 63, "SS": 49, "2B": 49, "DH": 60}),
    ("live27", "김세민"): ("SS", {"3B": 59, "SS": 52, "2B": 45, "DH": 60}),
    ("live27", "천성호"): ("3B", {"2B": 59, "3B": 52, "1B": 53, "DH": 60}),
    ("captain", "모창민"): ("1B", {"1B": 67, "3B": 53, "DH": 60}),
    ("lastdance", "이대호"): ("1B", {"1B": 67, "3B": 53, "DH": 60}),  # 3루수로 오래 뜀 (사용자 지시 2026-12-28)
    ("original82", "백인천"): ("DH", {"DH": 61, "LF": 66, "1B": 52}),
    ("original82", "김유동"): ("DH", {"DH": 62, "LF": 60, "RF": 60}),
    ("original82", "김봉연"): ("1B", {"1B": 66, "DH": 60}),
    ("collection", "이승엽"): ("1B", {"1B": 73, "DH": 60}),
    ("collection", "김성한"): ("1B", {"1B": 71, "DH": 60}),
    ("newuniform27", "홍창기"): ("RF", {"RF": 74, "CF": 67, "DH": 60}),
    ("newuniform27", "페어차일드"): ("CF", {"CF": 67, "LF": 53, "RF": 53, "DH": 60}),
    ("newuniform27", "하인즈"): ("LF", {"LF": 62, "RF": 48, "DH": 60}),
    ("newuniform27", "줄리엔"): ("1B", {"1B": 65, "DH": 60}),
    ("newuniform27", "구자욱"): ("LF", {"LF": 77, "RF": 73, "DH": 60}),
    ("spotlight27", "최형우"): ("DH", {"DH": 60, "LF": 60}),
}


def legend_cards(curve, ids):
    raw26 = [p for p in load(RAW / "players.json") if "error" not in p]
    b = bk.Builder(raw26, load(RAW / "defense.json"))
    b.league()
    b.pos_baselines()
    L = b.lg_hit
    P = b.lg_tot
    now_lg = {"k": L["k"], "bb": L["bb"], "hr": L["hr"], "xbh": None, "babip": L["babip"], "sb": L["sb"],
              "pk": b.lg_pit["k"], "pbb": b.lg_pit["bb"], "phr": b.lg_pit["hr"], "ph": b.lg_pit["h"], "era": b.lg_era}
    _, _, L26 = season_league(2026)
    now_lg["xbh"] = L26["xbh"]
    out, notes = [], []
    rows = list(LEGENDS) + [("original82", acq, name, 1982, team, pos, hand, ovr)
                            for name, team, pos, hand, ovr, acq in ORIGINAL82] + \
        [(sid, None, name, year, team, pos, hand, ovr) for sid, name, year, team, pos, hand, ovr in THEME_LEGENDS]
    for series, group, name, year, rec_team, pos, hand, target in rows:
        rawp, kid, birth = legend_raw(name, year, rec_team, pos, hand, now_lg)
        team_id, org_id = record_team_id(ids, rec_team, year)
        if rawp["kind"] == "P":
            pit, throws, bats, velo, ars, starter, _, _ = b.pitcher(rawp, 0.0)
            p = {"nameKo": name, "role": "pitcher", "primaryPosition": "P",
                 "positions": {"P": bk.clamp(55 + bk.hgauss(rawp["id"], "pfld") * 8)},
                 "batting": {k: bk.clamp(22 + bk.hgauss(rawp["id"], "pb", k) * 5) for k in bk.BAT_KEYS},
                 "pitching": pit, "throws": throws, "bats": bats, "fastballKmh": velo, "arsenal": ars}
        else:
            bat, positions, primary, throws, bats, _, _ = b.hitter(rawp, 0.0)
            p = {"nameKo": name, "role": "fielder", "primaryPosition": primary, "positions": positions,
                 "batting": bat, "pitching": None, "throws": throws, "bats": bats}
            if pos == "지명타자":  # 기록 페이지에 수비 자리가 없어 내야로 잡히는 것을 막는다
                p["primaryPosition"] = "DH"
                p["positions"] = dict(positions, DH=max(positions.get("DH", 0), max(positions.values())))
            for k in LEGEND_DROP_POS.get((series, name), []):  # 사용자 지시 2026-12-23
                p["positions"].pop(k, None)
        if rawp["kind"] == "P":
            role = role_from_lines(rawp["top"])
            if role:
                ROLE_BY_CARD[(f"kbo:p{kid}", year)] = role
            if name not in LEGEND_ARSENAL:
                raise SystemExit(f"레전드 구종표 없음: {name}")
            p["arsenal"] = [pitch_entry(*a) for a in LEGEND_ARSENAL[name]]
            p["fastballKmh"] = next(a["kmh"] for a in p["arsenal"] if a["type"] == "FF")
        raw_ovr = ovr_of(curve, composite(p))
        p, ovr, shift = fit_to_ovr(p, target, curve)
        if ovr != target:
            notes.append(f"{name}: 목표 OVR {target} 못 맞춤 ({ovr})")
        tk, tko = tier_of(ovr)
        extra = {"recordSeason": {"year": year, "team": rec_team}, "rawOvr": raw_ovr, "ovrShift": round(shift, 1),
                 "birthDate": birth, "sellable": False, "tradeable": False}
        if series == "captain":
            extra["program"] = {"type": "team", "teamId": group, "slot": "pitcher" if pos == "투수" else "hitter"}
        elif group is None:  # 더쇼 대응 레전드 시리즈: 일반·헤드라이너 팩과 이적시장 (2026-12-25 사용자 결정)
            extra["acquire"] = {"type": "pack"}
            extra["sellable"] = extra["tradeable"] = True
        elif series == "original82":
            extra["acquire"] = group
            extra["inCollection"] = in_series_collection(group, ORIGINAL82)
            extra["sellable"] = group["type"] in ("chase", "shop")
            extra["tradeable"] = extra["sellable"]
        else:
            extra["collection"] = {"type": "team", "teamId": group} if group.startswith("kbo:") else \
                {"type": group, "nameKo": COLLECTION_NAME[group]}
            cs = COLLECTION_SERIES[name]
            extra["cardSeries"] = {"id": cs, "nameKo": CARD_SERIES[cs]}
        out.append(card_record(series, f"kbo:p{kid}", p, target, tk, tko, year, team_id, org_id, legend=extra,
                               hand_text=hand))
    return out, notes


def in_series_collection(acq, rows):
    """시리즈 컬렉션에 넣는 카드인가: Chase 특집과 컬렉션 최종 보상은 뺀다."""
    if acq["type"] == "chase":
        return False
    if acq["type"] == "collection":
        top = max(r[-1]["count"] for r in rows if r[-1]["type"] == "collection")
        return acq["count"] < top
    return True


def new_uniform_cards(players, teams, curve):
    """새 유니폼 29장: 2027 소속 구단 카드, 라이브 능력치를 정해 둔 OVR 로 올린다."""
    club_of = {}
    for t in teams:
        if t.get("level") in ("first", "futures"):
            for pid in t["roster"]:
                club_of[pid] = t.get("parent") or t["id"]
    out, notes = [], []
    for name, club, prev, reason, target, acq in NEW_UNIFORM:
        moved = CARD_ONLY_MOVE.get((name, club))
        hits = [moved] if moved else [pid for pid, c in club_of.items() if c == club and players[pid]["nameKo"] == name]
        if len(hits) != 1:
            raise SystemExit(f"새 유니폼 선수 찾기 실패: {name} {club} ({len(hits)}명)")
        pid = hits[0]
        p = players[pid]
        live_ovr = ovr_of(curve, composite(p))
        q, ovr, shift = fit_to_ovr(p, target, curve)
        if ovr != target:
            notes.append(f"{name}: 목표 OVR {target} 못 맞춤 ({ovr})")
        tk, tko = tier_of(ovr)
        sell = acq["type"] in ("chase", "shop")
        extra = {"liveOvr": live_ovr, "ovrShift": round(shift, 1),
                 "move": {"fromTeamId": prev, "reasonKo": reason, "foreign": prev is None},
                 "acquire": acq, "inCollection": in_series_collection(acq, NEW_UNIFORM),
                 "sellable": sell, "tradeable": sell}
        out.append(card_record("newuniform27", pid, q, ovr, tk, tko, 2027, club, club, legend=extra))
    return out, notes


def moment_cards(players, teams, curve):
    """주간 명장면·스포트라이트: 새 유니폼과 같은 방법으로 라이브 능력치를 정해 둔 OVR 로 올린다."""
    club_of = {pid: t.get("parent") or t["id"] for t in teams if t.get("level") in ("first", "futures") for pid in t["roster"]}
    out, notes = [], []
    for series, name, club, target, feat in MOMENTS:
        hits = [pid for pid, c in club_of.items() if c == club and players[pid]["nameKo"] == name]
        if len(hits) != 1:
            raise SystemExit(f"{series} 선수 찾기 실패: {name} {club} ({len(hits)}명)")
        p = dict(players[hits[0]])
        p.update({k: v for k, v in MOMENT_REAL.get((series, name), {}).items() if k in ("throws", "bats")})
        live_ovr = ovr_of(curve, composite(p))
        q, ovr, shift = (p, target, 0.0) if live_ovr == target else fit_to_ovr(p, target, curve)  # 이미 그 OVR 이면 라이브 그대로
        if ovr != target:
            notes.append(f"{name}: 목표 OVR {target} 못 맞춤 ({ovr})")
        tk, tko = tier_of(ovr)
        extra = {"liveOvr": live_ovr, "ovrShift": round(shift, 1), "momentKo": feat,
                 "acquire": {"type": "shop"}, "sellable": True, "tradeable": True}
        out.append(card_record(series, hits[0], q, ovr, tk, tko, 2027, club, club, legend=extra))
    return out, notes


def season1_doc(cards):
    """시즌 1 보상 목록 (docs/31 §17): 1회 XP 보상 길, 시리즈 프로그램·컬렉션, Chase 팩."""
    s1 = [c for c in cards if c["series"] in ("original82", "newuniform27")]
    ref = lambda c: {"cardId": c["cardId"], "nameKo": c["nameKo"], "series": c["series"], "ovr": c["ovr"]}
    path = []
    for c in s1:
        a = c["acquire"]
        if a["type"] == "xpPath":
            path.append({"xp": a["xp"], "boss": a.get("boss", False), "card": ref(c)})
    for e in XP_PATH_EXTRA:
        path.append({"xp": e["xp"], "boss": False, "reward": e["reward"]})
    bosses = [p for p in path if p["boss"]]
    path = sorted([p for p in path if not p["boss"]], key=lambda p: p["xp"])
    path.append({"xp": bosses[0]["xp"], "boss": True, "choice": [b["card"] for b in bosses],
                 "bossBonusKo": "보스 카드를 모두 가지면 2회 보상 길 XP 쿠폰"})
    programs, collections = [], []
    for sid in ("original82", "newuniform27"):
        part = [c for c in s1 if c["series"] == sid]
        steps = sorted(({"points": c["acquire"]["points"], "card": ref(c)} for c in part
                        if c["acquire"]["type"] == "program"), key=lambda x: x["points"])
        for pt, r in PROGRAM_EXTRA.items():
            steps.append({"points": pt, "reward": dict(r, series=sid)})
        programs.append({"series": sid, "maxPoints": 100, "steps": sorted(steps, key=lambda x: x["points"])})
        members = [c["cardId"] for c in part if c["inCollection"]]
        tiers = sorted(({"count": c["acquire"]["count"], "card": ref(c)} for c in part
                        if c["acquire"]["type"] == "collection"), key=lambda x: x["count"])
        if tiers[-1]["count"] != len(members):
            raise SystemExit(f"{sid} 컬렉션 크기 {len(members)} ≠ 최종 단계 {tiers[-1]['count']}")
        collections.append({"series": sid, "size": len(members), "cards": members, "tiers": tiers})
    chase = []
    for ch in CHASE_PACKS:
        feat = [ref(c) for c in s1 if c["acquire"] == {"type": "chase", "pack": ch["id"]}]
        chase.append(dict(ch, featured=feat))
    exchange = [ref(c) for c in s1 if c["acquire"]["type"] == "exchange"]
    shop = [ref(c) for c in s1 if c["acquire"]["type"] == "shop"]
    return {"_note": "시즌 1 보상 (docs/31 §17). build_cards.py 가 만든다.",
            "season": 1, "xpPath1": {"maxXp": 500000, "rewards": path}, "programs": programs,
            "collections": collections, "chasePacks": chase, "exchange": exchange, "shopOnly": shop}


# ------------------------------------------------------------------ main

def main():
    pdata = load(PACK / "players.json")["players"]
    players = {p["id"]: p for p in pdata}
    teams = load(PACK / "teams.json")["teams"]
    ids = team_tables()
    for t in load(PACK / "definitions.json")["pitchTypes"]:
        PITCH_DEF[t["key"]] = t
    pop = []
    for t in teams:
        if t.get("level") not in ("first", "futures"):
            continue
        for pid in t["roster"]:
            p = players[pid]
            if not p.get("career", {}).get("developmental"):
                pop.append(composite(p))
    # 카드 OVR 기준선은 고정 파일을 쓴다 (2026-12-21): 라이브 카드 그림을 만든 뒤 39명 능력치를 그림 OVR 에 맞추자
    # 순위로 정해지는 기준선이 움직여 다른 카드 26장이 1씩 내려갔다. 그림과 계속 맞도록 그때 기준선을 저장해 두고 쓴다.
    # 새 시즌 카드처럼 기준선을 다시 정할 때만 파일을 지우고 돌린다.
    if CURVE_FILE.exists():
        curve = [tuple(k) for k in load(CURVE_FILE)["knots"]]
    else:
        curve = build_curve(pop)
        CURVE_FILE.write_text(json.dumps({"note": "카드 OVR 기준선 (build_cards.py 가 만든 것, 지우면 다시 만든다)", "knots": curve}, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
    live, skipped = live_cards(players, teams, curve, ids)
    legends, notes = legend_cards(curve, ids)
    newu, notes2 = new_uniform_cards(players, teams, curve)
    moments, notes3 = moment_cards(players, teams, curve)
    notes += notes2 + notes3
    cards = live + legends + newu + moments
    for c in cards:
        if (c["series"], c["nameKo"]) in CARD_POS:
            c["primaryPosition"], pos = CARD_POS[(c["series"], c["nameKo"])]
            c["positions"] = dict(pos)
    seen = set()
    for c in cards:
        if c["cardId"] in seen:
            raise SystemExit(f"카드 id 중복: {c['cardId']}")
        seen.add(c["cardId"])
    add_body(cards, pdata)
    for c in cards:
        c.update({k: v for k, v in MOMENT_REAL.get((c["series"], c["nameKo"]), {}).items() if k in c})
    # 이미 나온 카드 값 고정 (card_fix.json): 계산 방식이 바뀌어도 그림의 OVR·시세와 맞는 값을 그대로 둔다
    fix = load(OUT / "card_fix.json")["cards"] if (OUT / "card_fix.json").exists() else {}
    for c in cards:
        for k, v in fix.get(c["cardId"], {}).items():
            if k == "nameKo":
                continue
            if v is None:
                c.pop(k, None)
            else:
                c[k] = v
    # 시리즈별 폴더: cards/<시리즈>/cards.json, 목록은 cards/series.json (사용자 지시 2026-12-19)
    OUT.mkdir(parents=True, exist_ok=True)
    index = []
    for s in SERIES:
        part = [c for c in cards if c["series"] == s["id"]]
        d = OUT / s["id"]
        d.mkdir(exist_ok=True)
        if (d / "cards.json").exists():  # 이미 있던 카드는 예전 순서 그대로, 새 카드는 뒤에 (팩 뽑기 순서가 바뀌지 않게)
            old = {c["cardId"]: i for i, c in enumerate(load(d / "cards.json")["cards"])}
            part.sort(key=lambda c: old.get(c["cardId"], len(old)))
        doc = {"_note": "다이아몬드 클럽 카드 (docs/31). tools/datapack/build_cards.py 로 만든다. 카드 OVR 은 고정. "
                        "symbol 은 data/cards/ 아래 이미지 (커밋하지 않음).",
               "series": s, "cards": part}
        (d / "cards.json").write_text(json.dumps(doc, ensure_ascii=False, indent=1) + "\n", encoding="utf-8", newline="\n")
        index.append(dict(s, count=len(part), file=f"{s['id']}/cards.json"))
    (OUT / "series.json").write_text(json.dumps({"_note": "시리즈 목록. 카드 id = kbo:card:<시리즈>:p<선수 번호>",
                                                 "population": len(pop), "series": index},
                                                ensure_ascii=False, indent=1) + "\n", encoding="utf-8", newline="\n")
    (OUT / "season1.json").write_text(json.dumps(season1_doc(cards), ensure_ascii=False, indent=1) + "\n",
                                      encoding="utf-8", newline="\n")
    by = {}
    for c in cards:
        by.setdefault(c["series"], {}).setdefault(c["tierKo"], 0)
        by[c["series"]][c["tierKo"]] += 1
    print(f"카드 {len(cards)}장 → {OUT.relative_to(ROOT)}")
    for s, v in by.items():
        print(f"  {s}: {sum(v.values())}장 {v}")
    print(f"  뺀 선수: {skipped}")
    print(f"  심볼 없는 카드: {sum(1 for c in cards if not c['symbol'])}")
    for n in notes:
        print("  주의:", n)


if __name__ == "__main__":
    main()

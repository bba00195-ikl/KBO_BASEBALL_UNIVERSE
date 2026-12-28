"""미국(MLB·트리플A) 기록 → KBO 기록 환산 (2026-12-15, 사용자 지시)

방법
1. KBO 에서 뛴 외국인(미국 출신 경력)마다 KBO 입단 직전 3시즌의 MLB·트리플A 기록과 KBO 첫 2시즌 기록을 모은다.
   선수 확인은 MLB Stats API 검색 결과의 생년월일이 KBO 프로필 생년월일과 같은지로 한다.
2. 지표별로 (KBO 비율) / (미국 비율) 을 레벨(MLB, 트리플A)마다 선수 전체 합산으로 구한다 (= 표본 가중 평균).
   타자: 삼진%, 볼넷+사구%, 홈런%, 순장타(ISO), 인플레이 타율(BABIP)
   투수: 삼진%, 볼넷+사구%, 홈런%, 인플레이 피안타율, 평균자책점
3. 신규 외국인의 최근 3시즌 미국 기록에 같은 비율을 곱해 예상 KBO 비율을 만들고,
   빌더가 KBO 선수와 똑같이 능력치를 계산하도록 가상의 KBO 1시즌 기록(타자 400타석, 선발 550타자, 구원 250타자)으로 바꾼다.

입력: data/raw/kbo_2026/players.json (KBO 기록·생년월일)
출력: data/raw/kbo_foreign/mlb_cache/*.json, data/raw/kbo_foreign/translation.json
"""
import json
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "data" / "raw" / "kbo_2026"
OUT = ROOT / "data" / "raw" / "kbo_foreign"
CACHE = OUT / "mlb_cache"
API = "https://statsapi.mlb.com/api/v1"
LEVELS = {1: "MLB", 11: "AAA"}

# KBO 표기 → 영문 이름 (구단, KBO 이름). 생년월일로 동명이인을 거른다.
PAST = {
    ("SS", "디아즈"): "Lewin Diaz", ("SS", "보스"): "Austin Voth", ("SS", "오러클린"): "Jack O'Loughlin",
    ("SS", "페덱"): "Chris Paddack", ("SS", "후라도"): "Ariel Jurado",
    ("KT", "대니엘"): "Davis Daniel", ("KT", "로건"): "Logan Allen", ("KT", "보쉴리"): "Caleb Boushley",
    ("KT", "사우어"): "Matt Sauer", ("KT", "힐리어드"): "Sam Hilliard",
    ("HT", "네일"): "James Naile", ("HT", "아데를린"): "Aderlin Rodriguez", ("HT", "올러"): "Adam Oller",
    ("HT", "카스트로"): "Harold Castro",
    ("LG", "리오스"): "Yacksel Rios", ("LG", "오스틴"): "Austin Dean", ("LG", "치리노스"): "Yonny Chirinos",
    ("LG", "카라스코"): "Carlos Carrasco", ("LG", "톨허스트"): "Anders Tolhurst",
    ("OB", "벤자민"): "Wes Benjamin", ("OB", "세베리노"): "Yunior Severino", ("OB", "잭로그"): "Zach Logue",
    ("OB", "카메론"): "Daz Cameron", ("OB", "플렉센"): "Chris Flexen",
    ("SK", "마드리스"): "Bligh Madris", ("SK", "베니지아노"): "Anthony Veneziano", ("SK", "아빌라"): "Pedro Avila",
    ("SK", "에레디아"): "Guillermo Heredia", ("SK", "해치"): "Thomas Hatch", ("SK", "화이트"): "Mitch White",
    ("LT", "레이예스"): "Victor Reyes", ("LT", "로드리게스"): "Elvin Rodriguez", ("LT", "비슬리"): "Jeremy Beasley",
    ("NC", "라일리"): "Riley Thompson", ("NC", "버하겐"): "Drew VerHagen", ("NC", "블레인"): "Blaine Crim",
    ("NC", "클레빈저"): "Mike Clevinger", ("NC", "테일러"): "Curtis Taylor",
    ("HH", "에르난데스"): "Wilkel Hernandez", ("HH", "짐머맨"): "Bruce Zimmermann", ("HH", "쿠싱"): "Jack Cushing",
    ("HH", "페라자"): "Yonathan Perlaza", ("HH", "화이트"): "Owen White",
    ("WO", "데이비슨"): "Matt Davidson", ("WO", "로젠버그"): "Kenny Rosenberg", ("WO", "브룩스"): "Trenton Brooks",
    ("WO", "알칸타라"): "Raul Alcantara", ("WO", "와일스"): "Nathan Wiles", ("WO", "히우라"): "Keston Hiura",
}

# 2027 신규 외국인 (KBO 이름 → 영문, 생년). 일본 출신(이와시타·후쿠타니)은 미국 기록이 없어 제외 → 계약 총액 추정 유지
NEW = {
    "벡": ("Tristan Beck", "1996"), "수아레즈": ("Jose Suarez", "1998"), "리처드슨": ("Lyon Richardson", "2000"),
    "하인즈": ("Rece Hinds", "2000"), "왓슨": ("Troy Watson", "1997"), "숄턴스": ("Jesse Scholtens", "1994"),
    "소프": ("Lewis Thorpe", "1995"),
    "마타": ("Bryan Mata", "1999"), "비벤스": ("Spencer Bivens", "1994"), "로클리어": ("Tyler Locklear", "2000"),
    "알렉산더": ("Jason Alexander", "1993"), "페어차일드": ("Stuart Fairchild", "1996"),  # 2026-12-18 사용자 지시
    "줄리엔": ("Edouard Julien", "1999"),  # NC 블레인 대체 (2026-12-18 사용자 지시)
    "로렌젠": ("Michael Lorenzen", "1992"),  # KT 로건 대체 (2026-12-22 사용자 지시)
    "우드포드": ("Jake Woodford", "1996"),  # NC 테일러 대체 (2026-12-28 사용자 지시)
    # 국내 선수지만 KBO 기록 없이 미국 기록만 있는 선수: 같은 환산 비율을 쓴다 (2026-12-18 사용자 지시)
    "최지만": ("Ji Man Choi", "1991"),
}


def get(url):
    key = urllib.parse.quote(url.replace(API, ""), safe="")[:180]
    path = CACHE / f"{key}.json"
    if path.exists():
        return json.loads(path.read_text(encoding="utf-8"))
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    data = json.loads(urllib.request.urlopen(req, timeout=30).read())
    path.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
    time.sleep(0.3)
    return data


def find_person(name, birth_prefix):
    r = get(f"{API}/people/search?names={urllib.parse.quote(name)}&sportIds=1,11,12,13,14")
    cands = [p for p in r.get("people", []) if p.get("birthDate", "").startswith(birth_prefix)]
    return cands[0] if cands else None


def us_lines(pid, group):
    out = []
    for sport_id in LEVELS:
        s = get(f"{API}/people/{pid}/stats?stats=yearByYear&group={group}&sportId={sport_id}")
        for sp in (s.get("stats") or [{}])[0].get("splits", []):
            if sp.get("sport", {}).get("id") == sport_id and "team" in sp:  # 팀 단위 줄만 (합계 줄 제외)
                out.append((int(str(sp["season"]).split(".")[0]), LEVELS[sport_id], sp["stat"]))  # "2018.1" 같은 표기도 있다
    return out


def ip_of(s):
    v = str(s.get("inningsPitched", "0"))
    w, _, f = v.partition(".")
    return int(w or 0) + int(f or 0) / 3.0


def hit_counts_us(st):
    return {"PA": st.get("plateAppearances", 0), "AB": st.get("atBats", 0), "H": st.get("hits", 0),
            "2B": st.get("doubles", 0), "3B": st.get("triples", 0), "HR": st.get("homeRuns", 0),
            "BB": st.get("baseOnBalls", 0) + st.get("intentionalWalks", 0) * 0, "HBP": st.get("hitByPitch", 0),
            "SO": st.get("strikeOuts", 0)}


def pit_counts_us(st):
    return {"TBF": st.get("battersFaced", 0), "SO": st.get("strikeOuts", 0), "BB": st.get("baseOnBalls", 0),
            "HBP": st.get("hitByPitch", 0), "HR": st.get("homeRuns", 0), "H": st.get("hits", 0),
            "IP": ip_of(st), "ER": st.get("earnedRuns", 0), "G": st.get("gamesPlayed", 0),
            "GS": st.get("gamesStarted", 0)}


def add(a, b):
    for k, v in b.items():
        a[k] = a.get(k, 0) + (v or 0)
    return a


# 비율: (분자, 분모) 계산 함수
HIT_M = {
    "k": lambda c: (c["SO"], c["PA"]),
    "bb": lambda c: (c["BB"] + c["HBP"], c["PA"]),
    "hr": lambda c: (c["HR"], c["PA"]),
    "iso": lambda c: (c["2B"] + 2 * c["3B"] + 3 * c["HR"], c["AB"]),
    "babip": lambda c: (c["H"] - c["HR"], c["AB"] - c["SO"] - c["HR"]),
}
PIT_M = {
    "k": lambda c: (c["SO"], c["TBF"]),
    "bb": lambda c: (c["BB"] + c["HBP"], c["TBF"]),
    "hr": lambda c: (c["HR"], c["TBF"]),
    "h": lambda c: (c["H"] - c["HR"], c["TBF"] - c["SO"] - c["BB"] - c["HBP"] - c["HR"]),
    "era": lambda c: (9 * c["ER"], c["IP"]),
}


def rate(m, c):
    n, d = m(c)
    return n / d if d > 0 else None


def recent_counts(pid, kind, years=3):
    """최근 years 시즌의 레벨별(MLB, AAA) 합산 기록."""
    lines = us_lines(pid, "pitching" if kind == "P" else "hitting")
    last = max([s for s, _, _ in lines], default=2026)
    lv_c = {}
    for season, lv, st in lines:
        if season > last - years:
            add(lv_c.setdefault(lv, {}), pit_counts_us(st) if kind == "P" else hit_counts_us(st))
    return lv_c


def predict(lv_c, kind, ratios, prior=None):
    """레벨별 미국 기록 → 예상 KBO 비율. 표본이 적으면 과거 외국인 평균 쪽으로 당긴다.
    prior: {레벨: {지표: 비율}} 을 주면 그 평균 쪽으로 당긴다 (시장 후보는 트리플A 리그 평균)."""
    M = PIT_M if kind == "P" else HIT_M
    den = "TBF" if kind == "P" else "PA"
    pred = {}
    for m, f in M.items():
        acc, w = 0.0, 0.0
        for lv, c in lv_c.items():
            rt = ratios.get(kind, {}).get(lv)
            if not rt or c.get(den, 0) <= 0:
                continue
            n, d = f(c)
            avg = (prior or {}).get(lv, {}).get(m, rt["usAvg"][m])
            k = 250 if m != "era" else 120  # 미국 표본이 적으면 외국인 평균 쪽으로
            reg_rate = (n + avg * k) / (d + k)
            acc += c[den] * reg_rate * rt[m]
            w += c[den]
        pred[m] = round(acc / w, 4) if w else None
    return pred


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    CACHE.mkdir(parents=True, exist_ok=True)
    raw = json.loads((RAW / "players.json").read_text(encoding="utf-8"))
    by_key = {(r["org"], r["profile"]["name"]): r for r in raw}

    # ---- 1. 과거 외국인: 미국(입단 직전 3시즌) vs KBO(첫 2시즌)
    pool = {"H": {lv: [{}, {}] for lv in LEVELS.values()}, "P": {lv: [{}, {}] for lv in LEVELS.values()}}
    table = []
    for (org, kname), ename in PAST.items():
        r = by_key.get((org, kname))
        if not r or not r.get("top"):
            table.append({"name": kname, "skip": "KBO 기록 없음"})
            continue
        birth = r["profile"].get("birth", "")
        person = find_person(ename, birth)
        if not person:
            table.append({"name": kname, "eng": ename, "skip": f"MLB 검색에서 생년월일 {birth} 일치 없음"})
            continue
        kind = r["kind"]
        first = min(t["year"] for t in r["top"])
        kbo = {}
        for t in r["top"]:
            if t["year"] < first + 2:
                if kind == "H":
                    add(kbo, {k: t.get(k, 0) for k in ("PA", "AB", "H", "2B", "3B", "HR", "BB", "HBP", "SO")})
                else:
                    add(kbo, {k: t.get(k, 0) for k in ("TBF", "SO", "BB", "HBP", "HR", "H", "IP", "ER")})
        need = kbo.get("PA" if kind == "H" else "TBF", 0)
        if need < 100:
            table.append({"name": kname, "eng": ename, "skip": f"KBO 표본 부족 {need}"})
            continue
        row = {"name": kname, "eng": ename, "kind": kind, "kboFirst": first, "kbo": kbo, "us": {}}
        for season, lv, st in us_lines(person["id"], "hitting" if kind == "H" else "pitching"):
            if first - 3 <= season < first:
                add(row["us"].setdefault(lv, {}), hit_counts_us(st) if kind == "H" else pit_counts_us(st))
        for lv, c in row["us"].items():
            if c.get("PA" if kind == "H" else "TBF", 0) >= 100:
                add(pool[kind][lv][0], c)
                add(pool[kind][lv][1], kbo)
        table.append(row)

    ratios = {}
    for kind, M in (("H", HIT_M), ("P", PIT_M)):
        for lv in LEVELS.values():
            us, kb = pool[kind][lv]
            if not us:
                continue
            ratios.setdefault(kind, {})[lv] = {
                "n": us.get("PA" if kind == "H" else "TBF", 0),
                **{m: round(rate(f, kb) / rate(f, us), 3) for m, f in M.items() if rate(f, us)},
                "usAvg": {m: round(rate(f, us), 4) for m, f in M.items()},
            }

    # ---- 2. 신규 외국인 예상 KBO 기록
    preds = {}
    for kname, (ename, by) in NEW.items():
        person = find_person(ename, by)
        if not person:
            preds[kname] = {"eng": ename, "skip": "MLB 검색 실패"}
            continue
        kind = "P" if person.get("primaryPosition", {}).get("abbreviation") == "P" else "H"
        den = "TBF" if kind == "P" else "PA"
        lv_c = recent_counts(person["id"], kind)
        pred = predict(lv_c, kind, ratios)
        starter = False
        if kind == "P":
            g = sum(c.get("G", 0) for c in lv_c.values())
            gs = sum(c.get("GS", 0) for c in lv_c.values())
            starter = g > 0 and gs / g >= 0.5
        preds[kname] = {"eng": ename, "mlbId": person["id"], "birth": person.get("birthDate"),
                        "throws": person.get("pitchHand", {}).get("code"), "bats": person.get("batSide", {}).get("code"),
                        "height": person.get("height"), "kind": kind, "starter": starter,
                        "usSample": {lv: c.get(den, 0) for lv, c in lv_c.items()}, "pred": pred}

    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / "translation.json").write_text(json.dumps({"ratios": ratios, "past": table, "new": preds},
                                                     ensure_ascii=False, indent=1), encoding="utf-8")
    print("== 환산 비율 (KBO / 미국, 1보다 크면 KBO에서 더 높음)")
    for kind, lvs in ratios.items():
        for lv, rt in lvs.items():
            print(" ", "타자" if kind == "H" else "투수", lv, {k: v for k, v in rt.items() if k != "usAvg"})
    used = [t for t in table if "skip" not in t]
    print(f"== 비교 선수 {len(used)}명, 제외 {len(table) - len(used)}명")
    for t in table:
        if "skip" in t:
            print("  제외:", t["name"], t.get("eng", ""), t["skip"])
    print("== 신규 외국인 예상 KBO 비율")
    for k, v in preds.items():
        print(" ", k, v.get("eng"), v.get("kind"), "선발" if v.get("starter") else "", v.get("usSample"), v.get("pred"), v.get("skip", ""))


if __name__ == "__main__":
    main()

"""외국인 시장 후보 목록 (docs/30, 2026-12-19 사용자 승인)

미주권 (일반 외국인 3명 자리)
  2026 트리플A에서 타자 150타석 / 투수 40이닝 이상 뛰었고, 지금 MLB 40인 명단에 없고,
  2027 시즌 나이 24~34세이고, KBO 팩에 이미 있는 선수가 아닌 선수.
  능력치는 foreign_translate.py 의 미국→KBO 환산 비율로 예상 KBO 비율을 만든다.

입력: MLB Stats API (data/raw/kbo_foreign/mlb_cache 에 캐시), data/raw/kbo_foreign/translation.json (환산 비율)
출력: data/raw/kbo_foreign/pool_2027.json
"""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import foreign_translate as ft  # noqa: E402

OUT = ft.OUT / "pool_2027.json"
SEASON = 2026
MIN_PA, MIN_IP = 150, 40.0
# 2027 시즌 나이 (2027 − 출생 연도). 25세 이하는 구단이 놓지 않는 유망주라 뺀다 (2026-12-19 1차 결과 검토)
AGE_MIN, AGE_MAX = 26, 34


def cm(h):
    m = re.match(r"(\d+)' (\d+)", h or "")
    return round((int(m.group(1)) * 12 + int(m.group(2))) * 2.54) if m else None


def forty_man():
    ids = set()
    for t in ft.get(f"{ft.API}/teams?sportId=1&season={SEASON}")["teams"]:
        for r in ft.get(f"{ft.API}/teams/{t['id']}/roster?rosterType=40Man").get("roster", []):
            ids.add(r["person"]["id"])
    return ids


def aaa_season(group):
    """선수별 2026 트리플A 합산 (여러 구단에서 뛴 선수는 더한다)."""
    splits = ft.get(f"{ft.API}/stats?stats=season&group={group}&sportId=11&season={SEASON}&playerPool=ALL&limit=3000")
    out = {}
    for sp in splits["stats"][0]["splits"]:
        pid = sp["player"]["id"]
        c = ft.pit_counts_us(sp["stat"]) if group == "pitching" else ft.hit_counts_us(sp["stat"])
        row = out.setdefault(pid, {"c": {}, "teams": []})
        ft.add(row["c"], c)
        row["teams"].append(sp.get("team", {}).get("name", ""))
        if group == "hitting":
            row["c"]["SB"] = row["c"].get("SB", 0) + sp["stat"].get("stolenBases", 0)
    return out


def people(ids):
    info = {}
    ids = sorted(ids)
    for i in range(0, len(ids), 100):
        chunk = ",".join(str(x) for x in ids[i:i + 100])
        for p in ft.get(f"{ft.API}/people?personIds={chunk}&hydrate=currentTeam")["people"]:
            info[p["id"]] = p
    return info


def norm(name):
    import unicodedata
    s = unicodedata.normalize("NFKD", name or "")
    return "".join(ch for ch in s if not unicodedata.combining(ch)).lower().replace(".", "").strip()


def known():
    """KBO 팩에 이미 있거나 KBO에서 뛴 외국인 (MLB 번호와 영문 이름). past 표에는 번호가 없어 이름으로도 거른다."""
    tr = json.loads((ft.OUT / "translation.json").read_text(encoding="utf-8"))
    ids = {v.get("mlbId") for v in tr["new"].values()} - {None}
    names = {norm(v.get("eng")) for v in tr["new"].values()} | {norm(v.get("eng")) for v in tr["past"]}
    names |= {norm(e) for e in ft.PAST.values()} | {norm(e) for e, _ in ft.NEW.values()}
    return ids, names - {""}


def aaa_prior(hit, pit):
    """트리플A 리그 평균 비율. 표본이 적은 후보를 과거 KBO 외국인 평균(성공해서 뽑힌 선수들)이 아니라
    트리플A 평균 쪽으로 당기기 위해 쓴다 (2026-12-19 1차 결과: 표본 적은 선수가 과대평가됨)."""
    out = {}
    for kind, rows, M in (("H", hit, ft.HIT_M), ("P", pit, ft.PIT_M)):
        tot = {}
        for r in rows.values():
            ft.add(tot, r["c"])
        out[kind] = {"AAA": {m: f(tot)[0] / f(tot)[1] for m, f in M.items()}}
    return out


def americas(ratios):
    on40 = forty_man()
    skip_ids, skip_names = known()
    hit, pit = aaa_season("hitting"), aaa_season("pitching")
    prior = aaa_prior(hit, pit)
    cand = {}
    for pid, r in hit.items():
        if r["c"].get("PA", 0) >= MIN_PA:
            cand[pid] = ("H", r)
    for pid, r in pit.items():
        if r["c"].get("IP", 0) >= MIN_IP and pid not in cand:
            cand[pid] = ("P", r)
    info = people(cand.keys())
    pool, dropped = [], {"40인": 0, "나이": 0, "KBO": 0}
    for pid, (kind, r) in cand.items():
        p = info.get(pid, {})
        age = 2027 - int(p.get("birthDate", "1900")[:4])
        if pid in on40:
            dropped["40인"] += 1
            continue
        if not AGE_MIN <= age <= AGE_MAX:
            dropped["나이"] += 1
            continue
        if pid in skip_ids or norm(p.get("fullName")) in skip_names:
            dropped["KBO"] += 1
            continue
        if "korea" in (p.get("birthCountry") or "").lower():
            dropped["한국 국적"] = dropped.get("한국 국적", 0) + 1  # 해외파 국내 선수는 드래프트로만 들어온다
            continue
        lv_c = ft.recent_counts(pid, kind)
        pred = ft.predict(lv_c, kind, ratios, prior[kind])
        if any(v is None for v in pred.values()):
            continue
        c = r["c"]
        starter = False
        if kind == "P":
            g = sum(x.get("G", 0) for x in lv_c.values())
            gs = sum(x.get("GS", 0) for x in lv_c.values())
            starter = g > 0 and gs / g >= 0.5
            line = {"G": c["G"], "GS": c["GS"], "IP": round(c["IP"], 1), "ERA": round(9 * c["ER"] / c["IP"], 2),
                    "SO": c["SO"], "BB": c["BB"], "HR": c["HR"]}
        else:
            ab = max(1, c["AB"])
            obp_d = max(1, c["AB"] + c["BB"] + c["HBP"])
            tb = c["H"] + c["2B"] + 2 * c["3B"] + 3 * c["HR"]
            line = {"PA": c["PA"], "AVG": round(c["H"] / ab, 3), "OBP": round((c["H"] + c["BB"] + c["HBP"]) / obp_d, 3),
                    "SLG": round(tb / ab, 3), "HR": c["HR"], "SB": c.get("SB", 0), "SO": c["SO"], "BB": c["BB"]}
        pool.append({
            "region": "americas", "mlbId": pid, "eng": p.get("fullName"), "birth": p.get("birthDate"),
            "country": p.get("birthCountry"), "throws": p.get("pitchHand", {}).get("code"),
            "bats": p.get("batSide", {}).get("code"), "height": cm(p.get("height")),
            "weight": round(p["weight"] * 0.4536) if p.get("weight") else None,
            "pos": p.get("primaryPosition", {}).get("abbreviation"), "kind": kind, "starter": starter,
            "team2026": " / ".join(dict.fromkeys(r["teams"])), "league2026": "AAA", "line2026": line,
            "usSample": {lv: x.get("TBF" if kind == "P" else "PA", 0) for lv, x in lv_c.items()}, "pred": pred,
        })
    return pool, dropped, len(cand)


# ---------------------------------------------------------------- 아시아권 (아시아쿼터 1명 자리)
# docs/30 §3.2: NPB 2군 위주, 1군에 자리 잡지 못한 선수. ABL 은 호주 국적만.
ASIA_MIN_PA, ASIA_MIN_IP = 100, 30.0          # 2026 NPB 1·2군 합계
ASIA_FIRST_PA, ASIA_FIRST_IP = 150, 40.0      # 2026 NPB 1군이 이보다 많으면 자리 잡은 선수라 뺀다
# 최근 3시즌(2024~2026) NPB 1군 합계가 이보다 많아도 뺀다. 2026년에 다쳐서 1군 기록이 적었던 주전급
# (요미우리 마무리 오타 타이세이, 선발 야마사키 이오리 등)이 2026-12-19 1차 결과 맨 위에 올라와서 넣었다.
ASIA_FIRST3_PA, ASIA_FIRST3_TBF = 400, 400
ABL_MIN_PA, ABL_MIN_IP = 60, 20.0             # 최근 두 ABL 시즌 합계 (ABL 은 40경기라 기준을 낮춘다)
ASIA_AGE_MIN, ASIA_AGE_MAX = 24, 34           # 2026 아시아쿼터 선수들이 24~32세


def _cjk(s):
    return any("一" <= ch <= "鿿" for ch in s or "")


def asia_levels(kind, st_by_player, abl):
    """레벨별 리그 평균 (회귀 기준) {NPB1, NPB2, ABL: {지표: 비율}}"""
    M = ft.PIT_M if kind == "P" else ft.HIT_M
    tot = {"NPB1": {}, "NPB2": {}, "ABL": {}}
    for (name, k), ys in st_by_player.items():
        if k == kind:
            for y, lv in ys.items():
                for n, c in lv.items():
                    ft.add(tot[f"NPB{n}"], c)
    for ys in abl.values():
        for c in ys.values():
            ft.add(tot["ABL"], c)
    return {lv: {m: f(c)[0] / f(c)[1] for m, f in M.items() if f(c)[1]} for lv, c in tot.items() if c}


def asia():
    import foreign_asia as fa
    import foreign_npb as npb
    roster, st = fa.collect()
    pl = fa.by_player(st)
    rt = json.loads(fa.OUT.read_text(encoding="utf-8"))["ratios"]
    taken = known_asia()
    fpos = {}
    for y in (2024, 2025, 2026):
        for t in npb.TEAMS:
            for nm, d in npb.fielding(y, t).items():
                for p, g in d.items():
                    fpos.setdefault(nm, {})[p] = fpos.setdefault(nm, {}).get(p, 0) + g
    pool, dropped = [], {}

    def drop(why):
        dropped[why] = dropped.get(why, 0) + 1

    abl = {k: fa.abl_season_all(k) for k in ("H", "P")}
    ratios = {}
    for kind in ("H", "P"):
        avg = asia_levels(kind, pl, abl[kind])
        ratios[kind] = {lv: {**rt[kind][lv], "usAvg": avg[lv]} for lv in ("NPB1", "NPB2", "ABL") if lv in rt[kind]}

    # NPB
    for r in roster.values():
        kind = "P" if r["group"] == "PITCHERS" else "H"
        den, need, first = ("TBF", ASIA_MIN_IP, ASIA_FIRST_IP) if kind == "P" else ("PA", ASIA_MIN_PA, ASIA_FIRST_PA)
        key = "IP" if kind == "P" else "PA"
        ys = pl.get((r["eng"], kind), {})
        y26 = ys.get(2026, {})
        tot26 = y26.get(1, {}).get(key, 0) + y26.get(2, {}).get(key, 0)
        if tot26 < need:
            continue
        if not _cjk(r["jp"]):
            # 일본어 명단 이름이 가타카나뿐이면 외국인 (로마자만 보면 Moretta, Dauri 처럼 일본식으로 보이는 이름이 있다)
            drop("미주권 외국인")
            continue
        if not fa.is_japanese_family(r["eng"]):
            # NPB의 대만 선수는 NPB 외국인 등록으로 큰 계약을 하고 온 선수들이라 (쉬뤄시, 구린뤼양) 후보에서 뺀다
            drop("NPB 외국인 등록(대만)")
            continue
        age = 2027 - int((r["birth"] or "1900")[:4])
        if not ASIA_AGE_MIN <= age <= ASIA_AGE_MAX:
            drop("나이")
            continue
        first3 = sum(ys.get(y, {}).get(1, {}).get(den, 0) for y in (2024, 2025, 2026))
        if y26.get(1, {}).get(key, 0) >= first or first3 >= (ASIA_FIRST3_TBF if kind == "P" else ASIA_FIRST3_PA):
            drop("1군 주전")
            continue
        if r["birth"] in taken:
            drop("KBO")
            continue
        lv_c = {}
        for y, lv in ys.items():
            if y >= 2024:
                for n, c in lv.items():
                    ft.add(lv_c.setdefault(f"NPB{n}", {}), c)
        pred = ft.predict(lv_c, kind, ratios)
        if any(v is None for v in pred.values()):
            continue
        c1, c2 = y26.get(1, {}), y26.get(2, {})
        c = ft.add(ft.add({}, c1), c2)
        starter = False
        if kind == "P":
            g = sum(x.get("G", 0) for x in lv_c.values())
            ip = sum(x.get("IP", 0) for x in lv_c.values())
            starter = g > 0 and ip / g >= 3.0
            line = {"G": c["G"], "IP": round(c["IP"], 1), "ERA": round(9 * c["ER"] / c["IP"], 2) if c["IP"] else None,
                    "SO": c["SO"], "BB": c["BB"], "HR": c["HR"], "IP1": round(c1.get("IP", 0), 1)}
            pos = "P"
        else:
            ab = max(1, c["AB"])
            tb = c["H"] + c["2B"] + 2 * c["3B"] + 3 * c["HR"]
            line = {"PA": c["PA"], "AVG": round(c["H"] / ab, 3),
                    "OBP": round((c["H"] + c["BB"] + c["HBP"]) / max(1, c["AB"] + c["BB"] + c["HBP"]), 3),
                    "SLG": round(tb / ab, 3), "HR": c["HR"], "SB": c.get("SB", 0), "SO": c["SO"], "BB": c["BB"],
                    "PA1": c1.get("PA", 0)}
            f = {p: g for p, g in fpos.get(r["jp"], {}).items() if p != "P"}
            default = {"CATCHERS": "C", "INFIELDERS": "2B", "OUTFIELDERS": "OF"}.get(r["group"], "OF")
            pos = max(f, key=f.get) if f else default  # 1군 수비 기록이 없으면 명단 묶음으로 (내야는 2루로 가정)
        pool.append({
            "region": "asia", "npbId": r["npbId"], "eng": fa.us_name(r["eng"]), "romaji": r["eng"], "jp": r["jp"],
            "birth": r["birth"],
            "country": "Japan" if fa.is_japanese_family(r["eng"]) else "Taiwan", "throws": r["throws"], "bats": r["bats"],
            "height": r["height"], "weight": r["weight"], "pos": pos, "posGuess": kind == "H" and not fpos.get(r["jp"]),
            "kind": kind, "starter": starter, "team2026": npb.TEAM_KO[r["team"]] + (" (육성)" if r["ikusei"] else ""),
            "league2026": "NPB2" if c2.get(key, 0) >= c1.get(key, 0) else "NPB1", "line2026": line,
            "usSample": {lv: x.get(den, 0) for lv, x in lv_c.items()}, "pred": pred, "note": r["note"],
        })

    # ABL (호주 국적). 투타를 모두 한 선수는 표본이 큰 쪽 하나만 넣는다.
    def abl_n(kind, pid):
        ys = abl[kind].get(pid, {})
        return sum(ys.get(y, {}).get("TBF" if kind == "P" else "PA", 0) for y in (2025, 2026))
    for kind in ("H", "P"):
        den, key, need = ("TBF", "IP", ABL_MIN_IP) if kind == "P" else ("PA", "PA", ABL_MIN_PA)
        on40 = forty_man()
        info = people(abl[kind].keys())
        for pid, ys in abl[kind].items():
            recent = {}
            for y in (2025, 2026):
                ft.add(recent, ys.get(y, {}))
            if recent.get(key, 0) < need:
                continue
            other = "H" if kind == "P" else "P"
            if abl_n(other, pid) > abl_n(kind, pid):
                continue
            p = info.get(pid, {})
            if "australia" not in (p.get("birthCountry") or "").lower():
                drop("ABL 호주 국적 아님")
                continue
            age = 2027 - int(p.get("birthDate", "1900")[:4])
            if not ASIA_AGE_MIN <= age <= ASIA_AGE_MAX:
                drop("나이")
                continue
            if pid in on40:
                drop("40인")
                continue
            if p.get("birthDate") in taken:
                drop("KBO")
                continue
            lv_c = {"ABL": {}}
            for y in (2024, 2025, 2026):
                ft.add(lv_c["ABL"], ys.get(y, {}))
            pred = ft.predict(lv_c, kind, ratios)
            if any(v is None for v in pred.values()):
                continue
            c = recent
            starter = False
            if kind == "P":
                starter = c.get("G", 0) > 0 and c.get("GS", 0) / c["G"] >= 0.5
                line = {"G": c["G"], "GS": c["GS"], "IP": round(c["IP"], 1), "ERA": round(9 * c["ER"] / c["IP"], 2),
                        "SO": c["SO"], "BB": c["BB"], "HR": c["HR"]}
            else:
                ab = max(1, c["AB"])
                tb = c["H"] + c["2B"] + 2 * c["3B"] + 3 * c["HR"]
                line = {"PA": c["PA"], "AVG": round(c["H"] / ab, 3),
                        "OBP": round((c["H"] + c["BB"] + c["HBP"]) / max(1, c["AB"] + c["BB"] + c["HBP"]), 3),
                        "SLG": round(tb / ab, 3), "HR": c["HR"], "SO": c["SO"], "BB": c["BB"]}
            pool.append({
                "region": "asia", "mlbId": pid, "eng": p.get("fullName"), "birth": p.get("birthDate"),
                "country": "Australia", "throws": p.get("pitchHand", {}).get("code"),
                "bats": p.get("batSide", {}).get("code"), "height": cm(p.get("height")),
                "weight": round(p["weight"] * 0.4536) if p.get("weight") else None,
                "pos": p.get("primaryPosition", {}).get("abbreviation"), "kind": kind, "starter": starter,
                "team2026": "ABL", "league2026": "ABL", "line2026": line,
                "usSample": {"ABL": lv_c["ABL"].get(den, 0)}, "pred": pred,
            })
    return pool, dropped


# 일본어 로마자 → 한글. 이 팩의 기존 일본 선수 표기(타카다, 토다, 후쿠타니)처럼 첫소리도 거센소리로 적고,
# 긴소리는 적지 않으며(오타니), つ 는 '쓰', ん 은 받침 ㄴ, 겹자음(っ)은 받침 ㅅ 으로 적는다.
_KANA = {
    "": "아이우에오", "k": "카키쿠케코", "g": "가기구게고", "s": "사시스세소", "z": "자지즈제조",
    "t": "타치쓰테토", "d": "다지즈데도", "n": "나니누네노", "h": "하히후헤호", "b": "바비부베보",
    "p": "파피푸페포", "m": "마미무메모", "r": "라리루레로", "y": "야이유에요", "w": "와이우에오",
    "f": "파피후페포", "j": "자지주제조",
}
_YOON = {"ky": "캬큐쿄", "gy": "갸규교", "sh": "샤슈쇼", "ch": "차추초", "ny": "냐뉴뇨", "hy": "햐휴효",
         "by": "뱌뷰뵤", "py": "퍄퓨표", "my": "먀뮤묘", "ry": "랴류료", "j": "자주조"}


def _batchim(s, final):
    if not s:
        return s
    c = ord(s[-1]) - 0xAC00
    if c < 0 or c % 28:
        return s
    return s[:-1] + chr(0xAC00 + c + final)


def jp_word_ko(w):
    w = w.lower().replace("ō", "o").replace("ū", "u")
    out, i = "", 0
    while i < len(w):
        rest = w[i:]
        # 긴소리: o 뒤 u/o/h, u 뒤 u, (a 뒤 a, i 뒤 i, e 뒤 e)
        if out and i > 0 and ((w[i - 1] == "o" and rest[0] in "uoh" and (rest[0] != "h" or len(rest) == 1 or rest[1] not in "aiueo"))
                              or (w[i - 1] == rest[0] and rest[0] == "u")):  # 이이무라처럼 ii 는 그대로 적는다
            if not (w[i - 1] == "o" and rest[0] == "u" and len(rest) > 1 and rest[1] in "aiueo"):
                i += 1
                continue
        if rest[0] == "n" and (len(rest) == 1 or rest[1] not in "aiueoy"):
            out = _batchim(out, 4)
            i += 1
            continue
        if len(rest) > 1 and rest[0] == rest[1] and rest[0] not in "aiueon" or rest.startswith("tch"):
            out = _batchim(out, 19)
            i += 1
            continue
        if rest.startswith("tsu"):
            out += "쓰"; i += 3; continue
        if rest.startswith("shi"):
            out += "시"; i += 3; continue
        if rest.startswith("chi"):
            out += "치"; i += 3; continue
        hit = False
        for pre in sorted(_YOON, key=len, reverse=True):
            if rest.startswith(pre) and len(rest) > len(pre) and rest[len(pre)] in "auo":
                out += _YOON[pre]["auo".index(rest[len(pre)])]
                i += len(pre) + 1
                hit = True
                break
        if hit:
            continue
        if rest[0] in "aiueo":
            out += _KANA[""]["aiueo".index(rest[0])]; i += 1; continue
        if rest[0] in _KANA and len(rest) > 1 and rest[1] in "aiueo":
            out += _KANA[rest[0]]["aiueo".index(rest[1])]; i += 2; continue
        i += 1  # 알 수 없는 글자는 건너뛴다
    return out


def jp_name_ko(eng):
    """'Family, Given' → '성 이름' 한글."""
    fam, _, giv = eng.partition(",")
    return f"{jp_word_ko(fam.strip())} {jp_word_ko(giv.strip())}".strip()


def known_asia():
    """KBO 팩에 이미 있는 일본·대만·호주 출신 선수의 생년월일. 한글 이름만 있어 생년월일로 맞춘다."""
    raw = json.loads((ft.RAW / "players.json").read_text(encoding="utf-8"))
    return {r["profile"].get("birth") for r in raw
            if (r["profile"].get("career") or "").startswith(("일본", "대만", "호주"))}


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    which = sys.argv[1] if len(sys.argv) > 1 else "all"
    ratios = json.loads((ft.OUT / "translation.json").read_text(encoding="utf-8"))["ratios"]
    old = json.loads(OUT.read_text(encoding="utf-8")) if OUT.exists() else {}
    pool = old.get("pool", [])
    if which in ("all", "americas"):
        am, dropped, n = americas(ratios)
        pool = [x for x in pool if x.get("region") != "americas"] + am
        h = sum(1 for x in am if x["kind"] == "H")
        print(f"미주권: 기록 조건 통과 {n}명 → 후보 {len(am)}명 (타자 {h}, 투수 {len(am) - h}), 제외 {dropped}")
    if which in ("all", "asia"):
        az, dropped = asia()
        pool = [x for x in pool if x.get("region") != "asia"] + az
        h = sum(1 for x in az if x["kind"] == "H")
        by = {}
        for x in az:
            by[x["country"]] = by.get(x["country"], 0) + 1
        print(f"아시아권: 후보 {len(az)}명 (타자 {h}, 투수 {len(az) - h}), 나라 {by}, 제외 {dropped}")
        # 일본 선수 한글 이름은 로마자에서 만든다. 대만·호주 선수는 pool_names_ko.json 에 손으로 적는다.
        npath = OUT.with_name("pool_names_ko.json")
        names = json.loads(npath.read_text(encoding="utf-8"))
        miss = []
        for x in az:
            if x["country"] == "Japan":
                if " " not in x["jp"].strip():
                    # 등록명(성 없이 한 낱말, 예: 愛斗 → 아이토)을 쓰는 선수는 그 이름으로 부른다
                    names[f"npb:{x['npbId']}"] = jp_word_ko(x["romaji"].split(",")[-1].strip())
                else:
                    names.setdefault(f"npb:{x['npbId']}", jp_name_ko(x["romaji"]))
            elif (f"npb:{x['npbId']}" if x.get("npbId") else str(x.get("mlbId"))) not in names:
                miss.append(f"{x.get('npbId') or x.get('mlbId')} {x['eng']} {x.get('jp', '')}")
        npath.write_text(json.dumps(names, ensure_ascii=False, indent=1), encoding="utf-8")
        if miss:
            print(f"한글 이름 없는 후보 {len(miss)}명:", *miss, sep="\n  ")
    OUT.write_text(json.dumps({"season": 2027, "namesKo": old.get("namesKo", {}), "pool": pool},
                              ensure_ascii=False, indent=1), encoding="utf-8")


if __name__ == "__main__":
    main()

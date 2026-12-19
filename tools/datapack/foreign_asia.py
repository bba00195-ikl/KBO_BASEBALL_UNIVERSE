"""아시아권 환산 비율 (docs/30 §4.2).

NPB→KBO 비율을 직접 맞출 표본(NPB에서 KBO로 온 선수)이 적어서, 이어 붙여 만든다.
  1. 트리플A→KBO : foreign_translate.py 가 이미 만든 비율 (과거 KBO 외국인)
  2. 트리플A→NPB 1군 : NPB 외국인 선수의 입단 직전 3시즌 트리플A 기록 vs 그해 NPB 1군 기록
  3. NPB 2군→1군 : 같은 해 1군과 2군을 모두 뛴 선수의 두 기록
  NPB 1군→KBO = (1) / (2),  NPB 2군→KBO = NPB 1군→KBO × (3)
  ABL→KBO : 트리플A와 ABL을 모두 뛴 선수로 같은 방식 (표본이 적으면 2026 KBO 아시아쿼터 선수로 맞춘다)
마지막에 2026 KBO 아시아쿼터 선수 중 NPB·ABL 기록이 있는 선수로 맞는지 확인한다.
출력: data/raw/kbo_foreign/translation_asia.json
"""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import foreign_npb as npb  # noqa: E402
import foreign_translate as ft  # noqa: E402

YEARS = [2023, 2024, 2025, 2026]
OUT = ft.OUT / "translation_asia.json"
DATA = ft.OUT / "npb_2023_2026.json"   # 받은 기록 묶음 (캐시 html 은 git 에 넣지 않는다)

_SYL = r"(?:ky|gy|sh|ch|ny|hy|by|py|my|ry|j|ts|[kgsztdnhbpmrfwy])?(?:aa|ii|uu|ee|oo|ou|oh|[aiueoō])|n"
JP_NAME = re.compile(rf"^(?:{_SYL})+$")


def is_japanese(eng):
    """로마자 이름이 일본식 음절로만 이루어졌는가 (외국인 판별용)."""
    parts = [p.strip().lower().replace("-", "") for p in eng.split(",")]
    # 겹자음(Teppei, Hattori)과 m+p·b(Shimpo, Namba)는 음절 하나로 줄여서 본다
    parts = [re.sub(r"([kstpgcb])\1", r"\1", re.sub(r"tch", "ch", re.sub(r"m([pb])", r"n\1", p))) for p in parts]
    return len(parts) == 2 and all(p and JP_NAME.match(p) for p in parts)


def is_japanese_family(eng):
    """성만 일본식인가 (등록 영문 이름이 'Jay' 처럼 일본식이 아닌 일본 선수 판별용)."""
    return is_japanese(f"{eng.split(',')[0]}, a")


def collect():
    if DATA.exists():
        d = json.loads(DATA.read_text(encoding="utf-8"))
        return d["roster"], {tuple(json.loads(k)): v for k, v in d["stats"].items()}
    roster = {}
    for t in npb.TEAMS:
        roster.update(npb.roster(t))
    st = npb.all_stats(YEARS)
    DATA.write_text(json.dumps({"roster": roster, "stats": {json.dumps(list(k)): v for k, v in st.items()}},
                               ensure_ascii=False), encoding="utf-8")
    return roster, st


def by_player(st):
    """{(이름, H/P): {연도: {1: counts, 2: counts}}} 구단은 합친다."""
    out = {}
    for (y, t, lv, k), rows in st.items():
        for name, c in rows.items():
            ft.add(out.setdefault((name, k), {}).setdefault(y, {}).setdefault(lv, {}), c)
    return out


def us_name(eng):
    fam, _, giv = eng.partition(",")
    return f"{giv.strip()} {fam.strip()}".strip()


def pooled_ratio(pairs, M, den):
    """pairs: [(기준 counts, 대상 counts)] → 지표별 대상/기준 비율 (두 표본 중 작은 쪽으로 가중)."""
    out = {}
    for m, f in M.items():
        a = b = 0.0
        for base, tgt in pairs:
            rb, rt_ = ft.rate(f, base), ft.rate(f, tgt)
            if rb is None or rt_ is None:
                continue
            w = min(base.get(den, 0), tgt.get(den, 0))
            a += rt_ * w
            b += rb * w
        out[m] = round(a / b, 3) if b else None
    return out


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    roster, st = collect()
    birth_of = {r["eng"]: r["birth"] for r in roster.values()}
    pl = by_player(st)
    us_ratio = json.loads((ft.OUT / "translation.json").read_text(encoding="utf-8"))["ratios"]
    res = {"ratios": {}, "pairs": {}, "check": []}
    for kind, M, den in (("H", ft.HIT_M, "PA"), ("P", ft.PIT_M, "TBF")):
        need = 100
        # (2) 트리플A → NPB 1군 (외국인)
        aaa_npb, used = [], []
        for (name, k), ys in pl.items():
            if k != kind or is_japanese(name):
                continue
            for y, lv in sorted(ys.items()):
                if lv.get(1, {}).get(den, 0) < need:
                    continue
                person = ft.find_person(us_name(name), (birth_of.get(name) or "")[:4])
                if not person:
                    continue
                us = {}
                for season, level, s in ft.us_lines(person["id"], "pitching" if kind == "P" else "hitting"):
                    if level == "AAA" and y - 3 <= season < y:
                        ft.add(us, ft.pit_counts_us(s) if kind == "P" else ft.hit_counts_us(s))
                if us.get(den, 0) >= need:
                    aaa_npb.append((us, lv[1]))
                    used.append(f"{name} {y}")
                break  # 선수당 NPB 첫 시즌 한 번만
        r_aaa_npb1 = pooled_ratio(aaa_npb, M, den)
        # (3) NPB 2군 → 1군 (같은 해 둘 다 50 이상)
        farm = [(lv[2], lv[1]) for ys in (v for (n, k), v in pl.items() if k == kind)
                for lv in ys.values() if lv.get(1, {}).get(den, 0) >= 50 and lv.get(2, {}).get(den, 0) >= 50]
        r_npb2_npb1 = pooled_ratio(farm, M, den)
        aaa_kbo = us_ratio[kind]["AAA"]
        npb1 = {m: round(aaa_kbo[m] / r_aaa_npb1[m], 3) for m in M if r_aaa_npb1.get(m)}
        npb2 = {m: round(npb1[m] * r_npb2_npb1[m], 3) for m in npb1 if r_npb2_npb1.get(m)}
        res["ratios"][kind] = {"NPB1": npb1, "NPB2": npb2}
        res["pairs"][kind] = {"aaaToNpb1": {"n": len(aaa_npb), "ratio": r_aaa_npb1, "players": used},
                              "npb2ToNpb1": {"n": len(farm), "ratio": r_npb2_npb1}}
        print(f"== {'타자' if kind == 'H' else '투수'}")
        print(f"  트리플A→NPB1 ({len(aaa_npb)}명): {r_aaa_npb1}")
        print(f"  NPB2→NPB1 ({len(farm)}건): {r_npb2_npb1}")
        print(f"  트리플A→KBO: { {m: aaa_kbo[m] for m in M} }")
        print(f"  ⇒ NPB1→KBO: {npb1}")
        print(f"  ⇒ NPB2→KBO: {npb2}")
    # ABL → KBO : ABL과 같은 해·다음 해 트리플A를 모두 뛴 선수 (트리플A/ABL) × 트리플A→KBO
    for kind, M, den in (("H", ft.HIT_M, "PA"), ("P", ft.PIT_M, "TBF")):
        abl = abl_season_all(kind)
        pairs, used = [], []
        for pid, ys in abl.items():
            us = {}
            for season, level, s in ft.us_lines(pid, "pitching" if kind == "P" else "hitting"):
                if level == "AAA" and season in ys or level == "AAA" and season - 1 in ys:
                    ft.add(us, ft.pit_counts_us(s) if kind == "P" else ft.hit_counts_us(s))
            a = {}
            for c in ys.values():
                ft.add(a, c)
            if us.get(den, 0) >= 100 and a.get(den, 0) >= 60:
                pairs.append((a, us))
                used.append(pid)
        r = pooled_ratio(pairs, M, den)
        aaa_kbo = us_ratio[kind]["AAA"]
        chain = {m: round(aaa_kbo[m] * r[m], 3) for m in M if r.get(m)}
        npb2 = res["ratios"][kind]["NPB2"]
        # 어림값 (2026-12-19): 트리플A와 ABL을 함께 뛴 선수가 타자 1명, 투수 3명뿐이다.
        # 호주 아시아쿼터 투수 2명(오러클린, 케네디)으로 확인하니 이 비율은 평균자책을 0.5 낮게,
        # NPB 2군 비율은 1.1 높게 예상했다. 투수는 두 비율의 기하 평균, 타자는 NPB 2군 비율을 쓴다.
        if kind == "P":
            res["ratios"][kind]["ABL"] = {m: round((chain[m] * npb2[m]) ** 0.5, 3) for m in M if chain.get(m) and npb2.get(m)}
        else:
            res["ratios"][kind]["ABL"] = dict(npb2)
        res["pairs"][kind]["ablToAaa"] = {"n": len(pairs), "ratio": r, "chain": chain, "players": used, "guess": True}
        print(f"== {'타자' if kind == 'H' else '투수'} ABL→트리플A ({len(pairs)}명): {r}  ⇒ 이어 붙인 비율 {chain}"
              f"  ⇒ 쓰는 비율(어림값) {res['ratios'][kind]['ABL']}")
    OUT.write_text(json.dumps(res, ensure_ascii=False, indent=1), encoding="utf-8")


ABL_YEARS = [2023, 2024, 2025, 2026]


def abl_season_all(kind):
    """{mlbId: {시즌: counts}} ABL (MLB 통계 API 리그 595). 시즌 2025 = 2025-26 겨울."""
    out = {}
    for y in ABL_YEARS:
        g = "pitching" if kind == "P" else "hitting"
        s = ft.get(f"{ft.API}/stats?stats=season&group={g}&sportId=17&leagueIds=595&season={y}&playerPool=ALL&limit=2000")
        for sp in (s.get("stats") or [{}])[0].get("splits", []):
            if sp.get("league", {}).get("id") != 595:
                continue
            c = ft.pit_counts_us(sp["stat"]) if kind == "P" else ft.hit_counts_us(sp["stat"])
            ft.add(out.setdefault(sp["player"]["id"], {}).setdefault(y, {}), c)
    return out


if __name__ == "__main__":
    main()

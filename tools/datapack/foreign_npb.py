"""NPB 기록 받기 (docs/30 §3.2 아시아권). npb.jp 영문 정적 페이지를 쓴다.

- 구단 명단: /bis/eng/teams/rst_{t}.html (선수 번호, 로마자 이름, 생년월일, 키, 몸무게, 투타, 포지션 묶음, 비고)
  일본어 명단 /bis/teams/rst_{t}.html 에서 같은 선수 번호로 한자 이름을 붙인다 (외국인 판별용: 가타카나만 있으면 외국인).
- 기록: /bis/eng/{year}/stats/id{b|p}{1|2}_{t}.html (1 = 1군, 2 = 2군)
받은 페이지는 data/raw/kbo_foreign/npb_cache 에 둔다.
"""
import html as H
import json
import re
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CACHE = ROOT / "data" / "raw" / "kbo_foreign" / "npb_cache"
TEAMS = ["g", "t", "db", "c", "s", "d", "h", "f", "m", "e", "b", "l"]
TEAM_KO = {"g": "요미우리", "t": "한신", "db": "요코하마", "c": "히로시마", "s": "야쿠르트", "d": "주니치",
           "h": "소프트뱅크", "f": "닛폰햄", "m": "지바 롯데", "e": "라쿠텐", "b": "오릭스", "l": "세이부"}
MONTHS = {m: i + 1 for i, m in enumerate(["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"])}


def fetch(path, refresh=False):
    CACHE.mkdir(parents=True, exist_ok=True)
    f = CACHE / (path.strip("/").replace("/", "_"))
    if f.exists() and not refresh:
        return f.read_text(encoding="utf-8")
    req = urllib.request.Request("https://npb.jp" + path, headers={"User-Agent": "Mozilla/5.0"})
    h = urllib.request.urlopen(req, timeout=30).read().decode("utf-8", "replace")
    f.write_text(h, encoding="utf-8")
    time.sleep(0.4)
    return h


def _cells(row):
    return [H.unescape(re.sub(r"<[^>]+>", "", c)).replace("　", " ").strip()
            for c in re.findall(r"<t[dh][^>]*>(.*?)</t[dh]>", row, re.S)]


def _born(s):
    m = re.match(r"(\w{3})\.? (\d+), (\d{4})", s)
    return f"{m.group(3)}-{MONTHS[m.group(1)]:02d}-{int(m.group(2)):02d}" if m and m.group(1) in MONTHS else None


def roster(t):
    """현재(2026) 명단. {npbId: {...}}"""
    jp = {}
    for row in re.findall(r"<tr[^>]*>(.*?)</tr>", fetch(f"/bis/teams/rst_{t}.html"), re.S):
        m = re.search(r"/bis/players/(\d+)\.html", row)
        c = _cells(row)
        if m and len(c) >= 2:
            jp[m.group(1)] = c[1]
    out, group = {}, None
    for row in re.findall(r"<tr[^>]*>(.*?)</tr>", fetch(f"/bis/eng/teams/rst_{t}.html"), re.S):
        c = _cells(row)
        if len(c) >= 3 and c[0] == "No.":
            group = c[1]
            continue
        m = re.search(r"/bis/eng/players/(\d+)\.html", row)
        if not m or len(c) < 8:
            continue
        pid = m.group(1)
        out[pid] = {"npbId": pid, "team": t, "no": c[0], "eng": c[1], "jp": jp.get(pid, ""), "birth": _born(c[2]),
                    "height": int(c[3]) if c[3].isdigit() else None, "weight": int(c[4]) if c[4].isdigit() else None,
                    "throws": c[5], "bats": c[6], "group": group, "note": c[7],
                    "ikusei": len(c[0]) == 3}  # 육성 선수는 세 자리 번호
    return out


def _ip(whole, frac=""):
    whole = re.sub(r"[^\d.]", "", str(whole))  # "+" (아웃 없이 타자만 상대) 같은 표시는 0 이닝
    w = float(whole or 0)
    f = (frac or "").strip()
    if not f and "." in str(whole):
        w, f = int(float(str(whole).split(".")[0])), "." + str(whole).split(".")[1]
    return int(w) + (int(f[1:]) / 3.0 if f.startswith(".") and f[1:].isdigit() else 0)


def stats(year, t, level, kind):
    """{로마자 이름: counts}. kind 'H' 또는 'P', level 1 또는 2."""
    try:
        h = fetch(f"/bis/eng/{year}/stats/id{'b' if kind == 'H' else 'p'}{level}_{t}.html")
    except Exception:
        return {}
    rows = [_cells(r) for r in re.findall(r"<tr[^>]*>(.*?)</tr>", h, re.S)]
    head = next((r for r in rows if "Player" in r or "Pitcher" in r), None)
    if not head:
        return {}
    name_i = head.index("Player" if "Player" in head else "Pitcher")
    out = {}
    for r in rows:
        if len(r) != len(head) or r is head or not r[name_i] or r[name_i] in ("Player", "Pitcher"):
            continue
        d = dict(zip(head, r))
        name = r[name_i].lstrip("*+").strip()
        num = lambda k: int(d.get(k) or 0) if (d.get(k) or "0").lstrip("-").isdigit() else 0  # noqa: E731
        if kind == "H":
            c = {"PA": num("PA"), "AB": num("AB"), "H": num("H"), "2B": num("2B"), "3B": num("3B"), "HR": num("HR"),
                 "BB": num("BB"), "HBP": num("HP"), "SO": num("SO"), "SB": num("SB"), "G": num("G")}
        else:
            i = head.index("IP")
            frac = r[i + 1] if i + 1 < len(head) and head[i + 1] == "" else ""
            c = {"TBF": num("BF"), "SO": num("SO"), "BB": num("BB"), "HBP": num("HB"), "HR": num("HR"), "H": num("H"),
                 "IP": _ip(r[i], frac), "ER": num("ER"), "G": num("G"), "GS": 0}
        if name in out:  # 같은 구단 같은 이름 (드묾): 더한다
            for k, v in c.items():
                out[name][k] += v
        else:
            out[name] = c
    return out


FIELD_POS = {"一塁手": "1B", "二塁手": "2B", "三塁手": "3B", "遊撃手": "SS", "外野手": "OF", "捕手": "C", "投手": "P"}


def fielding(year, t):
    """1군 수비 기록 (일본어 페이지, 2군은 없음). {한자 이름: {포지션: 경기 수}}"""
    try:
        h = fetch(f"/bis/{year}/stats/idf1_{t}.html")
    except Exception:
        return {}
    out = {}
    parts = re.split(r"<table", h)
    for i in range(1, len(parts)):
        pre = re.sub(r"<[^>]+>", " ", parts[i - 1][-400:])
        pos = next((v for k, v in FIELD_POS.items() if pre.strip().endswith(k)), None)
        if not pos:
            continue
        for row in re.findall(r"<tr[^>]*>(.*?)</tr>", parts[i].split("</table>")[0], re.S):
            c = _cells(row)
            if len(c) >= 2 and c[1].isdigit():
                d = out.setdefault(c[0].lstrip("*").strip(), {})
                d[pos] = d.get(pos, 0) + int(c[1])
    return out


def all_stats(years):
    """{(연도, 구단, 1군/2군, H/P): {이름: counts}}"""
    return {(y, t, lv, k): stats(y, t, lv, k) for y in years for t in TEAMS for lv in (1, 2) for k in ("H", "P")}


if __name__ == "__main__":
    import sys
    sys.stdout.reconfigure(encoding="utf-8")
    r = roster("g")
    print(len(r), list(r.values())[:3])
    s = stats(2024, "h", 1, "P")
    print(len(s), list(s.items())[:2])
    s = stats(2026, "g", 2, "P")
    print(len(s), list(s.items())[:2])

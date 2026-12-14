"""KBO 공식 사이트 수비 기록(포지션별 출장·이닝)을 받아 선수별 수비 포지션을 정한다 (개인 용도).

ASP.NET 포스트백으로 시즌·구단을 고르고 페이지를 넘긴다.
출력: data/raw/kbo_2026/defense.json  [{id, name, team, year, pos, G, GS, IP, E, PO, A, DP, PB, SB, CS}]

사용: python -I tools/datapack/kbo_defense.py [--cafile PEM]
"""

import argparse
import html
import json
import re
import ssl
import sys
import time
import urllib.parse
import urllib.request
from http.cookiejar import CookieJar
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "raw" / "kbo_2026" / "defense.json"
URL = "https://www.koreabaseball.com/Record/Player/Defense/Basic.aspx"
P = "ctl00$ctl00$ctl00$cphContents$cphContents$cphContents$"
TEAMS = ["SS", "KT", "HT", "LG", "OB", "SK", "LT", "NC", "HH", "WO"]


def strip(s):
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", s))).strip()


class Session:
    def __init__(self, ctx):
        self.op = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(CookieJar()),
                                              urllib.request.HTTPSHandler(context=ctx))
        self.page = ""

    def req(self, data=None):
        body = urllib.parse.urlencode(data).encode() if data is not None else None
        r = urllib.request.Request(URL, data=body, headers={"User-Agent": "Mozilla/5.0 (personal data pack builder)"})
        for attempt in range(4):
            try:
                self.page = self.op.open(r, timeout=30).read().decode("utf-8", errors="replace")
                time.sleep(0.3)
                return self.page
            except Exception:
                if attempt == 3:
                    raise
                time.sleep(3)

    def form(self):
        fields = {}
        for m in re.finditer(r'<input[^>]*type="hidden"[^>]*>', self.page):
            tag = m.group(0)
            n = re.search(r'name="([^"]+)"', tag)
            v = re.search(r'value="([^"]*)"', tag)
            if n:
                fields[n.group(1)] = html.unescape(v.group(1)) if v else ""
        for m in re.finditer(r'<select[^>]*name="([^"]+)"[^>]*>(.*?)</select>', self.page, re.S):
            sel = re.search(r'<option[^>]*selected[^>]*value="([^"]*)"', m.group(2)) or \
                re.search(r'<option[^>]*value="([^"]*)"[^>]*selected', m.group(2))
            fields[m.group(1)] = sel.group(1) if sel else ""
        return fields

    def post(self, target, **over):
        f = self.form()
        f["__EVENTTARGET"] = target
        f["__EVENTARGUMENT"] = ""
        f.update(over)
        return self.req(f)


def rows(page, year, team):
    m = re.search(r'<table class="tData01.*?</table>', page, re.S) or re.search(r"<table.*?</table>", page, re.S)
    out = []
    if not m:
        return out
    for tr in re.findall(r"<tr[^>]*>(.*?)</tr>", m.group(0), re.S):
        tds = re.findall(r"<td[^>]*>(.*?)</td>", tr, re.S)
        if len(tds) < 17:
            continue
        pid = re.search(r"playerId=(\d+)", tr)
        c = [strip(t) for t in tds]
        def num(s):
            try:
                return float(s) if "." in s else int(s)
            except ValueError:
                return 0
        ip = 0.0
        for part in c[6].split():
            if "/" in part:
                a, b = part.split("/")
                ip += int(a) / int(b)
            elif part.isdigit():
                ip += int(part)
        out.append({"id": int(pid.group(1)) if pid else 0, "name": c[1], "team": team, "year": year, "pos": c[3],
                    "G": num(c[4]), "GS": num(c[5]), "IP": round(ip, 3), "E": num(c[7]), "PKO": num(c[8]),
                    "PO": num(c[9]), "A": num(c[10]), "DP": num(c[11]), "PB": num(c[13]), "SB": num(c[14]),
                    "CS": num(c[15])})
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cafile")
    a = ap.parse_args()
    sys.stdout.reconfigure(encoding="utf-8")
    ctx = ssl.create_default_context(cafile=a.cafile) if a.cafile else ssl.create_default_context()
    result = []
    for year in ("2026", "2025"):
        for team in TEAMS:
            # 구단마다 새 세션: 시즌 → 구단 순서로 고른다 (포스트백 상태가 꼬이지 않게)
            s = Session(ctx)
            s.req()
            if year != "2026":
                s.post(P + "ddlSeason$ddlSeason", **{P + "ddlSeason$ddlSeason": year})
            s.post(P + "ddlTeam$ddlTeam", **{P + "ddlSeason$ddlSeason": year, P + "ddlTeam$ddlTeam": team})
            seen = set()
            page = 1
            while True:
                got = rows(s.page, int(year), team)
                key = tuple((r["name"], r["pos"]) for r in got)
                if not got or key in seen:
                    break
                seen.add(key)
                result.extend(got)
                page += 1
                if f"ucPager$btnNo{page}" not in s.page:
                    break
                s.post(P + f"ucPager$btnNo{page}")
            print(year, team, sum(1 for r in result if r["team"] == team and r["year"] == int(year)), flush=True)
    OUT.write_text(json.dumps(result, ensure_ascii=False, indent=0), encoding="utf-8")
    print("완료", len(result))


if __name__ == "__main__":
    main()

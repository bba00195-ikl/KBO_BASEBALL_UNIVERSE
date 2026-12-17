"""KBO 연도별 1군 전체 기록(1982~)을 모아 data/records/kbo_years.json 을 만든다 (개인 용도, Q06).

화면의 '과거 기록실'과 선수의 실제 연도별 기록에만 쓴다. 경기 결과와 저장 파일에는 영향이 없다.
공식 사이트의 연도별 기록표(BasicOld)를 해마다 끝 쪽까지 받는다. 받은 표는 data/raw/kbo_history/html/ 에 둔다.

사용: python -I tools/datapack/kbo_years.py [--cafile PEM]
"""

import argparse
import html
import http.cookiejar
import importlib.util
import json
import re
import ssl
import sys
import time
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("kbo_history", HERE / "kbo_history.py")
K = importlib.util.module_from_spec(spec)
spec.loader.exec_module(K)

OUT = K.ROOT / "data" / "records" / "kbo_years.json"
C = "ctl00$ctl00$ctl00$cphContents$cphContents$cphContents$"
YEARS = range(1982, K.START_YEAR)
KINDS = {
    "bat": ("HitterBasic/BasicOld.aspx", "PA_CN", "PA", ["G", "PA", "AB", "H", "2B", "3B", "HR", "RBI", "SB", "CS", "BB", "HBP", "SO"]),
    "run": ("HitterBasic/Basic1.aspx", "PA_CN", "PA", ["R", "SF"]),  # 옛 표에 없는 득점·희생플라이 (2002년부터)
    "pit": ("PitcherBasic/BasicOld.aspx", "PA_CN", "TBF", ["G", "W", "L", "SV", "HLD", "CG", "SHO", "IP", "H", "HR", "BB", "HBP", "SO", "R", "ER"]),
}


class Site:
    """고르기 칸과 쪽 번호가 있는 기록표 한 개 (ASP.NET 부분 갱신)"""

    def __init__(self, path, ctx):
        self.url = f"{K.BASE}/Record/Player/{path}"
        self.open = urllib.request.build_opener(
            urllib.request.HTTPCookieProcessor(http.cookiejar.CookieJar()), urllib.request.HTTPSHandler(context=ctx)).open
        self.fields = {}
        self.read(None)

    def read(self, data):
        body = urllib.parse.urlencode(data).encode() if data else None
        for attempt in range(4):
            try:
                req = urllib.request.Request(self.url, data=body, headers={"User-Agent": "Mozilla/5.0 (personal data pack builder)", "Referer": self.url})
                with self.open(req, timeout=40) as r:
                    self.page = r.read().decode("utf-8", errors="replace")
                break
            except Exception:
                if attempt == 3:
                    raise
                time.sleep(3 + attempt * 4)
        for k, v in re.findall(r'<input type="hidden" name="([^"]+)"[^>]*? value="([^"]*)"', self.page):
            self.fields[k] = html.unescape(v)
        for k, v in re.findall(r"\|hiddenField\|([^|]+)\|([^|]*)\|", self.page):
            self.fields[k] = v
        for m in re.finditer(r'<select name="([^"]+)".*?</select>', self.page, re.S):
            options = re.findall(r'<option([^>]*)value="([^"]*)"', m.group(0))
            self.fields[m.group(1)] = next((v for a, v in options if "selected" in a), options[0][1] if options else "")
        time.sleep(0.3)

    def post(self, target, **values):
        data = dict(self.fields)
        data.update({"__EVENTTARGET": C + target, "__EVENTARGUMENT": "", C + "smData": f"{C}udpContent|{C}{target}", "__ASYNCPOST": "true"})
        data.update({C + k.replace("__", "$"): v for k, v in values.items()})
        self.read(data)

    def rows(self):
        table = re.search(r"<table.*?</table>", self.page, re.S)
        if not table:
            return []
        out, head = [], None
        for tr in re.findall(r"<tr[^>]*>(.*?)</tr>", table.group(0), re.S):
            cells = [K.strip(c) for c in re.findall(r"<t[hd](?:\s[^>]*)?>(.*?)</t[hd]>", tr, re.S)]
            if head is None:
                head = cells
                continue
            pid = re.search(r"playerId=(\d+)", tr)
            if pid and len(cells) == len(head):
                out.append({"id": int(pid.group(1)), **dict(zip(head, cells))})
        return out


def season(kind, year, ctx):
    path, sort, size, _ = KINDS[kind]
    keep = K.CACHE / f"all_{kind}_{year}.json"
    if keep.exists():
        return json.loads(keep.read_text(encoding="utf-8"))
    s = Site(path, ctx)
    s.post("ddlSeason$ddlSeason", ddlSeason__ddlSeason=str(year))
    s.post("lbtnOrderBy", hfOrderByCol=sort, hfOrderBy="DESC", hfPage="1")
    out, page = {}, 1
    while True:
        if s.fields.get(C + "ddlSeason$ddlSeason") != str(year):
            raise SystemExit(f"{year} 을 골랐는데 다른 해가 왔다: {s.fields.get(C + 'ddlSeason$ddlSeason')}")
        rows = s.rows()
        new = [r for r in rows if r["id"] not in out]
        if rows and not new:
            raise SystemExit(f"{kind} {year} {page}쪽이 앞쪽과 같다")
        for r in new:
            if int(r[size].replace(",", "") or 0) > 0:
                out[r["id"]] = r
        if len(rows) < 30 or len(out) == 0 or int(rows[-1][size].replace(",", "") or 0) == 0:
            break
        button = "btnNext" if page % 5 == 0 else f"btnNo{page % 5 + 1}"
        if f"ucPager${button}" not in s.page:
            break
        s.post(f"ucPager${button}")
        page += 1
    got = list(out.values())
    keep.write_text(json.dumps(got, ensure_ascii=False), encoding="utf-8")
    print(f"{kind} {year}: {len(got)}명 ({page}쪽)", flush=True)
    return got


def whole(row, key):
    v = row.get(key, "").replace(",", "")
    return K.outs(v) if key == "IP" else int(v) if re.fullmatch(r"-?\d+", v) else 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cafile")
    a = ap.parse_args()
    ctx = ssl.create_default_context(cafile=a.cafile) if a.cafile else ssl.create_default_context()
    sys.stdout.reconfigure(encoding="utf-8")
    K.CACHE.mkdir(parents=True, exist_ok=True)

    names, teams, seasons = {}, [], {}
    for year in YEARS:
        seasons[str(year)] = {}
        more = {r["id"]: r for r in season("run", year, ctx)} if year >= 2002 else {}
        for kind in ("bat", "pit"):
            keys, lines = KINDS[kind][3], []
            for r in season(kind, year, ctx):
                names[str(r["id"])] = r["선수명"]
                if r["팀명"] not in teams:
                    teams.append(r["팀명"])
                lines.append([r["id"], teams.index(r["팀명"])] + [whole(r, k) for k in keys] + ([whole(more[r["id"]], k) for k in KINDS["run"][3]] if kind == "bat" and r["id"] in more else []))
            seasons[str(year)][kind] = lines
    OUT.write_text(json.dumps({"bat": KINDS["bat"][3] + KINDS["run"][3], "pit": KINDS["pit"][3], "teams": teams, "names": names, "years": seasons}, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")
    print(f"선수 {len(names)}명, 팀 이름 {len(teams)}개: {' '.join(teams)}, {OUT.stat().st_size // 1024} KB")

    # 대조: 선수별 쪽에서 받은 팩 선수의 연도별 기록과 같은지
    table = {kind: {(int(y), r[0]): r[2:] for y, s in seasons.items() for r in s[kind]} for kind in ("bat", "pit")}
    same = wrong = missing = 0
    for p in json.loads((K.RAW / "players.json").read_text(encoding="utf-8")):
        kind = "bat" if p.get("kind") == "H" else "pit"
        mine = {}
        for row in p.get("top", []):
            total = mine.setdefault(row["year"], [0] * len(KINDS[kind][3]))
            for i, k in enumerate(KINDS[kind][3]):
                x = row.get(k)
                total[i] += K.outs(x) if k == "IP" and x is not None else int(x or 0) if isinstance(x, (int, float)) else 0
        for year, total in mine.items():
            got = table[kind].get((year, p["id"]))
            if got is None:
                missing += total[0] > 0 and (kind == "pit" or total[1] > 0)
                continue
            check = [i for i, k in enumerate(KINDS[kind][3]) if k in ("G", "H", "HR", "SO", "W", "L", "SV", "HLD", "IP", "RBI", "SB") and total[i] != got[i]]
            same += not check
            wrong += bool(check)
            if check and wrong <= 12:
                print("다름", p["profile"].get("name"), year, [(KINDS[kind][3][i], total[i], got[i]) for i in check])
    print(f"선수별 자료와 대조: 같음 {same}, 다름 {wrong}, 없음 {missing}")


if __name__ == "__main__":
    main()

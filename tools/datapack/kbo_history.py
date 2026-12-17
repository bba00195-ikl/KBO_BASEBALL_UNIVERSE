"""KBO 실제 통산·한 시즌 최고 기록을 모아 data/records/kbo_history.json 을 만든다 (개인 용도, Q06).

화면의 통산 순위·기록 달성 소식에만 쓴다. 데이터 팩 밖에 두므로 경기 결과와 저장 파일에 영향이 없다.

- players: 팩에 있는 선수의 시즌 시작 전(START_YEAR 이전) 1군 통산 — data/raw/kbo_2026/players.json
- legends: 팩에 없는 선수의 통산 — 공식 사이트의 은퇴 선수 기록 쪽
  (연도별 타이틀 수상자 + 한 시즌 10걸 + 아래 EXTRA 이름으로 찾는다), 나머지는 kbo_years.py 의 연도별 기록을 더한다
- season:  한 시즌 최고 기록 10걸

사용: python -I tools/datapack/kbo_history.py [--cafile PEM]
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
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "data" / "raw" / "kbo_2026"
CACHE = ROOT / "data" / "raw" / "kbo_history" / "html"
OUT = ROOT / "data" / "records" / "kbo_history.json"
YEARS = ROOT / "data" / "records" / "kbo_years.json"
BASE = "https://www.koreabaseball.com"
START_YEAR = 2027  # build_kbo_pack.py 와 같다
CTX = None

# 타이틀이 없어도 통산 상위에 드는 선수
EXTRA = """
이승엽 양준혁 이대호 박용택 정성훈 장종훈 심정수 박경완 송지만 박재홍 이범호 김태균 박병호 이호준 이만수 홍성흔 장성호 이병규 마해영
전준호 이종범 정수근 이대형 김주찬 이종욱 정근우 이용규 김일권 이순철 김재박 박정권 홍현우 김기태 김동주 안경현 이숭용 김한수 진갑용
김민재 박진만 손시헌 조인성 강민호 최진행 김원형 정민철 송진우 이강철 선동열 배영수 윤성환 한용덕 김용수 김상진 정민태 조계현 구대성
이상군 이상목 손민한 주형광 윤학길 최동원 김시진 장원준 장원삼 차우찬 봉중근 유희관 임창용 오승환 손승락 정우람 진필중 조웅천 이혜천
류택현 권혁 안지만 차명주 이상열 박정진 강영식 김상수 정현욱 이현승 신승현 원종현 이보근 니퍼트 리오스 소사 헥터 밴헤켄 레스 해커
린드블럼 켈리 윤석민 정대현 장효조 김성한 김성래 류중일 한대화 김응국 박정태 김재현 서용빈 유지현 최태원 채종범 이진영 박한이 최정 최형우
이정후 김하성 나지완 이택근 유한준 정의윤 최준석 김상현 조성환 손아섭 김강민 박석민 송광민 이원석 오재원 오재일 민병헌 김재호 이대수
고영민 김상훈 채태인 조동찬 신명철 박기혁 황재균 이지영 양의지 정훈 나주환 최희섭 김종국 장정석 페타지니 데이비스 우즈 호세 브룸바 로마이어
고효준 박희수 김승회 노경은 이용찬 김진성 우규민 정재훈 김세현 김강률 홍상삼 심수창 김사율 김광수 신용운 전병두 이동현 유원상 한기주
""".split()

BAT = {"G": "g", "PA": "pa", "AB": "ab", "R": "r", "H": "h", "2B": "d2", "3B": "d3", "HR": "hr", "RBI": "rbi", "SB": "sb", "BB": "bb", "HBP": "hbp", "SO": "so"}
PIT = {"G": "g", "W": "w", "L": "l", "SV": "sv", "HLD": "hld", "SO": "so", "ER": "er", "BB": "bb", "H": "h"}
SEASON = {  # 한 시즌 10걸 쪽의 부문 번호
    "Hitter": {"2": "h", "3": "hr", "4": "r", "5": "rbi", "6": "sb"},
    "Pitcher": {"10": "w", "13": "so_p", "15": "sv", "16": "hld"},
}


def request(url, data=None):
    body = urllib.parse.urlencode(data).encode() if data else None
    for attempt in range(4):
        try:
            req = urllib.request.Request(url, data=body, headers={"User-Agent": "Mozilla/5.0 (personal data pack builder)"})
            with urllib.request.urlopen(req, timeout=30, context=CTX) as r:
                return r.read().decode("utf-8", errors="replace")
        except Exception:
            if attempt == 3:
                raise
            time.sleep(2 + attempt * 3)
    return ""


def cached(name, url, data=None):
    path = CACHE / (re.sub(r"[^\w가-힣]+", "_", name) + ".html")
    if path.exists():
        return path.read_text(encoding="utf-8")
    text = request(url, data)
    path.write_text(text, encoding="utf-8")
    time.sleep(0.25)
    return text


def strip(s):
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", s))).strip()


def tables(page):
    out = []
    for t in re.findall(r"<table.*?</table>", page, re.S):
        rows = []
        for tr in re.findall(r"<tr[^>]*>(.*?)</tr>", t, re.S):
            cells = [strip(c) for c in re.findall(r"<t[hd](?:\s[^>]*)?>(.*?)</t[hd]>", tr, re.S)]
            if cells:
                rows.append(cells)
        out.append(rows)
    return out


def postback(url, name, field, value):
    """ASP.NET 고르기 칸을 바꾼 쪽"""
    first = cached(name, url)
    hidden = {k: html.unescape(v) for k, v in re.findall(r'<input type="hidden" name="([^"]+)"[^>]*? value="([^"]*)"', first)}
    full = re.search(r'name="([^"]*' + field + ')"', first).group(1)
    hidden.update({"__EVENTTARGET": full, "__EVENTARGUMENT": "", full: value})
    return cached(f"{name}_{value}", url, hidden)


def outs(ip):
    total = 0
    for p in str(ip).split():
        if "/" in p:
            total += int(p.split("/")[0])
        else:
            whole, _, frac = p.partition(".")
            total += int(whole) * 3 + round(float("0." + frac) * 3 if frac else 0)
    return total


def add(total, row, keys):
    for k, v in keys.items():
        x = row.get(k)
        if isinstance(x, (int, float)):
            total[v] = total.get(v, 0) + int(x)
    if keys is PIT and row.get("IP") is not None:
        total["outs"] = total.get("outs", 0) + outs(row["IP"])


def legend(page, keys):
    """은퇴·현역 외 선수 쪽의 연도별 표 → (통산, 가장 오래 뛴 팀, 사이트가 적은 통산 행)"""
    for rows in tables(page):
        head = rows[0]
        if "연도" not in head or "팀명" not in head or ("AVG" if keys is BAT else "ERA") not in head:
            continue
        total, teams, stated = {}, {}, None
        for r in rows[1:]:
            if r[0] == "통산":
                names = [h for h in head if h not in ("연도", "팀명")]
                stated = {}
                add(stated, numbers(dict(zip(names, r[1:]))), keys)
                continue
            if not re.fullmatch(r"\d{4}", r[0]):
                continue
            row = numbers(dict(zip(head, r)))
            add(total, row, keys)
            teams[r[1]] = teams.get(r[1], 0) + int(row.get("G") or 0)
        if total:
            return total, max(teams, key=teams.get), stated
    return None


def numbers(row):
    out = {}
    for k, v in row.items():
        v = v.replace(",", "")
        if k == "IP":
            out[k] = v
        elif re.fullmatch(r"-?\d+", v):
            out[k] = int(v)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cafile")
    a = ap.parse_args()
    global CTX
    CTX = ssl.create_default_context(cafile=a.cafile) if a.cafile else ssl.create_default_context()
    sys.stdout.reconfigure(encoding="utf-8")
    CACHE.mkdir(parents=True, exist_ok=True)

    players = {}
    have = set()
    for p in json.loads((RAW / "players.json").read_text(encoding="utf-8")):
        have.add(p["id"])
        keys = BAT if p.get("kind") == "H" else PIT
        total = {}
        for row in p.get("top", []):
            if row["year"] < START_YEAR:
                add(total, row, keys)
        if total.get("g"):
            teams = {}
            for row in p["top"]:
                teams[row.get("team", "")] = teams.get(row.get("team", ""), 0) + int(row.get("G") or 0)
            # 팩에 없는 선수(은퇴 등)는 읽는 쪽에서 legends 처럼 다룬다
            players[f"kbo:p{p['id']}"] = {"name": p["profile"].get("name", ""), "team": max(teams, key=teams.get), "bat" if keys is BAT else "pit": total}

    names = list(EXTRA)
    season = {}
    for kind, parts in SEASON.items():
        url = f"{BASE}/Record/History/Top/{kind}.aspx"
        for value, key in parts.items():
            page = cached(f"top_{kind}", url) if (kind, value) == ("Pitcher", "10") else postback(url, f"top_{kind}", "ddlReocrdGubun", value)
            rows = next(t for t in tables(page) if t[0][:2] == ["순위", "선수명"])
            season[key] = [{"name": r[1], "team": r[2], "value": int(r[3].replace(",", "")), "year": int(r[4])} for r in rows[1:]]
            names += [r[1] for r in rows[1:]]
    for kind, values in {"Hitter": ["14/HIT_CN", "15/HR_CN", "17/RBI_CN", "16/RUN_CN", "20/SB_CN"], "Pitcher": ["25/KK_CN", "28/RELIEF_W_CN", "27/SV_CN"]}.items():
        url = f"{BASE}/Record/History/Player/{kind}.aspx"
        pages = [cached(f"year_{kind}", url)] + [postback(url, f"year_{kind}", "ddlSection", v) for v in values]
        for page in pages:
            names += [r[1] for t in tables(page) for r in t[1:] if len(r) > 2 and re.fullmatch(r"\d{4}", r[0])]

    legends, checked = [], 0
    seen = set()
    for name in sorted(set(names)):
        page = cached(f"search_{name}", f"{BASE}/Player/Search.aspx?searchWord={urllib.parse.quote(name)}")
        for path, kind, pid in sorted(set(re.findall(r'["\'](/Record/[^"\']*?(Hitter|Pitcher)[^"\']*?playerId=(\d+))["\']', page))):
            if int(pid) in have or (pid, kind) in seen:
                continue
            seen.add((pid, kind))
            keys = BAT if kind == "Hitter" else PIT
            url = f"{BASE}{path}" if "/Retire/" in path else f"{BASE}/Record/Player/{kind}Detail/Total.aspx?playerId={pid}"
            body = cached(f"p_{pid}_{kind}", url)
            got = legend(body, keys)
            if not got:
                continue
            total, team, stated = got
            if stated is not None:
                checked += 1
                for k, v in stated.items():
                    if k != "outs" and total.get(k) != v:
                        print(f"합이 다름: {name} {pid} {k} {total.get(k)} != {v}")
                total = stated
            legends.append({"id": int(pid), "name": name, "team": team, "bat" if keys is BAT else "pit": total})

    # 나머지 은퇴 선수: 연도별 전체 기록(kbo_years.py 의 결과)을 더해 채운다. 통산 10위 안에서 빠지는 사람이 없게 한다
    known = {int(k[5:]) for k in players} | {p["id"] for p in legends}
    if YEARS.exists():
        book = json.loads(YEARS.read_text(encoding="utf-8"))
        for part, keys in (("bat", BAT), ("pit", PIT)):
            sums = {}
            for year, seasons in book["years"].items():
                for r in seasons[part]:
                    if r[0] in known:
                        continue
                    total, teams = sums.setdefault(r[0], ({}, {}))
                    for k, v in zip(book[part], r[2:]):
                        total["outs" if k == "IP" else keys.get(k, "")] = total.get("outs" if k == "IP" else keys.get(k, ""), 0) + v
                    if part == "bat" and int(year) < 2002:
                        total["partial"] = 1  # 득점이 없는 해
                    teams[r[1]] = teams.get(r[1], 0) + r[2]
            for pid, (total, teams) in sums.items():
                if total.pop("partial", 0):
                    total.pop("r", None)
                total.pop("", None)
                if total.get("pa", 0) >= 300 or (part == "pit" and total["g"] >= 50):
                    legends.append({"id": pid, "name": book["names"][str(pid)], "team": book["teams"][max(teams, key=teams.get)], part: total})
    else:
        print("kbo_years.json 이 없어 이름으로 찾은 은퇴 선수만 넣었다 (먼저 kbo_years.py 를 돌릴 것)")

    OUT.parent.mkdir(parents=True, exist_ok=True)
    OUT.write_text(json.dumps({"before": START_YEAR, "players": players, "legends": legends, "season": season}, ensure_ascii=False, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")
    print(f"팩 선수 {len(players)}명, 그 밖의 선수 {len(legends)}명 (사이트 통산과 대조 {checked}명), 이름 {len(set(names))}개")
    everyone = list(players.values()) + legends
    for part, key in [("bat", "hr"), ("bat", "h"), ("bat", "rbi"), ("bat", "r"), ("bat", "sb"), ("bat", "g"), ("pit", "w"), ("pit", "sv"), ("pit", "hld"), ("pit", "so"), ("pit", "outs"), ("pit", "g")]:
        top = sorted((p for p in everyone if part in p), key=lambda p: -p[part].get(key, 0))[:12]
        print(part, key, ", ".join(f"{p['name']} {p[part].get(key, 0)}" for p in top))
    for k, v in season.items():
        print("시즌", k, ", ".join(f"{e['name']} {e['value']}({e['year']})" for e in v[:4]))


if __name__ == "__main__":
    main()

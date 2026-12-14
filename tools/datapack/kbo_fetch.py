"""KBO 공식 사이트에서 선수 프로필·연도별 1군/퓨처스 기록을 받아 캐시한다 (개인 용도, Q06).

입력: data/raw/kbo_2026/ids.txt (구단코드:[H|P|?]playerId,...)
출력: data/raw/kbo_2026/html/<id>_<1|F>_<H|P>.html (원본 캐시, 다시 받지 않음)
      data/raw/kbo_2026/players.json (파싱 결과)

사용: python -I tools/datapack/kbo_fetch.py [--cafile PEM] [--workers 4]
"""

import argparse
import concurrent.futures as cf
import html
import json
import re
import ssl
import sys
import time
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RAW = ROOT / "data" / "raw" / "kbo_2026"
CACHE = RAW / "html"
BASE = "https://www.koreabaseball.com"
URLS = {
    ("1", "H"): BASE + "/Record/Player/HitterDetail/Total.aspx?playerId={}",
    ("1", "P"): BASE + "/Record/Player/PitcherDetail/Total.aspx?playerId={}",
    ("F", "H"): BASE + "/Futures/Player/HitterTotal.aspx?playerId={}",
    ("F", "P"): BASE + "/Futures/Player/PitcherTotal.aspx?playerId={}",
}

CTX = None


def fetch(url: str) -> str:
    for attempt in range(4):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0 (personal data pack builder)"})
            with urllib.request.urlopen(req, timeout=30, context=CTX) as r:
                return r.read().decode("utf-8", errors="replace")
        except Exception as e:  # 네트워크 오류는 잠시 뒤 재시도
            if attempt == 3:
                raise
            time.sleep(2 + attempt * 3)
    return ""


def cached(pid: str, level: str, kind: str) -> str:
    path = CACHE / f"{pid}_{level}_{kind}.html"
    if path.exists():
        return path.read_text(encoding="utf-8")
    text = fetch(URLS[(level, kind)].format(pid))
    path.write_text(text, encoding="utf-8")
    time.sleep(0.25)
    return text


def strip(s: str) -> str:
    return re.sub(r"\s+", " ", html.unescape(re.sub(r"<[^>]+>", " ", s))).strip()


def parse_profile(page: str) -> dict:
    m = re.search(r'class="player_info".*?(?=<div class="player_records"|<div class="tab-depth|$)', page, re.S)
    text = strip(m.group(0)) if m else ""
    prof = {"raw": text[:400]}
    team = re.match(r"(.+?) 선수명", text)
    prof["teamName"] = re.sub(r"^.*?>", "", team.group(1)).strip() if team else ""
    pats = {
        "name": r"선수명:\s*(.+?)\s+등번호",
        "number": r"등번호:\s*No\.\s*(\S*)",
        "birth": r"생년월일:\s*(\d{4})년 (\d{2})월 (\d{2})일",
        "position": r"포지션:\s*([^(]+)\(([^)]*)\)",
        "body": r"신장/체중:\s*(\d+)cm/(\d+)kg",
        "career": r"경력:\s*(.+?)\s+입단 계약금",
        "bonus": r"입단 계약금:\s*([\d,]+)\s*만원",
        "salary": r"연봉:\s*([\d,]+)\s*(만원|달러)",
        "draft": r"지명순위:\s*(.+?)\s+입단년도",
        "entry": r"입단년도:\s*(\S+)",
    }
    for k, p in pats.items():
        mm = re.search(p, text)
        if not mm:
            continue
        if k == "birth":
            prof[k] = "-".join(mm.groups())
        elif k == "position":
            prof["position"] = mm.group(1).strip()
            prof["handed"] = mm.group(2).strip()
        elif k == "body":
            prof["height"], prof["weight"] = int(mm.group(1)), int(mm.group(2))
        elif k in ("bonus",):
            prof[k] = int(mm.group(1).replace(",", ""))
        elif k == "salary":
            prof["salary"] = int(mm.group(1).replace(",", ""))
            prof["salaryUnit"] = mm.group(2)
        else:
            prof[k] = mm.group(1).strip()
    return prof


def parse_ip(s: str) -> float:
    # "165 2/3" → 165.667
    parts = s.split()
    total = 0.0
    for p in parts:
        if "/" in p:
            a, b = p.split("/")
            total += int(a) / int(b)
        elif p.replace(".", "").isdigit():
            total += float(p)
    return round(total, 4)


def parse_years(page: str) -> list:
    m = re.search(r"<table.*?</table>", page, re.S)
    if not m:
        return []
    table = m.group(0)
    thead = re.search(r"<thead>(.*?)</thead>", table, re.S)
    heads = [strip(h) for h in re.findall(r"<th(?:\s[^>]*)?>(.*?)</th>", thead.group(1) if thead else table, re.S)]
    rows = []
    for tr in re.findall(r"<tr[^>]*>(.*?)</tr>", table, re.S):
        cells = [strip(c) for c in re.findall(r"<td[^>]*>(.*?)</td>", tr, re.S)]
        if not cells or len(cells) < len(heads) - 1:
            continue
        if not re.fullmatch(r"\d{4}", cells[0]):
            continue  # 통산 행 제외
        row = {}
        for h, c in zip(heads, cells):
            if h in ("연도",):
                row["year"] = int(c)
            elif h == "팀명":
                row["team"] = c
            elif h == "IP":
                row["IP"] = parse_ip(c)
            else:
                try:
                    row[h] = float(c) if "." in c else int(c)
                except ValueError:
                    row[h] = c
        rows.append(row)
    return rows


def process(entry):
    team, kind, pid = entry
    out = {"id": int(pid), "org": team}
    try:
        if kind == "?":
            first = cached(pid, "1", "H")
            prof = parse_profile(first)
            kind = "P" if prof.get("position", "").startswith("투수") else "H"
        page1 = cached(pid, "1", kind)
        out["kind"] = kind
        out["profile"] = parse_profile(page1)
        out["top"] = parse_years(page1)
        out["futures"] = parse_years(cached(pid, "F", kind))
    except Exception as e:
        out["error"] = str(e)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cafile")
    ap.add_argument("--workers", type=int, default=4)
    a = ap.parse_args()
    global CTX
    CTX = ssl.create_default_context(cafile=a.cafile) if a.cafile else ssl.create_default_context()
    sys.stdout.reconfigure(encoding="utf-8")
    CACHE.mkdir(parents=True, exist_ok=True)
    entries = []
    for line in (RAW / "ids.txt").read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#"):
            continue
        team, ids = line.split(":", 1)
        for tok in ids.split(","):
            entries.append((team, tok[0], tok[1:]))
    seen = set()
    uniq = []
    for e in entries:
        if e[2] not in seen:
            seen.add(e[2])
            uniq.append(e)
    results = []
    with cf.ThreadPoolExecutor(a.workers) as ex:
        for i, r in enumerate(ex.map(process, uniq), 1):
            results.append(r)
            if i % 100 == 0:
                print(f"{i}/{len(uniq)}", flush=True)
    errors = [r for r in results if "error" in r]
    (RAW / "players.json").write_text(json.dumps(results, ensure_ascii=False, indent=1), encoding="utf-8")
    print(f"완료 {len(results)}명, 오류 {len(errors)}")
    for r in errors[:10]:
        print(r["id"], r["error"])


if __name__ == "__main__":
    main()

"""KBO 정규시즌 일정에서 우천 취소 집계 (2016~2025, 10시즌).

KBO 공식 일정(Schedule.asmx/GetScheduleList)의 비고 칸으로 판단한다. 취소 사유가 '우천'인 경기만 센다.
출력: data/raw/kbo_rain/schedule_YYYY.json (원본 캐시), data/raw/kbo_rain/summary.json (구장·월별 집계)
사용: python -X utf8 -I tools/datapack/kbo_rain.py --cafile <인증서 묶음>
"""
import argparse
import json
import re
import ssl
import time
import urllib.parse
import urllib.request
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "data" / "raw" / "kbo_rain"
URL = "https://www.koreabaseball.com/ws/Schedule.asmx/GetScheduleList"
YEARS = range(2016, 2026)
MONTHS = ["03", "04", "05", "06", "07", "08", "09", "10"]
DOME = {"고척"}  # 고척 스카이돔 (2016~)


def fetch(ctx, year, month):
    data = urllib.parse.urlencode({"leId": "1", "srIdList": "0,9", "seasonId": str(year), "gameMonth": month,
                                   "teamId": ""}).encode()
    req = urllib.request.Request(URL, data=data, headers={
        "User-Agent": "Mozilla/5.0", "Content-Type": "application/x-www-form-urlencoded; charset=UTF-8",
        "X-Requested-With": "XMLHttpRequest", "Referer": "https://www.koreabaseball.com/Schedule/Schedule.aspx"})
    raw = urllib.request.urlopen(req, context=ctx, timeout=30).read().decode("utf-8-sig")
    return json.loads(raw)["rows"]


def text(html):
    return re.sub(r"<[^>]+>", " ", html or "").strip()


def parse(rows, year):
    """행 → (날짜, 구장, 비고). 날짜 칸은 첫 경기 행에만 있다 (rowspan)."""
    games = []
    day = None
    for r in rows:
        cells = r["row"]
        if cells and cells[0].get("Class") == "day":
            day = text(cells[0]["Text"])
            cells = cells[1:]
        if len(cells) < 5:
            continue  # '경기 없음' 행
        vals = [text(c.get("Text")) for c in cells]
        # 열: 시간, 경기, 게임센터, 하이라이트, TV, 라디오, 구장, 비고 (연도에 따라 앞쪽 열이 다를 수 있어 뒤에서 센다)
        park, note = vals[-2], vals[-1]
        games.append({"date": f"{year}.{day[:5]}" if day else "", "park": park, "note": note, "play": vals[1]})
    return games


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cafile", default=None)
    args = ap.parse_args()
    ctx = ssl.create_default_context(cafile=args.cafile)
    OUT.mkdir(parents=True, exist_ok=True)
    by_park = defaultdict(lambda: {"games": 0, "rain": 0})
    by_month = defaultdict(lambda: {"games": 0, "rain": 0})
    by_park_month = defaultdict(lambda: defaultdict(lambda: {"games": 0, "rain": 0}))
    by_year = {}
    notes = defaultdict(int)
    for y in YEARS:
        cache = OUT / f"schedule_{y}.json"
        if cache.exists():
            games = json.loads(cache.read_text(encoding="utf-8"))
        else:
            games = []
            for m in MONTHS:
                games += parse(fetch(ctx, y, m), y)
                time.sleep(0.5)
            cache.write_text(json.dumps(games, ensure_ascii=False, indent=1), encoding="utf-8")
        yr = {"games": 0, "rain": 0, "other": 0}
        for g in games:
            note = g["note"].replace(" ", "")
            if note and note != "-":
                notes[note] += 1
            rain = "우천" in note
            cancel = "취소" in note
            # 취소 후 재편성 경기도 일정에 다시 나오므로, '편성된 경기 수' = 열린 경기 + 우천 취소 (다른 사유 취소 제외)
            if cancel and not rain:
                yr["other"] += 1
                continue
            m = g["date"][5:7]
            park = g["park"]
            for d in (by_park[park], by_month[m], by_park_month[park][m], yr):
                d["games"] += 1
                d["rain"] += 1 if rain else 0
        by_year[y] = yr
        print(y, yr)
    summary = {
        "years": f"{min(YEARS)}-{max(YEARS)}",
        "byYear": by_year,
        "byMonth": dict(sorted(by_month.items())),
        "byPark": dict(sorted(by_park.items(), key=lambda kv: -kv[1]["games"])),
        "byParkMonth": {p: dict(sorted(v.items())) for p, v in by_park_month.items()},
        "notes": dict(sorted(notes.items(), key=lambda kv: -kv[1])),
        "dome": sorted(DOME),
    }
    (OUT / "summary.json").write_text(json.dumps(summary, ensure_ascii=False, indent=1), encoding="utf-8")
    print("월별 (돔 포함):")
    for m, d in sorted(by_month.items()):
        print(f"  {m}월 {d['rain']}/{d['games']} = {d['rain'] / max(1, d['games']):.3f}")
    print("구장별:")
    for p, d in sorted(by_park.items(), key=lambda kv: -kv[1]["games"]):
        print(f"  {p}: {d['rain']}/{d['games']} = {d['rain'] / max(1, d['games']):.3f}")
    print("비고 종류:", list(summary["notes"].items())[:15])


if __name__ == "__main__":
    main()

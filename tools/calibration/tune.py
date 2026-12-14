"""보정 계수 탐색 (12 §7, 06 §9.3).

지표마다 주로 움직이는 계수 하나를 짝지어, `kbu calib` 결과와 목표의 차이에 비례해 계수를 조정하는
반복 탐색. 결과는 calibration.json 에 직접 쓰며, 채택 여부는 git diff 로 검토한 뒤 커밋으로 기록한다.

사용: python tools/calibration/tune.py --iterations 8 --seasons 5
"""

import argparse
import csv
import json
import math
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PACK = ROOT / "data" / "packs" / "kbo_2026"  # --pack 으로 바꿈
CALIB = PACK / "calibration.json"
KBU = ROOT / "out" / "build" / "release" / "kbu.exe"

# (지표, 계수, 방식, 이득, 하한, 상한)
#  mult:  p *= (target/sim) ** gain            (지표가 계수에 대략 비례)
#  imult: p *= (sim/target) ** gain            (지표가 계수에 반비례)
#  add:   p += gain * (target - sim)
#  logit: p += gain * (logit(target%) - logit(sim%))
RULES = [
    ("kPct", "contactZoneLogit", "add", -0.08, 0.5, 3.5),
    ("kPct", "contactChaseLogit", "add", -0.08, -1.5, 2.0),
    ("bbPct", "controlSigmaCm", "mult", 0.6, 5.0, 30.0),
    ("hbpPct", "hitByPitchRate", "mult", 1.0, 0.01, 1.0),
    ("hrPct", "dragBase", "mult", 0.12, 0.5, 1.2),
    ("doublesPerTeamGame", "extraBaseHitDistM", "imult", 0.25, 40.0, 110.0),
    ("triplesPerTeamGame", "tripleShare", "mult", 1.0, 0.01, 0.6),
    ("babip", "gbHitLogit", "add", 6.0, -3.0, 1.0),
    ("babip", "airCatchBias", "add", -6.0, -2.0, 3.0),
    ("sbPerTeamGame", "stealAttemptBase", "mult", 1.0, 0.001, 0.2),
    ("sbPct", "stealSuccessLogit", "logit", 1.0, -1.0, 3.0),
    ("errorsPerTeamGame", "errorRate", "mult", 1.0, 0.001, 0.2),
    ("gidpPerTeamGame", "doublePlayRate", "mult", 1.0, 0.05, 0.95),
    ("sacBuntPerTeamGame", "buntAttemptRate", "mult", 1.0, 0.01, 2.0),
    ("pitchesPerPa", "foulLogit", "add", 1.5, -2.0, 2.0),
    ("gameMinutes", "pitchDeadTimeSec", "add", 0.25, 2.0, 20.0),
]


def read_values():
    return json.loads(CALIB.read_text(encoding="utf-8"))["values"]


def write_value(text, key, value):
    pattern = r'("' + re.escape(key) + r'":\s*)-?[0-9.eE+-]+'
    new, n = re.subn(pattern, lambda m: m.group(1) + f"{value:.4f}", text)
    if n != 1:
        raise SystemExit(f"calibration.json 에서 키를 찾지 못함: {key}")
    return new


def run_calib(seasons, seed):
    out = ROOT / "out" / "calib_last.csv"
    cmd = [str(KBU), "calib", "--pack", str(PACK), "--seasons", str(seasons), "--seed", str(seed), "--csv", str(out)]
    r = subprocess.run(cmd, cwd=ROOT, capture_output=True)
    if r.returncode not in (0,):
        sys.stderr.write(r.stderr.decode("utf-8", "replace"))
        raise SystemExit(f"kbu calib 실패 (종료 코드 {r.returncode})")
    with out.open(encoding="utf-8") as f:
        return {row["key"]: row for row in csv.DictReader(f)}


def logit(pct):
    p = min(max(pct / 100.0, 1e-4), 1 - 1e-4)
    return math.log(p / (1 - p))


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser()
    ap.add_argument("--iterations", type=int, default=6)
    ap.add_argument("--seasons", type=int, default=5)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--damping", type=float, default=0.8)
    ap.add_argument("--pack", default="data/packs/kbo_2026")
    args = ap.parse_args()
    global PACK, CALIB
    PACK = (ROOT / args.pack).resolve()
    CALIB = PACK / "calibration.json"

    for it in range(args.iterations + 1):
        rows = run_calib(args.seasons, args.seed)
        within = sum(1 for r in rows.values() if abs(float(r["sim"]) - float(r["target"])) <= float(r["tol"]) + 1e-12)
        worst = sorted(rows.values(), key=lambda r: -abs(float(r["sim"]) - float(r["target"])) / float(r["tol"]))[:5]
        print(f"[{it}] 통과 {within}/{len(rows)}  최대 편차: " +
              ", ".join(f"{r['key']} {float(r['sim']):.3f}/{float(r['target']):.3f}" for r in worst))
        if it == args.iterations or within == len(rows):
            break
        values = read_values()
        text = CALIB.read_text(encoding="utf-8")
        for metric, key, mode, gain, lo, hi in RULES:
            r = rows.get(metric)
            if r is None:
                continue
            sim, target, tol = float(r["sim"]), float(r["target"]), float(r["tol"])
            if abs(sim - target) <= tol * 0.5:
                continue
            p = float(values[key])
            g = gain * args.damping
            if mode == "mult":
                p *= (target / max(sim, 1e-9)) ** g
            elif mode == "imult":
                p *= (max(sim, 1e-9) / target) ** g
            elif mode == "add":
                p += g * (target - sim)
            elif mode == "logit":
                p += g * (logit(target) - logit(sim))
            p = min(max(p, lo), hi)
            text = write_value(text, key, p)
            values[key] = p
        CALIB.write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()

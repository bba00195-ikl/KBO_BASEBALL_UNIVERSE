"""창원NC파크 둘레의 지도 자료를 모형 좌표로 바꿔 changwon_map.json 으로 저장한다 (docs/27). 쓰는 법과 자료 출처는 sajik_map.py 와 같다.

홈의 자리와 방향은 2026-12 항공사진의 베이스 자국으로 쟀다: EPSG:5186 (344023.8, 292966.7), 방위 134.9° (진북 기준 135.8°). 연속지적도의 길과 1m 안으로 맞는다.
"""
import math
import sys

import sajik_map as m

m.LAT0, m.LON0 = 35.2225, 128.5822
m.HOME, m.HEAD = (-25.93, 40.17), math.atan2(-0.6970, 0.7171)
m.FX, m.FY = 0.6970, -0.7171
m.RX, m.RY = m.FY, -m.FX
m.TILES = (7021, 7022.999, 3238, 3239.999)
m.SKIP = set()

if __name__ == "__main__":
    m.main(*sys.argv[1:])

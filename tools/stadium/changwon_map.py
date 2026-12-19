"""창원NC파크 둘레의 지도 자료를 모형 좌표로 바꿔 changwon_map.json 으로 저장한다 (docs/27). 쓰는 법과 자료 출처는 sajik_map.py 와 같다.

홈의 자리와 방향은 지도의 그라운드 윤곽(길 1352001863)에서 외야 담장의 가운데 면을 찾고, 2025년 바로 위 사진의 주차장 건물과 홈 뒤 전경 사진의 건물 네 채로 방향을 맞췄다 (어림 오차 5m 안쪽).
"""
import math
import sys

import sajik_map as m

m.LAT0, m.LON0 = 35.2225, 128.5822
m.HOME, m.HEAD = (-25.0, 46.0), math.atan2(-0.6883, 0.7256)
m.FX, m.FY = 0.6883, -0.7254
m.RX, m.RY = m.FY, -m.FX
m.TILES = (7021, 7022.999, 3238, 3239.999)
m.SKIP = set()

if __name__ == "__main__":
    m.main(*sys.argv[1:])

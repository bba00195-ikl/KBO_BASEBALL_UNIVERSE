"""구장 둘레의 먼 산: 실제 지형 높이(AWS Terrain Tiles)를 홈에서 본 방향과 거리 그대로 쓴다.

자료는 <구장>_map.json 의 "terrain": r = 홈에서 거리(m), h[거리][각도] = 높이(m). 각도는 중견수에서 1루 쪽으로 1도씩.
"""
import math


class Terrain:
    def __init__(self, data):
        self.r, self.h = data["r"], data["h"]

    def __call__(self, x, y):
        r, a = math.hypot(x, y), math.degrees(math.atan2(y, x)) % 360
        if r <= self.r[0]:
            return 0.0
        k = next((i for i in range(len(self.r) - 1) if r < self.r[i + 1]), len(self.r) - 2)
        u, i, v = min(1.0, (r - self.r[k]) / (self.r[k + 1] - self.r[k])), int(a) % 360, a % 1
        p, q = (self.h[n][i] * (1 - v) + self.h[n][(i + 1) % 360] * v for n in (k, k + 1))
        return p * (1 - u) + q * u

    def draw(self, mesh, near, far, split=6500):
        """split 보다 먼 산은 흐린 색으로"""
        for k, (r0, r1) in enumerate(zip(self.r, self.r[1:])):
            for a in range(360):
                q = [(r * math.cos(math.radians(b)), r * math.sin(math.radians(b)), self.h[n][b % 360] - 0.5) for n, r, b in ((k, r0, a), (k + 1, r1, a), (k + 1, r1, a + 1), (k, r0, a + 1))]
                if max(v[2] for v in q) > 1:
                    mesh.quad(*q, near if r1 < split else far)
